/*
 * games/bw2/themes/helix/shop.c -- the shop: a lane a question, what, what
 * it costs, how many the Bag has.  A choice opens the next lane: how many,
 * and what that comes to.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define LINE_X 237.0f

static const UiSpot k_nowhere;

/* Goods that go straight into the party, moves and TMs for points, have no lane for how many. */
static int counted(const UiShopPage *m)
{
    return m->pay == UI_PAY_MONEY || (m->pay == UI_PAY_POINTS && !m->shown.move.there);
}

static void draw_row(const HeLanes *p, const UiShopPage *m, const UiShopRow *r, float y, int chosen, float end)
{
    const PlSet *s = p->s;
    const float off = pl_off(&p->line, y), x = p->x + 16.5f + off;
    const s32 shadow = pl_row_shadow(s, chosen);
    const u32 ink = pl_row_ink(s, chosen);
    const int moves = r->item.icon == NULL && r->item.move.there;
    const int count = r->item.count != UI_NO_VALUE ? r->item.count : r->item.id != 0 && r->item.id == m->shown.id ? m->shown.count : UI_NO_VALUE;
    const float words = x + (r->item.id == 0 ? 0.0f : moves ? 40.5f : 34.5f);
    char t[32];

    if (moves) {
        pl_type(p->c, x, y - 8.0f, r->item.move.type);
    }
    pl_goods_icon(p->c, r->item.icon, x + 14.25f, y, 3);
    pl_text(p->c, words, y, r->item.name, ink, shadow, pl_text_fit(p->c, r->item.name, fminf(p->cut[0], end) + off - 6.0f - words, 4));
    if (r->price != UI_NO_VALUE) {
        pl_price(m, r->price, t, sizeof t);
        pl_text_right(p->c, (p->n_cut > 1 ? p->cut[1] : p->end) - 10.5f + off, y, t, ink, shadow, 4);
    }
    if (p->n_cut > 1 && count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%d", count);
        pl_text_right(p->c, p->end - 12.0f + off, y, t, ink, shadow, 4);
    }
}

/* menu: the next lane, which begins at `next`, lies over the list. */
static void draw_list(const HeLanes *p, UiShopPage *m, int menu, float next)
{
    const float over = (float)m->slide / 256.0f, end = menu ? next : p->end;
    const int chosen = m->step != UI_SHOP_SAY && m->slide == 0 ? m->cur : -1;
    int i;

    he_lanes(p, m->n_row < HE_SEEN ? m->n_row : HE_SEEN, m->slide == 0);
    if (chosen >= 0) {
        he_lane_chosen(p, chosen, end);
    }
    for (i = 0; i < m->n_row; i++) {
        const float y = he_lane_y(p, i) + p->rest * (0.5f - over), y0 = fmaxf(y - p->rest / 2.0f, p->first), y1 = fminf(y + p->rest / 2.0f, p->foot);

        if (m->slide != 0 && y1 < p->foot) {
            he_lane_line(p, y1);
        }
        if (y > p->first && y < p->foot) {
            draw_row(p, m, &m->row[i], y, i == chosen, end);
            m->row[i].spot = pl_band_spot(&p->line, p->x, end, y0, y1);
        }
    }
    m->list = pl_band_spot(&p->line, p->x, p->end, p->first, p->foot);
    if (!menu) {
        he_lane_more(p, m->first > 0, m->first + HE_SEEN < m->n);
    }
}

/* ---- the next lane ---- */

typedef struct Sums {
    char price[32], have[16], total[32], after[32];
} Sums;

