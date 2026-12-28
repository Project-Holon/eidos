/*
 * engine/ui/pages/bw_mail.c -- the PC's mailbox, on a canvas of 480 x 270
 * dots.  Harmonia: the chosen letter's sheet at the left, all ten places of
 * the game's list at the right.  Plasma: the names along the page's leaning
 * line, the letters lie in a fan behind the chosen one.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"

#define PALE   0xF8F8F8u
#define INK    0x484850u
#define INK_S  0xC8C8D0
#define SHADE  0x202020
#define HUE    0x58A048u        /* Plasma's page */
#define BAND   32
#define EDGES  4                /* the letters seen behind the chosen one */

static void no_answers(UiMailPage *m)
{
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    memset(&m->prev, 0, sizeof m->prev);
    m->next = m->panel = m->prev;
}

/* The letter with its dark edge, its paper's corner at (x, y). */
static void letter(EidosUiCtx *c, const UiMailPage *m, int x, int y)
{
    bw_box(c, x - 3, y - 3, UI_LETTER_W + 6, UI_LETTER_H + 6, 0x101418u, 255);
    if (m->letter != NULL) {
        ui_image(c, x, y, m->letter, 1);
    } else {
        bw_box(c, x, y, UI_LETTER_W, UI_LETTER_H, 0xF8F8E8u, 255);
    }
}

