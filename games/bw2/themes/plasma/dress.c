/*
 * games/bw2/themes/plasma/dress.c -- the C-Gear being changed: the game's
 * own picture of it at the left, its rings, its edge and its buttons' shape
 * beside it.  In Horos they are rows and the point stands at the open one;
 * in Helix they are lanes in their colours and the open one is wide.
 */
#include <math.h>
#include <string.h>

#include "plasma.h"

#define GEAR_W 256
#define GEAR_H 192
#define ROWS UI_GEAR2_ROWS
#define SHAPES (ROWS - 1)
#define CX 182.0f               /* the C-Gear's middle: its button at the left end, RADAR, stands whole */
#define THIRDS 5                /* a dot of the C-Gear                     */
#define FAR 150.0f
/* Horos */
#define HO_X 317.5f             /* from the page's right end to the line   */
#define OPEN_H 100.5f
#define PATCH 57.0f             /* a closed row's colour, from the right end */
/* Helix */
#define HE_X 337.5f
#define LANE_W 36.0f
#define NAMES_H 33.0f

typedef struct Dress {
    EidosUiCtx *c;
    const PlSet *s;
    UiGear2Page *m;
    PlLine line;
    float x, w, foot;           /* the line, the page's right end and foot */
    float cx, cy, dot;          /* the C-Gear's middle, and a dot of it    */
    int cur;
    u32 rgb;
} Dress;

static u32 low_of(u32 rgb)
{
    return pl_mix(rgb, PL_INK, 0.3f);
}

static u32 shape_ground(const PlSet *s)
{
    return s->light ? 0xD2CCC0u : 0x98A0ACu;    /* the game's shapes are dark */
}

/* ---- the C-Gear ---- */

static u32 dot_of(const UiImage *im, int x, int y)
{
    const u8 *q = im->rgba + (y * im->w + x) * 4;

    return (u32)q[0] << 16 | (u32)q[1] << 8 | q[2];
}

/* The picture's first and last column go on to the page's ends. */
static void draw_sides(const Dress *p, const UiImage *im, float x, float y)
{
    const float a[2] = { -9.0f, x + (float)im->w * p->dot - 0.3f }, b[2] = { x + 0.3f, p->w + 9.0f };
    int side, i;

    for (side = 0; side < 2; side++) {
        const int at = side == 0 ? 0 : im->w - 1;
        int from = 0;

        if (b[side] < 1.0f || b[side] <= a[side]) {
            continue;
        }
        for (i = 1; i <= im->h; i++) {
            if (i == im->h || dot_of(im, at, i) != dot_of(im, at, from)) {
                pl_box(p->c, a[side], y + (float)from * p->dot, b[side], y + (float)i * p->dot, dot_of(im, at, from), 255);
                from = i;
            }
        }
    }
}

/* In a window of 720 lines it is a little lower than the page: the first and the last row go on. */
static void draw_rims(const Dress *p, const UiImage *im, float x, float y)
{
    const float a[2] = { PL_TOP, y + (float)im->h * p->dot - 0.3f }, b[2] = { y + 0.3f, p->foot };
    int side, i;

    for (side = 0; side < 2 && y > PL_TOP; side++) {
        const int at = side == 0 ? 0 : im->h - 1;
        int from = 0;

        for (i = 1; i <= im->w; i++) {
            if (i == im->w || dot_of(im, i, at) != dot_of(im, from, at)) {
                const float l = from == 0 ? -9.0f : x + (float)from * p->dot, r = i == im->w ? p->w + 9.0f : x + (float)i * p->dot;

                pl_box(p->c, l, a[side], r, b[side], dot_of(im, from, at), 255);
                from = i;
            }
        }
    }
}

