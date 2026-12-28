/*
 * games/bw2/themes/horos/summary.c -- the summary: the Pokemon stands at
 * the left, the line's point touches what is to be read, and that is the
 * open piece; the other facts are rows above and below it.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define LINE_X 300.75f          /* the line's place on a page 640 dots wide */
#define FORGET_X 315.75f        /* the same with five moves                */
#define FAR 150.0f
#define FACTS 7
#define MEMO_AT 4               /* the memo stands after this many facts   */
#define MEMO_H 93.75f
#define ABILITY_H 82.5f
#define MOVE_H 128.25f          /* the open move                           */
#define FORGET_H 46.5f          /* a closed one of five                    */
#define RIBBON_H 88.5f
#define RIBBONS 7               /* how many stand on the page              */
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
    float x, end, right, edge;  /* the line's place, the bands' end, where words end, the window's end */
    float foot;
    float open, rest;           /* how high the open row is, the others    */
    u32 rgb;
    s32 shadow;
} Page;

static const UiSpot k_nowhere;

static int asks(const UiSummaryPage *m)
{
    return m->page == UI_SUM_FORGET && m->held_move >= 0;
}

static int first_ribbon(const UiSummaryPage *m)
{
    const int last = m->n_ribbon - RIBBONS;
    const int at = m->cur_ribbon - 3;

    return at > last ? (last > 0 ? last : 0) : at > 0 ? at : 0;
}

static Page page_at(EidosUiCtx *c, UiSummaryPage *m)
{
    const float w = (float)m->in.w, h = (float)(m->in.h - pl_foot_h(&m->in)) - PL_TOP;
    const int rows = m->page == UI_SUM_FORGET ? 5 : 4;
    float mid = PL_TOP + h / 2.0f;
    Page p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.rgb = pl_entry_rgb(UI_ENTRY_POKEMON);
    p.x = (m->page == UI_SUM_FORGET ? FORGET_X : LINE_X) - fmaxf(0.0f, 640.0f - w);
    p.end = w + FAR;
    p.edge = w - (float)m->in.safe_r - 6.75f;
    p.right = w - (float)m->in.safe_r - 13.5f;
    p.foot = PL_TOP + h;
    p.shadow = pl_row_shadow(p.s, 0);
    p.open = p.rest = 0.0f;
    if (m->page == UI_SUM_STATUS) {
        p.rest = (h - MEMO_H) / (float)FACTS;
        mid = PL_TOP + p.rest * (float)MEMO_AT + MEMO_H / 2.0f;
    } else if (m->page == UI_SUM_SKILLS) {
        mid = p.foot - ABILITY_H / 2.0f;
    } else if (asks(m)) {
        p.rest = FORGET_H;
        p.open = 2.0f * FORGET_H;
        mid = PL_TOP + 2.0f * p.rest + (m->no.lit ? p.rest : 0.0f) + p.open / 2.0f;
    } else if (m->page == UI_SUM_MOVES || m->page == UI_SUM_FORGET) {
        p.open = m->page == UI_SUM_FORGET ? h - 4.0f * FORGET_H : MOVE_H;
        p.rest = m->cur_move >= 0 ? (h - p.open) / (float)(rows - 1) : h / (float)rows;
        mid = m->cur_move >= 0 ? PL_TOP + p.rest * (float)m->cur_move + p.open / 2.0f : mid;
    } else if (m->page == UI_SUM_RIBBONS && m->n_ribbon > 0) {
        p.open = RIBBON_H;
        p.rest = (h - p.open) / (float)(RIBBONS - 1);
        mid = PL_TOP + p.rest * (float)(m->cur_ribbon - first_ribbon(m)) + p.open / 2.0f;
    } else if (m->page == UI_SUM_RIBBONS) {
        p.rest = h / (float)RIBBONS;
    }
    p.line = pl_line(0, mid);
    return p;
}

static void row(const Page *p, float y0, float y1, int state)
{
    pl_band_row(p->c, p->s, &p->line, p->x, p->end, y0, y1, state, p->rgb);
}

static void divide(const Page *p, float y)
{
    pl_band(p->c, &p->line, p->x, p->end, y - 0.675f, y + 0.675f, p->s->dim, 255);
}

