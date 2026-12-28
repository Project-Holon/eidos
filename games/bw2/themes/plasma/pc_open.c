/*
 * games/bw2/themes/plasma/pc_open.c -- what opens over the PC boxes: a
 * menu beside the chosen place, the marks, the list of boxes, the
 * wallpapers, the filter and its choices (pc_parts.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "pc_parts.h"

#include "ui_lang.h"

#define MENU_ROWS 6
#define MENU_MOST 8
#define FILTER_HEAD 37.5f       /* the row over the conditions, and the one under them */
#define NOTE_H 46.5f            /* the words under the choices             */

/* ---- the six marks ---- */

static void draw_mark(EidosUiCtx *c, int i, float x, float y, float r, u32 rgb)
{
    const float k = r / 11.0f;
    FxPoint q[PL_POINTS];
    int n;

    switch (i) {
    case 0:
        for (n = 0; n < PL_POINTS; n++) {
            q[n] = (FxPoint){ x + cosf((float)n * 0.5236f) * r, y + sinf((float)n * 0.5236f) * r };
        }
        pl_fill(c, q, PL_POINTS, rgb, 255);
        break;
    case 1:
        pl_fill(c, (const FxPoint[3]){ { x, y - r }, { x + r, y + r * 0.8f }, { x - r, y + r * 0.8f } }, 3, rgb, 255);
        break;
    case 2:
        pl_box(c, x - r * 0.82f, y - r * 0.82f, x + r * 0.82f, y + r * 0.82f, rgb, 255);
        break;
    case 3:
        pl_fill(c, (const FxPoint[6]){ { x - 12.0f * k, y - 4.0f * k }, { x - 8.0f * k, y - 10.0f * k }, { x - 3.0f * k, y - 10.0f * k },
                                       { x + 1.0f * k, y - 5.0f * k }, { x + 1.0f * k, y + 10.0f * k }, { x, y + 10.0f * k } }, 6, rgb, 255);
        pl_fill(c, (const FxPoint[6]){ { x - k, y - 5.0f * k }, { x + 3.0f * k, y - 10.0f * k }, { x + 8.0f * k, y - 10.0f * k },
                                       { x + 12.0f * k, y - 4.0f * k }, { x, y + 10.0f * k }, { x - k, y + 10.0f * k } }, 6, rgb, 255);
        break;
    case 4:
        for (n = 0; n < 5; n++) {
            const float a = -1.5708f + (float)n * 1.2566f;

            pl_fill(c, (const FxPoint[4]){ { x + cosf(a) * r * 1.1f, y + sinf(a) * r * 1.1f },
                                           { x + cosf(a + 0.6283f) * r * 0.45f, y + sinf(a + 0.6283f) * r * 0.45f }, { x, y },
                                           { x + cosf(a - 0.6283f) * r * 0.45f, y + sinf(a - 0.6283f) * r * 0.45f } }, 4, rgb, 255);
        }
        break;
    default:
        pl_fill(c, (const FxPoint[4]){ { x, y - r * 1.1f }, { x + r * 0.82f, y }, { x, y + r * 1.1f }, { x - r * 0.82f, y } }, 4, rgb, 255);
        break;
    }
}

/* ---- the menu ---- */

/* The column of the box the menu's piece begins at: beside what it is about. */
static int menu_column(const PcPage *p)
{
    const int at = p->m->chosen;

    if (p->m->at >= UI_PC_AT_PREV && p->m->at < UI_PC_AT_BOX) {
        return p->line.leans ? 0 : 1;
    }
    if (at >= UI_PC_PARTY && at < UI_PC_PLACES) {
        return p->line.leans ? ui_min(at - UI_PC_PARTY, PC_COLS - 2) : PC_COLS - 2;
    }
    return at < 0 ? 2 : at % PC_COLS < 3 ? at % PC_COLS + 1 : at % PC_COLS - 2;
}

