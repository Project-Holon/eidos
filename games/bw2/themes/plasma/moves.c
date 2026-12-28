/*
 * games/bw2/themes/plasma/moves.c -- the list of moves as a summary, the
 * same for Horos and Helix.
 */
#include <string.h>

#include "plasma.h"

void pl_moves_summary(const UiMovesPage *m, UiSummaryPage *q)
{
    int i, n = 0;

    memset(q, 0, sizeof *q);
    q->in = m->in;
    q->top = m->top;
    q->page = UI_SUM_FORGET;
    q->hot_tab = -1;
    q->mon = m->mon;
    q->mon_age = m->mon_age;
    q->front = m->front;
    q->front_ox = m->front_ox;
    q->front_oy = m->front_oy;
    q->type1 = m->type1;
    q->type2 = m->type2;
    q->power_label = m->power_label;
    q->accuracy_label = m->accuracy_label;
    q->refusal = m->refusal;
    q->prompt = m->question;
    q->cur_move = q->held_move = -1;
    q->cur_age = m->cur_age;
    for (i = 0; m->kind == UI_MOVES_FORGET && i < m->n && i < 5; i++) {
        const int to = m->row[i].is_new ? 4 : n++;

        if (to > 4) {
            break;
        }
        q->move[to] = m->row[i].move;
        q->cur_move = i == m->cur ? to : q->cur_move;
        q->held_move = i == m->held && m->yes.shown ? to : q->held_move;
    }
    q->yes = m->yes;
    q->no = m->no;
    q->hints = m->hints;
}

void pl_moves_forget(EidosUiCtx *c, UiMovesPage *m, void (*summary)(EidosUiCtx *c, UiSummaryPage *m))
{
    static UiSummaryPage q;
    int i, n = 0;

    pl_moves_summary(m, &q);
    summary(c, &q);
    for (i = 0; i < m->n && i < 5; i++) {
        const int from = m->row[i].is_new ? 4 : n++;

        if (from <= 4) {
            m->row[i].move.spot = q.move[from].spot;
        }
    }
    m->yes.spot = q.yes.spot;
    m->no.spot = q.no.spot;
    m->hints = q.hints;
    m->panel = q.panel;
    m->seen = 5;
}
