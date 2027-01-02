/*
 * sdk/battle_held_bg.c -- the background a battle view holds behind the
 * Pokemon (battle_held_bg.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_held_bg.h"
#include "dsmem.h"
#include "input.h"
#include "port.h"
#include "../engine/g2d/g2d.h"

#define HELD_ARCHIVE  "a/0/9/5"
#define HELD_COLORS   128u
#define HELD_CELLS    4096u
#define FILE_MAX      0x20000

/* btlv_effect.c's work: gBtlvEff, the field in it, its hidden bit and the
 * colour a script blends it towards (BtlvField.palFade) */
#define DS_GBTLVEFF   0x0220AF20u
#define EFF_FIELD     0x198u
#define FIELD_LEVEL   0x062u            /* u8, 0 to 16 */
#define FIELD_COLOR   0x066u            /* u16, BGR555 */
#define FIELD_HIDDEN  0x068u            /* u32, bit 0 */

typedef struct Held {
    u8  tiles[G2D_HELD_TILES_SIZE];
    u16 map[HELD_CELLS];
    u16 colors[HELD_COLORS];
    int file, one_screen;
    int scroll_x, scroll_y;
    u32 since;                          /* the frame its movement began on */
} Held;

/* Two, so that a frame on its way to the screen keeps the one it was made
 * with while the next is read in. */
static Held *g_sets[2];
static Held *g_held;

static u16 le16(const u8 *p) { return (u16)(p[0] | p[1] << 8); }
static u32 le32(const u8 *p) { return le16(p) | (u32)le16(p + 2) << 16; }

/* The section `tag` (as the file spells it) of a 2D file, past its header:
 * its size in *n, NULL when the file has none. */
static const u8 *section(const u8 *d, u32 size, const char *tag, u32 *n)
{
    u32 at, k, count;

    if (d == NULL || size < 16u) {
        return NULL;
    }
    at = le16(d + 12);
    count = le16(d + 14);
    for (k = 0; k < count && at + 8u <= size; k++) {
        const u32 len = le32(d + at + 4);

        if (len < 8u || len > size - at) {
            return NULL;
        }
        if (memcmp(d + at, tag, 4) == 0) {
            *n = len - 8u;
            return d + at + 8;
        }
        at += len;
    }
    return NULL;
}

static u8 *read_file(BwArcFile *arc, u32 id, u32 *n)
{
    const long size = id < arc->count ? bw_arc_member_size(arc, id) : -1;
    u8 *d = size > 0 && size <= FILE_MAX ? (u8 *)malloc((size_t)size) : NULL;

    if (d != NULL && bw_arc_read_member(arc, id, d, (u32)size) != size) {
        free(d);
        d = NULL;
    }
    *n = d != NULL ? (u32)size : 0u;
    return d;
}

/* The map entry of cell (col, row) of a 64 x 64 map in the hardware's order. */
static u32 cell(u32 col, u32 row)
{
    return (row / 32u * 2u + col / 32u) * 1024u + (row % 32u) * 32u + col % 32u;
}

/* Whether the right half has a column of a screen's height with nothing
 * drawn, as g2d_hw_main_bg_one_screen asks of a move's background. */
static int one_screen(const Held *h)
{
    u32 col, row, k;

    for (col = 32; col < 64u; col++) {
        for (row = 0; row < 24u; row++) {
            const u8 *t = h->tiles + (h->map[cell(col, row)] & 0x3FFu) * 32u;

            for (k = 0; k < 32u && t[k] == 0u; k++) {
            }
            if (k < 32u) {
                break;
            }
        }
        if (row == 24u) {
            return 1;
        }
    }
    return 0;
}

/* The three files into `h`: NULL, or what is wrong with them. */
static const char *build(Held *h, const u8 *scr, u32 scr_n, const u8 *chr, u32 chr_n, const u8 *pal, u32 pal_n)
{
    u32 n, w, hgt, col, row, i;
    const u8 *s = section(scr, scr_n, "NRCS", &n);

    if (s == NULL || n < 12u) {
        return "its first file is not a screen map (NSCR)";
    }
    w = le16(s) / 8u;
    hgt = le16(s + 2) / 8u;
    if ((w != 32u && w != 64u) || (hgt != 32u && hgt != 64u) || n - 12u < w * hgt * 2u) {
        return "its map is not 256 or 512 pixels wide and high";
    }
    for (row = 0; row < 64u; row++) {
        for (col = 0; col < 64u; col++) {
            const u32 c = col % w, r = row % hgt;
            const u32 at = (r / 32u * (w / 32u) + c / 32u) * 1024u + (r % 32u) * 32u + c % 32u;

            h->map[cell(col, row)] = le16(s + 12 + at * 2u);
        }
    }
    s = section(chr, chr_n, "RAHC", &n);
    if (s == NULL || n < 24u) {
        return "its second file has no tiles (NCGR)";
    }
    if (le32(s + 4) != 3u) {
        return "its tiles are not 16-colour tiles";
    }
    memset(h->tiles, 0, sizeof h->tiles);
    n -= 24u;
    memcpy(h->tiles, s + 24, n < sizeof h->tiles ? n : sizeof h->tiles);
    s = section(pal, pal_n, "TTLP", &n);
    if (s == NULL || n < 16u) {
        return "its third file has no colours (NCLR)";
    }
    memset(h->colors, 0, sizeof h->colors);
    for (i = 0; i < HELD_COLORS && i * 2u + 18u <= n; i++) {
        h->colors[i] = le16(s + 16 + i * 2u);
    }
    /* (the picture's colours are palettes 8 to 15; one of the game's maps, 111, has cells of palette 0, which
     * are the message window's there too) */
    return NULL;
}

