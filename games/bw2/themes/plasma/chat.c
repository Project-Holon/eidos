/*
 * games/bw2/themes/plasma/chat.c -- the easy chat: what is written at the
 * left of the page's line, what can be chosen at its right.
 */
#include <math.h>
#include <string.h>

#include "aside.h"

#define TINT    0x2090B8u       /* the easy chat's colour */
#define LINE_H  36.0f
#define PLACE_W 74.0f           /* an empty place */

static float piece_w(EidosUiCtx *c, const UiWordsPiece *q, int thirds)
{
    const float w = q->picture != NULL ? (float)q->picture->w : fx_text_w(c, q->text, UI_FONT_LARGE, thirds);

    return q->place < 0 ? w : fmaxf(w + 14.0f, PLACE_W);
}

static void draw_left(const PlAside *p, UiWordsPage *m)
{
    const float left = (float)p->in->safe_l + 14.0f, y0 = PL_TOP, y1 = p->upright ? p->top : p->foot, y = p->upright ? y0 + 84.0f : (y0 + y1) / 2.0f;
    float end = (float)p->in->w - 14.0f, wide[2], x[2] = { left, left };
    char line[4][PL_LINE];
    int i, n, thirds = 4;

    if (p->upright) {
        const FxPoint q[4] = { { 0.0f, y0 }, { (float)p->in->w, y0 }, { (float)p->in->w, y1 }, { 0.0f, y1 } };

        pl_shade(p->c, q, 4, p->s->row_top, p->s->row_low);
    } else {
        pl_slab(p->c, p->s, &p->line, p->x, y0, y1, 0, 0);
        /* (the line may be bent: the words keep left of the place where it comes nearest) */
        end = p->x + pl_off(&p->line, y1) - 12.0f;
        for (i = (int)y0; (float)i < y1; i++) {
            end = fminf(end, p->x + pl_off(&p->line, (float)i) - 12.0f);
        }
    }
    n = pl_lines(p->c, m->prompt, end - left, 3, 4, line);
    for (i = 0; i < n; i++) {
        pl_text(p->c, left, y0 + 16.0f + 15.0f * (float)i, line[i], p->s->ink, pl_row_shadow(p->s, 0), 3);
    }
    do {
        wide[0] = wide[1] = 0.0f;
        for (i = 0; i < m->n_piece; i++) {
            wide[m->piece[i].line & 1] += piece_w(p->c, &m->piece[i], thirds) + 3.0f;
        }
    } while (fmaxf(wide[0], wide[1]) > end - left && --thirds >= 3);
    thirds = ui_max(thirds, 3);
    for (i = 0; i < m->n_piece; i++) {
        UiWordsPiece *q = &m->piece[i];
        const int l = q->line & 1, chosen = q->place >= 0 && q->place == m->place;
        const float w = piece_w(p->c, q, thirds), at = y + LINE_H * (float)l;

        q->spot = pl_aside_nowhere;
        if (q->place >= 0) {
            pl_box(p->c, x[l], at - 13.0f, x[l] + w, at + 13.0f, chosen ? TINT : p->s->edge, 255);
            pl_box(p->c, x[l] + 2.0f, at - 11.0f, x[l] + w - 2.0f, at + 11.0f, chosen ? p->s->row_top : p->s->row_low, 255);
            q->spot.r = ui_rect((int)x[l], (int)at - 13, (int)w, 26);
        }
        if (q->picture != NULL) {
            fx_image(p->c, floorf(x[l] + (w - (float)q->picture->w) / 2.0f), floorf(at - (float)q->picture->h / 2.0f), q->picture, 3, 255, 0, 0);
        } else {
            pl_text(p->c, x[l] + (q->place >= 0 ? 7.0f : 0.0f), at, q->text, p->s->ink, pl_row_shadow(p->s, 0), thirds);
        }
        x[l] += w + 3.0f;
    }
}

/* Cell i of a table `cols` wide: its spot, its words or its picture. */
static UiSpot cell(const PlAside *p, int i, int cols, float y0, float h, const char *t, const UiImage *im, int chosen, int off, int middle, u32 rgb)
{
    const float y = y0 + h * (float)(i / cols), mid = y + h / 2.0f, off_x = pl_off(&p->line, mid), from = p->upright ? -off_x : p->x;
    const float w = ((float)p->in->w - from - off_x) / (float)cols, x0 = from + w * (float)(i % cols), left = i % cols == 0 ? pl_aside_words_at(p, mid) : x0 + off_x + 12.0f;
    const float room = x0 + off_x + w - 2.0f - left;
    const UiSpot s = pl_aside_row(p, i % cols == 0 ? p->x : x0, i % cols == cols - 1 ? 0.0f : x0 + w, y, y + h, chosen, off, rgb);

    if (im != NULL) {
        fx_image(p->c, floorf(left + (room - (float)im->w) / 2.0f), floorf(mid - (float)im->h / 2.0f), im, 3, 255, 0, 0);
    } else {
        /* (a letter in the middle of its key: every one in the same size, the first of a row too) */
        const float wide = fx_text_w(p->c, t, UI_FONT_LARGE, 4), at = middle ? fmaxf(x0 + off_x + (w - wide) / 2.0f, left - 4.0f) : left;

        pl_aside_words(p, at, mid, t, chosen, off, middle ? wide + 1.0f : room, 4);
    }
    return s;
}

