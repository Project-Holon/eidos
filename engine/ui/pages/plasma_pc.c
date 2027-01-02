/*
 * engine/ui/pages/plasma_pc.c -- Plasma's PC boxes: the open box is a drawer
 * with five shelves along the left edge, the party stands in the bar over
 * it, the signs of all boxes lean in a row at its foot, and every menu of
 * the PC opens on the band.
 */
#include <stdio.h>

#include "bw_parts.h"

#define HUE    0x1890C8u
#define WHITE  0xFFFFFFu
#define PALE   0xF8F8F8u
#define RIM    0x141414u
#define SHADOW 0x101014
#define LABEL  0x94BCD0u        /* a fact's name                              */
#define REFUSE 0xFFA0A0u        /* the words of a refusal                     */
#define BAR    32               /* the party's bar with its line              */
#define CELL_W 86               /* a cell of a long list                      */

static const char *const k_mark[6] = { "\xE2\x97\x8F", "\xE2\x96\xB2", "\xE2\x96\xA0", "\xE2\x99\xA5", "\xE2\x98\x85", "\xE2\x97\x86" };

typedef struct Lay {
    int w, foot;                /* the page's width; the key bar's row        */
    int wide, down;             /* how much wider than 480 and taller than 270 it is */
    int band;                   /* the band's row                             */
    int plate;                  /* the white plate's                          */
    int gap, cell;              /* more room between two shelves; a place's width */
    int cut;                    /* where the band of a list begins: facts it would cut are left out */
} Lay;

/* The drawer's leaning right edge on row y. */
static int edge(const Lay *l, int y)
{
    return 314 + l->wide + (l->band - y) / 2;
}

/* A plate that leans, white for the chosen one. */
static void slip(EidosUiCtx *c, int x, int y, int w, int h, int lit)
{
    plasma_lean(c, x, y, w, h, RIM, RIM, 255);
    plasma_lean(c, x + 1, y + 1, w - 2, h - 2, lit ? WHITE : 0x303036u, lit ? 0xDCDEE8u : 0x202026u, 255);
}

static UiSpot leaning(int x, int y, int w, int h)
{
    UiSpot s = bw_spot(x, y, w, h);

    s.lean_l = s.lean_r = 0.5f;
    return s;
}

/* ---- the bar: the party, and at its right end the Pokemon shown ---- */

static void bar(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    int i, y;

    for (y = 0; y < 31; y++) {
        bw_box(c, 0, y, l->w, 1, rx_mix(0x2E2E34u, 0x18181Cu, y, 30), 255);
    }
    for (i = 0; i < 6; i++) {
        UiPcPlace *p = &m->place[UI_PC_PARTY + i];
        const int x = 4 + 50 * i, at = UI_PC_PARTY + i;
        const int lit = m->hand.on ? m->hand.over == at : (m->at_lit && m->at < UI_PC_PLACES ? m->at : m->chosen) == at;

        plasma_lean(c, x + 48, 2, 1, 27, 0x70707Au, 0x70707Au, 220);
        if (lit) {
            plasma_lean(c, x, 1, 47, 28, m->hand.bad ? 0xA0A0A8u : WHITE, m->hand.bad ? 0x808088u : 0xDCDEE8u, 255);
            plasma_lean(c, x, 1, 5, 28, rx_mix(HUE, WHITE, 40, 100), HUE, 255);
        }
        p->spot = leaning(x, 0, 49, 30);
        if (p->icon == NULL) {
            continue;
        }
        bw_picture_or_grey(c, x + 15, -4, p->icon, 1, p->miss);
        if (p->held != 0) {
            ui_held_mark(c, x + 15, -4, p->held);
        }
        if (p->hp_max > 0) {
            const int full = p->hp > 0 ? ui_max(1, 32 * p->hp / p->hp_max) : 0;
            const u32 rgb = p->hp * 2 > p->hp_max ? 0x30D838u : p->hp * 5 > p->hp_max ? 0xF8B800u : 0xF83838u;

            plasma_lean(c, x + 9, 24, 34, 4, 0x08080Au, 0x08080Au, 255);
            plasma_lean(c, x + 10, 25, full, 2, rgb, rgb, 255);
        }
    }
    if (m->open == UI_PC_FILTER || m->open == UI_PC_CHOICE) {
        const int nature = m->open == UI_PC_CHOICE && m->choice.of == UI_PC_BY_NATURE && m->choice.note[0] != '\0';
        char t[96];

        snprintf(t, sizeof t, "%s   %d/30", m->boxes[m->box].name, m->boxes[m->box].n);
        bw_text_right(c, l->w - 7, 0, nature ? m->choice.note : t, WHITE, SHADOW);
        bw_text_right(c, l->w - 7, 14, m->filter.found_brief, RX_ACCENT, SHADOW);
    } else if (m->who.there) {
        const int right = l->w - 7;

        bw_text_right(c, right, 0, m->who.name, WHITE, SHADOW);
        if (!m->who.egg) {
            const int two = m->who.type[1] != m->who.type[0], lv = l->w - (two ? 98 : 54);

            bw_text_right(c, lv, 14, m->who.level, RX_ACCENT, SHADOW);
            ui_gender(c, right - ui_text_w(m->who.name, UI_FONT_LARGE) - 11, 0, m->who.gender, UI_FONT_LARGE);
            ui_type_tag(c, l->w - (two ? 92 : 48), 16, 41, m->who.type[0]);
            if (two) {
                ui_type_tag(c, l->w - 48, 16, 41, m->who.type[1]);
            }
        }
    }
    bw_box(c, 0, 29, l->w, 1, 0x08080Au, 255);
    bw_box(c, 0, 30, l->w, 2, PALE, 255);
}