/* What it is about keeps its light. */
static void draw_kept(const PcPage *p)
{
    const UiPcPage *m = p->m;
    const int at = m->chosen;

    pl_band(p->c, &p->line, p->xl, p->xr - 2.2f, PL_TOP, p->low - 1.0f, PC_DARK, 128);
    if (at >= 0 && at < UI_PC_PARTY && !(m->at >= UI_PC_AT_PREV && m->at < UI_PC_AT_BOX)) {
        const float l = p->x0 + (float)(at % PC_COLS) * p->cw, y = PL_TOP + (float)(at / PC_COLS) * p->ch;

        pc_wall(p, m->wall, m->boxes[m->box].hue, p->xl, p->xr, PL_TOP, p->low, y + 1.5f, y + p->ch - 1.5f, l + 1.5f, l + p->cw - 1.5f);
        pc_icon(p, m->place[at].icon, m->place[at].held, pc_cell_x(p, at % PC_COLS, y + p->ch / 2.0f), y + p->ch / 2.0f, 7, 0);
        pc_frame(p, l, l + p->cw, y, y + p->ch, PC_RED);
    }
}

static void menu_row(const PcPage *p, float l, float r, float y, float h, const char *label, int on, int off, int above, UiSpot *spot)
{
    const float mid = y + h / 2.0f, x = l + 18.0f;
    const u32 ink = off ? on ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim : pl_row_ink(p->s, on);
    char line[2][PL_LINE];
    int i, n;

    if (on) {
        pl_band_row(p->c, p->s, &p->line, l, r, y, y + h, PL_CHOSEN, PC_RED);
    }
    if (above) {
        pl_band(p->c, &p->line, l, r, y - 0.6f, y + 0.6f, p->s->dim, 255);
    }
    n = pl_lines(p->c, label, r - x - 9.0f, 4, 2, line);
    for (i = 0; i < n; i++) {
        const float at = mid + ((float)i - (float)(n - 1) / 2.0f) * 19.5f;

        pl_text(p->c, x + pl_off(&p->line, at), at, line[i], ink, pl_row_shadow(p->s, on), pl_text_fit(p->c, line[i], r - x - 9.0f, 4));
    }
    *spot = pl_band_spot(&p->line, l, r, y, y + h);
}

/* The question over its answers, in as many lines as it needs. */
static void ask(const PcPage *p, float l, float r, float room)
{
    char line[4][PL_LINE];
    int thirds = 4, n, i;
    float step;

    n = pl_lines(p->c, p->m->words, r - l - 24.0f, thirds, 4, line);
    if (n > 2) {
        thirds = 3;
        n = pl_lines(p->c, p->m->words, r - l - 24.0f, thirds, 4, line);
    }
    step = thirds == 4 ? 19.5f : 15.0f;
    for (i = 0; i < n; i++) {
        pc_words(p, l + 12.0f, PL_TOP + room / 2.0f + ((float)i - (float)(n - 1) / 2.0f) * step, line[i], 0, thirds);
    }
}

static void draw_marks(const PcPage *p, float l, float h)
{
    UiPcPage *m = p->m;
    const float tall = h * 4.0f / 3.0f;
    int i;

    for (i = 0; i < 6; i++) {
        const float x = l + (float)(i & 1) * p->cw, y = PL_TOP + (float)(i / 2) * tall, mid = y + tall / 2.0f;
        const float off = !p->line.leans && i / 2 == 1 ? tall * 0.09f : pl_off(&p->line, mid);

        if (i > 1 && (i & 1) == 0) {
            pl_band(p->c, &p->line, l, l + 2.0f * p->cw, y - 0.6f, y + 0.6f, p->s->dim, 153);
        }
        if ((i & 1) != 0) {
            pl_band(p->c, &p->line, x - 0.6f, x + 0.6f, y, y + tall, p->s->dim, 153);
        }
        draw_mark(p->c, i, x + p->cw / 2.0f + off, mid, 10.5f, (m->marks >> i & 1) != 0 ? PC_BLUE : p->s->dim);
        if (i == m->mark_cur) {
            pl_band_frame(p->c, &p->line, x + 3.0f, x + p->cw - 3.75f, y + 1.5f, y + tall - 1.5f, 2.775f, PC_RED);
        }
        m->mark[i].spot = pl_band_spot(&p->line, x, x + p->cw, y, y + tall);
    }
    for (i = 6; i < UI_PC_MARKS; i++) {
        menu_row(p, l, l + 2.0f * p->cw, PL_TOP + (float)(i - 2) * h, h, m->mark[i].label, i == m->mark_cur, m->mark[i].off, 1, &m->mark[i].spot);
    }
}