static void draw_gear(const Dress *p)
{
    UiGear2Page *m = p->m;
    const float n = (float)fx_sub(p->c), r = 20.0f * p->dot;
    const float x = floorf((p->cx - (float)GEAR_W * p->dot / 2.0f) * n + 0.5f) / n, y = floorf((p->cy - (float)GEAR_H * p->dot / 2.0f) * n + 0.5f) / n;
    const float at[4] = { x, y, p->w, p->foot };
    u32 key = fx_key(0, at, sizeof at);
    int i;
    FxPart part;

    if (m->gear != NULL && m->gear->rgba != NULL) {
        key = fx_key(key, m->gear->rgba, (size_t)(m->gear->w * m->gear->h * 4));
    }
    if (pl_part(p->c, &part, "gear", 0, key, 0.0f, PL_TOP, p->w, p->foot)) {
        pl_box(p->c, -9.0f, PL_TOP, p->w + 9.0f, p->foot, 0x101010u, 255);
        if (m->gear != NULL && m->gear->rgba != NULL) {
            fx_image(p->c, x, y, m->gear, THIRDS, 255, 0, 0);
            draw_sides(p, m->gear, x, y);
            draw_rims(p, m->gear, x, y);
        }
        fx_part_end(p->c, &part);
    }
    m->gear_spot.r = (EidosUiRect){ (int)floorf(x), (int)floorf(y), (int)((float)GEAR_W * p->dot + 0.5f), (int)((float)GEAR_H * p->dot + 0.5f) };
    for (i = 0; i < UI_GEAR2_BUTTONS; i++) {
        const float bx = x + (float)m->button_x[i] * p->dot, by = y + (float)m->button_y[i] * p->dot;

        m->button_spot[i].r = (EidosUiRect){ (int)floorf(bx - r), (int)floorf(by - r), (int)(2.0f * r), (int)(2.0f * r) };
    }
}

/* Whether a ring is hidden there: by a button, the smallest one also by the sign in the middle. */
static int ring_hidden(const Dress *p, float x, float y)
{
    int j;

    for (j = 0; j < UI_GEAR2_BUTTONS; j++) {
        if (hypotf(x - (float)p->m->button_x[j], y - (float)p->m->button_y[j]) < 25.0f) {
            return 1;
        }
    }
    return p->cur == 0 && fabsf(y - (float)GEAR_H / 2.0f) < 17.0f;
}

/* The open ring between two thin lines. */
static void draw_ring(const Dress *p)
{
    static const float k_r[SHAPES - 1] = { 32.0f, 48.0f, 68.0f, 88.0f, 112.0f };        /* in the game's dots */
    const UiGear2Page *m = p->m;
    const float r = k_r[p->cur], at[4] = { p->cx, p->cy, p->dot, r };
    u32 key = fx_key(fx_key(0, at, sizeof at), m->button_x, sizeof m->button_x);
    FxPart part;
    int i, e;

    key = fx_key(key, m->button_y, sizeof m->button_y);
    if (!pl_part(p->c, &part, "gear ring", 0, key, 0.0f, PL_TOP, p->x + FAR, p->foot)) {
        return;
    }
    for (i = 0; i < 180; i++) {
        const float a = (float)i * 0.0349066f, b = a + 0.036f, ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);

        if (ring_hidden(p, (float)GEAR_W / 2.0f + ca * r, (float)GEAR_H / 2.0f + sa * r)) {
            continue;
        }
        for (e = -1; e < 2; e += 2) {
            const float in = (r + (float)e * 4.5f) * p->dot, out = in + 1.35f;
            const FxPoint q[4] = { { p->cx + ca * out, p->cy + sa * out }, { p->cx + cb * out, p->cy + sb * out },
                                   { p->cx + cb * in, p->cy + sb * in }, { p->cx + ca * in, p->cy + sa * in } };

            pl_fill(p->c, q, 4, PL_PAPER, 255);
        }
    }
    fx_part_end(p->c, &part);
}

/* A button in the hand: two points in Horos, two slants in Helix. */
static void draw_hand(const Dress *p, float x, float y)
{
    int k, e;

    for (k = 0; k < 2; k++) {
        const float t = k == 0 ? 2.7f : 1.45f, d = k == 0 ? 23.6f : 22.5f;
        const u32 rgb = k == 0 ? PL_INK : p->s->accent;

        for (e = -1; e < 2; e += 2) {
            const float at = x + (float)e * 33.0f, in = at - (float)e * 6.0f, out = at + (float)e * 6.0f, k_ = d * 0.30f;

            if (p->line.leans) {
                pl_lean(p->c, at + k_ - t, at + k_ + t, y - d, at - k_ - t, at - k_ + t, y + d, rgb, 255);
            } else {
                pl_lean(p->c, in - t, in + t, y - d, out - t, out + t, y, rgb, 255);
                pl_lean(p->c, out - t, out + t, y, in - t, in + t, y + d, rgb, 255);
            }
        }
    }
}

