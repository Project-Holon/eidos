/*
 * games/bw2/themes/horos/medals.c -- the Medal Box: the Medals are a list,
 * the chosen one is the open row at the line's point; how they are shown
 * and the manual take the list's place.
 */
#include <math.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define LINE_X 300.75f
#define OPEN_H 72.0f
#define ROW_LEAST 29.5f
#define MENU_OPEN_H 63.0f
#define FAR 150.0f

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiMedalsPage *m;
    PlLine line;
    float x, end, right, foot;
    float open, rest;
    int rows, at;               /* how many rows, and which is open        */
} Page;

static const UiSpot k_nowhere;

static Page page_at(EidosUiCtx *c, UiMedalsPage *m)
{
    const float w = (float)m->in.w, h = (float)(m->in.h - pl_foot_h(&m->in)) - PL_TOP;
    float mid = PL_TOP + h / 2.0f;
    Page p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.x = LINE_X - fmaxf(0.0f, 640.0f - w);
    p.end = w + FAR;
    p.right = w - (float)m->in.safe_r - 12.0f;
    p.foot = PL_TOP + h;
    if (m->show.n > 0) {
        p.rows = m->show.n;
        p.at = m->show.cur;
        p.open = MENU_OPEN_H;
    } else {
        p.open = OPEN_H;
        p.rows = 1 + (int)((h - p.open) / ROW_LEAST);
        p.at = m->cur - m->first;
    }
    p.rest = p.rows > 1 ? (h - p.open) / (float)(p.rows - 1) : h;
    if (p.at < 0 || p.at >= p.rows) {
        p.at = -1;
        p.rest = h / (float)p.rows;
    } else if (m->n_manual == 0) {
        mid = PL_TOP + (float)p.at * p.rest + p.open / 2.0f;
    }
    p.line = pl_line(0, mid);
    return p;
}

static float row_h(const Page *p, int i)
{
    return i == p->at ? p->open : p->rest;
}

static UiSpot row_spot(const Page *p, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, p->x, (float)p->m->in.w - pl_off(&p->line, y0), y0, y1);

    s.lean_r = 0.0f;
    return s;
}

static void row(const Page *p, int i, float y, float h, int there)
{
    pl_band_row(p->c, p->s, &p->line, p->x, p->end, y, y + h, !there ? PL_NONE : i == p->at ? PL_CHOSEN : PL_REST, PL_MEDAL_RGB);
    if (i > 0 && i != p->at && i - 1 != p->at) {
        pl_rule(p->c, p->s, &p->line, p->x, p->end, y);
    }
}

static void frame(const Page *p, float y)
{
    pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, y + 0.75f, y + p->open - 0.75f, 2.775f, PL_MEDAL_RGB);
}

static void draw_medal(const Page *p, int i, float y, float h)
{
    const UiMedalsPage *m = p->m;
    const UiMedal *q = &m->medal[i];
    const int on = i == p->at, favorite = q->id == m->favorite && !q->hint;
    const float mid = y + h / 2.0f, top = on ? mid - 9.75f : mid, x = p->x + 19.5f, icon = p->right - 25.5f;
    const float mark = icon - (on ? 36.0f : 28.5f), end = favorite || q->is_new ? mark - 10.5f : icon - (on ? 24.0f : 18.0f);
    const u32 ink = q->hint ? on ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim : pl_row_ink(p->s, on);
    const s32 shadow = pl_row_shadow(p->s, on);

    pl_text(p->c, x + pl_off(&p->line, top), top, q->name, ink, shadow, pl_text_fit(p->c, q->name, end - x - pl_off(&p->line, top), on ? 6 : 4));
    if (on) {
        pl_text(p->c, x + pl_off(&p->line, mid + 12.75f), mid + 12.75f, m->date, pl_mix(p->s->on_ink, 0x808890u, 0.3f), shadow, 3);
    }
    pl_goods_icon(p->c, q->icon, icon, mid, on ? 4 : 3);
    if (favorite) {
        pl_tick(p->c, mark, mid, pl_medal_tick(p->s, on));
    } else if (q->is_new) {
        pl_text_right(p->c, mark + 6.0f, mid, ui_tr("NEW"), pl_medal_tick(p->s, on), shadow, 3);
    }
}

