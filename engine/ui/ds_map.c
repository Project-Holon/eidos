/*
 * engine/ui/ds_map.c -- a map the game shows on a DS screen, made from the
 * game's data (kit.h): its own sprites, read from their objects
 * (src/game/arm9/clact.c: where they are, whether they show, the step of
 * their sequence) and drawn from the archive their pictures come from, and
 * the words of its windows.  A page that shows such a map (the Pokedex's
 * AREA page, the Town Map) puts them over the map's own picture, and no DS
 * screen is needed for it.
 */

#include <string.h>

#include "kit.h"
#include "assets.h"
#include "textbox.h"
#include "port.h"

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

int ui_dsmap_ready(void)
{
    return CLACT_GetActorDrawEnable != NULL && CLACT_GetActorSurfacePosAxis != NULL && CLACT_GetActorAnimSeq != NULL
           && CLACT_GetActorAnimIndex != NULL && CLACT_GetActorBgPriority != NULL && CLACT_GetActorScaleAxis != NULL;
}

int ui_dsmap_shows(void *actor)
{
    return actor != NULL && CLACT_GetActorDrawEnable != NULL && CLACT_GetActorDrawEnable(actor) != 0;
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
