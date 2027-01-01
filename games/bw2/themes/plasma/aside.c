/*
 * games/bw2/themes/plasma/aside.c -- see aside.h.
 */
#include <math.h>
#include <string.h>

#include "aside.h"

#define INSET     18.0f         /* the words, from the line */
#define NOTE_H    66.0f         /* the piece with the words under the player */
#define UP_FIELD  150.0f        /* the player's room in an upright window */

const UiSpot pl_aside_nowhere;

PlAside pl_aside_at(EidosUiCtx *c, int leans, const UiPageIn *in, float share)
{
    PlAside p;

    p.c = c;
    p.s = pl_set(in->look);
    p.in = in;
    p.upright = in->h > in->w;
    p.foot = (float)(in->h - pl_foot_h(in));
    p.note = p.foot - NOTE_H;
    p.wide = (float)in->w + 220.0f;
    p.right = (float)(in->w - in->safe_r) - 12.0f;
    if (p.upright) {
        p.top = PL_TOP + UP_FIELD;
        p.foot = p.note;
        p.line = pl_line(leans, (p.top + p.foot) / 2.0f);
        p.x = leans ? -110.0f : -12.0f;
    } else {
        p.top = PL_TOP;
        p.line = pl_line(leans, (p.top + p.foot) / 2.0f);
        p.x = (float)in->w * share - (leans ? 0.0f : 24.0f);
    }
    return p;
}

/* The x a row's words begin at. */
float pl_aside_words_at(const PlAside *p, float y)
{
    return fmaxf(p->x + pl_off(&p->line, y) + INSET, (float)p->in->safe_l + 14.0f);
}

void pl_aside_words(const PlAside *p, float x, float y, const char *t, int chosen, int off, float room, int thirds)
{
    pl_text(p->c, x, y, t, off ? p->s->dim : pl_row_ink(p->s, chosen), pl_row_shadow(p->s, chosen), pl_text_fit(p->c, t, room, thirds));
}

void pl_aside_words_right(const PlAside *p, float right, float y, const char *t, u32 rgb, int chosen, float room, int thirds)
{
    pl_text_right(p->c, right, y, t, rgb, pl_row_shadow(p->s, chosen), pl_text_fit(p->c, t, room, thirds));
}

/* A row from the line on; x1 0: to the canvas's right end. */
/* A row's ground, kept: its dots are the page's dearest drawing. */
static void kept_row(const PlAside *p, float x0, float x1, float y0, float y1, int state, u32 rgb)
{
    const float at[5] = { x0, x1, y0, y1, p->x };
    const u32 how[2] = { (u32)state, rgb };
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, y0, y1, &least, &most);
    if (pl_part(p->c, &part, "plasma aside", 0, fx_key(fx_key(fx_key(0, at, sizeof at), how, sizeof how), &p->line, sizeof p->line), fmaxf(x0 + least, 0.0f), y0,
                fminf(x1 + most, (float)p->in->w), y1)) {
        pl_band_row(p->c, p->s, &p->line, x0, x1, y0, y1, state, rgb);
        fx_part_end(p->c, &part);
    }
}

UiSpot pl_aside_row(const PlAside *p, float x0, float x1, float y0, float y1, int chosen, int off, u32 rgb)
{
    UiSpot s;

    if (x1 <= 0.0f) {
        s = pl_band_spot(&p->line, x0, (float)p->in->w - pl_off(&p->line, y0), y0, y1);
        s.lean_r = 0.0f;
        x1 = p->wide;
    } else {
        s = pl_band_spot(&p->line, x0, x1, y0, y1);
    }
    kept_row(p, x0, x1, y0, y1, chosen ? PL_CHOSEN : off ? PL_NONE : PL_REST, rgb);
    pl_band(p->c, &p->line, x0, x1, y1 - 0.675f, y1 + 0.675f, p->s->dim, 150);
    if (chosen) {
        pl_band_frame(p->c, &p->line, x0 + 3.0f, x1 - 3.0f, y0 + 0.75f, y1 - 0.75f, 2.4f, rgb);
    }
    return s;
}

/* The word that names the rows under it. */
float pl_aside_head(const PlAside *p, float y, const char *t)
{
    kept_row(p, p->x, p->wide, y, y + 18.0f, PL_NONE, 0);
    pl_text(p->c, pl_aside_words_at(p, y + 9.0f), y + 9.0f, t, p->s->accent, pl_row_shadow(p->s, 0), pl_text_fit(p->c, t, p->right - pl_aside_words_at(p, y + 9.0f), 3));
    return y + 18.0f;
}

/* What is left of the rows' room. */
void pl_aside_rest(const PlAside *p, float y)
{
    if (y < p->foot) {
        kept_row(p, p->x, p->wide, y, p->foot, PL_NONE, 0);
    }
}

