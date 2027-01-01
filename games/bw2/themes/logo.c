/*
 * games/bw2/themes/logo.c -- the game's logo on a theme's page.
 */
#include <math.h>
#include <stdlib.h>

#include "logo.h"
#include "kit.h"

/* One dot of the screen: the picture's under it, a smooth mean (of n x n) where a dot of it is no whole number of the
 * screen's. */
static void screen_dot(EidosUiCtx *c, const UiImage *im, const int *us, const int *vs, int many, int px, int py, int x0, int y0)
{
    u32 sum[4] = { 0, 0, 0, 0 };
    int i, j, n;

    for (j = 0; j < many; j++) {
        const u8 *row = (const u8 *)im->rgba + (size_t)vs[j] * (size_t)im->w * 4u;

        for (i = 0; i < many; i++) {
            const u8 *p = row + (size_t)us[px * many + i] * 4u;

            for (n = 0; n < 3; n++) {
                sum[n] += (u32)p[n] * p[3];
            }
            sum[3] += p[3];
        }
    }
    if (sum[3] > 0) {
        fx_put_px(c, x0 + px, y0 + py, sum[0] / sum[3] << 16 | sum[1] / sum[3] << 8 | sum[2] / sum[3], (int)((sum[3] + (u32)(many * many) / 2u) / (u32)(many * many)));
    }
}

/* The picture's columns (rows) under dot `at` of the screen, `many` of them. */
static void under(int *to, int at, float k, int many, int size)
{
    int i;

    for (i = 0; i < many; i++) {
        to[i] = ui_min((int)(((float)at + ((float)i + 0.5f) / (float)many) / k), size - 1);
    }
}

static void screen_dots(EidosUiCtx *c, const UiImage *im, float k, int many, int w, int h, int x0, int y0)
{
    int *us = (int *)malloc((size_t)(ui_max(w, 1) * many) * sizeof *us), vs[4], px, py;

    if (us == NULL) {
        return;
    }
    for (px = 0; px < w; px++) {
        under(us + px * many, px, k, many, im->w);
    }
    for (py = 0; py < h; py++) {
        under(vs, py, k, many, im->h);
        for (px = 0; px < w; px++) {
            screen_dot(c, im, us, vs, many, px, py, x0, y0);
        }
    }
    free(us);
}

static void draw(EidosUiCtx *c, const UiImage *logo, const UiImage *fine, float x, float y, float dot, int moving)
{
    const UiImage *const im = fine != NULL ? fine : logo;
    const float sub = (float)fx_sub(c), k = (fine != NULL ? dot / (float)UI_LOGO_SUB : dot) * sub;
    FxPart part;
    int w, h, x0, y0, left, top;

    if (im == NULL) {
        return;
    }
    if (fine != NULL) {
        x -= (float)UI_LOGO_EDGE * dot;
        y -= (float)UI_LOGO_EDGE * dot;
    }
    w = (int)((float)im->w * k);
    h = (int)((float)im->h * k);
    x0 = (int)(x * sub);
    y0 = (int)(y * sub);
    left = (int)floorf(x) - 1;
    top = (int)floorf(y) - 1;
    if (moving) {                       /* (of another size each frame: nothing to keep) */
        screen_dots(c, im, k, 2, w, h, x0, y0);
        return;
    }
    if (!fx_part_begin(c, &part, "game logo", fx_key(fx_key(0, im, sizeof *im), &dot, sizeof dot), left, top,
                       (int)ceilf(x + (float)w / sub) + 2 - left, (int)ceilf(y + (float)h / sub) + 2 - top)) {
        return;
    }
    screen_dots(c, im, k, 4, w, h, x0, y0);
    fx_part_end(c, &part);
}

void bw2_logo_draw(EidosUiCtx *c, const UiImage *logo, const UiImage *fine, float x, float y, float dot)
{
    draw(c, logo, fine, x, y, dot, 0);
}

void bw2_logo_way(EidosUiCtx *c, const UiTitlePage *m, float x, float y, float dot)
{
    const float t = m->come, k = t * t * t * (t * (6.0f * t - 15.0f) + 10.0f);

    if (t >= 1.0f) {
        draw(c, m->logo, m->logo_fine, x, y, dot, 0);
        return;
    }
    draw(c, m->logo, m->logo_fine, m->logo_x + (x - m->logo_x) * k, m->logo_y + (y - m->logo_y) * k,
         m->logo_dot + (dot - m->logo_dot) * k, 1);
}

float bw2_title_away(const UiTitlePage *m, float from, float to)
{
    const float t = (m->come - from) / (to - from), left = t <= 0.0f ? 1.0f : t >= 1.0f ? 0.0f : 1.0f - t;

    return left * left * left;
}
