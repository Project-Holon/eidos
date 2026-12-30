/*
 * games/bw2/ui/sets/menus/cruise.c -- the map of the Royal Unova's cruise.
 *
 * While the ship sails, the DS shows the coast on the lower screen with a red
 * dot where the ship is (ov293 demo3d_exp_c_cruiser.c).  Here it is a small
 * map in the picture's upper right corner: the coast without the DS screen's
 * frame, half a canvas pixel a pixel where the canvas is fine enough, the dot
 * at the place the game gives it.
 */

#include "menus/menus.h"
#include "fine.h"

#define OV_DEMO3D 293
/* Demo3dWork, Demo3dArg (demo3d.c), Demo3dContext, Demo3dCruiserGfx */
#define DW_ARG    0x04
#define DW_CTX    0x1C
#define DA_DEMO   0x04
#define DC_GFX    0x10
#define CG_ACTOR  0x14
#define CRUISE    1u

#define ARC "a/0/8/4"                   /* DEMO3D_EXP_C_CRUISER_LoadTextures, _Create */
#define COAST_CHARS  9
#define COAST_SCREEN 18

#define SCREEN_W 256
#define SCREEN_H 192
/* the coast inside the screen's frame */
#define COAST_X 10
#define COAST_Y 10
#define COAST_W 236
#define COAST_H 172

/* The picture at half its size, each pixel the mean of four. */
static void halve(u8 *px, UiImage *im)
{
    const int w = im->w, h = im->h / 2;
    int x, y, k;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w / 2; x++) {
            const u8 *p = px + ((size_t)(2 * y) * w + 2 * x) * 4;

            for (k = 0; k < 4; k++) {
                px[((size_t)y * (w / 2) + x) * 4 + k] = (u8)((p[k] + p[k + 4] + p[k + w * 4] + p[k + w * 4 + 4]) / 4);
            }
        }
    }
    im->w = w / 2;
    im->h = h;
}

void demo3d_own(EidosUiCtx *c)
{
    static const UiSheet dot = { ARC, 10, -1, 13, 20 };
    static const UiWindowLook square = { 0, 0, 0x060E1Au, 0x103C5Au, 245, NULL };      /* the map has its corners */
    static u8 *screen, *coast;
    const void *w = app_work(OV_DEMO3D), *arg = w != NULL ? rdp(w, DW_ARG) : NULL, *ctx = w != NULL ? rdp(w, DW_CTX) : NULL, *gfx;
    UiImage im;
    float s, mw, mh, x, y;
    int i;

    if (arg == NULL || ctx == NULL || rd32(arg, DA_DEMO) != CRUISE || (gfx = rdp(ctx, DC_GFX)) == NULL || !ui_dsmap_ready()) {
        return;
    }
    if ((screen == NULL && (screen = (u8 *)malloc((size_t)SCREEN_W * SCREEN_H * 4)) == NULL)
        || (coast == NULL && (coast = (u8 *)malloc((size_t)COAST_W * COAST_H * 4)) == NULL)) {
        return;
    }
    memset(screen, 255, (size_t)SCREEN_W * SCREEN_H * 4);
    ui_dsmap_bg_live(screen, SCREEN_W, SCREEN_H, ARC, COAST_CHARS, COAST_SCREEN, 1, 0, 0, -1);
    ui_dsmap_sprite_live_mix(screen, SCREEN_W, SCREEN_H, rdp(gfx, CG_ACTOR), &dot, 1, 1, 16, 0);     /* its place on the lower screen */
    for (i = 0; i < COAST_H; i++) {
        memcpy(coast + (size_t)i * COAST_W * 4, screen + ((size_t)(COAST_Y + i) * SCREEN_W + COAST_X) * 4, (size_t)COAST_W * 4);
    }
    im.w = COAST_W;
    im.h = COAST_H;
    im.rgba = coast;
    for (i = 1; i < 3 && fx_dot(c, i) < 0.5f; i++) {
    }
    s = fx_dot(c, i);
    if (s >= 1.0f) {                    /* a canvas of whole pixels: the map at half its size */
        halve(coast, &im);
    }
    mw = (float)im.w * s;
    mh = (float)im.h * s;
    x = (float)c->canvas->w - 10.0f - mw;
    y = 10.0f;
    ui_look_draw(c, (int)x - 2, (int)y - 2, (int)(mw + 0.99f) + 4, (int)(mh + 0.99f) + 4, &square);
    fx_image(c, x, y, &im, i, 255, 0, 0);
}