static void frame(const Page *p, float y0, float y1, u32 rgb)
{
    pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, y0 + 0.75f, y1 - 0.75f, 2.775f, rgb);
}

static UiSpot row_spot(const Page *p, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, p->x, (float)p->m->in.w - pl_off(&p->line, y0), y0, y1);

    s.lean_r = 0.0f;
    return s;
}

/* The word for a value before it, both ending at `right`; where they begin. */
static float figure(const Page *p, float right, float y, const char *word, const char *value, float room, float gap, u32 ink, u32 dim, s32 shadow)
{
    const float w = fmaxf(room, fx_text_w(p->c, value, UI_FONT_LARGE, 4));

    pl_text_right(p->c, right, y, value, ink, shadow, 4);
    pl_text_right(p->c, right - w - gap, y, word, dim, shadow, 3);
    return right - w - gap - fx_text_w(p->c, word, UI_FONT_LARGE, 3);
}

/* ---- what is known about it ---- */

static void draw_fact(const Page *p, int i, float y)
{
    const UiSummaryPage *m = p->m;
    const char *const label[FACTS] = { m->dex_label, ui_tr("Type"), m->ot_label, m->id_label, ui_tr("Item"), m->exp_label, m->next_label };
    const char *const value[FACTS] = { m->dex, "", m->ot, m->id, m->item.id != 0 ? m->item.name : m->no_item, m->exp, m->next };
    const float mid = y + p->rest / 2.0f, x = p->x + 16.5f + pl_off(&p->line, mid), room = p->right - x - fx_text_w(p->c, label[i], UI_FONT_LARGE, 3) - 28.0f;
    const int thirds = pl_text_fit(p->c, value[i], room, 4);

    row(p, y, y + p->rest, PL_REST);
    pl_text(p->c, x, mid, label[i], p->s->dim, p->shadow, 3);
    if (i == 1) {
        const float last = p->right - 32.0f;

        if (m->type2 != UI_NO_VALUE) {
            pl_type(p->c, last, mid - 8.0f, m->type2);
        }
        if (m->type1 != UI_NO_VALUE) {
            pl_type(p->c, m->type2 != UI_NO_VALUE ? last - 35.0f : last, mid - 8.0f, m->type1);
        }
        return;
    }
    pl_text_right(p->c, p->right, mid, value[i], p->s->ink, p->shadow, thirds);
    if (i == MEMO_AT && m->item.icon != NULL) {
        const float dot = fx_dot(p->c, 2);

        fx_image(p->c, p->right - fx_text_w(p->c, value[i], UI_FONT_LARGE, thirds) - 6.0f - (float)m->item.icon->w * dot,
                 mid - (float)m->item.icon->h * dot / 2.0f, m->item.icon, 2, 255, 0, 0);
    }
}

static void draw_memo(const Page *p, float y)
{
    const UiSummaryPage *m = p->m;
    char nature[64], met[120];
    const char *const line[4] = { nature, met, m->met_level, m->trait };
    int k;

    pl_nature(m, nature, sizeof nature);
    snprintf(met, sizeof met, "%s  %s", m->met_date, m->met_place);
    row(p, y, y + MEMO_H, PL_REST);
    for (k = 0; k < 4; k++) {
        const float at = y + 15.0f + (float)k * 21.0f, x = p->x + 19.5f + pl_off(&p->line, at);

        pl_text(p->c, x, at, line[k], k == 1 ? p->s->dim : p->s->ink, p->shadow, pl_text_fit(p->c, line[k], p->right - x, k == 0 ? 4 : 3));
    }
}

