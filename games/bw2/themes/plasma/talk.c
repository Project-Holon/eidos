/*
 * games/bw2/themes/plasma/talk.c -- what is said in the field, the answers
 * on it and the registered items.  Horos and Helix set them the same way,
 * each with its own bar and row (PlTalkShape, plasma.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#include "ui_lang.h"

#define SAY_W 420.0f            /* the bar of the words, at its middle height */
#define SAY_H 46.5f             /* ... with two lines                       */
#define SAY_LINE 16.5f
#define SAY_GAP 7.5f            /* from the foot, and between two bars      */
#define WORDS_X 15.0f
#define SHOP 0x18A8C8u
#define ROW_END 12.0f           /* free at the right of an answer's words   */

static float said_h(const UiSaid *t)
{
    return SAY_H + (t->lines > 2 ? (float)(t->lines - 2) * SAY_LINE : 0.0f);
}

void pl_arrow(EidosUiCtx *c, float x, float y, float way, float r, u32 rgb)
{
    const FxPoint down[3] = { { x - r * 1.2f, y - r * 0.6f }, { x + r * 1.2f, y - r * 0.6f }, { x, y + r } };
    const FxPoint up[3] = { { x, y - r }, { x + r * 1.2f, y + r * 0.6f }, { x - r * 1.2f, y + r * 0.6f } };

    pl_fill(c, way > 0.0f ? down : up, 3, rgb, 255);
}

/* The bar's edge rises to a point under whoever speaks: behind the bar, and in front of its edge. */
static void tail(EidosUiCtx *c, const PlSet *s, float x, float y, int front)
{
    const FxPoint line[3] = { { x - 2.25f, y - 18.75f }, { x + 24.75f, y + 2.25f }, { x - 3.75f, y + 2.25f } };
    const FxPoint edge[3] = { { x - 1.05f, y - 15.45f }, { x + 21.0f, y + 2.25f }, { x - 2.25f, y + 2.25f } };
    const FxPoint hole[3] = { { x + 0.45f, y - 11.7f }, { x + 16.95f, y + 1.5f }, { x - 0.45f, y + 1.5f } };

    if (front) {
        pl_fill(c, hole, 3, s->row_top, 255);
    } else {
        pl_fill(c, line, 3, PL_INK, 255);
        pl_fill(c, edge, 3, s->edge, 255);
    }
}

static void draw_said(EidosUiCtx *c, const PlTalkShape *shape, const PlSet *s, const UiPageIn *in, const UiSaid *t, float y)
{
    const float left = (float)in->safe_l, w = left + SAY_W, h = said_h(t);
    const int points = t->kind == UI_SAID_PERSON && t->who_x != UI_NO_VALUE;
    const float x = fminf(fmaxf((float)t->who_x, left + 12.0f), w - 60.0f);
    const s32 shadow = pl_row_shadow(s, 0);
    const float at[5] = { w, y, h, points ? x : -1.0f, left };
    FxPart part;
    int i;

    if (pl_part(c, &part, shape->name, 20 + t->lines, fx_key(0, at, sizeof at), 0.0f, y - 19.0f, w + 9.0f, y + h)) {
        if (points) {
            tail(c, s, x, y, 0);
        }
        shape->bar(c, s, w, y, h, s->edge);
        if (points) {
            tail(c, s, x, y, 1);
        }
        fx_part_end(c, &part);
    }
    for (i = 0; i < t->lines; i++) {
        fx_said(c, t->text, i, left + WORDS_X, y + 15.0f + (float)i * SAY_LINE - 8.0f * fx_dot(c, 4), s->ink, s->accent,
                shadow < 0 ? s->row_top : (u32)shadow, 4, NULL);
    }
    if (t->more) {
        pl_arrow(c, w - shape->more_x, y + h - 10.5f, 1.0f, 3.75f, s->accent);
    }
}