/* ---- the drawer ---- */

/* The place under the cursor or the hand. */
static int lit_place(const UiPcPage *m)
{
    return m->hand.on ? m->hand.over : m->at_lit && m->at < UI_PC_PLACES ? m->at : m->chosen;
}

static void place_xy(const Lay *l, int i, int *x, int *y)
{
    *x = 2 + (l->cell - 51) / 2 + l->cell * (i % 6);
    *y = 34 + l->gap / 2 + (33 + l->gap) * (i / 6);
}

static void drawer(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int lit = lit_place(m);
    int i, x, y;

    for (y = BAR; y < l->plate; y++) {
        bw_picture_row(c, 0, y, edge(l, y), m->wall, 8, 39 + (y - BAR) * 2 / 3 % 114, 150, 420 + l->wide, m->boxes[m->box].hue, 255);
    }
    plasma_lean(c, edge(l, l->plate), BAR, 3, l->plate - BAR, PALE, PALE, 255);
    for (i = 0; i < 5; i++) {
        const int h = 29 + l->gap;

        y = 35 + (33 + l->gap) * i;
        rx_slab(c, y, h, 0, 0, (edge(l, y) - 5) * FP, (edge(l, y + h) - 5) * FP, 0, h, 0, 0, 0x0C0E12u, 0x0C0E12u, 190);
        bw_box(c, 0, y, edge(l, y) - 6, 1, WHITE, 70);
    }
    for (i = 0; i < UI_PC_PARTY; i++) {
        UiPcPlace *p = &m->place[i];

        place_xy(l, i, &x, &y);
        if (i == lit && m->open != UI_PC_WALLPAPERS) {
            plasma_lean(c, x - 3, y - 1, 42, 33, RIM, RIM, 255);
            plasma_lean(c, x - 2, y, 40, 31, m->hand.bad ? 0xA0A0A8u : WHITE, m->hand.bad ? 0x808088u : 0xDCDEE8u, 255);
            plasma_lean(c, x - 2, y, 6, 31, rx_mix(HUE, WHITE, 40, 100), HUE, 255);
        }
        p->spot = leaning(x - 4 - (l->cell - 51) / 2, y - 2, l->cell, 33 + l->gap);
        if (p->icon == NULL) {
            bw_box(c, x + 22, y + 15, 8, 2, i == lit ? 0x808088u : WHITE, i == lit ? 255 : 40);
            continue;
        }
        bw_picture_or_grey(c, x + 10, y - 1, p->icon, 1, p->miss);
        if (p->held != 0) {
            ui_held_mark(c, x + 10, y - 1, p->held);
        }
    }
    m->grid = bw_spot(0, BAR, edge(l, l->plate), l->plate - BAR);
}

