/*
 * engine/ui/pages/plasma_cgear.c -- Plasma's C-Gear with one screen: the top
 * bar opens downwards along its slant, the entries at the left and the
 * player's whole board at the right; and the page of the colours.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ui_lang.h"
#include "bw_parts.h"
#include "../fine.h"

#define FOOT    122             /* the row of the band's white line            */
#define PLATE_H 21
#define SHADOW  0x101014
#define BLUE    0x2878F0u
#define GREY    0x8C8C94u
#define WAY     6

/* How far the band is still up in the bar while it comes, frame by frame: it falls with the square, as the battle's
 * plates do; the same backwards while it goes. */
static const u8 k_up[WAY + 1] = { 107, 74, 48, 27, 12, 3, 0 };

typedef struct Lay {
    int narrow;                 /* a 4:3 window: a shorter band                */
    int x;                      /* how far everything moves with the bar's button on a wider page */
    int up;                     /* dots the band is still up                   */
} Lay;

/* The band's leaning ends on row y. */
static int left_end(const Lay *l, int y)
{
    return l->x + 6 + (FOOT + 1 - y) / 2;
}

static int right_end(const Lay *l, int y)
{
    return l->x + (l->narrow ? 364 : 494) + (FOOT + 1 - y) / 2;
}

/* ---- the board: finer than the page's dots, its rows lean with the band, its shapes stand upright ---- */

typedef struct Picture {
    int w, h;
    u8 *rgba;
    u32 key;
} Picture;

static void lay_dot(Picture *o, int x, int y, u32 rgb, int a)
{
    u8 *q;
    int b;

    if (x < 0 || y < 0 || x >= o->w || y >= o->h) {
        return;
    }
    q = o->rgba + ((size_t)y * (size_t)o->w + (size_t)x) * 4;
    b = q[3] * (255 - a) / 255;
    if (a + b == 0) {
        return;
    }
    q[0] = (u8)(((int)(rgb >> 16 & 255u) * a + q[0] * b) / (a + b));
    q[1] = (u8)(((int)(rgb >> 8 & 255u) * a + q[1] * b) / (a + b));
    q[2] = (u8)(((int)(rgb & 255u) * a + q[2] * b) / (a + b));
    q[3] = (u8)(a + b);
}

/* A frame's dot; half: the brightest of four. */
static const u8 *frame_dot(const UiImage *cells, int kind, int step, int x, int y, int half)
{
    const u8 *best = NULL;
    int n, light = -1;

    for (n = 0; n < (half ? 4 : 1); n++) {
        const int sx = step * UI_CGEAR_CELL + (half ? 2 * x + (n & 1) : x), sy = kind * UI_CGEAR_CELL + (half ? 2 * y + (n >> 1) : y);
        const u8 *q = cells->rgba + ((size_t)sy * (size_t)cells->w + (size_t)sx) * 4;
        const int v = q[3] != 0 ? q[0] + q[1] + q[2] : -1;

        if (v > light) {
            light = v;
            best = q;
        }
    }
    return best;
}

/* The chosen entry's frame: a white rim, two dots outside the shape. */
static void frame_rim(Picture *o, const UiImage *cells, int kind, int x, int y)
{
    static u8 in[40][40];
    int i, j, a, b, k;

    memset(in, 0, sizeof in);
    for (j = 0; j < 32; j++) {
        for (i = 0; i < 32; i++) {
            const u8 *q = frame_dot(cells, kind, UI_CGEAR_LIT, i, j, 0);

            in[j + 4][i + 4] = q != NULL && ui_max(q[0], ui_max(q[1], q[2])) >= 90;
        }
    }
    for (j = 0; j < 40; j++) {
        for (i = 0; i < 40; i++) {
            int l = 0, r = 0, u = 0, d = 0, near = 0;

            if (in[j][i]) {
                continue;
            }
            for (k = 0; k < 40; k++) {
                l |= k < i && in[j][k];
                r |= k > i && in[j][k];
                u |= k < j && in[k][i];
                d |= k > j && in[k][i];
            }
            if (l && r && u && d) {
                continue;               /* inside it */
            }
            for (b = -2; b <= 2; b++) {
                for (a = -2; a <= 2; a++) {
                    near |= abs(a) + abs(b) < 4 && j + b >= 0 && j + b < 40 && i + a >= 0 && i + a < 40 && in[j + b][i + a];
                }
            }
            if (near) {
                lay_dot(o, x + i - 4, y + j - 4, 0xFFFFFFu, 255);
            }
        }
    }
}