void pc_menu(const PcPage *p)
{
    UiPcPage *m = p->m;
    const int asks = m->open == UI_PC_ASK, head = asks ? 2 : 0;
    const int rows = ui_clamp(m->n_row + head, MENU_ROWS, MENU_MOST), seen = ui_min(m->n_row, rows - head);
    const int first = ui_clamp(m->row_first, 0, ui_max(0, m->n_row - seen));
    const float l = p->x0 + (float)menu_column(p) * p->cw, r = l + 2.0f * p->cw, h = (p->low - PL_TOP) / (float)rows;
    int i;

    draw_kept(p);
    pl_band_row(p->c, p->s, &p->line, l, r, PL_TOP, p->low, PL_REST, 0);
    if (m->open == UI_PC_MARK) {
        draw_marks(p, l, (p->low - PL_TOP) / (float)MENU_ROWS);
    } else {
        if (asks) {
            ask(p, l, r, h * 2.0f);
        }
        for (i = first; i < first + seen; i++) {
            const int at = i - first + head;

            menu_row(p, l, r, PL_TOP + (float)at * h, h, m->row[i].label, i == m->row_cur, m->row[i].off, at > 0, &m->row[i].spot);
        }
        if (head + seen < rows && seen > 0) {
            pl_band(p->c, &p->line, l, r, PL_TOP + (float)(head + seen) * h - 0.6f, PL_TOP + (float)(head + seen) * h + 0.6f, p->s->dim, 255);
        }
        if (seen < m->n_row) {
            const float up = PL_TOP + (float)head * h + 7.0f, down = p->low - 7.0f;

            m->rows_seen = seen;
            if (first > 0) {
                pl_arrow(p->c, r - 10.0f + pl_off(&p->line, up), up, -1.0f, 3.75f, p->s->ink);
            }
            if (first + seen < m->n_row) {
                pl_arrow(p->c, r - 10.0f + pl_off(&p->line, down), down, 1.0f, 3.75f, p->s->ink);
            }
        }
    }
    for (i = 0; i < 2; i++) {
        const float x = i == 0 ? l : r;

        pl_band(p->c, &p->line, x - 1.65f, x + 1.65f, PL_TOP, p->low, PL_INK, 255);
        pl_band(p->c, &p->line, x - 0.75f, x + 0.75f, PL_TOP, p->low, p->s->edge, 255);
    }
    m->panel = pl_band_spot(&p->line, l, r, PL_TOP, p->low);
}

/* ---- the list of boxes ---- */

static void draw_box(const PcPage *p, int i, float l, float x, float w, float y, float h)
{
    const UiPcBox *b = &p->m->boxes[i];
    const int on = i == p->m->box_cur, tall = p->line.leans;
    const float mid = y + h / 2.0f, x1 = x + 12.0f, wide = w - 27.0f, bar = mid + (tall ? 12.0f : 6.75f);
    const float at = mid - (tall ? 13.5f : 9.75f), low = tall ? mid + 1.5f : at;
    const u32 full = b->n >= UI_PC_PARTY ? PC_FULL : 0;
    char n[8];

    pl_band_row(p->c, p->s, &p->line, l, x + w, y, y + h, on ? PL_CHOSEN : PL_REST, PC_RED);
    snprintf(n, sizeof n, "%d", b->n);
    pc_words(p, x1, at, b->name, on, fx_text_w(p->c, b->name, UI_FONT_LARGE, 3) > wide - (tall ? 0.0f : 18.0f) ? 2 : 3);
    if (b->n > 0) {
        pl_text_right(p->c, x1 + wide + pl_off(&p->line, low), low, n, full != 0 ? full : pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 4);
    }
    pl_band(p->c, &p->line, x1, x1 + wide, bar, bar + 4.5f, p->s->dim, 128);
    if (b->n > 0) {
        pl_band(p->c, &p->line, x1, x1 + wide * (float)ui_min(b->n, UI_PC_PARTY) / (float)UI_PC_PARTY, bar, bar + 4.5f, full != 0 ? full : PC_BLUE, 255);
    }
    if (b->miss) {
        pl_band(p->c, &p->line, l, x + w, y, y + h, p->s->light ? p->s->ground : PC_DARK, p->s->light ? 168 : 140);
    }
}