/* The messages registered, or what to do with the chosen one. */
static void draw_kept(const PlAside *p, UiWordsPage *m)
{
    static const u32 k_rgb[3] = { GREEN, TINT, WRONG };
    const int n = m->n_answer > 0 ? m->n_answer : m->n;
    const float h = 50.0f;
    int i;

    for (i = 0; i < n; i++) {
        if (m->n_answer > 0) {
            m->answer[i].spot = cell(p, i, 1, p->top, h, m->answer[i].label, NULL, i == m->answer_cur, 0, 0, k_rgb[i]);
        } else {
            m->item[i].spot = cell(p, i, 1, p->top, h, m->item[i].label, NULL, i == m->cur, 0, 0, TINT);
        }
    }
    pl_aside_rest(p, p->top + h * (float)n);
    if (m->n_answer == 0) {
        m->list = pl_aside_rail(p, p->top, h * (float)UI_WORDS_ROWS, m->first, m->n, m->total);
    }
}

static void draw_menu(const PlAside *p, UiWordsPage *m)
{
    const float h = fminf(48.0f, (p->foot - p->top) / (float)(m->n_type + 2));
    int i;

    for (i = 0; i < m->n_type; i++) {
        m->kind[i].spot = cell(p, i, 1, p->top, h, m->kind[i].label, NULL, 0, 0, 0, TINT);
        if (i == m->type) {
            pl_star(p->c, p->right - 10.0f, p->top + h * ((float)i + 0.5f), 7.0f, GREEN);
        }
    }
    m->confirm.spot = cell(p, i, 1, p->top, h, m->confirm.label, NULL, m->button == 0, !m->confirm.on, 0, GREEN);
    m->quit.spot = cell(p, i + 1, 1, p->top, h, m->quit.label, NULL, m->button == 1, 0, 0, WRONG);
    pl_aside_rest(p, p->top + h * (float)(m->n_type + 2));
}

static void draw_letters(const PlAside *p, UiWordsPage *m)
{
    const int cols = ui_max(m->columns, 1);
    const float h = 40.0f, y = p->top + 3.0f * h;
    int i, at;

    for (at = 0; at < 3 * cols; at++) {
        for (i = 0; i < m->n_key && m->key[i].y * cols + m->key[i].x != at; i++) {
        }
        if (i < m->n_key) {
            m->key[i].spot = cell(p, at, cols, p->top, h, m->key[i].label, NULL, i == m->cur, 0, 1, TINT);
        } else {
            (void)cell(p, at, cols, p->top, h, "", NULL, 0, 1, 0, TINT);
        }
    }
    m->show.spot = cell(p, 0, 2, y, 38.0f, m->show.label, NULL, m->side == 0, !m->show.on, 0, TINT);
    m->erase.spot = cell(p, 1, 2, y, 38.0f, m->erase.label, NULL, m->side == 1, !m->erase.on, 0, WRONG);
    pl_aside_rest(p, y + 38.0f);
    pl_aside_words(p, pl_aside_words_at(p, y + 60.0f), y + 60.0f, m->typed, 0, 0, 160.0f, 6);
    pl_aside_words_right(p, p->right, y + 60.0f, m->found, p->s->ink, 0, 160.0f, 3);
}

void pl_chat(EidosUiCtx *c, int leans, UiWordsPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.46f);
    int i;

    for (i = 0; i < UI_WORDS_TYPES; i++) {
        m->kind[i].spot = pl_aside_nowhere;
    }
    for (i = 0; i < UI_WORDS_GROUPS; i++) {
        m->group[i].spot = pl_aside_nowhere;
    }
    for (i = 0; i < UI_WORDS_LIST; i++) {
        m->item[i].spot = pl_aside_nowhere;
    }
    for (i = 0; i < 3; i++) {
        m->answer[i].spot = pl_aside_nowhere;
    }
    m->confirm.spot = m->quit.spot = m->show.spot = m->erase.spot = m->prev = m->next = m->list = pl_aside_nowhere;
    draw_left(&p, m);
    if (m->step == UI_WORDS_LINE) {
        draw_menu(&p, m);
    } else if (m->step == UI_WORDS_LETTER) {
        draw_letters(&p, m);
    } else if (m->step == UI_WORDS_KEPT) {
        draw_kept(&p, m);
    } else {
        const int groups = m->step == UI_WORDS_GROUP, n = groups ? UI_WORDS_GROUPS : m->n, cols = groups ? 3 : 2;
        const float h = fminf(groups ? 60.0f : 44.0f, (p.foot - p.top) / (groups ? 4.0f : 6.0f));

        for (i = 0; i < n; i++) {
            if (groups) {
                m->group[i].spot = cell(&p, i, cols, p.top, h, m->group[i].label, NULL, i == m->cur, !m->group[i].on, 0, TINT);
            } else {
                m->item[i].spot = cell(&p, i, cols, p.top, h, m->item[i].label, m->item[i].picture, i == m->cur, 0, 0, TINT);
            }
        }
        if (n % cols != 0) {
            (void)cell(&p, n, cols, p.top, h, "", NULL, 0, 1, 0, TINT);
        }
        pl_aside_rest(&p, p.top + h * (float)((n + cols - 1) / cols));
        if (!groups) {
            m->list = pl_aside_rail(&p, p.top, h * 6.0f, m->first, m->n, m->total);
        }
    }
    if (p.upright) {
        pl_box(c, 0.0f, p.foot, (float)m->in.w, (float)m->in.h, p.s->row_low, 255);
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
}
