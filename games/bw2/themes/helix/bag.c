/*
 * games/bw2/themes/helix/bag.c -- the Bag: a lane for the items, a lane for
 * how many; what is done with one opens the next lane over them.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define LINE_X 222.0f
#define COUNT_W 61.5f           /* the lane for how many                   */
#define MENU_X 219.0f           /* the next lane, from the line            */
#define ACTIONS 6               /* rows of the next lane                   */
#define FLOOR 201.0f

static const UiSpot k_nowhere;

/* Where the next lane begins: the sums of a sale need a little more of the page. */
static float menu_x(const UiBagPage *m)
{
    return m->price == UI_NO_VALUE ? MENU_X : MENU_X - 24.0f;
}

/* ---- the list ---- */

static void draw_item(const HeLanes *p, UiBagRow *r, float y, int chosen, float end)
{
    const PlSet *s = p->s;
    const float off = pl_off(&p->line, y), x = p->x + 16.5f + off;
    const s32 shadow = pl_row_shadow(s, chosen);
    const u32 ink = pl_row_ink(s, chosen);
    float room = fminf(p->end - COUNT_W, end) + off - 6.0f - x - 34.5f;
    char t[16];

    pl_goods_icon(p->c, r->item.icon, x + 14.25f, y, 3);
    pl_text(p->c, x + 34.5f, y, r->item.name, ink, shadow, pl_text_fit(p->c, r->item.name, room, 4));
    if (r->item.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%d", r->item.count);
        pl_text_right(p->c, p->end - 13.5f + off, y, t, ink, shadow, 4);
    }
    if (r->registered) {
        pl_y_mark(p->c, s, p->end - 25.5f + off, y, chosen, &r->mark_spot);
    }
}

/* menu: the next lane lies over the list, which is dark then. */
static void draw_list(const HeLanes *p, UiBagPage *m, int menu)
{
    const float over = (float)m->slide / 256.0f, end = menu ? p->x + menu_x(m) : p->end;
    const int chosen = m->step != UI_BAG_SAY && m->slide == 0 ? m->cur : -1;
    int i, n = 0;

    for (i = 0; i < m->n_row && i < HE_SEEN; i++) {
        n += m->row[i].item.id != 0;
    }
    he_lanes(p, n, m->slide == 0);
    if (chosen >= 0) {
        he_lane_chosen(p, chosen, end);
    }
    for (i = 0; i < m->n_row; i++) {
        const float y = he_lane_y(p, i) + p->rest * (0.5f - over), y0 = fmaxf(y - p->rest / 2.0f, p->first), y1 = fminf(y + p->rest / 2.0f, p->foot);

        if (m->slide != 0 && y1 < p->foot) {
            he_lane_line(p, y1);
        }
        if (m->row[i].item.id != 0 && y > p->first && y < p->foot) {
            draw_item(p, &m->row[i], y, i == chosen, end);
            m->row[i].spot = pl_band_spot(&p->line, p->x, end, y0, y1);
        }
    }
    m->list = pl_band_spot(&p->line, p->x, p->end, p->first, p->foot);
    if (menu) {
        return;
    }
    he_lane_more(p, m->first > 0, m->first + HE_SEEN < m->n);
    if (m->moving && chosen >= 0) {
        const float y = he_lane_y(p, chosen), x = p->end - 58.5f + pl_off(&p->line, y + p->rest / 2.0f);

        pl_arrow(p->c, x, y - 5.25f, -1.0f, 4.5f, p->rgb);
        pl_arrow(p->c, x, y + p->rest + 5.25f, 1.0f, 4.5f, p->rgb);
    }
}

/* ---- what is done with it ---- */

static void draw_answers(const HeLanes *p, EidosUiCtx *c, UiBagPage *m)
{
    UiAnswers *const a = &m->ask;
    const float x = p->x + menu_x(m);
    const int rows = a->n > ACTIONS ? a->n : ACTIONS;
    const float h = (p->foot - PL_TOP) / (float)rows;
    int i;

    for (i = 0; i < rows; i++) {
        const int k = i - (rows - a->n);

        he_answer(c, p->s, &p->line, x, p->end, PL_TOP + (float)i * h, PL_TOP + (float)(i + 1) * h, k < 0 ? NULL : a->label[k], k == a->cur, p->rgb, k < 0 ? NULL : &a->spot[k]);
    }
}

static void draw_amount(const HeLanes *p, EidosUiCtx *c, UiBagPage *m)
{
    static const char *const word[2] = { "CONFIRM", "CANCEL" };
    UiSpot *const spot[4] = { &m->less10, &m->less, &m->more, &m->more10 };
    const float x = p->x + menu_x(m), y = PL_TOP + 112.5f;
    int i;

    he_amount(c, p->s, &p->line, x, p->end, 112.5f, m->amount, 1, p->rgb, spot);
    for (i = 0; i < 2 && i < m->ask.n; i++) {
        he_answer(c, p->s, &p->line, x, p->end, y + 48.0f * (float)i, y + 48.0f * (float)(i + 1), ui_tr(word[i]), 0, p->rgb, &m->ask.spot[i]);
    }
    he_answer(c, p->s, &p->line, x, p->end, y + 96.0f, p->foot, NULL, 0, 0, NULL);
}

