/*
 * games/bw2/themes/plasma/badges.c -- the eight Badges: the player stands at
 * the left, the Badges lie in cells beside the line, two to a row in Horos,
 * four in Helix.  While a Gym Leader speaks the Leader has the player's place.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define POINT_X 300.75f         /* the line's place, a page 640 dots wide  */
#define LANE_X 225.0f
#define FAR 150.0f
#define FLOOR 67.5f             /* the feet, up from the page's foot       */
#define TABS_X 225.0f
#define NOTE_WORDS 256
#define BADGE_RGB 0xE8B000u     /* the ground behind the player           */

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiBadgesPage *m;
    PlLine line;
    float x, far_x, foot;
    float w, h;                 /* a cell                                  */
    int cols, rows;
} Page;

static const UiSpot k_nowhere;

static Page page_at(EidosUiCtx *c, int leans, UiBadgesPage *m)
{
    const float w = (float)m->in.w;
    Page p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.cols = leans ? 4 : 2;
    p.rows = UI_BADGES / p.cols;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.h = (p.foot - PL_TOP) / (float)p.rows;
    p.line = pl_line(leans, leans ? p.foot / 2.0f : PL_TOP + ((float)(m->cur / p.cols) + 0.5f) * p.h);
    p.x = (leans ? LANE_X : POINT_X) - fmaxf(0.0f, 640.0f - w) + (float)m->in.safe_l;
    p.far_x = w + FAR;
    p.w = (w - (float)m->in.safe_r - (leans ? 46.5f : 30.0f) - p.x) / (float)p.cols;
    return p;
}

/* Cell i: the last of a row goes on to the page's end. */
static void cell(const Page *p, int i, float *l, float *r, float *y)
{
    *l = p->x + (float)(i % p->cols) * p->w;
    *r = i % p->cols == p->cols - 1 ? p->far_x : *l + p->w;
    *y = PL_TOP + (float)(i / p->cols) * p->h;
}

static void draw_badge(const Page *p, int i)
{
    const UiBadge *q = &p->m->badge[i];
    const int on = i == p->m->cur, thirds = p->line.leans ? 4 : 3;
    float l, r, y, mid, d;

    cell(p, i, &l, &r, &y);
    pl_band_row(p->c, p->s, &p->line, l, r, y, y + p->h, on ? PL_CHOSEN : q->won ? PL_REST : PL_NONE, PL_MEDAL_RGB);
    if (q->badge == NULL) {
        return;
    }
    mid = y + p->h / 2.0f;
    d = fx_dot(p->c, thirds) / 2.0f;
    fx_image(p->c, l + p->w / 2.0f + pl_off(&p->line, mid) - (float)q->badge->w * d, mid - (float)q->badge->h * d, q->badge, thirds, 255,
             pl_mix(p->s->none, 0u, p->s->light ? 0.16f : 0.45f), q->won ? 0 : 256);
}

static void draw_cells(const Page *p)
{
    float l, r, y;
    int i;

    for (i = 0; i < UI_BADGES; i++) {
        draw_badge(p, i);
    }
    for (i = 1; i < p->rows; i++) {
        pl_rule(p->c, p->s, &p->line, p->x, p->far_x, PL_TOP + (float)i * p->h);
    }
    for (i = 1; i < p->cols; i++) {
        const float x = p->x + (float)i * p->w;

        pl_band(p->c, &p->line, x - 0.675f, x + 0.675f, PL_TOP, p->foot, p->s->dim, 255);
    }
    if (p->m->cur >= 0 && p->m->cur < UI_BADGES) {
        cell(p, p->m->cur, &l, &r, &y);
        pl_band_frame(p->c, &p->line, l + (p->m->cur % p->cols == 0 ? 3.75f : 1.5f), r - 1.5f, y + 0.75f, y + p->h - 0.75f, 2.775f, PL_MEDAL_RGB);
    }
}

/* What stands under the picture about Badge i, or what its Leader says. */
static const char *words_of(const Page *p, int i, int speaks, char out[NOTE_WORDS])
{
    const UiBadge *q = &p->m->badge[i];

    if (!q->won) {
        return p->m->unknown;
    }
    if (speaks) {
        return q->leader_words;
    }
    snprintf(out, NOTE_WORDS, "%s%s%s%s%s", q->name, q->date[0] != '\0' ? "\n" : "", q->date, q->does[0] != '\0' ? "\n" : "", q->does);
    return out;
}

