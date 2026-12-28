/*
 * games/bw2/themes/horos/goods.c -- the list of the Bag and the shop: seven
 * rows that run through the point, and what takes their places: the amount,
 * the sums, the answers (horos.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define SIDE (HO_SEEN / 2)      /* rows above and below the point          */
#define FAR 150.0f

HoList ho_list_at(EidosUiCtx *c, const UiPageIn *in, float line_x, float card, u32 rgb)
{
    HoList p;

    p.c = c;
    p.s = pl_set(in->look);
    p.rgb = rgb;
    p.w = (float)in->w;
    p.x = (float)(in->w - in->safe_r) - line_x;
    p.right = (float)(in->w - in->safe_r) - 12.0f;
    p.end = p.w + FAR;
    p.foot = (float)(in->h - pl_foot_h(in));
    p.card = card;
    p.rest = (p.foot - PL_TOP - card) / (float)(HO_SEEN - 1);
    p.line = pl_line(0, (PL_TOP + p.foot) / 2.0f);
    return p;
}

/* Row i counts from the point, in rows; its middle and its height.  A list that is being dragged stands between two rows. */
float ho_row_at(const HoList *p, float i, float *h)
{
    const float away = fabsf(i), near = away < 1.0f ? 1.0f - away : 0.0f, step = (p->card + p->rest) / 2.0f;
    const float to = away < 1.0f ? away * step : step + (away - 1.0f) * p->rest;

    *h = p->rest + (p->card - p->rest) * near;
    return p->line.mid + (i < 0.0f ? -to : to);
}

UiSpot ho_list_spot(const HoList *p, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, p->x, p->w - pl_off(&p->line, y0), y0, y1);

    s.lean_r = 0.0f;
    return s;
}

static void rule(const HoList *p, float y)
{
    pl_band(p->c, &p->line, p->x, p->end, y - 0.675f, y + 0.675f, p->s->dim, 255);
}

void ho_row_line(const HoList *p, float y)
{
    rule(p, y);
}

/* The rows' ground: state[i] of the seven places; framed: the one at the point is chosen, HO_PLAIN: nothing divides
 * the empty ones. */
void ho_ground(const HoList *p, const int state[HO_SEEN], int framed)
{
    const float at[4] = { p->line.mid, p->x, p->foot, (float)framed };
    const float top = p->line.mid - p->card / 2.0f, low = p->line.mid + p->card / 2.0f;
    FxPart part;
    float h, y;
    int i;

    if (!pl_part(p->c, &part, "horos goods", p->s->light, fx_key(fx_key(p->rgb, state, HO_SEEN * sizeof *state), at, sizeof at), p->x, PL_TOP, p->w, p->foot)) {
        return;
    }
    for (i = 0; i < HO_SEEN; i++) {
        y = ho_row_at(p, (float)(i - SIDE), &h);
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, y - h / 2.0f, y + h / 2.0f, state[i], p->rgb);
    }
    for (i = 1; i < SIDE; i++) {
        if (framed != HO_PLAIN && framed != HO_MOVING) {
            rule(p, top - (float)i * p->rest);
        }
        if (framed != HO_MOVING && (framed != HO_PLAIN || state[SIDE + i] != PL_NONE)) {
            rule(p, low + (float)i * p->rest);
        }
    }
    if (framed != HO_MOVING) {
        rule(p, top);
        rule(p, low);
    }
    if (framed == HO_FRAMED || framed == HO_PLAIN) {
        pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, top + 0.75f, low - 0.75f, 2.775f, p->rgb);
    }
    fx_part_end(p->c, &part);
}

void ho_amount(const HoList *p, int amount, UiSpot *const spot[4])
{
    static const char *const word[4] = { "-10", "-1", "+1", "+10" };
    EidosUiCtx *const c = p->c;
    const PlLine *const l = &p->line;
    const float x = p->x, w = p->right + 12.0f, h = p->card;
    const float mid = x + (w - x) / 2.0f + 6.0f, at[4] = { x + 42.0f, x + 88.5f, w - 78.0f, w - 33.0f };
    const float cut[5] = { x, x + 65.25f, x + 111.75f, w - 101.25f, w - 56.25f };
    const float top = l->mid - h / 2.0f, low = l->mid + h / 2.0f, arrow = h / 2.0f - (h > 80.0f ? 10.875f : 7.125f);
    const u32 ink = p->s->on_ink, line = pl_mix(p->s->on_top, ink, 0.3f);
    const s32 shadow = pl_row_shadow(p->s, 1);
    char t[16];
    int i;

    snprintf(t, sizeof t, "x%d", amount);
    pl_text(c, mid - fx_text_w(c, t, UI_FONT_LARGE, 12) / 2.0f, l->mid, t, ink, shadow, 12);
    pl_arrow(c, mid, l->mid - arrow, -1.0f, 4.5f, p->rgb);
    pl_arrow(c, mid, l->mid + arrow, 1.0f, 4.5f, p->rgb);
    for (i = 0; i < 4; i++) {
        const float edge = cut[i + 1];

        pl_text(c, at[i] - fx_text_w(c, word[i], UI_FONT_LARGE, 4) / 2.0f, l->mid, word[i], ink, shadow, 4);
        pl_band(c, l, edge - 0.6f, edge + 0.6f, top + 7.5f, low - 7.5f, line, 255);
        *spot[i] = i < 3 ? pl_band_spot(l, i < 2 ? cut[i] : cut[3], i < 2 ? cut[i + 1] : cut[4], top, low) : pl_band_spot(l, cut[4], w, top, low);
    }
}

