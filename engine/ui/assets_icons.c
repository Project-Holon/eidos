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
 * game's POKE_TOOL_CalcGraphicIndex (MON_ICON_* below): species * 2 + 7, or for an alternate
 * form (first + form - 1) * 2 + 1311, with first the u16 at +0x1E of the
 * species' personal record (a/0/1/6) and the form count the byte at +0x20
 * (a form past the count is form 0; bit 7 of the byte at +0x21 says the
 * forms are not drawn separately).  A species a mod adds (715 up to the
 * species limit) has its icon at id * 2 + 7 like the game's, and a mod's
 * form, whose first value is 715 or more, the icon of the slot first + form
 * - 1 (sdk/form_gfx.c).  The second member of a pair is the
 * female graphic and is empty for most species: a female Pokemon has it where it
 * exists, else the first (or only) one (POKE_TOOL_CalcGraphicIndex).  The character member is 0x400 bytes of data from +0x30:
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
 * The walking figures are in assets_sprites.c.  A trainer class's still
 * picture, the Tag Log's small pictures and the detail screen's marks are
 * pictures made of one cell (below).
 */

#include <stdlib.h>
#include "game_addr.h"
#include <string.h>

#include "game_mem.h"
#include "assets.h"
#include "kit.h"
#include "port.h"
#include "g2d.h"
#include "bw_limits.h"
#include "game_numbers.h"

#define ITEM_MAX        627
#define ITEM_TABLE_ADDR GA_ITEM_GFX_MEMBER
#define ICON_PAL_ADDR   GA_ICON_PALETTE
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
static void cell_pictures_drop(void);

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
    cell_pictures_drop();
}

