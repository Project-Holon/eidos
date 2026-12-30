/*
 * engine/ui/pages/harmonia_pc.c -- Harmonia's PC boxes: the Pokemon shown
 * at the left as on the DS's upper screen, the open box twice as large, and
 * at the right the column where every menu of the PC opens, over the party.
 */
#include <stdio.h>

#include "bw_parts.h"

#define INK      0x404048u
#define INK_SH   0xC4C4CC
#define DARK     0x202024u
#define PALE     0xF8F8F8u
#define RED      0xF83030u
#define FAINT    0x707078u      /* a label beside its value                   */
#define COLUMN   120            /* the column's width                         */
#define ROW      17             /* a row of a long list                       */
#define LIST_MAX 16             /* and how many of them the column holds      */
#define BOX_W    320            /* the open box with its rim                  */
#define BOX_H    288

static const char *const k_mark[6] = { "\xE2\x97\x8F", "\xE2\x96\xB2", "\xE2\x96\xA0", "\xE2\x99\xA5", "\xE2\x98\x85", "\xE2\x97\x86" };

typedef struct Lay {
    int box, column;            /* their left edges                           */
    int top;                    /* the row the box begins on                  */
    int foot, down;             /* the key bar's row; how much taller than 360 the canvas is */
} Lay;

/* The desk under everything, grey with a fine grid. */
static void desk(EidosUiCtx *c, int w, int h)
{
    int i;

    bw_box(c, 0, 0, w, h, 0x8E8E92u, 255);
    for (i = 0; i < h; i += 3) {
        bw_box(c, 0, i, w, 1, 0x9E9EA2u, 255);
    }
    for (i = 0; i < w; i += 3) {
        bw_box(c, i, 0, 1, h, 0x9E9EA2u, 255);
    }
}

/* The DS's cut button: it waits, it can be pressed, or the red arrow is on it. */
enum { WAITS, READY, POINTED };

static void pointer(EidosUiCtx *c, const UiPcPage *m, int x, int y)
{
    if (m->pointer != NULL) {
        ui_image(c, x, y, m->pointer, 2);
    }
}

static void button(EidosUiCtx *c, const UiPcPage *m, int x, int y, int w, int h, const char *label, int how, UiSpot *spot)
{
    const u32 rim = how == WAITS ? 0x707078u : 0xD0D0D8u, rim2 = how == WAITS ? 0x606068u : 0xA0A0A8u;
    const u32 top = how == POINTED ? 0x808088u : how == READY ? 0x5C5C64u : 0x4A4A50u;
    const u32 bot = how == POINTED ? 0x5C5C64u : how == READY ? 0x3C3C44u : 0x3C3C40u;
    const u32 ink = how == WAITS ? 0x9A9AA2u : PALE;

    harmonia_oct(c, x, y, w, h, 6, 0, DARK, DARK, 255);
    harmonia_oct(c, x, y, w, h, 6, 1, rim, rim2, 255);
    harmonia_oct(c, x, y, w, h, 6, 2, top, bot, 255);
    bw_label(c, x + 9, y, w - 18, h, label, ink, (s32)DARK, 1, 0);
    if (how == POINTED) {
        pointer(c, m, x + w - 24, y - 10);
    }
    *spot = bw_spot(x, y, w, h);
}

