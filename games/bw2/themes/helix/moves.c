/*
 * games/bw2/themes/helix/moves.c -- the Move Reminder: the Pokemon stands at
 * the left, the moves are rows beside it with their numbers in lanes, and
 * the chosen one's words under them.  A move that has to go is the
 * summary's page.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define LINE_X 201.0f           /* the line on a page 640 dots wide        */
#define END_W 47.5f
#define NUMBER_W 52.5f
#define NUMBERS 3
#define UNDER_H 72.0f
#define ROW_LEAST 30.0f

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiMovesPage *m;
    PlLine line;
    float x, end, cut;          /* the line's place, the rows' end, where the numbers begin */
    float first, rest;          /* the first row, how high they are        */
    float under, foot;
    int rows;
    u32 rgb;
} Page;

static const UiSpot k_nowhere;

static Page page_at(EidosUiCtx *c, UiMovesPage *m)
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
    p.end = w - END_W - (float)m->in.safe_r - fmaxf(p.foot - 340.0f, 0.0f) * HE_LEAN / 2.0f;     /* a high page leans further out */
    p.cut = p.end - (float)NUMBERS * NUMBER_W;
    p.first = PL_TOP + HE_HEAD_H;
    p.under = p.foot - UNDER_H;
    p.rows = (int)((p.under - p.first) / ROW_LEAST);
    p.rows = p.rows > UI_MOVES_VIEW ? UI_MOVES_VIEW : p.rows;
    p.rest = (p.under - p.first) / (float)p.rows;
    return p;
}

static void draw_row(const Page *p, int i)
{
    const UiMovesPage *m = p->m;
    const int there = i < m->n, on = there && i == m->cur;
    const float y = p->first + (float)i * p->rest, mid = y + p->rest / 2.0f, off = pl_off(&p->line, mid), x = p->x + 16.5f + off;
    const u32 ink = pl_row_ink(p->s, on);
    const s32 shadow = pl_row_shadow(p->s, on);
    const UiPageMove *v = &m->row[i].move;
    char t[NUMBERS][16];
    int k;

    pl_band_row(p->c, p->s, &p->line, p->x, p->end, y, y + p->rest, !there ? PL_NONE : on ? PL_CHOSEN : PL_REST, p->rgb);
    if (!there) {
        return;
    }
    pl_move_marks(p->c, x, mid, v);
    pl_text(p->c, x + 76.5f, mid, v->name, ink, shadow, pl_text_fit(p->c, v->name, p->cut + off - x - 81.0f, 4));
    snprintf(t[2], sizeof t[2], "%d", v->maxpp);
    for (k = 0; k < NUMBERS; k++) {
        const char *const s = k == 2 ? t[2] : pl_move_figure(k == 0 ? v->power : v->accuracy, t[k]);

        pl_text(p->c, p->cut + ((float)k + 0.5f) * NUMBER_W + off - fx_text_w(p->c, s, UI_FONT_LARGE, 4) / 2.0f, mid, s, ink, shadow, 4);
    }
}

