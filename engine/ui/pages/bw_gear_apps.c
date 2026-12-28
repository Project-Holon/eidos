/*
 * engine/ui/pages/bw_gear_apps.c -- WIRELESS, ONLINE and the C-Gear's help.
 * Harmonia shows them on the C-Gear's own screen at the right, Plasma on
 * the band at the foot.  The world stays in sight beside them.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../textbox.h"

#define PALE    0xF8F8F8u
#define SHADE   0x101014
#define GREEN   0x40D080u
#define GREEN_S 0x062010
#define PANEL_W 296             /* the screen with its frame, at the right edge */
#define BLUE    0x2878F0u
#define ONLINE  0x1090F8u

void bw_hexagon(EidosUiCtx *c, int cx, int cy, int w, int h, int t, u32 line, u32 fill, int a)
{
    int y;

    for (y = -h; y <= h; y++) {
        const int d = y < 0 ? -y : y, q = w - d * w / 2 / h, r = d > h - t ? 0 : q - t - t / 3;

        bw_box(c, cx - q, cy + y, 2 * q, 1, line, a);
        if (r > 0) {
            bw_box(c, cx - r, cy + y, 2 * r, 1, fill, a);
        }
    }
}

/* The C-Gear's round mark with its pointer. */
static void knob(EidosUiCtx *c, int cx, int cy, int len)
{
    int x, y;

    for (y = -6; y <= 6; y++) {
        for (x = -6; x <= 6; x++) {
            const int q = x * x + y * y;

            if (q <= 38) {
                bw_box(c, cx + x, cy + y, 1, 1, q > 26 ? 0x101014u : q > 10 ? 0xE8E8E8u : q > 5 ? 0x909098u : PALE, 255);
            }
        }
    }
    for (y = 0; y < len; y++) {
        bw_box(c, cx + 4 + y, cy - 5 - y, 2, 2, PALE, 255);
    }
    bw_box(c, cx + 3 + len, cy - 7 - len, 4, 4, PALE, 255);
}

typedef struct Lines {
    EidosUiCtx *c;
    int x, y, w, step, left, font;
    u32 rgb;
    s32 shadow;
} Lines;

static void lines_one(void *user, const char *start, int len)
{
    Lines *l = (Lines *)user;
    char line[200];

    if (l->left-- <= 0) {
        return;
    }
    snprintf(line, sizeof line, "%.*s", len, start);
    if (l->font == UI_FONT_SMALL) {
        bw_text_small(l->c, l->x, l->y, l->w, line, l->rgb, l->shadow, 1);
    } else {
        bw_text_in(l->c, l->x, l->y, l->w, line, l->rgb, l->shadow, 1);
    }
    l->y += l->step;
}

/* The words in the middle of a place w wide: the lines they have, or as many as they need, max at the most. */
static int lines_middle(EidosUiCtx *c, int x, int y, int w, int step, int max, int font, const char *s, u32 rgb, s32 shadow)
{
    Lines l = { c, x, y, w, step, max, font, rgb, shadow };

    (void)ui_wrap(s, w, font, lines_one, &l);
    return max - (l.left > 0 ? l.left : 0);
}

enum { EVEN_WORDS = 48, EVEN_LINES = 5 };

static int upper(const char *s)
{
    return *s >= 'A' && *s <= 'Z';
}

/* The sentence on lines about as long as each other, at least `least` of them and none wider than w.  A line does
 * not end between two capitals ("Pokemon Dream World") where that can be helped.  A sentence that cannot be cut so
 * keeps its own line ends. */
static void even_lines(const char *s, int w, int least, char *out, size_t cap)
{
    char flat[300], piece[300];
    int at[EVEN_WORDS + 1], from[EVEN_LINES + 1][EVEN_WORDS + 1], n = 0, i, j, k, len;
    s32 best[EVEN_LINES + 1][EVEN_WORDS + 1];

    snprintf(out, cap, "%s", s);
    len = snprintf(flat, sizeof flat, "%s", s);
    if (len >= (int)sizeof flat) {
        return;
    }
    for (i = 0; i < len; i++) {
        if (flat[i] == '\n') {
            flat[i] = ' ';
        }
        if (flat[i] != ' ' && (i == 0 || flat[i - 1] == ' ')) {
            if (n == EVEN_WORDS) {
                return;
            }
            at[n++] = i;
        }
    }
    at[n] = len + 1;
    for (k = 0; k <= EVEN_LINES; k++) {
        for (j = 0; j <= n; j++) {
            best[k][j] = k == 0 && j == 0 ? 0 : -1;
            from[k][j] = 0;
        }
    }
    for (k = 1; k <= EVEN_LINES; k++) {
        for (j = 1; j <= n; j++) {
            for (i = 0; i < j; i++) {
                int wide;
                s32 cost;

                if (best[k - 1][i] < 0) {
                    continue;
                }
                snprintf(piece, sizeof piece, "%.*s", at[j] - 1 - at[i], flat + at[i]);
                wide = ui_text_w(piece, UI_FONT_LARGE);
                if (wide > w) {
                    continue;
                }
                cost = best[k - 1][i] + (s32)(wide * wide);
                if (i > 0 && upper(flat + at[i]) && upper(flat + at[i - 1]) && flat[at[i] - 2] != ',' && flat[at[i] - 2] != '.') {
                    cost += 200000;
                }
                if (best[k][j] < 0 || cost < best[k][j]) {
                    best[k][j] = cost;
                    from[k][j] = i;
                }
            }
        }
    }
    for (k = ui_min(least, n); k <= EVEN_LINES && (k == 0 || best[k][n] < 0); k++) { }
    if (k > EVEN_LINES || cap <= (size_t)len) {
        return;
    }
    memcpy(out, flat, (size_t)len + 1);
    for (j = from[k][n]; j > 0; j = from[--k][j]) {
        out[at[j] - 1] = '\n';
    }
}

