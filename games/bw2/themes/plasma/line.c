/*
 * games/bw2/themes/plasma/line.c -- the line that rules a page.  Everything
 * on it lies between two copies of that line: Horos' has one point, Helix's
 * leans (PlLine, plasma.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define POINT 0.36f             /* dots to the right on every row away from the point */
#define LEAN 0.30f              /* dots to the left on every row down      */

PlLine pl_line(int leans, float mid)
{
    const PlLine l = { leans, floorf(mid * 3.0f + 0.5f) / 3.0f };

    return l;
}

float pl_off(const PlLine *l, float y)
{
    return l->leans ? (l->mid - y) * LEAN : fabsf(y - l->mid) * POINT;
}

void pl_off_ends(const PlLine *l, float y0, float y1, float *least, float *most)
{
    const float a = pl_off(l, y0), b = pl_off(l, y1);

    *least = !l->leans && y0 < l->mid && y1 > l->mid ? 0.0f : fminf(a, b);
    *most = fmaxf(a, b);
}

/* What lies between two copies of the line has a dent at the point's row: it is drawn in two parts
 * that meet between two rows of pixels, so that no soft edge lies along the middle.  0: there is no part k. */
static int part_of(const EidosUiCtx *c, const PlLine *l, float y0, float y1, int k, float *a, float *b)
{
    const float sub = (float)fx_sub(c), at = floorf(l->mid * sub + 0.5f) / sub;

    if (l->leans || y1 <= at || y0 >= at) {
        *a = y0;
        *b = y1;
        return k == 0;
    }
    *a = k == 0 ? y0 : at;
    *b = k == 0 ? at : y1;
    return 1;
}

static void corners(const PlLine *l, FxPoint p[4], float x0, float x1, float y0, float y1)
{
    const float up = pl_off(l, y0), down = pl_off(l, y1);

    p[0] = (FxPoint){ x0 + up, y0 };
    p[1] = (FxPoint){ x1 + up, y0 };
    p[2] = (FxPoint){ x1 + down, y1 };
    p[3] = (FxPoint){ x0 + down, y1 };
}

void pl_band(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 rgb, int alpha)
{
    FxPoint p[4];
    float a, b;
    int k;

    for (k = 0; k < 2; k++) {
        if (part_of(c, l, y0, y1, k, &a, &b)) {
            corners(l, p, x0, x1, a, b);
            pl_fill(c, p, 4, rgb, alpha);
        }
    }
}

static void band_shade_thin(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 top, u32 low, int alpha)
{
    const float h = y1 - y0 + 0.001f;
    FxPoint p[4];
    float a, b;
    int k;

    for (k = 0; k < 2; k++) {
        if (part_of(c, l, y0, y1, k, &a, &b)) {
            corners(l, p, x0, x1, a, b);
            fx_poly(c, p, 4, pl_mix(top, low, (a - y0) / h), pl_mix(top, low, (b - y0) / h), alpha, FX_SOFT | FX_SHADE);
        }
    }
}

void pl_band_shade(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 top, u32 low)
{
    band_shade_thin(c, l, x0, x1, y0, y1, top, low, 255);
}

void pl_band_dots(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 rgb, int alpha, float step, float size)
{
    FxPoint p[4];
    float a, b;
    int k;

    for (k = 0; k < 2; k++) {
        if (part_of(c, l, y0, y1, k, &a, &b)) {
            corners(l, p, x0, x1, a, b);
            pl_dots(c, p, 4, rgb, alpha, step, size);
        }
    }
}

void pl_band_frame(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, float t, u32 rgb)
{
    pl_band(c, l, x0, x1, y0, y0 + t, rgb, 255);
    pl_band(c, l, x0, x1, y1 - t, y1, rgb, 255);
    pl_band(c, l, x0, x0 + t, y0, y1, rgb, 255);
    pl_band(c, l, x1 - t, x1, y0, y1, rgb, 255);
}

void pl_seam(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float y0, float y1, int lit)
{
    const float at[4] = { l->mid, x, y0, y1 };
    float least, most;
    FxPart part;

    pl_off_ends(l, y0, y1, &least, &most);
    if (pl_part(c, &part, "seam", l->leans * 2 + lit, fx_key(0, at, sizeof at), x + least - 2.0f, y0, x + most + 2.0f, y1)) {
        pl_seam_here(c, s, l, x, y0, y1, lit);
        fx_part_end(c, &part);
    }
}

