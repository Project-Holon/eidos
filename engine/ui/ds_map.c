/*
 * engine/ui/ds_map.c -- a map the game shows on a DS screen, made from the
 * game's data (kit.h): its own sprites, read from their objects
 * (src/game/arm9/clact.c: where they are, whether they show, the step of
 * their sequence) and drawn from the archive their pictures come from, and
 * the words of its windows.  A page that shows such a map (the Pokedex's
 * AREA page, the Town Map) puts them over the map's own picture, and no DS
 * screen is needed for it.
 */

#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "kit.h"
#include "assets.h"
#include "textbox.h"
#include "port.h"
#include "dsmem.h"

#if defined(__GNUC__) || defined(__clang__)
#define DM_WEAK __attribute__((weak))
#else
#define DM_WEAK
#endif

/* A sprite's state (src/game/arm9/clact.c): read only. */
extern u32 CLACT_GetActorDrawEnable(void *actor) DM_WEAK;
extern s16 CLACT_GetActorSurfacePosAxis(void *actor, u32 space, u32 axis) DM_WEAK;
extern u16 CLACT_GetActorAnimSeq(void *actor) DM_WEAK;
extern u16 CLACT_GetActorAnimIndex(void *actor) DM_WEAK;
extern u32 CLACT_GetActorBgPriority(void *actor) DM_WEAK;
extern u32 CLACT_GetActorScaleAxis(const void *actor, u32 which) DM_WEAK;
extern u32 CLACT_GetActorPaletteOffset(void *actor) DM_WEAK;

int ui_dsmap_ready(void)
{
    return CLACT_GetActorDrawEnable != NULL && CLACT_GetActorSurfacePosAxis != NULL && CLACT_GetActorAnimSeq != NULL
           && CLACT_GetActorAnimIndex != NULL && CLACT_GetActorBgPriority != NULL && CLACT_GetActorScaleAxis != NULL;
}

int ui_dsmap_shows(void *actor)
{
    return actor != NULL && CLACT_GetActorDrawEnable != NULL && CLACT_GetActorDrawEnable(actor) != 0;
}

const UiImage *ui_dsmap_picture(void *actor, const UiSheet *sheet)
{
    if (actor == NULL || !ui_dsmap_ready() || CLACT_GetActorDrawEnable(actor) == 0) {
        return NULL;
    }
    return ui_cell_picture(sheet, (int)CLACT_GetActorAnimSeq(actor), (int)CLACT_GetActorAnimIndex(actor), 4096, NULL, NULL);
}

void ui_dsmap_sprite(u8 *px, int w, int h, void *actor, const UiSheet *sheet, int eva, int evb)
{
    const UiImage *im;
    int x, y, ox = 0, oy = 0, ax, ay, k;
    s32 zoom = 4096;

    if (actor == NULL || CLACT_GetActorDrawEnable(actor) == 0) {
        return;
    }
    if (((*(const u32 *)((const u8 *)actor + 0x60) >> 18) & 3u) != 0) {
        zoom = (s32)CLACT_GetActorScaleAxis(actor, 0);          /* ClactActor.affine_mode: the sprite is scaled */
    }
    im = ui_cell_picture(sheet, (int)CLACT_GetActorAnimSeq(actor), (int)CLACT_GetActorAnimIndex(actor), zoom, &ox, &oy);
    if (im == NULL) {
        return;
    }
    ax = CLACT_GetActorSurfacePosAxis(actor, 0, 0) + ox;
    ay = CLACT_GetActorSurfacePosAxis(actor, 0, 1) + oy;
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            const u8 *s = im->rgba + ((size_t)y * (size_t)im->w + (size_t)x) * 4u;
            u8 *d;

            if (s[3] == 0 || ax + x < 0 || ax + x >= w || ay + y < 0 || ay + y >= h) {
                continue;
            }
            d = px + ((size_t)(ay + y) * (size_t)w + (size_t)(ax + x)) * 4u;
            for (k = 0; k < 3; k++) {
                /* (the DS's own blend, in its 5 bits) */
                int v = (((s[k] * 31 + 127) / 255) * eva + ((d[k] * 31 + 127) / 255) * evb) >> 4;

                d[k] = (u8)((v > 31 ? 31 : v) * 255 / 31);
            }
        }
    }
}

/* A colour of the palette memory: engine 0 main or 1 sub, 0 its BGs' or 1 its sprites'. */
static int live_colour(int sub, int obj, int index, u8 *d)
{
    const u16 *p = (const u16 *)bw_ds_try_ptr(0x05000000u + (sub ? 0x400u : 0u) + (obj ? 0x200u : 0u));
    u32 c;

    if (p == NULL) {
        return 0;
    }
    c = p[index & 255];
    d[0] = (u8)((c & 31u) * 255u / 31u);
    d[1] = (u8)(((c >> 5) & 31u) * 255u / 31u);
    d[2] = (u8)(((c >> 10) & 31u) * 255u / 31u);
    return 1;
}

