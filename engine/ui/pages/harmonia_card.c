/*
 * engine/ui/pages/harmonia_card.c -- Harmonia's Trainer Card: one face of
 * the game's card at the left, and at its right the Badge case, each Leader
 * beside the Badge won.  Made for 480 x 270 dots.
 */
#include <stdio.h>

#include "bw_parts.h"

#define CASE_W 204              /* the case, with its rim                    */
#define CASE_CELL 101
#define RECORD_STEP 15
#define RECORD_MAX 9            /* the DS's rows fit over the card's plate   */

/* What is written on the card, in the ink of its colour (record: on its back). */
typedef struct Ink { u32 label, value, record, line; s32 shadow; } Ink;

static Ink ink_of(const UiCardPage *m)
{
    static const Ink inks[6] = {
        { 0x005038u, 0x003828u, 0x004430u, 0x00A070u, 0xA0FFD8 }, { 0xF0D0FFu, 0xFFFFFFu, 0xF0D0FFu, 0x7000B0u, 0x500880 },
        { 0xFFE8ECu, 0xFFFFFFu, 0xFFE8ECu, 0xC01840u, 0x900830 }, { 0x20282Cu, 0x101418u, 0x181E22u, 0x5A686Eu, 0xB4C0C6 },
        { 0x705000u, 0x504010u, 0x604400u, 0xC89000u, 0xF8E080 }, { 0x404040u, 0x202020u, 0x303030u, 0x909090u, 0xE8E8E8 },
    };
    static const Ink on_black = { 0xC0C0C0u, 0xF8F8F8u, 0xC0C0C0u, 0x585858u, 0x101010 };
    const UiImage *p = m->picture[UI_CARD_FRONT];

    /* the last card is white in White, black in Black */
    if (m->stage == 5 && p != NULL && p->rgba[(52 * UI_CARD_PICTURE_W + 100) * 4] < 0x80) {
        return on_black;
    }
    return inks[ui_clamp(m->stage, 0, 5)];
}

/* Rows of the card's picture from `from` on, at (x, y). */
static void rows_of(EidosUiCtx *c, const UiImage *p, int from, int n, int x, int y)
{
    const UiImage part = { p->w, n, p->rgba + (size_t)from * (size_t)p->w * 4 };

    ui_image(c, x, y, &part, 1);
}

static void front(EidosUiCtx *c, const UiCardPage *m, const Ink *k, int x, int y)
{
    int i, row = 0;

    if (m->picture[UI_CARD_FRONT] != NULL) {
        ui_image(c, x, y, m->picture[UI_CARD_FRONT], 1);
    }
    if (m->player != NULL) {
        ui_image(c, x + 160, y + 16, m->player, 1);
    }
    for (i = 0; i < m->n_fact; i++) {
        const UiCardFact *f = &m->fact[i];
        const int money = f->kind == UI_CARD_MONEY, top = y + (money ? 103 : 32 + 16 * row), right = x + (money ? 230 : 150);
        const int lw = ui_text_w(f->label, UI_FONT_LARGE), vw = ui_text_w(f->value, UI_FONT_LARGE);

        if (f->kind == UI_CARD_ID || f->kind == UI_CARD_TIME) {
            continue;                   /* the DS has them on the back        */
        }
        bw_text_in(c, x + 23, top, right - x - 27 - (vw < 60 ? vw : 60), f->label, k->label, k->shadow, 0);
        if (lw + vw + 4 <= right - x - 23) {
            bw_text_right(c, right, top, f->value, k->value, k->shadow);
        } else {
            bw_text_in(c, right - 60, top, 60, f->value, k->value, k->shadow, 0);
        }
        if (f->kind == UI_CARD_NAME) {
            row++;
            bw_text_right(c, right, top + 16, m->top.right, k->value, k->shadow);
        }
        row += !money;
    }
    bw_text_in(c, x + 23, y + 120, 208, m->words, k->value, k->shadow, 0);
}

