/*
 * games/bw2/themes/horos/shop.c -- the shop: the goods run through the
 * point, the room stays in sight at the left; the amount and the answers
 * take the goods' places.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define SIDE (HO_SEEN / 2)
#define LINE_X 324.0f
#define CARD_H 93.75f           /* the row at the point                    */
#define ROOM 40                 /* the room reaches under the page by that: its corners show no dark */

static const UiSpot k_nowhere;

static void draw_row(const HoList *p, const UiShopPage *m, const UiShopRow *r, float y)
{
    const PlSet *s = p->s;
    const float x = p->x + 16.5f + pl_off(&p->line, y);
    const s32 shadow = pl_row_shadow(s, 0);
    const int moves = r->item.icon == NULL && r->item.move.there;
    const float words = x + (r->item.id == 0 ? 0.0f : moves ? 40.5f : 34.5f);
    float end = p->right;
    char t[32];

    if (moves) {
        pl_type(p->c, x, y - 8.0f, r->item.move.type);
    }
    pl_goods_icon(p->c, r->item.icon, x + 14.25f, y, 3);
    if (r->price != UI_NO_VALUE) {
        pl_price(m, r->price, t, sizeof t);
        pl_text_right(p->c, end, y, t, s->ink, shadow, 4);
        end -= fx_text_w(p->c, t, UI_FONT_LARGE, 4) + 6.0f;
    }
    pl_text(p->c, words, y, r->item.name, s->ink, shadow, pl_text_fit(p->c, r->item.name, end - words, 4));
}

/* The one at the point: how many the Bag has under its name, its price large. */
static void draw_card(const HoList *p, const UiShopPage *m, const UiShopRow *r, float y, int chosen)
{
    const PlSet *s = p->s;
    const float x = p->x + 16.5f + pl_off(&p->line, y);
    const s32 shadow = pl_row_shadow(s, chosen);
    const u32 ink = pl_row_ink(s, chosen), dim = chosen ? pl_mix(s->on_ink, 0x808890u, 0.5f) : s->dim;
    const int moves = r->item.icon == NULL && r->item.move.there, first = r->item.id == 0;
    const float words = x + (first ? 22.5f : moves ? 4.5f : 63.0f);
    char t[32];

    if (moves) {
        pl_type_sized(p->c, x + 4.5f, y + 18.0f - 8.0f * fx_dot(p->c, 4), r->item.move.type, 4);
    }
    pl_goods_icon(p->c, r->item.icon, x + 30.0f, y, 7);
    pl_text(p->c, words, first ? y : y - 15.0f, r->item.name, ink, shadow, pl_text_fit(p->c, r->item.name, p->right - words, 6));
    if (!first && m->shown.count != UI_NO_VALUE && m->shown.id == r->item.id) {
        snprintf(t, sizeof t, "%s %d", ui_tr("In Bag"), m->shown.count);
        pl_text(p->c, words + 3.75f, y + 19.5f, t, dim, shadow, 4);
    }
    if (r->price != UI_NO_VALUE) {
        pl_price(m, r->price, t, sizeof t);
        pl_text_right(p->c, p->right, y + 18.0f, t, ink, shadow, 7);
    }
}

static void draw_list(const HoList *p, UiShopPage *m)
{
    const float over = (float)m->slide / 256.0f;
    const int framed = m->step == UI_SHOP_LIST && m->slide == 0;
    int state[HO_SEEN], i;

    for (i = 0; i < HO_SEEN; i++) {
        const int there = i < m->n_row && m->first + i >= 0 && m->first + i < m->n;

        state[i] = !there ? PL_NONE : i == SIDE && framed ? PL_CHOSEN : PL_REST;
    }
    if (m->slide != 0) {
        state[SIDE] = PL_REST;
    }
    ho_ground(p, state, m->slide != 0 ? HO_MOVING : framed ? HO_FRAMED : HO_REST_ROWS);
    for (i = 0; i < m->n_row; i++) {
        const float at = (float)(i - SIDE) - over;
        float h, y = ho_row_at(p, at, &h);
        const float y0 = fmaxf(y - h / 2.0f, PL_TOP), y1 = fminf(y + h / 2.0f, p->foot);

        if (m->slide != 0 && y1 < p->foot) {
            ho_row_line(p, y1);
        }
        if (m->first + i < 0 || m->first + i >= m->n || y <= PL_TOP || y >= p->foot) {
            continue;
        }
        if (fabsf(at) < 0.5f) {
            draw_card(p, m, &m->row[i], y, i == SIDE && framed);
        } else {
            draw_row(p, m, &m->row[i], y);
        }
        m->row[i].spot = ho_list_spot(p, y0, y1);
    }
    ho_more(p, m->first > 0, m->first + HO_SEEN < m->n, p->right + 5.25f);
    m->list.r = (EidosUiRect){ (int)p->x, (int)PL_TOP + 1, (int)p->w - (int)p->x, (int)(p->foot - PL_TOP) };
}

static void draw_step(const HoList *p, UiShopPage *m)
{
    UiSpot *const spot[4] = { &m->less10, &m->less, &m->more1, &m->more10 };
    const int amount = m->step == UI_SHOP_AMOUNT, below = amount || m->ask.cur == 0, sum = m->price * m->amount;
    const int state[HO_SEEN] = { PL_NONE, PL_NONE, PL_NONE, PL_CHOSEN, below ? PL_REST : PL_NONE, amount ? PL_REST : PL_NONE, PL_NONE };
    char one[48], price[32], total[32], after[32];
    const HoSums a = { &m->shown, one, { m->pay == UI_PAY_MONEY ? ui_tr("Total") : ui_tr("Price"), pl_price_left(m, m->purse - sum, after, sizeof after) }, { total, after } };

    one[0] = '\0';
    pl_price(m, m->price, price, sizeof price);
    pl_price(m, sum, total, sizeof total);
    if (m->pay == UI_PAY_MONEY) {
        snprintf(one, sizeof one, amount ? "%s" : "%s  x%d", price, m->amount);
    }
    ho_ground(p, state, HO_PLAIN);
    ho_sums(p, &a);
    if (amount) {
        ho_amount(p, m->amount, spot);
        ho_amount_answers(p, &m->ask, m->ask.label);
    } else {
        ho_two_answers(p, &m->ask);
    }
}

void ho_shop(EidosUiCtx *c, UiShopPage *m)
{
    const HoList p = ho_list_at(c, &m->in, LINE_X, CARD_H, PL_SHOP_RGB);
    const float left = (float)m->in.safe_l;
    PlNote note;
    int i;

    m->seen = HO_SEEN;
    m->middle = 1;
    m->across = 0;
    m->room_end = (int)p.x + ROOM;
    m->panel = m->list = m->less = m->more1 = m->less10 = m->more10 = k_nowhere;
    for (i = 0; i < UI_SHOP_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    if (m->step == UI_SHOP_AMOUNT || (m->step == UI_SHOP_ASK && m->ask.n > 0)) {
        draw_step(&p, m);
    } else {
        draw_list(&p, m);
    }
    note = pl_note(c, &p.line, left, p.x, pl_shop_words(m), p.foot, 4);
    m->room_foot = (int)(p.foot - note.h);
    pl_note_draw(c, p.s, &p.line, left, p.x, &note, p.foot);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_shop_bar(c, p.s, m);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