/* "1/2" between its two arrows, from x on: nothing with one page only.  Returns its end. */
static int page_of(EidosUiCtx *c, UiMailPage *m, int x, int y, u32 ink, u32 off)
{
    char t[16];
    int end;

    if (m->pages < 2) {
        return x;
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
    end = x + 14 + ui_text_w(t, UI_FONT_LARGE);
    bw_arrow(c, x, y + 3, -1, m->page > 0 ? ink : off);
    bw_text(c, x + 12, y, t, ink, SHADE);
    bw_arrow(c, end + 5, y + 3, 1, m->page + 1 < m->pages ? ink : off);
    if (m->step == UI_MAIL_LIST) {
        if (m->page > 0) {
            m->prev = bw_spot(x - 8, 0, 10 + (end - x) / 2, 28);
        }
        if (m->page + 1 < m->pages) {
            m->next = bw_spot(x + 2 + (end - x) / 2, 0, 18 + (end - x) / 2, 28);
        }
    }
    return end + 14;
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

/* A place of the list: an envelope and the name, or an empty one. */
static void h_slot(EidosUiCtx *c, int x, int y, int w, int h, const char *name, int on, int hover)
{
    const int empty = name[0] == '\0';
    const u32 line = on ? 0x30D8F8u : empty ? 0x3C3C3Cu : hover ? 0x58A0E0u : 0x2868B0u;
    int k;

    harmonia_oct(c, x + 2, y + 3, w, h, 5, 0, 0x101418u, 0x101418u, 120);
    harmonia_oct(c, x, y, w, h, 5, 0, 0x141414u, 0x141414u, 255);
    harmonia_oct(c, x, y, w, h, 5, 1, line, line, 255);
    harmonia_oct(c, x, y, w, h, 5, on ? 3 : 2, on ? 0x3080D0u : empty ? 0x303030u : 0x305068u, on ? 0x2060B0u : empty ? 0x282828u : 0x284058u, 255);
    if (empty) {
        return;
    }
    bw_box(c, x + 9, y + h / 2 - 6, 16, 12, PALE, 255);
    bw_box(c, x + 10, y + h / 2 - 5, 14, 10, on ? 0x3080D0u : 0x305068u, 255);
    for (k = 0; k < 7; k++) {
        bw_box(c, x + 10 + k, y + h / 2 - 5 + k * 5 / 7, 1, 1, PALE, 255);
        bw_box(c, x + 23 - k, y + h / 2 - 5 + k * 5 / 7, 1, 1, PALE, 255);
    }
    bw_text_in(c, x + 32, y + ui_text_y(h, UI_FONT_LARGE), w - 38, name, PALE, 0x182028, 0);
}

void harmonia_mail(EidosUiCtx *c, UiMailPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l + ui_max(0, (m->in.w - m->in.safe_l - m->in.safe_r - 480) / 2);
    const int down = ui_max(0, (foot - 253) / 2), open = m->step != UI_MAIL_LIST, asks = open && m->step != UI_MAIL_READ;
    int i, y;

    no_answers(m);
    m->column = m->across = 0;
    bw_box(c, 0, 0, m->in.w, foot, 0x505050u, 255);
    for (y = (3 + down) % 8; y < foot; y += 8) {
        bw_box(c, 0, y, m->in.w, 1, 0x2C6468u, 255);
    }
    for (i = (3 + left) % 8; i < m->in.w; i += 8) {
        bw_box(c, i, 0, 1, foot, 0x2C6468u, 255);
    }
    bw_box(c, 0, 2, m->in.w, 26, 0x181818u, 255);
    harmonia_oct(c, left + 4, 3, 150, 24, 5, 0, PALE, 0xE8E8E8u, 255);
    bw_text_in(c, left + 4, 3 + ui_text_y(24, UI_FONT_LARGE), 150, m->top.title, INK, INK_S, 1);
    (void)page_of(c, m, left + 372, 8, PALE, 0x606060u);
    bw_text_right(c, left + 470, 8, m->top.right, PALE, SHADE);
    /* the sheet at the left */
    y = 33 + down;
    harmonia_oct(c, left + 6, y, 268, 208, 8, 0, 0x141414u, 0x141414u, 255);
    harmonia_oct(c, left + 6, y, 268, 208, 8, 1, 0x80F8F8u, 0x60E0E8u, 255);
    harmonia_oct(c, left + 6, y, 268, 208, 8, 3, 0x2878C8u, 0x2050A8u, 255);
    if (open && m->letter != NULL) {
        letter(c, m, left + 12, y + 8);
    } else if (m->cover != NULL) {
        ui_image(c, left + 72, y + 55, m->cover, 2);
    }
    if (!open && m->from[0] != '\0') {
        harmonia_say(c, left + 14, y + 167, 252, 33, m->from);
    }
    for (i = 0; i < UI_MAIL_ROWS; i++) {
        const int x = left + 282 + 98 * (i & 1), ry = y + 2 + 42 * (i / 2);

        memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
        if (!asks) {
            h_slot(c, x, ry, 94, 34, m->row[i].name, i == m->cur && !open, m->row[i].hover);
        }
        if (!open) {
            m->row[i].spot = bw_spot(x - 2, ry - 4, 98, 42);
        }
    }
    m->list = bw_spot(left + 276, y, 204, 212);
    if (m->step == UI_MAIL_READ) {
        bw_box(c, left + 276, y, 204, 220, 0, 110);
        h_slot(c, left + 282 + 98 * (m->cur & 1), y + 2 + 42 * (m->cur / 2), 94, 34, m->who, 1, 0);
    }
    if (asks) {
        if (m->who[0] != '\0') {
            h_slot(c, left + 282, y + 2, 192, 34, m->who, 1, 0);
        }
        bw_words(c, left + 284, y + 49, 190, 17, 0, m->ask.n > 0 || m->step == UI_MAIL_MENU ? 2 : 5, m->said, PALE, SHADE);
        if (m->more) {
            bw_arrow(c, left + 464, y + 122, 1, PALE);
        }
        for (i = 0; i < m->ask.n && i < 4; i++) {
            harmonia_plate(c, left + 304, y + 87 + 32 * i, 166, 27, m->ask.label[i], i == m->ask.cur, i == m->ask.n - 1, &m->ask.spot[i]);
        }
    }
    bw_hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

void plasma_mail(EidosUiCtx *c, UiMailPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - BAND, down = ui_max(0, (line - 221) / 2), left = m->in.safe_l;
    const int right = m->in.w - m->in.safe_r, x = right - 266, y = 10 + down, rows = ui_clamp((line - 28) / 29, 1, UI_MAIL_ROWS);
    const int first = ui_clamp(m->cur - rows / 2, 0, UI_MAIL_ROWS - rows);
    const int slant = right - 480 + 206 + down / 2;     /* where the page's leaning line begins */
    int i, k, at;

    no_answers(m);
    m->column = m->across = 1;
    for (i = 0; i < foot; i++) {
        bw_box(c, 0, i, m->in.w, 1, rx_mix(rx_mix(0x0C0C0Cu, HUE, 16, 100), rx_mix(0x1C1C1Cu, HUE, 34, 100), i, foot - 1), 255);
    }
    for (i = 4; i < line - 3; i += 5) {
        for (k = 3; k < m->in.w - 2; k += 5) {
            bw_box(c, k, i, 2, 2, rx_mix(0x3A3A3Au, HUE, 25, 100), 70);
        }
    }
    at = bw_text(c, left + 10, 5, m->top.title, 0xFFFFFFu, 0x101014) + 12;
    at = bw_text(c, at, 5, m->top.right, rx_mix(HUE, 0xFFFFFFu, 55, 100), 0x101014) + 16;
    (void)page_of(c, m, at, 5, 0xFFFFFFu, 0x5C7058u);
    for (i = 0; i < UI_MAIL_ROWS; i++) {
        UiMailRow *r = &m->row[i];
        const int ry = 28 + 29 * (i - first), h = 25, w = slant - 12 - (ry + h) / 2, on = i == m->cur;

        memset(&r->spot, 0, sizeof r->spot);
        if (i < first || i >= first + rows) {
            continue;
        }
        rx_slab(c, ry, h, 0, 0, (w + h / 2) * 256, w * 256, 0, h, 0, 0, on ? 0x141414u : 0, on ? 0x141414u : 0, on ? 255 : !r->there ? 50 : r->hover ? 200 : 130);
        if (on) {
            rx_slab(c, ry, h, 0, 0, (w + h / 2) * 256, w * 256, 1, h - 1, 0, INSET, RX_WHITE, RX_WHITE_LO, 255);
            rx_slab(c, ry, h, (w + h / 2 - 8) * 256, (w - 8) * 256, (w + h / 2) * 256, w * 256, 1, h - 1, 0, INSET, rx_mix(HUE, 0xFFFFFFu, 40, 100), HUE, 255);
        }
        bw_text_in(c, left + 10, ry + ui_text_y(h, UI_FONT_LARGE), w - 16 - left, r->name, on ? RX_INK : PALE, on ? (s32)RX_INK_SH : 0x101014, 0);
        if (m->step == UI_MAIL_LIST) {
            r->spot = bw_spot(0, ry - 2, w + h / 2, 29);
            r->spot.lean_r = 0.5f;
        }
    }
    m->list = bw_spot(0, 26, slant - 40, line - 26);
    bw_note_bar(0, 28, slant - 40, line - 30, first, rows, UI_MAIL_ROWS);
    for (i = 0; i < line; i++) {
        rx_slab(c, i, 1, (slant - i / 2) * 256, (slant - i / 2) * 256, (slant + 3 - i / 2) * 256, (slant + 3 - i / 2) * 256, 0, 1, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
    }
    if (m->letter != NULL) {
        /* the other letters behind it, seen as edges */
        for (i = ui_clamp(m->count - 1, 0, EDGES); i > 0; i--) {
            bw_box(c, x + 2 + 4 * i, y - 2 + 3 * i, UI_LETTER_W, UI_LETTER_H, i & 1 ? 0xC8D8C0u : 0xA8C0A0u, 255);
            bw_box(c, x + 2 + 4 * i, y - 2 + 3 * i, UI_LETTER_W, 1, 0x405038u, 255);
            bw_box(c, x + 257 + 4 * i, y - 2 + 3 * i, 1, UI_LETTER_H, 0x405038u, 255);
        }
        letter(c, m, x, y);
        if (m->step == UI_MAIL_LIST) {
            bw_box(c, x - 3, y - 3, UI_LETTER_W + 6, UI_LETTER_H + 6, 0, 70);
        }
    }
    plasma_band(c, 0, line, m->in.w, BAND, 255);
    at = line + 5 + ui_text_y(24, UI_FONT_LARGE);
    if (m->step == UI_MAIL_LIST || m->step == UI_MAIL_READ) {
        bw_text(c, left + 12, at, m->step == UI_MAIL_READ ? m->title : m->from, 0xFFFFFFu, 0x101014);
    } else if (m->step == UI_MAIL_MENU) {
        if (m->ask.n == 0) {
            bw_text_in(c, left + 12, at, right - left - 24, m->said, 0xFFFFFFu, 0x101014, 0);
        }
        for (i = 0; i < m->ask.n && i < 4; i++) {
            plasma_key_plate(c, left + 10 + 116 * i, line + 7, 104, 21, m->ask.label[i], HUE, i == m->ask.cur, &m->ask.spot[i]);
        }
    } else {
        const int from = right - 6 - 92 * m->ask.n;

        bw_text_in(c, left + 12, at, from - left - 24, m->said, 0xFFFFFFu, 0x101014, 0);
        for (i = 0; i < m->ask.n && i < 4; i++) {
            plasma_key_plate(c, from + 92 * i, line + 7, 80, 21, m->ask.label[i], HUE, i == m->ask.cur, &m->ask.spot[i]);
        }
        if (m->more) {
            bw_arrow(c, right - 16, line + 14, 1, 0xFFFFFFu);
        }
    }
    bw_hints(c, &m->in, &m->hints, 0);
}
