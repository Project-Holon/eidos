/*
 * games/bw2/themes/horos/moves.c -- the Move Reminder: the Pokemon stands at
 * the left, the chosen move is the open row at the line's point.  A move
 * that has to go is the summary's page.
 */
#include <math.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define ROW_LEAST 34.0f         /* a closed row                            */
#define FAR 150.0f

typedef struct Page {
    UiMovesPage *m;
    HoMoves q;
    PlLine line;
    float foot;
    float open, rest;           /* how high the open row is, the others    */
    int rows, asks;
} Page;

static const UiSpot k_nowhere;

static int chosen_answer(const UiAnswers *a)
{
    return a->cur > 0 && a->cur < a->n ? a->cur : 0;
}

static Page page_at(EidosUiCtx *c, UiMovesPage *m)
{
    const float w = (float)m->in.w, h = (float)(m->in.h - pl_foot_h(&m->in)) - PL_TOP;
    float mid;
    Page p;

    p.m = m;
    p.foot = PL_TOP + h;
    p.asks = m->say.ask.n > 0;
    if (p.asks) {
        p.rows = 1;
        p.rest = HO_MOVE_REST;
        p.open = 2.0f * HO_MOVE_REST;
        mid = PL_TOP + (float)(1 + chosen_answer(&m->say.ask)) * p.rest + p.open / 2.0f;
    } else {
        p.open = HO_MOVE_H;
        p.rows = 1 + (int)((h - p.open) / ROW_LEAST);
        p.rows = p.rows > UI_MOVES_VIEW ? UI_MOVES_VIEW : p.rows;
        p.rest = (h - p.open) / (float)(p.rows - 1);
        mid = PL_TOP + (float)(m->cur > 0 ? m->cur : 0) * p.rest + p.open / 2.0f;
    }
    p.line = pl_line(0, mid);
    p.q = (HoMoves){ c, pl_set(m->in.look), NULL, HO_MOVES_X - fmaxf(0.0f, 640.0f - w), w + FAR, w - (float)m->in.safe_r - 13.5f,
                     pl_entry_rgb(UI_ENTRY_POKEMON), m->power_label, m->accuracy_label };
    return p;
}

static UiSpot row_spot(const Page *p, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, p->q.x, (float)p->m->in.w - pl_off(&p->line, y0), y0, y1);

    s.lean_r = 0.0f;
    return s;
}

static void divide(const Page *p, float y)
{
    pl_band(p->q.c, &p->line, p->q.x, p->q.end, y - 0.675f, y + 0.675f, p->q.s->dim, 255);
}

static void frame(const Page *p, float y0, float y1)
{
    pl_band_frame(p->q.c, &p->line, p->q.x + 3.75f, p->q.end, y0 + 0.75f, y1 - 0.75f, 2.775f, p->q.rgb);
}

static void draw_list(const Page *p)
{
    static const UiPageMove none;
    const UiMovesPage *m = p->m;
    float y = PL_TOP;
    int i;

    for (i = 0; i < p->rows; i++) {
        const int open = i == m->cur && i < m->n;
        const float h = open ? p->open : i + 1 == p->rows ? p->foot - y : p->rest;

        if (open) {
            ho_move_open(&p->q, &m->row[i].move, y, h, 0, m->row[i].move.text);
            frame(p, y, y + h);
        } else {
            ho_move_short(&p->q, i < m->n ? &m->row[i].move : &none, y, h);
        }
        if (i > 0 && !open && i - 1 != m->cur) {
            divide(p, y);
        }
        y += h;
    }
    if (m->first > 0) {
        pl_arrow(p->q.c, p->q.right + 6.75f, PL_TOP + 6.75f, -1.0f, 3.75f, pl_row_ink(p->q.s, m->cur == 0));
    }
    if (m->first + m->n < m->total) {
        pl_arrow(p->q.c, p->q.right + 6.75f, p->foot - 6.75f, 1.0f, 3.75f, pl_row_ink(p->q.s, m->cur == m->n - 1));
    }
}

/* The game asks about the chosen one: it stands over the answers. */
static void draw_question(const Page *p)
{
    const UiMovesPage *m = p->m;
    const UiAnswers *a = &m->say.ask;
    const HoMoves *q = &p->q;
    const int on = chosen_answer(a);
    float y = PL_TOP + p->rest;
    int i;

    if (m->cur >= 0 && m->cur < m->n) {
        ho_move_closed(q, &m->row[m->cur].move, PL_TOP, p->rest, 0);
    } else {
        pl_band_row(q->c, q->s, &p->line, q->x, q->end, PL_TOP, y, PL_NONE, 0);
    }
    divide(p, y);
    for (i = 0; i < a->n; i++) {
        const int lit = i == on;
        const float h = lit ? p->open : p->rest, mid = y + h / 2.0f, x = q->x + (lit ? 28.5f : 16.5f) + pl_off(&p->line, mid);

        pl_band_row(q->c, q->s, &p->line, q->x, q->end, y, y + h, lit ? PL_CHOSEN : PL_REST, q->rgb);
        pl_text(q->c, x, mid, a->label[i], pl_row_ink(q->s, lit), pl_row_shadow(q->s, lit), pl_text_fit(q->c, a->label[i], q->right - x, lit ? 9 : 4));
        if (lit) {
            frame(p, y, y + h);
        }
        y += h;
    }
    pl_band_row(q->c, q->s, &p->line, q->x, q->end, y, p->foot, PL_NONE, 0);
    divide(p, y);
}