static void records(EidosUiCtx *c, UiCardPage *m, const Ink *k, int x, int y)
{
    const UiImage *p = m->picture[UI_CARD_BACK];
    int i, bar;

    if (p != NULL) {
        /* the plain part of the picture goes on over the place of the signature */
        EidosUiRect whole;

        ui_image(c, x, y, p, 1);
        ui_push(c, 0, 0, &whole);
        ui_clip(c, x + 14, y, 228, UI_CARD_PICTURE_H);
        for (i = 0; i < 82; i++) {
            rows_of(c, p, 60, 1, x, y + 60 + i);
        }
        rows_of(c, p, 73, 12, x, y + 142);
        ui_pop(c, 0, 0, &whole);
    }
    m->records.seen = m->records.total < RECORD_MAX ? m->records.total : RECORD_MAX;
    m->records.list = bw_spot(x + 14, y + 12, 228, 142);
    for (i = 0; i < m->records.seen && m->records.first + i < m->records.total; i++) {
        const UiCardFact *f = &m->records.row[m->records.first + i];
        const int top = y + 16 + RECORD_STEP * i;

        bw_text_in(c, x + 22, top, 200 - ui_text_w(f->value, UI_FONT_LARGE), f->label, k->record, k->shadow, 0);
        bw_text_right(c, x + 226, top, f->value, k->record, k->shadow);
        if (i > 0) {
            bw_box(c, x + 20, top - 2, 208, 1, k->line, 140);
        }
    }
    if (m->records.total > m->records.seen) {
        bar = 130 * m->records.seen / m->records.total;
        bw_box(c, x + 231, y + 18, 3, 130, k->line, 255);
        bw_box(c, x + 231, y + 18 + (130 - bar) * m->records.first / (m->records.total - m->records.seen), 3, bar, k->record, 255);
        bw_note_bar(x + 229, y + 18, 7, 130, m->records.first, m->records.seen, m->records.total);
    }
}

static void badge_case(EidosUiCtx *c, const UiCardPage *m, int x, int foot)
{
    const int cell = foot / 4;
    int i;

    bw_box(c, x, 0, m->in.w - x, foot, 0x282820u, 255);
    bw_box(c, x + 1, 0, m->in.w - x - 1, foot, 0x9C9C88u, 255);
    bw_box(c, x + 2, 0, m->in.w - x - 2, foot, 0x46463Cu, 255);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        const UiCardBadge *b = &m->badge[i];
        const int cx = x + 3 + CASE_CELL * (i & 1), cy = cell * (i >> 1), mid = cy + cell / 2;

        bw_box(c, cx, cy + cell - 1, CASE_CELL, 1, 0x34342Cu, 255);
        bw_box(c, cx, cy + cell, CASE_CELL, 1, 0x5C5C50u, 255);
        if (i & 1) {
            bw_box(c, cx - 1, cy, 1, cell, 0x34342Cu, 255);
            bw_box(c, cx, cy, 1, cell, 0x5C5C50u, 255);
        }
        bw_box(c, cx + 5, mid - 25, 50, 50, 0x15150Fu, 255);
        if (!b->won) {
            continue;                   /* an empty place in the case         */
        }
        if (b->leader != NULL) {
            ui_image(c, cx + 6, mid - 24, b->leader, 1);
        }
        if (b->badge != NULL) {
            const int bx = cx + 78 - b->badge->w / 2, by = mid - b->badge->h / 2;

            bw_shape(c, bx + 2, by + 2, b->badge, 0x15150Fu, 120);
            ui_image(c, bx, by, b->badge, 1);
        }
    }
}

void harmonia_card(EidosUiCtx *c, UiCardPage *m)
{
    const int foot = bw_foot(c, &m->in), case_x = m->in.w - m->in.safe_r - CASE_W, left = m->in.safe_l;
    const int x = left + (case_x - left - UI_CARD_PICTURE_W) / 2, y = (foot - 165) / 2;
    const Ink k = ink_of(m);
    EidosUiRect whole;
    int i;

    bw_box(c, 0, 0, m->in.w, foot, 0x505050u, 255);
    for (i = 0; i < foot; i += 8) {
        bw_box(c, 0, i, m->in.w, 1, 0x5E5E5Eu, 255);
    }
    for (i = 0; i < m->in.w; i += 8) {
        bw_box(c, i, 0, 1, foot, 0x5E5E5Eu, 255);
    }
    ui_push(c, 0, 0, &whole);
    if (m->turn_age < UI_CARD_TURN) {
        /* it closes to its middle and opens on the other face */
        const int e = (int)m->turn_age, w = (UI_CARD_PICTURE_W + 8) * (e < 6 ? 256 - e * 40 : 16 + (e - 6) * 40) / 256;

        ui_clip(c, x + (UI_CARD_PICTURE_W + 4 - w) / 2, 0, w, foot);
    }
    harmonia_oct(c, x + 4, y + 5, 256, 167, 8, 0, 0, 0, 100);
    m->records.seen = 0;
    if (m->face == UI_CARD_FRONT) {
        front(c, m, &k, x, y);
    } else {
        records(c, m, &k, x, y);
    }
    ui_pop(c, 0, 0, &whole);
    m->card = bw_spot(x, y, UI_CARD_PICTURE_W, UI_CARD_PICTURE_H);
    badge_case(c, m, case_x, foot);
    bw_hints(c, &m->in, &m->hints, 0);
}
