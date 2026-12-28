/*
 * games/bw2/themes/helix/summary.c -- the summary: the Pokemon stands at
 * the left and its facts are lanes beside it.  The six stats are lanes that
 * are filled from the ground, so the strong ones are seen before a number
 * is read; the moves' numbers stand at the same height.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define LINE_X 195.75f          /* the first line on a page 640 dots wide  */
#define END_W 47.5f             /* the empty ground at the right end       */
#define FACTS 7
#define FACT_W 229.5f
#define STATS_FOOT 66.0f        /* the piece under the lanes, by page      */
#define MOVES_FOOT 88.5f
#define ANSWER_H 44.25f
#define RIBBON_COLS 4
#define RIBBON_ROWS 5
#define FILL_TOP 91.5f          /* a stat's lane is filled up to here      */
#define IV_RGB(s) ((s)->light ? 0x0A6CC8u : 0x30B8F8u)
#define EV_RGB(s) ((s)->light ? 0xA86C00u : 0xF8B000u)
#define UP_RGB 0xE84848u        /* the nature raises it, lowers it         */
#define DOWN_RGB 0x3890F0u
#define HP_RGB 0x38C860u
#define NO_RGB 0xE83848u        /* this move cannot go                     */
#define MOVING 0x3088F0u

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiSummaryPage *m;
    PlLine line;
    float x, end, foot;         /* the lanes from x to end                 */
    float under;                /* the piece under them begins here        */
    u32 rgb;
} Page;

static const UiSpot k_nowhere;

static int asks(const UiSummaryPage *m)
{
    return m->page == UI_SUM_FORGET && m->held_move >= 0;
}

static int refused(const UiSummaryPage *m)
{
    return m->page == UI_SUM_FORGET && m->refusal != NULL && m->refusal[0] != '\0';
}

static Page page_at(EidosUiCtx *c, UiSummaryPage *m)
{
    const float w = (float)m->in.w;
    Page p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.rgb = pl_entry_rgb(UI_ENTRY_POKEMON);
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.line = pl_line(1, p.foot / 2.0f);
    p.x = LINE_X - fmaxf(0.0f, 640.0f - w) + (float)m->in.safe_l;
    p.end = w - END_W - (float)m->in.safe_r;
    p.under = p.foot - (m->page == UI_SUM_MOVES || m->page == UI_SUM_FORGET ? MOVES_FOOT : STATS_FOOT);
    return p;
}

static void piece(const Page *p, float x0, float x1, float y0, float y1, int state)
{
    pl_band_row(p->c, p->s, &p->line, x0, x1, y0, y1, state, p->rgb);
}

/* The thin lines, across and along. */
static void across(const Page *p, float x0, float x1, float y)
{
    pl_band(p->c, &p->line, x0, x1, y - 0.675f, y + 0.675f, p->s->dim, 255);
}

static void along(const Page *p, float x, float y0, float y1)
{
    pl_band(p->c, &p->line, x - 0.675f, x + 0.675f, y0, y1, p->s->dim, 255);
}

/* The piece under the lanes, with the brighter line on top. */
static void draw_under(const Page *p)
{
    piece(p, p->x, p->end, p->under, p->foot, PL_REST);
}

static void under_edge(const Page *p)
{
    pl_band(p->c, &p->line, p->x, p->end, p->under - 1.05f, p->under + 1.05f, p->s->edge, 255);
}

static void centred(const Page *p, float mid, float y, const char *s, u32 ink, int on, int thirds)
{
    pl_text(p->c, mid + pl_off(&p->line, y) - fx_text_w(p->c, s, UI_FONT_LARGE, thirds) / 2.0f, y, s, ink, pl_row_shadow(p->s, on), thirds);
}

/* Words under the lanes, in the largest letters whose lines have room. */
static void explain(const Page *p, const char *text, float y, float step)
{
    const float x = p->x + 18.0f, right = p->end - 12.0f, edge = (float)p->m->in.w;
    const int small = pl_para(p->c, &p->line, text, x, right, edge, y, step, 4, PL_MEASURE, 0) > p->foot + step * 0.5f;

    (void)pl_para(p->c, &p->line, text, x, right, edge, y, small ? step * 0.78f : step, small ? 3 : 4, p->s->ink, pl_row_shadow(p->s, 0));
}

