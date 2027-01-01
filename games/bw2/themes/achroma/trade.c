/*
 * games/bw2/themes/achroma/trade.c -- a trade between two players: what both
 * offer stands on the black, the player's over the partner's; the box to
 * choose from, or the Pokemon that is looked at, lies on the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aside.h"

#define TRADE 0x30B8C0u
#define SHARE 0.50f

static void at_spot(UiSpot *s, float x, float y, float w, float h)
{
    *s = ac_aside_nowhere;
    s->r = (EidosUiRect){ (int)x, (int)y, (int)ceilf(w), (int)ceilf(h) };
}

/* One offer: the Pokemon with its name and level, or an empty place. */
static void draw_offer(const AcAside *p, UiTradeOffer *o, float x, float y, float w, float h, int lit)
{
    const float foot = y + h - 24.0f, mid = x + w / 2.0f;
    char t[16];

    at_spot(&o->mon.spot, x, y, w, h);
    if (lit) {
        ac_slab(p->c, x + 2.0f, y, w - 6.0f - h * AC_LEAN * 0.3f, h - 2.0f, AC_ACCENT(p->in->look));
    }
    if (!o->there) {
        ac_slab(p->c, mid - 16.0f, foot - 6.0f, 28.0f, 5.0f, p->light ? 0xA8B0A8u : 0x404848u);
        return;
    }
    if (o->front != NULL) {
        int thirds = 4;

        while (thirds > 2 && 96.0f * fx_dot(p->c, thirds) > w + 14.0f) {
            thirds--;
        }
        ac_stand(p->c, o->front, mid, foot, thirds, 0);
    } else if (o->mon.icon != NULL) {
        fx_image(p->c, mid - 16.0f, foot - 32.0f, (p->in->frame / 8u) % 2u != 0u && o->mon.icon2 != NULL ? o->mon.icon2 : o->mon.icon, 3, 255, 0, 0);
    }
    {
        const int thirds = ac_size_for(p->c, o->mon.name, w - 6.0f, 3);

        ac_text(p->c, mid - fx_text_w(p->c, o->mon.name, UI_FONT_LARGE, thirds) / 2.0f, foot, o->mon.name, AC_WHITE, p->light && !lit, UI_FONT_LARGE, thirds);
    }
    if (!o->mon.egg) {
        snprintf(t, sizeof t, "Lv.%d", o->mon.level);
        ac_text(p->c, mid - fx_text_w(p->c, t, UI_FONT_LARGE, 3) / 2.0f, foot + 11.0f, t, 0xB0B8C0u, p->light && !lit, UI_FONT_LARGE, 3);
    }
}