static HeDeal deal(const HeLanes *p, const UiShopPage *m, float next, Sums *t)
{
    const int sum = m->price * m->amount;
    const char *const left = pl_price_left(m, m->purse - sum, t->after, sizeof t->after);
    HeDeal d = { &p->line, next, p->end, p->foot, m->amount, m->step == UI_SHOP_AMOUNT, p->rgb, 0, 0, { NULL }, { NULL }, NULL };

    pl_price(m, m->price, t->price, sizeof t->price);
    pl_price(m, sum, t->total, sizeof t->total);
    snprintf(t->have, sizeof t->have, "%d", m->shown.count);
    if (m->pay != UI_PAY_MONEY) {
        d.item = &m->shown;
        if (p->n_cut > 1 && m->shown.count != UI_NO_VALUE) {
            d.label[d.n] = ui_tr("In Bag");
            d.value[d.n++] = t->have;
        }
        d.large = d.n;
        d.label[d.n] = ui_tr("Price");
        d.value[d.n++] = t->total;
    } else {
        d.label[0] = ui_tr("Price");
        d.value[0] = t->price;
        d.label[1] = ui_tr("In Bag");
        d.value[1] = t->have;
        d.label[2] = ui_tr("Total");
        d.value[2] = t->total;
        d.n = 3;
        d.large = 2;
    }
    d.label[d.n] = left;
    d.value[d.n++] = t->after;
    return d;
}

static void draw_lane(const HeLanes *p, UiShopPage *m, float next)
{
    UiSpot *const spot[4] = { &m->less10, &m->less, &m->more1, &m->more10 };
    const int v[10] = { m->step, m->cur, m->ask.n, m->ask.cur, m->amount, m->price, m->purse, m->shown.count, m->shown.id, m->pay };
    const float at[5] = { p->line.mid, p->x, p->end, p->foot, next };
    Sums t;
    const HeDeal d = deal(p, m, next, &t);
    u32 key = fx_key(fx_key(p->rgb, v, sizeof v), at, sizeof at);
    float least, most;
    FxPart part;
    int i;

    for (i = 0; i < m->ask.n; i++) {
        key = fx_key_text(key, m->ask.label[i]);
    }
    he_deal(NULL, p->s, &d, &m->ask, spot);
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (!pl_part(p->c, &part, "helix lane", p->s->light, key, p->x + least, PL_TOP, p->end + most + 3.0f, p->foot)) {
        return;
    }
    he_lane_dark(p, m->cur, next);
    he_deal(p->c, p->s, &d, &m->ask, spot);
    pl_seam_here(p->c, p->s, &p->line, p->end, PL_TOP, p->foot, 0);
    pl_seam_here(p->c, p->s, &p->line, next, PL_TOP, p->foot, 0);
    fx_part_end(p->c, &part);
}

void he_shop(EidosUiCtx *c, UiShopPage *m)
{
    const int count = counted(m), menu = m->cur >= 0 && (m->step == UI_SHOP_AMOUNT || (m->step == UI_SHOP_ASK && m->ask.n > 0));
    HeLanes p = he_lanes_at(c, &m->in, LINE_X, 0.0f, PL_SHOP_RGB);
    const float left = (float)m->in.safe_l, wide = p.end - HE_LANE_GROUND + 4.5f - p.x - 354.0f, next = p.x + (count ? 166.5f : 196.5f) + wide;
    PlNote note;
    int i;

    p.end = p.x + 354.0f + wide;
    p.cut[0] = p.x + (count ? 219.0f : 256.5f) + wide;
    p.cut[1] = p.cut[0] + 81.0f;
    p.n_cut = count ? 2 : 1;
    p.head[0] = m->pay == UI_PAY_ITEM ? ui_tr("MOVE") : ui_tr("GOODS");
    p.head[1] = ui_tr("PRICE");
    p.head[2] = ui_tr("IN BAG");
    m->seen = HE_SEEN;
    m->across = m->middle = 0;
    m->room_end = (int)p.x;
    m->panel = m->list = m->less = m->more1 = m->less10 = m->more10 = k_nowhere;
    for (i = 0; i < UI_SHOP_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    draw_list(&p, m, menu, next);
    if (menu) {
        draw_lane(&p, m, next);
    }
    note = pl_note(c, &p.line, left, p.x, pl_shop_words(m), p.foot, m->said[0] != '\0' ? 4 : 3);
    m->room_foot = (int)(p.foot - note.h);
    pl_note_draw(c, p.s, &p.line, left, p.x, &note, p.foot);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_shop_bar(c, p.s, m);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
