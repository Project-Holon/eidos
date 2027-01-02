/*
 * games/bw2/themes/plasma/card_back.c -- the Trainer Card's back: the
 * records and the paper for the signature (card_parts.h).  The large paper
 * lies across the page, over the player and the records' lower rows.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "card_parts.h"

#include "ui_lang.h"

#define ROWS 7                  /* of the records at once                  */
#define PAPER_INK 0x20242Cu
#define PAPER_DIM 0x6A717Eu
#define PEN_RGB 0xE83840u
#define STRIP_H 30.0f           /* the buttons at the paper's foot         */
#define EDGE 9.0f               /* from the paper's top row to its dots    */

/* The dots that take the ink: their corner and how large they are. */
typedef struct Dots {
    float x, y;
    int scale;
} Dots;

static u32 paper_rgb(const CardPage *p)
{
    return p->s->light ? 0xFFFFFFu : 0xF0F0ECu;
}

static float large_top(const CardPage *p)
{
    return p->foot - STRIP_H - 2.0f * EDGE - 2.0f * (float)UI_SIGN_H;
}

static Dots dots_at(const CardPage *p)
{
    const float end = p->w - (float)p->m->in.safe_r;
    const float mid = p->x + pl_off(&p->line, p->paper + 40.0f);
    Dots d = { floorf((mid + end) / 2.0f) - (float)(UI_SIGN_W / 2), floorf(p->paper + EDGE), 1 };

    if (p->m->sign.on && p->m->sign.large) {
        d.scale = 2;
        d.x = floorf(p->w / 2.0f) - (float)UI_SIGN_W;
        d.y = floorf(large_top(p) + EDGE);
    }
    return d;
}

u32 card_back_key(const UiCardPage *m)
{
    const int v[4] = { m->records.total, m->records.first, m->signature != NULL, m->sign.on };
    u32 key = fx_key_text(fx_key(0, v, sizeof v), m->unsigned_words);
    int i;

    for (i = 0; i < m->records.total && i < UI_CARD_RECORDS; i++) {
        key = fx_key_text(fx_key_text(key, m->records.row[i].label), m->records.row[i].value);
    }
    return key;
}

static void draw_record(const CardPage *p, const UiCardFact *f, float y)
{
    const float x = p->x + 21.0f + pl_off(&p->line, y), end = card_end(p, y);
    const float w = fx_text_w(p->c, f->value, UI_FONT_LARGE, 4);

    pl_text(p->c, x, y, f->label, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, f->label, end - x - w - 9.0f, 4));
    pl_text_right(p->c, end, y, f->value, p->s->ink, pl_row_shadow(p->s, 0), 4);
}

void card_draw_back(const CardPage *p)
{
    UiCardPage *m = p->m;
    const float h = (p->paper - PL_TOP) / (float)ROWS;
    const int first = ui_clamp(m->records.first, 0, ui_max(0, m->records.total - ROWS));
    int i;

    for (i = 0; i < ROWS; i++) {
        const int at = first + i;
        const float y = PL_TOP + h * (float)i;

        pl_band_row(p->c, p->s, &p->line, p->x, p->far_x, y, y + h, at < m->records.total ? PL_REST : PL_NONE, 0);
        if (at < m->records.total && at < UI_CARD_RECORDS) {
            draw_record(p, &m->records.row[at], y + h / 2.0f);
        }
    }
    for (i = 1; i < ROWS; i++) {
        pl_rule(p->c, p->s, &p->line, p->x, p->far_x, PL_TOP + h * (float)i);
    }
    if (first > 0) {
        pl_arrow(p->c, p->w - (float)m->in.safe_r - 7.5f, PL_TOP + 9.0f, -1.0f, 3.75f, p->s->ink);
    }
    if (first + ROWS < m->records.total) {
        pl_arrow(p->c, p->w - (float)m->in.safe_r - 7.5f, p->paper - 9.0f, 1.0f, 3.75f, p->s->ink);
    }
    pl_band(p->c, &p->line, p->x, p->far_x, p->paper, p->foot, paper_rgb(p), 255);
    pl_band(p->c, &p->line, p->x, p->far_x, p->paper - 1.05f, p->paper + 1.05f, p->s->edge, 255);
    if (m->signature == NULL && !m->sign.on) {
        const Dots d = dots_at(p);
        const int thirds = pl_text_fit(p->c, m->unsigned_words, 200.0f, 4);

        pl_text(p->c, d.x + ((float)UI_SIGN_W - fx_text_w(p->c, m->unsigned_words, UI_FONT_LARGE, thirds)) / 2.0f, d.y + 32.0f, m->unsigned_words, PAPER_DIM, -1, thirds);
    }
    if (!m->sign.on) {                          /* the line it is signed over */
        const Dots d = dots_at(p);

        pl_box(p->c, d.x, p->foot - 30.0f, d.x + (float)UI_SIGN_W, p->foot - 28.65f, 0xB4BAC4u, 255);
    }
}