/* 16 colours from an NCLR member (the TTLP data starts 0x28 in). */
static int read_pal16(const u8 *nclr, u32 size, u32 bank, u16 *out)
{
    u32 off = 0x28 + bank * 32, i;

    if (off + 32 > size) {
        return -1;
    }
    for (i = 0; i < 16; i++) {
        out[i] = (u16)le16(nclr + off + i * 2);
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
    lo = le16(tab + item * 4u);
    hi = le16(tab + item * 4u + 2);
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

#define RIBBONS        80
#define RIBBON_COLOURS 6        /* the summary's archive: the ribbons' palette */

const UiImage *ui_ribbon_icon(int no, int member, int bank)
{
    static UiOwned *made[RIBBONS];
    u8 *chr, *pal;
    u32 chr_size = 0, pal_size = 0;
    u16 p16[16];

    if (no < 0 || no >= RIBBONS || bank < 0 || bank > 15) {
        return NULL;
    }
    if (made[no] != NULL) {
        return &made[no]->im;
    }
    chr = ui_arc_member(UI_ARC_SUMMARY, (u32)member, &chr_size);
    pal = ui_arc_member(UI_ARC_SUMMARY, RIBBON_COLOURS, &pal_size);
    if (chr != NULL && pal != NULL && chr_size >= 0x30 + 512 && read_pal16(pal, pal_size, (u32)bank, p16) == 0) {
        made[no] = make_image(ui_decode_4bpp(chr + 0x30, 4, 4, p16, 32, 32), 32, 32);
    }
    free(chr);
    free(pal);
    return made[no] != NULL ? &made[no]->im : NULL;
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
        { UI_ARC_APP, 58, 33, 1, 0, 4, 2 },     /* a special move: the palette's second row
                                                 * (the game's _WazaKindPltOffset: 0, 0, 1) */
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

/* Where the game's counting puts them: an icon is the pair of members
 * FIRST + slot * 2, its palette a row of the table. */
#define MON_ICON_FIRST      7u      /* the member of slot 0 */
#define MON_ICON_LAST       651u    /* the last species number with an icon (650, 651: the eggs) */
#define MON_ICON_EGG        650u    /* the slot of the Egg, Manaphy's Egg behind it */
#define MON_ICON_FORMS      652u    /* the slot of the game's first form */
#define MON_PALETTE_EGG     650u    /* the palette rows of the same */
#define MON_PALETTE_FORMS   652u

/* The form block of a species: first index, count, shared flag. */
static int personal_forms(u16 species, u32 *first, u32 *count, int *shared)
{
    u32 size = 0;
    u8 *rec = ui_arc_member(UI_ARC_PERSONAL, species, &size);

    if (rec == NULL || size < 0x24) {
        free(rec);
        return -1;
    }
    *first = le16(rec + 0x1E);
    *count = rec[0x20];
    *shared = (rec[0x21] >> 7) & 1;
    free(rec);
    return 0;
}

const UiImage *ui_mon_icon(u16 species, u8 form, int gender, int frame)
{
    u32 member, pal_index, first, count;
    int shared, female;
    const u8 *ptab;
    u8 *chr;
    u32 chr_size = 0, bank;
    u16 p16[16];
    UiOwned *o;
    int slot;

    /* 650 and 651: the Egg and Manaphy's Egg; from 715 to the species
     * limit a mod's species */
    if (species == 0 || frame < 0 || frame > 1
        || (species > MON_ICON_LAST && (species < GAME_FIRST_SLOT || species > bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST)))) {
        return NULL;
    }
    member = (u32)species * 2 + MON_ICON_FIRST;
    pal_index = species;
    if (species == 650 || species == 651) {
        member = (MON_ICON_EGG + species - 650u) * 2 + MON_ICON_FIRST;
        pal_index = MON_PALETTE_EGG + species - 650u;
    }
    if (form != 0 && personal_forms(species, &first, &count, &shared) == 0) {
        if (form >= count) {
            form = 0;
        }
        if (!shared && form != 0 && first >= GAME_FIRST_SLOT) {
            member = (first + form - 1u) * 2 + MON_ICON_FIRST;      /* (a mod's form: its slot's icon) */
            pal_index = first + form - 1u;
        } else if (!shared && form != 0) {
            member = (MON_ICON_FORMS + first + form - 1u) * 2 + MON_ICON_FIRST;
            pal_index = MON_PALETTE_FORMS + first + form - 1u;
        }
    }
    female = gender == 1 && ui_arc_member_size(UI_ARC_MON, member + 1u) != 0u;
    member += female ? 1u : 0u;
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
        bank = (ptab != NULL && pal_index < rows) ? (u32)(female ? ptab[pal_index] >> 4 : ptab[pal_index] & 15) : 0;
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
 * A female that looks different has its own sheets, each after the one it
 * takes the place of (member 3 for the front's member 2); the cells, the
 * animation and the palettes are shared (POKEGRA_CalcArcIndex).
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
#define RIG_FEMALE   3u             /* the front's sheet of a female that looks different (empty for most) */
#define RIG_PAL      18u
#define RIG_FORMS    0x32F0u        /* the game's first form picture: slot 652 */
#define RIG_FORM_PAL 0x37ADu        /* the game's palettes of colour-only forms */
#define RIG_MOD_SLOT GAME_FIRST_SLOT    /* a mod's slots start here */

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
    int        species, form, gender, shiny, ok;    /* species -1: free */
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
static FrontSlot *rig_use_form(u16 species, u8 form, int gender, int shiny)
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

        if (q->species == (int)species && q->form == (int)form && q->gender == gender && q->shiny == shiny) {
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
    sl->gender = gender;
    sl->shiny = shiny;
    sl->used = g_front_clock;
    if (g_rig_arc_state == 0) {
        g_rig_arc_state = bw_arc_open(&g_rig_arc, RIG_ARCHIVE) == 0 ? 1 : -1;
    }
    if (g_rig_arc_state != 1 || species == 0) {
        return NULL;
    }
    rig_members(species, form, shiny, &block, &pal);
    if ((gender & UI_MON_BACK) != 0) {
        block += RIG_FRONT;             /* the back's members stand behind the front's */
        gender &= ~UI_MON_BACK;
    }
    if (g2d_rig_load(&sl->rig, &g_rig_arc, block, RIG_FRONT) != 0) {
        memset(&sl->rig, 0, sizeof sl->rig);
        return NULL;
    }
    if (gender == 1) {
        /* (none for most species: the sheet both share stays) */
        (void)g2d_rig_load_sheet(&sl->rig, &g_rig_arc, block + RIG_FEMALE);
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

const UiImage *ui_mon_front_at(u16 species, int gender, u32 tick, int *ground)
{
    FrontSlot *sl = rig_use_form(species, 0, gender, 0);
    G2dRigPlay *play;
    int ok;

    if (sl == NULL || tick == 0u) {
        return sl != NULL ? ui_mon_front_form_anim(species, 0, gender, 0, 0, NULL, ground) : NULL;
    }
    play = (G2dRigPlay *)malloc(sizeof *play);
    if (play == NULL) {
        return NULL;
    }
    g2d_rig_play_start(play, &sl->rig, 0);
    while (tick-- > 0u) {
        g2d_rig_play_tick(play);
    }
    sl->play_on = 0;                    /* (the running animation's picture gives its place) */
    ok = pic_take(&sl->front, play) == 0;
    free(play);
    *ground = sl->front.oy;
    return ok ? &sl->front.im : NULL;
}

const UiImage *ui_mon_front_form_anim(u16 species, u8 form, int gender, int shiny, u32 t, int *ox, int *oy)
{
    FrontSlot *sl = rig_use_form(species, form, gender, shiny);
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
    return ui_mon_front_form_anim(species, 0, 0, shiny, t, ox, oy);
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

int ui_mon_front_form_size(u16 species, u8 form, int gender, int shiny, int *w, int *h)
{
    FrontSlot *sl = rig_use_form(species, form, gender, shiny);

    if (sl == NULL || slot_measure(sl) != 0) {
        return -1;
    }
    *w = sl->m_w;
    *h = sl->m_h;
    return 0;
}

const UiImage *ui_mon_front_form_stand(u16 species, u8 form, int gender, int shiny, u32 t, int *dx, int *dy, int *w, int *h)
{
    FrontSlot *sl = rig_use_form(species, form, gender, shiny);
    const FrontPic *f;

    if (sl == NULL || slot_measure(sl) != 0 || (f = slot_pic(sl, t)) == NULL) {
        return NULL;
    }
    *w = sl->m_w;
    *h = sl->m_h;
    *dx = sl->m_ox - sl->m_x0 - sl->m_w / 2 - f->ox;
    *dy = sl->m_oy - sl->m_y0 - sl->m_h - f->oy;
    return &f->im;
}

/* scale 0: the largest whole one that fits, 2 at most */
static void mon_front_draw(EidosUiCtx *c, u16 species, u8 form, int gender, int shiny, u32 t, int x, int y, int w, int h, int scale)
{
    FrontSlot *sl = rig_use_form(species, form, gender, shiny);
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

void ui_mon_front_form_draw(EidosUiCtx *c, u16 species, u8 form, int gender, int shiny, u32 t, int x, int y, int w, int h)
{
    mon_front_draw(c, species, form, gender, shiny, t, x, y, w, h, 0);
}

void ui_mon_front_form_draw_at(EidosUiCtx *c, u16 species, u8 form, int gender, int shiny, u32 t, int x, int y, int w, int h, int k)
{
    mon_front_draw(c, species, form, gender, shiny, t, x, y, w, h, k < 1 ? 1 : k);
}

/* ------------------------------------------------------------------ */
/* Pictures made of one cell                                           */
/* ------------------------------------------------------------------ */

/* One cell of a cell bank as a picture the size of the cell's own box: its
 * OBJs from the last (the farthest back) to the first, each a run of 4-bit
 * tiles from its tile number (one-dimensional mapping, 1 << shift tiles a
 * number), in the palette row it names past `row0`. */
static UiOwned *cell_image(const G2dNcgr *g, const G2dCell *cell, const G2dPalette *pal, u32 shift, u32 row0)
{
    int o, x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20), w, h;
    u8 *rgba;

    for (o = 0; o < cell->num_oam; o++) {
        const G2dOam *oam = &cell->oams[o];

        x0 = oam->x < x0 ? oam->x : x0;
        y0 = oam->y < y0 ? oam->y : y0;
        x1 = oam->x + (int)oam->w > x1 ? oam->x + (int)oam->w : x1;
        y1 = oam->y + (int)oam->h > y1 ? oam->y + (int)oam->h : y1;
    }
    w = x1 - x0;
    h = y1 - y0;
    if (cell->num_oam == 0 || w <= 0 || h <= 0 || w > 256 || h > 256 || g->tile_data == NULL) {
        return NULL;
    }
    rgba = (u8 *)calloc((size_t)w * (size_t)h, 4);
    if (rgba == NULL) {
        return NULL;
    }
    for (o = cell->num_oam - 1; o >= 0; o--) {
        const G2dOam *oam = &cell->oams[o];
        u32 tx, ty;

        for (ty = 0; ty < oam->h / 8u; ty++) {
            for (tx = 0; tx < oam->w / 8u; tx++) {
                u32 t = (((u32)oam->tile_idx << shift) + ty * (oam->w / 8u) + tx) * 32u;
                int px, py;

                if (t + 32u > g->tile_data_size) {
                    continue;
                }
                for (py = 0; py < 8; py++) {
                    for (px = 0; px < 8; px++) {
                        u8 bb = g->tile_data[t + (u32)py * 4u + (u32)px / 2u];
                        u8 v = (px & 1) ? (u8)(bb >> 4) : (u8)(bb & 15);
                        int sx = (int)tx * 8 + px, sy = (int)ty * 8 + py, dx, dy;
                        u32 ci = (row0 + (u32)oam->pal) * 16u + v;
                        u8 *d;

                        if (v == 0 || ci >= pal->count) {
                            continue;
                        }
                        dx = oam->x - x0 + (oam->hflip ? (int)oam->w - 1 - sx : sx);
                        dy = oam->y - y0 + (oam->vflip ? (int)oam->h - 1 - sy : sy);
                        d = rgba + ((size_t)dy * (size_t)w + (size_t)dx) * 4u;
                        d[0] = pal->colors[ci].r;
                        d[1] = pal->colors[ci].g;
                        d[2] = pal->colors[ci].b;
                        d[3] = 255;
                    }
                }
            }
        }
    }
    return make_image(rgba, w, h);
}

/* A member of the archive at `path`, unpacked when it is packed; the caller frees it. */
static u8 *path_member(const char *path, u32 member, u32 *size)
{
    BwArcFile f;
    u8 *d;

    *size = 0;
    if (bw_arc_open(&f, path) != 0) {
        return NULL;
    }
    d = g2d_arc_member(&f, member, size);
    bw_arc_close(&f);
    return d;
}

u8 *ui_path_member(const char *path, u32 member, u32 *size)
{
    return path_member(path, member, size);
}

/* The picture of cell `cell_no` (or, with an animation, of the first frame
 * of its sequence `seq`) from three or four members a caller read.
 * mapped: the bank's own mapping says how many tiles a tile number counts. */
static UiOwned *members_image(const u8 *chr, u32 cs, const u8 *cer, u32 es, const u8 *clr, u32 ps, const u8 *anr, u32 as,
                              u32 seq, u32 cell_no, u32 row0, int mapped)
{
    G2dNcgr g;
    G2dNcer e;
    G2dNanr a;
    G2dPalette pal;
    UiOwned *o = NULL;
    int have_g = 0, have_e = 0, have_a = 0;

    memset(&pal, 0, sizeof pal);
    if (chr != NULL && g2d_ncgr_parse(&g, chr, cs) == 0) {
        have_g = 1;
    } else if (chr != NULL && cs > 0x30 && memcmp(chr, "RGCN", 4) == 0 && memcmp(chr + 0x10, "RAHC", 4) == 0) {
        /* a trainer's characters: the file and its block give the size of a larger sheet than the member holds
         * (0x2020 for 3200 bytes of tiles), which the game never checks.  The tiles are the ones there are */
        u32 n = (u32)chr[0x28] | ((u32)chr[0x29] << 8) | ((u32)chr[0x2A] << 16) | ((u32)chr[0x2B] << 24);

        memset(&g, 0, sizeof g);
        g.tile_data = chr + 0x30;
        g.tile_data_size = n < cs - 0x30 ? n : cs - 0x30;
        g.bytes_per_tile = 32;
        g.pixel_fmt = G2D_NCGR_FMT_4BPP;
        g.sentinel_dims = 1;
        have_g = 2;                     /* nothing of it to free */
    }
    if (have_g && cer != NULL && clr != NULL
        && (have_e = g2d_ncer_parse(&e, cer, es) == 0) != 0 && g2d_palette_append_nclr(&pal, clr, ps) == 0) {
        if (anr != NULL && (have_a = g2d_nanr_parse(&a, anr, as) == 0) != 0) {
            G2dFrame fr;

            cell_no = g2d_nanr_frame_data(&a, seq, 0, &fr) == 0 ? fr.cell_idx : e.num_cells;
        }
        if (cell_no < e.num_cells) {
            o = cell_image(&g, &e.cells[cell_no], &pal, mapped && e.mapping_type <= 3u ? e.mapping_type : 0u, row0);
        }
    }
    if (have_g == 1) {
        g2d_ncgr_free(&g);
    }
    if (have_e) {
        g2d_ncer_free(&e);
    }
    if (have_a) {
        g2d_nanr_free(&a);
    }
    g2d_palette_free(&pal);
    return o;
}

const UiImage *ui_member_cell(const char *path, u32 chr, u32 pal, u32 bank, u32 cell, u32 row)
{
    u32 cs, ps, es;
    u8 *c = path_member(path, chr, &cs), *p = path_member(path, pal, &ps), *e = path_member(path, bank, &es);
    UiOwned *o = members_image(c, cs, e, es, p, ps, NULL, 0, 0, cell, row, 1);

    free(c);
    free(p);
    free(e);
    return o != NULL ? &o->im : NULL;
}

const UiImage *ui_member_tiles(const char *path, u32 chr, u32 pal, u32 row, u32 first, int wide, int high)
{
    return ui_member_tiles_own(path, chr, pal, row, first, wide, high, NULL, 0);
}

const UiImage *ui_member_tiles_own(const char *path, u32 chr, u32 pal, u32 row, u32 first, int wide, int high,
                                   const u16 *own, u32 own_n)
{
    u32 cs, ps, i;
    u8 *c = path_member(path, chr, &cs), *p = path_member(path, pal, &ps), *px = NULL;
    G2dNcgr g;
    G2dPalette colours;

    memset(&colours, 0, sizeof colours);
    if (c != NULL && p != NULL && g2d_ncgr_parse(&g, c, cs) == 0) {
        const u32 need = (first + (u32)wide * (u32)high) * 32u;

        if (g2d_palette_append_nclr(&colours, p, ps) == 0 && g.tile_data_size >= need && colours.count >= row * 16u + 16u) {
            u16 pal16[16];

            for (i = 0; i < 16u; i++) {
                pal16[i] = (u16)((colours.colors[row * 16u + i].r >> 3) | ((colours.colors[row * 16u + i].g >> 3) << 5)
                                 | ((colours.colors[row * 16u + i].b >> 3) << 10));
            }
            for (i = 0; i < own_n && i < 15u; i++) {
                pal16[i + 1u] = own[i];
            }
            px = ui_decode_4bpp(g.tile_data + first * 32u, wide, high, pal16, wide * 8, high * 8);
        }
        g2d_ncgr_free(&g);
    }
    g2d_palette_free(&colours);
    free(c);
    free(p);
    {
        UiOwned *o = px != NULL ? make_image(px, wide * 8, high * 8) : NULL;

        return o != NULL ? &o->im : NULL;
    }
}

void ui_picture_free(const UiImage *im)
{
    if (im != NULL) {
        free((void *)im->rgba);
        free((void *)im);               /* (UiOwned's first field) */
    }
}

/*
 * A trainer class's still picture, the one the game's 2D screens show
 * (POKEGRA_LoadTrainerGraphics, src/game/arm9/pokegra.c): archive a/0/7/2,
 * eight members a class from the game's own index (member 0 the characters,
 * packed; member 7 the palette), laid out by the cell every such picture
 * shares, a/0/8/3 member 0xA6 (APP_ICON_GetBallAnimFileId(0)).  The last
 * few classes asked for are kept.
 */
extern u32 POKEGRA_GetTrainerCgrArcIndex(u32 trType, u32 flags) __attribute__((weak));
extern u32 POKEGRA_GetTrainerPalArcIndex(u32 trType, u32 flags) __attribute__((weak));

#define TRAINER_KEPT 10     /* a page may ask for nine in a frame (the Gym Leaders and the player) */

static struct {
    int used;
    u16 cls;
    u32 age;
    UiOwned *im;
} g_trainer[TRAINER_KEPT];
static u32 g_trainer_age;

const UiImage *ui_trainer_front(u16 trainer_class)
{
    u8 *chr, *clr, *cer;
    u32 cs = 0, ps = 0, es = 0;
    int i, at = -1;

    for (i = 0; i < TRAINER_KEPT; i++) {
        if (g_trainer[i].used && g_trainer[i].cls == trainer_class) {
            g_trainer[i].age = ++g_trainer_age;
            return g_trainer[i].im != NULL ? &g_trainer[i].im->im : NULL;
        }
    }
    for (i = 0; i < TRAINER_KEPT; i++) {
        /* a free place, else the one asked for longest ago */
        if (!g_trainer[i].used) {
            at = i;
            break;
        }
        if (at < 0 || g_trainer[i].age < g_trainer[at].age) {
            at = i;
        }
    }
    if (POKEGRA_GetTrainerCgrArcIndex == NULL || POKEGRA_GetTrainerPalArcIndex == NULL) {
        return NULL;
    }
    free_images(&g_trainer[at].im, 1);
    g_trainer[at].used = 1;
    g_trainer[at].cls = trainer_class;
    g_trainer[at].age = ++g_trainer_age;
    chr = path_member("a/0/7/2", POKEGRA_GetTrainerCgrArcIndex(trainer_class, 0), &cs);
    clr = path_member("a/0/7/2", POKEGRA_GetTrainerPalArcIndex(trainer_class, 0), &ps);
    cer = ui_arc_member(UI_ARC_APP, 0xA6, &es);
    g_trainer[at].im = members_image(chr, cs, cer, es, clr, ps, NULL, 0, 0, 0, 0, 0);
    free(chr);
    free(clr);
    free(cer);
    return g_trainer[at].im != NULL ? &g_trainer[at].im->im : NULL;
}

/*
 * The Tag Log's pictures.  A passer-by's small picture, one of the sixteen
 * looks (eight a sex): a/0/3/2 members 0x31 to 0x40, 32 x 32, in row `row`
 * of the palette in member 0 (the game's table of a row a look, ov032
 * d_021F3541, which the caller reads).  A mark of the detail screen: the
 * first frame of sequence `seq` of a/1/7/3 members 24 to 27 (0 and 1 a
 * battle's marks, 2 to 6 the research ranks 1 to 5).
 */
static UiOwned *g_beacon_icon[16];
static u8       g_beacon_icon_row[16];
static UiOwned *g_beacon_mark[8];
static u8       g_beacon_mark_tried[8];

const UiImage *ui_beacon_icon(int look, int row)
{
    u8 *chr, *pal;
    u32 cs = 0, ps = 0;
    u16 p16[16];

    if (look < 0 || look >= 16 || row < 0 || row >= 16) {
        return NULL;
    }
    if (g_beacon_icon[look] != NULL && g_beacon_icon_row[look] == (u8)row) {
        return &g_beacon_icon[look]->im;
    }
    free_images(&g_beacon_icon[look], 1);
    g_beacon_icon_row[look] = (u8)row;
    chr = ui_arc_member(UI_ARC_WALK2, 0x31u + (u32)look, &cs);
    pal = ui_arc_member(UI_ARC_WALK2, 0, &ps);
    if (chr != NULL && pal != NULL && cs >= 0x30 + 512 && read_pal16(pal, ps, (u32)row, p16) == 0) {
        g_beacon_icon[look] = make_image(ui_decode_4bpp(chr + 0x30, 4, 4, p16, 32, 32), 32, 32);
    }
    free(chr);
    free(pal);
    return g_beacon_icon[look] != NULL ? &g_beacon_icon[look]->im : NULL;
}

const UiImage *ui_beacon_mark(int seq)
{
    u8 *chr, *clr, *cer, *anr;
    u32 cs = 0, ps = 0, es = 0, as = 0;

    if (seq < 0 || seq >= 8) {
        return NULL;
    }
    if (g_beacon_mark_tried[seq]) {
        return g_beacon_mark[seq] != NULL ? &g_beacon_mark[seq]->im : NULL;
    }
    g_beacon_mark_tried[seq] = 1;
    clr = path_member("a/1/7/3", 24, &ps);
    chr = path_member("a/1/7/3", 25, &cs);
    cer = path_member("a/1/7/3", 26, &es);
    anr = path_member("a/1/7/3", 27, &as);
    g_beacon_mark[seq] = members_image(chr, cs, cer, es, clr, ps, anr, as, (u32)seq, 0, 0, 0);
    free(chr);
    free(clr);
    free(cer);
    free(anr);
    return g_beacon_mark[seq] != NULL ? &g_beacon_mark[seq]->im : NULL;
}

/*
 * The pictures a page asks for by sequence and frame (kit.h
 * ui_cell_picture), kept by what they are.
 */
#define CELL_KEPT 96

/* A cell stretched by (sx, sy) (4096: its own size) about its sprite's
 * place, each piece as the DS's rotating and scaling OBJ shows it: its
 * middle moved, its pixels picked by the inverse (8.8 fixed point) in a box
 * of twice its size. */
static UiOwned *cell_image_scaled(const G2dNcgr *g, const G2dCell *cell, const G2dPalette *pal, u32 shift, s32 sx, s32 sy, int *ox,
                                  int *oy)
{
    const int half = 128;
    const u32 whole = g->bytes_per_tile == 64u;     /* a byte a pixel, the whole palette */
    int o, x0 = 2 * half, y0 = 2 * half, x1 = -1, y1 = -1, x, y, w, h;
    s32 pa, pd;
    u8 *big, *rgba;

    if (sx <= 0 || sy <= 0 || g->tile_data == NULL || (big = (u8 *)calloc((size_t)(4 * half * half), 4)) == NULL) {
        return NULL;
    }
    pa = (s32)(256 * 4096 / sx);
    pd = (s32)(256 * 4096 / sy);
    for (o = cell->num_oam - 1; o >= 0; o--) {
        const G2dOam *oam = &cell->oams[o];
        int ow = (int)oam->w, oh = (int)oam->h;
        int cx = (int)(((s64)(2 * oam->x + ow) * sx) >> 13), cy = (int)(((s64)(2 * oam->y + oh) * sy) >> 13);

        for (y = -oh; y < oh; y++) {
            for (x = -ow; x < ow; x++) {
                int tx = ((x * pa) >> 8) + ow / 2, ty = ((y * pd) >> 8) + oh / 2, px, py;
                u32 t, ci;
                u8 bb, v, *d;

                if (tx < 0 || ty < 0 || tx >= ow || ty >= oh) {
                    continue;
                }
                px = oam->hflip ? ow - 1 - tx : tx;
                py = oam->vflip ? oh - 1 - ty : ty;
                t = ((u32)oam->tile_idx << shift) * 32u + ((u32)(py / 8) * (oam->w / 8u) + (u32)(px / 8)) * (32u << whole);
                if (t + (32u << whole) > g->tile_data_size) {
                    continue;
                }
                if (whole) {
                    v = g->tile_data[t + (u32)(py & 7) * 8u + (u32)(px & 7)];
                    ci = v;
                } else {
                    bb = g->tile_data[t + (u32)(py & 7) * 4u + (u32)(px & 7) / 2u];
                    v = (px & 1) ? (u8)(bb >> 4) : (u8)(bb & 15);
                    ci = (u32)oam->pal * 16u + v;
                }
                if (v == 0 || (pal->count != 0 && ci >= pal->count) || half + cx + x < 0 || half + cx + x >= 2 * half || half + cy + y < 0
                    || half + cy + y >= 2 * half) {
                    continue;
                }
                d = big + ((size_t)(half + cy + y) * (size_t)(2 * half) + (size_t)(half + cx + x)) * 4u;
                if (pal->count == 0) {
                    d[0] = (u8)ci;
                    d[1] = d[2] = 0;
                } else {
                    d[0] = pal->colors[ci].r;
                    d[1] = pal->colors[ci].g;
                    d[2] = pal->colors[ci].b;
                }
                d[3] = 255;
                x0 = half + cx + x < x0 ? half + cx + x : x0;
                y0 = half + cy + y < y0 ? half + cy + y : y0;
                x1 = half + cx + x > x1 ? half + cx + x : x1;
                y1 = half + cy + y > y1 ? half + cy + y : y1;
            }
        }
    }
    w = x1 - x0 + 1;
    h = y1 - y0 + 1;
    rgba = x1 >= x0 ? (u8 *)malloc((size_t)w * (size_t)h * 4u) : NULL;
    if (rgba == NULL) {
        free(big);
        return NULL;
    }
    for (y = 0; y < h; y++) {
        memcpy(rgba + (size_t)y * (size_t)w * 4u, big + ((size_t)(y0 + y) * (size_t)(2 * half) + (size_t)x0) * 4u, (size_t)w * 4u);
    }
    free(big);
    *ox = x0 - half;
    *oy = y0 - half;
    return make_image(rgba, w, h);
}

static struct {
    const char *path;
    s16 chr, clr, cer, anr, seq, frame;
    s32 zoom;
    s16 ox, oy;
    u8 used;
    UiOwned *im;
} g_cell[CELL_KEPT];
static int g_cell_next;

int ui_cell_frame(const UiSheet *sheet, int seq, u32 age)
{
    /* the sequences last asked for: they point into the file */
    static struct { const char *path; int anr; u8 *file; G2dNanr a; int ok; } last;
    u32 size = 0;

    if (last.path == NULL || last.anr != sheet->anr || strcmp(last.path, sheet->path) != 0) {
        if (last.ok) {
            g2d_nanr_free(&last.a);
        }
        free(last.file);
        last.path = sheet->path;
        last.anr = sheet->anr;
        last.file = path_member(sheet->path, (u32)sheet->anr, &size);
        last.ok = last.file != NULL && g2d_nanr_parse(&last.a, last.file, size) == 0;
    }
    return last.ok && seq >= 0 && seq < (int)last.a.num_sequences ? (int)g2d_nanr_frame_at_time(&last.a, (u32)seq, age) : 0;
}

const UiImage *ui_cell_picture(const UiSheet *sheet, int seq, int frame, s32 zoom, int *ox, int *oy)
{
    const char *path = sheet->path;
    const int chr = sheet->chr, clr = sheet->clr, cer = sheet->cer, anr = sheet->anr;
    u8 *dc, *dp, *de, *da;
    u32 cs = 0, ps = 0, es = 0, as = 0, cell = 0;
    G2dNcer e;
    G2dNanr a;
    G2dFrame fr;
    int i, o;

    for (i = 0; i < CELL_KEPT; i++) {
        if (g_cell[i].used && g_cell[i].chr == chr && g_cell[i].clr == clr && g_cell[i].cer == cer && g_cell[i].anr == anr
            && g_cell[i].seq == seq && g_cell[i].frame == frame && g_cell[i].zoom == zoom && strcmp(g_cell[i].path, path) == 0) {
            break;
        }
    }
    if (i == CELL_KEPT) {
        i = g_cell_next;
        g_cell_next = (g_cell_next + 1) % CELL_KEPT;
        free_images(&g_cell[i].im, 1);
        g_cell[i].used = 1;
        g_cell[i].path = path;
        g_cell[i].chr = (s16)chr;
        g_cell[i].clr = (s16)clr;
        g_cell[i].cer = (s16)cer;
        g_cell[i].anr = (s16)anr;
        g_cell[i].seq = (s16)seq;
        g_cell[i].frame = (s16)frame;
        g_cell[i].zoom = zoom;
        dc = path_member(path, (u32)chr, &cs);
        dp = clr >= 0 ? path_member(path, (u32)clr, &ps) : NULL;
        de = path_member(path, (u32)cer, &es);
        da = path_member(path, (u32)anr, &as);
        if (de != NULL && da != NULL && g2d_nanr_parse(&a, da, as) == 0) {
            if (g2d_nanr_frame_data(&a, (u32)seq, (u32)frame, &fr) == 0 && g2d_ncer_parse(&e, de, es) == 0) {
                cell = fr.cell_idx;
                if (cell < e.num_cells && e.cells[cell].num_oam > 0) {
                    G2dNcgr g;
                    G2dPalette pal;
                    int x0 = 0, y0 = 0;

                    for (o = 0; o < e.cells[cell].num_oam; o++) {
                        /* a mirrored piece stands where the file says (the
                         * reader moves it, for a sprite mirrored whole) */
                        G2dOam *m = &e.cells[cell].oams[o];

                        m->x = m->hflip ? -m->x - (s32)m->w : m->x;
                        m->y = m->vflip ? -m->y - (s32)m->h : m->y;
                    }
                    memset(&pal, 0, sizeof pal);
                    if (dc != NULL && (dp != NULL || clr < 0) && g2d_ncgr_parse(&g, dc, cs) == 0) {
                        if (clr < 0 || g2d_palette_append_nclr(&pal, dp, ps) == 0) {
                            g_cell[i].im = cell_image_scaled(&g, &e.cells[cell], &pal,
                                                             e.mapping_type >= 1u && e.mapping_type <= 3u ? e.mapping_type : 0u,
                                                             (s32)(((s64)fr.sx * zoom) >> 12), (s32)(((s64)fr.sy * zoom) >> 12), &x0, &y0);
                        }
                        g2d_palette_free(&pal);
                        g2d_ncgr_free(&g);
                    }
                    g_cell[i].ox = (s16)(x0 + fr.px);
                    g_cell[i].oy = (s16)(y0 + fr.py);
                }
                g2d_ncer_free(&e);
            }
            g2d_nanr_free(&a);
        }
        free(dc);
        free(dp);
        free(de);
        free(da);
    }
    if (ox != NULL) {
        *ox = g_cell[i].ox;
    }
    if (oy != NULL) {
        *oy = g_cell[i].oy;
    }
    return g_cell[i].im != NULL ? &g_cell[i].im->im : NULL;
}

static u16 g_letter[16];
static int g_letter_ok;

u32 ui_text_colour(int index)
{
    if (!g_letter_ok) {
        u32 ps = 0;
        u8 *pal = path_member("a/0/2/3", 5, &ps);

        if (pal == NULL || read_pal16(pal, ps, 0, g_letter) != 0) {
            memset(g_letter, 0xFF, sizeof g_letter);
        }
        free(pal);
        g_letter_ok = 1;
    }
    {
        u32 c = g_letter[index & 15];

        return ((c & 31u) * 255u / 31u) << 16 | (((c >> 5) & 31u) * 255u / 31u) << 8 | (((c >> 10) & 31u) * 255u / 31u);
    }
}

static void cell_pictures_drop(void)
{
    int i;

    g_letter_ok = 0;
    for (i = 0; i < CELL_KEPT; i++) {
        free_images(&g_cell[i].im, 1);
        g_cell[i].used = 0;
    }
    for (i = 0; i < TRAINER_KEPT; i++) {
        free_images(&g_trainer[i].im, 1);
        g_trainer[i].used = 0;
    }
    free_images(g_beacon_icon, 16);
    free_images(g_beacon_mark, 8);
    memset(g_beacon_mark_tried, 0, sizeof g_beacon_mark_tried);
}

const UiImage *ui_mon_front(u16 species, u8 form, int gender, int shiny)
{
    return ui_mon_front_form_anim(species, form, gender, shiny, 0, NULL, NULL);
}

u8 *ui_arc_member_unpacked(int slot, u32 member, u32 *size)
{
    u32 n = 0, plain_n = 0;
    u8 *packed = ui_arc_member(slot, member, &n), *plain;

    if (packed == NULL) {
        return NULL;
    }
    plain = g2d_decompress(packed, n, &plain_n);
    if (plain == NULL) {
        *size = n;
        return packed;
    }
    free(packed);
    *size = plain_n;
    return plain;
}

UiImage ui_arc_screen(int slot, u32 chars, u32 screen, u32 palette, int w, int h)
{
    return ui_arc_screen_row(slot, chars, screen, palette, w, h, 0);
}

UiImage ui_arc_screen_row(int slot, u32 chars, u32 screen, u32 palette, int w, int h, int row)
{
    u32 cs = 0, ss = 0, ps = 0, x, y;
    u8 *chr = ui_arc_member_unpacked(slot, chars, &cs), *scr = ui_arc_member_unpacked(slot, screen, &ss),
       *pal = ui_arc_member_unpacked(slot, palette, &ps);
    G2dNcgr ncgr;
    G2dNscr nscr;
    G2dPalette colors = { NULL, 0 };
    const int have_g = chr != NULL && g2d_ncgr_parse(&ncgr, chr, cs) == 0;
    const int have_s = scr != NULL && g2d_nscr_parse(&nscr, scr, ss) == 0;
    UiImage im = { 0, 0, NULL };

    if (have_g && have_s && pal != NULL && g2d_palette_append_nclr(&colors, pal, ps) == 0 && (ncgr.bytes_per_tile == 64 || ncgr.bytes_per_tile == 32)) {
        im.rgba = calloc((size_t)w * (size_t)h, 4);
        im.w = w;
        im.h = h;
    }
    for (y = 0; im.rgba != NULL && y < (u32)h / 8u && y < nscr.tiles_high; y++) {
        for (x = 0; x < (u32)w / 8u && x < nscr.tiles_wide; x++) {
            /* a screen of 64 x 32 tiles holds its left half first, as the DS's own memory does */
            const u16 e = nscr.entries[nscr.tiles_wide == 64u && nscr.tiles_high == 32u ? x / 32u * 1024u + y * 32u + x % 32u
                                                                                       : y * nscr.tiles_wide + x];
            const u32 bank = ncgr.bytes_per_tile == 32 ? 16u * (G2D_SCR_PAL(e) + (u32)row) : 0;
            u8 px[64];
            u32 i;

            g2d_bg_tile(&ncgr, G2D_SCR_TILE(e), G2D_SCR_HFLIP(e), G2D_SCR_VFLIP(e), px);
            for (i = 0; i < 64; i++) {
                u8 *q = (u8 *)im.rgba + ((size_t)(y * 8 + i / 8) * (u32)w + x * 8 + i % 8) * 4;

                if (bank + px[i] < colors.count) {
                    q[0] = colors.colors[bank + px[i]].r;
                    q[1] = colors.colors[bank + px[i]].g;
                    q[2] = colors.colors[bank + px[i]].b;
                    q[3] = px[i] != 0 ? 255 : 0;
                }
            }
        }
    }
    if (have_g) {
        g2d_ncgr_free(&ncgr);
    }
    if (have_s) {
        g2d_nscr_free(&nscr);
    }
    g2d_palette_free(&colors);
    free(chr);
    free(scr);
    free(pal);
    return im;
}