void pc_box_list(const PcPage *p)
{
    UiPcPage *m = p->m;
    const int cols = p->line.leans ? 6 : 4, rows = ui_max(1, (m->n_box + cols - 1) / cols), cur = ui_clamp(m->box_cur, 0, ui_max(0, m->n_box - 1));
    const float w = (p->xr - p->x0) / (float)cols, h = (p->low - PL_TOP) / (float)rows;
    float x, y;
    int i;

    for (i = 0; i < rows * cols; i++) {
        const float l = i % cols == 0 ? p->xl : p->x0 + (float)(i % cols) * w;

        x = p->x0 + (float)(i % cols) * w;
        y = PL_TOP + (float)(i / cols) * h;
        if (i < m->n_box) {
            draw_box(p, i, l, x, w, y, h);
            m->boxes[i].file = pl_band_spot(&p->line, x, x + w, y, y + h);
        } else {
            pl_band_row(p->c, p->s, &p->line, l, x + w, y, y + h, PL_NONE, 0);
        }
    }
    pc_grid_lines(p, p->x0, w, cols, PL_TOP, h, rows);
    x = p->x0 + (float)(cur % cols) * w;
    y = PL_TOP + (float)(cur / cols) * h;
    pl_band_frame(p->c, &p->line, cur % cols == 0 && !p->line.leans ? 2.25f - pl_off(&p->line, y) : x + 2.5f, x + w - 1.5f, y + 0.75f, y + h - 0.75f, 3.0f, PC_RED);
    m->across_boxes = cols;
    m->panel = pl_band_spot(&p->line, p->line.leans ? p->x0 : (float)m->in.safe_l, p->xr, PL_TOP, p->low);
}

/* ---- the wallpapers ---- */

/* A lane's name in one line or two. */
static void wall_name(const PcPage *p, const char *s, float mid, float y, float w, int on)
{
    pl_two_lines(p->c, &p->line, mid, y, w - 5.0f, s, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 3);
}

/* Helix: a lane for each, the chosen one is wide. */
static void walls_leaning(const PcPage *p, int first, int n, int cur)
{
    UiPcPage *m = p->m;
    const float all = p->xr - p->x0, narrow = all / 6.0f * (p->w < 600.0f ? 0.86f : 0.9f);
    float x = p->x0;
    int i;

    for (i = first; i < first + 6; i++) {
        const int on = i == cur, there = i < n;
        const float w = cur >= first && cur < first + 6 && cur < n ? on ? all - 5.0f * narrow : narrow : all / 6.0f;

        if (there) {
            pc_wall(p, m->row[i].wall, 0x687080u, p->x0, p->xr, PL_TOP, p->low, PL_TOP, p->low, x, x + w);
        } else {
            pl_band_row(p->c, p->s, &p->line, x, x + w, PL_TOP, p->low, PL_NONE, 0);
        }
        pl_band_row(p->c, p->s, &p->line, x, x + w, p->low, p->foot, !there ? PL_NONE : on ? PL_CHOSEN : PL_REST, PC_RED);
        if (there) {
            wall_name(p, m->row[i].label, x + w / 2.0f + (on ? 3.0f : 0.0f), p->low + NOTE_H / 2.0f + 1.5f, w, on);
            m->row[i].spot = pl_band_spot(&p->line, x, x + w, PL_TOP, p->foot);
        }
        if (i > first) {
            pl_band(p->c, &p->line, x - 1.2f, x + 1.2f, PL_TOP, p->foot, PL_INK, 255);
            pl_band(p->c, &p->line, x - 0.525f, x + 0.525f, PL_TOP, p->foot, p->s->edge, 255);
        }
        if (on) {
            pl_band_frame(p->c, &p->line, x + 1.5f, x + w - 1.5f, PL_TOP + 0.75f, p->low - 0.75f, 3.0f, PC_RED);
        }
        x += w;
    }
}