static void draw_info(const Page *p)
{
    float y = PL_TOP;
    int i;

    for (i = 0; i < FACTS; i++) {
        if (i == MEMO_AT) {
            draw_memo(p, y);
            y += MEMO_H;
            divide(p, y);
        }
        draw_fact(p, i, y);
        y += p->rest;
        if (i < FACTS - 1) {
            divide(p, y);
        }
    }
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

/* A type's colour that is as dark as the bar's ground (Dark's) gets lighter. */
static u32 bar_rgb(u32 rgb)
{
    const int r = (int)(rgb >> 16), g = (int)(rgb >> 8 & 255u), b = (int)(rgb & 255u), light = (r * 5 + g * 9 + b * 2) / 16, least = 120;

    if (light >= 82 || light == 0) {
        return rgb;
    }
    return (u32)(r * least / light > 255 ? 255 : r * least / light) << 16 | (u32)(g * least / light > 255 ? 255 : g * least / light) << 8
         | (u32)(b * least / light > 255 ? 255 : b * least / light);
}

static void draw_stat(const Page *p, int i, float y, float h, int more)
{
    const UiSummaryStat *t = &p->m->stat[i];
    const float mid = y + h / 2.0f, off = pl_off(&p->line, mid), x = p->x + 16.5f + off, value = more ? p->right - 75.0f : p->right;
    const float x0 = p->x + 63.0f, x1 = value - (more ? 65.5f : 73.0f) - off, y0 = mid - 3.0f;
    const float part = i == 0 ? (float)p->m->hp / fmaxf(1.0f, (float)t->value) : (float)t->value / (float)top_stat(p->m);
    char s[24];

    row(p, y, y + h, PL_REST);
    pl_text(p->c, x, mid, t->name, t->nature > 0 ? UP_RGB : t->nature < 0 ? DOWN_RGB : p->s->dim, p->shadow, pl_text_fit(p->c, t->name, 44.0f, 3));
    if (i == 0) {
        snprintf(s, sizeof s, "%d/%d", p->m->hp, t->value);
    } else {
        snprintf(s, sizeof s, "%d", t->value);
    }
    pl_text_right(p->c, value, mid, s, p->s->ink, p->shadow, 4);
    if (x1 - x0 > 15.0f) {
        const u32 rgb = i == 0 ? HP_RGB : bar_rgb(pl_mon_type(&p->m->mon)->field);

        pl_band(p->c, &p->line, x0 - 0.975f, x1 + 0.975f, y0 - 0.975f, y0 + 6.975f, PL_INK, 255);
        pl_band(p->c, &p->line, x0, x1, y0, y0 + 6.0f, 0x4A505Cu, 255);
        pl_band(p->c, &p->line, x0, x0 + (x1 - x0) * fminf(part, 1.0f), y0, y0 + 6.0f, rgb, 255);
    }
    if (more) {
        snprintf(s, sizeof s, "%d", t->iv);
        pl_text_right(p->c, p->right - 39.0f, mid, s, IV_RGB(p->s), p->shadow, 4);
        snprintf(s, sizeof s, "%d", t->ev);
        pl_text_right(p->c, p->right, mid, s, EV_RGB(p->s), p->shadow, 4);
    }
}

static void draw_skills(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const int more = m->stat[0].iv != UI_NO_VALUE;
    const float head = more ? 20.25f : 0.0f, a = p->foot - ABILITY_H, h = (a - PL_TOP - head) / 6.0f, y = a + 19.5f;
    const float x = p->x + 19.5f + pl_off(&p->line, y), name = x + 9.0f + fx_text_w(p->c, m->ability_label, UI_FONT_LARGE, 3);
    int i, thirds = 4;

    if (more) {
        row(p, PL_TOP, PL_TOP + head, PL_NONE);
        pl_text_right(p->c, p->right - 39.0f, PL_TOP + head / 2.0f, "IV", IV_RGB(p->s), p->shadow, 3);
        pl_text_right(p->c, p->right, PL_TOP + head / 2.0f, "EV", EV_RGB(p->s), p->shadow, 3);
    }
    for (i = 0; i < 6; i++) {
        draw_stat(p, i, PL_TOP + head + (float)i * h, h, more);
        divide(p, PL_TOP + head + (float)i * h);
    }
    row(p, a, p->foot, PL_REST);
    pl_band(p->c, &p->line, p->x, p->end, a - 1.05f, a + 1.05f, p->s->edge, 255);
    pl_text(p->c, x, y, m->ability_label, p->s->dim, p->shadow, 3);
    pl_text(p->c, name, y, m->ability, p->s->ink, p->shadow, pl_text_fit(p->c, m->ability, p->right - name, 5));
    if (pl_para(p->c, &p->line, m->ability_text, p->x + 19.5f, p->edge, p->edge, a + 45.0f, 18.0f, 4, PL_MEASURE, 0) > p->foot + 9.0f) {
        thirds = 3;
    }
    (void)pl_para(p->c, &p->line, m->ability_text, p->x + 19.5f, p->edge, p->edge, a + 45.0f, thirds == 4 ? 18.0f : 13.5f, thirds, p->s->ink, p->shadow);
}

/* ---- the moves ---- */

/* from: where the marks at the left end; long words draw closer to their numbers there. */
static void figures(const Page *p, const UiPageMove *v, float y, int open, float from)
{
    const UiSummaryPage *m = p->m;
    const float w = fx_text_w(p->c, "100", UI_FONT_LARGE, 4), right = p->right + 1.5f;
    const float words = fx_text_w(p->c, m->power_label, UI_FONT_LARGE, 3) + fx_text_w(p->c, m->accuracy_label, UI_FONT_LARGE, 3);
    const int tight = right - 2.0f * w - words - 15.75f - from < 4.5f;
    const float gap = open ? 9.0f : tight ? 4.5f : 6.75f, near = open ? 5.25f : tight ? 3.0f : 4.5f;
    const u32 ink = pl_row_ink(p->s, open), dim = open ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim;
    const s32 shadow = pl_row_shadow(p->s, open);
    char a[16], b[16];
    const float x = figure(p, right, y, m->accuracy_label, pl_move_figure(v->accuracy, a), w, near, ink, dim, shadow);

    (void)figure(p, x - gap, y, m->power_label, pl_move_figure(v->power, b), w, near, ink, dim, shadow);
}

/* The name with the class under it, the PP and the numbers at the right.  say: a word before the name. */
static void draw_closed(const Page *p, const UiPageMove *v, float y, float h, const char *say, int fresh)
{
    const float y0 = y + h / 2.0f - 9.75f, y1 = y + h / 2.0f + 10.5f, right = p->right + 1.5f;
    float x = p->x + 16.5f + pl_off(&p->line, y0), end;
    char t[24];

    row(p, y, y + h, v->there ? PL_REST : PL_NONE);
    if (!v->there) {
        return;
    }
    if (say != NULL) {
        pl_text(p->c, x, y0, say, p->s->dim, p->shadow, 3);
        x += fx_text_w(p->c, say, UI_FONT_LARGE, 3) + 6.0f;
    }
    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    end = figure(p, right, y0, ui_tr("PP"), t, 0.0f, 5.25f, p->s->ink, p->s->dim, p->shadow);
    pl_text(p->c, x, y0, v->name, p->s->ink, p->shadow, pl_text_fit(p->c, v->name, end - x - 6.0f, 4));
    if (fresh) {
        pl_text(p->c, x + 6.75f + fx_text_w(p->c, v->name, UI_FONT_LARGE, 4), y0, ui_tr("NEW"), p->rgb, p->shadow, 3);
    }
    pl_move_marks(p->c, p->x + 16.5f + pl_off(&p->line, y1), y1, v);
    figures(p, v, y1, 0, p->x + 78.5f + pl_off(&p->line, y1));
}

static void draw_open(const Page *p, const UiPageMove *v, float y, int fresh, const char *text)
{
    const float y0 = y + 21.0f, y1 = y + 45.75f, right = p->right + 1.5f, x = p->x + 18.0f + pl_off(&p->line, y0);
    const s32 shadow = pl_row_shadow(p->s, 1);
    char t[24];
    float end;
    int thirds;

    row(p, y, y + p->open, PL_CHOSEN);
    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    end = figure(p, right, y0, ui_tr("PP"), t, 0.0f, 5.25f, p->s->on_ink, pl_mix(p->s->on_ink, 0x808890u, 0.5f), shadow);
    thirds = pl_text_fit(p->c, v->name, end - x - (fresh ? 40.0f : 6.0f), 6);
    pl_text(p->c, x, y0, v->name, p->s->on_ink, shadow, thirds);
    if (fresh) {
        pl_text(p->c, x + 9.0f + fx_text_w(p->c, v->name, UI_FONT_LARGE, thirds), y0, ui_tr("NEW"), p->rgb, shadow, 4);
    }
    pl_move_marks(p->c, p->x + 18.0f + pl_off(&p->line, y1), y1, v);
    figures(p, v, y1, 1, p->x + 80.0f + pl_off(&p->line, y1));
    (void)pl_para(p->c, &p->line, text, p->x + 30.0f, right, right, y + 69.0f, 16.5f, 3, p->s->on_ink, shadow);
}

static void draw_moves(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const int five = m->page == UI_SUM_FORGET, n = five ? 5 : 4, refused = five && m->refusal != NULL && m->refusal[0] != '\0';
    float y = PL_TOP;
    int i;

    for (i = 0; i < n; i++) {
        const int open = i == m->cur_move && m->move[i].there;
        const float h = i == m->cur_move ? p->open : p->rest;

        if (open) {
            draw_open(p, &m->move[i], y, i == 4, refused ? m->refusal : m->move[i].text);
        } else {
            draw_closed(p, &m->move[i], y, h, NULL, i == 4);
        }
        y += h;
        if (i < n - 1 && (five || (i != m->cur_move && i + 1 != m->cur_move))) {
            divide(p, y);
        }
    }
    for (i = 0, y = PL_TOP; i < n; i++) {
        const float h = i == m->cur_move ? p->open : p->rest;

        if (i == m->held_move && !five) {
            pl_band_frame(p->c, &p->line, p->x + 4.5f, p->end, y + 1.5f, y + h - 1.5f, 2.775f, MOVING);
        } else if (i == m->cur_move) {
            frame(p, y, y + h, refused ? NO_RGB : p->rgb);
        }
        y += h;
    }
}

/* One is picked to be forgotten: what goes, what comes, and the two answers. */
static void draw_question(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const UiPageButton *const b[2] = { &m->yes, &m->no };
    const int no = m->no.lit;
    float y = PL_TOP + 2.0f * p->rest;
    int i;

    draw_closed(p, &m->move[m->held_move], PL_TOP, p->rest, NULL, 0);
    draw_closed(p, &m->move[4], PL_TOP + p->rest, p->rest, NULL, 1);
    divide(p, PL_TOP + p->rest);
    divide(p, y);
    for (i = 0; i < 2; i++) {
        const int lit = i == no;
        const float h = lit ? p->open : p->rest, mid = y + h / 2.0f, x = p->x + (lit ? 28.5f : 16.5f) + pl_off(&p->line, mid);

        row(p, y, y + h, lit ? PL_CHOSEN : PL_REST);
        pl_text(p->c, x, mid, b[i]->label, pl_row_ink(p->s, lit), pl_row_shadow(p->s, lit), pl_text_fit(p->c, b[i]->label, p->right - x, lit ? 9 : 4));
        if (lit) {
            frame(p, y, y + h, p->rgb);
        }
        y += h;
    }
    row(p, y, p->foot, PL_NONE);
    divide(p, y);
}

/* ---- the ribbons ---- */

static void draw_ribbons(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const int first = first_ribbon(m);
    float y = PL_TOP;
    int i;

    for (i = 0; i < RIBBONS; i++) {
        const int n = first + i, there = n < m->n_ribbon, on = there && n == m->cur_ribbon;
        const float h = on ? p->open : p->rest, mid = on ? y + 21.0f : y + h / 2.0f, x = p->x + 19.5f + pl_off(&p->line, mid);

        row(p, y, y + h, !there ? PL_NONE : on ? PL_CHOSEN : PL_REST);
        if (there) {
            pl_text(p->c, x, mid, m->ribbon[n].name, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, m->ribbon[n].name, p->right - x, on ? 6 : 4));
        }
        if (on) {
            const char *text = m->ribbon[n].text;
            /* three lines have room in the next smaller letters */
            const int small = pl_para(p->c, &p->line, text, p->x + 22.5f, p->right, p->right + 1.5f, y + 46.5f, 18.0f, 4, PL_MEASURE, 0) > y + h;

            (void)pl_para(p->c, &p->line, text, p->x + 22.5f, p->right, p->right + 1.5f, y + (small ? 45.0f : 46.5f), small ? 13.5f : 18.0f, small ? 3 : 4, p->s->on_ink, pl_row_shadow(p->s, 1));
            frame(p, y, y + h, p->rgb);
        }
        y += h;
        if (i < RIBBONS - 1 && !on && n + 1 != m->cur_ribbon) {
            divide(p, y);
        }
    }
    if (m->n_ribbon == 0) {
        const float at = PL_TOP + p->rest * ((float)(RIBBONS / 2) + 0.5f);

        pl_text(p->c, p->x + 19.5f + pl_off(&p->line, at), at, ui_tr("No Ribbons yet."), p->s->dim, pl_row_shadow(p->s, 0), 4);
    }
    if (first > 0) {
        pl_arrow(p->c, p->right + 6.75f, PL_TOP + 6.75f, -1.0f, 3.75f, p->s->ink);
    }
    if (first + RIBBONS < m->n_ribbon) {
        pl_arrow(p->c, p->right + 6.75f, p->foot - 6.75f, 1.0f, 3.75f, p->s->ink);
    }
}

