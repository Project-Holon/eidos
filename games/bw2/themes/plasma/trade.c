/*
 * games/bw2/themes/plasma/trade.c -- a trade between two players: what both
 * offer stands on the field at the left, the player's over the partner's;
 * the box to choose from, or the Pokemon that is looked at, is at the right
 * of the page's line.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aside.h"

#define TRADE 0x18A0A8u

static UiSpot box_spot(float x, float y, float w, float h)
{
    UiSpot s = pl_aside_nowhere;

    s.r = (EidosUiRect){ (int)x, (int)y, (int)ceilf(w), (int)ceilf(h) };
    return s;
}

static void draw_offer(const PlAside *p, UiTradeOffer *o, float x, float y, float w, float h, int lit)
{
    const float foot = y + h - 25.0f, mid = x + w / 2.0f;
    char t[16];

    o->mon.spot = box_spot(x, y, w, h);
    if (lit) {
        pl_box(p->c, x + 2.0f, y, x + w - 2.0f, y + h - 1.0f, p->s->accent, 170);
    }
    if (!o->there) {
        pl_lean(p->c, mid - 13.0f, mid + 16.0f, foot - 6.0f, mid - 16.0f, mid + 13.0f, foot, PL_INK, 90);
        return;
    }
    if (o->front != NULL) {
        pl_figure(p->c, o->front, mid, foot, fminf(h - 28.0f, w + 10.0f));
    } else if (o->mon.icon != NULL) {
        fx_image(p->c, mid - 16.0f, foot - 32.0f, (p->in->frame / 8u) % 2u != 0u && o->mon.icon2 != NULL ? o->mon.icon2 : o->mon.icon, 3, 255, 0, 0);
    }
    {
        const int size = pl_text_fit(p->c, o->mon.name, w - 6.0f, 3);

        pl_text_lined(p->c, mid - fx_text_w(p->c, o->mon.name, UI_FONT_LARGE, size) / 2.0f, foot, o->mon.name, PL_PAPER, size);
    }
    if (!o->mon.egg) {
        snprintf(t, sizeof t, "Lv.%d", o->mon.level);
        pl_text_lined(p->c, mid - fx_text_w(p->c, t, UI_FONT_LARGE, 3) / 2.0f, foot + 12.0f, t, PL_STEEL, 3);
    }
}

static void draw_side(const PlAside *p, UiTradePage *m, int s, float y, float h)
{
    UiTradeSide *q = &m->side[s];
    const float left = (float)p->in->safe_l + 10.0f;
    float least, most, end, w, name;
    int i, size;

    pl_off_ends(&p->line, y, y + h, &least, &most);
    end = (p->upright ? (float)p->in->w : p->x + least) - 8.0f;
    w = (end - left) / 3.0f;
    name = fx_text_w(p->c, q->who, UI_FONT_LARGE, 3);
    size = pl_text_fit(p->c, q->label, end - left - name - 80.0f, 3);
    pl_text_lined(p->c, left, y, q->label, PL_PAPER, size);
    pl_text_lined(p->c, end - name, y, q->who, PL_PAPER, 3);
    if (q->state.text != NULL) {
        (void)fx_said(p->c, q->state.text, 0, left + fx_text_w(p->c, q->label, UI_FONT_LARGE, size) + 14.0f, y, PL_PAPER, PL_PAPER, PL_INK, 3, NULL);
    }
    for (i = 0; i < UI_TRADE_OFFERS; i++) {
        draw_offer(p, &q->offer[i], left + w * (float)i, y + 15.0f, w, h - 17.0f, m->cur_offer == s * 3 + i || (m->step == UI_TRADE_DEAL && m->deal[s] == i));
    }
    if (q->feeling >= 0 && q->feeling < UI_TRADE_FEELINGS && m->feeling[q->feeling] != NULL) {
        fx_image(p->c, end - 30.0f, y + 14.0f, m->feeling[q->feeling], 4, 255, 0, 0);
    }
}

static void draw_box(const PlAside *p, UiTradePage *m, float low)
{
    const int across = m->n > 6 ? 6 : 3, rows = (m->n + across - 1) / across;
    const float head_h = 24.0f, mid = p->top + head_h / 2.0f, x = pl_aside_words_at(p, mid), top = p->top + head_h, h = (low - top) / (float)rows;
    const int size = pl_text_fit(p->c, m->box_name, p->right - x - 60.0f, 4);
    int i;

    m->across = across;
    (void)pl_aside_row(p, p->x, 0.0f, p->top, top, 0, 0, TRADE);
    pl_text(p->c, (x + p->right - fx_text_w(p->c, m->box_name, UI_FONT_LARGE, size)) / 2.0f, mid, m->box_name, p->s->ink, pl_row_shadow(p->s, 0), size);
    {
        const FxPoint less[3] = { { x, mid }, { x + 7.0f, mid - 5.0f }, { x + 7.0f, mid + 5.0f } };
        const FxPoint more[3] = { { p->right, mid }, { p->right - 7.0f, mid + 5.0f }, { p->right - 7.0f, mid - 5.0f } };

        pl_fill(p->c, less, 3, p->s->accent, 255);
        pl_fill(p->c, more, 3, p->s->accent, 255);
    }
    m->box_back = box_spot(x - 8.0f, p->top, 34.0f, head_h);
    m->box_on = box_spot(p->right - 26.0f, p->top, 34.0f, head_h);
    for (i = 0; i < m->n; i++) {
        UiTradeCell *q = &m->cell[i];
        const float at = top + h * (float)(i / across), row_mid = at + h / 2.0f, off = pl_off(&p->line, row_mid), from = p->upright ? -off : p->x;
        const float w = ((float)p->in->w - from - off) / (float)across, x0 = from + w * (float)(i % across);
        const int chosen = i == m->cur && m->feeling_cur < 0;

        q->mon.spot = pl_aside_row(p, i % across == 0 ? p->x : x0, i % across == across - 1 ? 0.0f : x0 + w, at, at + h, chosen, !q->there, TRADE);
        if (q->there && q->mon.icon != NULL) {
            const UiImage *im = chosen && (m->cur_age / 8u) % 2u != 0u && q->mon.icon2 != NULL ? q->mon.icon2 : q->mon.icon;

            fx_image(p->c, floorf(x0 + off + (w - 32.0f) / 2.0f), floorf(row_mid - 18.0f), im, 3, q->offered ? 110 : 255, 0, 0);
        }
        if (q->offered) {
            pl_tick(p->c, x0 + off + w - 12.0f, at + 11.0f, GREEN);
        }
    }
}

static void draw_feelings(const PlAside *p, UiTradePage *m, float y)
{
    const float mid = (y + p->foot) / 2.0f, off = pl_off(&p->line, mid), w = 38.0f, first = p->right - w * (float)UI_TRADE_FEELINGS + 6.0f, x = pl_aside_words_at(p, mid);
    int i;

    (void)pl_aside_row(p, p->x, first - off, y, p->foot, 0, 1, TRADE);
    pl_aside_words(p, x, mid, fx_text_w(p->c, m->feeling_label, UI_FONT_LARGE, 3) < first - x - 6.0f ? m->feeling_label : m->feeling_short, 0, 1, first - x - 4.0f, 3);
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        const float x0 = first + w * (float)i - off;

        m->feeling_spot[i] = pl_aside_row(p, x0, i == UI_TRADE_FEELINGS - 1 ? 0.0f : x0 + w, y, p->foot, i == m->feeling_cur, m->feeling_off, TRADE);
        if (m->feeling[i] != NULL) {
            fx_image(p->c, floorf(first + w * (float)i + 7.0f), floorf(mid - 12.0f), m->feeling[i], 3, m->feeling_off ? 120 : 255, 0, 0);
        }
    }
}

/* ---- the Pokemon that is looked at ---- */

