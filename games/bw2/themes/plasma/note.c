/*
 * games/bw2/themes/plasma/note.c -- what the player just got: a card at the
 * left that stands over the bar with the game's words.
 */
#include <math.h>
#include <stdio.h>

#include "plasma.h"

#define CARD_H 60.0f
#define CARD_GAP 17.0f          /* over the words                          */
#define CARD_LEAST 225.0f
#define ICON_X 42.0f
#define WORDS_X 82.5f
#define COMES 8                 /* frames                                  */
#define GOES 5

static u32 own_rgb(int kind)
{
    switch (kind) {
    case UI_GOT_TM:
        return 0xC040E8u;
    case UI_GOT_KEY_ITEM:
        return pl_pocket_rgb(4);
    case UI_GOT_BADGE:
    case UI_GOT_MEDAL:
        return PL_MEDAL_RGB;
    case UI_GOT_EGG:
    case UI_GOT_POKEMON:
        return pl_entry_rgb(UI_ENTRY_POKEMON);
    default:
        return pl_pocket_rgb(0);
    }
}

/* How much of its way in is left: 1 away, 0 there. */
static float away(const UiFieldNote *m)
{
    const int going = m->in.closing != UI_NEVER;
    const float t = going ? 1.0f - fminf((float)(m->in.closing + 1) / (float)GOES, 1.0f) : fminf((float)(m->in.age + 1) / (float)COMES, 1.0f);

    return (1.0f - t) * (1.0f - t);
}

void pl_field_note(EidosUiCtx *c, const PlTalkShape *shape, UiFieldNote *m)
{
    const PlSet *s = pl_set(m->in.look);
    const float left = (float)m->in.safe_l, y = (float)m->foot - CARD_GAP - CARD_H, mid = y + CARD_H / 2.0f;
    const float most = (float)(m->in.w - m->in.safe_r) - left - WORDS_X - 90.0f;
    const int thirds = pl_text_fit(c, m->name, most, 6), large = m->icon != NULL && m->icon->w > 40;
    const s32 shadow = pl_row_shadow(s, 0);
    char count[16] = "";
    float name_w, w, x;

    m->busy = (m->in.closing != UI_NEVER && m->in.closing + 1 < GOES) || (m->in.closing == UI_NEVER && m->in.age + 1 < COMES);
    if (m->in.closing != UI_NEVER && m->in.closing >= GOES) {
        return;
    }
    if (m->count > 1) {
        snprintf(count, sizeof count, "x%d", m->count);
    }
    name_w = fx_text_w(c, m->name, UI_FONT_LARGE, thirds) + (count[0] != '\0' ? 10.5f + fx_text_w(c, count, UI_FONT_LARGE, 4) : 0.0f);
    w = left + fmaxf(CARD_LEAST, WORDS_X + name_w + 16.5f);
    x = left - away(m) * (w + 30.0f);
    shape->bar(c, s, w + x - left, y, CARD_H, s->edge);
    if (x + 6.0f > 0.0f) {
        pl_box(c, fmaxf(x, 0.0f), y, x + 6.0f, y + CARD_H, own_rgb(m->kind), 255);
    }
    pl_goods_icon(c, m->icon, x + ICON_X, mid, large ? 3 : 4);
    pl_text(c, x + WORDS_X, y + 22.5f, m->name, s->ink, shadow, thirds);
    if (count[0] != '\0') {
        pl_text(c, x + WORDS_X + fx_text_w(c, m->name, UI_FONT_LARGE, thirds) + 10.5f, y + 24.0f, count, s->ink, shadow, 4);
    }
    pl_text(c, x + WORDS_X, y + 43.5f, m->sort, s->dim, shadow, 3);
}