/* Horos: two by four. */
static void walls_pointed(const PcPage *p, int first, int n, int cur)
{
    UiPcPage *m = p->m;
    const float w = (p->xr - p->x0) / 2.0f, h = (p->low - PL_TOP) / 4.0f, strip = 19.5f, half = p->x0 + w;
    int i;

    for (i = first; i < first + 8; i++) {
        const int right = (i - first) & 1, on = i == cur;
        const float y = PL_TOP + (float)((i - first) / 2) * h, l = right ? half : p->xl, r = right ? p->xr : half, name = y + h - strip / 2.0f;

        if (i >= n) {
            pl_band_row(p->c, p->s, &p->line, l, r, y, y + h, PL_NONE, 0);
            continue;
        }
        pc_wall(p, m->row[i].wall, 0x687080u, l, r, y - 3.0f, y + h + 3.0f, y, y + h - strip, l, r);
        pl_band_row(p->c, p->s, &p->line, l, r, y + h - strip, y + h, on ? PL_CHOSEN : PL_REST, right ? PC_RED : p->s->on_top);
        pc_words(p, (right ? half : 0.0f) + 16.5f, name, m->row[i].label, on, pl_text_fit(p->c, m->row[i].label, w - 24.0f, 4));
        if (on) {
            pl_band_frame(p->c, &p->line, right ? l + 3.75f : 1.5f - pl_off(&p->line, y), r - 3.75f, y + 0.75f, y + h - 0.75f, 3.0f, PC_RED);
        }
        m->row[i].spot = pl_band_spot(&p->line, right ? half : p->x0, r, y, y + h);
    }
    for (i = 1; i < 4; i++) {
        pl_band(p->c, &p->line, p->xl, p->xr, PL_TOP + (float)i * h - 0.9f, PL_TOP + (float)i * h + 0.9f, PL_INK, 255);
    }
    pl_band(p->c, &p->line, half - 1.5f, half + 1.5f, PL_TOP, p->foot, PL_INK, 255);
    pl_band(p->c, &p->line, half - 0.6f, half + 0.6f, PL_TOP, p->foot, p->s->edge, 255);
}

void pc_wallpapers(const PcPage *p)
{
    UiPcPage *m = p->m;
    const int page = p->line.leans ? 6 : 8, n = m->n_row > 0 && m->row[m->n_row - 1].wall == NULL ? m->n_row - 1 : m->n_row;
    const int cur = m->row_cur, first = ui_clamp(cur, 0, ui_max(0, n - 1)) / page * page;
    static char words[200];

    if (p->line.leans) {
        walls_leaning(p, first, n, cur);
    } else {
        walls_pointed(p, first, n, cur);
    }
    m->across_rows = p->line.leans ? page : 2;
    m->panel = pl_band_spot(&p->line, p->line.leans ? p->x0 : (float)m->in.safe_l, p->xr, PL_TOP, p->foot);
    if (n < m->n_row) {             /* the way out, over the field */
        const float w = fx_text_w(p->c, m->row[n].label, UI_FONT_LARGE, 4) + 27.0f, y = p->foot - 90.0f;
        const float x = p->line.leans ? (float)m->in.safe_l : p->w - w;

        pl_box(p->c, x - 1.5f, y - 1.5f, x + w + 1.5f, y + 24.0f, PL_INK, 255);
        pl_shade(p->c, (const FxPoint[4]){ { x, y }, { x + w, y }, { x + w, y + 22.5f }, { x, y + 22.5f } }, 4, cur == n ? p->s->on_top : p->s->row_top,
                 cur == n ? p->s->on_low : p->s->row_low);
        pl_box(p->c, x, y, x + 4.5f, y + 22.5f, cur == n ? PC_RED : p->s->dim, 255);
        pl_text(p->c, x + 15.0f, y + 11.25f, m->row[n].label, pl_row_ink(p->s, cur == n), pl_row_shadow(p->s, cur == n), 4);
        m->row[n].spot.r = (EidosUiRect){ (int)x, (int)y - 2, (int)w, 27 };
    }
    if (n > page) {
        snprintf(words, sizeof words, "%s   %d/%d", m->words, first / page + 1, (n + page - 1) / page);
        m->hints.right = words;
    }
}