/* Dark over the drawer but not over the chosen place. */
static void dim(EidosUiCtx *c, const UiPcPage *m, const Lay *l)
{
    const int lit = lit_place(m);
    int x = 0, y = 0, row;

    if (lit >= 0 && lit < UI_PC_PARTY) {
        place_xy(l, lit, &x, &y);
    }
    for (row = BAR; row < l->plate; row++) {
        const int in = row - (y - 1);

        if (y > 0 && in >= 0 && in < 33) {
            const int left = x - 3 + (33 - in) / 2;

            bw_box(c, 0, row, left, 1, 0, 130);
            bw_box(c, left + 42, row, edge(l, row) - left - 42, 1, 0, 130);
        } else {
            bw_box(c, 0, row, edge(l, row), 1, 0, 130);
        }
    }
}

/* The white plate with the box's name, and the signs of all boxes. */
static void plate(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int y = l->plate, ty = y - 1 + ui_text_y(25, UI_FONT_LARGE);
    const char *const name = m->boxes[m->box].name;
    char t[24];
    int i, x;

    bw_box(c, 0, y, l->w, 25, 0x101012u, 255);
    rx_slab(c, y, 24, 0, 0, (edge(l, y) + 3) * FP, (edge(l, y + 24) + 3) * FP, 0, 24, 0, 0, WHITE, 0xE4E5EEu, 255);
    x = 28 + ui_min(ui_text_w(name, UI_FONT_LARGE), 200);
    if (m->at_lit && m->at >= UI_PC_AT_PREV && m->at <= UI_PC_AT_NEXT) {
        const int at = m->at == UI_PC_AT_PREV ? 5 : m->at == UI_PC_AT_NAME ? 21 : x + 4;

        plasma_lean(c, at, y + 3, m->at == UI_PC_AT_NAME ? x - 24 : 18, 18, rx_mix(HUE, WHITE, 40, 100), HUE, 255);
    }
    bw_arrow(c, 14, y + 7, -1, RX_INK);
    bw_text_in(c, 28, ty, 200, name, RX_INK, RX_INK_SH, 0);
    bw_arrow(c, x + 10, y + 7, 1, RX_INK);
    m->prev = bw_spot(0, y, 26, 24);
    m->name = bw_spot(27, y, x - 26, 24);
    m->next = bw_spot(x + 2, y, 26, 24);
    if (m->filter.on && m->open != UI_PC_FILTER && m->open != UI_PC_CHOICE) {
        const int w = ui_max(70, ui_text_w(m->filter.sign.label, UI_FONT_LARGE) + 24);

        plasma_lean(c, x + 30, y + 2, w, 20, RIM, RIM, 255);
        plasma_lean(c, x + 31, y + 3, w - 2, 18, rx_mix(HUE, WHITE, 20, 100), HUE, 255);
        bw_text_in(c, x + 36, y + 2 + ui_text_y(20, UI_FONT_LARGE), w, m->filter.sign.label, WHITE, SHADOW, 1);
        m->filter.sign.spot = leaning(x + 30, y, w, 24);
    }
    snprintf(t, sizeof t, "%d/30", m->boxes[m->box].n);
    bw_text_right(c, edge(l, y + 13) - 8, ty, t, 0x606068u, RX_INK_SH);
    for (i = 0; i < m->n_box; i++) {
        UiPcBox *b = &m->boxes[i];
        const u32 hue = b->miss ? rx_mix(b->hue, 0x18181Cu, 80, 100) : b->hue;
        const int left = edge(l, l->band) + 7 + 6 * i, h = i == m->box ? 22 : 18, full = h * b->n / 30;

        plasma_lean(c, left, l->band - h, 5, h, rx_mix(hue, 0, 150, 255), rx_mix(hue, 0, 170, 255), 255);
        plasma_lean(c, left, l->band - full, 5, full, hue, rx_mix(hue, 0, 60, 255), 255);
        if (i == m->box) {
            plasma_lean(c, left + 10, y + 1, 5, 3, WHITE, WHITE, 255);
        }
        if (m->at_lit && m->at == UI_PC_AT_BOX + i) {
            plasma_lean(c, left - 2, y, 9, 24, WHITE, WHITE, 255);
            plasma_lean(c, left, y + 2, 5, 22, b->hue, rx_mix(b->hue, 0, 60, 255), 255);
        }
        b->spot = leaning(left, y, 6, 24);
    }
}