/* A picture's edge, one dot of it wide, in one colour. */
static void edge_of(EidosUiCtx *c, const UiImage *im, int x, int y, int k, u32 rgb)
{
    static const signed char way[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    int i;

    for (i = 0; i < 4; i++) {
        bw_shape_k(c, x + way[i][0] * k, y + way[i][1] * k, im, k, rgb, 255);
    }
}

/* ---- the Pokemon shown ---- */

static void label_row(EidosUiCtx *c, int y, const char *label, const char *value)
{
    const int room = 160 - ui_text_w(label, UI_FONT_LARGE) - 6;

    bw_text(c, 12, y, label, FAINT, INK_SH);
    if (ui_text_w(value, UI_FONT_LARGE) <= room) {
        bw_text_right(c, 174, y, value, INK, INK_SH);
    } else {
        bw_text_in(c, 174 - room, y, room, value, INK, INK_SH, 0);
    }
}

static void shown(EidosUiCtx *c, const UiPcPage *m, const Lay *l)
{
    const int facts = 210 + l->down, moves = 270 + l->down;
    int i, k;

    harmonia_paper_window(c, 4, 18, 178, 42);
    bw_box(c, 0, 2, 184, 17, 0x188C98u, 255);
    bw_box(c, 0, 2, 183, 3, 0x109098u, 255);
    bw_box(c, 0, 5, 183, 13, 0x62E8F8u, 255);
    bw_box(c, 3, 3, 2, 2, PALE, 255);
    bw_text_in(c, 8, 3, 170, m->top.title, INK, 0x9CF4FC, 0);
    if (m->who.there) {
        i = bw_text(c, 12, 25, m->who.number, INK, INK_SH);
        if (!m->who.egg) {
            ui_gender(c, i + 6, 25, m->who.gender, UI_FONT_LARGE);
            ui_type_tag(c, 130, 44, 46, m->who.type[0]);
            if (m->who.type[1] != m->who.type[0]) {
                ui_type_tag(c, 82, 44, 46, m->who.type[1]);
            }
        }
        bw_text_right(c, 174, 25, m->who.level, INK, INK_SH);
        bw_text(c, 12, 42, m->who.name, INK, INK_SH);
    }
    if (m->who.picture != NULL || m->who.icon != NULL) {
        const UiImage *p = m->who.picture != NULL ? m->who.picture : m->who.icon;

        for (k = 0; k < 12; k++) {
            const int wide = 64 * (144 - (2 * k - 11) * (2 * k - 11)) / 144;

            bw_box(c, 92 - wide, 194 + l->down + k, 2 * wide, 1, 0x505058u, 150);
        }
        ui_image(c, 92 - p->w, 202 + l->down - p->h * 2, p, 2);
    }
    harmonia_paper_window(c, 4, facts, 178, 56);
    for (i = 0; i < 3; i++) {
        const char *const label = i == 0 ? m->label.nature : i == 1 ? m->label.ability : m->label.item;
        const char *const value = i == 0 ? m->who.nature : i == 1 ? m->who.ability : m->who.item;
        const int y = facts + 7 + 16 * i;

        if (i != 1) {
            bw_box(c, 5, y, 176, 16, 0xDCDCE2u, 255);
        }
        label_row(c, y + ui_text_y(16, UI_FONT_LARGE), label, value);
    }
    harmonia_paper_window(c, 4, moves, 178, 70);
    bw_box(c, 5, moves + 6, 176, 14, 0xD4D4D8u, 255);
    bw_text_in(c, 12, moves + 6 + ui_text_y(14, UI_FONT_LARGE), 98, m->label.moves, INK, INK_SH, 0);
    for (i = 0; i < 6; i++) {
        bw_text(c, 112 + 11 * i, moves + 6 + ui_text_y(14, UI_FONT_LARGE), k_mark[i],
                (m->who.marks >> i) & 1 ? 0xE83058u : 0xA4A48Cu, -1);
    }
    for (i = 0; i < 4; i++) {
        bw_text_in(c, 14 + 84 * (i & 1), moves + 23 + 22 * (i >> 1), 80, m->who.move[i], INK, INK_SH, 0);
    }
}

/* ---- the boxes ---- */

/* The signs of all boxes over the open one: each in its wallpaper's colour, as high as it is full. */
static void signs(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int top = l->top - 20;
    int i;

    for (i = 0; i < m->n_box; i++) {
        UiPcBox *b = &m->boxes[i];
        const u32 hue = b->miss ? rx_mix(b->hue, DARK, 78, 100) : b->hue;
        const int x = l->box + 1 + 13 * i + (i > 11 ? 3 : 0), cur = i == m->box;
        const int y = top + (cur ? 1 : 4), h = cur ? 16 : 12, full = b->n * h / 30;

        bw_box(c, x - 1, y - 1, 14, h + 2, DARK, 255);
        bw_box(c, x, y, 12, h, rx_mix(hue, 0, 130, 255), 255);
        bw_box(c, x, y + h - full, 12, full, hue, 255);
        if (cur) {
            bw_box(c, x - 1, top + 17, 14, 2, RED, 255);
        }
        b->spot = bw_spot(x - 1, top, 13, 19);
    }
    if (m->at_lit && m->at >= UI_PC_AT_BOX && m->at < UI_PC_AT_BOX + m->n_box) {
        i = m->at - UI_PC_AT_BOX;
        bw_box(c, l->box + 13 * i + (i > 11 ? 3 : 0), top + 17, 14, 2, RED, 255);
        pointer(c, m, l->box + 5 + 13 * i + (i > 11 ? 3 : 0), top - 4);
    }
}

/* The double arrow of a box's side, 38 x 30. */
static void turn_button(EidosUiCtx *c, const UiPcPage *m, int x, int y, int dir, int at, UiSpot *spot)
{
    int k, j;

    bw_box(c, x, y, 38, 30, 0x3A3A40u, 255);
    bw_box(c, x + 1, y + 1, 36, 28, m->at_lit && m->at == at ? 0x808088u : 0x5A5A62u, 255);
    for (k = 0; k < 2; k++) {
        for (j = 0; j < 17; j++) {
            const int d = j < 9 ? j : 16 - j;

            bw_box(c, dir > 0 ? x + 7 + k * 11 + d : x + 27 - k * 11 - d, y + 7 + j, 4, 1, PALE, 255);
        }
    }
    *spot = bw_spot(x, y, 38, 30);
}

/* The middle of place i of the box. */
static void place_at(const Lay *l, int i, int *x, int *y)
{
    *x = l->box + 38 + 48 * (i % 6);
    *y = l->top + 74 + 46 * (i / 6);
}

static void open_box(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int x = l->box + 2, y = l->top + 2;
    const int still = m->open == UI_PC_MENU || m->open == UI_PC_ASK || m->open == UI_PC_MARK;
    const int mark = m->hand.on ? m->hand.over : m->at_lit && m->at < UI_PC_PLACES ? m->at : m->chosen;
    int i, px, py, pass;

    bw_box(c, l->box, l->top, BOX_W, BOX_H, DARK, 255);
    if (m->wall != NULL) {
        EidosUiRect whole;

        ui_push(c, 0, 0, &whole);
        ui_clip(c, x, y, 316, 284);
        ui_image(c, x - 5 * 2, y - 11 * 2, m->wall, 2);
        ui_pop(c, 0, 0, &whole);
    }
    bw_box(c, x, y + 38, 316, 3, DARK, 255);
    m->grid = bw_spot(x, y + 41, 316, 243);
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < UI_PC_PARTY; i++) {
            UiPcPlace *p = &m->place[i];

            if ((pass == 0) == (i == mark && m->open != UI_PC_WALLPAPERS)) {
                continue;
            }
            place_at(l, i, &px, &py);
            p->spot = bw_spot(px - 24, py - 29, 48, 46);
            if (p->icon != NULL) {
                if (pass == 1) {
                    edge_of(c, p->icon, px - 32, py - 36, 2, m->hand.on ? (m->hand.bad ? 0x606068u : PALE) : RED);
                }
                bw_picture_or_grey(c, px - 32, py - 36, p->icon, 2, p->miss);
                if (p->held != 0) {
                    ui_held_mark(c, px + 2, py - 6, p->held);
                }
            }
        }
        if (pass == 0 && still) {
            bw_box(c, x, y + 41, 316, 243, 0x101014u, 120);
        }
    }
    if (mark >= 0 && mark < UI_PC_PARTY && m->place[mark].icon == NULL && !m->hand.on && m->open == UI_PC_LOOK) {
        place_at(l, mark, &px, &py);
        pointer(c, m, px - 4, py - 26);
    }
    /* its name between the two arrows */
    bw_box(c, x + 100, y + 6, 116, 24, DARK, 255);
    bw_box(c, x + 101, y + 7, 114, 22, 0xF0F0F4u, 255);
    bw_text_in(c, x + 103, y + 6 + ui_text_y(24, UI_FONT_LARGE), 110, m->boxes[m->box].name, INK, INK_SH, 1);
    m->name = bw_spot(x + 48, y + 2, 220, 34);
    turn_button(c, m, x + 4, y + 3, -1, UI_PC_AT_PREV, &m->prev);
    turn_button(c, m, x + 274, y + 3, 1, UI_PC_AT_NEXT, &m->next);
    if (m->at_lit && m->at >= UI_PC_AT_PREV && m->at <= UI_PC_AT_NEXT) {
        pointer(c, m, x + (m->at == UI_PC_AT_PREV ? 26 : m->at == UI_PC_AT_NAME ? 200 : 296), y - 6);
    }
}