/* The frame's battle field, NULL when no battle view runs. */
static const u8 *field(void)
{
    const u32 *slot = (const u32 *)bw_ds_try_ptr(DS_GBTLVEFF);
    const u8 *eff, *f;

    if (slot == NULL || *slot == 0u) {
        return NULL;
    }
    eff = (const u8 *)(__UINTPTR_TYPE__)*slot;
    if (!bw_ds_game_ptr(eff)) {
        return NULL;
    }
    f = (const u8 *)(__UINTPTR_TYPE__)le32(eff + EFF_FIELD);
    return bw_ds_game_ptr(f) ? f : NULL;
}

static int hook(G2dHeldBg *out)
{
    const Held *h = g_held;
    const u8 *f;
    u32 frames;

    if (h == NULL || (f = field()) == NULL || (le32(f + FIELD_HIDDEN) & 1u) != 0u) {
        return 0;
    }
    frames = bw_input_frame_number() - h->since;
    out->tiles = h->tiles;
    out->map = h->map;
    out->colors = h->colors;
    out->hofs = (s32)((s64)frames * h->scroll_x / 60 % 512);
    out->vofs = (s32)((s64)frames * h->scroll_y / 60 % 512);
    out->fade = f[FIELD_LEVEL];
    out->fade_color = le16(f + FIELD_COLOR);
    return 1;
}

int bw_held_bg_ready(int file)
{
    BwArcFile arc;
    Held *h;
    u8 *scr, *chr, *pal;
    u32 scr_n, chr_n, pal_n;
    const u32 i = g_held != NULL && g_held == g_sets[0] ? 1u : 0u;
    const char *why;

    if (file < 0) {
        return 0;
    }
    if (g_sets[i] == NULL && (g_sets[i] = (Held *)malloc(sizeof(Held))) != NULL) {
        g_sets[i]->file = -1;
    }
    h = g_sets[i];
    if (h != NULL) {
        h->file = -1;
    }
    if (h == NULL || bw_arc_open(&arc, HELD_ARCHIVE) != 0) {
        fprintf(stderr, "eidos: battle: background %d: %s\n", file, h == NULL ? "no memory" : "no " HELD_ARCHIVE);
        return 0;
    }
    if ((u32)file + 2u >= arc.count) {
        fprintf(stderr, "eidos: battle: background %d is not in " HELD_ARCHIVE " (%u files, three a picture); the "
                "battle keeps its own view\n", file, (unsigned)arc.count);
        bw_arc_close(&arc);
        return 0;
    }
    scr = read_file(&arc, (u32)file, &scr_n);
    chr = read_file(&arc, (u32)file + 1u, &chr_n);
    pal = read_file(&arc, (u32)file + 2u, &pal_n);
    bw_arc_close(&arc);
    why = build(h, scr, scr_n, chr, chr_n, pal, pal_n);
    free(scr);
    free(chr);
    free(pal);
    if (why != NULL) {
        fprintf(stderr, "eidos: battle: background %d of " HELD_ARCHIVE " is not shown: %s; the battle keeps its own "
                "view\n", file, why);
        return 0;
    }
    h->file = file;
    h->one_screen = one_screen(h);
    return 1;
}

int bw_held_bg_set(int file, int scroll_x, int scroll_y)
{
    Held *h = g_held;
    u32 i;

    if (file < 0) {
        g_held = NULL;
        return 0;
    }
    if (h != NULL && h->file == file && h->scroll_x == scroll_x && h->scroll_y == scroll_y) {
        return 1;
    }
    h = g_sets[h != NULL && h == g_sets[0] ? 1 : 0];
    if (h == NULL || h->file != file) {
        if (!bw_held_bg_ready(file)) {
            g_held = NULL;
            return 0;
        }
        h = g_sets[g_held != NULL && g_held == g_sets[0] ? 1 : 0];
    }
    h->scroll_x = scroll_x;
    h->scroll_y = scroll_y;
    h->since = bw_input_frame_number();
    if (h->one_screen && scroll_x != 0) {
        /* one screen wide: its movement goes round that screen */
        for (i = 0; i < HELD_CELLS; i++) {
            if ((i / 1024u & 1u) != 0u) {
                h->map[i] = h->map[i - 1024u];
            }
        }
    }
    g_held = h;
    g2d_hw_set_held_bg_hook(hook);
    fprintf(stderr, "eidos: battle: background %d held (%s)\n", file, h->one_screen ? "one screen wide" : "goes on");
    return 1;
}

int bw_held_bg_file(void)
{
    return g_held != NULL ? g_held->file : -1;
}

int bw_held_bg_shown(void)
{
    const u8 *f;

    return g_held != NULL && (f = field()) != NULL && (le32(f + FIELD_HIDDEN) & 1u) == 0u;
}

int bw_held_bg_one_screen(void)
{
    return g_held != NULL && g_held->one_screen;
}

void bw_held_bg_clear(void)
{
    g_held = NULL;
}
