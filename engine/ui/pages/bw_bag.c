/*
 * engine/ui/pages/bw_bag.c -- the Bag as a page.  Harmonia: the DS's bag at
 * the screen's edge, its pockets are what one presses, the list beside it and
 * the DS's upper screen at the right.  Plasma: the list against a leaning
 * white line, the pockets on the band at the foot; what one answers stands
 * where they were.
 */
#include <stdio.h>
#include <string.h>

#include "bag_art.h"
#include "bw_parts.h"
#include "../ui_lang.h"

#define AT(x) ((x) * FP)          /* rx_slab's edges */

#define PAPER_INK   0x484850u
#define PAPER_NAME  0x707078u
#define PAPER_SHADE 0xC8C8D0
#define LIGHT       0xF8F8F8u
#define DARK_SHADE  0x202024
#define LIST_X      232
#define SIDE_W      190
#define ROW_H       24

static const UiSpot k_nowhere;

static void spots_clear(UiBagPage *m)
{
    int i;

    for (i = 0; i < m->n_pocket && i < UI_BAG_POCKETS; i++) {
        m->pockets[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_BAG_ROWS; i++) {
        m->row[i].spot = m->row[i].mark_spot = k_nowhere;
    }
    for (i = 0; i < m->ask.n; i++) {
        m->ask.spot[i] = k_nowhere;
    }
    m->ask.up = m->ask.down = m->ask.panel = k_nowhere;
    m->less = m->more = m->less10 = m->more10 = m->panel = m->before = m->after = k_nowhere;
}

/* The Y of an item that can be registered: full when it is. */
static void y_mark(EidosUiCtx *c, UiBagRow *r, int x, int y, int h, int chosen)
{
    const u32 ink = r->registered ? 0x202024u : chosen ? 0xF8F8F8u : 0xB0B0B8u;

    if (!r->can_register) {
        return;
    }
    ui_ellipse(c, x, y + (h - 13) / 2, 13, 13, r->registered ? R(0xF8D030u) : R(0x404048u), R(0x202024u), 255);
    ui_text(c, x + 1 + (12 - ui_text_w("Y", UI_FONT_SMALL)) / 2, y + (h - 13) / 2 + ui_text_y(13, UI_FONT_SMALL), "Y", R(ink), -1, UI_FONT_SMALL, 1);
    r->mark_spot = bw_spot(x - 4, y, 21, h);
}

/* The chosen move's type and numbers, on one line. */
static void move_line(EidosUiCtx *c, const UiPageMove *v, int x, int y, u32 name, u32 ink, s32 shade)
{
    char t[16];

    ui_type_tag(c, x, y + 4, 46, v->type);
    x += 54;
    bw_number(t, sizeof t, v->power);
    x = bw_text(c, x, y, ui_tr("Power"), name, shade) + 5;
    bw_text(c, x, y, t, ink, shade);
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

typedef struct Hues { u32 veil, edge, card, frame, paper, shade; } Hues;
static const Hues k_hue[2] = {
    { 0x0848C8u, 0x3080F8u, 0x0050E8u, 0x88D0F8u, 0xF0F8FFu, 0x002878u },       /* the boy's Bag */
    { 0x98183Cu, 0xF87098u, 0xD83C68u, 0xF8A8BCu, 0xFFF0F4u, 0x5A0820u },       /* the girl's */
};

/* The bag's five pockets: each where it hangs on the DS, twice as large. */
static void h_pockets(EidosUiCtx *c, UiBagPage *m, int down)
{
    /* ITEMS, MEDICINE, TMs & HMs, BERRIES, KEY ITEMS: the point the game's picture is placed by */
    static const s16 at[5][2] = { { 0, 134 }, { 0, 184 }, { -10, 174 }, { 0, 160 }, { -4, 144 } };
    static const u8 order[5] = { 0, 4, 1, 2, 3 };
    int k;

    for (k = 0; k < 5; k++) {
        const int i = order[k];
        int ox = 0, oy = 0;
        const UiImage *im = i < m->n_pocket ? bag_art_pocket(m->girl, i, i == m->pocket, &ox, &oy) : NULL;

        if (im != NULL) {
            const int x = m->in.safe_l + at[i][0] + 2 * ox, y = at[i][1] + 2 * oy + down;

            ui_image(c, x, y, im, 2);
            m->pockets[i].spot = bw_spot(x, y, 2 * im->w, 2 * im->h);
        }
    }
}

/* A row's edge h high, pointed 8 dots at both ends, `in` dots inside it, its upper and its lower half. */
static void h_row_part(EidosUiCtx *c, int x, int y, int w, int h, int in, u32 a, u32 b, u32 d, u32 e)
{
    rx_slab(c, y + in, h / 2 - in, AT(x + 8 + in), AT(x + in), AT(x + w - 8 - in), AT(x + w - in), 0, h / 2 - in, 0, 0, a, b, 255);
    rx_slab(c, y + h / 2, h / 2 - in, AT(x + in), AT(x + 8 + in), AT(x + w - in), AT(x + w - 8 - in), 0, h / 2 - in, 0, 0, d, e, 255);
}

static void h_row(EidosUiCtx *c, UiBagRow *r, int x, int y, int w, int chosen, int moving)
{
    const u32 line = moving ? 0xF87830u : chosen ? 0xF8F8F8u : 0x88888Eu;
    int end = x + w - 14;
    char t[16];

    h_row_part(c, x, y, w, ROW_H, 0, 0x101014u, 0x101014u, 0x101014u, 0x101014u);
    h_row_part(c, x, y, w, ROW_H, 1, line, line, line, line);
    if (chosen) {
        h_row_part(c, x, y, w, ROW_H, 2, 0xA8A8ACu, 0x888890u, 0x78787Eu, 0x6A6A70u);
    } else {
        h_row_part(c, x, y, w, ROW_H, 2, 0x46464Au, 0x3A3A3Eu, 0x303034u, 0x28282Cu);
    }
    if (r->item.icon != NULL) {
        ui_image(c, x + 12 + (32 - r->item.icon->w) / 2, y + (ROW_H - r->item.icon->h) / 2, r->item.icon, 1);
    }
    if (r->item.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "\xC3\x97%d", r->item.count);
        bw_text_right(c, end, y + ui_text_y(ROW_H, UI_FONT_LARGE), t, LIGHT, DARK_SHADE);
        end -= ui_text_w(t, UI_FONT_LARGE) + 6;
    }
    if (r->can_register) {
        y_mark(c, r, end - 13, y, ROW_H, chosen);
        end -= 19;
    }
    bw_text_in(c, x + 50, y + ui_text_y(ROW_H, UI_FONT_LARGE), end - x - 50, r->item.name, LIGHT, DARK_SHADE, 0);
}

static void h_list(EidosUiCtx *c, UiBagPage *m, int x, int w, int foot)
{
    const int room = foot - 40, rows = ui_clamp(room / 27, 3, UI_BAG_ROWS - 1), pitch = ui_min(room / rows, 32);
    const int h = pitch * rows, asked = m->step != UI_BAG_LIST;
    EidosUiRect saved;
    int i;

    ui_push(c, 0, 0, &saved);
    ui_clip(c, x, 5, w, h);
    for (i = 0; i < m->n_row; i++) {
        UiBagRow *r = &m->row[i];
        const int y = 6 + pitch * i - m->slide * pitch / 256;

        if (r->item.id == 0) {
            continue;
        }
        h_row(c, r, x, y, w, i == m->cur, i == m->cur && m->moving);
        r->spot = bw_spot(x, y, w, pitch - 1);
        if (asked && i != m->cur) {
            bw_box(c, x, y, w, ROW_H, 0, 120);
        }
    }
    ui_pop(c, 0, 0, &saved);
    if (m->n == 0) {
        bw_text_in(c, x, 6 + h / 2 - 8, w, m->empty, LIGHT, DARK_SHADE, 1);
    }
    m->seen = rows;
    m->list = bw_spot(x, 6, w, h);
    if (m->n > rows) {
        const int track = h - 7, thumb = ui_clamp(track * rows / m->n, 12, track);
        const int at = (track - thumb) * (m->first * 256 + m->slide) / ((m->n - rows) * 256);

        bw_box(c, x + w + 4, 8, 6, track + 2, 0x101014u, 255);
        bw_box(c, x + w + 5, 9 + at, 4, thumb, 0xF8F8F8u, 255);
        bw_note_bar(x + w + 5, 9, 4, track, m->first, rows, m->n);
    }
}

/* The DS's upper screen: the chosen item. */
static void h_side(EidosUiCtx *c, const UiBagPage *m, const Hues *u, int x, int foot)
{
    const s32 shade = (s32)u->shade;
    const int sums = m->price != UI_NO_VALUE;
    char t[32];

    bw_box(c, x, 0, m->in.w - x, foot, u->veil, 150);
    bw_box(c, x, 0, 1, foot, u->edge, 255);
    if (m->shown.id == 0) {
        return;
    }
    bw_box(c, x + 8, 20, 174, 74, u->card, 255);
    bw_text_in(c, x + 12, 24, 166, m->shown.name, LIGHT, shade, 1);
    bw_box(c, x + 59, 42, 44, 44, u->frame, 255);
    bw_box(c, x + 61, 44, 40, 40, u->paper, 255);
    if (m->shown.icon != NULL) {
        ui_image(c, x + 81 - m->shown.icon->w / 2, 64 - m->shown.icon->h / 2, m->shown.icon, 1);
    }
    if (m->shown.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "\xC3\x97%d", m->shown.count);
        bw_text(c, x + 112, 57, t, LIGHT, shade);
    }
    if (m->ask.n > (m->shown.move.there ? 3 : 4)) {
        return;                         /* the answers stand where the words were */
    }
    if (m->shown.move.there) {
        move_line(c, &m->shown.move, x + 12, 102, 0xC8D8F0u, LIGHT, shade);
        snprintf(t, sizeof t, "%s ", ui_tr("Accuracy"));
        bw_number(t + strlen(t), sizeof t - strlen(t), m->shown.move.accuracy);
        bw_text(c, x + 12, 119, t, 0xC8D8F0u, shade);
        bw_words(c, x + 12, 140, 170, 17, 0, sums ? 2 : 4, m->shown.text, LIGHT, shade);
    } else {
        bw_words(c, x + 12, 106, 170, 18, 0, 4, m->shown.text, LIGHT, shade);
    }
}