/* ---- the filter ---- */

/* The conditions' place: from, to, and on row y where words begin and end. */
static void filter_sides(const PcPage *p, float *l, float *r)
{
    *l = p->line.leans ? -105.0f : p->d;
    *r = p->line.leans ? p->x0 : p->w + 150.0f;
}

static float filter_x(const PcPage *p, float y)
{
    return p->line.leans ? (float)p->m->in.safe_l + 13.5f : p->d + 13.5f + pl_off(&p->line, y);
}

static float filter_end(const PcPage *p, float y)
{
    return p->line.leans ? p->x0 + pl_off(&p->line, y) - 10.5f : p->w - (float)p->m->in.safe_r - 10.5f;
}

static void draw_condition(const PcPage *p, int i, float y, float h)
{
    UiPcCondition *q = &p->m->filter.row[i];
    const int on = i == p->m->filter.cur;
    const float mid = y + h / 2.0f, x = filter_x(p, mid), end = filter_end(p, mid);
    const u32 soft = on ? pl_mix(p->s->on_ink, 0x808890u, 0.45f) : p->s->dim;
    const s32 shadow = pl_row_shadow(p->s, on);
    float l, r;

    filter_sides(p, &l, &r);
    pl_band_row(p->c, p->s, &p->line, l, r, y, y + h, on ? PL_CHOSEN : PL_REST, PC_RED);
    pl_text(p->c, x, mid, q->label, soft, shadow, 3);
    if (q->type != UI_NO_VALUE) {
        pl_type_sized(p->c, end - 32.0f * fx_dot(p->c, 4), mid - 8.0f * fx_dot(p->c, 4), q->type, 4);
    } else {
        const float room = end - x - fx_text_w(p->c, q->label, UI_FONT_LARGE, 3) - 7.0f;

        pl_text_right(p->c, end, mid, q->value, q->set ? pl_row_ink(p->s, on) : soft, shadow,
                      fx_text_w(p->c, q->value, UI_FONT_LARGE, 3) > room ? 2 : pl_text_fit(p->c, q->value, room, 4));
    }
    q->spot = pl_band_spot(&p->line, p->line.leans ? 0.0f : l, p->line.leans ? r : p->w, y, y + h);
}

/* ON and RESET, i 0 and 1, side by side. */
static void draw_command(const PcPage *p, int i, UiPcButton *b, float l, float r, float cut)
{
    const float y = p->foot - FILTER_HEAD, mid = p->foot - FILTER_HEAD / 2.0f;
    const int on = p->m->filter.cur == UI_PC_TURN + i;
    const float x0 = i == 0 ? l : cut, x1 = i == 0 ? cut : r;
    const float a = i == 0 ? filter_x(p, mid) - 13.5f : cut + pl_off(&p->line, mid);
    const float z = i == 0 ? cut + pl_off(&p->line, mid) : filter_end(p, mid) + 10.5f;

    pl_band_row(p->c, p->s, &p->line, x0, x1, y, p->foot, on ? PL_CHOSEN : PL_REST, PC_RED);
    pl_text(p->c, (a + z - fx_text_w(p->c, b->label, UI_FONT_LARGE, 4)) / 2.0f, mid, b->label, b->off ? p->s->dim : pl_row_ink(p->s, on),
            pl_row_shadow(p->s, on), 4);
    b->spot = pl_band_spot(&p->line, fmaxf(x0, p->line.leans ? 0.0f : p->d), fminf(x1, p->line.leans ? p->x0 : p->w), y, p->foot);
}

