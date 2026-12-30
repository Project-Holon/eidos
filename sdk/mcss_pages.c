/*
 * sdk/mcss_pages.c -- a Pokemon's battle sheet of more than one page, in the
 * game (engine/g2d/sheet_pages.c has the format).
 *
 * The game's sprites (arm9 mcss.c) are all one kind of object, in the battle,
 * the summary, the Pokedex's forms, the trade, the evolution, the egg, the
 * Hall of Fame and the intro.  Each has 16 KB of texture memory, one page, and
 * its sheet goes through the game's heap on the way there.  A longer sheet
 * fits neither, so:
 *
 *   - the calls that load a sprite's files (MCSS_Add, MCSS_TOOL_AddPokeMcss,
 *     MCSS_ReloadResource, MCSS_SetMosaic) are wrapped at link time only to
 *     know that the character file asked for meanwhile is a sprite's sheet;
 *   - the load of that file (ARC_UTIL_LoadBgCharDataFromArchive, ..Handle) is
 *     wrapped: a sheet of one page takes the game's own path, untouched.  A
 *     longer one is unpacked in the host's memory and stays there, the game
 *     gets a sheet of one page, and each cell's t is taken down into its page
 *     (the page goes into a table here);
 *   - before MCSS_Draw the page of the cell each sprite is on is copied to its
 *     texture memory, when another one is there.
 *
 * A sheet that breaks the format's rules is refused: a line in the log says
 * why, and that sprite draws nothing.
 *
 * The mosaic: the game loads the sprite's files again for each step and works
 * on the sheet in its heap, which for a long one is never shown; the pages
 * get it here as they are copied.  Spinda's spots are painted on the game's
 * own copy at the places of its own sheet, so a long sheet has none.
 *
 * Linked into eidos_boot only, with the wrap options (CMakeLists.txt).  All of
 * it runs on the game's thread.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_shade.h"
#include "dsmem.h"
#include "g2d.h"
#include "mcss_pages.h"
#include "sheet_pages.h"

/* McssWork, McssTransTask (arm9 mcss.c; tools/game_offsets.tsv has them checked) */
#define WORK_NCEC     0x2Cu             /* McssCellHeader *                   */
#define WORK_ANIM     0x34u             /* animCtrl: its current frame first  */
#define WORK_NODES    0x74u             /* cellCtrl.nodes                     */
#define WORK_FRAMES   0x78u             /* cellCtrl.anim                      */
#define WORK_TEX      0x9Cu             /* texImage.vramAddr[0]               */
#define WORK_FLAGS    0x140u
#define FLAG_VANISH   0x800u
#define FLAG_LOADED   0x2000u
#define FLAG_MOSAIC   24u               /* 4 bits from here                   */
#define NODE_SIZE     0x5Cu
#define TASK_WORK     0x24u

#define NCGR_HEAD     0x30u             /* the file's header, CHAR's and its fields */

typedef struct Sheet {
    struct Sheet *next;
    uint32_t refs;
    uint8_t *packed;                    /* the file as it is in the archive: the same bytes are the same sheet */
    uint32_t packed_size;
    uint8_t *file;                      /* unpacked */
    uint32_t file_size;
    G2dPages pages;
} Sheet;

/* A sprite with a long sheet. */
typedef struct Slot {
    struct Slot *next;
    uintptr_t work, sys;
    Sheet *sheet;
    G2dPageRect *rect;                  /* a cell */
    uint32_t cells;
    uint32_t cur;                       /* the page in the texture memory, NONE before the first */
} Slot;

#define NONE 0xFFFFFFFFu

static Slot *g_slots;
static Sheet *g_sheets;
static uint32_t g_loading;              /* inside a call that loads a sprite's files */
static uintptr_t g_loading_sys;