/* The list of boxes, six to a row, in the open box's place. */
static void box_list(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    char t[24];
    int i, k;

    bw_box(c, l->box, l->top, BOX_W, BOX_H, DARK, 255);
    m->across_boxes = 6;
    for (i = 0; i < m->n_box; i++) {
        UiPcBox *b = &m->boxes[i];
        const int x = l->box + 4 + 53 * (i % 6), y = l->top + 5 + 71 * (i / 6);

        if (i == m->box_cur) {
            bw_box(c, x - 2, y - 2, 51, 68, RED, 255);
        }
        bw_box(c, x, y, 47, 64, 0xF0F0F4u, 255);
        bw_text_small(c, x, y + 1, 47, b->name, INK, INK_SH, 1);
        for (k = 0; k < 36; k++) {
            bw_picture_row(c, x + 1, y + 12 + k, 45, b->wall, 12, 35 + 3 * k, 3, 1, b->hue, 255);
        }
        for (k = 0; k < UI_PC_PARTY; k++) {
            if ((b->taken >> k) & 1u) {
                bw_box(c, x + 4 + 7 * (k % 6), y + 14 + 7 * (k / 6), 5, 5, 0x303038u, 150);
                bw_box(c, x + 4 + 7 * (k % 6), y + 14 + 7 * (k / 6), 4, 4, 0xFFFFFFu, 255);
            }
        }
        snprintf(t, sizeof t, "%d/30", b->n);
        bw_text_small(c, x, y + 51, 47, t, 0x606068u, -1, 1);
        if (b->miss) {
            bw_box(c, x, y, 47, 64, 0x101014u, 120);
        }
        b->file = bw_spot(x - 2, y - 2, 51, 68);
    }
}