/* The Pokemon shown and what is known of it. */
static void facts(EidosUiCtx *c, const UiPcPage *m, const Lay *l)
{
    const UiImage *const p = m->who.picture != NULL ? m->who.picture : m->who.icon;
    const int right = l->w - 7;
    int i, k;

    if (!m->who.there) {
        return;
    }
    if (p != NULL) {
        for (k = 0; k < 8; k++) {
            const int wide = 34 * (64 - (2 * k - 7) * (2 * k - 7)) / 64;

            bw_box(c, 424 + l->wide - wide, 122 + l->down / 2 + k, 2 * wide, 1, 0, 110);
        }
        ui_image(c, 424 + l->wide - p->w / 2, 129 + l->down / 2 - p->h, p, 1);
    }
    if (m->who.egg) {
        return;
    }
    for (i = 0; i < 6; i++) {
        const int w = ui_text_w(k_mark[i], UI_FONT_LARGE);

        bw_text(c, 462 + l->wide + (14 - w) / 2, 46 + 13 * i, k_mark[i], (m->who.marks >> i) & 1 ? 0xE83058u : 0x5C8298u, -1);
    }
    for (i = 0; i < 3; i++) {
        const char *const label = i == 0 ? m->label.nature : i == 1 ? m->label.ability : m->label.item;
        const char *const value = i == 0 ? m->who.nature : i == 1 ? m->who.ability : m->who.item;
        const int y = 130 + l->down + 13 * i;
        int from;

        if (y + 13 > l->cut) {
            break;
        }
        from = bw_text(c, edge(l, y + 13) + 9, y, label, LABEL, SHADOW) + 6;

        if (ui_text_w(value, UI_FONT_LARGE) <= right - from) {
            bw_text_right(c, right, y, value, WHITE, SHADOW);
        } else {
            bw_text_in(c, ui_max(from, right - ui_text_w(value, UI_FONT_SMALL)), y, right - from, value, WHITE, SHADOW, 0);
        }
    }
    for (i = 0; i < 4; i++) {
        const int y = 170 + l->down + 13 * (i >> 1), x = edge(l, y + 13) + 6 + (i & 1) * 72;

        if (y + 13 > l->cut + 4) {
            break;
        }
        plasma_lean(c, x, y, 70, 12, 0x08080Au, 0x08080Au, 150);
        bw_text_small(c, x + 7, y + ui_text_y(12, UI_FONT_SMALL), 61, m->who.move[i], 0xF0F0F0u, SHADOW, 0);
    }
}

/* ---- the band ---- */

/* What stands at the band's left; returns the column after it. */
static int say(EidosUiCtx *c, const UiPcPage *m, int y, int w)
{
    if (m->words[0] != '\0') {
        bw_label(c, 12, y + 4, w, 26, m->words, m->words_bad ? REFUSE : WHITE, SHADOW, 0, 0);
    }
    return 12 + w;
}

/* The marks: six, OK, CANCEL. */
static void marks(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    int i;

    for (i = 0; i < UI_PC_MARKS; i++) {
        const int w = i < 6 ? 40 : 62 + l->wide / 4, x = i < 6 ? 10 + 48 * i : 304 + (76 + l->wide / 4) * (i - 6);
        const int lit = m->mark_cur == i;

        if (i >= 6) {
            plasma_key_plate(c, x, l->band + 7, w, 21, m->mark[i].label, HUE, lit, &m->mark[i].spot);
            continue;
        }
        plasma_chip(c, x, l->band + 7, w, 21, lit ? HUE : 0x8C8C94u, lit, 255);
        bw_text(c, x + 9 + (w - ui_text_w(k_mark[i], UI_FONT_LARGE)) / 2, l->band + 7 + ui_text_y(21, UI_FONT_LARGE), k_mark[i],
                (m->marks >> i) & 1 ? 0xE83058u : 0x8C8C98u, lit ? -1 : SHADOW);
        m->mark[i].spot = leaning(x, l->band + 5, w + 6, 25);
    }
}