/* ---- the choices ---- */

static void draw_shape(const Dress *p, const UiImage *im, float x, float y, int thirds)
{
    const float n = (float)fx_sub(p->c), d = fx_dot(p->c, thirds);

    if (im != NULL && im->rgba != NULL) {
        fx_image(p->c, floorf((x - (float)im->w * d / 2.0f) * n + 0.5f) / n, floorf((y - (float)im->h * d / 2.0f) * n + 0.5f) / n, im, thirds, 255, 0, 0);
    }
}

static void draw_tick(const Dress *p, float x, float y, u32 rgb)
{
    pl_tick(p->c, x + 0.9f, y + 0.9f, PL_INK);
    pl_tick(p->c, x, y, rgb);
}

/* The ground of row i's choice j. */
static void paint(const Dress *p, const UiGear2Row *r, int i, int j, float x0, float x1, float y0, float y1)
{
    if (i == SHAPES) {
        pl_band(p->c, &p->line, x0, x1, y0, y1, shape_ground(p->s), 255);
    } else {
        pl_band_shade(p->c, &p->line, x0, x1, y0, y1, r->rgb[j], low_of(r->rgb[j]));
    }
}

static int set_of(const UiGear2Row *r)
{
    return ui_clamp(r->set, 0, r->n > 0 ? r->n - 1 : 0);
}

static u32 rows_key(const Dress *p)
{
    const UiGear2Page *m = p->m;
    const float at[4] = { p->line.mid, p->x, p->w, p->foot };
    const int v[3] = { p->cur, m->held >= 0, m->in.look };
    u32 key = fx_key(fx_key(0, at, sizeof at), v, sizeof v);
    int i;

    for (i = 0; i < ROWS; i++) {
        const UiGear2Row *r = &m->row[i];

        key = fx_key_text(fx_key(key, &r->set, sizeof r->set), r->label);
        key = fx_key(fx_key(key, r->rgb, sizeof r->rgb), r->picture, sizeof r->picture);
    }
    return key;
}

static void horos_closed(const Dress *p, const UiGear2Row *r, int i, float y0, float y1)
{
    const float mid = (y0 + y1) / 2.0f, off = pl_off(&p->line, mid), right = p->w - (float)p->m->in.safe_r;
    const float x = right - PATCH - off, from = p->x + 19.5f + off;

    pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y0, y1, PL_REST, 0);
    pl_text(p->c, from, mid, r->label, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, r->label, x + off - 6.0f - from, 4));
    paint(p, r, i, set_of(r), x, p->w + FAR, y0 + 0.75f, y1 - 0.75f);
    pl_band(p->c, &p->line, x - 0.9f, x + 0.9f, y0 + 0.75f, y1 - 0.75f, PL_INK, 255);
    if (i == SHAPES) {
        draw_shape(p, r->picture[set_of(r)], (x + off + right) / 2.0f, mid, 3);
    }
}

static void horos_choice(const Dress *p, const UiGear2Row *r, int i, int j, float x0, float x1, float a, float z)
{
    const int me = j == set_of(r), framed = me && p->m->held < 0;
    const float mid = (a + z) / 2.0f, x = (x0 + x1) / 2.0f + pl_off(&p->line, mid);

    if (framed) {
        pl_band(p->c, &p->line, x0 - 2.6f, x1 + 2.6f, a - 2.25f, z + 2.25f, PL_INK, 255);
    }
    paint(p, r, i, j, x0, x1, a, z);
    if (i == SHAPES) {
        draw_shape(p, r->picture[j], x, mid, 4);
    } else if (me) {
        draw_tick(p, x, mid, PL_PAPER);
    }
    if (framed) {
        pl_band_frame(p->c, &p->line, x0, x1, a, z, 2.55f, i == SHAPES ? p->rgb : PL_PAPER);
    }
}