static void draw_list(const Page *p)
{
    const UiMovesPage *m = p->m;
    const char *const head[NUMBERS] = { ui_tr("POWER"), ui_tr("ACC."), ui_tr("PP") };
    const float top = PL_TOP + HE_HEAD_H / 2.0f, off = pl_off(&p->line, top), far_x = (float)m->in.w + p->foot * HE_LEAN;
    const s32 shadow = pl_row_shadow(p->s, 0);
    int i;

    pl_band_row(p->c, p->s, &p->line, p->x, p->end, PL_TOP, p->first, PL_NONE, 0);
    pl_text(p->c, p->x + 18.0f + off, top, ui_tr("MOVE"), p->s->dim, shadow, 3);
    for (i = 0; i < NUMBERS; i++) {
        const int thirds = pl_text_fit(p->c, head[i], NUMBER_W - 6.0f, 3);

        pl_text(p->c, p->cut + ((float)i + 0.5f) * NUMBER_W + off - fx_text_w(p->c, head[i], UI_FONT_LARGE, thirds) / 2.0f, top, head[i], p->s->dim, shadow, thirds);
    }
    for (i = 0; i < p->rows; i++) {
        draw_row(p, i);
    }
    for (i = 0; i < p->rows; i++) {
        const float y = p->first + (float)i * p->rest;

        pl_band(p->c, &p->line, p->x, p->end, y - 0.675f, y + 0.675f, p->s->dim, 255);
    }
    for (i = 0; i < NUMBERS; i++) {
        const float x = p->cut + (float)i * NUMBER_W;

        pl_band(p->c, &p->line, x - 0.6f, x + 0.6f, PL_TOP, p->under, p->s->dim, 255);
    }
    if (m->cur >= 0 && m->cur < m->n) {
        const float y = p->first + (float)m->cur * p->rest;

        pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end - 3.0f, y + 0.75f, y + p->rest - 0.75f, 2.775f, p->rgb);
    }
    pl_band_row(p->c, p->s, &p->line, p->x, p->end, p->under, p->foot, PL_REST, 0);
    if (m->cur >= 0 && m->cur < m->n) {
        const char *const text = m->row[m->cur].move.text;
        const float y = p->under + 16.5f, x = p->x + 18.0f, right = p->end - 12.0f, edge = (float)m->in.w;
        const int small = pl_para(p->c, &p->line, text, x, right, edge, y, 18.0f, 4, PL_MEASURE, 0) > p->foot + 4.5f;

        (void)pl_para(p->c, &p->line, text, x, right, edge, y, small ? 14.0f : 18.0f, small ? 3 : 4, p->s->ink, shadow);
    }
    pl_band(p->c, &p->line, p->x, p->end, p->under - 1.05f, p->under + 1.05f, p->s->edge, 255);
    pl_band(p->c, &p->line, p->end, far_x, PL_TOP, p->foot, p->s->ground, 255);
    pl_band_dots(p->c, &p->line, p->end, far_x, PL_TOP, p->foot, p->s->ground_dot, 255, 4.5f, 1.125f);
    pl_seam_here(p->c, p->s, &p->line, p->end, PL_TOP, p->foot, 0);
}

static void spots(const Page *p)
{
    UiMovesPage *m = p->m;
    UiSpot more[2] = { { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 }, { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 } };
    int i;

    for (i = 0; i < UI_MOVES_VIEW; i++) {
        const float y = p->first + (float)i * p->rest;

        m->row[i].move.spot = m->say.ask.n == 0 && i < m->n && i < p->rows ? pl_band_spot(&p->line, p->x, p->end, y, y + p->rest) : k_nowhere;
    }
    m->up = m->down = m->yes.spot = m->no.spot = m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->seen = p->rows;
    m->list = pl_band_spot(&p->line, p->x, p->end, PL_TOP, p->under);
    he_more(p->c, p->s, &p->line, p->end, p->foot, m->first > 0, m->first + m->n < m->total, more);
    m->up = more[0];
    m->down = more[1];
}

static u32 page_key(const Page *p)
{
    const UiMovesPage *m = p->m;
    const int v[7] = { m->first, m->n, m->total, m->cur, m->in.w, m->in.h, m->in.safe_r };
    u32 key = fx_key(0, v, sizeof v);
    int i;

    for (i = 0; i < m->n && i < UI_MOVES_VIEW; i++) {
        key = pl_move_key(key, &m->row[i].move);
    }
    return key;
}

/* While the game asks, only the move that it asks about stays bright. */
static void draw_veil(const Page *p)
{
    const u32 rgb = p->s->light ? p->s->ground : 0x06080Cu;
    const int alpha = p->s->light ? 158 : 128, on = p->m->cur;
    const float y = p->first + (float)on * p->rest;

    if (on < 0 || on >= p->rows) {
        return;
    }
    pl_band(p->c, &p->line, p->x, p->end, PL_TOP, y, rgb, alpha);
    pl_band(p->c, &p->line, p->x, p->end, y + p->rest, p->foot, rgb, alpha);
}

void he_moves(EidosUiCtx *c, UiMovesPage *m)
{
    static UiSummaryPage who;
    Page p;
    FxPart part;

    if (m->kind == UI_MOVES_FORGET) {
        pl_moves_forget(c, m, he_summary);
        return;
    }
    p = page_at(c, m);
    pl_moves_summary(m, &who);
    pl_summary_who(c, &who, &p.line, p.x, 0.0f);
    if (pl_part(c, &part, "helix moves", 0, page_key(&p), p.x + pl_off(&p.line, p.foot), PL_TOP, (float)m->in.w, p.foot)) {
        draw_list(&p);
        fx_part_end(c, &part);
    }
    spots(&p);
    if (m->say.ask.n > 0) {
        draw_veil(&p);
    }
    pl_say(c, p.s, &p.line, (float)m->in.safe_l, p.x, m->question, p.foot);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_say_over(c, &he_talk_shape, &m->in, &m->say, UNDER_H, p.rgb);
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_POKEMON, m->top.title);
    pl_bar_price(c, p.s, &m->in, &m->price);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