void pc_filter(const PcPage *p)
{
    UiPcPage *m = p->m;
    const float h = (p->foot - PL_TOP - 2.0f * FILTER_HEAD) / (float)UI_PC_CONDITIONS, top = PL_TOP + FILTER_HEAD, mid = PL_TOP + FILTER_HEAD / 2.0f;
    const char *const head = m->filter.found_brief[0] != '\0' ? m->filter.found_brief : m->top.title;
    const float cut_y = p->foot - FILTER_HEAD / 2.0f;
    const float cut = (p->line.leans ? (13.5f + p->x0) / 2.0f - 6.75f : (p->d + p->w) / 2.0f + 9.0f) - (p->line.leans ? pl_off(&p->line, cut_y) : 0.0f);
    float l, r;
    int i;

    filter_sides(p, &l, &r);
    pl_band_row(p->c, p->s, &p->line, l, r, PL_TOP, top, PL_NONE, 0);
    pl_text(p->c, filter_x(p, mid), mid, head, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, head, filter_end(p, mid) - filter_x(p, mid), 6));
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        draw_condition(p, i, top + (float)i * h, h);
    }
    draw_command(p, 0, &m->filter.turn, l, r, cut);
    draw_command(p, 1, &m->filter.reset, l, r, cut);
    for (i = 0; i <= UI_PC_CONDITIONS; i++) {
        pl_band(p->c, &p->line, l, r, top + (float)i * h - 0.675f, top + (float)i * h + 0.675f, p->s->dim, 255);
    }
    pl_band(p->c, &p->line, cut - 0.675f, cut + 0.675f, p->foot - FILTER_HEAD, p->foot, p->s->dim, 255);
    if (m->filter.cur >= 0 && m->filter.cur < UI_PC_CONDITIONS) {
        const float y = top + (float)m->filter.cur * h;

        pl_band_frame(p->c, &p->line, p->line.leans ? 2.25f - pl_off(&p->line, y) : p->d + 3.75f, p->line.leans ? p->x0 - 3.75f : p->w + 60.0f, y + 0.75f,
                      y + h - 0.75f, 2.775f, PC_RED);
        if (p->line.leans) {
            pl_box(p->c, 0.0f, y + 0.75f, 2.775f, y + h - 0.75f, PC_RED, 255);
        }
    }
    pl_seam(p->c, p->s, &p->line, p->line.leans ? p->x0 : p->d, PL_TOP, p->foot, 1);
    m->panel = pl_band_spot(&p->line, p->line.leans ? 0.0f : p->d, p->line.leans ? p->x0 : p->w, PL_TOP, p->foot);
}

static int choice_columns(const PcPage *p)
{
    const UiPcPage *m = p->m;

    switch (m->choice.of) {
    case UI_PC_BY_GENDER:
    case UI_PC_BY_ITEM:
        return 1;
    case UI_PC_BY_MARK:
        return 2;
    case UI_PC_BY_ABILITY:
        return p->line.leans ? m->choice.letters ? 6 : 4 : m->choice.letters ? 4 : 3;
    default:
        return p->line.leans ? 6 : 4;
    }
}

static void draw_choice(const PcPage *p, const UiPcChoice *q, int index, float x, float w, float y, float h, int on, int thirds)
{
    const float mid = y + h / 2.0f, at = x + w / 2.0f + pl_off(&p->line, mid) + (p->line.leans ? 0.0f : 2.25f);

    if (q->set) {
        pl_tick(p->c, x + w - 12.0f + pl_off(&p->line, y + 9.0f), y + 9.0f, on ? p->s->on_ink : p->s->accent);
    }
    if (q->type != UI_NO_VALUE) {
        pl_type_sized(p->c, at - 16.0f * fx_dot(p->c, 5), mid - 8.0f * fx_dot(p->c, 5), q->type, 5);
    } else if (p->m->choice.of == UI_PC_BY_MARK && index >= 1 && index <= 6) {
        draw_mark(p->c, index - 1, at, mid, fminf(18.0f, h / 2.0f - 9.0f), q->set ? PC_BLUE : p->s->dim);
    } else if (p->m->choice.of == UI_PC_BY_GENDER && (index == 1 || index == 2)) {
        pl_sex(p->c, at - 4.0f * fx_dot(p->c, 8), mid, index - 1, 8);
    } else {
        pl_text(p->c, at - fx_text_w(p->c, q->label, UI_FONT_LARGE, thirds) / 2.0f, mid, q->label, q->off ? p->s->dim : pl_row_ink(p->s, on),
                q->off ? -1 : pl_row_shadow(p->s, on), thirds);
    }
}