static void horos_open(const Dress *p, UiGear2Row *r, int i, float y0, float y1, int draw)
{
    const int lit = p->m->held < 0;
    const float a = y0 + 37.5f, z = y1 - 6.75f, left = p->x + 25.5f, right = p->w - (float)p->m->in.safe_r;
    const float step = (right - 30.0f - left) / (float)(r->n > 0 ? r->n : 1), x = left + pl_off(&p->line, y0 + 20.25f);
    int j;

    if (draw) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y0, y1, lit ? PL_CHOSEN : PL_REST, p->rgb);
        pl_text(p->c, x, y0 + 20.25f, r->label, pl_row_ink(p->s, lit), pl_row_shadow(p->s, lit), pl_text_fit(p->c, r->label, right - 12.0f - x, 6));
    }
    for (j = 0; j < r->n; j++) {
        const float x0 = left + (float)j * step, x1 = x0 + step - 3.75f;

        r->choice[j] = pl_band_spot(&p->line, x0, x1, a, z);
        if (draw) {
            horos_choice(p, r, i, j, x0, x1, a, z);
        }
    }
}

static void horos_rows(const Dress *p, int draw)
{
    const float rest = (p->foot - PL_TOP - OPEN_H) / (float)(ROWS - 1);
    float y = PL_TOP;
    int i;

    for (i = 0; i < ROWS; i++) {
        UiGear2Row *r = &p->m->row[i];
        const float h = i == p->cur ? OPEN_H : rest;

        if (i == p->cur) {
            horos_open(p, r, i, y, y + h, draw);
        } else if (draw) {
            horos_closed(p, r, i, y, y + h);
        }
        if (draw && i > 0 && i != p->cur && i != p->cur + 1) {
            pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, y);
        }
        r->spot = pl_band_spot(&p->line, p->x, p->w, y, y + h);
        y += h;
    }
}

/* The open lane: its choices under each other. */
static void helix_open(const Dress *p, UiGear2Row *r, int i, float x0, float x1, int draw)
{
    const float low = p->foot - NAMES_H, step = (low - PL_TOP) / (float)(r->n > 0 ? r->n : 1), end = i == SHAPES ? p->w + FAR : x1;
    const float y0 = PL_TOP + (float)set_of(r) * step, y1 = y0 + step, frame = i == SHAPES ? p->w + 45.0f : x1;
    int j;

    for (j = 0; j < r->n; j++) {
        const float a = PL_TOP + (float)j * step, mid = a + step / 2.0f;

        r->choice[j] = pl_band_spot(&p->line, x0, x1, a, a + step);
        if (!draw) {
            continue;
        }
        paint(p, r, i, j, x0, end, a, a + step);
        if (i == SHAPES) {
            draw_shape(p, r->picture[j], fminf((x0 + x1) / 2.0f + pl_off(&p->line, mid), p->w - (float)p->m->in.safe_r - 24.0f), mid, 4);
        }
        if (j > 0) {
            pl_band(p->c, &p->line, x0, end, a - 0.675f, a + 0.675f, PL_INK, 255);
        }
    }
    if (draw && p->m->held < 0) {
        pl_band_frame(p->c, &p->line, x0 + 2.25f, frame - 2.25f, y0 + 0.75f, y1 - 0.75f, 4.5f, PL_INK);
        pl_band_frame(p->c, &p->line, x0 + 3.75f, frame - 3.75f, y0 + 1.5f, y1 - 1.5f, 2.7f, i == SHAPES ? p->rgb : PL_PAPER);
    }
    if (draw) {
        const float x = x1 - 25.5f + pl_off(&p->line, (y0 + y1) / 2.0f);

        draw_tick(p, i == SHAPES ? fminf(x, p->w - (float)p->m->in.safe_r - 15.0f) : x, (y0 + y1) / 2.0f, i == SHAPES ? p->rgb : PL_PAPER);
    }
}