/* ---- the ink ---- */

/* What is written; the halves of a moving one take turns in the middle. */
static void draw_ink(const CardPage *p, const Dots *d)
{
    const UiCardPage *m = p->m;
    const float half = (float)(UI_SIGN_W / 2 * d->scale), x = d->x + half / 2.0f;

    if (m->signature == NULL) {
        return;
    }
    if (!m->sign.moving) {
        fx_image(p->c, d->x, d->y, m->signature, 3 * d->scale, 255, PAPER_INK, 256);
        return;
    }
    fx_clip_left(p->c, x, d->y, 0.0f, 0.0f);
    fx_clip_right(p->c, x + half, d->y, 0.0f, 0.0f);
    fx_image(p->c, x - (m->sign.half ? half : 0.0f), d->y, m->signature, 3 * d->scale, 255, PAPER_INK, 256);
    fx_clip_open(p->c);
}

void card_draw_ink(const CardPage *p)
{
    const Dots d = dots_at(p);

    draw_ink(p, &d);
}

/* The square the pen or the eraser would draw. */
static void draw_pen(const CardPage *p, const Dots *d)
{
    const UiCardSign *s = &p->m->sign;
    const float w = (float)(s->dot_w * d->scale);
    const float x = d->x + (float)((s->dot_x - s->dot_w / 2) * d->scale), y = d->y + (float)((s->dot_y - s->dot_w / 2) * d->scale);

    if (s->moving || s->dot_x < 0 || s->dot_y < 0 || w <= 0.0f) {
        return;
    }
    if (s->tool == UI_SIGN_ERASER) {
        pl_box(p->c, x, y, x + w, y + w, 0xFFFFFFu, 255);
    }
    pl_box(p->c, x - 1.0f, y - 1.0f, x + w + 1.0f, y, PEN_RGB, 255);
    pl_box(p->c, x - 1.0f, y + w, x + w + 1.0f, y + w + 1.0f, PEN_RGB, 255);
    pl_box(p->c, x - 1.0f, y, x, y + w, PEN_RGB, 255);
    pl_box(p->c, x + w, y, x + w + 1.0f, y + w, PEN_RGB, 255);
}

/* The corners of the place that takes the ink. */
static void draw_corners(const CardPage *p, const Dots *d)
{
    const float x0 = d->x - 3.0f, y0 = d->y - 3.0f, x1 = d->x + (float)(UI_SIGN_W * d->scale) + 3.0f, y1 = d->y + (float)(UI_SIGN_H * d->scale) + 3.0f;
    int i;

    for (i = 0; i < 4; i++) {
        const float x = i & 1 ? x1 : x0, y = i & 2 ? y1 : y0, sx = i & 1 ? -1.0f : 1.0f, sy = i & 2 ? -1.0f : 1.0f;

        pl_box(p->c, fminf(x, x + sx * 9.0f), fminf(y, y + sy * 1.35f), fmaxf(x, x + sx * 9.0f), fmaxf(y, y + sy * 1.35f), PAPER_DIM, 255);
        pl_box(p->c, fminf(x, x + sx * 1.35f), fminf(y, y + sy * 9.0f), fmaxf(x, x + sx * 1.35f), fmaxf(y, y + sy * 9.0f), PAPER_DIM, 255);
    }
}

