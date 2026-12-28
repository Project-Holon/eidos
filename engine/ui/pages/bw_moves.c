/*
 * engine/ui/pages/bw_moves.c -- the Move Reminder.  Harmonia: the DS's two
 * screens side by side, the four moves it knows with the Pokemon, and the
 * ones it can remember under the chosen one's words.  Plasma: the Pokemon
 * on the battle's band, the ones it can remember along the band's rows, the
 * chosen one large above.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../textbox.h"
#include "../ui_lang.h"

#define AT(x)  ((x) * FP)         /* rx_slab's edges */
#define PALE   0xF8F8F8u
#define INK    0x404048u
#define INK_SH 0xC8C8D0
#define SHADE  0x101014
#define TEAL   0x18A898u
#define LIT    0x40F0E0u

static const UiSpot k_nowhere;

static void spots_clear(UiMovesPage *m)
{
    int i;

    for (i = 0; i < UI_MOVES_VIEW; i++) {
        m->row[i].move.spot = k_nowhere;
    }
    for (i = 0; i < 4; i++) {
        m->known[i].spot = k_nowhere;
    }
    memset(m->say.ask.spot, 0, sizeof m->say.ask.spot);
    m->yes.spot = m->no.spot = m->up = m->down = m->list = m->panel = k_nowhere;
}

static const UiPageMove *chosen(const UiMovesPage *m)
{
    return m->cur >= 0 && m->cur < m->n ? &m->row[m->cur].move : NULL;
}

static const char *kind_word(int kind)
{
    return ui_tr(kind == 0 ? "Physical" : kind == 1 ? "Special" : "Status move");
}

/* The Pokemon now, twice as large, its picture's own ground on `foot`, and a flat shadow under it. */
static void mon(EidosUiCtx *c, const UiMovesPage *m, int x, int foot, int shadow, int half, u32 rgb, int a)
{
    const UiImage *now;
    int k, px, py;

    for (k = 0; k < half; k++) {
        const int d = 2 * k + 1 - half, w = shadow * (half * half - d * d) / (half * half);

        bw_box(c, x - w, foot - half * 2 / 3 + k, 2 * w, 1, rgb, a);
    }
    now = bw_front(&m->mon, m->mon_age, x, foot, &px, &py);
    if (now != NULL) {
        ui_image(c, px, py, now, 2);
    }
}

/* What the game says now, line by line as it prints it. */
static int says(EidosUiCtx *c, const UiMovesPage *m, int x, int y, int w, int step, u32 ink, u32 accent, s32 shade)
{
    int i;

    if (m->say.said.text != NULL) {
        for (i = 0; i < m->say.said.lines; i++) {
            (void)ui_letters_said(c, m->say.said.text, i, x, y + step * i, UI_RAW(ink), UI_RAW(accent), UI_RAW((u32)shade), NULL);
        }
        return 1;
    }
    if (m->say.words != NULL && m->say.words[0] != '\0') {
        bw_words(c, x, y, w, step, 0, 2, m->say.words, ink, shade);
        return 1;
    }
    return 0;
}

