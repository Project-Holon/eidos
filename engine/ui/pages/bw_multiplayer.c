/*
 * engine/ui/pages/bw_multiplayer.c -- the title's Multiplayer screen: the
 * ways to play with the player's games, and the player's look.  Harmonia:
 * the DS PC's desk, its slate list and its buttons.  Plasma: the list from
 * the left edge, the player on a plate at the right, the ways on the band.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../ui_lang.h"

#define PALE   0xF8F8F8u
#define INK    0x404048u
#define INK_SH 0xC8C8D0
#define FAINT  0x707078u
#define DARK   0x202024
#define RED    0xF83030u
#define SHADE  0x101014

static const UiSpot k_nowhere;

static void upper(char *out, size_t cap, const char *s)
{
    size_t i;

    for (i = 0; s[i] != '\0' && i + 1 < cap; i++) {
        out[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 'a' + 'A' : s[i]);
        /* the small letters with an accent of the two bytes C3 A0 to C3 BE */
        if (i > 0 && (u8)s[i - 1] == 0xC3u && (u8)s[i] >= 0xA0u && (u8)s[i] <= 0xBEu && (u8)s[i] != 0xB7u) {
            out[i] = (char)((u8)s[i] - 0x20u);
        }
    }
    out[i] = '\0';
}