/* The player's money in our letters: a bar on the left edge under the field's. */
static void draw_purse(EidosUiCtx *c, const PlTalkShape *shape, const PlSet *s, const UiFieldTalk *m)
{
    const char *const word = ui_tr("Money");
    const float left = (float)m->in.safe_l, y = (float)m->bar + 10.0f, w = fx_text_w(c, word, UI_FONT_LARGE, 3);
    const s32 shadow = pl_row_shadow(s, 0);
    char t[16];

    snprintf(t, sizeof t, "$%d", m->purse);
    shape->bar(c, s, left + w + fx_text_w(c, t, UI_FONT_LARGE, 4) + 46.5f, y, 22.5f, s->edge);
    pl_text(c, left + 12.0f, y + 11.25f, word, s->dim, shadow, 3);
    pl_text(c, left + 21.0f + w, y + 11.25f, t, s->ink, shadow, 4);
}

/* The window's own picture of the money. */
static void draw_money(EidosUiCtx *c, const PlTalkShape *shape, const PlSet *s, const UiFieldTalk *m)
{
    const float left = (float)m->in.safe_l, y = (float)m->bar + 10.0f;
    const s32 shadow = pl_row_shadow(s, 0);
    float w = 0.0f, h = 0.0f;

    if (!fx_letters(NULL, m->money, -1, 0.0f, 0.0f, 0, 0, 3, &w, &h)) {
        return;
    }
    shape->bar(c, s, left + w + 37.5f, y, h + 7.5f, s->edge);
    fx_letters(c, m->money, -1, left + 12.0f, y + 3.75f, s->ink, shadow < 0 ? s->row_top : (u32)shadow, 3, NULL, NULL);
}

/* The words of what is not there yet, as a shop has the price of what costs too much. */
static u32 away_ink(const PlSet *s, int chosen)
{
    return chosen ? pl_mix(s->on_ink, 0x808890u, 0.5f) : s->dim;
}

void pl_answers(EidosUiCtx *c, const PlTalkShape *shape, const UiPageIn *in, UiAnswers *a, PlChoice *choice, float top, float foot,
                float least, u32 rgb)
{
    const PlSet *s = pl_set(in->look);
    const int many = a->n > 5;
    const float words = fx_text_w(c, a->longest != NULL ? a->longest : "", UI_FONT_LARGE, 4) + 24.0f + ROW_END;
    const float room = ((foot - top) + (many ? 4.5f : 6.0f)) / (float)(a->n > 0 ? a->n : 1);
    const float gap = many ? 4.5f : 6.0f, rest = fminf(many ? 21.0f : 25.5f, room - gap);
    const float big = rest >= 21.0f ? rest * (many ? 1.215f : 1.235f) : rest;
    const float right = (float)in->w, wide = (float)in->safe_r + fmaxf(least, words);
    float y[UI_ANSWERS_MAX], h[UI_ANSWERS_MAX], all;
    int i;

    memset(&a->up, 0, sizeof a->up);
    memset(&a->down, 0, sizeof a->down);
    memset(&a->panel, 0, sizeof a->panel);
    if (a->n <= 0) {
        return;
    }
    pl_choice(choice, in, a->cur, a->cur_age);
    all = (float)(a->n - 1) * (rest + gap) + (a->cur < 0 ? rest : big);
    pl_rows(choice, a->cur_age, a->n, rest, a->cur < 0 ? rest : big, gap, foot - all, foot, y, h);
    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur, pressed = chosen && a->press_age < 4u, away = (int)(a->away >> i & 1u);
        const float x = right - wide - 16.5f * pl_share(choice, i, a->cur_age);
        const float at = shape->place(x, foot, y[i], h[i], right, &a->spot[i]);
        FxPart part;

        if (pl_part(c, &part, shape->name, i, pl_row_key(a->label[i], x, y[i], h[i], right, chosen | away << 1, pressed, rgb), at - 32.0f, y[i],
                    right, y[i] + h[i])) {
            shape->row(c, s, at, y[i], h[i], right, chosen, pressed, rgb);
            pl_text(c, at, y[i] + h[i] / 2.0f, a->label[i], away ? away_ink(s, chosen) : pl_row_ink(s, chosen), pl_row_shadow(s, chosen),
                    pl_text_fit(c, a->label[i], right - (float)in->safe_r - 4.0f - at, 4));
            fx_part_end(c, &part);
        }
    }
    if (a->first > 0) {
        const float x = right - (float)in->safe_r - 16.0f;

        pl_arrow(c, x, y[0] - 6.0f, -1.0f, 3.75f, PL_INK);
        pl_arrow(c, x, y[0] - 6.0f, -1.0f, 2.7f, s->accent);
        a->up.r = (EidosUiRect){ (int)x - 14, (int)y[0] - 13, 28, 12 };
    }
    if (a->first + a->n < a->total) {
        const float x = right - (float)in->safe_r - 16.0f, low = y[a->n - 1] + h[a->n - 1];

        pl_arrow(c, x, low + 5.0f, 1.0f, 3.75f, PL_INK);
        pl_arrow(c, x, low + 5.0f, 1.0f, 2.7f, s->accent);
        a->down.r = (EidosUiRect){ (int)x - 14, (int)ceilf(low) + 1, 28, 9 };
    }
    a->panel.r.x = (int)(right - wide) - 18;
    a->panel.r.y = (int)(foot - all);
    a->panel.r.w = in->w - a->panel.r.x;
    a->panel.r.h = (int)all + 1;
}

