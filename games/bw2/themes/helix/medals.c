/*
 * games/bw2/themes/helix/medals.c -- the Medal Box: the Medals lie in
 * leaning cells side by side, each with its name; how they are shown and
 * the manual take their place.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define BOX_X 247.5f            /* the line beside the cells, a page 640 dots wide */
#define LIST_X 300.75f          /* ... beside the menu and the manual      */
#define COLS 4
#define CELL_LEAST 74.0f
#define FAR 150.0f

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiMedalsPage *m;
    PlLine line;
    float x, far_x, foot;
    float w, h;                 /* a cell                                  */
    int rows;
} Page;

static const UiSpot k_nowhere;

static Page page_at(EidosUiCtx *c, UiMedalsPage *m)
{
    const float w = (float)m->in.w;
    const int cells = m->show.n == 0 && m->n_manual == 0;
    float h;
    Page p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.line = pl_line(1, p.foot / 2.0f);
    p.x = (cells ? BOX_X : LIST_X) - fmaxf(0.0f, 640.0f - w) + (float)m->in.safe_l;
    p.far_x = w + FAR;
    h = p.foot - PL_TOP;
    p.rows = m->show.n > 0 ? m->show.n : (int)(h / CELL_LEAST);
    p.h = h / (float)p.rows;
    p.w = (w - (float)m->in.safe_r - 46.5f - p.x) / (float)COLS;
    return p;
}

/* Cell i of those in view: the last of a row goes on to the page's end. */
static void cell(const Page *p, int i, float *l, float *r, float *y)
{
    *l = p->x + (float)(i % COLS) * p->w;
    *r = i % COLS == COLS - 1 ? p->far_x : *l + p->w;
    *y = PL_TOP + (float)(i / COLS) * p->h;
}

static void centred(const Page *p, float mid, float y, const char *s, u32 ink, int on, int thirds)
{
    pl_text(p->c, mid + pl_off(&p->line, y) - fx_text_w(p->c, s, UI_FONT_LARGE, thirds) / 2.0f, y, s, ink, pl_row_shadow(p->s, on), thirds);
}

/* The name in one line or in two, cut at its last blank or its hyphen. */
static void draw_name(const Page *p, const char *name, float mid, float low, u32 ink, int on)
{
    char first[80];
    const char *cut = strrchr(name, ' ');
    const float room = p->w - 13.5f;
    int hyphen;

    cut = cut == NULL ? strchr(name, '-') : cut;
    if (fx_text_w(p->c, name, UI_FONT_LARGE, 3) <= room || cut == NULL) {
        centred(p, mid, low - 11.25f, name, ink, on, pl_text_fit(p->c, name, room, 3));
        return;
    }
    hyphen = *cut == '-';
    snprintf(first, sizeof first, "%.*s", (int)(cut - name) + hyphen, name);
    centred(p, mid, low - 21.0f, first, ink, on, pl_text_fit(p->c, first, room, 3));
    centred(p, mid, low - 9.75f, cut + 1, ink, on, pl_text_fit(p->c, cut + 1, room, 3));
}

static void draw_cell(const Page *p, int i)
{
    const UiMedalsPage *m = p->m;
    const UiMedal *q = &m->medal[i];
    const int on = m->first + i == m->cur, favorite = q->id == m->favorite && !q->hint;
    const u32 ink = q->hint ? on ? pl_mix(p->s->on_ink, 0x808890u, 0.42f) : p->s->dim : pl_row_ink(p->s, on);
    float l, r, y, mid, icon;

    cell(p, i, &l, &r, &y);
    pl_band_row(p->c, p->s, &p->line, l, r, y, y + p->h, i >= m->n ? PL_NONE : on ? PL_CHOSEN : PL_REST, PL_MEDAL_RGB);
    if (i >= m->n) {
        return;
    }
    mid = l + p->w / 2.0f;
    icon = y + p->h / 2.0f - 12.0f;
    pl_goods_icon(p->c, q->icon, mid + pl_off(&p->line, icon), icon, 4);
    draw_name(p, q->name, mid, y + p->h, ink, on);
    if (favorite) {
        pl_tick(p->c, l + p->w - 15.0f + pl_off(&p->line, y + 12.0f), y + 12.0f, pl_medal_tick(p->s, on));
    } else if (q->is_new) {
        pl_text(p->c, l + 7.5f + pl_off(&p->line, y + 12.0f), y + 12.0f, ui_tr("NEW"), pl_medal_tick(p->s, on), pl_row_shadow(p->s, on), 3);
    }
}