static void draw_side(const AcAside *p, UiTradePage *m, int s, float y, float h)
{
    UiTradeSide *q = &m->side[s];
    const float left = (float)p->in->safe_l + 10.0f, end = (p->upright ? (float)p->in->w : ac_edge(&p->s, y + h)) - 6.0f, w = (end - left) / 3.0f;
    const float name = fx_text_w(p->c, q->who, UI_FONT_LARGE, 3);
    const int size = ac_size_for(p->c, q->label, end - left - name - 80.0f, 3);
    int i;

    ac_text(p->c, left, y, q->label, TRADE, p->light, UI_FONT_LARGE, size);
    ac_text(p->c, end - name, y, q->who, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    if (q->state.text != NULL) {
        (void)fx_said(p->c, q->state.text, 0, left + fx_text_w(p->c, q->label, UI_FONT_LARGE, size) + 14.0f, y, 0xB0B8C0u, TRADE, 0x101010u, 3, NULL);
    }
    if (q->feeling >= 0 && q->feeling < UI_TRADE_FEELINGS && m->feeling[q->feeling] != NULL) {
        fx_image(p->c, end + 18.0f, y + 14.0f, m->feeling[q->feeling], 4, 255, 0, 0);
    }
    for (i = 0; i < UI_TRADE_OFFERS; i++) {
        draw_offer(p, &q->offer[i], left + w * (float)i, y + 15.0f, w, h - 17.0f, m->cur_offer == s * 3 + i || (m->step == UI_TRADE_DEAL && m->deal[s] == i));
    }
}

/* ---- the box ---- */

static void draw_box(const AcAside *p, UiTradePage *m)
{
    const float y = p->first, low = p->top - 34.0f, x0 = ac_aside_left_of(p, low) + 16.0f, right = p->right;
    const int across = m->n > 6 ? 6 : 3, rows = (m->n + across - 1) / across;
    const float top = y + 26.0f, h = fminf((low - top) / (float)rows, m->n > 6 ? 40.0f : 64.0f);
    int i;

    m->across = across;
    {
        const float bar = ac_aside_left_of(p, y + 10.0f) + 14.0f, mid = (bar + right) / 2.0f;
        const int thirds = ac_size_for(p->c, m->box_name, right - bar - 70.0f, 4);

        ac_slab(p->c, bar, y, right - bar - 8.0f, 20.0f, AC_BLACK);
        ac_text(p->c, mid - fx_text_w(p->c, m->box_name, UI_FONT_LARGE, thirds) / 2.0f, y + 1.0f, m->box_name, AC_WHITE, 0, UI_FONT_LARGE, thirds);
        ac_arrow(p->c, bar + 22.0f, y + 10.0f, 5.0f, 2, TRADE);
        ac_arrow(p->c, right - 16.0f, y + 10.0f, 5.0f, 3, TRADE);
        at_spot(&m->box_back, bar, y, 40.0f, 20.0f);
        at_spot(&m->box_on, right - 40.0f, y, 40.0f, 20.0f);
    }
    for (i = 0; i < m->n; i++) {
        UiTradeCell *q = &m->cell[i];
        const float at = top + h * (float)(i / across), lean = (low - at - h) * AC_LEAN * (p->upright ? 0.0f : 1.0f);
        const float w = (right - x0 - (low - top) * AC_LEAN * (p->upright ? 0.0f : 1.0f)) / (float)across, x = x0 + lean + w * (float)(i % across);
        const int chosen = i == m->cur && m->feeling_cur < 0;

        at_spot(&q->mon.spot, x, at, w, h);
        ac_slab(p->c, x + 1.0f, at + 1.0f, w - 4.0f, h - 3.0f, chosen ? AC_ACCENT(p->in->look) : p->light ? 0xC8C8C0u : 0xD0D0C8u);
        if (q->there && q->mon.icon != NULL) {
            const UiImage *im = chosen && (m->cur_age / 8u) % 2u != 0u && q->mon.icon2 != NULL ? q->mon.icon2 : q->mon.icon;

            fx_image(p->c, floorf(x + (w - 32.0f) / 2.0f + h * AC_LEAN * 0.4f), floorf(at + (h - 32.0f) / 2.0f - 2.0f), im, 3, q->offered ? 110 : 255, 0, 0);
        }
        if (q->offered) {
            ac_slab(p->c, x + w - 16.0f, at + 4.0f, 8.0f, 8.0f, HERE_RGB);
        }
    }
}

static void draw_feelings(const AcAside *p, UiTradePage *m)
{
    const float y = p->top - 32.0f, left = ac_aside_left_of(p, y + 14.0f) + 14.0f, w = 36.0f;
    const float from = p->right - w * (float)UI_TRADE_FEELINGS;
    int i;

    ac_ink_in(p->c, left, y + 8.0f, fx_text_w(p->c, m->feeling_label, UI_FONT_LARGE, 3) < from - left - 6.0f ? m->feeling_label : m->feeling_short, 0x505050u, 3);
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        AcAsideCard q = { from + w * (float)i, from + w * (float)i + w - 4.0f, y, 28.0f, TRADE, i == m->feeling_cur, m->feeling_off, i == UI_TRADE_FEELINGS - 1 };

        m->feeling_spot[i] = ac_aside_card(p, &q);
        if (m->feeling[i] != NULL) {
            fx_image(p->c, floorf(q.x0 + 9.0f), y + 2.0f, m->feeling[i], 3, m->feeling_off ? 120 : 255, 0, 0);
        }
    }
}

