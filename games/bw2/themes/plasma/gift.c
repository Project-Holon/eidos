/*
 * games/bw2/themes/plasma/gift.c -- Mystery Gift and its Card Album: the
 * card that is in question on the field at the left, what can be chosen in
 * rows at the right of the page's line.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aside.h"

#define PINK 0xD84878u

#define SAY_H 56.0f

static int speaks(const UiSay *s)
{
    return s->said.text != NULL || s->words[0] != '\0' || s->ask.n > 0;
}

/* The page over the bar with what is said, which lies across its foot. */
static PlAside begin(EidosUiCtx *c, int leans, const UiPageIn *in, float share, const UiSay *s)
{
    PlAside p = pl_aside_at(c, leans, in, share);

    if (speaks(s)) {
        p.foot -= SAY_H;
        p.note -= SAY_H;
    }
    return p;
}

/* The card's thing and title on the field; what is known of it as the words under it. */
static void draw_card(const PlAside *p, const UiGiftCard *g, const char *over, const char *date_label, const char *none)
{
    char t[320];

    if (!g->there) {
        pl_aside_left_side(p, NULL, NULL, "", none, 0);
        return;
    }
    snprintf(t, sizeof t, g->date[0] != '\0' ? "%s: %s\n%s\n%s %s" : "%s: %s\n%s", over, g->kind_word, g->state, date_label, g->date);
    pl_aside_left_side(p, g->front != NULL ? g->front : g->icon, NULL, g->title, t, 0);
}

static void say_over(const PlAside *p, const PlTalkShape *shape, UiSay *s, UiPageHints *hints)
{
    if (speaks(s)) {
        pl_say_over(p->c, shape, p->in, s, SAY_H, PINK);
        pl_hints(p->c, p->in, hints, p->s->accent);
    }
}

void pl_gift(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiGiftPage *m)
{
    const PlAside p = begin(c, leans, &m->in, 0.44f, &m->say);
    const int came = m->gift.there;
    float y = p.top;
    int i;

    for (i = 0; i < UI_GIFT_ROWS; i++) {
        m->row[i].spot = pl_aside_nowhere;
    }
    m->across = 0;
    draw_card(&p, came ? &m->gift : &m->newest, came ? m->card_label : m->newest_label, m->date_label, m->none);
    if (m->n > 0) {
        const float h = fminf(54.0f, (p.foot - y - 18.0f) / (float)m->n);

        y = pl_aside_head(&p, y, m->cards_words);
        for (i = 0; i < m->n; i++) {
            UiGiftRow *r = &m->row[i];
            const float at = y + h * (float)i, a = r->line[0] != '\0' ? at + h * 0.34f : at + h / 2.0f, b = at + h * 0.74f, icon = r->icon != NULL ? 36.0f : 0.0f;
            const int chosen = i == m->cur;

            r->spot = pl_aside_row(&p, p.x, 0.0f, at, at + h, chosen, !r->on, PINK);
            if (r->icon != NULL) {
                fx_image(c, pl_aside_words_at(&p, at + h / 2.0f), at + (h - (float)r->icon->h) / 2.0f, r->icon, 3, r->on ? 255 : 120, 0, 0);
            }
            pl_aside_words(&p, pl_aside_words_at(&p, a) + icon, a, r->label, chosen, !r->on, p.right - pl_aside_words_at(&p, a) - icon, 5);
            pl_aside_words(&p, pl_aside_words_at(&p, b) + icon, b, r->line, chosen, !r->on || !chosen, p.right - pl_aside_words_at(&p, b) - icon, 3);
        }
        pl_aside_rest(&p, y + h * (float)m->n);
        (void)pl_aside_rail(&p, y, h * (float)m->n, m->first, m->n, m->total);
    } else {
        pl_aside_rest(&p, y);
        if (came && m->gift_text != NULL) {
            char line[4][PL_LINE];
            const float x = p.x + fmaxf(pl_off(&p.line, y + 20.0f), pl_off(&p.line, y + 90.0f)) + 20.0f;
            const int n = pl_lines(c, m->gift_text, p.right - x, 4, 4, line);

            for (i = 0; i < n; i++) {
                pl_aside_words(&p, x, y + 24.0f + 20.0f * (float)i, line[i], 0, 0, p.right - x, 4);
            }
        }
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
    say_over(&p, shape, &m->say, &m->hints);
}

void pl_album(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiAlbumPage *m)
{
    const PlAside p = begin(c, leans, &m->in, 0.42f, &m->say);
    const float h = (p.foot - p.top) / 4.0f;
    const UiGiftCard none = { 0 }, *g = m->cur >= 0 && m->cur < UI_ALBUM_CARDS ? &m->card[m->cur] : &none;
    int i;

    m->columns = 3;
    m->back_spot = pl_aside_nowhere;            /* (B goes back) */
    draw_card(&p, g, m->card_label, m->date_label, m->cards == 0 ? m->none : "");
    for (i = 0; i < UI_ALBUM_CARDS; i++) {
        const UiGiftCard *o = &m->card[i];
        const float at = p.top + h * (float)(i / 3), mid = at + h / 2.0f, off = pl_off(&p.line, mid), from = p.upright ? -off : p.x;
        const float w = ((float)m->in.w - from - off) / 3.0f, x0 = from + w * (float)(i % 3), left = x0 + off + 10.0f;
        const int chosen = i == m->cur;

        m->spot[i] = pl_aside_row(&p, i % 3 == 0 ? p.x : x0, i % 3 == 2 ? 0.0f : x0 + w, at, at + h, chosen, !o->there, i == m->swap ? GREEN : PINK);
        if (!o->there) {
            continue;
        }
        if (o->icon != NULL) {
            fx_image(c, floorf(x0 + off + (w - (float)o->icon->w) / 2.0f), floorf(at + 6.0f), o->icon, 3, 255, 0, 0);
        }
        pl_aside_words(&p, left, at + h - 12.0f, o->title, chosen, 0, w - 18.0f, 3);
        if (!o->picked) {
            pl_star(c, x0 + off + w - 14.0f, at + 12.0f, 5.0f, GREEN);
        }
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
    say_over(&p, shape, &m->say, &m->hints);
}