static int lit(const UiGearButton *b)
{
    return b->lit && !b->off;
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

/* The panel with the C-Gear's hexagons on its ground; returns its left edge. */
static int gear_panel(EidosUiCtx *c, const UiPageIn *in, const UiPageTop *top, UiSpot *panel)
{
    const int x = in->w - PANEL_W, foot = bw_foot(c, in), sx = x + 10, sw = PANEL_W - 14;
    int i, y;

    harmonia_gear_screen(c, sx, sw, foot);
    for (i = 0; sx + 34 + i * 33 < sx + sw - 28; i++) {
        for (y = 48 + (i & 1) * 18; y < foot - 33; y += 36) {
            bw_hexagon(c, sx + 34 + i * 33, y, 19, 16, 2, 0x0C2C1Cu, 0x060A06u, 255);
        }
    }
    harmonia_gear_head(c, sx - 6, sw + 6, top, top->title);
    *panel = bw_spot(sx - 4, 0, in->w - sx + 4, foot);
    return x;
}

void harmonia_wireless(EidosUiCtx *c, UiWirelessPage *m)
{
    static const u32 k_line[2] = { 0xF89818u, 0xF89818u }, k_fill[2] = { 0xA81888u, 0xA81888u };
    const int x = gear_panel(c, &m->in, &m->top, &m->panel), down = (bw_foot(c, &m->in) - 343) / 2;
    int i;

    for (i = 0; i < m->n_button; i++) {
        UiGearButton *b = &m->button[i];
        const int cx = x + 84 + 128 * i, cy = 124 + down;

        if (lit(b)) {
            bw_hexagon(c, cx, cy, 64, 54, 8, PALE, PALE, 255);
        }
        bw_hexagon(c, cx, cy, 62, 52, 5, b->off ? 0x684010u : k_line[i], b->off ? 0x30102Cu : k_fill[i], 255);
        if (!b->off) {
            knob(c, cx, cy - 30, 16);
        }
        bw_text_in(c, cx - 52, cy - (b->off ? 16 : 14), 104, b->label, b->off ? 0x887888u : 0xFFFFFFu, b->off ? 0x180818 : 0x300828, 1);
        (void)lines_middle(c, cx - 54, cy + 4, 108, 11, 3, UI_FONT_SMALL, b->words,
                           b->off ? 0x786878u : b->calls ? 0xFFF080u : 0xF8D8F0u, b->off ? 0x180818 : 0x300828);
        b->spot = bw_spot(cx - 62, cy - 52, 124, 104);
    }
    for (i = 0; i < m->n_fact; i++) {
        const int y = 208 + 30 * i + down, w = ui_min(ui_text_w(m->fact[i].value, UI_FONT_LARGE), 100);

        bw_box(c, x + 22, y, 248, 24, 0x0C2C1Cu, 255);
        bw_box(c, x + 23, y + 1, 246, 22, 0x08140Cu, 255);
        bw_text_in(c, x + 32, y + ui_text_y(24, UI_FONT_LARGE), 220 - w, m->fact[i].name, GREEN, GREEN_S, 0);
        bw_text_in(c, x + 260 - w, y + ui_text_y(24, UI_FONT_LARGE), w, m->fact[i].value, PALE, GREEN_S, 0);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

void harmonia_gear_online(EidosUiCtx *c, UiOnlinePage *m)
{
    const int x = gear_panel(c, &m->in, &m->top, &m->panel), down = (bw_foot(c, &m->in) - 343) / 2;
    const int cx = x + 146, cy = 126 + down, rest = m->said != NULL;
    int i, w, h;

    if (lit(&m->button) && !rest) {
        bw_hexagon(c, cx, cy, 86, 71, 8, PALE, PALE, 255);
    }
    bw_hexagon(c, cx, cy, 84, 69, 5, rest ? 0x123860u : ONLINE, rest ? 0x081828u : 0x0C3048u, 255);
    knob(c, cx, cy - 30, 16);
    bw_text_in(c, cx - 70, cy + 2, 140, m->button.label, rest ? 0x788090u : 0xFFFFFFu, SHADE, 1);
    m->button.spot = bw_spot(cx - 84, cy - 69, 168, 138);
    if (!rest) {
        /* (the English sentence is cut as in the drawing) */
        static const char k_flat[] = "You can let your Pok\xC3\xA9mon play\nin the Pok\xC3\xA9mon Dream World on the Internet.",
                          k_cut[] = "You can let your Pok\xC3\xA9mon play in\nthe Pok\xC3\xA9mon Dream World\non the Internet.";
        char t[300];
        int tall;

        if (strcmp(m->button.words, k_flat) == 0) {
            snprintf(t, sizeof t, "%s", k_cut);
        } else {
            even_lines(m->button.words, 214, 3, t, sizeof t);
        }
        tall = ui_max(ui_wrap(t, 240, UI_FONT_LARGE, NULL, NULL), 3) * 19 + 17;

        bw_box(c, x + 22, 216 + down, 248, tall, 0x0C2C1Cu, 255);
        bw_box(c, x + 23, 217 + down, 246, tall - 2, 0x08140Cu, 255);
        (void)lines_middle(c, x + 26, 224 + down, 240, 19, 5, UI_FONT_LARGE, t, 0x60E0A0u, GREEN_S);
    } else {
        ui_letters(NULL, m->said, 0, 0, 0, 0, &w, &h);
        i = h > 17 || m->ask.n == 0 ? 54 : 34;
        harmonia_white_window(c, x + 18, 210 + down, 256, i);
        ui_letters(c, m->said, x + 30, 210 + down + (h > 17 ? (54 - h) / 2 : ui_text_y(i, UI_FONT_LARGE)), R(0x484850u), R(0xC8C8D0u),
                   NULL, NULL);
        for (w = 0; w < m->ask.n; w++) {
            harmonia_plate(c, x + 132, 216 + i + 32 * w + down, 140, 28, m->ask.label[w], w == m->ask.cur, w == m->ask.n - 1,
                           &m->ask.spot[w]);
        }
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

void harmonia_gear_help(EidosUiCtx *c, UiHelpPage *m)
{
    const int x = gear_panel(c, &m->in, &m->top, &m->panel), foot = bw_foot(c, &m->in), left = x + 24;
    const int step = m->n_line > 6 ? 18 : 21;
    char t[24];
    int i;

    bw_box(c, left, 44, 252, foot - 95, 0x060A06u, 225);
    if (m->mark != NULL) {
        ui_image(c, x + 44 - m->mark->w / 2, 68 - m->mark->h / 2, m->mark, 1);
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->n_page);
    i = ui_text_w(t, UI_FONT_LARGE);
    bw_text_in(c, x + 78, 60, 184 - i, m->title, 0xFFFFFFu, SHADE, 0);
    bw_text_right(c, x + 270, 60, t, 0x20C060u, GREEN_S);
    bw_box(c, x + 22, 96, 248, 1, 0x20804Cu, 255);
    bw_box(c, x + 22, 96, 60, 1, 0x20C060u, 255);
    for (i = 0; i < m->n_line; i++) {
        bw_text_in(c, left, 108 + step * i, 250, m->line[i], 0xE0F8E8u, 0x0C2014, 0);
    }
    for (i = 0; i < m->n_page; i++) {
        bw_hexagon(c, x + 47 + 18 * i + 9 * (12 - m->n_page), foot - 75, 7, 6, 2, i == m->page ? PALE : 0x20804Cu,
                   i == m->page ? 0x20C060u : 0x08140Cu, 255);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

void plasma_wireless(EidosUiCtx *c, UiWirelessPage *m)
{
    static const u32 k_hue[2] = { 0x48B018u, 0xF08A24u };
    const int foot = bw_foot(c, &m->in), y = foot - 95, left = m->in.safe_l, right = m->in.w - m->in.safe_r;
    int i;

    plasma_band(c, 0, y, m->in.w, 95, 255);
    bw_text(c, left + 14, y + 8, m->top.title, 0xF8B060u, SHADE);
    for (i = 0; i < m->n_button; i++) {
        UiGearButton *b = &m->button[i];
        const int x = left + 14 + 202 * i, on = lit(b);

        plasma_chip(c, x, y + 28, 190, 56, b->off ? 0x606068u : k_hue[i], on, 255);
        bw_text_in(c, x + 42, y + 40, 148, b->label, b->off ? 0x808088u : on ? RX_INK : PALE, b->off || !on ? SHADE : (s32)RX_INK_SH, 0);
        bw_text_small(c, x + 34, y + 60, 152, b->words, b->off ? 0x808088u : on ? (b->calls ? 0x2A7A08u : 0x505058u) : 0xC8C8D0u, -1, 0);
        b->spot = bw_spot(x + 28, y + 28, 190, 56);
        b->spot.lean_l = b->spot.lean_r = 0.5f;
    }
    for (i = 0; i < m->n_fact; i++) {
        const int yy = y + 14 + 24 * i, x = right - 188 - 12 * i, w = ui_min(ui_text_w(m->fact[i].value, UI_FONT_LARGE), 80);

        if (i > 0) {
            bw_box(c, x, yy - 5, right - 14 - x, 1, 0xFFFFFFu, 40);
        }
        bw_text_in(c, x, yy, right - 20 - w - x, m->fact[i].name, 0xA8A8B0u, SHADE, 0);
        bw_text_in(c, right - 14 - w, yy, w, m->fact[i].value, 0xFFFFFFu, SHADE, 0);
    }
    m->panel = bw_spot(0, y, m->in.w, 95);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0x48B018u);
}

void plasma_gear_online(EidosUiCtx *c, UiOnlinePage *m)
{
    const int foot = bw_foot(c, &m->in), y = foot - 77, left = m->in.safe_l, right = m->in.w - m->in.safe_r;
    const int rest = m->said != NULL, on = lit(&m->button) && !rest;
    int i, h;

    plasma_band(c, 0, y, m->in.w, 77, 255);
    bw_text(c, left + 14, y + 7, m->top.title, 0x80B8F8u, SHADE);
    plasma_chip(c, left + 14, y + 28, 200, 38, rest ? 0x606068u : BLUE, on, 255);
    bw_text_in(c, left + 34, y + 28 + ui_text_y(38, UI_FONT_LARGE), 188, m->button.label, rest ? 0x808088u : on ? RX_INK : PALE,
               on ? (s32)RX_INK_SH : SHADE, 1);
    m->button.spot = bw_spot(left + 33, y + 28, 200, 38);
    m->button.spot.lean_l = m->button.spot.lean_r = 0.5f;
    if (!rest) {
        const int wide = ui_min(right - left - 272, 250);
        char t[300];

        even_lines(m->button.words, wide, 2, t, sizeof t);
        bw_words(c, left + 262, y + 22, wide, 18, 9, 3, t, 0xE8E8F0u, SHADE);
    } else {
        ui_letters(NULL, m->said, 0, 0, 0, 0, NULL, &h);
        ui_letters(c, m->said, left + 262, y + (m->ask.n > 0 ? (h > 17 ? 2 : 7) : 22), R(0xFFFFFFu), R(0x101014u), NULL, NULL);
        for (i = 0; i < m->ask.n; i++) {
            plasma_key_plate(c, left + 250 + 120 * i, y + (h > 17 ? 37 : 32), 110, 34, m->ask.label[i], BLUE, i == m->ask.cur, &m->ask.spot[i]);
        }
    }
    m->panel = bw_spot(0, y, m->in.w, 77);
    ui_theme_pages()->hints(c, &m->in, &m->hints, BLUE);
}

void plasma_gear_help(EidosUiCtx *c, UiHelpPage *m)
{
    const int foot = bw_foot(c, &m->in), y = foot - 111, left = m->in.safe_l, right = m->in.w - m->in.safe_r;
    const int step = m->n_page > 0 ? ui_min((right - left - 160) / m->n_page, 40) : 40;
    char t[24];
    int i;

    plasma_band(c, 0, y, m->in.w, 111, 255);
    plasma_lean(c, left + 14, y - 36, 96, 74, 0x141414u, 0x141414u, 255);
    plasma_lean(c, left + 15, y - 35, 94, 72, 0xFFFFFFu, 0xDCDEE8u, 255);
    if (m->mark != NULL) {
        ui_image(c, left + 80 - m->mark->w, y + 2 - m->mark->h, m->mark, 2);
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->n_page);
    bw_text_in(c, left + 136, y + 8, right - left - 190, m->title, 0xFFFFFFu, SHADE, 0);
    bw_text_right(c, right - 12, y + 8, t, RX_ACCENT, SHADE);
    bw_words(c, left + 136, y + 30, right - left - 150, 17, 0, 3, m->words, 0xE8E8F0u, SHADE);
    for (i = 0; i < m->n_page; i++) {
        const int on = i == m->page;

        plasma_lean(c, left + 136 + step * i, y + 93, step - 8, 8, on ? 0xFFFFFFu : 0x505058u, on ? 0xDCDEE8u : 0x404048u, 255);
    }
    m->panel = bw_spot(0, y, m->in.w, 111);
    ui_theme_pages()->hints(c, &m->in, &m->hints, BLUE);
}