/* ---- the page ---- */

static void draw_egg(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const float mid = (PL_TOP + p->foot) / 2.0f;

    row(p, PL_TOP, p->foot, PL_REST);
    pl_text(p->c, p->x + 30.0f + pl_off(&p->line, mid - 60.0f), mid - 60.0f, m->egg_title, p->s->dim, p->shadow, 4);
    (void)pl_para(p->c, &p->line, m->egg_text, p->x + 30.0f, p->right - 16.5f, p->right, mid - 33.0f, 22.5f, 5, p->s->ink, p->shadow);
}

static void draw_page(const Page *p)
{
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
        if (asks(p->m)) {
            draw_question(p);
        } else {
            draw_moves(p);
        }
        break;
    }
}

static void spots(const Page *p)
{
    UiSummaryPage *m = p->m;
    const int n = m->page == UI_SUM_FORGET ? 5 : 4;
    float y = PL_TOP;
    int i;

    for (i = 0; i < 5; i++) {
        m->move[i].spot = k_nowhere;
    }
    for (i = 0; i < m->n_ribbon && i < UI_RIBBONS_MAX; i++) {
        m->ribbon[i].spot = k_nowhere;
    }
    m->yes.spot = m->no.spot = m->prev = m->next_mon = k_nowhere;
    if (asks(m)) {
        const float yes = PL_TOP + 2.0f * p->rest, no = yes + (m->no.lit ? p->rest : p->open);

        m->yes.spot = row_spot(p, yes, no);
        m->no.spot = row_spot(p, no, no + (m->no.lit ? p->open : p->rest));
    } else if (m->page == UI_SUM_MOVES || m->page == UI_SUM_FORGET) {
        for (i = 0; i < n; i++) {
            const float h = i == m->cur_move ? p->open : p->rest;

            m->move[i].spot = m->move[i].there ? row_spot(p, y, y + h) : k_nowhere;
            y += h;
        }
    } else if (m->page == UI_SUM_RIBBONS) {
        for (i = first_ribbon(m); i < m->n_ribbon && i < first_ribbon(m) + RIBBONS; i++) {
            const float h = i == m->cur_ribbon ? p->open : p->rest;

            m->ribbon[i].spot = row_spot(p, y, y + h);
            y += h;
        }
    }
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->ribbon_first = first_ribbon(m);
    m->ribbon_cols = 1;
}

void ho_summary(EidosUiCtx *c, UiSummaryPage *m)
{
    const Page p = page_at(c, m);
    FxPart part;

    m->apart = 1;
    pl_summary_who(c, m, &p.line, p.x, 112.5f);
    if (pl_part(c, &part, "horos summary", m->page, pl_summary_key(m), p.x, PL_TOP, (float)m->in.w, p.foot)) {
        draw_page(&p);
        fx_part_end(c, &part);
    }
    spots(&p);
    if (m->page == UI_SUM_FORGET) {
        pl_say(c, p.s, &p.line, (float)m->in.safe_l, p.x, m->prompt, p.foot);
    }
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    pl_summary_tabs(c, p.s, m, &p.line, 225.0f);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
