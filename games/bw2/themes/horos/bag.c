/*
 * games/bw2/themes/horos/bag.c -- the Bag: the list runs through the point,
 * what stands there is the item at the left.  What is done with it takes
 * the list's places.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define SIDE (HO_SEEN / 2)
#define LINE_X 324.0f           /* the line, from the page's right end     */
#define CARD_H 75.75f           /* the row at the point                    */
#define FLOOR 219.0f

static const UiSpot k_nowhere;

/* ---- the list ---- */

static void draw_item(const HoList *p, UiBagRow *r, float y, int large, int chosen)
{
    const PlSet *s = p->s;
    const float x = p->x + 16.5f + pl_off(&p->line, y);
    const s32 shadow = pl_row_shadow(s, chosen);
    const u32 ink = pl_row_ink(s, chosen);
    float end = p->right;
    char t[16];

    pl_goods_icon(p->c, r->item.icon, x + 16.5f, y, large ? 5 : 3);
    if (r->item.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "x%d", r->item.count);
        pl_text_right(p->c, end, y, t, ink, shadow, large ? 6 : 4);
        end -= fx_text_w(p->c, t, UI_FONT_LARGE, large ? 6 : 4) + 6.0f;
    }
    if (r->registered) {
        pl_y_mark(p->c, s, end - 8.25f, y, chosen, &r->mark_spot);
        end -= 22.5f;
    }
    pl_text(p->c, x + 40.5f, y, r->item.name, ink, shadow, pl_text_fit(p->c, r->item.name, end - x - 40.5f, large ? 6 : 4));
}

static void draw_list(const HoList *p, UiBagPage *m)
{
    const float over = (float)m->slide / 256.0f;
    const int framed = m->step == UI_BAG_LIST && m->slide == 0;
    int state[HO_SEEN], i;

    for (i = 0; i < HO_SEEN; i++) {
        state[i] = i >= m->n_row || m->row[i].item.id == 0 ? PL_NONE : i == SIDE && framed ? PL_CHOSEN : PL_REST;
    }
    if (m->slide != 0) {                    /* the ground stays, the items move over it */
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
        if (m->row[i].item.id != 0 && y > PL_TOP && y < p->foot) {
            draw_item(p, &m->row[i], y, fabsf(at) < 0.5f, i == SIDE && framed);
            m->row[i].spot = ho_list_spot(p, y0, y1);
        }
    }
    ho_more(p, m->first > 0, m->first + HO_SEEN < m->n, p->right + 5.25f);
    if (m->moving) {
        const float x = (p->x + p->w) / 2.0f;

        pl_arrow(p->c, x, p->line.mid - CARD_H / 2.0f + 8.25f, -1.0f, 5.25f, p->rgb);
        pl_arrow(p->c, x, p->line.mid + CARD_H / 2.0f - 8.25f, 1.0f, 5.25f, p->rgb);
    }
    m->list.r = (EidosUiRect){ (int)p->x, (int)PL_TOP + 1, (int)p->w - (int)p->x, (int)(p->foot - PL_TOP) };
}

/* An empty pocket. */
static void draw_empty(const HoList *p, const UiBagPage *m)
{
    const float at[3] = { p->line.mid, p->x, p->foot };
    FxPart part;

    if (pl_part(p->c, &part, "horos empty", p->s->light, fx_key(0, at, sizeof at), p->x, PL_TOP, p->w, p->foot)) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, PL_TOP, p->foot, PL_NONE, 0);
        fx_part_end(p->c, &part);
    }
    pl_text(p->c, (p->x + p->w - fx_text_w(p->c, m->empty, UI_FONT_LARGE, 5)) / 2.0f + 7.5f, p->line.mid, m->empty, p->s->dim, pl_row_shadow(p->s, 0), 5);
}

/* ---- what is done with it ---- */

/* The sums over the point when it is sold. */
static void draw_sale(const HoList *p, const UiBagPage *m)
{
    const int each = m->amount > 0 ? m->price / m->amount : m->price;
    char one[32], total[16], after[16];
    const HoSums a = { &m->shown, one, { ui_tr("Total"), ui_tr("Money after") }, { total, after } };

    snprintf(one, sizeof one, m->step == UI_BAG_ASK ? "$%d  x%d" : "$%d", each, m->amount);
    snprintf(total, sizeof total, "$%d", m->price);
    snprintf(after, sizeof after, "$%d", m->money + m->price);
    ho_sums(p, &a);
}

static void draw_step(const HoList *p, UiBagPage *m)
{
    const char *const word[2] = { ui_tr("CONFIRM"), ui_tr("CANCEL") };
    UiSpot *const spot[4] = { &m->less10, &m->less, &m->more, &m->more10 };
    const int amount = m->step == UI_BAG_AMOUNT, below = amount || m->ask.cur == 0, sold = m->price != UI_NO_VALUE;
    const int state[HO_SEEN] = { PL_NONE, PL_NONE, PL_NONE, PL_CHOSEN, below ? PL_REST : PL_NONE, amount ? PL_REST : PL_NONE, PL_NONE };

    if (!amount && !sold) {
        ho_answers(p, &m->ask);
        return;
    }
    ho_ground(p, state, HO_PLAIN);
    if (sold) {
        draw_sale(p, m);
    }
    if (amount) {
        ho_amount(p, m->amount, spot);
        ho_amount_answers(p, &m->ask, sold ? m->ask.label : word);
    } else {
        ho_two_answers(p, &m->ask);
    }
}

/* ---- the page ---- */

void ho_bag(EidosUiCtx *c, UiBagPage *m)
{
    const HoList p = ho_list_at(c, &m->in, LINE_X, CARD_H, pl_pocket_rgb(m->pocket));
    const float left = (float)m->in.safe_l;
    const int speaks = m->said[0] != '\0' && m->step != UI_BAG_LIST;
    PlNote note;
    int i;

    m->seen = HO_SEEN;
    m->middle = 1;
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->list = m->less = m->more = m->less10 = m->more10 = k_nowhere;
    for (i = 0; i < UI_BAG_ROWS; i++) {
        m->row[i].spot = m->row[i].mark_spot = k_nowhere;
    }
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    note = pl_note(c, &p.line, left, p.x, speaks ? m->said : m->shown.id != 0 ? m->shown.text : "", p.foot, 4);
    pl_goods(c, &m->in, &p.line, p.x, p.rgb, &m->shown, pl_goods_floor(&m->in, m->pocket, &note, speaks, FLOOR));
    if (m->n <= 0 && m->step == UI_BAG_LIST) {
        draw_empty(&p, m);
    } else if (m->step == UI_BAG_AMOUNT || m->ask.n > 0) {
        draw_step(&p, m);
    } else {
        draw_list(&p, m);
    }
    pl_note_draw(c, p.s, &p.line, left, p.x, &note, p.foot);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    pl_bag_tabs(c, p.s, &p.line, m);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
