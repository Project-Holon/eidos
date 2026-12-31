/*
 * games/bw2/themes/achroma/talk.c -- what is said in the field, the answers
 * on it, and the registered items under their button.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"

#define TALE_H 14.0f            /* the pointer to the speaker */
#define MONEY_GAP 8

/* The strip's edge rises to a point under whoever speaks. */
static void draw_tale(EidosUiCtx *c, float x, float y, int light)
{
    const float h = TALE_H;
    const u32 in = light ? 0xF0F0E8u : 0x181818u;
    const FxPoint out[3] = { { x - 4.0f, y - h - 10.0f }, { x + 30.0f, y + 1.0f }, { x - 12.0f, y + 1.0f } };
    const FxPoint line[3] = { { x - 3.0f, y - h - 6.0f }, { x + 26.0f, y + 1.0f }, { x - 10.0f, y + 1.0f } };
    const FxPoint hole[3] = { { x - 1.0f, y - h }, { x + 21.0f, y + 4.0f }, { x - 7.0f, y + 4.0f } };

    ac_shape(c, out, 3, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(c, line, 3, AC_WHITE, AC_WHITE, 255, 0);
    ac_shape(c, hole, 3, in, in, 255, 0);
}

/* end: where the answers begin, or the canvas's edge.  Whoever stands behind them gets no pointer. */
static void draw_said(EidosUiCtx *c, const UiPageIn *in, const UiSaid *t, float top, int end)
{
    const int light = in->look == AC_LOOK_WHITE2;
    const u32 ink = light ? AC_INK : AC_WHITE, shadow = light ? 0xB8B8B0u : AC_BLACK;
    int i;

    ac_say_strip(c, in, top);
    if (t->kind == UI_SAID_PERSON && t->who_x != UI_NO_VALUE) {
        const int x = t->who_x < 16 ? 16 : t->who_x > in->w - 36 ? in->w - 36 : t->who_x;

        if (x + 30 <= end) {
            draw_tale(c, (float)x, top, light);
        }
    }
    for (i = 0; i < t->lines; i++) {
        fx_said(c, t->text, i, (float)(in->safe_l + 16), top + 9.0f + (float)(i * AC_SAY_LINE), ink, light ? 0xB03010u : 0xF8D840u, shadow, 4, NULL);
    }
    if (t->more) {
        const float x = (float)(in->w - in->safe_r - 22), y = top + 38.0f + (float)(t->lines > 2 ? (t->lines - 2) * AC_SAY_LINE : 0);
        const FxPoint p[3] = { { x, y }, { x + 12.0f, y }, { x + 6.0f, y + 7.0f } };

        ac_shape(c, p, 3, ink, ink, 255, 0);
    }
}

/* The money: a black tag on the canvas's left edge, under the bar. */
static void draw_money(EidosUiCtx *c, const UiPageIn *in, const void *money, float y)
{
    const int light = in->look == AC_LOOK_WHITE2;
    float w = 0.0f, h = 0.0f, end;

    if (!fx_letters(NULL, money, -1, 0.0f, 0.0f, 0, 0, 3, &w, &h)) {
        return;
    }
    end = (float)in->safe_l + w + 34.0f;
    h += 14.0f;
    ac_tag(c, y, h, end, light);
    fx_letters(c, money, -1, (float)(in->safe_l + 14), y + 7.0f, light ? AC_INK : AC_WHITE, light ? 0xB8B8B0u : AC_BLACK, 3, NULL, NULL);
}

void ac_field_talk(EidosUiCtx *c, UiFieldTalk *m)
{
    float top[UI_SAID_MAX], y;
    int i;

    /* the newest stands on the foot bar, the older ones on top of it */
    y = m->n > 0 ? ac_say_top(&m->in, m->said[m->n - 1].lines) : (float)(m->in.h - AC_FOOT_H(m->in.large_bars));
    for (i = m->n - 1; i >= 0; i--) {
        top[i] = i == m->n - 1 ? y : top[i + 1] - 14.0f - (float)(AC_SAY_LINE * m->said[i].lines);
    }
    for (i = 0; i < m->n - 1; i++) {
        draw_said(c, &m->in, &m->said[i], top[i], m->in.w);
    }
    ac_answers(c, &m->in, &m->ask, y, m->money != NULL ? AC_SHOP(m->in.look) : AC_ACCENT(m->in.look));
    if (m->n > 0) {
        draw_said(c, &m->in, &m->said[m->n - 1], y, m->ask.n > 0 ? m->ask.panel.r.x : m->in.w);
    }
    if (m->money != NULL) {
        draw_money(c, &m->in, m->money, (float)(m->bar + MONEY_GAP));
    }
    m->top = (int)(m->n > 0 ? top[0] : y);
    ac_hints(c, &m->in, &m->hints, 0, m->in.look == AC_LOOK_WHITE2);
}

/* ---- the registered items ---- */

#define ITEM_H 27
#define ITEM_STEP 30

/* A light card on the paper; the chosen one is dark with a coloured tooth.  a, b: its ends on the row under it. */
static void item_card(EidosUiCtx *c, float a, float b, float y, float h, int chosen, u32 rgb)
{
    const float d = h * AC_LEAN;
    const FxPoint all[4] = { { a + d, y }, { b + d, y }, { b, y + h }, { a, y + h } };

    if (chosen) {
        const FxPoint shade[4] = { { a + d + 3.0f, y + 3.0f }, { b + d + 3.0f, y + 3.0f }, { b + 3.0f, y + h + 3.0f }, { a + 3.0f, y + h + 3.0f } };
        const FxPoint face[4] = { { a + d + 1.0f, y + 1.5f }, { b + d - 1.6f, y + 1.5f }, { b - 1.0f, y + h - 1.5f }, { a + 1.8f, y + h - 1.5f } };
        const FxPoint tooth[4] = { { a + d + 1.0f, y + 1.5f }, { a + d + 10.0f, y + 1.5f }, { a + 10.6f, y + h - 1.5f }, { a + 1.8f, y + h - 1.5f } };

        ac_shape(c, shade, 4, 0x101018u, 0x101018u, 77, 0);
        ac_shape(c, all, 4, AC_BLACK, AC_BLACK, 255, 0);
        ac_shape(c, face, 4, 0x404040u, 0x202020u, 255, 0);
        ac_shape(c, tooth, 4, ac_mix(rgb, 0xFFFFFFu, 0.2f), ac_mix(rgb, 0u, 0.25f), 255, 0);
    } else {
        const FxPoint face[4] = { { a + d + 1.0f, y + 1.2f }, { b + d - 1.4f, y + 1.2f }, { b - 1.0f, y + h - 1.2f }, { a + 1.4f, y + h - 1.2f } };

        ac_shape(c, all, 4, 0x707068u, 0x707068u, 255, 0);
        ac_shape(c, face, 4, 0xFCFCF8u, 0xECECE4u, 255, 0);
    }
}

/* The sheet that hangs from the bar, `in` dots smaller all round. */
static void hanging_sheet(EidosUiCtx *c, float x, float y, float w, float h, float in, u32 top, u32 low, int carbon)
{
    const float d = (h - in) * AC_LEAN;
    const FxPoint p[4] = { { x + in, y }, { x + w - in, y }, { x + w - in - d, y + h - in }, { x + in - d, y + h - in } };

    ac_shape(c, p, 4, top, low, 255, carbon);
}

void ac_field_list(EidosUiCtx *c, UiFieldList *m)
{
    const u32 gold = 0xF8C028u;
    UiAnswers *a = &m->list;
    const float y = (float)(m->bar > 0 ? m->bar : AC_BAR_H(m->in.large_bars));
    const float x = (float)m->from.r.x - 27.0f;
    const float h = (float)(a->n * ITEM_STEP + 30), words = fx_text_w(c, a->longest, UI_FONT_LARGE, 4) + 70.0f, w = words < 170.0f ? 170.0f : words;
    const float d = h * AC_LEAN;
    const FxPoint shade[4] = { { x + 5.0f, y + 4.0f }, { x + w + 5.0f, y + 4.0f }, { x + w - d + 5.0f, y + h + 4.0f }, { x - d + 5.0f, y + h + 4.0f } };
    int i;

    ac_shape(c, shade, 4, 0x101018u, 0x101018u, 89, 0);
    hanging_sheet(c, x, y, w, h, 0.0f, AC_BLACK, AC_BLACK, 0);
    hanging_sheet(c, x, y, w, h, 1.2f, gold, gold, 0);
    hanging_sheet(c, x, y, w, h, 3.0f, AC_BLACK, AC_BLACK, 0);
    hanging_sheet(c, x, y, w, h, 4.0f, 0xF0F0E8u, 0xD8D8D0u, 1);
    fx_text(c, floorf(x + 14.0f), y + 7.0f, m->title, 0x606058u, 0xB8B8B0, UI_FONT_LARGE, 3);
    if (a->total > a->n) {
        char t[24];

        snprintf(t, sizeof t, "%d/%d", a->first + (a->cur >= 0 ? a->cur : 0) + 1, a->total);
        fx_text(c, floorf(x + w - 20.0f - (float)ui_text_w(t, UI_FONT_LARGE)), y + 7.0f, t, 0x606058u, 0xB8B8B0, UI_FONT_LARGE, 3);
    }
    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur;
        const float yy = y + 24.0f + (float)(i * ITEM_STEP), lean = (float)ITEM_H * AC_LEAN;
        const float l = x - (yy + (float)ITEM_H - y) * AC_LEAN + 9.0f, r = x + w - (yy - y) * AC_LEAN - 10.0f - lean;

        item_card(c, l, r, yy, (float)ITEM_H, chosen, gold);
        if (chosen) {
            ac_text(c, l + lean / 2.0f + 44.0f, yy + 5.0f, a->label[i], AC_WHITE, 0, UI_FONT_LARGE, 4);
        } else {
            ac_ink(c, &ac_paper, l + lean / 2.0f + 44.0f, yy + 5.0f, a->label[i], UI_FONT_LARGE, 4);
        }
        if (a->icon[i] != NULL) {
            fx_image(c, ac_floor(c, l + lean / 2.0f + 12.0f), yy - 1.0f, a->icon[i], 3, 255, 0, 0);
        }
        a->spot[i].r.x = (int)(l + lean);
        a->spot[i].r.y = (int)yy;
        a->spot[i].r.w = (int)(r - l);
        a->spot[i].r.h = ITEM_H;
        a->spot[i].lean_l = a->spot[i].lean_r = AC_LEAN;
        a->spot[i].turn = 0;
    }
    memset(&a->up, 0, sizeof a->up);
    memset(&a->down, 0, sizeof a->down);
    a->panel.r.x = (int)x;
    a->panel.r.y = (int)y;
    a->panel.r.w = (int)w;
    a->panel.r.h = (int)h;
    a->panel.lean_l = a->panel.lean_r = AC_LEAN;
    a->panel.turn = 0;
    ac_hints(c, &m->in, &m->hints, 0, m->in.look == AC_LOOK_WHITE2);
}

