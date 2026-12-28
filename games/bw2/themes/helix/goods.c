/*
 * games/bw2/themes/helix/goods.c -- the lanes of the Bag and the shop, and
 * the next lane: the amount, the sums, the answers (helix.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define SUM_CARD 78.0f          /* the amount's card over four sums        */

/* ---- the lanes ---- */

HeLanes he_lanes_at(EidosUiCtx *c, const UiPageIn *in, float line_x, float ground_w, u32 rgb)
{
    const float over = (float)(in->w - 640);
    HeLanes p;

    memset(&p, 0, sizeof p);
    p.c = c;
    p.s = pl_set(in->look);
    p.rgb = rgb;
    p.w = (float)in->w;
    p.x = line_x + (over < 0.0f ? over : over * 0.35f);
    p.foot = (float)(in->h - pl_foot_h(in));
    p.end = (float)(in->w - in->safe_r) - ground_w - fmaxf(p.foot - 340.0f, 0.0f) * HE_LEAN / 2.0f;     /* a high page leans further out */
    p.first = PL_TOP + HE_HEAD_H;
    p.rest = (p.foot - p.first) / (float)HE_SEEN;
    p.line = pl_line(1, p.foot / 2.0f);
    return p;
}

float he_lane_y(const HeLanes *p, int i)
{
    return p->first + (float)i * p->rest;
}

/* The lines between the lanes, from row y0 to y1. */
static void cuts(const HeLanes *p, float y0, float y1)
{
    int i;

    for (i = 0; i < p->n_cut; i++) {
        pl_band(p->c, &p->line, p->cut[i] - 0.6f, p->cut[i] + 0.6f, y0, y1, p->s->dim, 255);
    }
}

void he_lanes(const HeLanes *p, int n, int lines)
{
    const PlSet *s = p->s;
    const float at[6] = { p->line.mid, p->x, p->end, p->foot, p->cut[0], p->cut[1] }, mid = PL_TOP + HE_HEAD_H / 2.0f;
    const float off = pl_off(&p->line, mid), far_x = p->w + 150.0f;
    u32 key = fx_key(fx_key(0, at, sizeof at), (int[3]){ n, p->n_cut, lines }, 3 * sizeof(int));
    float least, most;
    FxPart part;
    int i;

    for (i = 0; i <= p->n_cut; i++) {
        key = fx_key_text(key, p->head[i]);
    }
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (!pl_part(p->c, &part, "helix goods", s->light, key, p->x + least, PL_TOP, p->w, p->foot)) {
        return;
    }
    pl_band_row(p->c, s, &p->line, p->x, p->end, PL_TOP, p->first, PL_NONE, 0);
    pl_text(p->c, p->x + 16.5f + off, mid, p->head[0], s->dim, pl_row_shadow(s, 0), 3);
    for (i = 0; i < p->n_cut; i++) {
        const float l = p->cut[i], r = i + 1 < p->n_cut ? p->cut[i + 1] : p->end;

        pl_text(p->c, (l + r - fx_text_w(p->c, p->head[i + 1], UI_FONT_LARGE, 3)) / 2.0f + off, mid, p->head[i + 1], s->dim, pl_row_shadow(s, 0), 3);
    }
    for (i = 0; i < HE_SEEN; i++) {
        pl_band_row(p->c, s, &p->line, p->x, p->end, he_lane_y(p, i), he_lane_y(p, i + 1), i < n ? PL_REST : PL_NONE, 0);
        if (lines || i == 0) {
            he_lane_line(p, he_lane_y(p, i));
        }
    }
    cuts(p, PL_TOP, p->foot);
    pl_band(p->c, &p->line, p->end, far_x, PL_TOP, p->foot, s->ground, 255);
    pl_band_dots(p->c, &p->line, p->end, far_x, PL_TOP, p->foot, s->ground_dot, 255, 4.5f, 1.125f);
    pl_seam_here(p->c, s, &p->line, p->end, PL_TOP, p->foot, 0);
    fx_part_end(p->c, &part);
}

