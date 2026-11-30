/*
 * engine/ui/assets_icons.c -- the game's icons and sprites for the kit.
 *
 * Every image is decoded from the player's own data the first time it is
 * asked for and kept; nothing is shipped.  The images are RGBA at the DS
 * pixel size, alpha 0 where the palette index is 0 and 255 elsewhere.
 *
 * Item icons
 * ----------
 *
 * Archive a/0/2/5 (the game's item graphics archive, id 0x19) holds, for
 * each item, one character member (NCGR, 4 bits per pixel) and one palette
 * member (NCLR, 16 colours).  Which members belong to an item is a table
 * in the ARM9 image (the game's item_gfx_member, 0x0209EB6C): two u16 per
 * item, the character member then the palette member (the game reads them
 * as FILE_UTIL_Get(item, 1) and FILE_UTIL_Get(item, 2)).  The character
 * data starts 0x30 bytes into the member and is 16 tiles of 8x8 in one
 * row-major 4x4 block (OBJ order); the artwork is 24x24 and sits in the
 * top left of that block (checked over all 626 items: every drawn pixel is
 * inside 24x24), so the kit crops to 24x24.  The palette's 16 colours
 * start 0x28 bytes into the NCLR.
 *
 * Pokemon icons
 * -------------------------------------------------------------
 *
 * Archive a/0/0/7: member 0 is the shared palette (3 banks of 16 colours,
 * from +0x28), members 1 to 6 are the cell and animation data of the
 * icons (not needed here: the kit draws the frames itself), and from member
 * 7 the characters, two members per icon.  The member of an icon is the
 * game's POKE_TOOL_CalcGraphicIndex: species * 2 + 7, or for an alternate
 * form (first + form - 1) * 2 + 1311, with first the u16 at +0x1E of the
 * species' personal record (a/0/1/6) and the form count the byte at +0x20
 * (a form past the count is form 0; bit 7 of the byte at +0x21 says the
 * forms are not drawn separately).  A species a mod adds (715 up to the
 * species limit) has its icon at id * 2 + 7 like the game's, and a mod's
 * form, whose first value is 715 or more, the icon of the slot first + form
 * - 1 (sdk/form_gfx.c).  The second member of a pair is the
 * female graphic and is empty for most species; the kit asks for the male
 * (or only) one.  The character member is 0x400 bytes of data from +0x30:
 * two animation frames of 512 bytes, each 4x4 tiles in row-major order, a
 * 32x32 picture.
 *
 * The palette bank of an icon is a nibble of a table in the ARM9 image
 * (0x0209E474, one byte per icon index: low nibble male, high nibble
 * female); the index is the species, or for a form first + form + 651
 * (a mod's: its slot).
 * (Both tables are at the Pokemon Black addresses.)
 *
 * (tools/assets/icons.py in the decomp's tooling reads a different archive,
 * a/1/6/7, whose 16x16 pictures are not these icons.)
 *
 * The walking figures are in assets_sprites.c.  Trainer fronts and Pokemon
 * fronts are not decoded yet (the notes are with the two stubs below).
 */

#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "kit.h"
#include "port.h"
#include "g2d.h"
#include "bw_limits.h"

#define ITEM_MAX        627
#define ITEM_TABLE_ADDR 0x0209EB6Cu
#define ICON_PAL_ADDR   0x0209E474u
#define ICON_PAL_BYTES  0x300u

typedef struct UiOwned {
    UiImage im;             /* im.rgba points at the block we own          */
} UiOwned;

/* one per item id up to the current item limit (bw_limit_get), grown as
 * the limit is raised */
static UiOwned **g_item;
static u32 g_item_n;
static UiOwned *g_app[UI_APP_ICON_COUNT];
static u8       g_app_tried[UI_APP_ICON_COUNT];
static UiOwned **g_mon;              /* two frames a member, grown to the members asked for */
static u32      g_mon_n;
static u8      *g_mon_pal;          /* member 0 of a/0/0/7                  */
static u32      g_mon_pal_size;
static int      g_mon_pal_tried;

