/*
 * games/bw2/themes/speed.c -- the fast-forward mark, each style's own small
 * plate: two triangles and "x2", "x4" or "MAX" (theme.h, speed_badge).
 */
#include <string.h>

#include "fine.h"
#include "theme.h"

#include "achroma/achroma.h"
#include "plasma/plasma.h"
#include "speed.h"

#define H     15.0f
#define GLYPH 9.0f              /* both triangles together                 */

static void ahead(EidosUiCtx *c, float x, float mid, u32 rgb, int a)
{
    int i;

    for (i = 0; i < 2; i++) {
        const float at = x + (float)i * (GLYPH / 2.0f);
        const FxPoint p[3] = { { at, mid - 4.0f }, { at + GLYPH / 2.0f, mid }, { at, mid + 4.0f } };

        fx_poly(c, p, 3, rgb, rgb, a, FX_SOFT);
    }
}

/* A shape with four corners, `lean` dots further to the left at its foot. */
static void lane(EidosUiCtx *c, float x0, float x1, float y0, float y1, float lean, u32 rgb, int a)
{
    const float d = lean * (y1 - y0);
    const FxPoint p[4] = { { x0 + d, y0 }, { x1 + d, y0 }, { x1, y1 }, { x0, y1 } };

    fx_poly(c, p, 4, rgb, rgb, a, FX_SOFT);
}

/* Its word and how wide it is; the button of a phone that is off has none. */
static float word(const EidosUiCtx *c, char *label, int cap, int factor)
{
    label[0] = '\0';
    if (factor < 0) {
        return 0.0f;
    }
    ui_speed_label(label, cap, factor);
    return fx_text_w(c, label, UI_FONT_LARGE, 3);
}

/* Achroma: the light half with the sign, the dark half with the word. */
void ac_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor)
{
    char label[8];
    const float tw = word(c, label, (int)sizeof label, factor), d = AC_LEAN * H;
    const float left = GLYPH + 9.0f, w = left + (factor < 0 ? 0.0f : tw + 10.0f) + d, y0 = (float)y;
    const float x0 = (float)x - (centred ? w / 2.0f : w);
    const int a = factor < 0 ? 165 : 255;

    lane(c, x0 - 1.0f, x0 + w - d + 1.0f, y0 - 1.0f, y0 + H + 1.0f, AC_LEAN, AC_BLACK, a);
    lane(c, x0, x0 + w - d, y0, y0 + H, AC_LEAN, AC_WHITE, a);
    if (factor >= 0) {
        lane(c, x0 + left, x0 + w - d - 1.0f, y0 + 1.0f, y0 + H - 1.0f, AC_LEAN, AC_INK, 255);
        pl_text(c, x0 + left + d / 2.0f + 4.5f, y0 + H / 2.0f, label, AC_WHITE, AC_BLACK, 3);
    }
    ahead(c, x0 + d / 2.0f + 4.5f, y0 + H / 2.0f, AC_INK, factor < 0 ? 190 : 255);
}

/* Horos and Helix: a dark plate in a light line, the sign in the version's colour.  Horos' comes to a point the way
 * its sign goes, Helix' leans. */
static void plate(EidosUiCtx *c, int x, int y, int centred, int factor, int leans)
{
    char label[8];
    const PlSet *s = pl_set(ui_theme_look());
    const float tw = word(c, label, (int)sizeof label, factor), d = leans ? 0.30f * H : 7.0f, y0 = (float)y;
    const float w = d + 5.0f + GLYPH + (factor < 0 ? 0.0f : 5.0f + tw) + (leans ? 5.0f + d : 6.0f);
    const float x0 = (float)x - (centred ? w / 2.0f : w), at = x0 + (leans ? d + 3.0f : 6.0f);
    const int a = factor < 0 ? 165 : 255;
    int i;

    for (i = 0; i < 3; i++) {
        const u32 rgb = i == 0 ? PL_INK : i == 1 ? s->edge : s->row_low;
        const float o = 1.0f - (float)i;

        if (leans) {
            lane(c, x0 - o, x0 + w - d + o, y0 - o, y0 + H + o, d / H, rgb, a);
        } else {
            const float x1 = x0 + w - d + o * 0.6f;
            const FxPoint p[5] = { { x0 - o, y0 - o }, { x1, y0 - o }, { x0 + w + o * 1.4f, y0 + H / 2.0f },
                                   { x1, y0 + H + o }, { x0 - o, y0 + H + o } };

            fx_poly(c, p, 5, rgb, rgb, a, FX_SOFT);
        }
    }
    ahead(c, at, y0 + H / 2.0f, s->accent, factor < 0 ? 190 : 255);
    if (factor >= 0) {
        pl_text(c, at + GLYPH + 5.0f, y0 + H / 2.0f, label, pl_row_ink(s, 0), pl_row_shadow(s, 0), 3);
    }
}

void ho_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor)
{
    plate(c, x, y, centred, factor, 0);
}

void he_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor)
{
    plate(c, x, y, centred, factor, 1);
}