void ui_dsmap_sprite_live(u8 *px, int w, int h, void *actor, const UiSheet *sheet, int sub)
{
    ui_dsmap_sprite_live_mix(px, w, h, actor, sheet, sub, 0, 16, 0);
}

void ui_dsmap_sprite_live_mix(u8 *px, int w, int h, void *actor, const UiSheet *sheet, int sub, int space, int eva, int evb)
{
    const UiImage *im;
    int x, y, ox = 0, oy = 0, ax, ay, base, op;

    if (actor == NULL || CLACT_GetActorDrawEnable(actor) == 0 || CLACT_GetActorPaletteOffset == NULL) {
        return;
    }
    im = ui_cell_picture(sheet, (int)CLACT_GetActorAnimSeq(actor), (int)CLACT_GetActorAnimIndex(actor), 4096, &ox, &oy);
    if (im == NULL) {
        return;
    }
    /* ClactActor: palette proxy 0x40 (its place in palette memory for the main engine 0x4C, the sub engine 0x50),
     * pltt_op in the word at 0x60 (0: the row is added to the picture's, 1: it takes its place) */
    base = (int)(*(const u32 *)((const u8 *)actor + (sub ? 0x50 : 0x4C)) >> 5) + (int)CLACT_GetActorPaletteOffset(actor);
    op = (int)((*(const u32 *)((const u8 *)actor + 0x60) >> 31) & 1u);
    ax = CLACT_GetActorSurfacePosAxis(actor, space, 0) + ox;
    ay = CLACT_GetActorSurfacePosAxis(actor, space, 1) + oy;
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            const u8 *s = im->rgba + ((size_t)y * (size_t)im->w + (size_t)x) * 4u;
            int row = (op ? 0 : s[0] >> 4) + base;

            if (s[3] != 0 && ax + x >= 0 && ax + x < w && ay + y >= 0 && ay + y < h) {
                u8 *d = px + ((size_t)(ay + y) * (size_t)w + (size_t)(ax + x)) * 4u, c[3];
                int k;

                if (!live_colour(sub, 1, (row & 15) * 16 + (s[0] & 15), c)) {
                    continue;
                }
                for (k = 0; k < 3; k++) {
                    int v = (((c[k] * 31 + 127) / 255) * eva + ((d[k] * 31 + 127) / 255) * evb) >> 4;

                    d[k] = eva == 16 && evb == 0 ? c[k] : (u8)((v > 31 ? 31 : v) * 255 / 31);
                }
            }
        }
    }
}

static u32 rd32le(const u8 *p) { return le16(p) | le16(p + 2) << 16; }

/* The members a page's backgrounds come from, kept while it asks for them. */
#define BG_KEPT 8
static struct { const char *path; int member; u8 *d; u32 n; } g_bg[BG_KEPT];
static int g_bg_next;
static u32 g_bg_gen;

static const u8 *bg_member(const char *path, int member, u32 *n)
{
    int i;

    if (g_bg_gen != eidos_ui_data_generation()) {
        g_bg_gen = eidos_ui_data_generation();          /* another game's data */
        for (i = 0; i < BG_KEPT; i++) {
            free(g_bg[i].d);
            memset(&g_bg[i], 0, sizeof g_bg[i]);
        }
    }
    for (i = 0; i < BG_KEPT; i++) {
        if (g_bg[i].path != NULL && g_bg[i].member == member && strcmp(g_bg[i].path, path) == 0) {
            *n = g_bg[i].n;
            return g_bg[i].d;
        }
    }
    i = g_bg_next;
    g_bg_next = (g_bg_next + 1) % BG_KEPT;
    free(g_bg[i].d);
    g_bg[i].path = path;
    g_bg[i].member = member;
    g_bg[i].n = 0;
    g_bg[i].d = ui_path_member(path, (u32)member, &g_bg[i].n);
    *n = g_bg[i].n;
    return g_bg[i].d;
}