void pl_field_talk(EidosUiCtx *c, const PlTalkShape *shape, UiFieldTalk *m)
{
    static PlChoice choice;
    const PlSet *s = pl_set(m->in.look);
    const float foot = (float)(m->in.h - pl_foot_h(&m->in));
    float y = foot;
    int i;

    for (i = m->n - 1; i >= 0; i--) {                   /* the newest stands at the foot, the older ones above it */
        y -= said_h(&m->said[i]) + SAY_GAP;
        draw_said(c, shape, s, &m->in, &m->said[i], y);
        y -= m->said[i].kind == UI_SAID_PERSON && m->said[i].who_x != UI_NO_VALUE ? 12.0f : 0.0f;
    }
    m->top = (int)y;
    if (m->purse != UI_NO_VALUE) {
        draw_purse(c, shape, s, m);
    } else if (m->money != NULL) {
        draw_money(c, shape, s, m);
    }
    pl_answers(c, shape, &m->in, &m->ask, &choice, (float)m->bar + 16.0f, foot - 9.0f, m->money != NULL ? 150.0f : 142.5f,
               m->money != NULL ? SHOP : pl_entry_rgb(UI_ENTRY_BAG));
    pl_hints(c, &m->in, &m->hints, 0);
}

void pl_field_list(EidosUiCtx *c, const PlTalkShape *shape, UiFieldList *m)
{
    static PlChoice choice;
    const float foot = (float)(m->in.h - pl_foot_h(&m->in));

    pl_answers(c, shape, &m->in, &m->list, &choice, (float)m->bar + 16.0f, foot - 9.0f, 172.5f, pl_entry_rgb(UI_ENTRY_DEX));
    pl_hints(c, &m->in, &m->hints, 0);
}

#define ASK_LINES 6
#define ASK_X 25.0f             /* where the letters of the game's windows begin */
#define ASK_BAR 6.0f            /* how far the work is, and the air over it */

/* How far the work is: a dark groove, filled from the left. */
static void draw_done(EidosUiCtx *c, const PlSet *s, float x0, float x1, float y, int done, int of)
{
    const float to = x0 + (x1 - x0) * (float)(done < of ? done : of) / (float)of;

    pl_box(c, x0, y, x1, y + ASK_BAR, s->none, 255);
    if (to > x0) {
        pl_box(c, x0, y, to, y + ASK_BAR, s->edge, 255);
    }
}