/* ---- the Pokemon that is looked at ---- */

static void draw_look(const AcAside *p, const UiTradeLook *k)
{
    const float x = ac_aside_left_of(p, p->first) + 18.0f, right = p->right - 4.0f;
    float y = p->first - 6.0f;
    char t[96];
    int i;

    if (!k->there) {
        return;
    }
    ac_ink(p->c, &ac_paper, x, y, k->mon.name, UI_FONT_LARGE, ac_size_for(p->c, k->mon.name, right - x - 60.0f, 5));
    if (!k->mon.egg) {
        snprintf(t, sizeof t, "Lv.%d", k->mon.level);
        ac_ink_right(p->c, right, y + 4.0f, t, 4);
    }
    y += 26.0f;
    if (k->mon.egg) {
        return;
    }
    ac_type(p->c, x - 6.0f, y, k->type1);
    if (k->type2 != UI_NO_VALUE) {
        ac_type(p->c, x + 34.0f, y, k->type2);
    }
    ac_ink_right(p->c, right, y + 1.0f, k->nature, 3);
    y += 18.0f;
    for (i = 0; i < 3; i++) {
        const char *const line[3] = { k->ability, k->item, k->ot };

        ac_ink_in(p->c, ac_aside_left_of(p, y + 6.0f) + 18.0f, y, line[i], i == 1 ? 0x606058u : AC_INK, ac_size_for(p->c, line[i], right - x, 3));
        y += 13.0f;
    }
    y += 3.0f;
    for (i = 0; i < UI_TRADE_STATS && y < p->top - 70.0f; i++) {
        const float left = ac_aside_left_of(p, y + 6.0f) + 18.0f, half = (right - left) / 2.0f, at = left + (i % 2 != 0 ? half + 8.0f : 0.0f);

        snprintf(t, sizeof t, k->stat[i] == UI_NO_VALUE ? "---" : "%d", k->stat[i]);
        ac_ink_in(p->c, at, y, k->stat_name[i], 0x606058u, 3);
        ac_ink_right(p->c, i % 2 != 0 ? right : left + half - 6.0f, y, t, 3);
        y += i % 2 != 0 ? 13.0f : 0.0f;
    }
    y += 4.0f;
    for (i = 0; i < 4 && y < p->top - 14.0f; i++) {
        const UiPageMove *v = &k->move[i];

        if (!v->there) {
            continue;
        }
        ac_slab(p->c, ac_aside_left_of(p, y + 6.0f) + 17.0f, y + 2.0f, 5.0f, 10.0f, ac_type_rgb(v->type));
        ac_ink_in(p->c, ac_aside_left_of(p, y + 6.0f) + 28.0f, y, v->name, AC_INK, 3);
        y += 14.0f;
    }
}

/* ---- the page ---- */

void ac_trade(EidosUiCtx *c, UiTradePage *m)
{
    AcAside p = ac_aside_begin(c, &m->in, SHARE, "trade");
    const float top = (float)AC_BAR_H(m->in.large_bars) + 8.0f, half = ((p.upright ? p.s.y : p.top) - top - 4.0f) / 2.0f;
    int i;

    m->box_back = m->box_on = m->row_up = m->row_down = ac_aside_nowhere;
    m->across = 0;
    m->offers_across = 3;
    for (i = 0; i < UI_TRADE_CELLS; i++) {
        m->cell[i].mon.spot = ac_aside_nowhere;
    }
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        m->feeling_spot[i] = ac_aside_nowhere;
    }
    draw_side(&p, m, 0, top, half);
    draw_side(&p, m, 1, top + half, half);
    if (m->step == UI_TRADE_OFFER) {
        draw_box(&p, m);
        draw_feelings(&p, m);
    } else if (m->step != UI_TRADE_DEAL) {
        draw_look(&p, &m->look);
    }
    ac_aside_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.said.text != NULL || m->say.words[0] != '\0' || m->say.ask.n > 0) {
        ac_say(c, &m->in, &m->say, TRADE);
        ac_hints(c, &m->in, &m->hints, TRADE, p.light);
    }
}