static void mark(Picture *o, int x, int y, int half, u32 light)
{
    const int r = half ? 2 : 5, out = half ? 5 : 27, ring = half ? 99 : 12, dot = half ? 2 : 2;
    int a, b;

    for (b = -r; b <= r; b++) {
        for (a = -r; a <= r; a++) {
            const int q = a * a + b * b;

            if (q <= out) {
                lay_dot(o, x + a, y + b, q >= ring || q <= dot ? light : 0x303038u, 255);
            }
        }
    }
}

/* The link a frame stands for is switched off. */
static int link_off(const UiCgearMenu *m, int kind)
{
    int i;

    for (i = 0; i < m->n; i++) {
        if (m->entry[i].kind == kind && m->entry[i].on == 0) {
            return 1;
        }
    }
    return 0;
}

/* The board on the band's part from `px`, `pw` dots wide: `o` holds its own dots, `num` of them for `den` page dots. */
static void board_make(Picture *o, const UiCgearMenu *m, const Lay *l, int px, int pw, int x0, int num, int den, int half)
{
    const UiCgearBoard *g = m->board;
    const int py = 17, ph = FOOT - py, unit = half ? 16 : 32, oy = (o->h - 4 * unit) / 2;
    const int chosen = m->shows ? UI_NO_VALUE : m->entry[m->cur].kind;
    int pass, col, row, i, j;

    (void)ph;
    for (pass = 0; pass < 3; pass++) {
        for (col = -5; col < 19; col++) {
            for (row = -3; row < 7; row++) {
                const int there = col >= 0 && col < UI_CGEAR_COLS && row >= 0 && row < g->rows[col < 0 ? 0 : col > 8 ? 8 : col];
                const UiCgearCell *q = there ? &g->cell[col][row] : NULL;
                const int y = oy + (col & 1 ? 0 : unit / 2) + unit * row, middle = y + unit / 2;
                const int x = x0 + unit * col + (o->h + oy - middle) / 2 - oy / 2;
                const int kind = q != NULL ? q->kind : UI_CGEAR_DARK;
                const int seen = kind != UI_CGEAR_DARK, off = seen && link_off(m, kind);
                const int step = !seen ? 0 : off ? (q->mark ? 2 : 0) : q->mark ? UI_CGEAR_LIT : ui_min(col, 8 - col);
                const int a = off ? 170 : seen ? 255 : there ? 150 : 80;

                /* an empty place of the grid: only where the band is, not beside the plates */
                if (!there && (x0 + unit * col + (o->h + oy - (y + unit)) / 2 - oy / 2 + 2) * den / num + px
                                  < px + 1 + (FOOT - (y + unit) * den / num - py) / 2) {
                    continue;
                }
                for (j = 0; pass == 0 && j < unit; j++) {
                    for (i = 0; i < unit; i++) {
                        const u8 *d = frame_dot(g->cells, seen ? kind : UI_CGEAR_PLAIN, step, i, j, half);

                        if (d != NULL && d[3] != 0) {
                            lay_dot(o, x + i, y + j, (u32)d[0] << 16 | (u32)d[1] << 8 | d[2], a);
                        }
                    }
                }
                if (pass == 1 && q != NULL && q->mark && kind == chosen && !half) {
                    frame_rim(o, g->cells, kind, x, y);
                }
                if (pass == 2 && q != NULL && q->mark) {
                    mark(o, x + unit / 2, middle, half, off ? 0x98989Cu : 0xF8F8F8u);
                }
            }
        }
    }
    /* cut along the band's slant at both sides */
    for (j = 0; j < o->h; j++) {
        const int y = j * den / num + py, from = px - 1 + (FOOT - y) / 2, to = right_end(l, y) - 3;

        for (i = 0; i < o->w; i++) {
            const int x = i * den / num + px;

            if (x < from || x >= to) {
                o->rgba[((size_t)j * (size_t)o->w + (size_t)i) * 4 + 3] = 0;
            }
        }
    }
    (void)pw;
}