static void draw_look(const PlAside *p, const UiTradeLook *k)
{
    const s32 shadow = pl_row_shadow(p->s, 0);
    float y = p->top + 16.0f;
    char t[96];
    int i;

    if (!k->there) {
        return;
    }
    pl_aside_words(p, pl_aside_words_at(p, y), y, k->mon.name, 0, 0, p->right - pl_aside_words_at(p, y) - 60.0f, 5);
    if (!k->mon.egg) {
        snprintf(t, sizeof t, "Lv.%d", k->mon.level);
        pl_text_right(p->c, p->right, y, t, p->s->ink, shadow, 4);
    }
    y += 22.0f;
    if (k->mon.egg) {
        return;
    }
    pl_type(p->c, pl_aside_words_at(p, y), y - 8.0f, k->type1);
    if (k->type2 != UI_NO_VALUE) {
        pl_type(p->c, pl_aside_words_at(p, y) + 38.0f, y - 8.0f, k->type2);
    }
    pl_text_right(p->c, p->right, y, k->nature, p->s->dim, shadow, 3);
    y += 17.0f;
    for (i = 0; i < 3; i++) {
        const char *const line[3] = { k->ability, k->item, k->ot };

        pl_aside_words(p, pl_aside_words_at(p, y), y, line[i], 0, i == 1, p->right - pl_aside_words_at(p, y), 3);
        y += 14.0f;
    }
    y += 3.0f;
    for (i = 0; i < UI_TRADE_STATS; i++) {
        const float left = pl_aside_words_at(p, y), half = (p->right - left) / 2.0f, at = left + (i % 2 != 0 ? half + 8.0f : 0.0f);

        snprintf(t, sizeof t, k->stat[i] == UI_NO_VALUE ? "---" : "%d", k->stat[i]);
        pl_text(p->c, at, y, k->stat_name[i], p->s->dim, shadow, 3);
        pl_text_right(p->c, i % 2 != 0 ? p->right : left + half - 6.0f, y, t, p->s->ink, shadow, 3);
        y += i % 2 != 0 ? 14.0f : 0.0f;
    }
    y += 5.0f;
    for (i = 0; i < 4 && y < p->foot - 8.0f; i++) {
        const UiPageMove *v = &k->move[i];

        if (v->there) {
            const float x = pl_aside_words_at(p, y);

            pl_box(p->c, x, y - 5.0f, x + 5.0f, y + 5.0f, pl_type_colours(v->type)->field, 255);
            pl_text(p->c, x + 10.0f, y, v->name, p->s->ink, shadow, 3);
            y += 15.0f;
        }
    }
}