void *GFL_HEAP_Alloc(u32 heapId, u32 size, int clear, const char *site, u16 tag);
s32 NNS_G2dGetUnpackedCharacterDataEx(void *file, void **out);
u32 ARC_TOOL_GetMemberSize(u32 archiveID, u32 memberIdx);
void ARC_TOOL_ReadMember(void *dst, u32 archiveID, u32 memberIdx);
void ARC_TOOL_ReadMemberRange(void *dst, u32 archiveID, u32 memberIdx, u32 offset, u32 size);
u32 ARC_TOOL_GetHandleMemberSize(void *arc, u32 memberIdx);
void ARC_TOOL_ReadHandleMember(void *arc, u32 memberIdx, void *dst);
void ARC_TOOL_ReadHandleMemberRange(void *arc, u32 memberIdx, u32 offset, u32 size, void *dst);
void GX_BeginLoadTex(void);
void GX_LoadTex(void *src, u32 dest, u32 size);
void GX_EndLoadTex(void);

static uint32_t rd32(uintptr_t a)
{
    uint32_t v;

    memcpy(&v, (const void *)a, 4);
    return v;
}

static uint32_t rd16(uintptr_t a)
{
    uint16_t v;

    memcpy(&v, (const void *)a, 2);
    return v;
}

static int log_on(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_SHEET_LOG") != NULL;
    }
    return on;
}

static void sheet_free(Sheet *s)
{
    free(s->packed);
    free(s->file);
    free(s);
}

static void sheet_drop(Sheet *s)
{
    Sheet **p = &g_sheets;

    if (--s->refs != 0) {
        return;
    }
    while (*p != s) {
        p = &(*p)->next;
    }
    *p = s->next;
    sheet_free(s);
}

static void slot_unlink(Slot **p)
{
    Slot *s = *p;

    *p = s->next;
    sheet_drop(s->sheet);
    free(s->rect);
    free(s);
}

/* The sprites of `work`, or with work 0 every one of `sys`. */
static void slots_drop(uintptr_t work, uintptr_t sys)
{
    Slot **p = &g_slots;

    while (*p != NULL) {
        if (work != 0 ? (*p)->work == work : (*p)->sys == sys) {
            slot_unlink(p);
        } else {
            p = &(*p)->next;
        }
    }
}

int bw_mcss_pages_has(const void *work)
{
    const Slot *s;

    for (s = g_slots; s != NULL; s = s->next) {
        if (s->work == (uintptr_t)work) {
            return 1;
        }
    }
    return 0;
}

void bw_mcss_pages_reset(void)
{
    while (g_slots != NULL) {
        slot_unlink(&g_slots);
    }
    g_loading = 0;
}

/* ------------------------------------------------------------------ */
/* The load                                                            */
/* ------------------------------------------------------------------ */

/* The unpacked size in the first bytes of a packed file (LZ 0x10, 0x11). */
static uint32_t unpacked_size(const uint8_t *b, uint32_t n)
{
    uint32_t v;

    if (n < 8 || (b[0] != 0x10 && b[0] != 0x11)) {
        return 0;
    }
    v = bw_rd32(b) >> 8;
    return v != 0 ? v : bw_rd32(b + 4);
}

/* Takes `packed`.  The sheet of the same bytes when a sprite has it already (a
 * mosaic's step and a second Pokemon of the species read it again). */
static Sheet *sheet_get(uint8_t *packed, uint32_t size, int *pages, const char **why)
{
    Sheet *s;

    for (s = g_sheets; s != NULL; s = s->next) {
        if (s->packed_size == size && memcmp(s->packed, packed, size) == 0) {
            free(packed);
            s->refs++;
            *pages = (int)s->pages.count;
            return s;
        }
    }
    *pages = -1;
    s = (Sheet *)calloc(1, sizeof *s);
    if (s == NULL) {
        free(packed);
        *why = "no memory";
        return NULL;
    }
    s->packed = packed;
    s->packed_size = size;
    s->file = g2d_decompress(packed, size, &s->file_size);
    if (s->file == NULL) {
        *why = "the file does not unpack";
    } else {
        *pages = g2d_pages_open(&s->pages, s->file, s->file_size, why);
    }
    if (*pages <= 0) {
        sheet_free(s);
        return NULL;
    }
    s->refs = 1;
    s->next = g_sheets;
    g_sheets = s;
    return s;
}

/* The sprite's cells, each taken down into its page.  0 when one of them, or
 * the way they are put together, does not go with pages. */