/* ---- the column at the right ---- */

static void party(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int y = l->top + 188;
    int i;

    harmonia_paper_window(c, l->column, y, COLUMN, 133);
    for (i = 0; i < 6; i++) {
        UiPcPlace *p = &m->place[UI_PC_PARTY + i];
        const int cx = l->column + 4 + 38 * (i % 3), cy = y + 12 + 58 * (i / 3), at = UI_PC_PARTY + i;
        const int lit = m->hand.on ? m->hand.over == at : (m->at_lit && m->at < UI_PC_PLACES ? m->at : m->chosen) == at;

        harmonia_point_box(c, cx, cy, 36, 46, 9, 0, lit ? RED : 0xB0B0B8u, lit ? RED : 0xB0B0B8u, 255);
        harmonia_point_box(c, cx, cy, 36, 46, 9, 1, 0xFAFAFAu, 0xFAFAFAu, 255);
        p->spot = bw_spot(cx - 1, cy - 6, 38, 58);
        if (p->icon == NULL) {
            continue;
        }
        if (lit && !m->hand.on) {
            edge_of(c, p->icon, cx + 2, cy + 2, 1, RED);
        }
        bw_picture_or_grey(c, cx + 2, cy + 2, p->icon, 1, p->miss);
        if (p->hp_max > 0) {
            const int full = p->hp > 0 ? ui_max(1, 22 * p->hp / p->hp_max) : 0;

            bw_box(c, cx + 6, cy + 36, 24, 4, 0x303034u, 255);
            bw_box(c, cx + 7, cy + 37, full, 2, p->hp * 2 > p->hp_max ? 0x18C020u : p->hp * 5 > p->hp_max ? 0xF8B000u : RED, 255);
        }
        if (p->held != 0) {
            ui_held_mark(c, cx + 2, cy + 2, p->held);
        }
    }
}