static void h_money(EidosUiCtx *c, const UiBagPage *m, int x, int y)
{
    char t[24];

    harmonia_white_window(c, x + 12, y, 166, 28);
    bw_text_in(c, x + 24, y + ui_text_y(28, UI_FONT_LARGE), 70, ui_tr("Money"), PAPER_NAME, PAPER_SHADE, 0);
    snprintf(t, sizeof t, "$%d", m->money);
    bw_text_right(c, x + 166, y + ui_text_y(28, UI_FONT_LARGE), t, PAPER_INK, PAPER_SHADE);
}

/* The amount: LEFT and RIGHT ten, UP and DOWN one. */
static void h_amount(EidosUiCtx *c, UiBagPage *m, int x, int y)
{
    char t[16];
    const int ty = y + ui_text_y(34, UI_FONT_LARGE);

    harmonia_white_window(c, x + 2, y, 184, 34);
    bw_arrow(c, x + 22, y + 13, -1, PAPER_INK);
    bw_arrow(c, x + 162, y + 13, 1, PAPER_INK);
    snprintf(t, sizeof t, "\xC3\x97%d", m->amount);
    bw_text_in(c, x + 38, ty, 112, t, PAPER_INK, PAPER_SHADE, 1);
    m->less10 = bw_spot(x + 2, y, 46, 34);
    m->more10 = bw_spot(x + 140, y, 46, 34);
    m->more = bw_spot(x + 50, y, 88, 17);
    m->less = bw_spot(x + 50, y + 17, 88, 17);
}