static G2dPageRect *split_cells(uintptr_t work, uint32_t pages, const char **why)
{
    const uintptr_t ncec = rd32(work + WORK_NCEC), anim = rd32(work + WORK_FRAMES);
    const uint32_t n = rd32(ncec), groups = rd16(anim);     /* (the bank's next halfword is filling) */
    const uintptr_t group = rd32(anim + 4u);
    G2dPageRect *r;
    uint32_t i;

    for (i = 0; i < groups; i++) {
        if (rd16(group + 8u * i) != 1u) {
            *why = "a picture is made of more than one part";
            return NULL;
        }
    }
    r = (G2dPageRect *)calloc(n != 0 ? n : 1u, sizeof *r);
    if (r == NULL) {
        *why = "no memory";
        return NULL;
    }
    for (i = 0; i < n; i++) {
        if (g2d_pages_cell((const u8 *)(ncec + G2D_NCEC_HEAD + G2D_NCEC_CELL * i), pages, &r[i], why) != 0) {
            free(r);
            return NULL;
        }
    }
    for (i = 0; i < n; i++) {
        const uint32_t t = (uint32_t)r[i].t << 12;

        memcpy((void *)(ncec + G2D_NCEC_HEAD + G2D_NCEC_CELL * i + 20u), &t, 4);
    }
    return r;
}

/* A refused sheet's sprite: every rectangle empty. */
static void empty_cells(uintptr_t work)
{
    const uintptr_t ncec = rd32(work + WORK_NCEC);
    const uint32_t n = rd32(ncec);

    memset((void *)(ncec + G2D_NCEC_HEAD), 0, (size_t)n * G2D_NCEC_CELL);
}

/* An NCGR of one page in the game's heap, the first page of `px` (NULL: clear). */
static void *one_page(const uint8_t *px, void *out, u16 heap)
{
    static const uint8_t head[NCGR_HEAD] = {
        'R', 'G', 'C', 'N', 0xFF, 0xFE, 0x00, 0x01, 0x30, 0x40, 0, 0, 0x10, 0, 1, 0,
        'R', 'A', 'H', 'C', 0x20, 0x40, 0, 0,
        16, 0, 32, 0,                   /* 16 tiles high, 32 wide             */
        3, 0, 0, 0,                     /* 16 colours                         */
        0, 0, 0, 0,                     /* (the 3D mapping)                   */
        1, 0, 0, 0,                     /* a linear picture                   */
        0x00, 0x40, 0, 0, 0x18, 0, 0, 0 /* its size and place                 */
    };
    uint8_t *f = (uint8_t *)GFL_HEAP_Alloc(heap, NCGR_HEAD + G2D_PAGE_BYTES, 0, "mcss_pages.c", 1);

    if (f == NULL) {
        return NULL;
    }
    memcpy(f, head, NCGR_HEAD);
    if (px != NULL) {
        memcpy(f + NCGR_HEAD, px, G2D_PAGE_BYTES);
    } else {
        memset(f + NCGR_HEAD, 0, G2D_PAGE_BYTES);
    }
    (void)NNS_G2dGetUnpackedCharacterDataEx(f, (void **)out);
    return f;
}

/* The sheet a sprite asks for: member `member` of the archive `arc` (its
 * number, or with `by_handle` its open handle).  1 when it is a long one, with
 * what the game gets for it in *file. */