void pl_seam_here(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float y0, float y1, int lit)
{
    pl_band(c, l, x - 3.3f, x + 3.3f, y0, y1, PL_INK, 255);
    pl_band(c, l, x - 2.175f, x + 2.175f, y0, y1, lit ? s->accent : s->edge, 255);
}

/* Rows touch: their ends lie on a row of pixels, or the ground shows through two soft edges. */
static float whole_row(const EidosUiCtx *c, float y)
{
    const float sub = (float)fx_sub(c);

    return floorf(y * sub + 0.5f) / sub;
}

void pl_band_row(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x0, float x1, float y0, float y1, int state, u32 rgb)
{
    y0 = whole_row(c, y0);
    y1 = whole_row(c, y1);
    if (state == PL_CHOSEN) {
        pl_band_shade(c, l, x0, x1, y0, y1, s->on_top, s->on_low);
        pl_band(c, l, x0, x0 + 5.25f, y0, y1, rgb, 255);
        return;
    }
    if (state == PL_NONE) {
        pl_band(c, l, x0, x1, y0, y1, s->none, 255);
    } else {
        pl_band_shade(c, l, x0, x1, y0, y1, s->row_top, s->row_low);
    }
    pl_band_dots(c, l, x0, x1, y0, y1, state == PL_NONE ? s->ground_dot : s->row_dot, 255, 3.0f, 0.75f);
}

void pl_band_row_thin(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x0, float x1, float y0, float y1, int alpha)
{
    y0 = whole_row(c, y0);
    y1 = whole_row(c, y1);
    band_shade_thin(c, l, x0, x1, y0, y1, s->row_top, s->row_low, alpha);
    pl_band_dots(c, l, x0, x1, y0, y1, s->row_dot, alpha, 3.0f, 0.75f);
}

void pl_rule(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x0, float x1, float y)
{
    pl_band(c, l, x0, x1, y - 0.6f, y + 0.6f, s->dim, 153);
}