void he_lane_line(const HeLanes *p, float y)
{
    pl_band(p->c, &p->line, p->x, p->end, y - 0.675f, y + 0.675f, p->s->dim, 255);
}

void he_lane_chosen(const HeLanes *p, int i, float end)
{
    const float y = he_lane_y(p, i), at[6] = { p->line.mid, p->x, end, y, p->cut[0], p->cut[1] };
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, y, y + p->rest, &least, &most);
    if (!pl_part(p->c, &part, "helix chosen", p->s->light, fx_key(p->rgb, at, sizeof at), p->x + least, y - 1.0f, end + most, y + p->rest + 1.0f)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, p->x, end, y, y + p->rest, PL_CHOSEN, p->rgb);
    pl_band(p->c, &p->line, p->x, end, y - 0.675f, y + 0.675f, p->s->dim, 255);
    if (end >= p->end) {
        cuts(p, y, y + p->rest);
    }
    pl_band_frame(p->c, &p->line, p->x + 3.75f, end - 3.0f, y + 0.75f, y + p->rest - 0.75f, 2.775f, p->rgb);
    fx_part_end(p->c, &part);
}

void he_lane_more(const HeLanes *p, int above, int below)
{
    const float x = p->end + 13.5f;

    if (above) {
        pl_arrow(p->c, x + pl_off(&p->line, PL_TOP + 10.5f), PL_TOP + 10.5f, -1.0f, 3.75f, p->s->ink);
    }
    if (below) {
        pl_arrow(p->c, x + pl_off(&p->line, p->foot - 9.0f), p->foot - 9.0f, 1.0f, 3.75f, p->s->ink);
    }
}

/* The list is dark beside the next lane, but for row i. */
void he_lane_dark(const HeLanes *p, int i, float end)
{
    const u32 dark = p->s->light ? p->s->ground : 0x06080Cu;
    const int alpha = p->s->light ? 158 : 128;

    pl_band(p->c, &p->line, p->x + 2.25f, end, PL_TOP, he_lane_y(p, i), dark, alpha);
    pl_band(p->c, &p->line, p->x + 2.25f, end, he_lane_y(p, i + 1), p->foot, dark, alpha);
}

/* ---- the next lane ---- */

void he_answer(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float end, float y0, float y1, const char *label, int chosen, u32 rgb, UiSpot *spot)
{
    const float y = (y0 + y1) / 2.0f, at = x + 16.5f + pl_off(l, y);

    if (spot != NULL && label != NULL) {
        *spot = pl_band_spot(l, x, end, y0, y1);
    }
    if (c == NULL) {
        return;
    }
    pl_band_row(c, s, l, x, end, y0, y1, label == NULL ? PL_NONE : chosen ? PL_CHOSEN : PL_REST, rgb);
    if (y0 > PL_TOP + 1.0f) {
        pl_band(c, l, x, end, y0 - 0.675f, y0 + 0.675f, s->dim, 255);
    }
    if (label == NULL) {
        return;
    }
    pl_text(c, at, y, label, pl_row_ink(s, chosen), pl_row_shadow(s, chosen), pl_text_fit(c, label, end + pl_off(l, y) - 9.0f - at, 4));
    if (chosen) {
        pl_band_frame(c, l, x + 3.75f, end - 3.75f, y0 + 0.75f, y1 - 0.75f, 2.775f, rgb);
    }
}