/* A menu: its entries in a row; a question has its words at the left. */
static void menu(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int room = m->n_row < 3 ? 238 : 338;
    const int from = m->open == UI_PC_ASK || m->n_row < 4 ? say(c, m, l->band, l->w - room - 12) : 0;
    const int each = (l->w - from - 4) / ui_max(1, m->n_row);
    int i, x = from + 6, words = 0, wide = 0;

    for (i = 0; i < m->n_row; i++) {
        const int w = ui_text_w(m->row[i].label, UI_FONT_LARGE);

        words += w;
        wide = ui_max(wide, w);
    }
    /* as wide as each other; when a label does not fit so, as wide as their words */
    words = wide <= ui_min(each - 9, 100) - 8 ? 0 : (l->w - from - 17 - 9 * m->n_row - words) / ui_max(1, m->n_row);
    for (i = 0; i < m->n_row; i++) {
        const int w = words > 0 ? ui_text_w(m->row[i].label, UI_FONT_LARGE) + words : ui_min(each - 9, 100);

        plasma_key_plate(c, x, l->band + 7, w, 21, m->row[i].label,
                         HUE, i == m->row_cur, &m->row[i].spot);
        if (m->row[i].off) {
            plasma_lean(c, x, l->band + 7, w + 10, 21, 0, 0, 90);
        }
        x += m->n_row < 3 ? 112 : w + 9;
    }
    m->across_rows = m->n_row;
}

/* A long list: leaning cells, as many rows of them as it needs, five at most. */
static void cells(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int cols = ui_max(2, (l->w - 10) / (CELL_W + 6)), rows = ui_min((m->n_row + cols - 1) / cols, 5);
    const int seen = cols * rows, first = ui_max(0, ui_min(m->row_cur / cols - rows / 2, (m->n_row + cols - 1) / cols - rows));
    const int h = 27 * rows + 26, top = l->foot - h;
    int i;

    bw_box(c, 0, top + 4, l->w, h - 4, 0x1E1E1Eu, 255);
    plasma_band(c, 0, top, l->w, h, 255);
    (void)say(c, m, top, l->w - 24);
    for (i = 0; i < m->n_row; i++) {
        const int k = i - first * cols, x = 4 + (CELL_W + 6) * (i % cols), y = top + 28 + 27 * (k / cols);
        UiPcRow *r = &m->row[i];

        if (k < 0 || k >= seen) {
            r->spot = bw_spot(0, 0, 0, 0);
            continue;
        }
        slip(c, x, y, CELL_W, 23, i == m->row_cur);
        bw_label(c, x + 9, y, CELL_W - 8, 23, r->label, r->off ? 0x8C8C94u : i == m->row_cur ? RX_INK : WHITE,
                 i == m->row_cur ? (s32)RX_INK_SH : SHADOW, 1, 0);
        r->spot = leaning(x, y, CELL_W, 24);
    }
    m->across_rows = cols;
    m->panel = bw_spot(0, top, l->w, h);
}

/* The band risen to `h` rows; returns where it begins. */
static int risen(EidosUiCtx *c, UiPcPage *m, const Lay *l, int h)
{
    bw_box(c, 0, l->foot - h + 4, l->w, h - 4, 0x1E1E1Eu, 255);
    plasma_band(c, 0, l->foot - h, l->w, h, 255);
    m->panel = bw_spot(0, l->foot - h, l->w, h);
    return l->foot - h;
}