static int talks(const UiMovesPage *m)
{
    return m->say.said.text != NULL || (m->say.words != NULL && m->say.words[0] != '\0') || m->say.ask.n > 0;
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

#define H_LIST 300              /* the right part                              */
#define H_FOOT 65               /* the dark foot                               */
#define H_ROW  31

static void h_row(EidosUiCtx *c, UiPageMove *v, int x, int y, int lit)
{
    const u32 line = lit ? LIT : TEAL;
    const int w = 296, h = 26, t = 11, in = lit ? 2 : 1;
    char n[24];

    rx_slab(c, y, h, AT(x), AT(x + t), AT(x + w), AT(x + w - t), 0, h, 0, 0, line, line, 255);
    rx_slab(c, y, h, AT(x), AT(x + t), AT(x + w), AT(x + w - t), in, h - in, 500, 500, lit ? 0x4C5868u : 0x4A4A58u, lit ? 0x38424Eu : 0x3C3C48u, 255);
    rx_slab(c, y, h, AT(x + w - 88), AT(x + w - 88 + t), AT(x + w), AT(x + w - t), in, h - in, 0, 500, PALE, 0xE4E4EAu, 255);
    ui_type_tag(c, x + 16, y + 7, 46, v->type);
    bw_text_in(c, x + 68, y + ui_text_y(h, UI_FONT_LARGE), 136, v->name, PALE, 0x202028, 0);
    bw_text_small(c, x + w - 72, y + ui_text_y(h, UI_FONT_SMALL), 20, ui_tr("PP"), 0x606068u, -1, 0);
    snprintf(n, sizeof n, "%d/%d", v->pp, v->maxpp);
    bw_text_right(c, x + w - 16, y + ui_text_y(h, UI_FONT_LARGE), n, INK, INK_SH);
    v->spot = bw_spot(x, y - 2, w, H_ROW - 1);
}

/* The ruled paper with the chosen move's words. */
static void h_paper(EidosUiCtx *c, const UiMovesPage *m, int x, int end)
{
    const UiPageMove *v = chosen(m);
    const int ty = 58 + ui_text_y(18, UI_FONT_LARGE);
    char n[16];
    int y;

    bw_box(c, x - 2, 0, end - x + 2, 78, 0x20202Au, 255);
    bw_box(c, x, 0, end - x, 76, 0xF4F4F8u, 255);
    for (y = 17; y < 60; y += 17) {
        bw_box(c, x, y, end - x, 1, 0xC8C8D4u, 255);
    }
    bw_box(c, x, 58, end - x, 18, 0xB8B8C4u, 255);
    if (v == NULL) {
        return;
    }
    bw_words(c, x + 10, 1, H_LIST - 14, 17, 0, 3, m->refusal[0] != '\0' ? m->refusal : v->text, INK, INK_SH);
    bw_text_in(c, x + 10, ty, 78, kind_word(v->kind), INK, 0xD8D8E0, 0);
    bw_text_in(c, x + 94, ty, 50, m->power_label, INK, 0xD8D8E0, 0);
    bw_number(n, sizeof n, v->power);
    bw_text_right(c, x + 166, ty, n, INK, 0xD8D8E0);
    bw_text_in(c, x + 190, ty, 74, m->accuracy_label, INK, 0xD8D8E0, 0);
    bw_number(n, sizeof n, v->accuracy);
    bw_text_right(c, x + 292, ty, n, INK, 0xD8D8E0);
}

/* The four it knows, down the left side. */
static void h_known(EidosUiCtx *c, UiMovesPage *m, int x, int step)
{
    char n[24];
    int i;

    for (i = 0; i < 4; i++) {
        const UiPageMove *v = &m->known[i];
        const int y = 44 + step * i;

        if (!v->there) {
            continue;
        }
        bw_box(c, x + 12, y + 7, 3, 3, PALE, 255);
        ui_type_tag(c, x + 20, y + 3, 46, v->type);
        bw_text_in(c, x + 72, y, 126, v->name, PALE, 0x202028, 0);
        rx_slab(c, y + 18, 20, AT(x + 30), AT(x + 20), AT(x + 172), AT(x + 162), 0, 20, 0, 0, PALE, 0xDCDCE4u, 255);
        bw_text_in(c, x + 46, y + 18 + ui_text_y(20, UI_FONT_LARGE), 24, ui_tr("PP"), 0x606068u, -1, 0);
        snprintf(n, sizeof n, "%d/%d", v->pp, v->maxpp);
        bw_text_right(c, x + 152, y + 18 + ui_text_y(20, UI_FONT_LARGE), n, INK, INK_SH);
    }
}

/* A small arrow of the DS, dir 1 down. */
static void h_arrow(EidosUiCtx *c, int x, int y, int dir, int there)
{
    int k;

    for (k = 0; k < 6; k++) {
        bw_box(c, x - k, dir > 0 ? y + 5 - k : y + k, 2 * k + 1, 1, there ? PALE : 0x606068u, 255);
    }
}

void harmonia_moves(EidosUiCtx *c, UiMovesPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - H_FOOT, left = m->in.safe_l, end = m->in.w - m->in.safe_r;
    const int x = end - H_LIST, card = x - 134, high = ui_max(0, line - 278), talk = talks(m);
    char n[24];
    int i, y;

    spots_clear(m);
    m->across = 1;
    m->seen = ui_clamp((line - 86) / H_ROW, 3, UI_MOVES_VIEW);
    for (y = 0; y < foot; y++) {
        bw_box(c, 0, y, m->in.w, 1, y % 6 < 1 ? 0x5C5C6Au : 0x42424Eu, 255);
    }
    bw_box(c, 0, 8, x - 14, 20, 0x08080Au, 255);
    bw_box(c, 0, 8, x - 14, 1, 0xE8E8F0u, 255);
    bw_box(c, 0, 27, x - 14, 1, 0xE8E8F0u, 255);
    bw_text_in(c, left + 12, 8 + ui_text_y(20, UI_FONT_LARGE), x - 30 - left, m->known_label, PALE, -1, 0);
    mon(c, m, (left + 180 + x - 40) / 2, 270 + high, 62, 12, 0x101018u, 110);
    /* its name, on the DS's white card */
    bw_box(c, card, 36, 120, 38, 0x20202Au, 255);
    bw_box(c, card + 1, 37, 119, 36, 0xF0F0F4u, 255);
    bw_text_in(c, card + 10, 38, 96, m->mon.name, INK, INK_SH, 0);
    if (m->mon.gender < 2) {
        bw_text(c, card + 12 + ui_min(ui_text_w(m->mon.name, UI_FONT_LARGE), 96), 38, m->mon.gender == 0 ? "\xE2\x99\x82" : "\xE2\x99\x80",
                m->mon.gender == 0 ? 0x2040E0u : 0xD02050u, INK_SH);
    }
    snprintf(n, sizeof n, "%s%d", ui_tr("Lv."), m->mon.level);
    bw_text(c, card + 10, 54, n, INK, INK_SH);
    h_known(c, m, left, 58 + high / 4);
    h_paper(c, m, x, m->in.w);
    for (i = 0; i < m->n && i < m->seen; i++) {
        h_row(c, &m->row[i].move, x, 86 + H_ROW * i, i == m->cur);
        if (talk && i != m->cur) {
            bw_box(c, x, 86 + H_ROW * i, 296, 26, 0, 120);
        }
    }
    m->list = bw_spot(x, 80, m->in.w - x, line - 80);
    bw_box(c, 0, line, m->in.w, H_FOOT, 0x08080Au, 255);
    for (i = 0; i < 20; i++) {
        bw_box(c, 0, line + 1 + i, m->in.w, 1, rx_mix(0x505058u, 0x08080Au, i, 20), 255);
    }
    bw_box(c, 0, line, m->in.w, 1, 0x9090A0u, 255);
    if (talk) {
        const int w = m->say.ask.n > 0 ? x + 118 - left - 6 : end - left - 12;

        harmonia_white_window(c, left + 6, line + 6, w, 54);
        (void)says(c, m, left + 18, line + 16, w - 22, 17, 0x484850u, 0x2040E0u, INK_SH);
        for (i = 0; i < m->say.ask.n && i < 2; i++) {
            harmonia_plate(c, x + 124, line + 4 + 30 * i, 170, 27, m->say.ask.label[i], i == m->say.ask.cur, i == m->say.ask.n - 1, &m->say.ask.spot[i]);
        }
    } else if (m->total > m->seen || m->cur >= 0) {
        const int at = m->first + m->cur;

        h_arrow(c, x + 12, line + 26, -1, at > 0);
        h_arrow(c, x + 36, line + 26, 1, at + 1 < m->total);
        snprintf(n, sizeof n, "%d/%d", at + 1, m->total);
        bw_text(c, x + 56, line + 21, n, 0xC8C8D0u, -1);
        m->up = bw_spot(x, line + 14, 24, 30);
        m->down = bw_spot(x + 24, line + 14, 24, 30);
    }
    m->say.top = talk ? line : m->in.h;
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define HUE    0x5A3CD8u
#define ASK    0xF05088u
#define BAND_H 123
#define COLS   3

/* A move on its leaning plate, h high. */
static void p_plate(EidosUiCtx *c, UiPageMove *v, int x, int y, int w, int h, int lit)
{
    const u32 hue = v->there ? ui_type_color(v->type) : 0x606068u;
    const int lean = h / 2;
    char n[24], type[32];

    plasma_chip(c, x, y, w, h, hue, lit, v->there ? 255 : 150);
    if (!v->there) {
        bw_text_in(c, x + 32, y + ui_text_y(h, UI_FONT_LARGE), w - 34, "---", 0x9898A0u, SHADE, 1);
        return;
    }
    if (ui_type_game_name(v->type, type, (int)sizeof type) == 0) {
        snprintf(type, sizeof type, "%s", ui_type_name(v->type));
    }
    bw_text_in(c, x + lean + 12, y + 4 + (h > 42), w - lean - 6, v->name, lit ? RX_INK : PALE, lit ? (s32)RX_INK_SH : SHADE, 0);
    bw_text_small(c, x + 25 + (h > 42), y + 25 + (h > 42 ? 2 : 0), w - 66, type, lit ? rx_mix(hue, 0, 20, 100) : rx_mix(hue, 0xFFFFFFu, 45, 100), -1, 0);
    snprintf(n, sizeof n, "%d/%d", v->pp, v->maxpp);
    bw_text_small(c, x + w - 2 - ui_text_w(n, UI_FONT_SMALL), y + 25 + (h > 42 ? 2 : 0), 44, n, lit ? RX_INK : PALE, -1, 0);
    v->spot = bw_spot(x + lean, y, w, h);
    v->spot.lean_l = v->spot.lean_r = 0.5f;
}

/* What the chosen move does, large. */
static void p_chosen(EidosUiCtx *c, const UiMovesPage *m, int x, int right)
{
    const UiPageMove *v = chosen(m);
    char n[16];
    int at;

    if (v == NULL) {
        return;
    }
    if (ui_text_w(v->name, UI_FONT_LARGE) * 2 <= right - x) {
        ui_text(c, x, 16, v->name, UI_RAW(0xFFFFFFu), (s32)UI_RAW((u32)SHADE), UI_FONT_LARGE, 2);
    } else {
        bw_text_in(c, x, 24, right - x, v->name, 0xFFFFFFu, SHADE, 0);
    }
    ui_type_tag(c, x, 52, 46, v->type);
    at = bw_text(c, x + 54, 50, kind_word(v->kind), PALE, SHADE) + 16;
    at = bw_text(c, at, 50, m->power_label, 0xA8A8B0u, SHADE) + 8;
    bw_number(n, sizeof n, v->power);
    at = bw_text(c, at, 50, n, RX_ACCENT, SHADE) + 16;
    at = bw_text(c, at, 50, m->accuracy_label, 0xA8A8B0u, SHADE) + 8;
    bw_number(n, sizeof n, v->accuracy);
    bw_text(c, at, 50, n, RX_ACCENT, SHADE);
    bw_words(c, x, 72, right - x, 16, 0, 3, m->refusal[0] != '\0' ? m->refusal : v->text, 0xF0F0F0u, SHADE);
}

void plasma_moves(EidosUiCtx *c, UiMovesPage *m)
{
    const int foot = bw_foot(c, &m->in), y = foot - BAND_H, left = m->in.safe_l, end = m->in.w - m->in.safe_r;
    const int wide = ui_max(0, end - left - 640), x = left + 300 + wide / 2, up = y - 220, talk = talks(m);
    char n[24];
    int i;

    spots_clear(m);
    m->across = COLS;
    m->seen = 2 * COLS;
    plasma_page_ground(c, HUE, m->in.w, foot);
    bw_text(c, left + 14, 6, m->top.title, 0xFFFFFFu, SHADE);
    mon(c, m, left + 150 + wide / 4, 216 + up, 84, 14, 0, 90);
    bw_text(c, left + 14, 188 + up, m->mon.name, 0xFFFFFFu, SHADE);
    if (m->mon.gender < 2) {
        ui_gender(c, left + 16 + ui_text_w(m->mon.name, UI_FONT_LARGE), 188 + up, m->mon.gender, UI_FONT_LARGE);
    }
    snprintf(n, sizeof n, "%s%d", ui_tr("Lv."), m->mon.level);
    bw_text(c, left + 14, 202 + up, n, RX_ACCENT, SHADE);
    p_chosen(c, m, x, end - 12);
    for (i = 0; i < 4; i++) {
        const int row = i / 2;

        p_plate(c, &m->known[i], x - 24 * row + 160 * (i & 1), 122 + up + 48 * row, 150, 42, 0);
        m->known[i].spot = k_nowhere;
    }
    plasma_band(c, 0, y, m->in.w, BAND_H, 255);
    if (talk) {
        const int asks = m->say.ask.n > 0;

        (void)says(c, m, left + 14, y + 12, end - left - 28, 18, PALE, RX_ACCENT, SHADE);
        for (i = 0; asks && i < m->say.ask.n && i < 2; i++) {
            plasma_key_plate(c, end - 242 + 116 * i, y + 64, 106, 34, m->say.ask.label[i], ASK, i == m->say.ask.cur, &m->say.ask.spot[i]);
        }
    } else {
        for (i = 0; i < m->n && i < 2 * COLS; i++) {
            p_plate(c, &m->row[i].move, left + wide / 2 + 8 + 204 * (i % COLS), y + 10 + 50 * (i / COLS), 188, 44, i == m->cur);
        }
        /* how far along the list this is */
        if (m->total > 0) {
            const int w = end - left - 28, rows = (m->total + COLS - 1) / COLS, seen = ui_min(rows, 2);

            bw_box(c, left + 14, y + 114, w, 2, rows > 2 ? 0x606068u : 0xFFFFFFu, 255);
            if (rows > 2) {
                bw_box(c, left + 14 + w * (m->first / COLS) / rows, y + 114, w * seen / rows, 2, 0xFFFFFFu, 255);
            }
        }
        m->list = bw_spot(0, y, m->in.w, BAND_H);
    }
    m->say.top = talk ? y : m->in.h;
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}