static void draw_sale(const HeLanes *p, EidosUiCtx *c, UiBagPage *m)
{
    UiSpot *const spot[4] = { &m->less10, &m->less, &m->more, &m->more10 };
    char each[16], have[16], total[16], after[16];
    const HeDeal d = { &p->line, p->x + menu_x(m), p->end, p->foot, m->amount, m->step == UI_BAG_AMOUNT, p->rgb, 4, 2,
                       { ui_tr("Price"), ui_tr("In Bag"), ui_tr("Total"), ui_tr("Money after") }, { each, have, total, after }, NULL };

    snprintf(each, sizeof each, "$%d", m->amount > 0 ? m->price / m->amount : m->price);
    snprintf(have, sizeof have, "%d", m->shown.count);
    snprintf(total, sizeof total, "$%d", m->price);
    snprintf(after, sizeof after, "$%d", m->money + m->price);
    he_deal(c, p->s, &d, &m->ask, spot);
}

static void lane(const HeLanes *p, EidosUiCtx *c, UiBagPage *m)
{
    if (m->price != UI_NO_VALUE) {
        draw_sale(p, c, m);
    } else if (m->step == UI_BAG_AMOUNT) {
        draw_amount(p, c, m);
    } else {
        draw_answers(p, c, m);
    }
}

/* The next lane, and the list dark beside it. */
static void draw_lane(const HeLanes *p, UiBagPage *m)
{
    const int v[8] = { m->step, m->cur, m->ask.n, m->ask.cur, m->amount, m->price, m->money, m->shown.count };
    const float at[4] = { p->line.mid, p->x, p->end, p->foot }, end = p->x + menu_x(m);
    u32 key = fx_key(fx_key(p->rgb, v, sizeof v), at, sizeof at);
    float least, most;
    FxPart part;
    int i;

    for (i = 0; i < m->ask.n; i++) {
        key = fx_key_text(key, m->ask.label[i]);
    }
    lane(p, NULL, m);
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (!pl_part(p->c, &part, "helix lane", p->s->light, key, p->x + least, PL_TOP, p->end + most + 3.0f, p->foot)) {
        return;
    }
    he_lane_dark(p, m->cur, end);
    lane(p, p->c, m);
    pl_seam_here(p->c, p->s, &p->line, p->end, PL_TOP, p->foot, 0);
    pl_seam_here(p->c, p->s, &p->line, end, PL_TOP, p->foot, m->price == UI_NO_VALUE);
    fx_part_end(p->c, &part);
}

/* ---- the page ---- */

static void draw_empty(const HeLanes *p, const char *empty)
{
    const float at[3] = { p->line.mid, p->x, p->foot };
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (pl_part(p->c, &part, "helix empty", p->s->light, fx_key(0, at, sizeof at), p->x + least, PL_TOP, p->w, p->foot)) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->w + 150.0f, PL_TOP, p->foot, PL_NONE, 0);
        fx_part_end(p->c, &part);
    }
    pl_text(p->c, (p->x + p->end - fx_text_w(p->c, empty, UI_FONT_LARGE, 5)) / 2.0f + 7.5f, p->line.mid, empty, p->s->dim, pl_row_shadow(p->s, 0), 5);
}

void he_bag(EidosUiCtx *c, UiBagPage *m)
{
    HeLanes p = he_lanes_at(c, &m->in, LINE_X, HE_LANE_GROUND, pl_pocket_rgb(m->pocket));
    const float left = (float)m->in.safe_l;
    const int speaks = m->said[0] != '\0' && m->step != UI_BAG_LIST, menu = m->cur >= 0 && (m->ask.n > 0 || m->step == UI_BAG_AMOUNT);
    PlNote note;
    int i;

    m->seen = HE_SEEN;
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->list = m->less = m->more = m->less10 = m->more10 = k_nowhere;
    for (i = 0; i < UI_BAG_ROWS; i++) {
        m->row[i].spot = m->row[i].mark_spot = k_nowhere;
    }
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    note = pl_note(c, &p.line, left, p.x, speaks ? m->said : m->shown.id != 0 ? m->shown.text : "", p.foot, 4);
    pl_goods(c, &m->in, &p.line, p.x, p.rgb, &m->shown, pl_goods_floor(&m->in, m->pocket, &note, speaks, FLOOR));
    p.head[0] = m->pockets[m->pocket].name;
    p.head[1] = m->shown.count != UI_NO_VALUE ? ui_tr("IN BAG") : "";
    p.cut[0] = p.end - COUNT_W;
    p.n_cut = 1;
    if (m->n <= 0) {
        draw_empty(&p, m->empty);
    } else {
        draw_list(&p, m, menu);
    }
    if (menu) {
        draw_lane(&p, m);
    }
    pl_note_draw(c, p.s, &p.line, left, p.x, &note, p.foot);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    pl_bag_tabs(c, p.s, &p.line, m);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
