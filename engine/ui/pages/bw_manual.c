/*
 * engine/ui/pages/bw_manual.c -- the Help program in Harmonia
 * (pages/manual.h): the game's list of plates at the left, and beside it
 * what the chosen one opens, the next list or the topic itself on a sheet of
 * paper with the game's picture.
 */

#include "bw_parts.h"
#include "../ui_lang.h"

#include <stdio.h>
#include <string.h>

#define INK    0x484850u
#define INK_SH 0xC8C8D0
#define PALE   0xF8F8F8u
#define PITCH  25
#define PAPER  334              /* the sheet's inside */

/* The DS's plate at its own fineness: a dark edge, a light rim, a dark inner line, a soft body. */
static void topic_plate(EidosUiCtx *c, int x, int y, int w, int h, const char *s, int lit, int unread, UiSpot *spot)
{
    const int p = h * 2 / 5, note = unread ? ui_text_w(ui_tr("NEW!"), UI_FONT_SMALL) + 8 : 0;

    harmonia_point_box(c, x + 1, y + 1, w, h, p, 0, 0x000000u, 0x000000u, 70);
    harmonia_point_box(c, x, y, w, h, p, 0, 0x101020u, 0x101020u, 255);
    harmonia_point_box(c, x, y, w, h, p, 1, lit ? 0xB8F8FFu : 0xA8A6BCu, lit ? 0x68D0F0u : 0x807E98u, 255);
    harmonia_point_box(c, x, y, w, h, p, 2, lit ? 0x083860u : 0x24243Au, lit ? 0x083860u : 0x24243Au, 255);
    harmonia_point_box(c, x, y, w, h, p, 3, lit ? 0x1078B0u : 0x4C4B66u, lit ? 0x005484u : 0x38374Fu, 255);
    bw_text_in(c, x + p + 6, y + ui_text_y(h, UI_FONT_LARGE), w - 2 * p - 10 - note, s, PALE, lit ? 0x083050 : 0x1C1B2C, 0);
    if (unread) {
        const char *t = ui_tr("NEW!");

        ui_text(c, x + w - p - 4 - ui_text_w(t, UI_FONT_SMALL), y + ui_text_y(h, UI_FONT_SMALL), t, UI_RAW(0xF85040u), UI_RAW(0x401018u), UI_FONT_SMALL, 1);
    }
    *spot = bw_spot(x, y - 1, w, h + 3);
}

/* The ground: the DS's blue with every other row darker towards the edges. */
static void ground(EidosUiCtx *c, int w, int foot)
{
    int y;

    for (y = 0; y < foot; y++) {
        const int d = y < 40 ? 40 - y : y > foot - 63 ? y - (foot - 63) : 0, v = (y & 2) ? d : d / 2;
        const int k = v > 46 ? 46 : v;
        const u32 r = (0x60u * (u32)(46 - k) + 0x38u * (u32)k) / 46u, g = (0xA0u * (u32)(46 - k) + 0x70u * (u32)k) / 46u,
                  b = (0xB4u * (u32)(46 - k) + 0x8Cu * (u32)k) / 46u;

        bw_box(c, 0, y, w, 1, r << 16 | g << 8 | b, 255);
    }
}

typedef struct Lines {
    EidosUiCtx *c;
    int x, y, step, font, draw;
} Lines;

static void one_line(void *user, const char *s, int n)
{
    Lines *l = (Lines *)user;
    char t[256];

    snprintf(t, sizeof t, "%.*s", n, s);
    if (l->draw) {
        ui_text(l->c, l->x, l->y, t, UI_RAW(INK), UI_RAW((u32)INK_SH), l->font, 1);
    }
    l->y += l->step;
}

/* The text with `gap` rows between its paragraphs; returns the row under it. */
static int article(EidosUiCtx *c, int x, int y, int w, const char *s, int step, int gap, int font, int draw)
{
    Lines l = { c, x, y, step, font, draw };
    char t[512];

    while (*s != '\0') {
        const int n = (int)strcspn(s, "\n");

        if (n == 0) {
            l.y += gap;
        } else {
            snprintf(t, sizeof t, "%.*s", n, s);
            (void)ui_wrap(t, w, font, one_line, &l);
        }
        s += n + (s[n] != '\0');
    }
    return l.y;
}