static int load_long(int by_handle, uintptr_t arc, u32 member, void *task, u16 heap, void **file)
{
    const uintptr_t work = rd32((uintptr_t)task + TASK_WORK);
    const char *why = "";
    uint8_t head[8], *packed;
    uint32_t size;
    Sheet *sheet;
    Slot *slot;
    int pages;

    size = by_handle ? ARC_TOOL_GetHandleMemberSize((void *)arc, member) : ARC_TOOL_GetMemberSize((u32)arc, member);
    if (size >= sizeof head) {
        if (by_handle) {
            ARC_TOOL_ReadHandleMemberRange((void *)arc, member, 0, sizeof head, head);
        } else {
            ARC_TOOL_ReadMemberRange(head, (u32)arc, member, 0, sizeof head);
        }
    }
    /* one row of tiles over a page is the least a longer sheet unpacks to */
    if (size < sizeof head || unpacked_size(head, size) < G2D_PAGE_BYTES + G2D_PAGE_PITCH * 8u
        || (packed = (uint8_t *)malloc(size)) == NULL) {
        slots_drop(work, 0);
        return 0;
    }
    if (by_handle) {
        ARC_TOOL_ReadHandleMember((void *)arc, member, packed);
    } else {
        ARC_TOOL_ReadMember(packed, (u32)arc, member);
    }
    sheet = sheet_get(packed, size, &pages, &why);
    /* (after sheet_get: the same sheet again is not unpacked twice) */
    slots_drop(work, 0);
    if (pages == 0) {
        return 0;
    }
    slot = sheet != NULL ? (Slot *)calloc(1, sizeof *slot) : NULL;
    if (slot != NULL) {
        slot->rect = split_cells(work, sheet->pages.count, &why);
    }
    if (slot == NULL || slot->rect == NULL) {
        if (sheet != NULL) {
            sheet_drop(sheet);
        }
        free(slot);
        fprintf(stderr, "eidos: battle sprite sheet, member %u: not used, %s\n", (unsigned)member, why);
        empty_cells(work);
        *file = one_page(NULL, task, heap);
        return 1;
    }
    slot->work = work;
    slot->sys = g_loading_sys;
    slot->sheet = sheet;
    slot->cells = rd32(rd32(work + WORK_NCEC));
    slot->cur = NONE;
    slot->next = g_slots;
    g_slots = slot;
    if (log_on()) {
        fprintf(stderr, "sheet load work %08X member %u pages %d cells %u mosaic %u\n", (unsigned)work, (unsigned)member,
                pages, (unsigned)slot->cells, (unsigned)(rd32(work + WORK_FLAGS) >> FLAG_MOSAIC & 15u));
    }
    *file = one_page(slot->sheet->pages.px, task, heap);
    return 1;
}

void *__real_ARC_UTIL_LoadBgCharDataFromArchive(u32 archiveID, u32 memberIdx, u32 compressed, void *out, u16 heap);
void *__wrap_ARC_UTIL_LoadBgCharDataFromArchive(u32 archiveID, u32 memberIdx, u32 compressed, void *out, u16 heap);

void *__wrap_ARC_UTIL_LoadBgCharDataFromArchive(u32 archiveID, u32 memberIdx, u32 compressed, void *out, u16 heap)
{
    void *file;

    if (g_loading != 0 && compressed != 0 && load_long(0, archiveID, memberIdx, out, heap, &file)) {
        return file;
    }
    return __real_ARC_UTIL_LoadBgCharDataFromArchive(archiveID, memberIdx, compressed, out, heap);
}

void *__real_ARC_UTIL_LoadBgCharDataFromHandle(void *arc, u32 memberIdx, u32 compressed, void *out, u16 heap);
void *__wrap_ARC_UTIL_LoadBgCharDataFromHandle(void *arc, u32 memberIdx, u32 compressed, void *out, u16 heap);

void *__wrap_ARC_UTIL_LoadBgCharDataFromHandle(void *arc, u32 memberIdx, u32 compressed, void *out, u16 heap)
{
    void *file;

    if (g_loading != 0 && compressed != 0 && load_long(1, (uintptr_t)arc, memberIdx, out, heap, &file)) {
        return file;
    }
    return __real_ARC_UTIL_LoadBgCharDataFromHandle(arc, memberIdx, compressed, out, heap);
}

/* ------------------------------------------------------------------ */
/* The game's calls that load and free a sprite                        */
/* ------------------------------------------------------------------ */

void *__real_MCSS_Add(void *sys, s32 x, s32 y, s32 z, const void *addWork);
void *__wrap_MCSS_Add(void *sys, s32 x, s32 y, s32 z, const void *addWork);
void *__real_MCSS_TOOL_AddPokeMcss(void *sys, void *pp, u32 direction, s32 x, s32 y, s32 z);
void *__wrap_MCSS_TOOL_AddPokeMcss(void *sys, void *pp, u32 direction, s32 x, s32 y, s32 z);
void __real_MCSS_ReloadResource(void *sys, void *work, const void *addWork);
void __wrap_MCSS_ReloadResource(void *sys, void *work, const void *addWork);
void __real_MCSS_SetMosaic(void *sys, void *work, int mosaic);
void __wrap_MCSS_SetMosaic(void *sys, void *work, int mosaic);
void __real_MCSS_Del(void *sys, void *work);
void __wrap_MCSS_Del(void *sys, void *work);
void __real_MCSS_Exit(void *sys);
void __wrap_MCSS_Exit(void *sys);