/* A long list: white paper, the chosen row in red. */
static void long_list(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int x = l->column, y = l->top + 2, seen = ui_min(m->n_row, LIST_MAX), bar = seen * ROW + 2;
    int i;

    harmonia_paper_window(c, x, y, COLUMN, 286);
    m->panel = bw_spot(x, y, COLUMN, 286);
    m->rows_seen = seen;
    for (i = 0; i < seen && m->row_first + i < m->n_row; i++) {
        UiPcRow *r = &m->row[m->row_first + i];
        const int top = y + 9 + ROW * i, lit = m->row_first + i == m->row_cur;

        if (lit) {
            bw_box(c, x + 3, top, COLUMN - 10, ROW, RED, 255);
            bw_box(c, x + 4, top + 1, COLUMN - 12, ROW - 2, 0xFFF0F0u, 255);
        }
        bw_text_in(c, x + 9, top + ui_text_y(ROW, UI_FONT_LARGE), COLUMN - (r->marked ? 34 : 20), r->label,
                   r->off ? 0xA0A0A8u : lit ? 0x802020u : INK, INK_SH, 0);
        if (r->marked) {
            bw_text(c, x + COLUMN - 22, top + ui_text_y(ROW, UI_FONT_LARGE), k_mark[0], 0x188C98u, -1);
        }
        r->spot = bw_spot(x + 1, top, COLUMN - 9, ROW);
    }
    if (m->n_row > seen) {
        const int thumb = bar * seen / m->n_row;

        bw_box(c, x + COLUMN - 6, y + 8, 3, bar, 0xC0C0C8u, 255);
        bw_box(c, x + COLUMN - 6, y + 8 + (bar - thumb) * m->row_first / (m->n_row - seen), 3, thumb, 0x606068u, 255);
        bw_note_bar(x + COLUMN - 8, y + 8, 7, bar, m->row_first, seen, m->n_row);
    }
}

static void marks(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    int i;

    for (i = 0; i < 6; i++) {
        const int x = l->column + 61 * (i & 1), y = l->top + 4 + 36 * (i / 2);
        const int on = (m->marks >> i) & 1, lit = m->mark_cur == i;

        harmonia_oct(c, x, y, 59, 32, 6, 0, DARK, DARK, 255);
        harmonia_oct(c, x, y, 59, 32, 6, 1, lit ? RED : 0xD0D0D8u, lit ? RED : 0xA0A0A8u, 255);
        harmonia_oct(c, x, y, 59, 32, 6, lit ? 3 : 2, on ? PALE : 0x5C5C64u, on ? 0xE0E0E8u : 0x3C3C44u, 255);
        bw_text_twice(c, x + 30 - ui_text_w(k_mark[i], UI_FONT_LARGE), y + 3, k_mark[i], on ? 0xE83058u : 0x9A9AA2u);
        m->mark[i].spot = bw_spot(x, y, 59, 34);
    }
    for (i = 6; i < UI_PC_MARKS; i++) {
        button(c, m, l->column, l->top + 116 + 32 * (i - 6), COLUMN, 28, m->mark[i].label,
               m->mark_cur == i ? POINTED : READY, &m->mark[i].spot);
    }
    if (m->mark_cur < 6) {
        pointer(c, m, l->column + 61 * (m->mark_cur & 1) + 38, l->top + 2 + 36 * (m->mark_cur / 2));
    }
    m->panel = bw_spot(l->column, l->top, COLUMN, 180);
}