void pl_ask(EidosUiCtx *c, const PlTalkShape *shape, UiAsk *m)
{
    static PlChoice choice;
    const PlSet *s = pl_set(m->in.look);
    const float foot = (float)(m->in.h - pl_foot_h(&m->in)), left = (float)m->in.safe_l, right = (float)(m->in.w - m->in.safe_r);
    const float answers = fmaxf(142.5f, fx_text_w(c, m->ask.longest, UI_FONT_LARGE, 4) + 24.0f + ROW_END) + 40.0f;
    const int beside = m->ask.n == 0 || right - left >= SAY_W + answers;       /* the answers stand beside the words, or over them */
    const float w = left + fminf(SAY_W, right - left - 15.0f), more = m->of > 0 ? ASK_BAR + 7.5f : 0.0f;
    const s32 shadow = pl_row_shadow(s, 0);
    char line[ASK_LINES][PL_LINE];
    const int n = pl_lines(c, m->words, w - left - ASK_X - shape->more_x - 6.0f, 4, ASK_LINES, line);
    const float h = SAY_H + (n > 2 ? (float)(n - 2) * SAY_LINE : 0.0f) + (n > 1 ? more : 0.0f), y = foot - h - SAY_GAP;
    int i;

    shape->bar(c, s, w, y, h, s->edge);
    for (i = 0; i < n; i++) {
        pl_text(c, left + ASK_X, y + 15.0f + (float)i * SAY_LINE, line[i], s->ink, shadow, 4);
    }
    if (m->of > 0) {
        draw_done(c, s, left + ASK_X, w - shape->more_x - 12.0f, y + h - ASK_BAR - 7.5f, m->done, m->of);
    }
    pl_answers(c, shape, &m->in, &m->ask, &choice, 16.0f, (beside ? foot : y) - 9.0f, 142.5f, pl_entry_rgb(UI_ENTRY_BAG));
    pl_hints(c, &m->in, &m->hints, 0);
}

#define OVER_H 52.5f            /* the bar on a page, with up to two lines  */
#define OVER_LINE 18.75f

void pl_say_over(EidosUiCtx *c, const PlTalkShape *shape, const UiPageIn *in, UiSay *m, float least, u32 rgb)
{
    static PlChoice choice;
    const PlSet *s = pl_set(in->look);
    const float foot = (float)(in->h - pl_foot_h(in)), left = (float)in->safe_l + 16.5f, w = (float)in->w;
    float y = foot;
    PlWords words;
    FxPart part;

    pl_words(c, &m->said, m->words, w - (float)in->safe_r - 27.0f - left, &words);
    if (words.n > 0) {
        y -= fmaxf(least, OVER_H + (words.n > 2 ? (float)(words.n - 2) * OVER_LINE : 0.0f));
        if (pl_part(c, &part, "plasma said", 0, fx_key(0, &y, sizeof y), 0.0f, y, w, foot)) {
            const FxPoint body[4] = { { 0.0f, y + 3.6f }, { w, y + 3.6f }, { w, foot }, { 0.0f, foot } };

            pl_box(c, 0.0f, y - 1.05f, w, foot, PL_INK, 255);
            pl_box(c, 0.0f, y, w, y + 2.55f, s->accent, 255);
            pl_shade(c, body, 4, s->row_top, s->row_low);
            pl_dots(c, body, 4, s->row_dot, 255, 3.0f, 0.75f);
            fx_part_end(c, &part);
        }
        pl_words_draw(c, s, &words, left, (y + 2.55f + foot) / 2.0f - (float)(words.n - 1) * OVER_LINE / 2.0f - 15.9f);
        if (words.said != NULL && words.said->more) {
            pl_arrow(c, w - (float)in->safe_r - 9.0f, foot - 9.0f, 1.0f, 3.75f, s->accent);
        }
    }
    m->top = words.n > 0 ? (int)y : in->h;
    pl_answers(c, shape, in, &m->ask, &choice, PL_TOP + 16.0f, y - 9.0f, 142.5f, rgb);
}