static void draw_list(const Page *p)
{
    const UiMedalsPage *m = p->m;
    float y = PL_TOP;
    int i;

    for (i = 0; i < p->rows; i++) {
        const float h = i + 1 == p->rows ? p->foot - y : row_h(p, i);

        row(p, i, y, h, i < m->n);
        if (i < m->n) {
            draw_medal(p, i, y, h);
        }
        y += h;
    }
    if (p->at >= 0 && p->at < m->n) {
        frame(p, PL_TOP + (float)p->at * p->rest);
    }
    if (m->first > 0) {
        pl_arrow(p->c, p->right + 3.0f, PL_TOP + 10.5f, -1.0f, 3.75f, pl_row_ink(p->s, p->at == 0));
    }
    if (m->first + m->n < m->total) {
        pl_arrow(p->c, p->right + 3.0f, p->foot - 10.5f, 1.0f, 3.75f, pl_row_ink(p->s, p->at == m->n - 1));
    }
}

static void draw_menu(const Page *p)
{
    const UiAnswers *a = &p->m->show;
    float y = PL_TOP;
    int i;

    for (i = 0; i < p->rows; i++) {
        const float h = i + 1 == p->rows ? p->foot - y : row_h(p, i), mid = y + h / 2.0f, x = p->x + 19.5f + pl_off(&p->line, mid);
        const int on = i == p->at;

        row(p, i, y, h, 1);
        pl_text(p->c, x, mid, a->label[i], pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, a->label[i], p->right - x, on ? 6 : 4));
        y += h;
    }
    if (p->at >= 0) {
        frame(p, PL_TOP + (float)p->at * p->rest);
    }
}

static void spots(const Page *p)
{
    UiMedalsPage *m = p->m;
    float y = PL_TOP;
    int i;

    for (i = 0; i < UI_MEDALS_VIEW; i++) {
        m->medal[i].spot = m->medal[i].box = k_nowhere;
    }
    memset(m->show.spot, 0, sizeof m->show.spot);
    m->up = m->down = m->list = m->show.up = m->show.down = m->show.panel = k_nowhere;
    m->cols = m->across = 1;
    if (m->n_manual > 0) {
        return;
    }
    if (m->show.n == 0) {
        m->rows = p->rows;
        m->list = row_spot(p, PL_TOP, p->foot);
    }
    for (i = 0; i < p->rows; i++) {
        const float h = row_h(p, i);

        if (m->show.n > 0) {
            m->show.spot[i] = row_spot(p, y, y + h);
        } else if (i < m->n) {
            m->medal[i].spot = row_spot(p, y, y + h);
        }
        y += h;
    }
    if (m->show.n == 0 && m->first > 0) {
        m->up.r = (EidosUiRect){ (int)p->right - 6, (int)PL_TOP, 20, 18 };
    }
    if (m->show.n == 0 && m->first + m->n < m->total) {
        m->down.r = (EidosUiRect){ (int)p->right - 6, (int)p->foot - 18, 20, 18 };
    }
}

void ho_medals(EidosUiCtx *c, UiMedalsPage *m)
{
    const Page p = page_at(c, m);
    float least, most, note;
    FxPart part;

    pl_medal_left(c, m, &p.line, p.x, (float)m->in.safe_l + 157.5f);
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    if (pl_part(c, &part, "horos medals", m->n_manual > 0 ? 2 : m->show.n > 0, pl_medals_key(m), p.x + least, PL_TOP, (float)m->in.w, p.foot)) {
        if (m->n_manual > 0) {
            pl_band_row(c, p.s, &p.line, p.x, p.end, PL_TOP, p.foot, PL_NONE, 0);
            pl_medal_manual(c, p.s, m, &p.line, p.x, p.right - 7.5f);
        } else if (m->show.n > 0) {
            draw_menu(&p);
        } else {
            draw_list(&p);
        }
        fx_part_end(c, &part);
    }
    spots(&p);
    note = pl_medal_note(c, p.s, m, &p.line, p.x);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_say_over(c, &ho_talk_shape, &m->in, &m->say, note, PL_MEDAL_RGB);
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_CARD, m->top.title);
    pl_bar_count(c, p.s, &m->in, m->top.right);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}

void ho_rally(EidosUiCtx *c, UiRallyPage *m)
{
    pl_rally(c, 0, m);
}