/* A chosen row on white paper. */
static void lit_row(EidosUiCtx *c, int x, int y, int w, int h)
{
    bw_box(c, x, y, w, h, RED, 255);
    bw_box(c, x + 1, y + 1, w - 2, h - 2, 0xFFF0F0u, 255);
}

/* The filter: its conditions, ON and RESET. */
static void filter(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int x = l->column, ty = ui_text_y(19, UI_FONT_LARGE);
    int i;

    harmonia_paper_window(c, x, l->top + 2, COLUMN, 140);
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        UiPcCondition *r = &m->filter.row[i];
        const int y = l->top + 9 + 19 * i, lit = i == m->filter.cur;
        const int from = x + 14 + ui_text_w(r->label, UI_FONT_LARGE), room = x + COLUMN - 8 - from;
        const int wide = ui_text_w(r->value, UI_FONT_LARGE);

        if (lit) {
            lit_row(c, x + 2, y, COLUMN - 5, 19);
        }
        bw_text(c, x + 8, y + ty, r->label, FAINT, INK_SH);
        if (wide <= room) {
            bw_text_right(c, x + COLUMN - 8, y + ty, r->value, r->set ? 0xD02858u : INK, INK_SH);
        } else {
            bw_text_in(c, ui_max(from, x + COLUMN - 8 - ui_text_w(r->value, UI_FONT_SMALL)), y + ty, room, r->value, 0xD02858u, INK_SH, 0);
        }
        r->spot = bw_spot(x + 1, y, COLUMN - 3, 19);
    }
    button(c, m, x, l->top + 144, COLUMN, 21, m->filter.turn.label,
           m->filter.cur == UI_PC_TURN ? POINTED : m->filter.turn.off ? WAITS : READY, &m->filter.turn.spot);
    button(c, m, x, l->top + 166, COLUMN, 21, m->filter.reset.label,
           m->filter.cur == UI_PC_RESET ? POINTED : m->filter.reset.off ? WAITS : READY, &m->filter.reset.spot);
    m->panel = bw_spot(x, l->top, COLUMN, 188);
}

/* The first letters, four to a row. */
static void letters(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    int i;

    harmonia_paper_window(c, l->column, l->top + 2, COLUMN, 180);
    m->panel = bw_spot(l->column, l->top + 2, COLUMN, 180);
    m->choice.across = 4;
    m->choice.seen = 28;
    for (i = 0; i < 28 && m->choice.first + i < m->choice.n; i++) {
        UiPcChoice *r = &m->choice.row[i];
        const int x = l->column + 4 + 28 * (i % 4), y = l->top + 11 + 24 * (i / 4), lit = m->choice.first + i == m->choice.cur;

        bw_box(c, x, y, 26, 22, lit ? RED : 0xB0B0B8u, 255);
        bw_box(c, x + 1, y + 1, 24, 20, lit ? 0xFFF0F0u : r->off ? 0xDCDCE2u : 0xFAFAFAu, 255);
        bw_text_in(c, x, y + ui_text_y(22, UI_FONT_LARGE), 26, r->label, r->off ? 0xA0A0A8u : lit ? 0x802020u : INK, INK_SH, 1);
        r->spot = bw_spot(x, y, 28, 24);
    }
    if (m->choice.n > 28) {
        bw_note_bar(l->column + COLUMN - 6, l->top + 11, 5, 168, m->choice.first, 28, m->choice.n);
    }
}