void he_amount(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float end, float h, int amount, int asks, u32 rgb, UiSpot *const spot[4])
{
    static const char *const word[4] = { "-10", "-1", "+1", "+10" };
    const float y = PL_TOP + h / 2.0f, off = pl_off(l, y), mid = (x + end) / 2.0f + off, arrow = h > 100.0f ? 33.0f : 30.75f;
    const int narrow = end - x < 160.0f;                    /* its steps stand further out */
    const float k = narrow ? 0.0f : 1.5f, near = narrow ? 36.75f : 46.5f;
    const float at[4] = { x + 16.5f + k, x + near, end - near + 2.0f * k, end - 16.5f - k };
    const float cut[5] = { x, x + near / 2.0f + 8.25f, x + near + 12.0f, end - near - 11.25f, end - near / 2.0f - 6.75f };
    const s32 shadow = pl_row_shadow(s, asks);
    char t[16];
    int i, size;

    for (i = 0; i < 4 && asks; i++) {
        *spot[i] = i < 2 ? pl_band_spot(l, cut[i], cut[i + 1], PL_TOP, PL_TOP + h) : pl_band_spot(l, cut[i + 1], i == 2 ? cut[4] : end, PL_TOP, PL_TOP + h);
    }
    if (c == NULL) {
        return;
    }
    pl_band_row(c, s, l, x, end, PL_TOP, PL_TOP + h, asks ? PL_CHOSEN : PL_REST, rgb);
    snprintf(t, sizeof t, "x%d", amount);
    size = pl_text_fit(c, t, at[2] - at[1] - 21.0f, 10);
    pl_text(c, mid - fx_text_w(c, t, UI_FONT_LARGE, size) / 2.0f, y, t, pl_row_ink(s, asks), shadow, size);
    if (!asks) {
        return;
    }
    pl_arrow(c, mid, y - arrow, -1.0f, 4.5f, rgb);
    pl_arrow(c, mid, y + arrow, 1.0f, 4.5f, rgb);
    for (i = 0; i < 4; i++) {
        pl_text(c, at[i] - fx_text_w(c, word[i], UI_FONT_LARGE, 3) / 2.0f + off, y, word[i], s->on_ink, shadow, 3);
    }
    pl_band_frame(c, l, x + 3.75f, end - 3.75f, PL_TOP + 0.75f, PL_TOP + h - 0.75f, 2.775f, rgb);
}

/* What is paid for, large. */
static void picture(EidosUiCtx *c, const PlLine *l, float x, float end, float h, const UiPageItem *item)
{
    const float y = PL_TOP + h / 2.0f, mid = (x + end) / 2.0f + pl_off(l, y), dot = c != NULL ? fx_dot(c, 6) : 0.0f;

    if (c == NULL) {
        return;
    }
    if (item->icon == NULL && item->move.there) {
        pl_type_sized(c, mid - 16.0f * dot, y - 8.0f * dot, item->move.type, 6);
    }
    pl_goods_icon(c, item->icon, mid, y, 6);
}

void he_deal(EidosUiCtx *c, const PlSet *s, const HeDeal *d, UiAnswers *a, UiSpot *const spot[4])
{
    const PlLine *l = d->line;
    const float h = (d->foot - PL_TOP - SUM_CARD) / 6.0f, y = PL_TOP + SUM_CARD + (float)(4 - d->n) * h;
    int i;

    if (d->item != NULL) {
        if (c != NULL) {
            pl_band_row(c, s, l, d->x, d->end, PL_TOP, y, PL_REST, 0);
        }
        picture(c, l, d->x, d->end, y - PL_TOP, d->item);
    } else {
        he_amount(c, s, l, d->x, d->end, y - PL_TOP, d->amount, d->asks, d->rgb, spot);
    }
    for (i = 0; i < d->n; i++) {
        const float y0 = y + (float)i * h, row = y0 + h / 2.0f, off = pl_off(l, row);

        if (c == NULL) {
            break;
        }
        he_answer(c, s, l, d->x, d->end, y0, y0 + h, "", 0, 0, NULL);
        pl_text(c, d->x + 13.5f + off, row, d->label[i], s->dim, pl_row_shadow(s, 0), 3);
        pl_text_right(c, d->end - 10.5f + off, row, d->value[i], s->ink, pl_row_shadow(s, 0), i == d->large ? 6 : 4);
    }
    for (i = 0; i < 2 && i < a->n; i++) {
        const float y0 = y + (float)(d->n + i) * h;

        he_answer(c, s, l, d->x, d->end, y0, y0 + h, a->label[i], !d->asks && i == a->cur, d->rgb, &a->spot[i]);
    }
}