/* ---- the page ---- */

void pl_trade(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiTradePage *m)
{
    PlAside p = pl_aside_at(c, leans, &m->in, 0.54f);
    const PlType t = pl_field_type(TRADE);
    const float say = 56.0f, foot = p.upright ? p.top : p.foot - say, half = (foot - PL_TOP - 6.0f) / 2.0f;
    int i;

    m->box_back = m->box_on = m->row_up = m->row_down = pl_aside_nowhere;
    m->across = 0;
    m->offers_across = 3;
    for (i = 0; i < UI_TRADE_CELLS; i++) {
        m->cell[i].mon.spot = pl_aside_nowhere;
    }
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        m->feeling_spot[i] = pl_aside_nowhere;
    }
    p.foot -= p.upright ? 0.0f : say;           /* (what is said lies across the page's foot) */
    pl_field(c, &m->in, &t, foot - 4.0f, (float)m->in.w);     /* (a question alone leaves the foot beside the page open) */
    draw_side(&p, m, 0, PL_TOP + 5.0f, half);
    draw_side(&p, m, 1, PL_TOP + 5.0f + half, half);
    pl_aside_rest(&p, p.top);
    if (m->step == UI_TRADE_OFFER) {
        draw_box(&p, m, p.foot - 30.0f);
        draw_feelings(&p, m, p.foot - 30.0f);
    } else if (m->step != UI_TRADE_DEAL) {
        draw_look(&p, &m->look);
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.said.text != NULL || m->say.words[0] != '\0' || m->say.ask.n > 0) {
        pl_say_over(c, shape, &m->in, &m->say, say, TRADE);
        pl_hints(c, &m->in, &m->hints, p.s->accent);
    }
}