/* The other choices, one under the other, as many as the column holds. */
static void choices(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int high = m->choice.of >= UI_PC_BY_GENDER ? 22 : 16, n = m->choice.n, seen = ui_min(n, 18), more = n > seen;
    const int x = l->column, y = l->top + 2, tall = seen * high;
    int i;

    harmonia_paper_window(c, x, y, COLUMN, tall + 12);
    m->panel = bw_spot(x, y, COLUMN, tall + 12);
    m->choice.across = 1;
    m->choice.seen = seen;
    for (i = 0; i < seen && m->choice.first + i < n; i++) {
        UiPcChoice *r = &m->choice.row[i];
        const int top = y + 7 + high * i, lit = m->choice.first + i == m->choice.cur;
        const int mark = m->choice.of == UI_PC_BY_MARK && m->choice.first + i > 0;

        if (lit) {
            lit_row(c, x + 2, top, COLUMN - (more ? 12 : 5), high);
        }
        if (r->type >= 0) {
            ui_type_tag(c, x + 35, top + 2, 46, r->type);
        } else {
            bw_text_in(c, x + 6, top + ui_text_y(high, UI_FONT_LARGE), COLUMN - 18, r->label,
                       mark ? (r->set ? 0xE83058u : 0x90909Au) : lit ? 0x802020u : INK, INK_SH, 1);
        }
        r->spot = bw_spot(x + 1, top, COLUMN - 10, high);
    }
    if (more) {
        const int thumb = tall * seen / n;

        bw_box(c, x + COLUMN - 7, y + 7, 4, tall, 0xC0C0C8u, 255);
        bw_box(c, x + COLUMN - 7, y + 7 + (tall - thumb) * m->choice.first / (n - seen), 4, thumb, 0x606068u, 255);
        bw_note_bar(x + COLUMN - 9, y + 7, 8, tall, m->choice.first, seen, n);
    }
}

/* The box the list's cursor is on. */
static void box_facts(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const UiPcBox *b = &m->boxes[ui_clamp(m->box_cur, 0, UI_PC_BOXES - 1)];
    char t[24];

    harmonia_paper_window(c, l->column, l->top + 4, COLUMN, 120);
    bw_text_in(c, l->column + 6, l->top + 14, COLUMN - 12, b->name, INK, INK_SH, 1);
    snprintf(t, sizeof t, "%d/30", b->n);
    bw_text_in(c, l->column + 6, l->top + 32, COLUMN - 12, t, INK, INK_SH, 1);
    bw_text_in(c, l->column + 8, l->top + 62, COLUMN - 16, b->wall_name, FAINT, INK_SH, 0);
    button(c, m, l->column, l->top + 148, COLUMN, 28, m->close.label, READY, &m->close.spot);
    m->panel = bw_spot(l->box, l->top, l->column + COLUMN - l->box, BOX_H);
}

static void column(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    int i;

    m->across_rows = 0;
    m->rows_seen = 0;
    if (m->open == UI_PC_MARK) {
        marks(c, m, l);
    } else if (m->open == UI_PC_BOXLIST) {
        box_facts(c, m, l);
    } else if (m->open == UI_PC_FILTER) {
        filter(c, m, l);
    } else if (m->open == UI_PC_CHOICE && m->choice.letters) {
        letters(c, m, l);
    } else if (m->open == UI_PC_CHOICE) {
        choices(c, m, l);
        if (m->choice.of < UI_PC_BY_GENDER) {
            return;
        }
    } else if (m->open != UI_PC_LOOK && m->n_row > 7) {
        long_list(c, m, l);
        return;
    } else if (m->open != UI_PC_LOOK) {
        const int step = m->n_row > 5 ? 184 / m->n_row : 32;

        for (i = 0; i < m->n_row; i++) {
            button(c, m, l->column, l->top + 4 + step * i, COLUMN, ui_min(28, step - 1), m->row[i].label,
                   i == m->row_cur ? POINTED : m->row[i].off ? WAITS : READY, &m->row[i].spot);
        }
        m->panel = bw_spot(l->column, l->top, COLUMN, step * m->n_row + 4);
    } else {
        for (i = 0; i < UI_PC_BUTTONS; i++) {
            button(c, m, l->column, l->top + 4 + 32 * i, COLUMN, 28, m->button[i].label,
                   m->at_lit && m->at == UI_PC_AT_BUTTON + i ? POINTED : WAITS, &m->button[i].spot);
        }
    }
    party(c, m, l);
}