/* ---- what is said over a page ---- */

void ac_say(EidosUiCtx *c, const UiPageIn *in, UiSay *m, u32 rgb)
{
    const int light = in->look == AC_LOOK_WHITE2;
    const int own = m->said.text == NULL && m->words[0] != '\0', said = own || m->said.text != NULL;
    const float wide = (float)(in->w - in->safe_l - in->safe_r - 40);
    int lines = m->said.lines;
    float top;

    if (own) {
        lines = ui_wrap(m->words, (int)(wide / fx_dot(c, 4)), UI_FONT_LARGE, NULL, NULL);
        lines = lines > 4 ? 4 : lines;
    }
    top = said ? ac_say_top(in, lines) : (float)(in->h - AC_FOOT_H(in->large_bars) - 4);
    if (m->ask.n > 0) {
        ui_fill(c, 0, 0, in->w, in->h, UI_RAW(0x000000u), 110);
        ac_answers(c, in, &m->ask, top, rgb);
    }
    if (own) {
        ac_say_strip(c, in, top);
        ac_text_wrapped(c, (float)(in->safe_l + 16), top + 9.0f, wide, AC_SAY_LINE, 4, m->words, AC_WHITE, light, 4);
    } else if (said) {
        draw_said(c, in, &m->said, top, m->ask.n > 0 ? m->ask.panel.r.x : in->w);
    }
    m->top = said ? (int)top : in->h;
}