UiSpot pl_band_spot(const PlLine *l, float x0, float x1, float y0, float y1)
{
    UiSpot t = { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    const float off = pl_off(l, y0);

    t.r.x = (int)floorf(x0 + off + 0.5f);
    t.r.y = (int)floorf(y0 + 0.5f);
    t.r.w = (int)floorf(x1 + off + 0.5f) - t.r.x;
    t.r.h = (int)floorf(y1 + 0.5f) - t.r.y;
    t.lean_l = l->leans ? LEAN : y0 < l->mid ? POINT : -POINT;
    t.lean_r = t.lean_l;
    if (!l->leans && y0 < l->mid && y1 > l->mid) {
        t.turn = (int)(l->mid - y0 + 0.5f);
    }
    return t;
}

/* ---- the bar at the top of a page ---- */

void pl_top_bar(EidosUiCtx *c, const PlSet *s, const UiPageIn *in)
{
    const float w = (float)in->w;
    const FxPoint body[4] = { { 0.0f, -6.75f }, { w, -6.75f }, { w, 23.25f }, { 0.0f, 23.25f } };

    pl_shade(c, body, 4, s->row_top, s->row_low);
    pl_box(c, 0.0f, 23.25f, w, 25.05f, s->accent, 255);
    pl_box(c, 0.0f, 25.05f, w, 26.1f, PL_INK, 255);
}

/* A word of the bar, w wide; the open one stands on a plate with its colour at the foot. */
static void bar_word(EidosUiCtx *c, const PlSet *s, int leans, float x, float w, const char *word, int open, u32 rgb, int thirds)
{
    const float d = leans ? 23.25f * LEAN / 2.0f : 0.0f, k = leans ? 2.7f * LEAN : 0.0f;

    if (open) {
        const FxPoint p[4] = { { x + d, 0.0f }, { x + w + d, 0.0f }, { x + w - d, 23.25f }, { x - d, 23.25f } };

        pl_shade(c, p, 4, s->on_top, s->on_low);
        pl_lean(c, x - d + k, x + w - d + k, 20.55f, x - d, x + w - d, 23.25f, rgb, 255);
    }
    pl_text(c, x + (w - fx_text_w(c, word, UI_FONT_LARGE, thirds)) / 2.0f, 11.625f, word, pl_row_ink(s, open), pl_row_shadow(s, open), thirds);
}

static void bar_divider(EidosUiCtx *c, const PlSet *s, int leans, float x)
{
    const float d = leans ? 12.75f * LEAN / 2.0f : 0.0f;

    pl_lean(c, x + d - 0.525f, x + d + 0.525f, 5.25f, x - d - 0.525f, x - d + 0.525f, 18.0f, s->dim, 140);
}

static void bar_arrow(EidosUiCtx *c, float x, float way, u32 rgb)
{
    const float y = 11.625f, r = 3.75f;
    const FxPoint left[3] = { { x - r, y }, { x + r * 0.6f, y - r * 1.2f }, { x + r * 0.6f, y + r * 1.2f } };
    const FxPoint right[3] = { { x + r, y }, { x - r * 0.6f, y + r * 1.2f }, { x - r * 0.6f, y - r * 1.2f } };

    pl_fill(c, way < 0.0f ? left : right, 3, rgb, 255);
}

void pl_bar_words(EidosUiCtx *c, const PlSet *s, int leans, float x, float right, const char *const *word, int n, int cur, u32 rgb, UiSpot *spot)
{
    float sum = 0.0f, pad;
    int first = 0, end = n, i;

    for (i = 0; i < n; i++) {
        sum += fx_text_w(c, word[i], UI_FONT_LARGE, 3) + 9.0f;
        spot[i] = (UiSpot){ { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    }
    if (sum > right - x) {                  /* not all of them have room: the ones round the open one, between two arrows */
        x += 12.0f;
        right -= 12.0f;
        while (sum > right - x && end - first > 1) {
            const int drop = cur - first > end - 1 - cur ? first++ : --end;

            sum -= fx_text_w(c, word[drop], UI_FONT_LARGE, 3) + 9.0f;
        }
        bar_arrow(c, x - 6.0f, -1.0f, s->dim);
        bar_arrow(c, right + 6.0f, 1.0f, s->dim);
    }
    pad = fminf((right - x - sum) / (float)(end - first) + 9.0f, 25.5f);
    for (i = first; i < end; i++) {
        const float w = fx_text_w(c, word[i], UI_FONT_LARGE, 3) + pad, d = leans ? 23.25f * LEAN / 2.0f : 0.0f;

        if (i > first && i != cur && i != cur + 1) {
            bar_divider(c, s, leans, x);
        }
        bar_word(c, s, leans, x, w, word[i], i == cur, rgb, 3);
        spot[i].r = (EidosUiRect){ (int)ceilf(x + d), 0, (int)floorf(x + w + d) - (int)ceilf(x + d), 23 };
        spot[i].lean_l = spot[i].lean_r = leans ? LEAN : 0.0f;
        x += w;
    }
}

void pl_bar_words_wide(EidosUiCtx *c, const PlSet *s, int leans, float x, float right, const char *const *word, int n, int cur, u32 rgb, UiSpot *spot)
{
    const float d = leans ? 23.25f * LEAN / 2.0f : 0.0f;
    float sum = 0.0f, pad;
    int thirds = 5, i;

    do {
        thirds--;
        sum = 0.0f;
        for (i = 0; i < n; i++) {
            sum += fx_text_w(c, word[i], UI_FONT_LARGE, thirds) + 9.0f;
        }
    } while (sum > right - x && thirds > 2);
    pad = n > 0 ? (right - x - sum) / (float)n + 9.0f : 0.0f;
    for (i = 0; i < n; i++) {
        const float w = fx_text_w(c, word[i], UI_FONT_LARGE, thirds) + pad;

        if (i > 0 && i != cur && i != cur + 1) {
            bar_divider(c, s, leans, x);
        }
        bar_word(c, s, leans, x, w, word[i], i == cur, rgb, thirds);
        spot[i] = (UiSpot){ { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
        spot[i].r = (EidosUiRect){ (int)ceilf(x + d), 0, (int)floorf(x + w + d) - (int)ceilf(x + d), 23 };
        spot[i].lean_l = spot[i].lean_r = leans ? LEAN : 0.0f;
        x += w;
    }
}

void pl_bar_frame(EidosUiCtx *c, int leans, const UiSpot *spot, u32 rgb)
{
    static const float row[4][2] = { { 0.3f, 3.0f }, { 19.95f, 22.65f }, { 0.3f, 22.65f }, { 0.3f, 22.65f } };
    const float x = (float)spot->r.x + 1.5f, w = (float)spot->r.w - 3.0f, k = leans ? LEAN : 0.0f;
    int i;

    for (i = 0; i < 4; i++) {
        const float a = row[i][0], b = row[i][1], l = i == 3 ? x + w - 2.7f : x, r = i == 2 ? x + 2.7f : x + w;

        pl_lean(c, l - a * k, r - a * k, a, l - b * k, r - b * k, b, rgb, 255);
    }
}

/* ---- a piece at the left under the page's picture ---- */

void pl_slab(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float y0, float y1, int chosen, u32 rgb)
{
    const float end = x + pl_off(l, y0);
    const float at[4] = { l->mid, x, y0, y1 };
    float least, most, from;
    FxPart part;

    pl_off_ends(l, y0, y1, &least, &most);
    from = fminf(-150.0f, -most - 9.0f);        /* on a tall page the line's copy goes far to the right */
    if (!pl_part(c, &part, "slab", l->leans * 2 + chosen, fx_key(rgb, at, sizeof at), 0.0f, y0, x + most, y1)) {
        return;
    }
    pl_band_shade(c, l, from, x, y0, y1, chosen ? s->on_top : s->row_top, chosen ? s->on_low : s->row_low);
    if (chosen) {
        pl_box(c, 0.0f, y0, 5.25f, y1, rgb, 255);
    } else {
        pl_band_dots(c, l, from, x, y0, y1, s->row_dot, 255, 3.0f, 0.75f);
    }
    pl_box(c, -6.75f, y0 - 1.2f, end, y0 + 0.9f, PL_INK, 255);
    pl_box(c, -6.75f, y0 - 0.525f, end, y0 + 0.525f, s->edge, 255);
    fx_part_end(c, &part);
}

void pl_bar_thing(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, const char *name, const UiImage *icon)
{
    const float right = (float)(in->w - in->safe_r) - 9.0f, w = fx_text_w(c, name, UI_FONT_LARGE, 4);

    pl_text_right(c, right, 11.625f, name, s->ink, pl_row_shadow(s, 0), 4);
    if (icon != NULL) {
        fx_image(c, right - 6.0f - w - (float)icon->w, 11.625f - (float)icon->h / 2.0f, icon, 3, 255, 0, 0);
    }
}

void pl_bar_price(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, const UiPageItem *q)
{
    char t[96];

    if (q->id == 0) {
        return;
    }
    if (q->count == UI_NO_VALUE) {
        snprintf(t, sizeof t, "%s", q->name);
    } else {
        snprintf(t, sizeof t, "%s x%d", q->name, q->count);
    }
    pl_bar_thing(c, s, in, t, q->icon);
}

void pl_bar_count(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, const char *text)
{
    const float right = (float)(in->w - in->safe_r) - 10.5f;
    const char *const cut = strrchr(text, ' ');
    const char *const number = cut != NULL ? cut + 1 : text;
    char word[80];

    pl_text_right(c, right, 11.625f, number, s->ink, pl_row_shadow(s, 0), 4);
    if (cut != NULL) {
        snprintf(word, sizeof word, "%.*s", (int)(cut - text), text);
        pl_text_right(c, right - fx_text_w(c, number, UI_FONT_LARGE, 4) - 6.0f, 11.625f, word, s->dim, pl_row_shadow(s, 0), 3);
    }
}

void pl_hints_button(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, UiPageButton *b)
{
    const UiSpot nowhere = { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    const char *right = h->right;

    b->spot = nowhere;
    if (b->shown) {
        h->right = b->label;
        h->right_button = 1;
    }
    pl_hints(c, in, h, 0);
    if (b->shown) {
        b->spot = h->right_spot;
        h->right = right;
        h->right_button = 0;
        h->right_spot = nowhere;
    }
}