static void draw_cells(const Page *p)
{
    const UiMedalsPage *m = p->m;
    const int cur = m->cur - m->first;
    float l, r, y;
    int i;

    for (i = 0; i < p->rows * COLS; i++) {
        draw_cell(p, i);
    }
    for (i = 1; i < p->rows; i++) {
        pl_rule(p->c, p->s, &p->line, p->x, p->far_x, PL_TOP + (float)i * p->h);
    }
    for (i = 1; i < COLS; i++) {
        const float x = p->x + (float)i * p->w;

        pl_band(p->c, &p->line, x - 0.675f, x + 0.675f, PL_TOP, p->foot, p->s->dim, 255);
    }
    if (cur >= 0 && cur < m->n) {
        cell(p, cur, &l, &r, &y);
        pl_band_frame(p->c, &p->line, l + (cur % COLS == 0 ? 3.75f : 1.5f), r - 1.5f, y + 0.75f, y + p->h - 0.75f, 2.775f, PL_MEDAL_RGB);
    }
}

static void draw_menu(const Page *p)
{
    const UiAnswers *a = &p->m->show;
    int i;

    for (i = 0; i < a->n; i++) {
        const float y = PL_TOP + (float)i * p->h, mid = y + p->h / 2.0f, x = p->x + 19.5f + pl_off(&p->line, mid);
        const int on = i == a->cur;

        pl_band_row(p->c, p->s, &p->line, p->x, p->far_x, y, y + p->h, on ? PL_CHOSEN : PL_REST, PL_MEDAL_RGB);
        if (i > 0) {
            pl_rule(p->c, p->s, &p->line, p->x, p->far_x, y);
        }
        pl_text(p->c, x, mid, a->label[i], pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, a->label[i], (float)p->m->in.w - 12.0f - x, 4));
    }
    if (a->cur >= 0 && a->cur < a->n) {
        const float y = PL_TOP + (float)a->cur * p->h;

        pl_band_frame(p->c, &p->line, p->x + 3.75f, p->far_x, y + 0.75f, y + p->h - 0.75f, 2.775f, PL_MEDAL_RGB);
    }
}

static void spots(const Page *p)
{
    UiMedalsPage *m = p->m;
    UiSpot more[2];
    float l, r, y;
    int i;

    for (i = 0; i < UI_MEDALS_VIEW; i++) {
        m->medal[i].spot = m->medal[i].box = k_nowhere;
    }
    memset(m->show.spot, 0, sizeof m->show.spot);
    m->up = m->down = m->list = m->show.up = m->show.down = m->show.panel = k_nowhere;
    m->across = 1;
    if (m->n_manual > 0) {
        return;
    }
    for (i = 0; i < m->show.n; i++) {
        y = PL_TOP + (float)i * p->h;
        m->show.spot[i] = pl_band_spot(&p->line, p->x, (float)m->in.w, y, y + p->h);
    }
    if (m->show.n > 0) {
        return;
    }
    m->cols = COLS;
    m->rows = p->rows;
    m->list = pl_band_spot(&p->line, p->x, (float)m->in.w, PL_TOP, p->foot);
    for (i = 0; i < m->n && i < p->rows * COLS; i++) {
        cell(p, i, &l, &r, &y);
        m->medal[i].spot = pl_band_spot(&p->line, l, fminf(r, (float)m->in.w + 40.0f), y, y + p->h);
    }
    more[0] = more[1] = k_nowhere;
    he_more(p->c, p->s, &p->line, (float)(m->in.w - m->in.safe_r) - 26.0f + p->foot * HE_LEAN / 2.0f, p->foot, m->first > 0, m->first + m->n < m->total, more);
    m->up = more[0];
    m->down = more[1];
}

void he_medals(EidosUiCtx *c, UiMedalsPage *m)
{
    const Page p = page_at(c, m);
    float least, most, note;
    FxPart part;

    pl_medal_left(c, m, &p.line, p.x, (float)m->in.safe_l + 150.0f - fmaxf(0.0f, 640.0f - (float)m->in.w) / 2.0f);
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    if (pl_part(c, &part, "helix medals", m->n_manual > 0 ? 2 : m->show.n > 0, pl_medals_key(m), p.x + least, PL_TOP, (float)m->in.w, p.foot)) {
        if (m->n_manual > 0) {
            pl_band_row(c, p.s, &p.line, p.x, p.far_x, PL_TOP, p.foot, PL_NONE, 0);
            pl_medal_manual(c, p.s, m, &p.line, p.x, (float)(m->in.w - m->in.safe_r) - 75.0f);
        } else if (m->show.n > 0) {
            draw_menu(&p);
        } else {
            draw_cells(&p);
        }
        fx_part_end(c, &part);
    }
    spots(&p);
    note = pl_medal_note(c, p.s, m, &p.line, p.x);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_say_over(c, &he_talk_shape, &m->in, &m->say, note, PL_MEDAL_RGB);
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_CARD, m->top.title);
    pl_bar_count(c, p.s, &m->in, m->top.right);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}

void he_rally(EidosUiCtx *c, UiRallyPage *m)
{
    pl_rally(c, 1, m);
}