/* ---- the buttons ---- */

static int lit(const UiCardSign *s, int i)
{
    return (i == s->tool && !s->moving) || (i == UI_SIGN_ENLARGE && s->large) || (i == UI_SIGN_MOVING && s->moving);
}

/* A row at the paper's foot; the large paper's goes from edge to edge. */
static void draw_buttons(const CardPage *p, int large)
{
    UiCardSign *s = &p->m->sign;
    const PlLine line = large ? pl_line(1, p->foot - STRIP_H / 2.0f) : p->line;
    const float y = p->foot - STRIP_H, end = p->w - (float)p->m->in.safe_r;
    const float x0 = large ? (float)p->m->in.safe_l : p->x, w = (end - x0 - (large ? 0.0f : pl_off(&line, p->foot - STRIP_H / 2.0f))) / (float)UI_SIGN_BUTTONS;
    int i;

    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        const float l = i == 0 ? x0 - (large ? 30.0f : 0.0f) : x0 + w * (float)i, r = i == UI_SIGN_BUTTONS - 1 ? p->far_x : x0 + w * (float)(i + 1);
        const float mid = y + STRIP_H / 2.0f;
        const int on = lit(s, i);
        int thirds;

        if (s->button[i].word == NULL) {
            continue;
        }
        pl_band_row(p->c, p->s, &line, l, r, y, p->foot, on ? PL_CHOSEN : PL_REST, 0xE8B000u);
        thirds = pl_text_fit(p->c, s->button[i].word, w - (on ? 13.0f : 8.0f), large ? 4 : 3);
        pl_text(p->c, x0 + w * ((float)i + 0.5f) + pl_off(&line, mid) + (on ? 2.0f : 0.0f) - fx_text_w(p->c, s->button[i].word, UI_FONT_LARGE, thirds) / 2.0f, mid,
                s->button[i].word, s->button[i].off ? p->s->dim : pl_row_ink(p->s, on), s->button[i].off ? -1 : pl_row_shadow(p->s, on), thirds);
        s->button[i].spot = pl_band_spot(&line, i == 0 ? x0 : l, i == UI_SIGN_BUTTONS - 1 ? p->w + 40.0f : r, y, p->foot);
    }
    for (i = 1; i < UI_SIGN_BUTTONS; i++) {
        pl_band(p->c, &line, x0 + w * (float)i - 0.675f, x0 + w * (float)i + 0.675f, y, p->foot, p->s->dim, 255);
    }
    pl_band(p->c, &line, x0 - (large ? 30.0f : 0.0f), p->far_x, y - 0.675f, y + 0.675f, p->s->dim, 255);
}

void card_draw_sign(const CardPage *p)
{
    UiCardPage *m = p->m;
    const Dots d = dots_at(p);
    const int large = d.scale > 1;
    const float h = (p->paper - PL_TOP) / (float)ROWS;

    if (large) {
        const float top = large_top(p);

        pl_box(p->c, 0.0f, top - 3.3f, p->w, p->foot, PL_INK, 255);
        pl_box(p->c, 0.0f, top - 2.175f, p->w, top, p->s->accent, 255);
        pl_box(p->c, 0.0f, top, p->w, p->foot, paper_rgb(p), 255);
    }
    if (m->sign.on) {
        draw_corners(p, &d);
        draw_buttons(p, large);
        if (!large) {
            pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
        }
    }
    draw_ink(p, &d);
    if (m->sign.on) {
        draw_pen(p, &d);
    }
    if (m->sign.can || m->sign.on) {
        m->sign.paper.r = (EidosUiRect){ (int)d.x, (int)d.y, UI_SIGN_W * d.scale, UI_SIGN_H * d.scale };
    }
    m->records.seen = ROWS;
    m->records.list = pl_band_spot(&p->line, p->x, p->w + 40.0f, PL_TOP, PL_TOP + h * (float)ROWS);
}