/* The filter: its conditions, ON and RESET in two rows. */
static void filter(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int top = risen(c, m, l, 61) + 6, more = l->wide / 4;
    int i;

    for (i = 0; i <= UI_PC_RESET; i++) {
        const int low = i > 3, lit = i == m->filter.cur, y = top + 27 * low, ty = y + ui_text_y(23, UI_FONT_LARGE);
        const int x = !low ? 6 + (115 + more) * i : i < UI_PC_TURN ? 6 + (112 + more) * (i - 4) : 342 + 3 * more + (i - UI_PC_TURN) * 48;
        const int w = !low ? 106 + more : i < UI_PC_TURN ? 104 + more : i == UI_PC_TURN ? 40 : 72 + more;
        UiSpot *const spot = i < UI_PC_CONDITIONS ? &m->filter.row[i].spot : i == UI_PC_TURN ? &m->filter.turn.spot : &m->filter.reset.spot;

        plasma_chip(c, x, y, w, 23, lit ? HUE : 0x8C8C94u, lit, 255);
        *spot = leaning(x, y - 1, w + 8, 27);
        if (i < UI_PC_CONDITIONS) {
            const UiPcCondition *r = &m->filter.row[i];
            const int from = bw_text(c, x + 22, ty, r->label, lit ? 0x606068u : 0xB8C0C8u, lit ? -1 : SHADOW) + 5;
            const int wide = ui_text_w(r->value, UI_FONT_LARGE), room = x + w + 2 - from;
            const u32 ink = lit ? 0xC02850u : WHITE;

            if (r->type < 0 && wide <= room) {
                bw_text_right(c, x + w + 2, ty, r->value, ink, lit ? -1 : SHADOW);
            } else {
                bw_text_small(c, ui_max(from, x + w + 2 - ui_text_w(r->value, UI_FONT_SMALL)), y + ui_text_y(23, UI_FONT_SMALL), room, r->value,
                              ink, lit ? -1 : SHADOW, 0);
            }
        } else {
            const UiPcButton *b = i == UI_PC_TURN ? &m->filter.turn : &m->filter.reset;

            bw_label(c, x + 9, y, w, 23, b->label, lit ? RX_INK : b->off ? 0x8C8C94u : PALE, lit ? (s32)RX_INK_SH : SHADOW, 1, 0);
        }
    }
}

/* The choices of a condition, page by page. */
static void choices(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int of = m->choice.of, n = m->choice.n, names = !m->choice.letters && (of == UI_PC_BY_NAME || of == UI_PC_BY_ABILITY);
    const int cols = m->choice.letters ? 14 : names ? 5 : of == UI_PC_BY_TYPE || of == UI_PC_BY_NATURE ? 9 : of == UI_PC_BY_MARK ? 7 : 4;
    const int rows = of == UI_PC_BY_NATURE ? 3 : of >= UI_PC_BY_GENDER ? 1 : 2, seen = cols * rows, turns = n > seen;
    const int each = names ? 92 + l->wide / 5 : of == UI_PC_BY_TYPE ? 52 + l->wide / 9 : (l->w - 10) / cols, w = each - (of == UI_PC_BY_TYPE ? 4 : 6);
    const int foot = names || turns, top = risen(c, m, l, 27 * rows + (foot ? 22 : 7));
    int i;

    m->choice.across = cols;
    m->choice.seen = seen;
    m->choice.paged = 1;
    for (i = 0; i < seen && m->choice.first + i < n; i++) {
        UiPcChoice *r = &m->choice.row[i];
        const int x = 4 + each * (i % cols), y = top + 6 + 27 * (i / cols), lit = m->choice.first + i == m->choice.cur;
        const int mark = of == UI_PC_BY_MARK && m->choice.first + i > 0;

        slip(c, x, y, w, 23, lit);
        if (r->type >= 0) {
            ui_type_tag(c, x + (w + 11 - 41) / 2, y + 5, 41, r->type);
        } else {
            const int small = ui_text_w(r->label, UI_FONT_LARGE) > w - (of == UI_PC_BY_NATURE ? 2 : 8);
            const u32 ink = mark ? (r->set ? 0xE83058u : 0xB8B8C0u) : r->off ? 0x70707Au : lit ? RX_INK : WHITE;

            if (small) {
                bw_text_small(c, x + 6, y + ui_text_y(23, UI_FONT_SMALL), w, r->label, ink, lit ? (s32)RX_INK_SH : SHADOW, 1);
            } else {
                bw_text_in(c, x + 6, y + ui_text_y(23, UI_FONT_LARGE), w, r->label, ink, lit ? (s32)RX_INK_SH : SHADOW, 1);
            }
        }
        r->spot = leaning(x, y - 1, each, 27);
    }
    if (foot) {
        const int y = top + 7 + 27 * rows;

        bw_text_in(c, 12, y, l->w - (turns ? 84 : 24), m->choice.note[0] != '\0' ? m->choice.note : m->choice.what, 0xE8E8F0u, SHADOW, 0);
        if (turns) {
            char t[24];

            snprintf(t, sizeof t, "%d/%d", m->choice.first / seen + 1, (n + seen - 1) / seen);
            bw_arrow(c, l->w - 56, y + 3, -1, WHITE);
            bw_text_in(c, l->w - 50, y, 30, t, WHITE, SHADOW, 1);
            bw_arrow(c, l->w - 18, y + 3, 1, WHITE);
            m->choice.back = bw_spot(l->w - 70, y - 2, 28, 18);
            m->choice.on = bw_spot(l->w - 28, y - 2, 28, 18);
        }
    }
}

