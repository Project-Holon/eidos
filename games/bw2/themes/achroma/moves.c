/*
 * games/bw2/themes/achroma/moves.c -- the Move Reminder, and the move that
 * has to go in a battle: the Pokemon over the question, its moves on the
 * paper, and what the chosen one does under them.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"

#define PAPER_X 172.0f
#define STRIP_Y 238.0f
#define FIRST_ROW 47.0f
#define NEW_ROW 197.0f          /* the move that wants a place, under the four */
#define FACTS_Y 218.0f
#define ROWS 5

typedef struct Places {
    float step;                 /* from row to row */
    float facts;                /* the dark panel's top */
    int rows;
} Places;

/* A taller canvas has more rows, the large bar at the foot takes a little from each. */
static Places places(const UiMovesPage *m)
{
    const int tall = m->in.h > 372, large = m->in.large_bars && !tall;
    Places q = { large ? 34.0f : 36.0f, large ? FACTS_Y - 10.0f : FACTS_Y, ROWS };

    if (tall && m->kind == UI_MOVES_REMIND) {
        const int foot = AC_FOOT_H(m->in.large_bars) - AC_FOOT_H(0);

        q.rows = (int)((float)(m->in.h - 360 - foot) / q.step) + ROWS;
        q.rows = q.rows > UI_MOVES_VIEW ? UI_MOVES_VIEW : q.rows;
        q.facts += (float)(q.rows - ROWS) * q.step;
    }
    return q;
}

static void rule(EidosUiCtx *c, const AcSheet *s, float y, float off, float right, u32 rgb)
{
    const FxPoint p[4] = { { ac_edge(s, y) + off, y }, { right, y }, { right, y + 1.0f }, { ac_edge(s, y + 1.0f) + off, y + 1.0f } };

    ac_shape(c, p, 4, rgb, rgb, 255, 0);
}

/* The moves it knows, in one row at the panel's foot. */
static void draw_known(EidosUiCtx *c, const AcSheet *s, const UiMovesPage *m, float y)
{
    const float right = (float)(m->in.w - m->in.safe_r - 8), x0 = ac_edge(s, y + 23.0f) + 16.0f, wide = (right - x0) / 4.0f;
    int i;

    rule(c, s, y, 16.0f, right, 0x707070u);
    ac_text(c, ac_edge(s, y + 9.0f) + 16.0f, y + 3.0f, m->known_label, 0xA8B8D8u, s->light, UI_FONT_LARGE, 3);
    for (i = 0; i < 4; i++) {
        const UiPageMove *v = &m->known[i];
        const float x = x0 + (float)i * wide, a = y + 16.0f, b = y + 28.0f, over = (b - a) * AC_LEAN;
        const FxPoint tick[4] = { { x + over, a }, { x + 6.0f + over, a }, { x + 6.0f, b }, { x, b } };
        const u32 rgb = v->there ? ac_type_rgb(v->type) : 0;
        int thirds;

        if (!v->there) {
            continue;
        }
        thirds = ac_size_for(c, v->name, wide - 16.0f, 3);
        ac_shape(c, tick, 4, rgb, ac_mix(rgb, 0u, 0.22f), 255, 0);
        ac_text(c, x + 14.0f, y + (thirds == 3 ? 17.0f : 19.0f), v->name, AC_WHITE, s->light, UI_FONT_LARGE, thirds);
    }
}