/* ---- what is known about it ---- */

static void draw_fact(const Page *p, int i, float y, float h, float right)
{
    const UiSummaryPage *m = p->m;
    const char *const label[FACTS] = { m->dex_label, ui_tr("Type"), m->ot_label, m->id_label, ui_tr("Item"), m->exp_label, m->next_label };
    const char *const value[FACTS] = { m->dex, "", m->ot, m->id, m->item.id != 0 ? m->item.name : m->no_item, m->exp, m->next };
    const s32 shadow = pl_row_shadow(p->s, 0);
    const float mid = y + h / 2.0f, off = pl_off(&p->line, mid), x = p->x + 16.5f + off, end = right + off - 12.0f;
    const float room = end - x - fx_text_w(p->c, label[i], UI_FONT_LARGE, 3) - (i == 4 && m->item.icon != NULL ? 32.0f : 9.0f);
    const int thirds = pl_text_fit(p->c, value[i], room, 4);

    piece(p, p->x, right, y, y + h, PL_REST);
    pl_text(p->c, x, mid, label[i], p->s->dim, shadow, 3);
    if (i == 1) {
        if (m->type2 != UI_NO_VALUE) {
            pl_type(p->c, end - 32.0f, mid - 8.0f, m->type2);
        }
        if (m->type1 != UI_NO_VALUE) {
            pl_type(p->c, end - (m->type2 != UI_NO_VALUE ? 67.0f : 32.0f), mid - 8.0f, m->type1);
        }
        return;
    }
    pl_text_right(p->c, end, mid, value[i], p->s->ink, shadow, thirds);
    if (i == 4 && m->item.icon != NULL) {
        const float dot = fx_dot(p->c, 2);

        fx_image(p->c, end - fx_text_w(p->c, value[i], UI_FONT_LARGE, thirds) - 6.0f - (float)m->item.icon->w * dot,
                 mid - (float)m->item.icon->h * dot / 2.0f, m->item.icon, 2, 255, 0, 0);
    }
}

static void draw_memo(const Page *p, float x)
{
    const UiSummaryPage *m = p->m;
    char nature[64], met[120];
    const char *const line[4] = { nature, met, m->met_level, m->trait };
    float y = PL_TOP + 30.0f;
    int k;

    pl_nature(m, nature, sizeof nature);
    snprintf(met, sizeof met, "%s  %s", m->met_date, m->met_place);
    piece(p, x, p->end, PL_TOP, p->foot, PL_REST);
    for (k = 0; k < 4; k++) {
        y = pl_para(p->c, &p->line, line[k], x + 18.0f, p->end - 10.5f, (float)m->in.w, y, 19.5f, k == 0 ? 4 : 3,
                    k == 1 ? p->s->dim : p->s->ink, pl_row_shadow(p->s, 0)) + 10.5f;
    }
}

static void draw_info(const Page *p)
{
    const float h = (p->foot - PL_TOP - 24.0f) / (float)FACTS, wide = fmaxf(0.0f, p->end - p->x - 396.75f);
    const float right = p->x + FACT_W + wide / 2.0f, last = PL_TOP + h * (float)FACTS, mid = (last + p->foot) / 2.0f, off = pl_off(&p->line, mid);
    int i;

    for (i = 0; i < FACTS; i++) {
        draw_fact(p, i, PL_TOP + (float)i * h, h, right);
    }
    piece(p, p->x, right, last, p->foot, PL_REST);
    pl_exp_mark(p->c, p->x + 15.0f + off, mid - 3.0f);
    pl_exp_bar(p->c, p->x + 46.5f + off, mid - 2.25f, right - p->x - 64.5f, 4.5f, p->m->exp_now, p->m->exp_all, 14);
    for (i = 1; i <= FACTS; i++) {
        across(p, p->x, right, PL_TOP + (float)i * h);
    }
    draw_memo(p, right);
    along(p, right, PL_TOP, p->foot);
}

/* ---- the stats and the Ability ---- */

static int top_stat(const UiSummaryPage *m)
{
    int i, top = 1;

    for (i = 1; i < 6; i++) {
        top = m->stat[i].value > top ? m->stat[i].value : top;
    }
    return top;
}