static void sheet(EidosUiCtx *c, UiManualPage *m, int x, int foot)
{
    static const struct { int step, gap, font; } k_fit[] = {
        { 17, 6, UI_FONT_LARGE }, { 16, 6, UI_FONT_LARGE }, { 16, 3, UI_FONT_LARGE }, { 15, 3, UI_FONT_LARGE }, { 11, 5, UI_FONT_SMALL }
    };
    const int bottom = foot - 31, read = m->step == UI_MANUAL_READ;
    int y = 28, i;

    bw_box(c, x + 1, 9, PAPER + 2, bottom - 8, 0x203848u, 60);
    bw_box(c, x, 8, PAPER + 2, bottom - 8, read ? 0xB8F8FFu : 0x101020u, 255);
    bw_box(c, x + 1, 9, PAPER, bottom - 10, 0xF4F4F6u, 255);
    bw_box(c, x + 1, 9, PAPER, 18, 0x303048u, 255);
    bw_box(c, x + 1, 26, PAPER, 1, 0x8886A0u, 255);
    bw_box(c, x + 8, 15, 4, 4, 0xA8A6BCu, 255);
    bw_text_in(c, x + 18, 10, m->pages > 1 ? 240 : 306, m->title, PALE, 0x101020, 0);
    m->prev = m->next = bw_spot(0, 0, 0, 0);
    if (m->pages > 1) {
        char n[16];
        int w;

        snprintf(n, sizeof n, "%d/%d", m->page + 1, m->pages);
        w = ui_text_w(n, UI_FONT_LARGE);
        bw_text_right(c, x + PAPER - 18, 10, n, PALE, 0x101020);
        if (read) {
            bw_arrow(c, x + PAPER - 30 - w, 13, -1, m->page > 0 ? PALE : 0x606078u);
            bw_arrow(c, x + PAPER - 12, 13, 1, m->page < m->pages - 1 ? PALE : 0x606078u);
            m->prev = m->page > 0 ? bw_spot(x + PAPER - 44 - w, 8, 30, 20) : m->prev;
            m->next = m->page < m->pages - 1 ? bw_spot(x + PAPER - 20, 8, 22, 20) : m->next;
        }
    }
    if (m->picture != NULL) {
        bw_box(c, x + 39, 27, 258, 194, 0x8886A0u, 255);
        ui_image(c, x + 40, 28, m->picture, 1);
        y = 224;
        for (i = 0; i < 4 && article(c, 0, y, 316, m->flat, k_fit[i].step, k_fit[i].gap, k_fit[i].font, 0) > bottom - 5; i++) { }
        (void)article(c, x + 10, y, 316, m->flat, k_fit[i].step, k_fit[i].gap, k_fit[i].font, 1);
    } else {
        /* no picture: room for the game's own lines */
        (void)article(c, x + 10, 36, 316, m->words, 17, 10, UI_FONT_LARGE, 1);
    }
}

void harmonia_manual(EidosUiCtx *c, UiManualPage *m)
{
    const int w = m->in.w, foot = bw_foot(c, &m->in), left = (w - 640) / 2, bar = foot - 25;
    int i, x = left + 16;

    ground(c, w, foot);
    x = bw_text(c, x, 9, m->top.title, 0xFFFFFFu, 0x204050);
    if (m->top.right[0] != '\0') {
        bw_text_in(c, x + 12, 9, left + 270 - x - 12, m->top.right, 0xC8E8F0u, 0x204050, 0);
    }
    bw_box(c, left + 14, 26, 256, 1, 0xD8F0F8u, 150);
    m->seen = ui_clamp((bar - 34) / PITCH, 6, UI_MANUAL_ROWS);
    for (i = 0; i < m->n; i++) {
        topic_plate(c, left + 14, 34 + PITCH * i, 256, 22, m->row[i].label, i == m->cur, m->row[i].unread, &m->row[i].spot);
    }
    m->list = bw_spot(left + 8, 30, 280, bar - 32);
    if (m->total > m->n && m->total > 0) {
        const int h = PITCH * m->seen - 3, bead = ui_max(24, h * m->n / m->total),
                  at = 34 + (h - bead) * m->first / ui_max(1, m->total - m->n);

        bw_box(c, left + 277, 34, 6, h, 0x303048u, 255);
        bw_box(c, left + 279, 36, 2, h - 4, 0x8886A0u, 255);
        harmonia_oct(c, left + 275, at, 10, bead, 3, 0, 0x101020u, 0x101020u, 255);
        harmonia_oct(c, left + 275, at, 10, bead, 3, 1, 0xF8F8F8u, 0xC8C8D8u, 255);
        bw_note_bar(left + 273, 34, 14, h, m->first, m->n, m->total);
    }
    if (m->step <= UI_MANUAL_CATEGORIES) {
        const int room = ui_min(m->n_open, (bar - 36) / PITCH);

        bw_text_in(c, left + 300, 9, 280, m->open_title, 0xFFFFFFu, 0x204050, 0);
        if (m->open_total > room) {
            char n[12];

            snprintf(n, sizeof n, "%d", m->open_total);
            bw_text_right(c, left + 626, 9, n, 0xC8E8F0u, 0x204050);
        }
        bw_box(c, left + 298, 26, 328, 1, 0xD8F0F8u, 150);
        for (i = 0; i < room; i++) {
            const int y = 36 + PITCH * i;

            bw_box(c, left + 300, y + 6, 4, 4, 0xD8F0F8u, 200);
            bw_text_in(c, left + 312, y, 310, m->open[i], 0xE8F8FFu, 0x306078, 0);
            bw_box(c, left + 300, y + 19, 326, 1, 0xD8F0F8u, 45);
        }
    } else {
        sheet(c, m, left + 292, foot);
    }
    bw_box(c, 0, bar, w, 25, 0x101014u, 255);
    bw_box(c, 0, bar, w, 1, 0x606068u, 255);
    bw_text_in(c, left + 14, bar + 4, 500, m->say, PALE, 0x000000, 0);
    topic_plate(c, left + 536, bar + 3, 92, 19, m->back, 0, 0, &m->back_spot);
    harmonia_return_arrow(c, left + 604, bar + 9);
    m->panel = bw_spot(0, 0, w, foot);
    bw_hints(c, &m->in, &m->hints, 0x101014u);
}