/* The foot: the open pocket's name between its arrows. */
static void h_foot(EidosUiCtx *c, UiBagPage *m, int x, int w, int foot)
{
    int i, j, k;

    bw_text(c, m->in.safe_l + 14, foot - 24, m->top.title, LIGHT, DARK_SHADE);
    for (i = 0; i < 2; i++) {
        for (k = 0; k < 2; k++) {
            for (j = 0; j < 11; j++) {
                const int d = j < 6 ? j : 10 - j;

                bw_box(c, i ? x + w - 30 + k * 7 + d : x + 26 - k * 7 - d, foot - 23 + j, 3, 1, 0xD8D8E0u, 255);
            }
        }
    }
    bw_text_in(c, x + 34, foot - 24, w - 68, m->pocket < m->n_pocket ? m->pockets[m->pocket].name : "", LIGHT, DARK_SHADE, 1);
    m->before = bw_spot(x, foot - 33, 46, 32);
    m->after = bw_spot(x + w - 46, foot - 33, 46, 32);
}

void harmonia_bag(EidosUiCtx *c, UiBagPage *m)
{
    const Hues *u = &k_hue[m->girl != 0];
    const UiImage *ground = bag_art_ground(m->girl);
    const int foot = bw_foot(c, &m->in), side = m->in.w - m->in.safe_r - SIDE_W, x = m->in.safe_l + LIST_X, w = side - 18 - x;
    const int asked = m->step != UI_BAG_LIST, buttons = m->ask.n > 0;
    int i, y;

    spots_clear(m);
    for (y = 0; y < foot; y++) {
        for (i = 0; i < m->in.w; i += 480) {
            bw_picture_row(c, i, y, ui_min(480, m->in.w - i), ground, 0, y * 168 / foot, 1, 2, u->veil, 255);
        }
    }
    h_pockets(c, m, (foot - 343) / 2);
    if (asked) {
        bw_box(c, 0, 0, x, foot - 34, 0, 110);
    }
    h_list(c, m, x, w, foot);
    h_side(c, m, u, side, foot);
    bw_box(c, 0, foot - 34, m->in.w, 34, 0x08080Au, 255);
    for (i = 0; i < 8; i++) {
        bw_box(c, 0, foot - 34 + i, m->in.w, 1, rx_mix(0x505058u, 0x101014u, i, 8), 255);
    }
    if (!asked) {
        h_foot(c, m, x, w, foot);
    } else if (m->step == UI_BAG_SAY) {
        harmonia_say(c, m->in.safe_l + 4, foot - 47, side + SIDE_W - m->in.safe_l - 8, 45, m->said);
    } else if (ui_text_w(m->said, UI_FONT_LARGE) > side - 20 - m->in.safe_l - 22) {
        harmonia_say(c, m->in.safe_l + 4, foot - 47, side - 20 - m->in.safe_l, 45, m->said);
    } else {
        harmonia_say(c, m->in.safe_l + 4, foot - 33, side - 20 - m->in.safe_l, 31, m->said);
    }
    if (m->sells) {
        h_money(c, m, side, foot - 155);
    }
    if (m->step == UI_BAG_AMOUNT) {
        h_amount(c, m, side, foot - (m->sells ? 121 : 139));
    }
    if (buttons) {
        const int pitch = m->ask.n > 6 ? 27 : 32;

        for (i = 0; i < m->ask.n; i++) {
            harmonia_plate(c, side + 2, foot - 19 - pitch * (m->ask.n - i), 184, pitch - 4, m->ask.label[i], i == m->ask.cur,
                           i == m->ask.n - 1, &m->ask.spot[i]);
        }
    }
    bw_hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define HUE     0xE05080u
#define SHADE   0x101014
#define BAND    79
#define P_TOP   34
#define P_PITCH 25
#define P_ROW   22

/* The white line's column on row y; line: the band's first row. */
static int slant(const UiBagPage *m, int line, int y)
{
    return m->in.w - m->in.safe_r - 310 + (line + 2 - y) / 2;
}

static void p_row(EidosUiCtx *c, UiBagPage *m, UiBagRow *r, int y, int line, int chosen, int asked)
{
    const int x = slant(m, line, y + P_ROW) - 6, left = m->in.safe_l, ty = y + ui_text_y(P_ROW, UI_FONT_LARGE);
    const u32 ink = chosen ? RX_INK : asked ? 0xA08890u : LIGHT;
    const s32 shade = chosen ? (s32)RX_INK_SH : SHADE;
    int end = x - 14;
    char t[16];

    rx_slab(c, y, P_ROW, AT(12), 0, AT(x + 11), AT(x), 0, P_ROW, 0, 0, chosen ? 0x141414u : 0, chosen ? 0x141414u : 0,
            chosen ? 255 : asked ? 60 : 110);
    if (chosen) {
        rx_slab(c, y, P_ROW, 0, 0, AT(x + 11), AT(x), 1, P_ROW - 1, 0, INSET, RX_WHITE, RX_WHITE_LO, 255);
        rx_slab(c, y, P_ROW, AT(x + 3), AT(x - 8), AT(x + 11), AT(x), 1, P_ROW - 1, 0, INSET,
                rx_mix(HUE, 0xFFFFFFu, m->moving ? 70 : 30, 100), HUE, 255);
    }
    if (r->item.icon != NULL) {
        const int ix = left + 14 + (32 - r->item.icon->w) / 2, iy = y + (P_ROW - r->item.icon->h) / 2;

        ui_image(c, ix, iy, r->item.icon, 1);
        if (asked && !chosen) {
            bw_shape(c, ix, iy, r->item.icon, 0x34101Cu, 165);
        }
    }
    if (r->item.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "\xC3\x97%d", r->item.count);
        bw_text_right(c, end, ty, t, ink, shade);
        end -= ui_text_w(t, UI_FONT_LARGE) + 6;
    }
    if (r->can_register) {
        y_mark(c, r, end - 13, y, P_ROW, chosen);
        end -= 19;
    }
    bw_text_in(c, left + 56, ty, end - left - 56, r->item.name, ink, shade, 0);
    r->spot = bw_spot(0, y, x, P_PITCH);
}