static void draw_stat(const Page *p, int i, float l, float r)
{
    const UiSummaryStat *t = &p->m->stat[i];
    const float low = p->under, high = PL_TOP + FILL_TOP, mid = (l + r) / 2.0f + (i == 0 ? 2.25f : 0.0f);
    const float part = i == 0 ? (float)p->m->hp / fmaxf(1.0f, (float)t->value) : (float)t->value / (float)top_stat(p->m);
    const float y = low - (low - high) * fminf(part, 1.0f);
    const u32 rgb = i == 0 ? HP_RGB : pl_mon_type(&p->m->mon)->field;
    char s[24];

    piece(p, l, r, PL_TOP, low, PL_REST);
    if (y < low) {
        pl_band_shade(p->c, &p->line, l, r, y, low, rgb, pl_mix(rgb, 0, 0.18f));
        pl_band_dots(p->c, &p->line, l, r, y, low, pl_mix(rgb, 0, 0.30f), 77, 6.0f, 1.2f);
        pl_band(p->c, &p->line, l, r, y, y + 2.25f, pl_mix(rgb, 0xFFFFFFu, 0.5f), 255);
    }
    centred(p, mid, PL_TOP + 15.0f, t->name, t->nature > 0 ? UP_RGB : t->nature < 0 ? DOWN_RGB : p->s->dim, 0, pl_text_fit(p->c, t->name, r - l - 6.0f, 3));
    snprintf(s, sizeof s, "%d", t->value);
    centred(p, mid, PL_TOP + 34.5f, s, p->s->ink, 0, 6);
    if (t->iv != UI_NO_VALUE) {
        snprintf(s, sizeof s, "IV %d", t->iv);
        centred(p, mid, PL_TOP + 57.0f, s, IV_RGB(p->s), 0, 3);
        snprintf(s, sizeof s, "EV %d", t->ev);
        centred(p, mid, PL_TOP + 73.5f, s, EV_RGB(p->s), 0, 3);
    }
    if (i == 0) {
        snprintf(s, sizeof s, "%d", p->m->hp);
        pl_text(p->c, mid + pl_off(&p->line, low - 16.5f) - fx_text_w(p->c, s, UI_FONT_LARGE, 4) / 2.0f, low - 16.5f, s, PL_PAPER, (s32)PL_SHADOW, 4);
    }
}

static void draw_skills(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const float w = (p->end - p->x) / 6.0f, y = p->under + 18.0f, x = p->x + 16.5f + pl_off(&p->line, y);
    const float name = x + 9.0f + fx_text_w(p->c, m->ability_label, UI_FONT_LARGE, 3);
    int i;

    for (i = 0; i < 6; i++) {
        draw_stat(p, i, p->x + (float)i * w, p->x + (float)(i + 1) * w);
    }
    for (i = 1; i < 6; i++) {
        along(p, p->x + (float)i * w, PL_TOP, p->under);
    }
    draw_under(p);
    pl_text(p->c, x, y, m->ability_label, p->s->dim, pl_row_shadow(p->s, 0), 3);
    pl_text(p->c, name, y, m->ability, p->s->ink, pl_row_shadow(p->s, 0), 4);
    {
        const int one = fx_text_w(p->c, m->ability_text, UI_FONT_LARGE, 4) < p->end - p->x - 30.0f;

        (void)pl_para(p->c, &p->line, m->ability_text, p->x + 16.5f, p->end - 10.5f, (float)m->in.w, p->under + 42.0f, one ? 16.5f : 13.5f, one ? 4 : 3,
                      p->s->ink, pl_row_shadow(p->s, 0));
    }
    under_edge(p);
}

/* ---- the moves ---- */

/* Lane i of the moves: five when one has to go, the last is a little wider. */
static void lane(const Page *p, int i, float *l, float *r)
{
    const int five = p->m->page == UI_SUM_FORGET;
    const float w = five ? (p->end - p->x - 5.25f) / 5.0f : (p->end - p->x) / 4.0f;

    *l = p->x + (float)i * w;
    *r = i == (five ? 4 : 3) ? p->end : *l + w;
}