static void loading(void *sys)
{
    g_loading++;
    g_loading_sys = (uintptr_t)sys;
}

void *__wrap_MCSS_Add(void *sys, s32 x, s32 y, s32 z, const void *addWork)
{
    void *work;

    loading(sys);
    work = __real_MCSS_Add(sys, x, y, z, addWork);
    g_loading--;
    bw_mcss_loaded(sys, work, addWork);
    return work;
}

void *__wrap_MCSS_TOOL_AddPokeMcss(void *sys, void *pp, u32 direction, s32 x, s32 y, s32 z)
{
    void *work;

    loading(sys);
    work = __real_MCSS_TOOL_AddPokeMcss(sys, pp, direction, x, y, z);
    g_loading--;
    return work;
}

void __wrap_MCSS_ReloadResource(void *sys, void *work, const void *addWork)
{
    loading(sys);
    __real_MCSS_ReloadResource(sys, work, addWork);
    g_loading--;
    bw_mcss_loaded(sys, work, addWork);
}

void __wrap_MCSS_SetMosaic(void *sys, void *work, int mosaic)
{
    loading(sys);
    __real_MCSS_SetMosaic(sys, work, mosaic);
    g_loading--;
}

void __wrap_MCSS_Del(void *sys, void *work)
{
    __real_MCSS_Del(sys, work);
    slots_drop((uintptr_t)work, 0);
}

void __wrap_MCSS_Exit(void *sys)
{
    __real_MCSS_Exit(sys);
    slots_drop(0, (uintptr_t)sys);
}

/* ------------------------------------------------------------------ */
/* The draw                                                            */
/* ------------------------------------------------------------------ */

/* The cell the sprite is on, as MCSS_Draw finds it (every kind of frame has
 * its index first). */
static uint32_t cell_now(uintptr_t work)
{
    const uint32_t group = rd16(rd32(rd32(work + WORK_ANIM)));
    const uintptr_t part = rd32(rd32(rd32(work + WORK_FRAMES) + 4u) + 8u * group + 4u);
    const uint32_t node = rd16(part + 6u) >> 8;

    return rd16(rd32(rd32(rd32(work + WORK_NODES) + NODE_SIZE * node)));
}

static void page_show(Slot *s, uint32_t page, uint32_t mosaic)
{
    static uint8_t buf[G2D_PAGE_BYTES];
    const uint8_t *px = s->sheet->pages.px + (size_t)page * G2D_PAGE_BYTES;
    uint32_t i;

    memcpy(buf, px, sizeof buf);
    for (i = 0; mosaic != 0 && i < s->cells; i++) {
        if (s->rect[i].page == page) {
            g2d_page_mosaic(buf, &s->rect[i], mosaic);
        }
    }
    GX_BeginLoadTex();
    GX_LoadTex(buf, rd32(s->work + WORK_TEX), sizeof buf);
    GX_EndLoadTex();
    s->cur = page;
}

void bw_mcss_pages_draw(void *sys)
{
    Slot *s;

    for (s = g_slots; s != NULL; s = s->next) {
        uint32_t flags, cell;

        if (s->sys != (uintptr_t)sys) {
            continue;
        }
        /* (not loaded: the game's own page is still to come) */
        flags = rd32(s->work + WORK_FLAGS);
        if ((flags & FLAG_VANISH) != 0 || (flags & FLAG_LOADED) == 0) {
            continue;
        }
        cell = cell_now(s->work);
        if (cell < s->cells && s->rect[cell].w != 0 && s->rect[cell].page != s->cur) {
            page_show(s, s->rect[cell].page, flags >> FLAG_MOSAIC & 15u);
            if (log_on()) {
                fprintf(stderr, "sheet page work %08X cell %u page %u\n", (unsigned)s->work, (unsigned)cell, (unsigned)s->cur);
            }
        }
    }
}