static void rig_drop(void);
static void held_drop(void);

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }

static UiOwned *make_image(u8 *rgba, int w, int h)
{
    UiOwned *o;

    if (rgba == NULL) {
        return NULL;
    }
    o = (UiOwned *)malloc(sizeof *o);
    if (o == NULL) {
        free(rgba);
        return NULL;
    }
    o->im.w = w;
    o->im.h = h;
    o->im.rgba = rgba;
    return o;
}

static void free_images(UiOwned **list, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        if (list[i] != NULL) {
            free((void *)list[i]->im.rgba);
            free(list[i]);
            list[i] = NULL;
        }
    }
}

void ui_icons_reset(void)
{
    free_images(g_item, (int)g_item_n);
    free(g_item);
    g_item = NULL;
    g_item_n = 0;
    free_images(g_app, UI_APP_ICON_COUNT);
    memset(g_app_tried, 0, sizeof(g_app_tried));
    held_drop();
    free_images(g_mon, (int)g_mon_n);
    free(g_mon);
    g_mon = NULL;
    g_mon_n = 0;
    free(g_mon_pal);
    g_mon_pal = NULL;
    g_mon_pal_size = 0;
    g_mon_pal_tried = 0;
    rig_drop();
}

/* 16 colours from an NCLR member (the TTLP data starts 0x28 in). */
static int read_pal16(const u8 *nclr, u32 size, u32 bank, u16 *out)
{
    u32 off = 0x28 + bank * 32, i;

    if (off + 32 > size) {
        return -1;
    }
    for (i = 0; i < 16; i++) {
        out[i] = (u16)rd16(nclr + off + i * 2);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Item icons                                                          */
/* ------------------------------------------------------------------ */

const UiImage *ui_item_icon(u16 item)
{
    const u8 *tab;
    u8 *chr, *pal;
    u32 chr_size = 0, pal_size = 0, lo, hi;
    u16 p16[16];
    UiOwned *o;

    u32 count = bw_limit_get(BW_PORT_LIMIT_ITEM_LAST) + 1u;

    if (item == 0 || item >= count) {
        return NULL;
    }
    if (count > g_item_n) {
        UiOwned **grown = (UiOwned **)realloc(g_item, count * sizeof *grown);

        if (grown == NULL) {
            return NULL;
        }
        memset(grown + g_item_n, 0, (count - g_item_n) * sizeof *grown);
        g_item = grown;
        g_item_n = count;
    }
    if (g_item[item] != NULL) {
        return &g_item[item]->im;
    }
    /* the table the game reads now: a mod's rows (eidos/tables/item_icons.txt)
     * and the items past the game's own */
    tab = (const u8 *)bw_item_icon_table();
    if (tab == NULL && item < ITEM_MAX) {
        tab = (const u8 *)bw_arm9_rodata(ITEM_TABLE_ADDR, ITEM_MAX * 4);
    }
    if (tab == NULL) {
        return NULL;
    }
    lo = rd16(tab + item * 4u);
    hi = rd16(tab + item * 4u + 2);
    chr = ui_arc_member(UI_ARC_ITEM, lo, &chr_size);
    pal = ui_arc_member(UI_ARC_ITEM, hi, &pal_size);
    o = NULL;
    if (chr != NULL && pal != NULL && chr_size >= 0x30 + 512 &&
        read_pal16(pal, pal_size, 0, p16) == 0) {
        o = make_image(ui_decode_4bpp(chr + 0x30, 4, 4, p16, 24, 24), 24, 24);
    }
    free(chr);
    free(pal);
    g_item[item] = o;
    return o != NULL ? &o->im : NULL;
}

/* ------------------------------------------------------------------ */
/* The interface's own icons                                           */
/* ------------------------------------------------------------------ */

const UiImage *ui_app_icon(int which)
{
    /* archive, character member, palette member, palette bank, first
     * tile, tiles across and down */
    static const struct {
        u8 arc, chr, pal, bank, first, tw, th;
    } k[UI_APP_ICON_COUNT] = {
        { UI_ARC_FMENU, 7, 1, 6, 0, 4, 4 },     /* the Bag            */
        { UI_ARC_FMENU, 8, 1, 6, 0, 4, 4 },     /* Pokemon            */
        { UI_ARC_APP, 20, 19, 0, 16, 4, 4 },    /* the return arrow   */
        { UI_ARC_APP, 57, 33, 0, 0, 4, 2 },     /* a physical move    */
        { UI_ARC_APP, 58, 33, 0, 0, 4, 2 },     /* a special move     */
        { UI_ARC_APP, 56, 33, 0, 0, 4, 2 },     /* a status move      */
    };
    u8 *chr, *pal;
    u32 chr_size = 0, pal_size = 0, need;
    u16 p16[16];

    if (which < 0 || which >= UI_APP_ICON_COUNT) {
        return NULL;
    }
    if (g_app_tried[which]) {
        return g_app[which] != NULL ? &g_app[which]->im : NULL;
    }
    g_app_tried[which] = 1;
    chr = ui_arc_member(k[which].arc, k[which].chr, &chr_size);
    pal = ui_arc_member(k[which].arc, k[which].pal, &pal_size);
    need = 0x30u + (u32)(k[which].first + k[which].tw * k[which].th) * 32u;
    if (chr != NULL && pal != NULL && chr_size >= need && read_pal16(pal, pal_size, k[which].bank, p16) == 0) {
        g_app[which] = make_image(ui_decode_4bpp(chr + 0x30 + k[which].first * 32u, k[which].tw, k[which].th, p16,
                                                 k[which].tw * 8, k[which].th * 8),
                                  k[which].tw * 8, k[which].th * 8);
    }
    free(chr);
    free(pal);
    return g_app[which] != NULL ? &g_app[which]->im : NULL;
}

/* ------------------------------------------------------------------ */
/* The party's marks for a held item and a held letter                 */
/* ------------------------------------------------------------------ */

/*
 * a/0/8/3, characters member 65 and palette member 66 (the game's
 * APP_ICON_GetItem*FileId): tile 0 a jar, tile 4 an envelope, 8 x 8 each.
 * The palette's colour 1 is the edge, 5 the cap's side, 7 the body, 8 the
 * body's side; a style repaints those four (kit.h, ui_held_icon).  A few
 * pictures are kept, one for each kind and set of colours asked for.
 */
#define HELD_KEPT 8

static struct {
    int kind, used;
    u32 swap[4];
    UiOwned *im;
} g_held[HELD_KEPT];

static void held_drop(void)
{
    int i;

    for (i = 0; i < HELD_KEPT; i++) {
        if (g_held[i].im != NULL) {
            free((void *)g_held[i].im->im.rgba);
            free(g_held[i].im);
        }
    }
    memset(g_held, 0, sizeof(g_held));
}

const UiImage *ui_held_icon(int kind, const u32 *swap)
{
    static const u8 k_colour[4] = { 1, 5, 7, 8 };
    static const u32 k_none[4] = { 0, 0, 0, 0 };
    u8 *chr, *pal;
    u32 chr_size = 0, pal_size = 0, first = kind == 2 ? 4u : 0u;
    u16 p16[16];
    int i, at = -1;

    if (kind != 1 && kind != 2) {
        return NULL;
    }
    swap = swap != NULL ? swap : k_none;
    for (i = 0; i < HELD_KEPT; i++) {
        if (g_held[i].used && g_held[i].kind == kind && memcmp(g_held[i].swap, swap, sizeof(g_held[i].swap)) == 0) {
            return g_held[i].im != NULL ? &g_held[i].im->im : NULL;
        }
        if (!g_held[i].used && at < 0) {
            at = i;
        }
    }
    if (at < 0) {
        return NULL;                /* (more sets of colours than a session has styles) */
    }
    g_held[at].used = 1;
    g_held[at].kind = kind;
    memcpy(g_held[at].swap, swap, sizeof(g_held[at].swap));
    chr = ui_arc_member(UI_ARC_APP, 65, &chr_size);
    pal = ui_arc_member(UI_ARC_APP, 66, &pal_size);
    if (chr != NULL && pal != NULL && chr_size >= 0x30u + (first + 1u) * 32u && read_pal16(pal, pal_size, 0, p16) == 0) {
        for (i = 0; i < 4; i++) {
            if (swap[i] != 0u) {
                p16[k_colour[i]] = (u16)(((swap[i] >> 19) & 31u) | (((swap[i] >> 11) & 31u) << 5)
                                         | (((swap[i] >> 3) & 31u) << 10));
            }
        }
        g_held[at].im = make_image(ui_decode_4bpp(chr + 0x30 + first * 32u, 1, 1, p16, 8, 8), 8, 8);
    }
    free(chr);
    free(pal);
    return g_held[at].im != NULL ? &g_held[at].im->im : NULL;
}

/* ------------------------------------------------------------------ */
/* Pokemon icons                                                       */
/* ------------------------------------------------------------------ */

/* The form block of a species: first index, count, shared flag. */
static int personal_forms(u16 species, u32 *first, u32 *count, int *shared)
{
    u32 size = 0;
    u8 *rec = ui_arc_member(UI_ARC_PERSONAL, species, &size);

    if (rec == NULL || size < 0x24) {
        free(rec);
        return -1;
    }
    *first = rd16(rec + 0x1E);
    *count = rec[0x20];
    *shared = (rec[0x21] >> 7) & 1;
    free(rec);
    return 0;
}

const UiImage *ui_mon_icon(u16 species, u8 form, int frame)
{
    u32 member, pal_index, first, count;
    int shared;
    const u8 *ptab;
    u8 *chr;
    u32 chr_size = 0, bank;
    u16 p16[16];
    UiOwned *o;
    int slot;

    /* 650 and 651: the Egg and Manaphy's Egg (members 1307, 1309); from
     * 715 to the species limit a mod's species */
    if (species == 0 || frame < 0 || frame > 1
        || (species > 651 && (species < 715 || species > bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST)))) {
        return NULL;
    }
    member = (u32)species * 2 + 7;
    pal_index = species;
    if (form != 0 && personal_forms(species, &first, &count, &shared) == 0) {
        if (form >= count) {
            form = 0;
        }
        if (!shared && form != 0 && first >= 715u) {
            member = (first + form - 1u) * 2 + 7;      /* (a mod's form: its slot's icon) */
            pal_index = first + form - 1u;
        } else if (!shared && form != 0) {
            member = (first + form - 1u) * 2 + 1311;
            pal_index = first + form + 651u;
        }
    }
    if (member * 2u + 2u > g_mon_n) {
        u32 n = member * 2u + 64u;
        UiOwned **grown = (UiOwned **)realloc(g_mon, n * sizeof *grown);

        if (grown == NULL) {
            return NULL;
        }
        memset(grown + g_mon_n, 0, (n - g_mon_n) * sizeof *grown);
        g_mon = grown;
        g_mon_n = n;
    }
    slot = (int)member * 2 + frame;
    if (g_mon[slot] != NULL) {
        return &g_mon[slot]->im;
    }
    if (!g_mon_pal_tried) {
        g_mon_pal_tried = 1;
        g_mon_pal = ui_arc_member(UI_ARC_MON, 0, &g_mon_pal_size);
    }
    if (g_mon_pal == NULL) {
        return NULL;
    }
    /* the palette table the game reads now (a mod's eidos/tables/icon_palette.txt) */
    {
        u32 rows = 0;

        ptab = bw_icon_palette_table(&rows);
        if (ptab == NULL) {
            ptab = (const u8 *)bw_arm9_rodata(ICON_PAL_ADDR, ICON_PAL_BYTES);
            rows = ICON_PAL_BYTES;
        }
        bank = (ptab != NULL && pal_index < rows) ? (u32)(ptab[pal_index] & 15) : 0;
    }
    if (read_pal16(g_mon_pal, g_mon_pal_size, bank < 3 ? bank : 0, p16) != 0) {
        return NULL;
    }
    chr = ui_arc_member(UI_ARC_MON, member, &chr_size);
    o = NULL;
    if (chr != NULL && chr_size >= 0x30 + 1024) {
        o = make_image(ui_decode_4bpp(chr + 0x30 + (u32)frame * 512, 4, 4, p16, 32, 32), 32, 32);
    }
    free(chr);
    g_mon[slot] = o;
    return o != NULL ? &o->im : NULL;
}

/* ------------------------------------------------------------------ */
/* Pokemon fronts                                                      */
/* ------------------------------------------------------------------ */

/*
 * Archive a/0/0/4 holds 20 members per species (species * 20 + n): n 0..8
 * the front's bundle (character sheets, the cell bank, the cell animation,
 * the multi-cell resource), n 9..17 a second bundle, n 18 and 19 the
 * normal and shiny palettes.  The picture is a rig of body-part cells
 * (engine/g2d/rig.c loads it and plays it: g2d_rig_play_*); its multi-cell
 * animation 0 is the idle animation the game loops in battle and on the
 * starter stage.  A few rigs are kept (FRONT_SLOTS: a party's six and two
 * more; the one asked for longest ago makes room for a new one), and one
 * animation of each: it starts when the picture is first asked for at a
 * time other than 0 and runs with the caller's clock (a clock that goes
 * back, or jumps on by more than PLAY_GAP ticks, starts it again: the
 * picture was away).  Time 0 is the standing picture, kept apart: callers
 * ask for it to measure while the animation runs.  A picture handed out
 * stays good until its rig makes room (eight other fronts asked for) or
 * its own animation is asked for again.
 *
 * A form's pictures are where the game's POKEGRA_CalcArcIndex puts them
 * (arm9 pokegra.c, sdk/form_gfx.c): the game's forms count from the slot
 * after the eggs, 652 + k for picture k = formSpriteIndex + form - 1
 * (members 0x32F0 + k * 20); a mod's form has its own slot,
 * formSpriteIndex + form - 1 from 715.  A form that only changes colour
 * (formSpriteShared) keeps the species' sheets and takes its palettes: the
 * game's from its list at 0x37AD + k * 2, a mod's from its slot.
 */
#define RIG_ARCHIVE  "a/0/0/4"
#define RIG_BLOCK    20u
#define RIG_FRONT    9u
#define RIG_PAL      18u
#define RIG_FORMS    0x32F0u        /* the game's first form picture: slot 652 */
#define RIG_FORM_PAL 0x37ADu        /* the game's palettes of colour-only forms */
#define RIG_MOD_SLOT 715u           /* a mod's slots start here */

static BwArcFile g_rig_arc;
static int       g_rig_arc_state;           /* 0 not tried, 1 open, -1 failed */
#define PLAY_GAP 600u
#define FRONT_SLOTS 8

typedef struct FrontPic {
    UiImage im;
    u8     *px;
    int     ox, oy;
} FrontPic;

/* One Pokemon's front: its rig, the standing picture, the animation's
 * picture and its player, and the standing picture's drawn box
 * (mon_front_draw). */
typedef struct FrontSlot {
    G2dRig     rig;
    int        species, form, shiny, ok;    /* species -1: free */
    FrontPic   front, rest;
    G2dRigPlay play;
    int        play_on;
    u32        play_base;
    int        measured, m_x0, m_y0, m_w, m_h, m_ox, m_oy;
    u32        used;                        /* g_front_clock when it was last asked for */
} FrontSlot;

static FrontSlot *g_slots;                  /* FRONT_SLOTS of them, from the heap */
static u32        g_front_clock;

static void pic_drop(FrontPic *f)
{
    free(f->px);
    memset(f, 0, sizeof *f);
}

static void slot_drop(FrontSlot *sl)
{
    if (sl->ok) {
        g2d_rig_free(&sl->rig);
    }
    pic_drop(&sl->front);
    pic_drop(&sl->rest);
    memset(sl, 0, sizeof *sl);
    sl->species = -1;
}

static void rig_drop(void)
{
    int i;

    for (i = 0; g_slots != NULL && i < FRONT_SLOTS; i++) {
        slot_drop(&g_slots[i]);
    }
}

/* The members of a form's front: its sheets' first member and its palette. */
static void rig_members(u16 species, u8 form, int shiny, u32 *block, u32 *pal)
{
    u32 first, count, k;
    int shared;

    *block = (u32)species * RIG_BLOCK;
    *pal = *block + RIG_PAL + (shiny ? 1u : 0u);
    if (form == 0 || personal_forms(species, &first, &count, &shared) != 0 || form >= count) {
        return;
    }
    k = first + form - 1u;
    if (shared) {
        *pal = first >= RIG_MOD_SLOT ? k * RIG_BLOCK + RIG_PAL + (shiny ? 1u : 0u)
                                     : RIG_FORM_PAL + k * 2u + (shiny ? 1u : 0u);
    } else {
        *block = first >= RIG_MOD_SLOT ? k * RIG_BLOCK : RIG_FORMS + k * RIG_BLOCK;
        *pal = *block + RIG_PAL + (shiny ? 1u : 0u);
    }
}

/* The slot of a form's front, loaded if it is not kept (NULL: no such
 * picture; the slot remembers that, so a missing one is not tried again
 * every frame). */
static FrontSlot *rig_use_form(u16 species, u8 form, int shiny)
{
    static u32 gen;
    FrontSlot *sl = NULL;
    u32 block, pal;
    int i;

    if (g_slots == NULL) {
        g_slots = (FrontSlot *)calloc(FRONT_SLOTS, sizeof *g_slots);
        if (g_slots == NULL) {
            return NULL;
        }
        for (i = 0; i < FRONT_SLOTS; i++) {
            g_slots[i].species = -1;
        }
    }
    if (gen != eidos_ui_data_generation()) {
        /* another game's data: its own archive, its own pictures */
        gen = eidos_ui_data_generation();
        rig_drop();
        if (g_rig_arc_state == 1) {
            bw_arc_close(&g_rig_arc);
        }
        g_rig_arc_state = 0;
    }
    g_front_clock++;
    for (i = 0; i < FRONT_SLOTS; i++) {
        FrontSlot *q = &g_slots[i];

        if (q->species == (int)species && q->form == (int)form && q->shiny == shiny) {
            q->used = g_front_clock;
            return q->ok ? q : NULL;
        }
        if (sl == NULL || (q->species < 0 && sl->species >= 0) || ((q->species < 0) == (sl->species < 0) && q->used < sl->used)) {
            sl = q;         /* a free one, else the one asked for longest ago */
        }
    }
    slot_drop(sl);
    sl->species = species;
    sl->form = form;
    sl->shiny = shiny;
    sl->used = g_front_clock;
    if (g_rig_arc_state == 0) {
        g_rig_arc_state = bw_arc_open(&g_rig_arc, RIG_ARCHIVE) == 0 ? 1 : -1;
    }
    if (g_rig_arc_state != 1 || species == 0) {
        return NULL;
    }
    rig_members(species, form, shiny, &block, &pal);
    if (g2d_rig_load(&sl->rig, &g_rig_arc, block, RIG_FRONT) != 0) {
        memset(&sl->rig, 0, sizeof sl->rig);
        return NULL;
    }
    if (g2d_rig_load_palette(&sl->rig, &g_rig_arc, pal) != 0 || sl->rig.nmcr.num_multi_cell == 0) {
        g2d_rig_free(&sl->rig);
        memset(&sl->rig, 0, sizeof sl->rig);
        return NULL;
    }
    sl->ok = 1;
    return sl;
}

/* The player's picture now into `f` (its old picture stays on a failure). */
static int pic_take(FrontPic *f, const G2dRigPlay *play)
{
    const G2dRig *rig = play->rig;
    G2dPose pose;
    u8 *px;
    u32 i, n;

    if (g2d_rig_play_pose(play, &pose) != 0) {
        return -1;
    }
    n = pose.width * pose.height;
    px = (u8 *)malloc((size_t)n * 4u);
    if (px == NULL) {
        g2d_pose_free(&pose);
        return -1;
    }
    for (i = 0; i < n; i++) {
        u8 v = pose.indices[i];
        u8 *d = px + (size_t)i * 4u;

        if (v == 0 || v >= rig->palette.count) {
            d[0] = d[1] = d[2] = d[3] = 0;
            continue;
        }
        d[0] = rig->palette.colors[v].r;
        d[1] = rig->palette.colors[v].g;
        d[2] = rig->palette.colors[v].b;
        d[3] = 255;
    }
    free(f->px);
    f->px = px;
    f->im.w = (int)pose.width;
    f->im.h = (int)pose.height;
    f->im.rgba = px;
    f->ox = pose.ox;
    f->oy = pose.oy;
    g2d_pose_free(&pose);
    return 0;
}

/* The slot's picture at time t (0: the standing one). */
static const FrontPic *slot_pic(FrontSlot *sl, u32 t)
{
    FrontPic *f;

    if (t == 0) {
        f = &sl->rest;
        if (f->px == NULL) {
            G2dRigPlay *play = (G2dRigPlay *)malloc(sizeof *play);

            if (play != NULL) {
                g2d_rig_play_start(play, &sl->rig, 0);
                (void)pic_take(f, play);
                free(play);
            }
        }
    } else {
        u32 at = sl->play_base + sl->play.t;
        int moved = 0;

        f = &sl->front;
        if (!sl->play_on || t < at || t - at > PLAY_GAP) {
            g2d_rig_play_start(&sl->play, &sl->rig, 0);
            sl->play_on = 1;
            sl->play_base = t;
            moved = 1;
        }
        while (sl->play_base + sl->play.t < t) {
            g2d_rig_play_tick(&sl->play);
            moved = 1;
        }
        if (moved || f->px == NULL) {
            (void)pic_take(f, &sl->play);   /* a failure keeps the last frame */
        }
    }
    return f->px != NULL ? f : NULL;
}

const UiImage *ui_mon_front_form_anim(u16 species, u8 form, int shiny, u32 t, int *ox, int *oy)
{
    FrontSlot *sl = rig_use_form(species, form, shiny);
    const FrontPic *f = sl != NULL ? slot_pic(sl, t) : NULL;

    if (f == NULL) {
        return NULL;
    }
    if (ox != NULL) *ox = f->ox;
    if (oy != NULL) *oy = f->oy;
    return &f->im;
}

const UiImage *ui_mon_front_anim(u16 species, int shiny, u32 t, int *ox, int *oy)
{
    return ui_mon_front_form_anim(species, 0, shiny, t, ox, oy);
}

/* The front in its idle loop in the box (x, y, w, h): the largest whole
 * scale at which the loop's first frame fits, that frame's drawn pixels
 * centred and standing on the box's bottom, the later frames placed by
 * the rig's origin so the loop moves about a fixed point. */
/* The standing picture's drawn box, measured once a slot.  0 when it has
 * one. */
static int slot_measure(FrontSlot *sl)
{
    const FrontPic *f;

    if (!sl->measured) {
        int xx, yy, x0, y0, x1 = -1, y1 = -1;

        f = slot_pic(sl, 0);
        if (f == NULL) {
            return -1;
        }
        x0 = f->im.w;
        y0 = f->im.h;
        for (yy = 0; yy < f->im.h; yy++) {
            for (xx = 0; xx < f->im.w; xx++) {
                if (f->im.rgba[((size_t)yy * (size_t)f->im.w + (size_t)xx) * 4 + 3] != 0) {
                    if (xx < x0) x0 = xx;
                    if (xx > x1) x1 = xx;
                    if (yy < y0) y0 = yy;
                    if (yy > y1) y1 = yy;
                }
            }
        }
        if (x1 < x0) {
            return -1;
        }
        sl->measured = 1;
        sl->m_x0 = x0;
        sl->m_y0 = y0;
        sl->m_w = x1 - x0 + 1;
        sl->m_h = y1 - y0 + 1;
        sl->m_ox = f->ox;
        sl->m_oy = f->oy;
    }
    return 0;
}

int ui_mon_front_form_size(u16 species, u8 form, int shiny, int *w, int *h)
{
    FrontSlot *sl = rig_use_form(species, form, shiny);

    if (sl == NULL || slot_measure(sl) != 0) {
        return -1;
    }
    *w = sl->m_w;
    *h = sl->m_h;
    return 0;
}

/* scale 0: the largest whole one that fits, 2 at most */
static void mon_front_draw(EidosUiCtx *c, u16 species, u8 form, int shiny, u32 t, int x, int y, int w, int h, int scale)
{
    FrontSlot *sl = rig_use_form(species, form, shiny);
    const FrontPic *f;
    int k;

    if (sl == NULL || slot_measure(sl) != 0) {
        return;
    }
    k = w / sl->m_w < h / sl->m_h ? w / sl->m_w : h / sl->m_h;
    if (scale > 0) {
        k = scale;
    } else if (k < 1) {
        k = 1;
    } else if (k > 2) {
        k = 2;              /* a large window's bigger box: no giant sprites */
    }
    f = slot_pic(sl, t);
    if (f != NULL) {
        /* the first frame's drawn box at the bottom centre, its origin
         * there; this frame placed by its own origin */
        int gx = x + (w - sl->m_w * k) / 2 + (sl->m_ox - sl->m_x0) * k;
        int gy = y + h - sl->m_h * k + (sl->m_oy - sl->m_y0) * k;

        ui_image(c, gx - f->ox * k, gy - f->oy * k, &f->im, k);
    }
}

void ui_mon_front_form_draw(EidosUiCtx *c, u16 species, u8 form, int shiny, u32 t, int x, int y, int w, int h)
{
    mon_front_draw(c, species, form, shiny, t, x, y, w, h, 0);
}

void ui_mon_front_form_draw_at(EidosUiCtx *c, u16 species, u8 form, int shiny, u32 t, int x, int y, int w, int h, int k)
{
    mon_front_draw(c, species, form, shiny, t, x, y, w, h, k < 1 ? 1 : k);
}

void ui_mon_front_draw(EidosUiCtx *c, u16 species, int shiny, u32 t, int x, int y, int w, int h)
{
    ui_mon_front_form_draw(c, species, 0, shiny, t, x, y, w, h);
}

/* Trainer fronts are the same shape in another archive (rig.py tried
 * a/0/7/2).  Not done: the kit returns NULL. */
const UiImage *ui_trainer_front(u16 trainer_class)
{
    (void)trainer_class;
    return NULL;
}

const UiImage *ui_mon_front(u16 species, u8 form, int shiny)
{
    return ui_mon_front_form_anim(species, form, shiny, 0, NULL, NULL);
}