/* How much of the page the band takes: facts it would cut in two are left out. */
static int band_top(const UiPcPage *m, const Lay *l)
{
    if (m->open == UI_PC_FILTER || (m->open == UI_PC_CHOICE && (m->choice.letters || m->choice.of == UI_PC_BY_TYPE))) {
        return l->foot - 61;
    }
    return m->open != UI_PC_CHOICE ? l->foot : l->foot - (m->choice.of == UI_PC_BY_NATURE ? 88 : m->choice.of >= UI_PC_BY_GENDER ? 34 : 76);
}

/* ---- the drawer pulled out: every box, or every wallpaper, in three leaning rows ---- */

static void files(EidosUiCtx *c, UiPcPage *m, const Lay *l)
{
    const int papers = m->open == UI_PC_WALLPAPERS, n = papers ? ui_min(m->n_row, UI_PC_BOXES) : m->n_box;
    const int cur = papers ? m->row_cur : m->box_cur, left = l->wide / 2, down = l->down / 2;
    char t[96];
    int i, k;

    for (i = 0; i < n; i++) {
        const int y = 8 + down + 70 * (i / 8), x = left + 4 + 54 * (i % 8) + (2 - i / 8) * 8, lit = i == cur;
        const UiPcBox *b = &m->boxes[i];
        const UiImage *const wall = papers ? m->row[i].wall : b->wall;
        const u32 ink = lit ? RX_INK : WHITE;

        if (lit) {
            plasma_lean(c, x - 3, y - 3, 55, 68, RIM, RIM, 255);
            plasma_lean(c, x - 2, y - 2, 53, 66, WHITE, 0xDCDEE8u, 255);
        } else {
            plasma_lean(c, x - 1, y - 1, 51, 64, 0, 0, 130);
        }
        for (k = 0; k < 44; k++) {
            bw_picture_row(c, x + (62 - k) / 2, y + k, 48, wall, 12, 38 + k * 5 / 2, 3, 1, papers ? 0x707078u : b->hue,
                           lit ? 255 : 200);
        }
        if (papers) {
            bw_text_small(c, x + 1, y + 50, 58, m->row[i].label, lit ? RX_INK : 0xD8E8F0u, -1, 1);
            if (m->row[i].marked) {
                bw_text(c, x + 30, y + 2, k_mark[0], WHITE, SHADOW);
            }
            m->row[i].spot = leaning(x - 1, y - 1, 53, 66);
            continue;
        }
        for (k = 0; k < UI_PC_PARTY; k++) {
            if ((b->taken >> k) & 1u) {
                const int j = 3 + 8 * (k / 6);

                plasma_lean(c, x + 4 + (56 - j) / 2 + 7 * (k % 6), y + j, 5, 6, WHITE, 0xE8E8F0u, 235);
            }
        }
        bw_text_small(c, x + 10, y + 45, 46, b->name, ink, lit ? (s32)RX_INK_SH : SHADOW, 0);
        snprintf(t, sizeof t, "%d", b->n);
        bw_text_small(c, x + 48 - ui_text_w(t, UI_FONT_SMALL), y + 54, 48, t, lit ? 0x606068u : 0xA8C4D4u, -1, 0);
        if (b->miss) {
            plasma_lean(c, x - 1, y - 1, 51, 64, 0x101014u, 0x101014u, 130);
        }
        m->boxes[i].file = leaning(x - 1, y - 1, 53, 66);
    }
    plasma_band(c, 0, l->band, l->w, 32, 255);
    (void)say(c, m, l->band, 270 + l->wide);
    if (papers && m->n_row > n) {
        /* the last entry: no wallpaper but the way out */
        plasma_key_plate(c, l->w - 180, l->band + 7, 168, 21, m->row[n].label, HUE, cur == n, &m->row[n].spot);
    } else if (!papers) {
        const UiPcBox *b = &m->boxes[ui_clamp(cur, 0, UI_PC_BOXES - 1)];

        snprintf(t, sizeof t, "%s     %d/30", b->name, b->n);
        plasma_key_plate(c, l->w - 180, l->band + 7, 168, 21, t, HUE, 1, NULL);
    }
    m->across_rows = m->across_boxes = 8;
    m->panel = bw_spot(0, 0, l->w, l->foot);
}