/* The piece is as high for every Badge as the longest words need: the picture does not jump as the choice moves. */
static PlNote note_at(const Page *p, int speaks, char out[NOTE_WORDS])
{
    const float left = (float)p->m->in.safe_l;
    PlNote note = pl_note(p->c, &p->line, left, p->x, words_of(p, p->m->cur, speaks, out), p->foot, 4);
    char other[NOTE_WORDS];
    int i;

    for (i = 0; i < UI_BADGES; i++) {
        note.h = fmaxf(note.h, pl_note(p->c, &p->line, left, p->x, words_of(p, i, 0, other), p->foot, 4).h);
    }
    return note;
}

static void draw_left(const Page *p, int speaks, float floor_y)
{
    const UiBadgesPage *m = p->m;
    const UiBadge *q = &m->badge[m->cur];
    const PlType t = pl_field_type(BADGE_RGB);
    const float left = (float)m->in.safe_l, room = p->x + pl_off(&p->line, 46.5f) - left - 25.5f;
    const char *const name = speaks ? q->leader_name : m->player_name, *const under = speaks ? q->leader_place : m->player_class;
    float least, most, x = left + 132.0f;

    if (p->line.leans) {
        x = (left + p->x) / 2.0f + pl_off(&p->line, floor_y - 45.0f) / 2.0f;
    }
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    pl_field(p->c, &m->in, &t, floor_y, p->x + most);
    pl_figure(p->c, speaks ? q->leader : m->player, x, floor_y, floor_y - PL_TOP - 52.5f);
    pl_text(p->c, left + 13.5f, 46.5f, name, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(p->c, name, room, 6));
    pl_text(p->c, left + 13.5f, 69.0f, under, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(p->c, under, room, 4));
}

/* The ways along the page's bar: those that are there. */
static void draw_tabs(const Page *p, float head)
{
    UiPageButton *const way[3] = { &p->m->card, &p->m->badges, &p->m->back };
    const char *word[3];
    int at[3], n = 0, cur = -1, i;
    UiSpot spot[3];

    for (i = 0; i < 3; i++) {
        way[i]->spot = k_nowhere;
        if (way[i]->shown) {
            cur = i == 1 ? n : cur;
            word[n] = way[i]->label;
            at[n++] = i;
        }
    }
    if (n < 2) {
        return;
    }
    pl_bar_words(p->c, p->s, p->line.leans, fmaxf(TABS_X, head + 9.0f), (float)(p->m->in.w - p->m->in.safe_r) - 60.0f, word, n, cur,
                 pl_entry_rgb(UI_ENTRY_OPTIONS), spot);
    for (i = 0; i < n; i++) {
        way[at[i]]->spot = spot[i];
    }
}

static u32 cells_key(const Page *p)
{
    const float v[4] = { p->x, p->w, p->h, p->line.mid };
    u32 key = fx_key(fx_key(0, v, sizeof v), &p->m->cur, sizeof p->m->cur);
    int i;

    for (i = 0; i < UI_BADGES; i++) {
        const UiBadge *q = &p->m->badge[i];

        key = fx_key(fx_key(key, &q->won, sizeof q->won), &q->badge, sizeof q->badge);
    }
    return key;
}

void pl_badges(EidosUiCtx *c, int leans, UiBadgesPage *m)
{
    const Page p = page_at(c, leans, m);
    const int speaks = m->speaks && m->badge[m->cur].won && m->badge[m->cur].leader != NULL;
    const float left = (float)m->in.safe_l;
    char words[NOTE_WORDS];
    const PlNote note = note_at(&p, m->speaks, words);
    const float floor_y = p.foot - fmaxf(FLOOR, note.h + 10.5f);
    float least, most, l, r, y;
    FxPart part;
    int i;

    draw_left(&p, speaks, floor_y);
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    if (pl_part(c, &part, "badges", leans, cells_key(&p), p.x + least, PL_TOP, (float)m->in.w, p.foot)) {
        draw_cells(&p);
        fx_part_end(c, &part);
    }
    for (i = 0; i < UI_BADGES; i++) {
        cell(&p, i, &l, &r, &y);
        m->badge[i].spot = pl_band_spot(&p.line, l, fminf(r, (float)m->in.w + 40.0f), y, y + p.h);
        m->badge[i].leader_spot = k_nowhere;
    }
    if (m->badge[m->cur].won) {
        m->badge[m->cur].leader_spot = pl_band_spot(&p.line, -most, p.x, PL_TOP, p.foot);
    }
    pl_note_draw(c, p.s, &p.line, left, p.x, &note, p.foot);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    draw_tabs(&p, pl_page_head(c, &m->in, UI_ENTRY_CARD, m->top.title));
    pl_bar_count(c, p.s, &m->in, m->top.right);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
