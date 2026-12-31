/*
 * games/bw2/themes/achroma/gift.c -- Mystery Gift and its Card Album: the
 * card that is in question on the black, what can be chosen on the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aside.h"

#define PINK 0xF06090u          /* the Wonder Cards' colour */
#define POWER 0x8078E0u

static u32 kind_rgb(const UiGiftCard *g)
{
    return g->kind == UI_GIFT_POKEMON ? AC_ORANGE : g->kind == UI_GIFT_ITEM ? AC_BLUE : POWER;
}

/* A card's thing: a Pokemon's large picture or the icon, its feet on row `foot`. */
static void thing(EidosUiCtx *c, const UiGiftCard *g, float mid, float foot, float room)
{
    const UiImage *im = g->front != NULL ? g->front : g->icon;
    int thirds = g->front != NULL ? 6 : 9;

    if (im == NULL) {
        return;
    }
    while (thirds > 3 && (float)im->h * fx_dot(c, thirds) > room) {
        thirds--;
    }
    ac_stand(c, im, mid, foot, thirds, 0);
}

/* The card on the black: what it is over the picture, what is known of it under it. */
static void draw_card(const AcAside *p, const UiGiftCard *g, const char *over, const char *date_label)
{
    const float left = (float)p->in->safe_l + 14.0f, top = (float)AC_BAR_H(p->in->large_bars) + 10.0f, foot = p->upright ? p->s.y - 8.0f : p->top - 8.0f;
    const float end = (p->upright ? (float)p->in->w : ac_edge(&p->s, foot)) - 12.0f;
    char t[96];
    float y = top;

    if (over[0] != '\0') {
        ac_text(p->c, left, y, over, PINK, p->light, UI_FONT_LARGE, 4);
        y += 19.0f;
    }
    if (!g->there) {
        return;
    }
    {
        const AcPara q = { NULL, left, y, p->upright ? end : end + 40.0f, 17.0f, 2, 4, 0, AC_WHITE, p->light };

        y += 17.0f * (float)ac_para(p->c, &q, g->title);
    }
    thing(p->c, g, (left + end) / 2.0f, foot - 38.0f, foot - 40.0f - y);
    snprintf(t, sizeof t, "%s", g->kind_word);
    ac_text(p->c, left, foot - 32.0f, t, kind_rgb(g), p->light, UI_FONT_LARGE, 3);
    ac_text(p->c, left, foot - 17.0f, g->state, g->picked ? 0x909090u : HERE_RGB, p->light && g->picked, UI_FONT_LARGE,
            ac_size_for(p->c, g->state, end - left, 3));
    if (g->date[0] != '\0') {
        snprintf(t, sizeof t, "%s %s", date_label, g->date);
        ac_text_right(p->c, end + 6.0f, foot - 32.0f, fx_text_w(p->c, t, UI_FONT_LARGE, 3) < end - left - 60.0f ? t : g->date, 0xB0B8C0u, p->light, 3);
    }
}

static int speaks(const UiSay *s)
{
    return s->said.text != NULL || s->words[0] != '\0' || s->ask.n > 0;
}

static void say_over(const AcAside *p, UiSay *s, UiPageHints *hints)
{
    if (speaks(s)) {
        ac_say(p->c, p->in, s, PINK);
        ac_hints(p->c, p->in, hints, PINK, p->light);
    }
}

static void draw_row(const AcAside *p, UiGiftRow *r, float y, float h, int chosen)
{
    AcAsideCard q = ac_aside_row_card(p, y, h, p->right, chosen);
    const float x = q.x0 + (r->icon != NULL ? 48.0f : 18.0f), room = q.x1 - 12.0f - x;

    q.rgb = PINK;
    q.off = !r->on;
    r->spot = ac_aside_card(p, &q);
    if (r->icon != NULL) {
        fx_image(p->c, q.x0 + 14.0f, y + h / 2.0f - (float)r->icon->h / 2.0f, r->icon, 3, r->on ? 255 : 120, 0, 0);
    }
    if (r->line[0] == '\0') {
        (void)ac_aside_on_card(p, &q, x, y + h / 2.0f, r->label, AC_WHITE, room, 4);
        return;
    }
    (void)ac_aside_on_card(p, &q, x, y + h * 0.33f, r->label, AC_WHITE, room, 4);
    (void)ac_aside_on_card(p, &q, x - 4.0f, y + h * 0.74f, r->line, chosen ? 0xE0E8F0u : 0xB0B8C0u, room, 3);
}