static void draw_rows(EidosUiCtx *c, const AcSheet *s, UiMovesPage *m, const Places *q)
{
    const float right = (float)(m->in.w - m->in.safe_r - 8);
    int i;

    for (i = 0; i < m->n && i < q->rows; i++) {
        UiMovesRow *r = &m->row[i];
        const float y = r->is_new ? q->facts - (FACTS_Y - NEW_ROW) : FIRST_ROW + (float)i * q->step;
        const AcMoveRow k = { &r->move, y, i == m->cur || i == m->held ? AC_RUN(i == m->cur ? m->cur_age : UI_NEVER) : 0.0f, 0, r->is_new };

        if (r->is_new) {
            rule(c, s, y - 24.0f, 9.0f, right + 2.0f, 0x909088u);
        }
        ac_move_row(c, s, &m->in, &k);
    }
    if (m->first > 0) {
        ac_arrow(c, right - 28.0f, 28.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + q->rows < m->total) {
        ac_arrow(c, right - 28.0f, q->facts - 5.0f, 4.0f, 1, 0x606060u);
    }
}

/* Where the list and its two arrows are, for the pointer. */
static void list_spots(UiMovesPage *m, const AcSheet *s, const Places *q)
{
    const int right = m->in.w - m->in.safe_r;

    memset(&m->up, 0, sizeof m->up);
    memset(&m->down, 0, sizeof m->down);
    m->list.r.x = (int)ac_edge(s, q->facts);
    m->list.r.y = AC_BAR_H(m->in.large_bars);
    m->list.r.w = m->in.w - m->list.r.x;
    m->list.r.h = (int)q->facts - m->list.r.y;
    m->list.lean_l = m->list.lean_r = 0.0f;
    if (m->first > 0) {
        m->up.r.x = right - 48;
        m->up.r.y = m->list.r.y;
        m->up.r.w = 24;
        m->up.r.h = 10;
    }
    if (m->first + q->rows < m->total) {
        m->down.r.x = right - 48;
        m->down.r.y = (int)q->facts - 10;
        m->down.r.w = 24;
        m->down.r.h = 10;
    }
}

void ac_moves(EidosUiCtx *c, UiMovesPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, asked = m->yes.shown;
    const u32 word = light ? 0xE02020u : 0x1090E0u, rgb = light ? 0xB81010u : 0x1090E0u;
    const int speaks = m->say.said.text != NULL || m->say.words[0] != '\0';
    const int known = m->kind == UI_MOVES_REMIND && m->known_label[0] != '\0';
    const AcSheet s = ac_page_sheet(&m->in, PAPER_X, rgb);
    const float strip = STRIP_Y - (m->in.large_bars && m->in.h < 372 ? 15.0f : 0.0f), at = 104.0f + (float)(m->in.w - 640) / 2.0f;
    const Places q = places(m);
    AcMoveFacts f = { NULL, m->power_label, m->accuracy_label, m->refusal, q.facts, 9.0f, 30.0f, 20.0f, 4 };
    FxPart part;
    u32 key;
    int i;

    key = fx_key(fx_key(0, &light, sizeof light), &m->in.large_bars, sizeof m->in.large_bars);
    if (fx_part_begin(c, &part, "moves ground", key, 0, 0, m->in.w, m->in.h)) {
        ac_mon_side(c, &m->in, strip, light);
        fx_part_end(c, &part);
    }
    ac_mon_asks(c, &m->in, &s, &m->mon, strip, speaks ? "" : m->question);      /* the game's words would cut it in half */
    ac_mon_shadow(c, &m->mon, at, strip - 7.0f, m->mon_age);
    if (fx_part_begin(c, &part, "moves paper", key, 0, 0, m->in.w, m->in.h)) {
        ac_sheet(c, &s, &ac_paper);
        fx_part_end(c, &part);
    }
    ac_page_all(&m->in, &m->panel);
    for (i = 0; i < UI_MOVES_VIEW; i++) {
        memset(&m->row[i].move.spot, 0, sizeof m->row[i].move.spot);
    }
    memset(&m->yes.spot, 0, sizeof m->yes.spot);
    memset(&m->no.spot, 0, sizeof m->no.spot);
    m->seen = q.rows;
    i = asked && m->held >= 0 ? m->held : m->cur;
    if (i >= 0 && i < m->n && i < q.rows) {
        f.move = &m->row[i].move;
    }
    if (speaks) {               /* clear of the strip's shadow */
        f.words = 28.0f;
        f.step = 17.0f;
    }
    if (known) {
        f.max = 3;
    } else if (asked) {
        f.max = 2;
    }
    draw_rows(c, &s, m, &q);
    ac_move_facts(c, &s, &m->in, &f);
    if (known) {
        draw_known(c, &s, m, q.facts + 90.0f);
    }
    if (asked) {
        UiPageButton *const b[2] = { &m->yes, &m->no };
        const int lit = m->yes.lit;

        m->yes.lit = lit || !m->no.lit;         /* A presses it */
        ac_pair(c, &s, &m->in, ac_foot_row(&m->in, 317.0f), b, rgb);
        m->yes.lit = lit;
    }
    ac_mon(c, &m->mon, at, strip - 7.0f, m->mon_age);
    list_spots(m, &s, &q);
    ac_page_top(c, &m->in, &m->top, rgb, word);
    ac_say(c, &m->in, &m->say, rgb);
    ac_hints(c, &m->in, &m->hints, rgb, light);
}
