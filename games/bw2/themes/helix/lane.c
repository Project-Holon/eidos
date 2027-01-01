/*
 * games/bw2/themes/helix/lane.c -- a page's lane, the seam before it and
 * the rows that stand in it (helix.h).
 */
#include <math.h>

#include "helix.h"

#define FAR 12.0f               /* how far a lane runs on outside of the canvas */

UiSpot he_spot(float x0, float x1, float y, float h)
{
    UiSpot s = { { (int)floorf(x0), (int)floorf(y), 0, 0 }, HE_LEAN, HE_LEAN, 0 };

    s.r.w = (int)ceilf(x1) - s.r.x;
    s.r.h = (int)ceilf(y + h) - s.r.y;
    return s;
}

HeLane he_lane_at(const UiPageIn *in, float mid)
{
    HeLane l;

    l.mid = mid;
    l.half = (float)(in->h - pl_foot_h(in)) / 2.0f;
    l.right = (float)in->w;
    l.low = (float)in->h;
    return l;
}

float he_edge(const HeLane *l, float y)
{
    return l->mid + (l->half - y) * HE_LEAN;
}

float he_words(const HeLane *l, float y)
{
    return he_edge(l, y) + 18.0f;
}

/* The lane's ground between two edges, which run along its side. */
static void strip(EidosUiCtx *c, const HeLane *l, float in, float out, u32 rgb, int a)
{
    const float top = he_edge(l, -FAR), foot = he_edge(l, l->low + FAR);

    pl_lean(c, top + in, top + out, -FAR, foot + in, foot + out, l->low + FAR, rgb, a);
}

void he_lane(EidosUiCtx *c, const PlSet *s, const HeLane *l)
{
    const float end = l->right + FAR;
    const FxPoint body[4] = {
        { he_edge(l, -FAR), -FAR }, { end, -FAR }, { end, l->low + FAR }, { he_edge(l, l->low + FAR), l->low + FAR },
    };

    strip(c, l, -9.0f, 0.0f, 0x000000u, 71);
    pl_fill(c, body, 4, s->ground, 255);
    pl_dots(c, body, 4, s->ground_dot, 255, 4.5f, 1.125f);
    strip(c, l, 0.0f, 6.75f, 0x000000u, 71);
    strip(c, l, -3.15f, 3.15f, PL_INK, 255);
    strip(c, l, -2.1f, 2.1f, s->accent, 255);
}

void he_row(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int state, u32 rgb)
{
    const float k = h * HE_LEAN, foot = y + h, e = 1.05f;
    const u32 top = state == HE_CHOSEN ? s->on_top : state == HE_EMPTY ? s->none : s->row_top;
    const u32 low = state == HE_CHOSEN ? s->on_low : state == HE_EMPTY ? s->none : s->row_low;
    const FxPoint body[4] = {
        { x + 7.05f, y + 0.975f }, { x + w - e, y + 0.975f }, { x - k + w - e, foot - 0.975f }, { x - k + 7.05f, foot - 0.975f },
    };

    pl_lean(c, x + 2.25f, x + w + 2.25f, y + 2.25f, x - k + 2.25f, x - k + w + 2.25f, foot + 2.25f, 0x000000u, 77);
    pl_lean(c, x - e, x + w + e, y - e, x - k - e, x - k + w + e, foot + e, PL_INK, 255);
    pl_lean(c, x, x + w, y, x - k, x - k + w, foot, state == HE_EMPTY ? pl_mix(s->none, s->dim, 0.45f) : rgb, 255);
    pl_lean(c, x + 6.0f, x + w, y, x - k + 6.0f, x - k + w, foot, PL_INK, 255);
    pl_shade(c, body, 4, top, low);
    if (state != HE_CHOSEN) {
        pl_dots(c, body, 4, state == HE_EMPTY ? s->ground_dot : s->row_dot, 255, 3.0f, 0.75f);
    }
}

void he_fact(EidosUiCtx *c, const PlSet *s, const HeLane *l, float y, const char *name, const char *value)
{
    const float x = he_words(l, y + 16.5f), right = l->right - 12.0f;

    pl_text(c, x, y + 7.5f, name, s->dim, pl_row_shadow(s, 0), 3);
    pl_text_right(c, right, y + 7.5f, value, s->ink, pl_row_shadow(s, 0), 3);
    pl_lean(c, x, right, y + 16.5f, he_words(l, y + 17.25f), right, y + 17.25f, pl_mix(s->ground, s->dim, 0.4f), 255);
}

void he_more(EidosUiCtx *c, const PlSet *s, const PlLine *l, float end, float foot, int above, int below, UiSpot spot[2])
{
    int i;

    for (i = 0; i < 2; i++) {
        const float y = foot - (i == 0 ? 25.5f : 10.5f), x = end + pl_off(l, y) + 13.5f;

        if (i == 0 ? above : below) {
            pl_arrow(c, x, y, i == 0 ? -1.0f : 1.0f, 3.75f, s->ink);
            if (spot != NULL) {
                spot[i].r = (EidosUiRect){ (int)x - 10, (int)y - 7, 34, 15 };
            }
        }
    }
}
