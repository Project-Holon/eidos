/*
 * games/bw2/themes/plasma/start.c -- the title's PRESS START, a piece of the
 * title menu's list: its chosen row with the coloured frame.
 *
 * Horos: both ends come to a point on the middle row.  Pressed, the two
 * sides close on it, as the menu's do.
 * Helix: the row lies in a piece of the slanted lane, between its two lines.
 * Pressed, it runs down along the slant, where the menu's lane comes from.
 */
#include <math.h>
#include <string.h>

#include "plasma.h"

#define PAD    17.0f            /* from an end to the letters */
#define POINT  0.62f            /* Horos: dots inwards on every row away from the middle */
#define SLANT  0.30f            /* Helix: dots to the left on every row down */
#define LANE   4.5f             /* what is seen of the lane over and under the row */
#define FRAME  2.4f             /* the coloured frame, from the edge, and as thick */

typedef struct Start {
    EidosUiCtx *c;
    const PlSet *s;
    float mid, half;
    float x0, x1;               /* the ends on the middle row */
    int lit;
} Start;

/* The row's colours, `lit` in the frame's. */
static void row_rgb(const Start *t, u32 *top, u32 *low)
{
    *top = t->lit ? pl_mix(t->s->accent, 0xFFFFFFu, 0.22f) : t->s->on_top;
    *low = t->lit ? t->s->accent : t->s->on_low;
}

static u32 frame_rgb(const Start *t)
{
    return t->lit ? PL_PAPER : t->s->accent;
}

static void words(const Start *t, const char *text, float w, int thirds)
{
    pl_text(t->c, (t->x0 + t->x1 - w) / 2.0f, t->mid, text, t->lit ? PL_PAPER : t->s->on_ink, -1, thirds);
}

/* ---- Horos ---- */

/* The six-cornered shape `in` dots smaller all round, in two halves that meet between two rows of pixels. */
static void pointed(const Start *t, float in, float dy, u32 top, u32 low, int alpha)
{
    const float sub = (float)fx_sub(t->c), mid = floorf((t->mid + dy) * sub + 0.5f) / sub, h = t->half - in;
    const float w = in * sqrtf(1.0f + POINT * POINT), a = t->x0 + w, b = t->x1 - w, d = h * POINT;
    const u32 half = pl_mix(top, low, 0.5f);
    const FxPoint up[4] = { { a + d, mid - h }, { b - d, mid - h }, { b, mid }, { a, mid } };
    const FxPoint down[4] = { { a, mid }, { b, mid }, { b - d, mid + h }, { a + d, mid + h } };

    if (h <= 0.0f || b - a <= 2.0f * d) {
        return;
    }
    fx_poly(t->c, up, 4, top, half, alpha, FX_SOFT | FX_SHADE);
    fx_poly(t->c, down, 4, half, low, alpha, FX_SOFT | FX_SHADE);
}

static void horos(Start *t, const UiTitleStart *m, float w, int thirds)
{
    const float go = m->leave * m->leave * (3.0f - 2.0f * m->leave), middle = (t->x0 + t->x1) / 2.0f;
    const float wide = (t->x1 - t->x0) / 2.0f, least = t->half * POINT + 1.0f, now = wide + (least - wide) * fminf(go / 0.8f, 1.0f);
    u32 top, low;

    if (go > 0.8f) {                    /* the point is left, and goes */
        t->half *= (1.0f - go) / 0.2f;
    }
    t->x0 = middle - fmaxf(now * (go > 0.8f ? (1.0f - go) / 0.2f : 1.0f), t->half * POINT + 0.5f);
    t->x1 = 2.0f * middle - t->x0;
    row_rgb(t, &top, &low);
    pointed(t, -1.0f, 2.0f, PL_INK, PL_INK, 90);
    pointed(t, -1.2f, 0.0f, PL_INK, PL_INK, 255);
    pointed(t, 0.0f, 0.0f, top, low, 255);
    pointed(t, FRAME, 0.0f, frame_rgb(t), frame_rgb(t), 255);
    pointed(t, 2.0f * FRAME - 0.4f, 0.0f, top, low, 255);
    if (go < 0.6f) {
        const float room = t->half * POINT + 3.0f;
        const int a = (int)ceilf(t->x0 + room), b = (int)floorf(t->x1 - room);
        EidosUiRect saved;

        if (b > a) {
            ui_push(t->c, 0, 0, &saved);
            ui_clip(t->c, a, (int)(t->mid - t->half), b - a, (int)(2.0f * t->half) + 1);
            words(t, m->words, w, thirds);
            ui_pop(t->c, 0, 0, &saved);
        }
    }
}