static void board_draw(EidosUiCtx *c, const UiCgearMenu *m, const Lay *l)
{
    static Picture o;
    const int px = l->x + (l->narrow ? 254 : 278), pw = l->narrow ? 166 : 280, sub = fx_sub(c), room = l->narrow ? 100 : 200;
    int big = room * sub / 288, half = 0, wide, num, den, i, j, k, top;
    u32 key;

    if (m->board->cells == NULL) {
        return;
    }
    if (big < 1) {
        big = 1;
        half = 1;               /* the window has too few pixels for the frames as they are */
    }
    num = sub;                  /* board dots for `big` page dots */
    den = big;
    wide = (half ? 144 : 288) * big / sub;
    key = fx_key(0, m->board, sizeof *m->board);
    key = fx_key(key, l, sizeof l->narrow + sizeof l->x);
    i = m->shows ? UI_NO_VALUE : m->entry[m->cur].kind;
    key = fx_key(key, &i, sizeof i);
    i = link_off(m, UI_CGEAR_WIRELESS) + 2 * link_off(m, UI_CGEAR_ONLINE);
    key = fx_key(key, &i, sizeof i);
    i = sub * 16 + ui_theme_look();
    key = fx_key(key, &i, sizeof i) | 1u;
    if (o.key != key) {
        const int w = pw * num / den & ~1, h = (FOOT - 17) * num / den & ~1;
        const int x0 = (l->narrow ? 5 + (96 - wide) / 2 : 6 + (192 - wide) * 11 / 24) * num / den;

        free(o.rgba);
        o.rgba = (u8 *)calloc((size_t)w * (size_t)h, 4);
        o.w = w;
        o.h = h;
        o.key = key;
        if (o.rgba != NULL) {
            board_make(&o, m, l, px, pw, x0, num, den, half);
        }
    }
    top = (17 - l->up) * sub;
    for (j = 0; o.rgba != NULL && j < o.h; j++) {
        const u32 *d = (const u32 *)(const void *)(o.rgba + (size_t)j * (size_t)o.w * 4);
        const int y = top + j * big, x0 = (px + l->up / 2) * sub;

        if (y < 17 * sub) {
            continue;
        }
        for (i = 0; i < o.w; i = k) {
            const u8 *q = (const u8 *)&d[i];
            int row;

            for (k = i + 1; k < o.w && d[k] == d[i]; k++) {
            }
            for (row = 0; q[3] != 0 && row < big; row++) {
                fx_run_px(c, x0 + i * big, x0 + k * big, y + row, (u32)q[0] << 16 | (u32)q[1] << 8 | q[2], q[3]);
            }
        }
    }
}

/* ---- the menu ---- */