UiSpot pl_aside_rail(const PlAside *p, float y, float h, int first, int seen, int total)
{
    UiSpot s = { { (int)pl_aside_words_at(p, y), (int)y, p->in->w - (int)pl_aside_words_at(p, y), (int)h }, 0.0f, 0.0f, 0 };

    if (total > seen) {
        const float x = p->right + 4.0f, at = y + h * (float)first / (float)total;

        pl_box(p->c, x, y + 2.0f, x + 3.0f, y + h - 2.0f, p->s->edge, 120);
        pl_box(p->c, x, at + 2.0f, x + 3.0f, at + fmaxf(8.0f, h * (float)seen / (float)total) - 2.0f, p->s->accent, 255);
    }
    return s;
}

/* The player on the field, the name over it, and the words under it. */
void pl_aside_left_side(const PlAside *p, const UiImage *figure, const UiImage *walker, const char *name, const char *said, int wrong)
{
    const PlType t = pl_field_type(RGB);
    const float left = (float)p->in->safe_l, floor_y = (p->upright ? p->top : p->note) - 14.0f;
    float least, most, end, mid;
    char line[4][PL_LINE];
    int n, i, thirds = 4;

    pl_off_ends(&p->line, p->top, p->foot, &least, &most);
    end = p->upright ? (float)p->in->w : p->x + pl_off(&p->line, floor_y - 40.0f);
    mid = left + (end - left) / 2.0f;
    pl_field(p->c, p->in, &t, floor_y, p->upright ? (float)p->in->w : p->x + most);
    pl_figure(p->c, figure, mid - (walker != NULL ? 12.0f : 0.0f), floor_y, floor_y - PL_TOP - 30.0f);
    if (walker != NULL) {
        fx_image(p->c, floorf(mid + 34.0f), floor_y - 32.0f * fx_dot(p->c, 5) + 6.0f, walker, 5, 255, 0, 0);
    }
    pl_text_lined(p->c, left + 12.0f, PL_TOP + 8.0f, name, PL_PAPER, pl_text_fit(p->c, name, end - left - 24.0f, 5));
    /* the words' piece: to the line, or all across an upright window */
    if (p->upright) {
        const FxPoint q[4] = { { 0.0f, p->note }, { (float)p->in->w, p->note }, { (float)p->in->w, p->note + NOTE_H }, { 0.0f, p->note + NOTE_H } };

        pl_shade(p->c, q, 4, p->s->row_top, p->s->row_low);
        pl_box(p->c, 0.0f, p->note - 0.6f, (float)p->in->w, p->note + 1.5f, p->s->edge, 255);
        end = (float)p->in->w - 14.0f;
    } else {
        pl_slab(p->c, p->s, &p->line, p->x, p->note, p->foot, 0, 0);
        end = p->x + (p->line.leans ? pl_off(&p->line, p->foot) : pl_off(&p->line, p->note)) - 10.0f;
    }
    do {
        n = pl_lines(p->c, said, end - left - 12.0f, thirds, 4, line);
    } while (n * (thirds == 4 ? 18 : 14) > (int)NOTE_H - 6 && --thirds >= 3);
    n = ui_min(n, 4);
    for (i = 0; i < n; i++) {
        const float step = thirds >= 4 ? 18.0f : 14.0f;

        pl_text(p->c, left + 12.0f, p->note + NOTE_H / 2.0f + ((float)i - (float)(n - 1) / 2.0f) * step, line[i], wrong ? WRONG : p->s->ink,
                pl_row_shadow(p->s, 0), ui_max(thirds, 3));
    }
}

void pl_aside_end(const PlAside *p, const UiPageTop *top, UiPageHints *hints, UiSpot *panel)
{
    if (p->upright) {
        pl_box(p->c, 0.0f, p->top - 1.5f, (float)p->in->w, p->top + 1.5f, p->s->accent, 255);
    } else {
        pl_seam(p->c, p->s, &p->line, p->x, p->top, p->foot, 1);
    }
    pl_top_bar(p->c, p->s, p->in);
    (void)pl_page_head(p->c, p->in, UI_ENTRY_CARD, top->title);
    if (strpbrk(top->right, "0123456789") != NULL) {
        pl_bar_count(p->c, p->s, p->in, top->right);
    } else {
        pl_bar_thing(p->c, p->s, p->in, top->right, NULL);
    }
    pl_hints(p->c, p->in, hints, p->s->accent);
    *panel = pl_aside_nowhere;
    panel->r.w = p->in->w;
    panel->r.h = p->in->h;
}

void pl_aside_middle_word(const PlAside *p, float x0, float x1, float y, const char *t, int chosen, int off)
{
    const int thirds = pl_text_fit(p->c, t, x1 - x0 - 8.0f, 4);

    pl_aside_words(p, x0 + (x1 - x0 - fx_text_w(p->c, t, UI_FONT_LARGE, thirds)) / 2.0f, y, t, chosen, off, x1 - x0, thirds);
}