/* ---- Helix ---- */

/* Between two slanted sides that are at x0 and x1 on the middle row, from y0 to y1. */
static void lane(const Start *t, float x0, float x1, float y0, float y1, u32 top, u32 low, int alpha)
{
    const float up = (t->mid - y0) * SLANT, down = (t->mid - y1) * SLANT;
    const FxPoint q[4] = { { x0 + up, y0 }, { x1 + up, y0 }, { x1 + down, y1 }, { x0 + down, y1 } };

    fx_poly(t->c, q, 4, top, low, alpha, FX_SOFT | FX_SHADE);
}

static void helix(Start *t, const UiTitleStart *m, float w, int thirds)
{
    const float by = m->leave * m->leave * ((float)m->in.h - t->mid + t->half + 12.0f);
    const float half = t->half - LANE + 1.5f;       /* the row's */
    const float in = FRAME * 1.05f;
    float y0, y1;
    u32 top, low;

    t->mid += by;
    t->x0 -= by * SLANT;
    t->x1 -= by * SLANT;
    y0 = t->mid - t->half - 1.5f;
    y1 = t->mid + t->half + 1.5f;
    row_rgb(t, &top, &low);
    lane(t, t->x0 - 1.0f, t->x1 + 4.0f, y0 + 2.0f, y1 + 2.0f, PL_INK, PL_INK, 90);
    lane(t, t->x0 - 3.3f, t->x1 + 3.3f, y0 - 1.0f, y1 + 1.0f, PL_INK, PL_INK, 255);
    lane(t, t->x0, t->x1, y0, y1, t->s->row_top, t->s->row_low, 255);
    y0 = t->mid - half;
    y1 = t->mid + half;
    lane(t, t->x0, t->x1, y0, y1, top, low, 255);
    lane(t, t->x0 + in, t->x1 - in, y0 + FRAME - 0.6f, y1 - FRAME + 0.6f, frame_rgb(t), frame_rgb(t), 255);
    lane(t, t->x0 + 2.0f * in, t->x1 - 2.0f * in, y0 + 2.0f * FRAME - 1.0f, y1 - 2.0f * FRAME + 1.0f, top, low, 255);
    y0 = t->mid - t->half - 1.5f;
    y1 = t->mid + t->half + 1.5f;
    lane(t, t->x0 - 2.2f, t->x0 + 1.0f, y0, y1, t->s->accent, t->s->accent, 255);
    lane(t, t->x1 - 1.0f, t->x1 + 2.2f, y0, y1, t->s->edge, t->s->edge, 255);
    words(t, m->words, w, thirds);
}

void pl_title_start(EidosUiCtx *c, int leans, const UiTitleStart *m)
{
    const int thirds = pl_text_fit(c, m->words, 130.0f, 4);
    const float w = fx_text_w(c, m->words, UI_FONT_LARGE, thirds), wide = w + 2.0f * PAD;
    const float x0 = floorf(((float)m->in.w - wide) / 2.0f);
    Start t = { c, pl_set(m->in.look), m->y + m->h / 2.0f, m->h / 2.0f - 1.0f, x0, x0 + wide, m->lit };

    if (m->leave >= 1.0f) {
        return;
    }
    if (leans) {
        helix(&t, m, w, thirds);
    } else {
        horos(&t, m, w, thirds);
    }
}