/* The bar opened: its dark ground down to the white line, which goes round it. */
static void band(EidosUiCtx *c, const UiCgearMenu *m, const Lay *l, int foot)
{
    const int clock0 = m->in.w / 2 - 23, clock1 = m->in.w / 2 + 23;
    int y;

    for (y = 13; y < foot + 3; y++) {
        const int x0 = left_end(l, y), x1 = right_end(l, y);

        if (y < 17) {
            /* the bar's own line goes; the clock hangs over the band as it hangs over the bar */
            bw_box(c, x0, y, clock0 - x0, 1, 0x303432u, 255);
            bw_box(c, clock1, y, x1 - clock1, 1, 0x303432u, 255);
        } else if (y < foot) {
            bw_box(c, x0, y, x1 - x0, 1, rx_mix(0x303432u, 0x181818u, y - 17, FOOT - 17), 236);
        }
        if (y >= foot) {
            bw_box(c, x0 - 1, y, x1 - x0 + 2, 1, y == foot + 2 ? RX_PLATE_OL : RX_WHITE, 255);
        } else if (y >= 14) {
            bw_box(c, x0 - 1, y, 3, 1, 0xFFFFFFu, 255);
            bw_box(c, x1 - 2, y, 3, 1, 0xFFFFFFu, 255);
            if (y > 16) {
                bw_box(c, x0 - 2, y, 1, 1, 0x101014u, 255);
                bw_box(c, x1 + 1, y, 1, 1, 0x101014u, 255);
            }
        }
    }
    /* the bar's button, white between its two rules and open to the band */
    for (y = 3; y < 18; y++) {
        const int x0 = m->from.r.x - 4 + (y - 3) / 2, x1 = m->from.r.x + m->from.r.w + (y - 3) / 2;

        if (y == 17) {
            bw_box(c, x0 - 1, y, x1 - x0 + 2, 1, 0x141414u, 255);
        } else {
            bw_box(c, x0, y, x1 - x0, 1, y == 16 ? 0x9A9CA8u : rx_mix(RX_WHITE, RX_WHITE_LO, y - 3, 14), 255);
        }
    }
    bw_box(c, clock1 - 45, 17, 44, 1, 0x141414u, 255);
    ui_text(c, m->from.r.x + 5, 4, ui_tr("C-GEAR"), R(RX_INK), (s32)R(RX_INK_SH), UI_FONT_SMALL, 1);
}

static void plate(EidosUiCtx *c, const UiCgearMenu *m, int i, int x, int y, int w)
{
    const UiCgearEntry *e = &m->entry[i];
    const int lit = i == m->cur && !m->shows, on = e->on == 1, tx = x + LEAN(PLATE_H) / 2 + 14;
    const u32 hue = e->rgb != 0 ? e->rgb : GREY, ink = lit ? RX_INK : e->off ? 0xB8B8C0u : 0xFFFFFFu;
    const s32 shadow = lit ? (s32)RX_INK_SH : SHADOW;
    int right = x + w + LEAN(PLATE_H) / 2 - 7;

    plasma_chip(c, x, y, w, PLATE_H, lit && e->rgb == 0 ? BLUE : e->off ? rx_mix(hue, 0x303038u, 60, 100) : hue, lit, 255);
    if (e->state[0] != '\0') {
        const u32 rgb = lit ? (on ? rx_mix(hue, 0, 40, 100) : 0x505058u) : on ? rx_mix(hue, 0xFFFFFFu, 35, 100) : 0xD8D8E0u;
        const int room = x + w + LEAN(PLATE_H) / 2 - 7 - tx - ui_min(ui_text_w(e->label, UI_FONT_LARGE), 62) - 6;
        const int sw = ui_min(ui_text_w(e->state, UI_FONT_LARGE), room);

        bw_text_in(c, right - sw, y + ui_text_y(PLATE_H, UI_FONT_LARGE), sw, e->state, rgb, shadow, 0);
        right -= sw + 6;
    }
    bw_text_in(c, tx, y + ui_text_y(PLATE_H, UI_FONT_LARGE), right - tx, e->label, ink, shadow, 0);
}

void plasma_cgear(EidosUiCtx *c, UiCgearMenu *m)
{
    const int age = m->in.closing != UI_NEVER ? WAY - (int)ui_min(m->in.closing, (u32)WAY) : (int)ui_min(m->in.age, (u32)WAY);
    EidosUiRect saved;
    Lay l;
    int i, foot;

    l.narrow = m->in.w < 640;
    l.x = l.narrow ? 0 : m->from.r.x - 201;
    l.up = k_up[age];
    foot = FOOT - l.up;
    m->way = WAY;
    m->foot = FOOT + 3;
    bw_box(c, 0, 17, m->in.w, bw_foot(c, &m->in) - 17, 0, 90 * (foot - 15) / (FOOT - 15));
    band(c, m, &l, foot);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, 17, m->in.w, foot - 17);
    for (i = 0; i < m->n; i++) {
        const int second = i >= 4, y = 22 + 25 * (i & 3);
        const int x = l.x + 15 + (FOOT - y - PLATE_H) / 2 + (second ? l.narrow ? 120 : 137 : 0) + l.up / 2;
        const int w = l.narrow ? second ? 115 : 116 : second ? 117 : 133;

        plate(c, m, i, x, y - l.up, w);
        m->entry[i].spot = bw_spot(x + LEAN(PLATE_H), y - l.up, w, PLATE_H);
        m->entry[i].spot.lean_l = m->entry[i].spot.lean_r = 0.5f;
    }
    if (m->board != NULL) {
        board_draw(c, m, &l);
    }
    ui_pop(c, 0, 0, &saved);
    if (!m->shows && m->in.closing == UI_NEVER) {
        ui_theme_pages()->hints(c, &m->in, &m->hints, BLUE);
    }
}

