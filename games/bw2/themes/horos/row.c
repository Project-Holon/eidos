/*
 * games/bw2/themes/horos/row.c -- the row that ends in a point (horos.h).
 */
#include <math.h>

#include "horos.h"

#define TIP_LEFT 0.62f          /* how far down the left point is, of the row's height */
#define TIP_RIGHT 0.38f

/* The row's outline, its pointed sides `in` dots and its long sides `down` dots inside the full one. */
static void outline(FxPoint p[6], float x, float y, float w, float h, int ends, float in, float down)
{
    const float a = h * 0.36f, b = h * 0.22f, l = x + in, r = x + w - in;
    const int left = ends & HO_LEFT, right = ends & HO_RIGHT;

    p[0] = (FxPoint){ left ? l + a : x, y + down };
    p[1] = (FxPoint){ right ? r - b : x + w, y + down };
    p[2] = (FxPoint){ right ? r : x + w, y + h * (right ? TIP_RIGHT : 0.5f) };
    p[3] = (FxPoint){ right ? r - a : x + w, y + h - down };
    p[4] = (FxPoint){ left ? l + b : x, y + h - down };
    p[5] = (FxPoint){ left ? l : x, y + h * TIP_LEFT };
}

void ho_row(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int ends, int state, u32 rgb, FxPoint body[6])
{
    const float bar = h > 27.0f ? 5.25f : h > 21.0f ? 4.5f : 3.75f;
    const float turn = ends == HO_RIGHT ? x + w * 0.45f : x + w * 0.62f;
    const u32 top = state == HO_CHOSEN ? s->on_top : state == HO_EMPTY ? s->none : s->row_top;
    const u32 low = state == HO_CHOSEN ? s->on_low : state == HO_EMPTY ? pl_mix(s->none, 0u, 0.08f) : s->row_low;
    const FxPoint second[4] = {
        { turn, y - 3.0f }, { x + w + 6.75f, y - 3.0f }, { x + w + 6.75f, y + h + 3.0f }, { turn - (h + 6.0f) * 0.5f, y + h + 3.0f },
    };
    FxPoint p[PL_POINTS];
    int n;

    outline(p, x, y + 1.5f, w, h, ends, 0.0f, 0.0f);
    pl_fill(c, p, 6, 0x000000u, 56);
    outline(p, x, y, w, h, ends, -1.2f, -1.05f);
    pl_fill(c, p, 6, PL_INK, 255);
    outline(p, x, y, w, h, ends, 0.0f, 0.0f);
    pl_fill(c, p, 6, state == HO_EMPTY ? pl_mix(s->none, s->dim, 0.45f) : rgb, 255);
    outline(p, x, y, w, h, ends, bar, 0.975f);
    pl_fill(c, p, 6, PL_INK, 255);
    outline(body, x, y, w, h, ends, bar + 1.275f, 0.975f);
    pl_fill(c, body, 6, top, 255);
    n = pl_inside(second, 4, body, 6, p);
    if (n > 2) {
        pl_fill(c, p, n, low, 255);
    }
    if (state != HO_CHOSEN) {
        pl_dots(c, body, 6, state == HO_EMPTY ? s->ground_dot : s->row_dot, 255, 3.0f, 0.75f);
    }
}

UiSpot ho_row_spot(float x, float y, float w, float h, int ends)
{
    UiSpot s = { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    const float l = ends & HO_LEFT ? x + h * 0.36f : x, r = ends & HO_RIGHT ? x + w - h * 0.22f : x + w;

    s.r.x = (int)floorf(l);
    s.r.y = (int)floorf(y);
    s.r.w = (int)ceilf(r) - s.r.x;
    s.r.h = (int)ceilf(y + h) - s.r.y;
    s.lean_l = ends & HO_LEFT ? 0.36f / TIP_LEFT : 0.0f;
    s.lean_r = ends & HO_RIGHT ? -0.22f / TIP_RIGHT : 0.0f;
    s.turn = (int)(h * (ends & HO_LEFT ? TIP_LEFT : TIP_RIGHT) + 0.5f);
    return s;
}
