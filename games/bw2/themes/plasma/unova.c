/*
 * games/bw2/themes/plasma/unova.c -- Unova Link: the words about the chosen
 * row at the left of the page's line, the rows at its right.
 */
#include <math.h>
#include <string.h>

#include "aside.h"

#define ROW_H  54.0f
#define LINES  12

static const u32 k_part[4] = { 0x788898u, 0xC89010u, 0x2888C8u, 0x409038u };

/* A shut padlock, its middle at (x, y). */
static void lock(EidosUiCtx *c, float x, float y, u32 rgb, u32 hole)
{
    pl_box(c, x - 6.0f, y - 1.0f, x + 6.0f, y + 7.0f, rgb, 255);
    pl_box(c, x - 4.0f, y - 7.0f, x + 4.0f, y - 5.0f, rgb, 255);
    pl_box(c, x - 4.0f, y - 6.0f, x - 2.0f, y - 1.0f, rgb, 255);
    pl_box(c, x + 2.0f, y - 6.0f, x + 4.0f, y - 1.0f, rgb, 255);
    pl_box(c, x - 1.0f, y + 1.0f, x + 1.0f, y + 5.0f, hole, 255);
}

static void draw_words(const PlAside *p, const UiUnovaPage *m)
{
    const float left = (float)p->in->safe_l + 14.0f, y0 = PL_TOP, y1 = p->upright ? p->top : p->foot;
    float end = (float)p->in->w - 14.0f;
    char line[LINES][PL_LINE];
    int i, n, thirds = 4, step;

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
    pl_text(p->c, left, y0 + 20.0f, m->head, p->s->accent, pl_row_shadow(p->s, 0), pl_text_fit(p->c, m->head, end - left, 5));
    do {
        step = thirds >= 4 ? 19 : 15;
        n = pl_lines(p->c, m->info, end - left, thirds, LINES, line);
    } while ((float)(n * step) > y1 - y0 - 44.0f && --thirds >= 3);
    for (i = 0; m->n > 0 && i < m->n_fact; i++) {
        const float y = y0 + 46.0f + (m->info[0] != '\0' ? (float)(n * step) + 12.0f : 0.0f) + (float)i * 20.0f;

        pl_text(p->c, left, y, m->fact[i].label, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, m->fact[i].label, end - left - 38.0f, 4));
        pl_text_right(p->c, end, y, m->fact[i].value, p->s->accent, pl_row_shadow(p->s, 0), 4);
    }
    for (i = 0; i < n; i++) {
        pl_text(p->c, left, y0 + 46.0f + (float)(i * step), line[i], p->s->ink, pl_row_shadow(p->s, 0), ui_max(thirds, 3));
    }
}

void pl_unova(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiUnovaPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.47f);
    const float h = fminf(ROW_H, (p.foot - p.top) / (float)ui_max(m->n, 4));
    const u32 part = k_part[m->part & 3];
    float y = p.top;
    int i;

    for (i = 0; i < UI_UNOVA_ROWS; i++) {
        m->row[i].spot = pl_aside_nowhere;
    }
    draw_words(&p, m);
    for (i = 0; i < m->n; i++, y += h) {
        UiUnovaRow *r = &m->row[i];
        const int chosen = i == m->cur && !m->still;
        const float mid = y + h / 2.0f, x = pl_aside_words_at(&p, mid);
        float end = p.right;

        r->spot = pl_aside_row(&p, p.x, 0.0f, y, y + h, chosen, m->still, part);
        if (r->locked) {
            lock(c, end - 10.0f, mid, chosen ? pl_row_ink(p.s, 1) : p.s->dim, chosen ? part : PL_PAPER);
            end -= 26.0f;
        } else if (r->current || r->fresh) {
            pl_star(c, end - 10.0f, mid, 7.0f, GREEN);
            end -= 26.0f;
        }
        if (r->value != NULL) {
            pl_aside_words_right(&p, end, mid, r->value, chosen ? pl_row_ink(p.s, 1) : p.s->ink, chosen, 52.0f, 4);
            end -= 56.0f;
        }
        pl_aside_words(&p, x, mid, r->label, chosen, m->still || (r->locked && !chosen), end - x, 5);
    }
    if (m->key_label[0] != '\0') {
        y = pl_aside_head(&p, y, m->key_label);
        for (i = 0; i < m->n_key; i++, y += 26.0f) {
            (void)pl_aside_row(&p, p.x, 0.0f, y, y + 26.0f, 0, 0, part);
            pl_star(c, pl_aside_words_at(&p, y + 13.0f) + 4.0f, y + 13.0f, 5.0f, part);
            pl_aside_words(&p, pl_aside_words_at(&p, y + 13.0f) + 16.0f, y + 13.0f, m->key[i], 0, 0, p.right - pl_aside_words_at(&p, y + 13.0f) - 16.0f, 4);
        }
    }
    for (i = 0; m->n == 0 && i < m->n_fact; i++, y += 26.0f) {
        const UiUnovaFact *f = &m->fact[i];
        const float x = pl_aside_words_at(&p, y + 13.0f), room = p.right - x, wide = fminf(fx_text_w(c, f->value, UI_FONT_LARGE, 4), room * 0.55f);

        (void)pl_aside_row(&p, p.x, 0.0f, y, y + 26.0f, 0, 0, part);
        pl_aside_words(&p, x, y + 13.0f, f->label, 0, 0, room - wide - 28.0f, 4);
        pl_aside_words_right(&p, p.right - (f->fresh ? 20.0f : 0.0f), y + 13.0f, f->value, p.s->ink, 0, room * 0.55f, 4);
        if (f->fresh) {
            pl_star(c, p.right - 8.0f, y + 13.0f, 6.0f, GREEN);
        }
    }
    pl_aside_rest(&p, y);
    if (p.upright) {
        pl_box(c, 0.0f, p.foot, (float)m->in.w, (float)m->in.h, p.s->row_low, 255);
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.said.text != NULL || m->say.words[0] != '\0' || m->say.ask.n > 0) {
        pl_say_over(c, shape, &m->in, &m->say, 0.0f, part);
        pl_hints(c, &m->in, &m->hints, p.s->accent);
    }
}