static void draw_move(const Page *p, int i, float l, float r)
{
    const UiPageMove *v = &p->m->move[i];
    const int five = p->m->page == UI_SUM_FORGET, on = i == p->m->cur_move && !asks(p->m), outer = i == 0 || (five && i == 4);
    const float mid = (l + r) / 2.0f + (outer ? (five ? 1.5f : 2.25f) : 0.0f), first = PL_TOP + (five ? 89.25f : 88.5f), name = PL_TOP + (five ? 58.5f : 54.0f);
    const float marks = PL_TOP + (five ? 35.25f : 25.5f);
    const u32 ink = pl_row_ink(p->s, on), dim = on ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim;
    const char *const label[3] = { p->m->power_label, p->m->accuracy_label, ui_tr("PP") };
    char t[3][16];
    int k;

    piece(p, l, r, PL_TOP, p->under, !v->there ? PL_NONE : on ? PL_CHOSEN : PL_REST);
    if (!v->there) {
        return;
    }
    pl_band(p->c, &p->line, l, r, PL_TOP, PL_TOP + 4.5f, pl_type_colours(v->type)->field, 255);
    if (five && i == 4) {
        centred(p, mid, PL_TOP + 16.5f, ui_tr("NEW"), p->rgb, on, 4);
    }
    pl_move_marks(p->c, mid + pl_off(&p->line, marks) - 33.0f, marks, v);
    if (fx_text_w(p->c, v->name, UI_FONT_LARGE, five ? 3 : 4) <= r - l - (five && strchr(v->name, ' ') == NULL ? 4.5f : 18.0f)) {
        centred(p, mid, name, v->name, ink, on, five ? 3 : 4);
    } else {
        pl_two_lines(p->c, &p->line, mid, name, r - l - 18.0f, v->name, ink, pl_row_shadow(p->s, on), 3);
    }
    (void)pl_move_figure(v->power, t[0]);
    (void)pl_move_figure(v->accuracy, t[1]);
    snprintf(t[2], sizeof t[2], five ? "%d" : "%d/%d", five ? v->maxpp : v->pp, v->maxpp);
    for (k = 0; k < 3; k++) {
        const float y = first + (float)k * 44.25f;
        const char *const s = k < 2 ? pl_move_figure(k == 0 ? v->power : v->accuracy, t[k]) : t[2];

        centred(p, mid, y, label[k], dim, on, pl_text_fit(p->c, label[k], r - l - 9.0f, 3));
        centred(p, mid, y + 19.5f, s, ink, on, pl_text_fit(p->c, s, r - l - 6.0f, 6));
    }
}

static void frame(const Page *p, int i, u32 rgb)
{
    const int last = p->m->page == UI_SUM_FORGET ? 4 : 3;
    float l, r;

    lane(p, i, &l, &r);
    pl_band_frame(p->c, &p->line, l + (i == 0 ? 3.375f : 1.05f), r - (i == last ? 3.375f : 1.05f), PL_TOP + 0.75f, p->under - 0.75f, 2.775f, rgb);
}

/* The rows of the two answers under the lanes. */
static void draw_answers(const Page *p)
{
    const UiPageButton *const b[2] = { &p->m->yes, &p->m->no };
    int i;

    for (i = 0; i < 2; i++) {
        const float y = p->under + (float)i * ANSWER_H, mid = y + ANSWER_H / 2.0f, x = p->x + 18.0f + pl_off(&p->line, mid);
        const int on = b[i]->lit;

        piece(p, p->x, p->end, y, y + ANSWER_H, on ? PL_CHOSEN : PL_REST);
        pl_text(p->c, x, mid, b[i]->label, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, b[i]->label, p->end - p->x - 30.0f, on ? 7 : 4));
        if (on) {
            pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end - 3.0f, y + 0.75f, y + ANSWER_H - 0.75f, 2.775f, p->rgb);
        }
    }
}

