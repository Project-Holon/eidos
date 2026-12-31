/*
 * games/bw2/themes/achroma/chat.c -- the easy chat: what is written on the
 * black, what can be chosen on the paper.
 */
#include <math.h>
#include <string.h>

#include "aside.h"

#define TINT    0x30B8D8u       /* the easy chat's colour */
#define LINE_H  34.0f
#define PLACE_W 74.0f           /* an empty place */

static float piece_w(EidosUiCtx *c, const UiWordsPiece *q, int thirds)
{
    const float w = q->picture != NULL ? (float)q->picture->w : fx_text_w(c, q->text, UI_FONT_LARGE, thirds);

    return q->place < 0 ? w : fmaxf(w + 14.0f, PLACE_W);
}

/* The sentence, its two lines from row `y` on. */
static void draw_line(const AcAside *p, UiWordsPage *m, float left, float end, float y)
{
    float wide[2] = { 0.0f, 0.0f }, x[2] = { left, left };
    int i, thirds = 4;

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

        q->spot = ac_aside_nowhere;
        if (q->place >= 0) {
            ac_box(p->c, (int)x[l] - 1, (int)at - 5, (int)w + 2, 26, chosen ? TINT : 0x707070u);
            ac_box(p->c, (int)x[l] + 1, (int)at - 3, (int)w - 2, 22, 0x303438u);
            q->spot.r = ui_rect((int)x[l], (int)at - 5, (int)w, 26);
        }
        if (q->picture != NULL) {
            fx_image(p->c, floorf(x[l] + (w - (float)q->picture->w) / 2.0f), floorf(at + 8.0f - (float)q->picture->h / 2.0f), q->picture, 3, 255, 0, 0);
        } else {
            ac_text(p->c, x[l] + (q->place >= 0 ? 7.0f : 0.0f), at, q->text, AC_WHITE, p->light && q->place < 0, UI_FONT_LARGE, thirds);
        }
        x[l] += w + 3.0f;
    }
}

static UiSpot card_in(const AcAside *p, float x0, float x1, float y, float h, const char *t, const UiImage *im, int chosen, int off, int last, u32 rgb, int thirds)
{
    AcAsideCard q = { x0, x1, y, h, rgb, chosen, off, last };
    const UiSpot s = ac_aside_card(p, &q);

    if (im != NULL) {
        fx_image(p->c, floorf((x0 + x1 - (float)im->w) / 2.0f), floorf(y + (h - (float)im->h) / 2.0f), im, 3, 255, 0, 0);
    } else {
        (void)ac_aside_on_card(p, &q, x0 + 15.0f, y + h / 2.0f, t, AC_WHITE, x1 - x0 - 24.0f, thirds);
    }
    return s;
}

static UiSpot card(const AcAside *p, float x0, float x1, float y, float h, const char *t, const UiImage *im, int chosen, int off, int last, u32 rgb)
{
    return card_in(p, x0, x1, y, h, t, im, chosen, off, last, rgb, 4);
}

static void cell(const AcAside *p, int i, int cols, float step, float *x0, float *x1, float *y);

/* The messages registered, or what to do with the chosen one. */
static void draw_kept(const AcAside *p, UiWordsPage *m)
{
    static const u32 k_rgb[3] = { AC_GREEN, TINT, 0xF06060u };
    float x0, x1, y;
    int i;

    for (i = 0; i < m->n_answer; i++) {
        cell(p, i, 1, 50.0f, &x0, &x1, &y);
        m->answer[i].spot = card(p, x0, x1, y, 44.0f, m->answer[i].label, NULL, i == m->answer_cur, 0, 1, k_rgb[i]);
    }
    for (i = 0; i < m->n && m->n_answer == 0; i++) {
        cell(p, i, 1, 46.0f, &x0, &x1, &y);
        m->item[i].spot = card(p, x0, x1, y, 40.0f, m->item[i].label, NULL, i == m->cur, 0, 1, TINT);
    }
    if (m->n_answer == 0) {
        m->list = ac_aside_rail(p, p->first, 46.0f * (float)UI_WORDS_ROWS - 6.0f, m->first, m->n, m->total);
    }
}

/* `cols` cards in a row, `rows` of them: cell i. */
static void cell(const AcAside *p, int i, int cols, float step, float *x0, float *x1, float *y)
{
    const float at = p->first + step * (float)(i / cols), left = ac_aside_left_of(p, at + step / 2.0f) + 11.0f, w = (p->right - left - 6.0f * (float)(cols - 1)) / (float)cols;

    *y = at;
    *x0 = left + (w + 6.0f) * (float)(i % cols);
    *x1 = i % cols == cols - 1 ? p->right : *x0 + w;
}

static void draw_menu(const AcAside *p, UiWordsPage *m)
{
    const int rows = m->n_type + 2;
    const float step = fminf(48.0f, (p->top - 8.0f - p->first) / (float)rows);
    float x0, x1, y;
    int i;

    for (i = 0; i < m->n_type; i++) {
        cell(p, i, 1, step, &x0, &x1, &y);
        m->kind[i].spot = card(p, x0, x1, y, step - 5.0f, m->kind[i].label, NULL, 0, 0, 1, i == m->type ? TINT : 0x808080u);
        if (i == m->type) {
            ac_slab(p->c, x1 - 26.0f, y + step / 2.0f - 7.0f, 10.0f, 10.0f, HERE_RGB);
        }
    }
    for (i = 0; i < 2; i++) {
        UiWordsButton *b = i == 0 ? &m->confirm : &m->quit;

        cell(p, m->n_type + i, 1, step, &x0, &x1, &y);
        b->spot = card(p, x0, x1, y + 4.0f, step - 5.0f, b->label, NULL, m->button == i, !b->on, 1, i == 0 ? AC_GREEN : 0xF06060u);
    }
}

