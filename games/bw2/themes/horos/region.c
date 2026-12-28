/*
 * games/bw2/themes/horos/region.c -- the page's own ground on the right:
 * its edge is one large point (horos.h).
 */
#include "horos.h"

#define FAR 12.0f               /* how far the ground runs on outside of the canvas */

HoRegion ho_region_at(const UiPageIn *in, float tip)
{
    HoRegion r;

    r.tip = tip;
    r.turn = (float)(in->h - pl_foot_h(in)) * 0.64f;
    r.right = (float)in->w;
    r.low = (float)in->h;
    return r;
}

float ho_edge(const HoRegion *r, float y)
{
    return y < r->turn ? r->tip + (r->turn - y) * 0.52f : r->tip + (y - r->turn) * 0.36f;
}

float ho_words(const HoRegion *r, float y)
{
    return ho_edge(r, y) + 24.0f;
}

static void outline(const HoRegion *r, FxPoint p[5], float in, float tip_in)
{
    p[0] = (FxPoint){ ho_edge(r, -FAR) + in, -FAR };
    p[1] = (FxPoint){ r->right + FAR, -FAR };
    p[2] = (FxPoint){ r->right + FAR, r->low + FAR };
    p[3] = (FxPoint){ ho_edge(r, r->low + FAR) + in, r->low + FAR };
    p[4] = (FxPoint){ r->tip + tip_in, r->turn };
}

void ho_region(EidosUiCtx *c, const PlSet *s, const HoRegion *r, u32 tint)
{
    const struct { float in; u32 rgb; } line[6] = {
        { -3.0f, PL_INK }, { -1.05f, s->edge }, { 5.25f, PL_INK }, { 6.45f, s->accent }, { 8.7f, PL_INK }, { 9.75f, s->ground },
    };
    const FxPoint band[4] = {
        { r->right - 90.0f, -FAR }, { r->right + FAR, -FAR }, { r->right + FAR, 367.5f }, { r->right - 262.5f, 367.5f },
    };
    FxPoint p[PL_POINTS], body[5];
    int i, n;

    outline(r, p, -9.0f, -10.5f);
    p[4].y += 3.0f;
    pl_fill(c, p, 5, 0x000000u, 71);
    for (i = 0; i < 6; i++) {
        outline(r, body, line[i].in, line[i].in);
        pl_fill(c, body, 5, line[i].rgb, 255);
    }
    pl_dots(c, body, 5, s->ground_dot, 255, 4.5f, 1.125f);
    n = pl_inside(band, 4, body, 5, p);
    if (n > 2) {
        pl_fill(c, p, n, tint, 51);
    }
}

void ho_fact(EidosUiCtx *c, const PlSet *s, const HoRegion *r, float y, const char *name, const char *value)
{
    const float x = ho_words(r, y + 16.5f), right = r->right - 12.0f;

    pl_text(c, x, y + 7.5f, name, s->dim, pl_row_shadow(s, 0), 3);
    pl_text_right(c, right, y + 7.5f, value, s->ink, pl_row_shadow(s, 0), 3);
    pl_lean(c, x, right, y + 16.5f, ho_words(r, y + 17.25f), right, y + 17.25f, pl_mix(s->ground, s->dim, 0.4f), 255);
}
