/*
 * engine/ui/pages/plasma_card.c -- Plasma's Trainer Card: the facts, or the
 * records, on dark plates from the left edge, the player before a leaning
 * column in the card's colour, the Badges on the band.
 */
#include <stdio.h>

#include "bw_parts.h"

#define BAND 99                 /* the band's height over the key bar        */
#define WHITE  0xFFFFFFu
#define GOLD   0xF0C858u
#define SHADOW 0x101014

static u32 hue_of(const UiCardPage *m)
{
    static const u32 hues[6] = { 0x10B080u, 0x9030D0u, 0xE04868u, 0x7B8B94u, 0xD8A010u, 0x88888Eu };

    return hues[ui_clamp(m->stage, 0, 5)];
}

/* A plate from the left edge; right is its right end at the foot. */
static void row_plate(EidosUiCtx *c, int y, int h, int right, const UiCardFact *f, int left, int shift)
{
    const int ty = y + ui_text_y(h, UI_FONT_LARGE);
    const int vw = ui_text_w(f->value, UI_FONT_LARGE);

    rx_slab(c, y, h, 0, 0, (right - shift + h / 2) * FP, (right - shift) * FP, 0, h, 0, 0, 0, 0, 140);
    bw_text_in(c, left + 16 - shift, ty, right - left - 34 - vw, f->label, GOLD, SHADOW, 0);
    bw_text_right(c, right - 6 - shift, ty, f->value, WHITE, SHADOW);
}

void plasma_card(EidosUiCtx *c, UiCardPage *m)
{
    const u32 hue = hue_of(m), pale = rx_mix(hue, WHITE, 35, 100);
    const int foot = bw_foot(c, &m->in), line = foot - BAND, left = m->in.safe_l, right = m->in.w - m->in.safe_r;
    const int col = right - 236, h = line - 34;
    const int back = m->face == UI_CARD_BACK;
    char t[64];
    int i, shift = 0, step;

    plasma_page_ground(c, hue, m->in.w, foot);
    i = bw_text(c, left + 14, 5, m->top.title, WHITE, SHADOW);
    if (back) {
        bw_text(c, i + ui_text_w("   ", UI_FONT_LARGE), 5, m->records_title, WHITE, SHADOW);
    }
    plasma_lean(c, col, 34, 150, h, 0x141414u, 0x141414u, 255);
    plasma_lean(c, col + 2, 36, 146, h - 2, pale, hue, 255);
    plasma_lean(c, col + 156, 34, 5, h, pale, hue, 255);
    plasma_lean(c, col + 168, 34, 2, h, hue, hue, 255);
    if (m->player != NULL) {
        ui_image(c, col + 42, line - 160, m->player, 2);
    }
    bw_text_right(c, right - 10, 5, m->top.right, 0xF8E8B0u, SHADOW);
    if (m->turn_age < UI_CARD_TURN) {
        /* the plates go out at the left and the other face's come in */
        const int e = (int)m->turn_age;

        shift = (e < 6 ? e : 11 - e) * (col - left + 60) / 5;
    }
    m->records.seen = 0;
    if (!back) {
        step = (line - 34) / UI_CARD_FACTS;
        for (i = 0; i < m->n_fact; i++) {
            const int y = 30 + step * i;

            row_plate(c, y, step - 5, col + 14 - (y + step - 65) / 2, &m->fact[i], left, shift);
        }
    } else {
        m->records.seen = (line - 28) / 18;
        if (m->records.seen > m->records.total) {
            m->records.seen = m->records.total;
        }
        m->records.list = bw_spot(0, 26, col + 14, line - 28);
        for (i = 0; i < m->records.seen && m->records.first + i < m->records.total; i++) {
            const int y = 26 + 18 * i;

            row_plate(c, y, 17, col + 14 - (y - 43) / 2, &m->records.row[m->records.first + i], left, shift);
        }
        if (m->records.total > m->records.seen) {
            const int bh = m->records.seen * 18 - 1, th = bh * m->records.seen / m->records.total;

            bw_box(c, left + 6, 26, 3, bh, 0x101014u, 200);
            bw_box(c, left + 6, 26 + (bh - th) * m->records.first / (m->records.total - m->records.seen), 3, th, WHITE, 255);
            bw_note_bar(left + 3, 26, 9, bh, m->records.first, m->records.seen, m->records.total);
        }
    }
    plasma_band(c, 0, line, m->in.w, BAND, 255);
    if (m->words[0] != '\0') {
        snprintf(t, sizeof t, "\"%s\"", m->words);
        bw_text_in(c, left + 14, line + 5, right - left - 160, t, WHITE, SHADOW, 0);
    }
    snprintf(t, sizeof t, "%s  %d", m->badges_title, m->n_won);
    bw_text_right(c, right - 12, line + 5, t, 0xC8C8D0u, SHADOW);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        const UiImage *b = m->badge[i].won ? m->badge[i].badge : NULL;
        const int pitch = (right - left - 16) / UI_CARD_BADGES, x = left + 6 + pitch * i;

        plasma_chip(c, x, line + 24, pitch - 10, 70, 0x8C8C94u, 0, 255);
        if (b != NULL) {
            ui_image(c, x + pitch / 2 + 15 - b->w / 2, line + 59 - b->h / 2, b, 1);
        }
    }
    m->card = bw_spot(0, 26, right, line - 28);
    m->card.lean_r = 0.5f;
    bw_hints(c, &m->in, &m->hints, 0);
}