/* ---- the page ---- */

static void in_hand(EidosUiCtx *c, const UiPcPage *m, const Lay *l)
{
    const UiImage *const p = m->hand.icon;
    int x, y;

    if (!m->hand.on || p == NULL || (m->open == UI_PC_BOXLIST && !m->hand.follows)) {
        return;
    }
    if (m->hand.follows) {
        x = m->hand.x;
        y = m->hand.y;
    } else if (m->hand.over >= UI_PC_PARTY) {
        x = 4 + 50 * (m->hand.over - UI_PC_PARTY) + 31;
        y = 14;
    } else if (m->hand.over >= 0) {
        place_xy(l, m->hand.over, &x, &y);
        x += 26;
        y += 12;
    } else {
        return;
    }
    bw_shape(c, x - p->w / 2 + 2, y - p->h / 2 + 3, p, 0x101014u, 110);
    ui_image(c, x - p->w / 2, y - p->h / 2 - 3, p, 1);
}

void plasma_pc(EidosUiCtx *c, UiPcPage *m)
{
    const int listed = m->open == UI_PC_BOXLIST || m->open == UI_PC_WALLPAPERS;
    Lay l;
    int i;

    l.w = m->in.w;
    l.foot = bw_foot(c, &m->in);
    l.wide = l.w - 480;
    l.down = l.foot - 253;
    l.band = l.foot - 32;
    l.plate = l.band - 24;
    l.gap = l.down / 5;
    l.cell = l.down > 0 ? ui_max(51, (edge(&l, 64 + (33 + l.gap) * 4 + l.gap) - 20) / 6) : 51;
    l.cut = band_top(m, &l);
    m->across_rows = m->across_boxes = m->rows_seen = 0;
    plasma_page_ground(c, HUE, l.w, l.foot);
    if (listed) {
        files(c, m, &l);
        in_hand(c, m, &l);
        bw_hints(c, &m->in, &m->hints, 0);
        return;
    }
    bar(c, m, &l);
    drawer(c, m, &l);
    plate(c, m, &l);
    facts(c, m, &l);
    if (m->open == UI_PC_FILTER) {
        filter(c, m, &l);
        bw_hints(c, &m->in, &m->hints, 0);
        return;
    }
    if (m->open == UI_PC_CHOICE) {
        choices(c, m, &l);
        bw_hints(c, &m->in, &m->hints, 0);
        return;
    }
    if (m->open != UI_PC_LOOK) {
        dim(c, m, &l);
    }
    plasma_band(c, 0, l.band, l.w, 32, 255);
    m->panel = bw_spot(0, l.band, l.w, 32);
    if (m->open == UI_PC_MARK) {
        marks(c, m, &l);
    } else if (m->open != UI_PC_LOOK && m->n_row > 7) {
        cells(c, m, &l);
    } else if (m->open != UI_PC_LOOK) {
        menu(c, m, &l);
    } else if (m->words[0] != '\0' && (m->hand.on || !m->at_lit || m->at < UI_PC_AT_BUTTON || m->at >= UI_PC_AT_BOX)) {
        (void)say(c, m, l.band, l.w - 24);
    } else {
        for (i = 0; i < UI_PC_BUTTONS; i++) {
            const int lit = m->at_lit && m->at == UI_PC_AT_BUTTON + i, step = 116 + l.wide / 4;

            plasma_chip(c, 10 + step * i, l.band + 7, step - 12, 21, HUE, lit, 255);
            bw_label(c, 28 + step * i, l.band + 7, step - 28, 21, m->button[i].label, lit ? RX_INK : PALE,
                     lit ? (s32)RX_INK_SH : SHADOW, 1, 0);
            m->button[i].spot = leaning(10 + step * i, l.band + 5, step - 6, 25);
        }
    }
    in_hand(c, m, &l);
    bw_hints(c, &m->in, &m->hints, 0);
}