static void hub_spots_clear(UiTogetherPage *m)
{
    int i;

    for (i = 0; i < UI_TOGETHER_ACTS; i++) {
        m->act[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_TOGETHER_GAMES; i++) {
        m->game[i].spot = k_nowhere;
    }
    m->list = m->code_spot = k_nowhere;
}

static void look_spots_clear(UiLookPage *m)
{
    int i;

    for (i = 0; i < UI_LOOK_ROWS; i++) {
        memset(m->row[i].shades, 0, sizeof m->row[i].shades);
        m->row[i].spot = k_nowhere;
    }
    m->done_spot = k_nowhere;
}

/* What the chosen thing does, in one line. */
static const char *hub_words(const UiTogetherPage *m, char *t, size_t n)
{
    if (m->notice[0] != '\0') {
        return m->notice;
    }
    if (m->cur_act >= 0 && m->cur_act < m->n_act) {
        const UiTogetherAct *a = &m->act[m->cur_act];

        snprintf(t, n, a->foot[0] != '\0' ? "%s %s." : "%s", a->line, a->foot);
        return t;
    }
    return m->cur_game >= 0 && m->cur_game < m->n ? m->game[m->cur_game].line : "";
}

/* A shadow on the ground, half as high as `half` twice. */
static void shadow(EidosUiCtx *c, int cx, int y, int wide, int rows, int from, int to)
{
    int k;

    for (k = from; k < to; k++) {
        const int d = 2 * k + 1 - rows;

        bw_box(c, cx - wide * (rows * rows - d * d) / (rows * rows), y + k, 2 * (wide * (rows * rows - d * d) / (rows * rows)), 1, 0x505058u, 150);
    }
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

static void h_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, int on, const UiImage *pointer, UiSpot *spot)
{
    char t[96];

    upper(t, sizeof t, label);
    harmonia_oct(c, x, y, w, h, 6, 0, DARK, DARK, 255);
    harmonia_oct(c, x, y, w, h, 6, 1, on ? 0xD0D0D8u : 0x707078u, on ? 0xA0A0A8u : 0x606068u, 255);
    harmonia_oct(c, x, y, w, h, 6, 2, lit ? 0x808088u : on ? 0x5C5C64u : 0x4A4A50u, lit ? 0x5C5C64u : on ? 0x3C3C44u : 0x3C3C40u, 255);
    bw_label(c, x + 9, y, w - 18, h, t, on ? PALE : 0x9A9AA2u, DARK, 1, 0);
    if (lit && pointer != NULL) {
        ui_image(c, x + w - 24, y - 10, pointer, 2);
    }
    *spot = bw_spot(x, y, w, h);
}

static void h_ground(EidosUiCtx *c, const UiPageIn *in, int foot, const char *title)
{
    int i;

    bw_box(c, 0, 0, in->w, foot, 0x8E8E92u, 255);
    for (i = 0; i < foot; i += 3) {
        bw_box(c, 0, i, in->w, 1, 0x9E9EA2u, 255);
    }
    for (i = 0; i < in->w; i += 3) {
        bw_box(c, i, 0, 1, foot, 0x9E9EA2u, 255);
    }
    i = in->safe_l + ui_max(186, ui_text_w(title, UI_FONT_LARGE) + 24);
    bw_box(c, 0, 2, i, 17, 0x188C98u, 255);
    bw_box(c, 0, 2, i - 1, 3, 0x109098u, 255);
    bw_box(c, 0, 5, i - 1, 13, 0x62E8F8u, 255);
    bw_text(c, in->safe_l + 8, 3, title, INK, 0x9CF4FC);
}

static void h_me(EidosUiCtx *c, int x, int y, const char *label, const char *me)
{
    harmonia_paper_window(c, x + 4, y + 26, 178, 42);
    bw_text_in(c, x + 12, y + 33, 162, label, FAINT, INK_SH, 0);
    bw_text_in(c, x + 12, y + 50, 162, me, INK, INK_SH, 0);
}

static void h_game(EidosUiCtx *c, UiTogetherGame *g, int x, int y, int w, int lit)
{
    const int badge = ui_text_w(g->badge, UI_FONT_SMALL) + 6;

    harmonia_oct(c, x, y, w, 33, 5, 0, lit ? RED : 0x141414u, lit ? RED : 0x141414u, 255);
    harmonia_oct(c, x, y, w, 33, 5, 1, lit ? RED : 0x505058u, lit ? RED : 0x505058u, 255);
    harmonia_oct(c, x, y, w, 33, 5, 2, lit ? 0x5C5C64u : 0x303034u, lit ? 0x46464Eu : 0x28282Cu, 255);
    bw_box(c, x + 6, y + 6, 3, 21, g->on ? g->rgb : 0x707070u, 255);
    bw_text_in(c, x + 15, y + 3, w - 28 - badge, g->title, g->on ? PALE : 0x9A9AA2u, DARK, 0);
    bw_box(c, x + w - 8 - badge, y + 5, badge, 10, g->on ? g->rgb : 0x707070u, 255);
    bw_text_small(c, x + w - 5 - badge, y + 6, badge, g->badge, 0x101010u, -1, 0);
    bw_text_small(c, x + 15, y + 20, w - 26, g->line, 0xB8B8C0u, -1, 0);
    g->spot = bw_spot(x, y, w, 36);
}

void harmonia_together(EidosUiCtx *c, UiTogetherPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, right = m->in.w - m->in.safe_r, up = ui_max(0, foot - 343);
    const int wide = ui_max(0, right - left - 640), lx = left + 196, lw = 266 + wide, bx = right - 164;
    char t[256];
    int i, ways = 0, step, high, k = 0;

    hub_spots_clear(m);
    h_ground(c, &m->in, foot, m->top.title);
    h_me(c, left, 0, m->me_label, m->me);
    shadow(c, left + 92, 226 + up, 84, 20, 0, 20);
    if (m->figure != NULL) {
        ui_image(c, left + 12, 82 + up, m->figure, 2);
    }
    harmonia_paper_window(c, left + 4, 262 + up, 178, 40);
    bw_text_in(c, left + 12, 274 + up, 160, m->top.right, FAINT, INK_SH, 0);
    /* the games */
    bw_box(c, lx, 8, lw, 296 + up, DARK, 255);
    bw_box(c, lx + 1, 9, lw - 2, 294 + up, 0x3A3A40u, 255);
    bw_text(c, lx + 10, 14, m->games_label, PALE, DARK);
    m->seen = ui_clamp((267 + up) / 38, 1, UI_TOGETHER_GAMES);
    for (i = 0; i < m->seen; i++) {
        const int y = 34 + 38 * i, w = lw - 16 - (m->total > m->seen ? 8 : 0);

        if (i < m->n) {
            h_game(c, &m->game[i], lx + 8, y, w, i == m->cur_game);
        } else {
            harmonia_oct(c, lx + 8, y, w, 33, 5, 0, 0x141414u, 0x141414u, 255);
            harmonia_oct(c, lx + 8, y, w, 33, 5, 1, 0x505058u, 0x505058u, 255);
            harmonia_oct(c, lx + 8, y, w, 33, 5, 2, 0x303034u, 0x28282Cu, 255);
        }
    }
    if (m->total == 0) {
        bw_text_in(c, lx + 8, 34 + ui_text_y(33, UI_FONT_LARGE), lw - 16, m->none, 0xA8A8B0u, DARK, 1);
    } else if (m->total > m->seen) {
        const int all = 38 * m->seen - 5;

        bw_box(c, lx + lw - 11, 34, 4, all, 0x202024u, 255);
        bw_box(c, lx + lw - 11, 34 + all * m->first / m->total, 4, ui_max(8, all * m->seen / m->total), PALE, 255);
        bw_note_bar(lx + lw - 11, 34, 4, all, m->first, m->seen, m->total);
    }
    m->list = bw_spot(lx, 30, lw, 270 + up);
    /* the ways to play, with BACK at their foot */
    for (i = 0; i < m->n_act; i++) {
        ways += m->act[i].kind != UI_TOGETHER_BACK;
    }
    step = ui_min(38, (262 + up) / ui_max(ways, 1));
    high = ui_min(32, step - 4);
    for (i = 0; i < m->n_act; i++) {
        const int back = m->act[i].kind == UI_TOGETHER_BACK;

        h_button(c, bx, back ? 276 + up : 10 + step * k, 156, back ? 32 : high, m->act[i].label, i == m->cur_act, m->act[i].on, m->pointer, &m->act[i].spot);
        k += !back;
    }
    if (10 + step * ways <= 162 + up) {
        const int y = 14 + step * ways;

        harmonia_paper_window(c, bx, y, 156, 56);
        bw_text_in(c, bx + 8, y + 8, 140, m->code_label, FAINT, INK_SH, 0);
        bw_box(c, bx + 8, y + 28, 140, 18, 0xFFFFFFu, 255);
        bw_box(c, bx + 8, y + 46, 140, 1, INK, 255);
        bw_text(c, bx + 12, y + 29, "________", 0xA8A8B0u, -1);
        m->code_spot = bw_spot(bx, y, 156, 56);
    }
    harmonia_say(c, left + 4, 308 + up, right - left - 8, 32, hub_words(m, t, sizeof t));
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

void harmonia_look(EidosUiCtx *c, UiLookPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, right = m->in.w - m->in.safe_r, up = ui_max(0, foot - 343);
    const int x = left + 196, w = ui_min(right - 8 - x, 560), step = 46 + up / 8;
    int i, j;

    look_spots_clear(m);
    h_ground(c, &m->in, foot, m->top.title);
    h_me(c, left, 0, m->top.title, m->me);
    shadow(c, left + 50, 228 + up, 42, 16, 0, 16);
    shadow(c, left + 140, 228 + up, 30, 16, 2, 14);
    if (m->figure != NULL) {
        ui_image(c, left - 34, 82 + up, m->figure, 2);
    }
    if (m->walker != NULL) {
        ui_image(c, left + 108, 178 + up, m->walker, 2);
    }
    for (i = 0; i < UI_LOOK_ROWS; i++) {
        UiLookRow *r = &m->row[i];
        const int y = 8 + step * i, ty = y + (r->n > 0 ? 6 : 14);

        harmonia_paper_window(c, x, y, w, 40);
        if (i == m->cur) {
            bw_box(c, x, y + 3, w - 2, 36, RED, 255);
            bw_box(c, x + 2, y + 5, w - 6, 32, 0xFFF0F0u, 255);
        }
        bw_text_in(c, x + 12, ty, 200, r->label, INK, INK_SH, 0);
        bw_text_right(c, x + w - 12, ty, r->value, INK, INK_SH);
        r->spot = bw_spot(x, y, w, 44);
        if (r->n > 0) {
            bw_box(c, x + 10 + 20 * r->chosen, y + 21, 22, 16, RED, 255);
        }
        for (j = 0; j < r->n && j < UI_LOOK_SHADES; j++) {
            bw_box(c, x + 12 + 20 * j, y + 23, 18, 12, DARK, 255);
            bw_box(c, x + 13 + 20 * j, y + 24, 16, 10, r->shade[j], 255);
            r->shades[j] = bw_spot(x + 11 + 20 * j, y + 20, 20, 19);
        }
    }
    h_button(c, x, 8 + step * UI_LOOK_ROWS + 2, w, 26, m->done, m->cur == UI_LOOK_DONE, 1, NULL, &m->done_spot);
    harmonia_say(c, left + 4, 262 + up, 178, 50, m->notice[0] != '\0' ? m->notice : m->others);
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define HUE 0xE8A020u

/* A dark plate from the left edge, white when it is chosen; end is its right end at the foot. */
static void p_plate(EidosUiCtx *c, int y, int h, int end, int lit, int a)
{
    const int top = end + h / 2;

    rx_slab(c, y, h, 0, 0, top * FP, end * FP, 0, h, 0, 0, lit ? 0x141414u : 0, lit ? 0x141414u : 0, lit ? 255 : a);
    if (lit) {
        rx_slab(c, y, h, 0, 0, top * FP, end * FP, 1, h - 1, 0, INSET, RX_WHITE, RX_WHITE_LO, 255);
        rx_slab(c, y, h, (top - 9) * FP, (end - 9) * FP, top * FP, end * FP, 1, h - 1, 0, INSET, rx_mix(HUE, 0xFFFFFFu, 40, 100), HUE, 255);
    }
}

/* The player's golden plate, from row 30 to the band. */
static void p_gold(EidosUiCtx *c, int x, int high)
{
    plasma_lean(c, x, 30, 184, high - 30, 0x141414u, 0x141414u, 255);
    plasma_lean(c, x + 2, 32, 180, high - 32, rx_mix(HUE, 0xFFFFFFu, 35, 100), HUE, 255);
    plasma_lean(c, x + 190, 32, 5, high - 32, HUE, HUE, 255);
}

/* A row's right end at its foot, beside the golden plate. */
static int p_end(int gold, int up, int y, int h)
{
    return gold + 24 - (y + h - 60 - up) / 2;
}

void plasma_together(EidosUiCtx *c, UiTogetherPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, right = m->in.w - m->in.safe_r, high = foot - 93, up = high - 250;
    const int gold = right - 224, ways = m->n_act - (m->n_act > 0 && m->act[m->n_act - 1].kind == UI_TOGETHER_BACK);
    const int cols = ways > 4 ? (ways + 1) / 2 : 4, wide = ui_min((right - left - 640) / 4, 40), step = (156 + ui_max(wide, 0)) * 4 / cols;
    char t[256];
    int i;

    hub_spots_clear(m);
    plasma_page_ground(c, HUE, m->in.w, foot);
    bw_text(c, left + 14, 5, m->top.title, 0xFFFFFFu, SHADE);
    bw_text_right(c, right - 10, 5, m->top.right, 0xC8B888u, SHADE);
    p_gold(c, gold, high);
    if (m->figure != NULL) {
        ui_image(c, right - 168, high - 160, m->figure, 2);
    }
    bw_text(c, left + 14, 30, m->games_label, 0xF0C858u, SHADE);
    m->seen = ui_clamp((high - 48) / 38, 1, UI_TOGETHER_GAMES);
    for (i = 0; i < m->seen; i++) {
        const int y = 48 + 38 * i, end = p_end(gold, up, y, 32), lit = i < m->n && i == m->cur_game;

        p_plate(c, y, 32, end, lit, i < m->n || i == 0 ? 150 : 80);
        if (i < m->n) {
            UiTogetherGame *g = &m->game[i];
            const int badge = ui_text_w(g->badge, UI_FONT_SMALL) + 6;
            const u32 kind = g->on ? g->rgb : 0x707070u;

            plasma_lean(c, left + 12, y + 5, 3, 22, kind, kind, 255);
            bw_text_in(c, left + 30, y + 3, end - left - 52 - badge, g->title, lit ? RX_INK : g->on ? PALE : 0x9A9AA2u, lit ? (s32)RX_INK_SH : SHADE, 0);
            bw_box(c, end - 12 - badge, y + 5, badge, 10, kind, 255);
            bw_text_small(c, end - 9 - badge, y + 6, badge, g->badge, 0x101010u, -1, 0);
            bw_text_small(c, left + 26, y + 20, end - left - 50, g->line, lit ? 0x505058u : 0xB8B0A0u, -1, 0);
            g->spot = bw_spot(0, y, end + 8, 38);
        }
    }
    if (m->total == 0) {
        bw_text(c, left + 16, 48 + ui_text_y(32, UI_FONT_LARGE), m->none, 0xC8C0B0u, SHADE);
    } else if (m->total > m->seen) {
        const int all = 38 * m->seen - 6;

        bw_box(c, left + 4, 48, 3, all, 0x000000u, 160);
        bw_box(c, left + 4, 48 + all * m->first / m->total, 3, ui_max(8, all * m->seen / m->total), 0xFFFFFFu, 255);
        bw_note_bar(left + 4, 48, 3, all, m->first, m->seen, m->total);
    }
    m->list = bw_spot(0, 44, gold, high - 44);
    plasma_band(c, 0, high, m->in.w, 93, 255);
    i = ui_min(ui_text_w(m->me, UI_FONT_LARGE), 120);
    bw_text_in(c, left + 14, high + 6, right - left - 50 - i, hub_words(m, t, sizeof t), 0xFFFFFFu, SHADE, 0);
    bw_text_in(c, right - 12 - i, high + 6, 120, m->me, 0xFFFFFFu, SHADE, 0);
    for (i = 0; i < ways; i++) {
        const int two = ways > 4;

        upper(t, sizeof t, m->act[i].label);
        plasma_key_plate(c, left + 8 + step * (i % cols), high + (two ? 25 + 34 * (i / cols) : 38), step - 10, two ? 29 : 38, t, HUE,
                         i == m->cur_act, &m->act[i].spot);
        if (!m->act[i].on) {
            plasma_lean(c, left + 8 + step * (i % cols), high + (two ? 25 + 34 * (i / cols) : 38), step - 10, two ? 29 : 38, 0x202024u, 0x202024u, 130);
        }
    }
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}

void plasma_look(EidosUiCtx *c, UiLookPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, right = m->in.w - m->in.safe_r, high = foot - 89, up = high - 254;
    const int gold = right - 224, step = 37 + up / 6;
    char t[96];
    int i, j;

    look_spots_clear(m);
    plasma_page_ground(c, HUE, m->in.w, foot);
    bw_text(c, left + 14, 5, m->top.title, 0xFFFFFFu, SHADE);
    bw_text_right(c, right - 10, 5, m->top.right, 0xC8B888u, SHADE);
    p_gold(c, gold, high);
    if (m->figure != NULL) {
        ui_image(c, right - 168, high - 160, m->figure, 2);
    }
    if (m->walker != NULL) {
        ui_image(c, right - 194, high - 70, m->walker, 2);
    }
    for (i = 0; i < UI_LOOK_ROWS; i++) {
        UiLookRow *r = &m->row[i];
        const int y = 30 + step * i, end = p_end(gold, up, y, 33), lit = i == m->cur, ty = y + ui_text_y(33, UI_FONT_LARGE);
        const u32 ink = lit ? RX_INK : PALE;
        const s32 shade = lit ? (s32)RX_INK_SH : SHADE;

        p_plate(c, y, 33, end, lit, 140);
        upper(t, sizeof t, r->label);
        bw_text_in(c, left + 14, ty, r->n > 0 ? 70 : 140, t, ink, shade, 0);
        r->spot = bw_spot(0, y, end + 8, step);
        if (r->n == 0) {
            bw_text_right(c, end - 10, ty, r->value, ink, shade);
        }
        for (j = 0; j < r->n && j < UI_LOOK_SHADES; j++) {
            const int x = left + 88 + 15 * j, on = j == r->chosen;
            const u32 edge = on ? lit ? 0x101014u : 0xFFFFFFu : r->shade[j];

            plasma_lean(c, x, y + 6, 13, 21, edge, edge, 255);
            plasma_lean(c, x + 1, y + (on ? 8 : 6), 11, on ? 17 : 21, r->shade[j], rx_mix(r->shade[j], 0, 20, 100), 255);
            r->shades[j] = bw_spot(x + 10, y + 4, 15, 25);
            r->shades[j].lean_l = r->shades[j].lean_r = 0.5f;
        }
    }
    plasma_band(c, 0, high, m->in.w, 89, 255);
    bw_text_in(c, left + 14, high + 8, right - left - 28, m->notice[0] != '\0' ? m->notice : m->others, 0xC8C8D0u, SHADE, 0);
    bw_text_in(c, left + 14, high + 46, 200, m->me, 0xFFFFFFu, SHADE, 0);
    if (m->cur >= UI_LOOK_HAIR && m->cur <= UI_LOOK_SKIN) {
        bw_text_in(c, left + 230, high + 46, 180, m->row[m->cur].value, RX_ACCENT, SHADE, 0);
    }
    upper(t, sizeof t, m->done);
    plasma_key_plate(c, right - 138, high + 36, 120, 38, t, HUE, m->cur == UI_LOOK_DONE, &m->done_spot);
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}