void ho_sums(const HoList *p, const HoSums *a)
{
    EidosUiCtx *const c = p->c;
    const PlSet *const s = p->s;
    const PlLine *const l = &p->line;
    const float end = p->end, right = p->right, mid = PL_TOP + p->rest * 0.75f, x = p->x + 16.5f + pl_off(l, mid);
    const s32 shadow = pl_row_shadow(s, 0);
    char t[32];
    int i;

    pl_band_row(c, s, l, p->x, end, PL_TOP, PL_TOP + p->rest * 1.5f, PL_REST, 0);
    if (a->item->move.there && a->item->icon == NULL) {
        pl_type(c, x + 3.0f, mid - 8.0f, a->item->move.type);
    } else {
        pl_goods_icon(c, a->item->icon, x + 19.5f, mid, 5);
    }
    pl_text(c, x + 45.0f, a->item->count == UI_NO_VALUE ? mid : mid - 8.25f, a->item->name, s->ink, shadow,
            pl_text_fit(c, a->item->name, right - fx_text_w(c, a->each, UI_FONT_LARGE, 4) - 9.0f - x - 45.0f, 4));
    if (a->item->count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%s %d", ui_tr("In Bag"), a->item->count);
        pl_text(c, x + 45.0f, mid + 9.75f, t, s->dim, shadow, 3);
    }
    pl_text_right(c, right, mid, a->each, s->ink, shadow, 4);
    for (i = 0; i < 2; i++) {
        const float y = PL_TOP + p->rest * (1.5f + 0.75f * (float)i), row = y + p->rest * 0.375f;

        pl_band_row(c, s, l, p->x, end, y, y + p->rest * 0.75f, PL_REST, 0);
        pl_band(c, l, p->x, end, y - 0.675f, y + 0.675f, s->dim, 255);
        pl_text(c, p->x + 16.5f + pl_off(l, row), row, a->label[i], s->dim, shadow, 3);
        pl_text_right(c, right, row, a->value[i], s->ink, shadow, i == 0 ? 6 : 4);
    }
}

/* The answers run through the point as the items do. */
void ho_answers(const HoList *p, UiAnswers *a)
{
    int state[HO_SEEN], i;

    for (i = 0; i < HO_SEEN; i++) {
        const int k = a->cur + i - SIDE;

        state[i] = k < 0 || k >= a->n ? PL_NONE : i == SIDE ? PL_CHOSEN : PL_REST;
    }
    ho_ground(p, state, HO_FRAMED);
    for (i = 0; i < HO_SEEN; i++) {
        const int k = a->cur + i - SIDE, chosen = i == SIDE;
        float h, y = ho_row_at(p, (float)(i - SIDE), &h), x = p->x + (chosen ? 28.5f : 19.5f) + pl_off(&p->line, y);

        if (k < 0 || k >= a->n) {
            continue;
        }
        pl_text(p->c, x, y, a->label[k], pl_row_ink(p->s, chosen), pl_row_shadow(p->s, chosen), pl_text_fit(p->c, a->label[k], p->right - x, chosen ? 9 : 4));
        a->spot[k] = ho_list_spot(p, y - h / 2.0f, y + h / 2.0f);
    }
    if (a->cur > SIDE) {
        pl_arrow(p->c, p->right + 1.5f, PL_TOP + 9.0f, -1.0f, 3.75f, p->s->ink);
    }
    if (a->cur + SIDE < a->n - 1) {
        pl_arrow(p->c, p->right + 1.5f, p->foot - 9.0f, 1.0f, 3.75f, p->s->ink);
    }
}

/* Two answers under the sums: the chosen one stands at the point, YES in a low row over it when it is NO. */
void ho_two_answers(const HoList *p, UiAnswers *a)
{
    const float top = p->line.mid - p->card / 2.0f, low = p->line.mid + p->card / 2.0f, over = top - p->rest * 0.75f;
    int i;

    for (i = 0; i < a->n && i < 2; i++) {
        const int chosen = i == a->cur;
        const float y0 = chosen ? top : i > a->cur ? low : over, y1 = chosen ? low : i > a->cur ? low + p->rest : top, y = (y0 + y1) / 2.0f;
        const float x = p->x + (chosen ? 39.0f : 16.5f) + pl_off(&p->line, y);

        if (y1 <= top) {
            pl_band_row(p->c, p->s, &p->line, p->x, p->end, y0, y1, PL_REST, 0);
            rule(p, y0);
        }
        pl_text(p->c, x, y, a->label[i], pl_row_ink(p->s, chosen), pl_row_shadow(p->s, chosen), pl_text_fit(p->c, a->label[i], p->right - x, chosen ? 9 : 4));
        a->spot[i] = ho_list_spot(p, y0, y1);
    }
}

/* What the answers under the amount are: two rows below it. */
void ho_amount_answers(const HoList *p, UiAnswers *a, const char *const word[2])
{
    int i;

    for (i = 0; i < 2 && i < a->n; i++) {
        float h, y = ho_row_at(p, (float)(i + 1), &h);

        pl_text(p->c, p->x + 16.5f + pl_off(&p->line, y), y, word[i], p->s->ink, pl_row_shadow(p->s, 0), 4);
        a->spot[i] = ho_list_spot(p, y - h / 2.0f, y + h / 2.0f);
    }
}

/* The signs at the right end that more of the list lies beyond, and while an item is moved the ones at the point. */
void ho_more(const HoList *p, int above, int below, float right)
{
    if (above) {
        pl_arrow(p->c, right, PL_TOP + 6.75f, -1.0f, 3.75f, p->s->ink);
    }
    if (below) {
        pl_arrow(p->c, right, p->foot - 6.75f, 1.0f, 3.75f, p->s->ink);
    }
}