void ac_gift(EidosUiCtx *c, UiGiftPage *m)
{
    AcAside p = ac_aside_begin(c, &m->in, 0.38f, "gift");
    const int came = m->gift.there;
    float y = p.first, h;
    int i;

    for (i = 0; i < UI_GIFT_ROWS; i++) {
        m->row[i].spot = ac_aside_nowhere;
    }
    m->across = 0;
    draw_card(&p, came ? &m->gift : &m->newest, came ? m->card_label : m->newest_label, m->date_label);
    if (!came && !m->newest.there) {
        const AcPara q = { NULL, (float)m->in.safe_l + 14.0f, (float)AC_BAR_H(m->in.large_bars) + 34.0f,
                           p.upright ? p.right : ac_edge(&p.s, p.first + 60.0f) - 16.0f, 17.0f, 5, 4, 0, 0xB0B8C0u, p.light };

        (void)ac_para(c, &q, m->none);
    }
    if (m->n > 0) {
        ac_ink_right(c, p.right - 4.0f, y - 6.0f, m->cards_words, 3);
        y += 11.0f;
        h = fminf(48.0f, (p.top - 6.0f - y) / (float)m->n);
        for (i = 0; i < m->n; i++) {
            draw_row(&p, &m->row[i], y + h * (float)i, h - 5.0f, i == m->cur);
        }
        (void)ac_aside_rail(&p, y, h * (float)m->n - 5.0f, m->first, m->n, m->total);
    } else if (came && m->gift_text != NULL) {
        const AcPara q = { p.upright ? NULL : &p.s, p.upright ? (float)m->in.safe_l + 16.0f : 20.0f, y + 4.0f, p.right, 18.0f, (int)((p.top - y - 10.0f) / 18.0f), 4, 1, 0, 0 };

        (void)ac_paras(c, &q, 8.0f, m->gift_text);
    }
    ac_aside_end(&p, &m->top, &m->hints, &m->panel);
    say_over(&p, &m->say, &m->hints);
}

/* ---- the Card Album ---- */

void ac_album(EidosUiCtx *c, UiAlbumPage *m)
{
    AcAside p = ac_aside_begin(c, &m->in, 0.36f, "album");
    const int rows = UI_ALBUM_CARDS / 3;
    const float step = (p.top - 6.0f - p.first) / (float)rows;
    const UiGiftCard *g = m->cur >= 0 && m->cur < UI_ALBUM_CARDS && m->card[m->cur].there ? &m->card[m->cur] : NULL;
    int i;

    m->columns = 3;
    m->back_spot = ac_aside_nowhere;            /* (B goes back) */
    for (i = 0; i < UI_ALBUM_CARDS; i++) {
        const UiGiftCard *o = &m->card[i];
        const float y = p.first + step * (float)(i / 3), left = ac_aside_left_of(&p, y + step / 2.0f) + 11.0f, w = (p.right - left - 10.0f) / 3.0f;
        const int k = i % 3, chosen = i == m->cur;
        AcAsideCard q = { left + (w + 5.0f) * (float)k, left + (w + 5.0f) * (float)k + w, y, step - 5.0f, 0, chosen, !o->there, k == 2 };

        q.rgb = i == m->swap ? AC_GREEN : o->there ? kind_rgb(o) : 0x808080u;
        if (k == 2) {
            q.x1 = p.right;
        }
        m->spot[i] = ac_aside_card(&p, &q);
        if (!o->there) {
            continue;
        }
        if (o->icon != NULL) {
            fx_image(c, floorf((q.x0 + q.x1 - (float)o->icon->w) / 2.0f + 4.0f), floorf(y + 2.0f), o->icon, 3, 255, 0, 0);
        }
        ac_aside_on_card(&p, &q, q.x0 + 13.0f, y + q.h - 9.0f, o->title, AC_WHITE, w - 22.0f, 3);
        if (!o->picked) {
            ac_slab(c, q.x1 - 17.0f, y + 6.0f, 8.0f, 8.0f, HERE_RGB);
        }
    }
    if (g != NULL) {
        draw_card(&p, g, m->card_label, m->date_label);
        if (!speaks(&m->say)) {
            char words[512];

            ac_join_lines(words, (int)sizeof words, g->message != NULL ? g->message : "");
            ac_aside_told(&p, words, 0);
        }
    } else if (m->cards == 0) {
        ac_aside_told(&p, m->none, 0);
    }
    ac_aside_end(&p, &m->top, &m->hints, &m->panel);
    say_over(&p, &m->say, &m->hints);
}