void ui_dsmap_bg_live(u8 *px, int w, int h, const char *path, int chr, int scr, int sub, int y0, int y1, int row)
{
    u32 cn = 0, sn = 0, size, sw, ents, i, deep;
    const u8 *c = bg_member(path, chr, &cn), *s = bg_member(path, scr, &sn);

    /* NCGR: the RAHC block's body at 0x18 (its data's size at +0x10, the data at +0x18); NSCR: NRCS's (width, height,
     * the entries' size at +8, the entries at +0xC) */
    if (c == NULL || s == NULL || cn < 0x30 || sn < 0x24 || memcmp(c + 0x10, "RAHC", 4) != 0 || memcmp(s + 0x10, "NRCS", 4) != 0) {
        return;
    }
    deep = rd32le(c + 0x1C) == 4u;                     /* 256 colours */
    size = rd32le(c + 0x28);
    size = size < cn - 0x30 ? size : cn - 0x30;
    sw = le16(s + 0x18);
    ents = rd32le(s + 0x20) / 2;
    for (i = 0; sw >= 8 && i < ents && 0x24u + i * 2u + 1u < sn; i++) {
        u32 e = le16(s + 0x24 + i * 2), t = e & 0x3FFu;
        int tx = (int)(i % (sw / 8)) * 8, ty = (int)(i / (sw / 8)) * 8, x, y, r = deep ? 0 : (int)(e >> 12);

        if (row >= 0 && ty / 8 >= y0 && ty / 8 < y1) {
            r = row;
        }
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                int px2 = (e & 0x400u) ? 7 - x : x, py2 = (e & 0x800u) ? 7 - y : y, v;
                u32 at = t * 32u + (u32)py2 * 4u + (u32)px2 / 2u;

                if (deep) {
                    at = t * 64u + (u32)py2 * 8u + (u32)px2;
                }
                v = at >= size ? 0 : deep ? c[0x30 + at] : ((px2 & 1) ? c[0x30 + at] >> 4 : c[0x30 + at] & 15);
                if (v != 0 && tx + x < w && ty + y < h) {
                    (void)live_colour(sub, 0, r * 16 + v, px + ((size_t)(ty + y) * (size_t)w + (size_t)(tx + x)) * 4u);
                }
            }
        }
    }
}

void ui_dsmap_unit(u8 *px, int w, int h, const void *unit, u32 character, const UiSheet *sheet, int lo, int hi)
{
    /* Unit (clact.c): head 0x04, the first drawn and so the front one; ClactActor: next 0x00, char_idx 0x5C */
    const u8 *head = unit != NULL ? *(const u8 *const *)((const u8 *)unit + 0x04) : NULL, *a = head;
    const u8 *list[128];
    int n = 0, prio;

    if (head == NULL) {
        return;
    }
    do {
        if (n < 128 && *(const u16 *)(a + 0x5C) == character) {
            list[n++] = a;
        }
        a = *(const u8 *const *)a;
    } while (a != NULL && a != head);
    for (prio = hi; prio >= lo; prio--) {
        int i;

        for (i = n - 1; i >= 0; i--) {
            if ((int)CLACT_GetActorBgPriority((void *)(size_t)list[i]) == prio) {
                ui_dsmap_sprite(px, w, h, (void *)(size_t)list[i], sheet, 16, 0);
            }
        }
    }
}

void ui_dsmap_words(u8 *px, int w, int h, const void *window, int dx, int dy)
{
    const u8 *win = (const u8 *)window, *bmp, *pix;
    int bw, bh, x, y;

    bmp = win != NULL ? (const u8 *)ui_bmpwin_bmp(win) : NULL;
    pix = bmp != NULL ? *(const u8 *const *)bmp : NULL;
    if (pix == NULL) {
        return;
    }
    bw = *(const u16 *)(bmp + 4);
    bh = *(const u16 *)(bmp + 6);
    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            /* tiles of 8 x 8, 4 bits a pixel */
            const u8 *t = pix + (((size_t)(y / 8) * (size_t)(bw / 8) + (size_t)(x / 8)) * 32u) + (size_t)(y & 7) * 4u + (size_t)((x & 7) / 2);
            int v = (x & 1) ? *t >> 4 : *t & 15, sx = win[3] * 8 + x + dx, sy = win[4] * 8 + y + dy;

            if (v != 0 && sx >= 0 && sx < w && sy >= 0 && sy < h) {
                u8 *d = px + ((size_t)sy * (size_t)w + (size_t)sx) * 4u;
                u32 col = ui_text_colour(v);

                d[0] = (u8)(col >> 16);
                d[1] = (u8)(col >> 8);
                d[2] = (u8)col;
            }
        }
    }
}

/* The picture under an affine BG of `scale` (4096: its own size) about
 * (128, 96), scrolled by (sx, sy), as the DS shows it: 8.8 fixed point. */
void ui_dsmap_ground(u8 *px, int w, int h, const UiImage *map, s32 scale, int sx, int sy)
{
    s32 pa = scale > 0 ? (s32)(((s64)4096 * 4096 / scale) >> 4) : 256;
    s32 rx = pa * (sx - 128) + (128 << 8), ry = pa * (sy - 96) + (96 << 8);
    int x, y;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int mx = (rx + pa * x) >> 8, my = (ry + pa * y) >> 8;
            u8 *d = px + ((size_t)y * (size_t)w + (size_t)x) * 4u;

            if (mx >= 0 && mx < map->w && my >= 0 && my < map->h) {
                memcpy(d, map->rgba + ((size_t)my * (size_t)map->w + (size_t)mx) * 4u, 4);
            } else {
                d[0] = d[1] = d[2] = 0;
                d[3] = 255;
            }
        }
    }
}