/* What is said, in the piece under the Pokemon. */
static void draw_words(const Page *p)
{
    UiMovesPage *m = p->m;
    const HoMoves *q = &p->q;
    const float left = (float)m->in.safe_l + 13.5f;
    const char *const own = m->say.words != NULL && m->say.words[0] != '\0' ? m->say.words : m->question;
    PlWords words;
    float y;

    m->say.top = m->in.h;
    if (m->say.said.text == NULL && own == m->question) {
        pl_say(q->c, q->s, &p->line, (float)m->in.safe_l, q->x, own, p->foot);
        return;
    }
    pl_words(q->c, &m->say.said, own, q->x + pl_off(&p->line, p->foot - 24.0f) - 12.0f - left, &words);
    y = p->foot - pl_words_h(&words);
    pl_slab(q->c, q->s, &p->line, q->x, y, p->foot, 0, 0);
    pl_words_draw(q->c, q->s, &words, left, y);
    if (m->say.said.text != NULL && m->say.said.more) {
        pl_arrow(q->c, q->x + pl_off(&p->line, p->foot - 9.0f) - 15.0f, p->foot - 9.0f, 1.0f, 3.75f, q->s->accent);
    }
    m->say.top = (int)y;
}

static void spots(const Page *p)
{
    UiMovesPage *m = p->m;
    UiAnswers *a = &m->say.ask;
    float y = PL_TOP;
    int i;

    for (i = 0; i < UI_MOVES_VIEW; i++) {
        m->row[i].move.spot = k_nowhere;
    }
    memset(a->spot, 0, sizeof a->spot);
    m->up = m->down = m->list = m->yes.spot = m->no.spot = a->up = a->down = a->panel = m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    if (p->asks) {
        y += p->rest;
        for (i = 0; i < a->n; i++) {
            const float h = i == chosen_answer(a) ? p->open : p->rest;

            a->spot[i] = row_spot(p, y, y + h);
            y += h;
        }
        return;
    }
    m->seen = p->rows;
    for (i = 0; i < m->n && i < p->rows; i++) {
        const float h = i == m->cur ? p->open : p->rest;

        m->row[i].move.spot = row_spot(p, y, y + h);
        y += h;
    }
    m->list = row_spot(p, PL_TOP, p->foot);
    if (m->first > 0) {
        m->up.r = (EidosUiRect){ (int)p->q.right - 3, (int)PL_TOP, 20, 15 };
    }
    if (m->first + m->n < m->total) {
        m->down.r = (EidosUiRect){ (int)p->q.right - 3, (int)p->foot - 15, 20, 15 };
    }
}

static u32 page_key(const Page *p)
{
    const UiMovesPage *m = p->m;
    const UiAnswers *a = &m->say.ask;
    const int v[9] = { m->first, m->n, m->total, m->cur, a->n, a->cur, m->in.w, m->in.h, m->in.safe_r };
    u32 key = fx_key_text(fx_key_text(fx_key(0, v, sizeof v), m->power_label), m->accuracy_label);
    int i;

    for (i = 0; i < m->n && i < UI_MOVES_VIEW; i++) {
        key = pl_move_key(key, &m->row[i].move);
    }
    for (i = 0; i < a->n; i++) {
        key = fx_key_text(key, a->label[i]);
    }
    return key;
}

void ho_moves(EidosUiCtx *c, UiMovesPage *m)
{
    static UiSummaryPage who;
    Page p;
    FxPart part;

    if (m->kind == UI_MOVES_FORGET) {
        pl_moves_forget(c, m, ho_summary);
        return;
    }
    p = page_at(c, m);
    p.q.line = &p.line;
    pl_moves_summary(m, &who);
    pl_summary_who(c, &who, &p.line, p.q.x, 0.0f);
    if (pl_part(c, &part, "horos moves", p.asks, page_key(&p), p.q.x, PL_TOP, (float)m->in.w, p.foot)) {
        if (p.asks) {
            draw_question(&p);
        } else {
            draw_list(&p);
        }
        fx_part_end(c, &part);
    }
    spots(&p);
    draw_words(&p);
    pl_seam(c, p.q.s, &p.line, p.q.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.q.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_POKEMON, m->top.title);
    pl_bar_price(c, p.q.s, &m->in, &m->price);
    pl_hints(c, &m->in, &m->hints, p.q.s->accent);
}