/* ---- eidos' own questions ---- */

#define ASK_LINES 6
#define ASK_BAR 6.0f
#define ASK_X 26                /* where the letters of the game's windows begin */

/* How far the work is: one leaning strip, filled from the left. */
static void draw_done(EidosUiCtx *c, float x0, float x1, float y, int done, int of, int light)
{
    const float d = ASK_BAR * AC_LEAN, to = x0 + (x1 - x0) * (float)(done < of ? done : of) / (float)of;
    const FxPoint all[4] = { { x0 + d, y }, { x1 + d, y }, { x1, y + ASK_BAR }, { x0, y + ASK_BAR } };
    const FxPoint part[4] = { { x0 + d, y }, { to + d, y }, { to, y + ASK_BAR }, { x0, y + ASK_BAR } };
    const u32 rgb = AC_ACCENT(light ? AC_LOOK_WHITE2 : AC_LOOK_BLACK2);

    ac_shape(c, all, 4, 0x808088u, 0x686870u, 255, 0);
    if (to > x0) {
        ac_shape(c, part, 4, rgb, ac_mix(rgb, 0u, 0.3f), 255, 0);
    }
}

void ac_ask(EidosUiCtx *c, UiAsk *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, bar = m->of > 0;
    const float wide = (float)(m->in.w - m->in.safe_l - m->in.safe_r - ASK_X - 16);
    int lines = ui_wrap(m->words, (int)(wide / fx_dot(c, 4)), UI_FONT_LARGE, NULL, NULL);
    float top;

    lines = lines > ASK_LINES ? ASK_LINES : lines;
    top = ac_say_top(&m->in, lines + (bar && lines > 1));
    ac_answers(c, &m->in, &m->ask, top, AC_ACCENT(m->in.look));
    ac_say_strip(c, &m->in, top);
    ac_text_wrapped(c, (float)(m->in.safe_l + ASK_X), top + 9.0f, wide, AC_SAY_LINE, ASK_LINES, m->words, AC_WHITE, light, 4);
    if (bar) {
        const float foot = (float)(m->in.h - AC_FOOT_H(m->in.large_bars));

        draw_done(c, (float)(m->in.safe_l + ASK_X), (float)(m->in.w - m->in.safe_r - 20), foot - 14.0f, m->done, m->of, light);
    }
    ac_hints(c, &m->in, &m->hints, 0, light);
}