static void draw_letters(const AcAside *p, UiWordsPage *m)
{
    const int cols = ui_max(m->columns, 1);
    const float step = 38.0f;
    float x0, x1, y;
    int i;

    for (i = 0; i < m->n_key; i++) {
        const int at = m->key[i].y * cols + m->key[i].x, chosen = i == m->cur;

        cell(p, at, cols, step, &x0, &x1, &y);
        ac_box(p->c, (int)x0, (int)y, (int)(x1 - x0), (int)step - 6, chosen ? TINT : 0x404448u);
        ac_text(p->c, (x0 + x1 - fx_text_w(p->c, m->key[i].label, UI_FONT_LARGE, 4)) / 2.0f, y + 7.0f, m->key[i].label, AC_WHITE, 0, UI_FONT_LARGE, 4);
        m->key[i].spot.r = ui_rect((int)x0, (int)y, (int)(x1 - x0), (int)step - 6);
    }
    y = p->first + step * 3.0f + 8.0f;
    x0 = ac_aside_left_of(p, y + 16.0f) + 11.0f;
    x1 = (x0 + p->right) / 2.0f;
    m->show.spot = card(p, x0, x1 - 3.0f, y, 32.0f, m->show.label, NULL, m->side == 0, !m->show.on, 0, TINT);
    m->erase.spot = card(p, x1 + 3.0f, p->right, y, 32.0f, m->erase.label, NULL, m->side == 1, !m->erase.on, 1, 0xF0A030u);
    ac_ink(p->c, &ac_paper, ac_aside_left_of(p, y + 48.0f) + 22.0f, y + 40.0f, m->typed, UI_FONT_LARGE, 6);
    ac_ink_right(p->c, p->right - 6.0f, y + 46.0f, m->found, 3);
}

void ac_words(EidosUiCtx *c, UiWordsPage *m)
{
    AcAside p = ac_aside_begin(c, &m->in, 0.46f, "words");
    const float left = (float)m->in.safe_l + 14.0f, top = (float)AC_BAR_H(m->in.large_bars) + 14.0f, foot = p.upright ? p.s.y : p.top;
    const float end = p.upright ? p.right : ac_edge(&p.s, foot) - 12.0f, middle = p.upright ? top + 62.0f : (top + foot) / 2.0f;
    const AcPara help = { NULL, left, top, end, 16.0f, 5, 3, 0, 0xB0B8C0u, p.light };
    char prompt[256];
    float x0, x1, y;
    int i, size = 4;

    for (i = 0; i < UI_WORDS_TYPES; i++) {
        m->kind[i].spot = ac_aside_nowhere;
    }
    for (i = 0; i < UI_WORDS_GROUPS; i++) {
        m->group[i].spot = ac_aside_nowhere;
    }
    for (i = 0; i < UI_WORDS_LIST; i++) {
        m->item[i].spot = ac_aside_nowhere;
    }
    for (i = 0; i < 3; i++) {
        m->answer[i].spot = ac_aside_nowhere;
    }
    m->confirm.spot = m->quit.spot = m->show.spot = m->erase.spot = m->prev = m->next = m->list = ac_aside_nowhere;
    ac_join_lines(prompt, (int)sizeof prompt, m->prompt);
    (void)ac_para(c, &help, prompt);
    draw_line(&p, m, left, end, middle);
    if (m->step == UI_WORDS_LINE) {
        draw_menu(&p, m);
    } else if (m->step == UI_WORDS_LETTER) {
        draw_letters(&p, m);
    } else if (m->step == UI_WORDS_KEPT) {
        draw_kept(&p, m);
    } else {
        const int groups = m->step == UI_WORDS_GROUP, n = groups ? UI_WORDS_GROUPS : m->n, cols = groups ? 3 : 2;
        const float step = fminf(groups ? 56.0f : 42.0f, (p.top - 8.0f - p.first) / (groups ? 4.0f : 6.0f));

        for (i = 0; groups && i < n; i++) {     /* (all in one size) */
            cell(&p, i, cols, step, &x0, &x1, &y);
            size = ui_min(size, ac_size_for(c, m->group[i].label, x1 - x0 - 24.0f, 4));
        }
        for (i = 0; i < n; i++) {
            cell(&p, i, cols, step, &x0, &x1, &y);
            if (groups) {
                m->group[i].spot = card_in(&p, x0, x1, y, step - 6.0f, m->group[i].label, NULL, i == m->cur, !m->group[i].on, i % cols == cols - 1, TINT, size);
            } else {
                m->item[i].spot = card(&p, x0, x1 - (i % 2 ? 8.0f : 0.0f), y, step - 5.0f, m->item[i].label, m->item[i].picture, i == m->cur, 0, 0, TINT);
            }
        }
        if (!groups) {
            m->list = ac_aside_rail(&p, p.first, step * 6.0f - 5.0f, m->first, m->n, m->total);
        }
    }
    ac_aside_end(&p, &m->top, &m->hints, &m->panel);
}