/* What the chosen one does, or what is asked. */
static void choice_note(const PcPage *p, float y)
{
    const UiPcPage *m = p->m;
    const char *const s = m->choice.note[0] != '\0' ? m->choice.note : m->choice.what[0] != '\0' ? m->choice.what : m->choice.ask;
    const float x = p->line.leans ? p->x0 + 13.5f : (float)m->in.safe_l + 13.5f, room = p->xr + (p->line.leans ? 0.0f : pl_off(&p->line, y)) - 15.0f - x;
    char line[3][PL_LINE];
    int thirds = 4, n = pl_lines(p->c, s, room, 4, 3, line), i;

    if (n > 2) {
        thirds = 3;
        n = pl_lines(p->c, s, room, 3, 3, line);
    }
    pl_band_row(p->c, p->s, &p->line, p->xl, p->xr, y, p->foot, PL_REST, 0);
    pl_band(p->c, &p->line, p->xl, p->xr, y - 1.05f, y + 3.6f, PL_INK, 255);
    pl_band(p->c, &p->line, p->xl, p->xr, y, y + 2.55f, p->s->accent, 255);
    for (i = 0; i < n; i++) {
        const float at = y + 24.75f + ((float)i - (float)(n - 1) / 2.0f) * (n > 2 ? 13.0f : 17.25f);

        pl_text(p->c, x + (p->line.leans ? pl_off(&p->line, at) : 0.0f), at, line[i], p->s->ink, pl_row_shadow(p->s, 0), thirds);
    }
}

void pc_choices(const PcPage *p)
{
    UiPcPage *m = p->m;
    const int cols = choice_columns(p), all = (m->choice.n + cols - 1) / cols, rows = ui_max(1, ui_min(all, ui_min(7, UI_PC_CHOICES / cols)));
    const float low = p->foot - NOTE_H, w = (p->xr - p->x0) / (float)cols, h = (low - PL_TOP) / (float)rows;
    int i, thirds = m->choice.letters ? 7 : 4;

    for (i = 0; !m->choice.letters && i < rows * cols && m->choice.first + i < m->choice.n; i++) {
        thirds = ui_min(thirds, pl_text_fit(p->c, m->choice.row[i].label, w - 15.0f, 4));
    }
    for (i = 0; i < rows * cols; i++) {
        const int index = m->choice.first + i, on = index == m->choice.cur;
        const float x = p->x0 + (float)(i % cols) * w, l = i % cols == 0 ? p->xl : x, y = PL_TOP + (float)(i / cols) * h;

        pl_band_row(p->c, p->s, &p->line, l, x + w, y, y + h, index >= m->choice.n ? PL_NONE : on ? PL_CHOSEN : PL_REST, PC_RED);
        if (index < m->choice.n) {
            draw_choice(p, &m->choice.row[i], index, x, w, y, h, on, index == 0 ? 4 : thirds);
            m->choice.row[i].spot = pl_band_spot(&p->line, x, x + w, y, y + h);
        }
    }
    pc_grid_lines(p, p->x0, w, cols, PL_TOP, h, rows);
    i = m->choice.cur - m->choice.first;
    if (i >= 0 && i < rows * cols) {
        const float x = p->x0 + (float)(i % cols) * w, y = PL_TOP + (float)(i / cols) * h;

        pl_band_frame(p->c, &p->line, i % cols == 0 && !p->line.leans ? 2.25f - pl_off(&p->line, y) : x + (i % cols == 0 ? 3.75f : 1.5f),
                      x + w - (i % cols == cols - 1 ? 3.75f : 1.5f), y + 0.75f, y + h - 0.75f, 3.0f, PC_RED);
    }
    choice_note(p, low);
    if (m->choice.first > 0) {
        pl_arrow(p->c, p->xr + pl_off(&p->line, PL_TOP + 9.0f) - 10.5f, PL_TOP + 9.0f, -1.0f, 3.75f, p->s->ink);
    }
    if (m->choice.first + rows * cols < m->choice.n) {
        pl_arrow(p->c, p->xr + pl_off(&p->line, low - 9.0f) - 10.5f, low - 9.0f, 1.0f, 3.75f, p->s->ink);
    }
    m->choice.seen = rows * cols;
    m->choice.across = cols;
    m->panel = pl_band_spot(&p->line, p->line.leans ? p->x0 : (float)m->in.safe_l, p->xr, PL_TOP, p->foot);
}