static void draw_moves(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const int n = m->page == UI_SUM_FORGET ? 5 : 4, ask = asks(m), no = refused(m);
    const u32 veil = p->s->light ? p->s->ground : 0x06080Cu;
    float l, r;
    int i;

    for (i = 0; i < n; i++) {
        lane(p, i, &l, &r);
        draw_move(p, i, l, r);
        if (ask && i != m->held_move && i != 4) {
            pl_band(p->c, &p->line, l, r, PL_TOP, p->under, veil, p->s->light ? 158 : 128);
        }
    }
    for (i = 1; i < 4; i++) {
        lane(p, i, &l, &r);
        along(p, l, PL_TOP, p->under);
    }
    if (ask) {
        draw_answers(p);
    } else {
        draw_under(p);
        if (no) {
            explain(p, m->refusal, p->under + 25.5f, 18.0f);
        } else if (m->cur_move >= 0 && m->move[m->cur_move].there) {
            explain(p, m->move[m->cur_move].text, p->under + 19.5f, 18.0f);
        }
    }
    under_edge(p);
    if (!ask && m->cur_move >= 0) {
        frame(p, m->cur_move, no ? NO_RGB : p->rgb);
    }
    if (m->page == UI_SUM_MOVES && m->held_move >= 0) {
        frame(p, m->held_move, MOVING);
    }
    if (n == 5) {
        lane(p, 4, &l, &r);
        pl_seam_here(p->c, p->s, &p->line, l, PL_TOP, p->under, 0);
    }
}

/* ---- the ribbons ---- */

static int first_ribbon(const UiSummaryPage *m)
{
    const int rows = (m->n_ribbon + RIBBON_COLS - 1) / RIBBON_COLS, last = rows > RIBBON_ROWS ? rows - RIBBON_ROWS : 0;
    const int at = m->cur_ribbon / RIBBON_COLS - RIBBON_ROWS / 2;

    return RIBBON_COLS * (at > last ? last : at > 0 ? at : 0);
}

static void ribbon_at(const Page *p, int i, float *l, float *r, float *y, float *h)
{
    const float w = (p->end - p->x) / (float)RIBBON_COLS;

    *h = (p->under - PL_TOP) / (float)RIBBON_ROWS;
    *l = p->x + (float)(i % RIBBON_COLS) * w;
    *r = *l + w;
    *y = PL_TOP + (float)(i / RIBBON_COLS) * *h;
}

static void draw_ribbons(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const int first = first_ribbon(m), shown = RIBBON_COLS * RIBBON_ROWS, cur = m->cur_ribbon - first;
    float l, r, y, h;
    int i;

    for (i = 0; i < shown; i++) {
        const int there = first + i < m->n_ribbon, on = there && i == cur;

        ribbon_at(p, i, &l, &r, &y, &h);
        piece(p, l, r, y, y + h, !there ? PL_NONE : on ? PL_CHOSEN : PL_REST);
        if (there) {
            pl_two_lines(p->c, &p->line, (l + r) / 2.0f, y + h / 2.0f, r - l - 10.5f, m->ribbon[first + i].name,
                         pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 3);
        }
    }
    for (i = 1; i < RIBBON_ROWS; i++) {
        ribbon_at(p, i * RIBBON_COLS, &l, &r, &y, &h);
        across(p, p->x, p->end, y);
    }
    for (i = 1; i < RIBBON_COLS; i++) {
        ribbon_at(p, i, &l, &r, &y, &h);
        along(p, l, PL_TOP, p->under);
    }
    draw_under(p);
    if (m->cur_ribbon >= 0 && m->cur_ribbon < m->n_ribbon) {
        const int col = cur % RIBBON_COLS;

        ribbon_at(p, cur, &l, &r, &y, &h);
        pl_band_frame(p->c, &p->line, l + (col == 0 ? 3.75f : 1.5f), r - (col == RIBBON_COLS - 1 ? 3.75f : 1.5f), y + 0.75f, y + h - 0.75f, 2.775f, p->rgb);
        {
            const char *text = m->ribbon[m->cur_ribbon].text;
            const float under = p->under + 22.5f;
            const int small = pl_para(p->c, &p->line, text, p->x + 16.5f, p->end - 10.5f, (float)m->in.w, under, 19.5f, 4, PL_MEASURE, 0) > p->foot + 9.75f;

            (void)pl_para(p->c, &p->line, text, p->x + 16.5f, p->end - 10.5f, (float)m->in.w, under, small ? 15.0f : 19.5f, small ? 3 : 4, p->s->ink, pl_row_shadow(p->s, 0));
        }
    }
    if (m->n_ribbon == 0) {
        pl_text(p->c, p->x + 16.5f + pl_off(&p->line, p->under + 22.5f), p->under + 22.5f, ui_tr("No Ribbons yet."), p->s->dim, pl_row_shadow(p->s, 0), 4);
    }
    under_edge(p);
    if (first > 0) {
        pl_arrow(p->c, p->end + pl_off(&p->line, PL_TOP + 10.5f) + 13.5f, PL_TOP + 10.5f, -1.0f, 3.75f, p->s->ink);
    }
    if (first + shown < m->n_ribbon) {
        pl_arrow(p->c, p->end + pl_off(&p->line, p->under - 9.0f) + 13.5f, p->under - 9.0f, 1.0f, 3.75f, p->s->ink);
    }
}

