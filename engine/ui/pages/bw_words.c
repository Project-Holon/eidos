/*
 * engine/ui/pages/bw_words.c -- the easy chat of Black and White.  One
 * arrangement: what is written on top, what can be chosen under it, the
 * game's own help at the foot.  Harmonia, Plasma and Kosmos each build it
 * of their own windows and buttons.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../theme.h"

#define WIDE    612
#define LINE_H  26
#define PLACE_W 78              /* an empty place */
#define HUE     0x20A8C8u       /* the easy chat's colour on the DS */
#define SHADE   0x101014

typedef struct Look {
    u32 ink;                    /* the sentence, on its window */
    s32 shadow;
    u32 place, chosen, inside;  /* a place's edge, the chosen one's, its ground */
    u32 on_ground;              /* words on the page's own ground */
    void (*window)(EidosUiCtx *c, int x, int y, int w, int h);
    void (*button)(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, UiSpot *spot);
    void (*shade)(EidosUiCtx *c, int x, int y, int w, int h);      /* over a button that does nothing now */
} Look;

static const UiSpot k_nowhere;

static void spots_clear(UiWordsPage *m)
{
    int i;

    for (i = 0; i < UI_WORDS_TYPES; i++) {
        m->kind[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_WORDS_GROUPS; i++) {
        m->group[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_WORDS_LIST; i++) {
        m->item[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_WORDS_KEYS; i++) {
        m->key[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_WORDS_PIECES; i++) {
        m->piece[i].spot = k_nowhere;
    }
    for (i = 0; i < 3; i++) {
        m->answer[i].spot = k_nowhere;
    }
    m->confirm.spot = m->quit.spot = m->show.spot = m->erase.spot = m->prev = m->next = m->list = k_nowhere;
}

static int piece_w(const UiWordsPiece *q)
{
    const int w = q->picture != NULL ? q->picture->w : ui_text_w(q->text, UI_FONT_LARGE);

    return q->place < 0 ? w : ui_max(w + 16, PLACE_W);
}

/* What is written, its two lines in a window of h from (x, y) on. */
static void sentence(EidosUiCtx *c, const Look *l, UiWordsPage *m, int x, int y, int h)
{
    int at[2] = { x + 16, x + 16 }, lines = 1, i;

    for (i = 0; i < m->n_piece; i++) {
        lines = ui_max(lines, (m->piece[i].line & 1) + 1);
    }
    l->window(c, x, y, WIDE, h);
    for (i = 0; i < m->n_piece; i++) {
        UiWordsPiece *q = &m->piece[i];
        const int n = q->line & 1, w = piece_w(q), top = y + (h - LINE_H * lines) / 2 + LINE_H * n, chosen = q->place >= 0 && q->place == m->place;

        if (q->place >= 0) {
            bw_box(c, at[n], top + 1, w, LINE_H - 2, chosen ? l->chosen : l->place, 255);
            bw_box(c, at[n] + 2, top + 3, w - 4, LINE_H - 6, l->inside, 255);
            q->spot = bw_spot(at[n], top, w, LINE_H);
        }
        if (q->picture != NULL) {
            ui_image(c, at[n] + (w - q->picture->w) / 2, top + (LINE_H - q->picture->h) / 2, q->picture, 1);
        } else {
            bw_text(c, at[n] + (q->place >= 0 ? 8 : 0), top + ui_text_y(LINE_H, UI_FONT_LARGE), q->text, l->ink, l->shadow);
        }
        at[n] += w + 4;
    }
}

/* A button that may have a moving picture for its words, or do nothing now. */
static void cell(EidosUiCtx *c, const Look *l, int x, int y, int w, int h, const char *label, const UiImage *im, int lit, int on, UiSpot *spot)
{
    l->button(c, x, y, w, h, im != NULL ? "" : label, lit, spot);
    if (im != NULL) {
        ui_image(c, x + (w - im->w) / 2, y + (h - im->h) / 2, im, 1);
    }
    if (!on) {
        l->shade(c, x, y, w, h);
    }
}

static void menu(EidosUiCtx *c, const Look *l, UiWordsPage *m, int x, int y)
{
    int i;

    for (i = 0; i < m->n_type; i++) {
        cell(c, l, x + 124 * i, y, 116, 32, m->kind[i].label, NULL, 0, 1, &m->kind[i].spot);
        if (i == m->type) {                 /* (a line: the cursor is another thing) */
            bw_box(c, x + 124 * i + 14, y + 37, 88, 3, l->chosen, 255);
        }
    }
    y += m->n_type > 0 ? 62 : 30;
    cell(c, l, x + 96, y, 200, 38, m->confirm.label, NULL, m->button == 0, m->confirm.on, &m->confirm.spot);
    cell(c, l, x + 316, y, 200, 38, m->quit.label, NULL, m->button == 1, 1, &m->quit.spot);
}

static void letters(EidosUiCtx *c, const Look *l, UiWordsPage *m, int x, int y)
{
    const int cols = ui_max(m->columns, 1), w = WIDE / cols;
    int i, rows = 1, step;

    for (i = 0; i < m->n_key; i++) {
        rows = ui_max(rows, m->key[i].y + 1);
    }
    step = ui_min(36, 112 / rows);
    for (i = 0; i < m->n_key; i++) {
        cell(c, l, x + w * m->key[i].x, y + step * m->key[i].y, w - 4, step - 5, m->key[i].label, NULL, i == m->cur, 1, &m->key[i].spot);
    }
    y += step * rows + 8;
    bw_text(c, x + 8, y + 2, m->typed, l->on_ground, SHADE);
    bw_text_small(c, x + 8, y + 20, 200, m->found, l->on_ground, SHADE, 0);
    cell(c, l, x + 232, y, 184, 34, m->show.label, NULL, m->side == 0, m->show.on, &m->show.spot);
    cell(c, l, x + 428, y, 184, 34, m->erase.label, NULL, m->side == 1, m->erase.on, &m->erase.spot);
}

/* The messages registered, or what to do with the chosen one. */
static void kept(EidosUiCtx *c, const Look *l, UiWordsPage *m, int x, int y)
{
    const int h = 35 * UI_WORDS_ROWS - 5;
    int i;

    for (i = 0; i < m->n_answer; i++) {
        cell(c, l, x + 156, y + 44 * i, 300, 38, m->answer[i].label, NULL, i == m->answer_cur, 1, &m->answer[i].spot);
    }
    for (i = 0; i < m->n && m->n_answer == 0; i++) {
        cell(c, l, x, y + 35 * i, 592, 30, m->item[i].label, NULL, i == m->cur, 1, &m->item[i].spot);
    }
    if (m->n_answer == 0 && m->total > m->n) {
        bw_note_bar(x + 602, y, 10, h, m->first, m->n, m->total);
        bw_box(c, x + 604, y, 6, h, 0x202028u, 255);
        bw_box(c, x + 604, y + h * m->first / m->total, 6, h * m->n / m->total, l->chosen, 255);
    }
    m->list = bw_spot(x, y, WIDE, h);
}

static void words(EidosUiCtx *c, const Look *l, UiWordsPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, free = m->in.w - left - m->in.safe_r, x = left + ui_max(8, (free - WIDE) / 2);
    const int down = ui_max(0, foot - 343) / 2, y = 112 + down;
    char help[256];
    int i;

    spots_clear(m);
    bw_text(c, left + 14, 6, m->top.title, l->on_ground, SHADE);
    bw_text_right(c, m->in.w - m->in.safe_r - 14, 6, m->top.clock, l->on_ground, SHADE);
    sentence(c, l, m, x, 30 + down, 70);
    if (m->step == UI_WORDS_LINE) {
        menu(c, l, m, x, y);
    } else if (m->step == UI_WORDS_LETTER) {
        letters(c, l, m, x, y);
    } else if (m->step == UI_WORDS_KEPT) {
        kept(c, l, m, x, y);
    } else if (m->step == UI_WORDS_GROUP) {
        for (i = 0; i < UI_WORDS_GROUPS; i++) {
            cell(c, l, x + 206 * (i % 3), y + 43 * (i / 3), 200, 37, m->group[i].label, NULL, i == m->cur, m->group[i].on, &m->group[i].spot);
        }
    } else {
        const int rows = (m->total + 1) / 2, h = 6 * 29 - 4;

        for (i = 0; i < m->n; i++) {
            cell(c, l, x + 300 * (i % 2), y + 29 * (i / 2), 292, 25, m->item[i].label, m->item[i].picture, i == m->cur, 1, &m->item[i].spot);
        }
        if (rows > 6) {
            bw_note_bar(x + 602, y, 10, h, m->first / 2, 6, rows);
            bw_box(c, x + 604, y, 6, h, 0x202028u, 255);
            bw_box(c, x + 604, y + h * (m->first / 2) / rows, 6, h * 6 / rows, l->chosen, 255);
        }
        m->list = bw_spot(x, y, WIDE, h);
    }
    bw_one_line(help, sizeof help, m->prompt);
    l->window(c, x, foot - 50, WIDE, 44);
    bw_words(c, x + 14, foot - (ui_text_w(help, UI_FONT_LARGE) <= WIDE - 28 ? 37 : 46), WIDE - 28, 17, 0, 2, help, l->ink, l->shadow);
    m->panel = bw_spot(0, 0, m->in.w, foot);
}

/* ---- Harmonia ---- */

static void h_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, UiSpot *spot)
{
    harmonia_plate(c, x, y, w, h, label, lit, 0, spot);
}

static void h_shade(EidosUiCtx *c, int x, int y, int w, int h)
{
    harmonia_point_box(c, x, y, w, h, h * 9 / 20, 0, 0, 0, 120);
}

void harmonia_words(EidosUiCtx *c, UiWordsPage *m)
{
    static const Look look = { 0x484850u, 0xC8C8D0, 0xA0A0B0u, 0x1078B8u, 0xE8F4FCu, 0xF8F8F8u, harmonia_white_window, h_button, h_shade };

    harmonia_slate(c, 0, 0, m->in.w, bw_foot(c, &m->in));
    words(c, &look, m);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---- Plasma ---- */

static void p_window(EidosUiCtx *c, int x, int y, int w, int h)
{
    bw_box(c, x, y, w, h, 0x08080Au, 200);
    bw_box(c, x, y, w, 1, HUE, 255);
    bw_box(c, x, y + h - 1, w, 1, HUE, 255);
}

static void p_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, UiSpot *spot)
{
    plasma_key_plate(c, x, y, w - h / 2, h, label, HUE, lit, spot);        /* (it leans h / 2 to the right) */
}

static void p_shade(EidosUiCtx *c, int x, int y, int w, int h)
{
    plasma_lean(c, x, y, w - h / 2, h, 0, 0, 120);
}

void plasma_words(EidosUiCtx *c, UiWordsPage *m)
{
    static const Look look = { 0xF8F8F8u, SHADE, 0x707078u, 0xF8D030u, 0x282830u, 0xFFFFFFu, p_window, p_button, p_shade };

    plasma_page_ground(c, HUE, m->in.w, bw_foot(c, &m->in));
    words(c, &look, m);
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}

/* ---- Kosmos ---- */

static void k_window(EidosUiCtx *c, int x, int y, int w, int h)
{
    ui_panel(c, x, y, w, h, UI_CUT_DEF, 7, UI_BODY, UI_EDGE2, 235);
}

static void k_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, UiSpot *spot)
{
    ui_panel(c, x, y, w, h, UI_CUT_DEF, 5, lit ? UI_NAVY2 : UI_BODY2, lit ? UI_CYAN : UI_EDGE2, 245);
    bw_text_in(c, x + 8, y + ui_text_y(h, UI_FONT_LARGE), w - 16, label, UI_WHITE, SHADE, 1);
    *spot = bw_spot(x, y, w, h);
}

static void k_shade(EidosUiCtx *c, int x, int y, int w, int h)
{
    bw_box(c, x + 1, y + 1, w - 2, h - 2, 0, 110);
}

void kosmos_words(EidosUiCtx *c, UiWordsPage *m)
{
    static const Look look = { UI_WHITE, SHADE, UI_EDGE2, UI_CYAN, 0x202020u, UI_WHITE, k_window, k_button, k_shade };

    ui_fill(c, 0, 0, m->in.w, m->in.h, 0, 120);
    words(c, &look, m);
    bw_hints(c, &m->in, &m->hints, 0);
}