/* A lane's name at its foot; a closed ring has only its number there. */
static void helix_name(const Dress *p, const UiGear2Row *r, int i, float x0, float x1)
{
    const int open = i == p->cur, lit = open && p->m->held < 0, last = i == SHAPES;
    const float y0 = p->foot - NAMES_H, mid = (y0 + p->foot) / 2.0f, off = pl_off(&p->line, mid), end = last ? p->w + FAR : x1;
    const char *const number = !open && i < SHAPES - 1 ? strrchr(r->label, ' ') : NULL, *const word = number != NULL ? number + 1 : r->label;
    const float x = last && !open ? (x0 + off + p->w - (float)p->m->in.safe_r) / 2.0f : (x0 + x1) / 2.0f + off;
    const float room = last && !open ? p->w - x0 - off - 6.0f : x1 - x0 - (open ? 15.0f : 6.0f);
    const int thirds = pl_text_fit(p->c, word, room, open || number != NULL ? 5 : 3);

    pl_band_row(p->c, p->s, &p->line, x0, end, y0, p->foot, lit ? PL_CHOSEN : PL_REST, p->rgb);
    pl_band(p->c, &p->line, x0, end, y0 - 1.05f, y0 + 1.05f, open ? p->rgb : p->s->edge, 255);
    pl_text(p->c, x - fx_text_w(p->c, word, UI_FONT_LARGE, thirds) / 2.0f, mid, word, pl_row_ink(p->s, lit), pl_row_shadow(p->s, lit), thirds);
}

static void helix_lanes(const Dress *p, int draw)
{
    const float low = p->foot - NAMES_H, mid = (PL_TOP + low) / 2.0f;
    float x[ROWS + 1];
    int i;

    x[0] = p->x;
    for (i = 0; i < ROWS; i++) {
        UiGear2Row *r = &p->m->row[i];
        const float end = i == SHAPES ? p->w + FAR : 0.0f;

        x[i + 1] = x[i] + (i == p->cur ? p->w - p->x - (float)(ROWS - 1) * LANE_W : LANE_W);
        if (i == p->cur) {
            helix_open(p, r, i, x[i], x[i + 1], draw);
        } else if (draw) {
            paint(p, r, i, set_of(r), x[i], i == SHAPES ? end : x[i + 1], PL_TOP, low);
            if (i == SHAPES) {
                draw_shape(p, r->picture[set_of(r)], (x[i] + x[i + 1]) / 2.0f + pl_off(&p->line, mid), mid, 3);
            }
        }
        if (draw) {
            helix_name(p, r, i, x[i], x[i + 1]);
        }
        r->spot = pl_band_spot(&p->line, x[i], i == SHAPES ? end : x[i + 1], PL_TOP, p->foot);
    }
    for (i = 0; draw && i < ROWS; i++) {
        pl_seam_here(p->c, p->s, &p->line, x[i], PL_TOP, p->foot, i == p->cur || i == p->cur + 1);
    }
}

void pl_dress(EidosUiCtx *c, int leans, UiGear2Page *m)
{
    const float w = (float)m->in.w, foot = (float)(m->in.h - pl_foot_h(&m->in)), rest = (foot - PL_TOP - OPEN_H) / (float)(ROWS - 1);
    float least, most;
    int draw;
    Dress p;
    FxPart part;

    m->across = leans;
    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = w;
    p.foot = foot;
    p.cur = ui_clamp(m->cur, 0, ROWS - 1);
    p.rgb = 0x18B4B0u;
    p.x = leans ? fmaxf(w - (float)m->in.safe_r - HE_X, 270.0f) : fmaxf(w - (float)m->in.safe_r - HO_X, 279.0f);
    p.cx = fmaxf((float)m->in.safe_l + CX, p.x - (leans ? 132.0f : 153.75f));
    p.cy = (PL_TOP + foot) / 2.0f;
    p.dot = fx_dot(c, THIRDS);
    p.line = pl_line(leans, leans ? p.cy : PL_TOP + (float)p.cur * rest + OPEN_H / 2.0f);
    draw_gear(&p);
    if (m->held >= 0 && m->held < UI_GEAR2_BUTTONS) {
        draw_hand(&p, p.cx + (float)(m->button_x[m->held] - GEAR_W / 2) * p.dot, p.cy + (float)(m->button_y[m->held] - GEAR_H / 2) * p.dot);
    } else if (p.cur < SHAPES - 1) {
        draw_ring(&p);
    }
    pl_off_ends(&p.line, PL_TOP, foot, &least, &most);
    draw = pl_part(c, &part, "gear rows", leans, rows_key(&p), p.x + least - 6.0f, PL_TOP, w, foot);
    if (leans) {
        helix_lanes(&p, draw);
    } else {
        horos_rows(&p, draw);
    }
    if (draw) {
        fx_part_end(c, &part);
    }
    if (!leans) {
        pl_seam(c, p.s, &p.line, p.x, PL_TOP, foot, 1);
    }
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_OPTIONS, m->top.title);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