static void p_list(EidosUiCtx *c, UiBagPage *m, int line)
{
    const int room = line - P_TOP - 2, rows = ui_clamp(room / P_PITCH, 3, UI_BAG_ROWS - 1), h = rows * P_PITCH;
    EidosUiRect saved;
    int i;

    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, P_TOP - 1, m->in.w, h);
    for (i = 0; i < m->n_row; i++) {
        if (m->row[i].item.id != 0) {
            p_row(c, m, &m->row[i], P_TOP + P_PITCH * i - m->slide * P_PITCH / 256, line, i == m->cur, m->step != UI_BAG_LIST);
        }
    }
    ui_pop(c, 0, 0, &saved);
    if (m->n == 0) {
        bw_text_in(c, m->in.safe_l + 16, P_TOP + h / 2 - 8, slant(m, line, P_TOP + h / 2) - m->in.safe_l - 32, m->empty, LIGHT, SHADE, 1);
    }
    m->seen = rows;
    m->list = bw_spot(0, P_TOP, slant(m, line, line), h);
}

static void p_item(EidosUiCtx *c, const UiBagPage *m, int line)
{
    const int right = m->in.w - m->in.safe_r, up = (line - 264) / 2, x = right - 640, name = line - 134;
    char t[32];

    if (m->shown.id == 0) {
        return;
    }
    plasma_lean(c, x + 476, 44 + up, 88, 76, 0x141414u, 0x141414u, 255);
    plasma_lean(c, x + 478, 45 + up, 84, 74, 0xFFFFFFu, 0xDCDEE8u, 255);
    if (m->shown.icon != NULL) {
        ui_image(c, x + 539 - m->shown.icon->w, 82 + up - m->shown.icon->h, m->shown.icon, 2);
    }
    t[0] = '\0';
    if (m->shown.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "\xC3\x97%d", m->shown.count);
        bw_text_right(c, right - 10, name, t, 0xFFFFFFu, SHADE);
    }
    bw_text_in(c, x + 434, name, 190 - ui_text_w(t, UI_FONT_LARGE), m->shown.name, 0xFFFFFFu, SHADE, 0);
    if (m->shown.move.there) {
        const UiPageMove *v = &m->shown.move;
        int px = slant(m, line, name + 20) + 16;

        move_line(c, v, px, name + 19, 0xE8B8C8u, 0xFFFFFFu, 0x301018);
        px += 54 + ui_text_w(ui_tr("Power"), UI_FONT_LARGE) + 46;
        bw_number(t, sizeof t, v->accuracy);
        px = bw_text(c, px, name + 19, ui_tr("Accuracy"), 0xE8B8C8u, 0x301018) + 5;
        bw_text(c, px, name + 19, t, 0xFFFFFFu, 0x301018);
        bw_words(c, slant(m, line, name + 39) + 16, name + 39, right - 12 - slant(m, line, name + 39) - 16, 16, 8, 5, m->shown.text, 0xF8E8EEu,
                 0x301018);
    } else {
        bw_words(c, slant(m, line, name + 22) + 16, name + 22, right - 12 - slant(m, line, name + 22) - 16, 17, 8, 6, m->shown.text, 0xF8E8EEu,
                 0x301018);
    }
}