/* ---- the page ---- */

static void message(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int y = l->top + 290;
    char t[24];

    if (m->words[0] != '\0') {
        harmonia_say(c, l->box, y, BOX_W, 31, m->words);
        return;
    }
    bw_box(c, l->box, y, BOX_W, 31, DARK, 255);
    bw_box(c, l->box + 1, y + 1, BOX_W - 2, 29, 0x3A3A40u, 255);
    bw_text(c, l->box + 12, y + ui_text_y(31, UI_FONT_LARGE), m->top.title, PALE, (s32)DARK);
    if (m->filter.on) {
        const int w = ui_max(68, ui_text_w(m->filter.sign.label, UI_FONT_LARGE) + 24), x = l->box + 160 - w / 2;

        bw_box(c, x, y + 4, w, 23, 0x101014u, 255);
        bw_box(c, x + 1, y + 5, w - 2, 21, 0x62E8F8u, 255);
        bw_text_in(c, x, y + 4 + ui_text_y(23, UI_FONT_LARGE), w, m->filter.sign.label, INK, 0x9CF4FC, 1);
        m->filter.sign.spot = bw_spot(x, y, w, 31);
    }
    snprintf(t, sizeof t, "%d/30", m->boxes[m->box].n);
    bw_text_right(c, l->box + 308, y + ui_text_y(31, UI_FONT_LARGE), t, PALE, (s32)DARK);
}

static void in_hand(EidosUiCtx *c, const UiPcPage *m, const Lay *l)
{
    int x, y, k = 2;

    if (!m->hand.on || m->hand.icon == NULL || m->open == UI_PC_BOXLIST) {
        return;
    }
    if (m->hand.follows) {
        x = m->hand.x;
        y = m->hand.y;
    } else if (m->hand.over >= UI_PC_PARTY) {
        const EidosUiRect r = m->place[m->hand.over].spot.r;

        x = r.x + r.w / 2;
        y = r.y + r.h / 2 - 4;
        k = 1;
    } else {
        place_at(l, m->hand.over >= 0 ? m->hand.over : 14, &x, &y);
    }
    bw_shape_k(c, x - m->hand.icon->w * k / 2 + 2, y - m->hand.icon->h * k / 2 - 2, m->hand.icon, k, 0x101014u, 110);
    ui_image(c, x - m->hand.icon->w * k / 2, y - m->hand.icon->h * k / 2 - 8 * k / 2, m->hand.icon, k);
    if (!m->hand.follows) {
        /* its tip on the Pokemon, all of it on the page */
        pointer(c, m, ui_min(x + 2, m->in.w - 32), y - 18 * k / 2 - 16);
    }
}

void harmonia_pc(EidosUiCtx *c, UiPcPage *m)
{
    Lay l;

    l.foot = bw_foot(c, &m->in);
    l.down = ui_max(0, l.foot - 343);
    l.top = 20 + l.down / 2;
    l.column = m->in.w - m->in.safe_r - COLUMN - 4;
    l.box = 192 + (l.column - 516) / 2;
    desk(c, m->in.w, l.foot);
    signs(c, m, &l);
    if (m->open == UI_PC_BOXLIST) {
        box_list(c, m, &l);
    } else {
        open_box(c, m, &l);
    }
    message(c, m, &l);
    column(c, m, &l);
    shown(c, m, &l);
    in_hand(c, m, &l);
    bw_hints(c, &m->in, &m->hints, 0);
}