/* ---- the page of the colours ---- */

void plasma_cgear_custom(EidosUiCtx *c, UiCgearCustom *m)
{
    const UiCgearBoard *b = m->board;
    const int foot = bw_foot(c, &m->in), top = foot - 81, left = (m->in.w - 640) / 2;
    const int now = b->cell[m->cur_col][m->cur_row].kind;
    const u32 hue = b->girl ? 0xD04888u : BLUE, edge = rx_mix(hue, 0xFFFFFFu, 35, 100);
    int i;

    plasma_page_ground(c, hue, m->in.w, foot);
    plasma_lean(c, left + 64, 0, 452, top, 0x08080Cu, 0x08080Cu, 120);
    plasma_lean(c, left + 60, 0, 4, top, edge, hue, 255);
    plasma_lean(c, left + 520, 0, 4, top, edge, hue, 255);
    ui_cgear_board_large(c, m, left + 32, (top - 256) / 2, 0xF8F8F8u, m->in.w);
    plasma_band(c, 0, top, m->in.w, 81, 255);
    i = bw_text(c, left + 14, top + 8, m->top.title, 0xFFFFFFu, SHADOW);
    i = ui_min(ui_text_w(m->words, UI_FONT_LARGE), left + 628 - i - 12);
    bw_text_in(c, left + 628 - i, top + 8, i, m->words, m->refused ? RX_ACCENT : 0xC8C8D0u, SHADOW, 0);
    for (i = 0; i < UI_CGEAR_SHAPES; i++) {
        const int x = left + 8 + 56 * i, on = i == b->shape;

        plasma_chip(c, x, top + 29, 48, 44, on ? hue : GREY, on, 255);
        if (on) {
            plasma_lean(c, x + 13, top + 33, 31, 36, 0x101014u, 0x101014u, 255);
        }
        ui_cgear_cell(c, m->shape[i], on ? UI_CGEAR_ONLINE : UI_CGEAR_PLAIN, UI_CGEAR_LIT, x + 22, top + 35, 1, 255);
        m->shape_spot[i] = bw_spot(x + 22, top + 29, 48, 44);
        m->shape_spot[i].lean_l = m->shape_spot[i].lean_r = 0.5f;
    }
    for (i = 0; i < UI_CGEAR_KINDS; i++) {
        const int x = left + 306 + 64 * i, on = i == now, off = m->color[i].off;
        const u32 tip = i != UI_CGEAR_DARK ? b->rgb[i] : 0x505058u;

        plasma_chip(c, x, top + 29, 56, 44, off ? rx_mix(tip, 0x303038u, 65, 100) : tip, on, 255);
        if (m->color[i].label[0] != '\0') {
            bw_text_in(c, x + 21, top + 29 + ui_text_y(44, UI_FONT_LARGE), 44, m->color[i].label, on ? RX_INK : off ? 0x707078u : 0xF8F8F8u, on ? (s32)RX_INK_SH : SHADOW, 1);
        } else {
            plasma_lean(c, x + 27, top + 44, 16, 14, b->rgb[i], b->rgb[i], off ? 80 : 255);
            plasma_lean(c, x + 27, top + 44, 16, 1, 0x808088u, 0x808088u, 255);
        }
        m->color[i].spot = bw_spot(x + 22, top + 29, 60, 44);
        m->color[i].spot.lean_l = m->color[i].spot.lean_r = 0.5f;
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, hue);
}