static void p_pockets(EidosUiCtx *c, UiBagPage *m, int line)
{
    const int left = m->in.safe_l, n = ui_max(m->n_pocket, 1), pitch = (m->in.w - m->in.safe_r - left - 15) / n;
    int i;

    for (i = 0; i < m->n_pocket; i++) {
        const int x = left + 8 + pitch * i, on = i == m->pocket;
        char t[12];

        plasma_chip(c, x, line + 20, pitch - 11, 40, on ? HUE : 0x8C8C94u, on, 255);
        bw_text_in(c, x + 22, line + 22, pitch - 27, m->pockets[i].name, on ? RX_INK : LIGHT, on ? (s32)RX_INK_SH : SHADE, 1);
        snprintf(t, sizeof t, "%d", m->pockets[i].n);
        bw_text_small(c, x + 10, line + 42, pitch - 11, t, on ? 0x606068u : 0xA8A8B0u, -1, 1);
        m->pockets[i].spot = bw_spot(x + LEAN(40), line + 20, pitch - 11, 40);
        m->pockets[i].spot.lean_l = m->pockets[i].spot.lean_r = 0.5f;
    }
}

static void p_amount(EidosUiCtx *c, UiBagPage *m, int x, int y)
{
    char t[16];

    plasma_lean(c, x, y, 208, 34, 0x141414u, 0x141414u, 255);
    plasma_lean(c, x + 1, y + 1, 206, 32, 0xFFFFFFu, 0xDCDEE8u, 255);
    plasma_lean(c, x + 1, y + 1, 8, 32, rx_mix(HUE, 0xFFFFFFu, 40, 100), HUE, 255);
    bw_arrow(c, x + 44, y + 13, -1, RX_INK);
    bw_arrow(c, x + 174, y + 13, 1, RX_INK);
    snprintf(t, sizeof t, "\xC3\x97%d", m->amount);
    ui_text(c, x + 116 - ui_text_w(t, UI_FONT_LARGE), y + 1, t, R(RX_INK), (s32)R(RX_INK_SH), UI_FONT_LARGE, 2);
    m->less10 = bw_spot(x + 16, y, 60, 34);
    m->more10 = bw_spot(x + 152, y, 60, 34);
    m->more = bw_spot(x + 78, y, 72, 17);
    m->less = bw_spot(x + 78, y + 17, 72, 17);
}

