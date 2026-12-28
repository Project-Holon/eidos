/*
 * games/bw2/themes/logo.c -- the game's logo on a theme's page.
 */
#include <math.h>

#include "logo.h"
#include "kit.h"

/* One dot of the screen: the picture's under it, a smooth mean where a dot of it is no whole number of the screen's. */
static void screen_dot(EidosUiCtx *c, const UiImage *im, float k, int px, int py, int x0, int y0)
{
    u32 sum[4] = { 0, 0, 0, 0 };
    int i, j, n;

    for (j = 0; j < 4; j++) {
        for (i = 0; i < 4; i++) {
            const int u = ui_min((int)(((float)px + ((float)i + 0.5f) / 4.0f) / k), im->w - 1);
            const int v = ui_min((int)(((float)py + ((float)j + 0.5f) / 4.0f) / k), im->h - 1);
            const u8 *p = (const u8 *)im->rgba + ((size_t)v * (size_t)im->w + (size_t)u) * 4u;

            for (n = 0; n < 3; n++) {
                sum[n] += (u32)p[n] * p[3];
            }
            sum[3] += p[3];
        }
    }
    if (sum[3] > 0) {
        fx_put_px(c, x0 + px, y0 + py, sum[0] / sum[3] << 16 | sum[1] / sum[3] << 8 | sum[2] / sum[3], (int)((sum[3] + 8u) / 16u));
    }
}

void bw2_logo_draw(EidosUiCtx *c, const UiImage *logo, const UiImage *fine, float x, float y, float dot)
{
    const UiImage *const im = fine != NULL ? fine : logo;
    const float sub = (float)fx_sub(c), k = (fine != NULL ? dot / (float)UI_LOGO_SUB : dot) * sub;
    FxPart part;
    int w, h, x0, y0, px, py, left, top;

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
    if (!fx_part_begin(c, &part, "game logo", fx_key(fx_key(0, im, sizeof *im), &dot, sizeof dot), left, top,
                       (int)ceilf(x + (float)w / sub) + 2 - left, (int)ceilf(y + (float)h / sub) + 2 - top)) {
        return;
    }
    for (py = 0; py < h; py++) {
        for (px = 0; px < w; px++) {
            screen_dot(c, im, k, px, py, x0, y0);
        }
    }
    fx_part_end(c, &part);
}