/* ---- the page ---- */

static void draw_egg(const Page *p)
{
    piece(p, p->x, p->end, PL_TOP, p->foot, PL_REST);
    pl_text(p->c, p->x + 30.0f + pl_off(&p->line, PL_TOP + 78.0f), PL_TOP + 78.0f, p->m->egg_title, p->s->dim, pl_row_shadow(p->s, 0), 4);
    (void)pl_para(p->c, &p->line, p->m->egg_text, p->x + 30.0f, p->end - 45.0f, (float)p->m->in.w, PL_TOP + 105.0f, 22.5f, 5, p->s->ink,
                  pl_row_shadow(p->s, 0));
}

static void draw_page(const Page *p)
{
    const float far_x = (float)p->m->in.w + p->foot * HE_LEAN;

    pl_band(p->c, &p->line, p->end, far_x, PL_TOP, p->foot, p->s->ground, 255);
    pl_band_dots(p->c, &p->line, p->end, far_x, PL_TOP, p->foot, p->s->ground_dot, 255, 4.5f, 1.125f);
    switch (p->m->page) {
    case UI_SUM_STATUS:
        draw_info(p);
        break;
    case UI_SUM_SKILLS:
        draw_skills(p);
        break;
    case UI_SUM_RIBBONS:
        draw_ribbons(p);
        break;
    case UI_SUM_EGG:
        draw_egg(p);
        break;
    default:
        draw_moves(p);
        break;
    }
}

static void spots(const Page *p)
{
    UiSummaryPage *m = p->m;
    float l, r, y, h;
    int i;

    for (i = 0; i < 5; i++) {
        lane(p, i < 4 || m->page == UI_SUM_FORGET ? i : 3, &l, &r);
        m->move[i].spot = !asks(m) && m->move[i].there && (m->page == UI_SUM_FORGET || (m->page == UI_SUM_MOVES && i < 4))
                              ? pl_band_spot(&p->line, l, r, PL_TOP, p->under) : k_nowhere;
    }
    m->ribbon_first = first_ribbon(m);
    m->ribbon_cols = RIBBON_COLS;
    for (i = 0; i < m->n_ribbon && i < UI_RIBBONS_MAX; i++) {
        const int at = i - m->ribbon_first;

        m->ribbon[i].spot = k_nowhere;
        if (m->page == UI_SUM_RIBBONS && at >= 0 && at < RIBBON_COLS * RIBBON_ROWS) {
            ribbon_at(p, at, &l, &r, &y, &h);
            m->ribbon[i].spot = pl_band_spot(&p->line, l, r, y, y + h);
        }
    }
    m->yes.spot = m->no.spot = m->prev = m->next_mon = k_nowhere;
    if (asks(m)) {
        m->yes.spot = pl_band_spot(&p->line, p->x, p->end, p->under, p->under + ANSWER_H);
        m->no.spot = pl_band_spot(&p->line, p->x, p->end, p->under + ANSWER_H, p->foot);
    }
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
}

void he_summary(EidosUiCtx *c, UiSummaryPage *m)
{
    const Page p = page_at(c, m);
    FxPart part;

    m->apart = 1;
    pl_summary_who(c, m, &p.line, p.x, 75.0f);
    if (pl_part(c, &part, "helix summary", m->page, pl_summary_key(m), p.x + pl_off(&p.line, p.foot), PL_TOP, (float)m->in.w, p.foot)) {
        draw_page(&p);
        fx_part_end(c, &part);
    }
    spots(&p);
    if (m->page == UI_SUM_FORGET) {
        pl_say(c, p.s, &p.line, (float)m->in.safe_l, p.x, m->prompt, p.foot);
    }
    pl_seam(c, p.s, &p.line, p.end, PL_TOP, p.foot, 0);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    pl_summary_tabs(c, p.s, m, &p.line, p.x + pl_off(&p.line, PL_TOP / 2.0f) + 4.5f);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