void plasma_bag(EidosUiCtx *c, UiBagPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - BAND, left = m->in.safe_l, right = m->in.w - m->in.safe_r;
    const int h = line - 25;
    int i, y;

    spots_clear(m);
    plasma_page_ground(c, HUE, m->in.w, foot);
    for (y = 0; y < 24; y++) {
        bw_box(c, 0, y, m->in.w, 1, rx_mix(0x2E2E34u, 0x18181Cu, y, 23), 255);
    }
    plasma_lean(c, left + 6, 3, 6, 18, rx_mix(HUE, 0xFFFFFFu, 40, 100), HUE, 255);
    i = bw_text(c, left + 24, 5, m->top.title, 0xFFFFFFu, SHADE);
    bw_text(c, i + 10, 5, m->pocket < m->n_pocket ? m->pockets[m->pocket].name : "", 0xA8A8B4u, SHADE);
    bw_box(c, 0, 24, m->in.w, 1, 0x08080Au, 255);
    bw_box(c, 0, 25, m->in.w, 2, 0xF8F8F8u, 255);
    if (m->sells) {
        char t[24];

        snprintf(t, sizeof t, "$%d", m->money);
        bw_text_right(c, right - 10, 4, t, 0xFFFFFFu, SHADE);
    }
    rx_slab(c, 27, h, AT(slant(m, line, 27)), AT(slant(m, line, 27 + h)), AT(m->in.w), AT(m->in.w), 0, h, 0, 0,
            rx_mix(HUE, 0x101014u, 62, 100), rx_mix(HUE, 0x101014u, 38, 100), 255);
    for (y = 27; y < line + 2; y++) {
        const int x = slant(m, line, y);

        rx_slab(c, y, 1, AT(x), AT(x), AT(x + 3), AT(x + 3), 0, 1, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
    }
    p_list(c, m, line);
    p_item(c, m, line);
    plasma_band(c, 0, line, m->in.w, BAND, 255);
    if (m->step == UI_BAG_LIST) {
        p_pockets(c, m, line);
    } else {
        const int pitch = ui_min(132, (right - left - 24) / ui_max(m->ask.n, 1)), start = right - 6 - pitch * m->ask.n;

        bw_words(c, left + 14, line + 10, right - left - 40, 17, 0, m->step == UI_BAG_SAY ? 3 : 1, m->said, 0xFFFFFFu, SHADE);
        if (m->step == UI_BAG_AMOUNT) {
            p_amount(c, m, left + 16, line + 33);
        }
        for (i = 0; i < m->ask.n; i++) {
            plasma_key_plate(c, start + pitch * i, line + 32, pitch - 12, 34, m->ask.label[i], HUE, i == m->ask.cur, &m->ask.spot[i]);
        }
        if (m->step == UI_BAG_SAY) {
            bw_arrow(c, right - 24, line + 46, 1, 0xFFFFFFu);
        }
    }
    bw_hints(c, &m->in, &m->hints, 0);
}
