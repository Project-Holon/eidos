/*
 * games/bw2/themes/achroma/manual.c -- the Help program of the Pokemon
 * Center's PC: its list on the black side, on paper what the chosen line
 * opens, the next list or the topic with its picture.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define PAPER_X 250.0f          /* the paper's edge on row 360 */
#define ROW_TOP 43.0f
#define ROW_H 36.0f
#define ROW_STEP 40.0f
#define WORD_X 20.0f
#define OPEN_FIRST 47.0f        /* the paper's list: the first line's middle */
#define OPEN_STEP 30.0f
#define OPEN_MOST 10
#define NEW_RGB 0xF85040u

#define PICTURE_Y 67.0f

typedef struct Look {
    EidosUiCtx *c;
    UiManualPage *m;
    AcSheet s;
    int light, n;       /* n: lines that fit */
    float right, foot;
} Look;

static void draw_row(const Look *l, int i, int thirds)
{
    EidosUiCtx *c = l->c;
    UiManualRow *r = &l->m->row[i];
    const int on = i == l->m->cur, open = on && l->m->step == UI_MANUAL_READ;
    const float y = ROW_TOP + ROW_STEP * (float)i, mid = y + ROW_H / 2.0f;
    /* the open topic's line reaches the paper */
    const float end = ac_edge(&l->s, y + ROW_H) - (open ? 0.0f : 17.0f), left = -40.0f;
    const int white = on != l->light;
    const u32 top = white ? 0xF8F8F8u : 0x383838u, low = white ? 0xD8D8D8u : 0x202020u;

    ac_strip(c, left, end, y, ROW_H, 0.0f, AC_BLACK, AC_BLACK);
    ac_strip(c, left, end, y, ROW_H, 1.0f, top, low);
    if (on) {
        ac_strip(c, left, 1.0f, y, ROW_H, 1.0f, AC_GREEN, AC_GREEN);
    }
    ac_text(c, WORD_X + (float)l->m->in.safe_l, mid - (thirds > 3 ? 9.0f : 7.0f), r->label, AC_WHITE, white, UI_FONT_LARGE, thirds);
    if (r->unread) {
        ac_text_right(c, end - 6.0f, mid - 7.0f, ui_tr("NEW!"), NEW_RGB, white, 3);
    }
    memset(&r->spot, 0, sizeof r->spot);
    r->spot.r = ui_rect(0, (int)y, (int)end, (int)ROW_H);
}

static void draw_list(const Look *l)
{
    UiManualPage *m = l->m;
    const u32 ink = l->light ? AC_INK : AC_WHITE;
    const float x = WORD_X + (float)m->in.safe_l + 4.0f;
    int i, thirds = 4;

    for (i = 0; i < l->n; i++) {        /* one size for all */
        const float end = ac_edge(&l->s, ROW_TOP + ROW_STEP * (float)i + ROW_H) - 17.0f;
        const float sign = m->row[i].unread ? fx_text_w(l->c, ui_tr("NEW!"), UI_FONT_LARGE, 3) + 12.0f : 0.0f;

        thirds = ac_size_for(l->c, m->row[i].label, end - WORD_X - (float)m->in.safe_l - sign, thirds);
    }
    for (i = 0; i < l->n; i++) {
        draw_row(l, i, thirds);
    }
    if (m->first > 0) {
        ac_arrow(l->c, x, ROW_TOP - 9.0f, 5.0f, 0, ink);
    }
    if (m->first + l->n < m->total) {
        ac_arrow(l->c, x, ROW_TOP + ROW_STEP * (float)l->n + 4.0f, 5.0f, 1, ink);
    }
    m->list.r = ui_rect(0, (int)ROW_TOP - 16, (int)ac_edge(&l->s, l->foot), (int)(l->foot - ROW_TOP) + 16);
}

/* What the chosen line opens. */
static void draw_open(const Look *l)
{
    const UiManualPage *m = l->m;
    const int n = ui_min(m->n_open, OPEN_MOST);
    int i, thirds = 4;

    for (i = 0; i < n; i++) {
        thirds = ac_size_for(l->c, m->open[i], l->right - ac_edge(&l->s, OPEN_FIRST + OPEN_STEP * (float)i) - 26.0f, thirds);
    }
    for (i = 0; i < n; i++) {
        const float y = OPEN_FIRST + OPEN_STEP * (float)i;

        ac_ink(l->c, &ac_paper, floorf(ac_edge(&l->s, y) + 24.0f), y - (thirds > 3 ? 9.0f : 7.0f), m->open[i], UI_FONT_LARGE, thirds);
    }
    if (m->open_total > n) {
        char t[24];

        snprintf(t, sizeof t, "%d/%d", n, m->open_total);
        ac_text_right(l->c, l->right, l->foot - 24.0f, t, 0x808080u, 1, 4);
    }
}

static void turn_spot(UiSpot *s, float x, float y)
{
    s->r = ui_rect((int)x - 14, (int)y - 14, 26, 28);
}

/* The game's picture, middle of the paper at its foot: two thirds of its size, whole where the window is taller.  Returns its foot. */
static float draw_picture(const Look *l, const UiImage *im)
{
    const int thirds = l->m->in.h >= 460 && l->right - ac_edge(&l->s, PICTURE_Y) > (float)im->w + 18.0f ? 3 : 2;
    const float dot = (float)fx_px(l->c, thirds) / (float)ui_canvas_sub(l->c->canvas), w = (float)im->w * dot, h = (float)im->h * dot;
    const float x = floorf(fmaxf(ac_edge(&l->s, PICTURE_Y) + 18.0f, (ac_edge(&l->s, PICTURE_Y + h) + 16.0f + l->right - w) / 2.0f));

    ac_box(l->c, (int)x - 1, (int)PICTURE_Y - 1, (int)ceilf(w) + 2, (int)ceilf(h) + 2, AC_BLACK);
    fx_image(l->c, x, PICTURE_Y, im, thirds, 255, 0, 0);
    return PICTURE_Y + h;
}

/* The topic's page; its number stands at the foot, between arrows once it is open. */
static void draw_topic(const Look *l)
{
    UiManualPage *m = l->m;
    const float x = ac_edge(&l->s, 50.0f) + 16.0f, low = l->foot - (m->hints.right[0] != '\0' ? 38.0f : 24.0f);
    AcPara p = { &l->s, 16.0f, 84.0f, l->right, 20.0f, 0, 4, 1, 0, 0 };
    const float gap = 8.0f;
    float room = low;
    const char *s;

    ac_ink(l->c, &ac_paper, x, 38.0f, m->title, UI_FONT_LARGE, ac_size_for(l->c, m->title, l->right - x, m->picture != NULL ? 5 : 6));
    if (m->picture != NULL) {
        p.y = draw_picture(l, m->picture) + 9.0f;
        p.step = 18.0f;
    }
    for (s = m->flat; (s = strstr(s, "\n\n")) != NULL; s += 2) {
        room -= gap;
    }
    p.max = (int)((room - p.y) / p.step);
    ac_paras(l->c, &p, gap, m->flat);
    if (m->pages > 1) {
        const int turn = m->step == UI_MANUAL_READ;
        const float end = l->right - (turn ? 14.0f : 0.0f);
        char t[24];

        snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
        ac_text_right(l->c, end, low, t, 0x808080u, 1, 4);
        if (turn) {
            const float back = end - fx_text_w(l->c, t, UI_FONT_LARGE, 4) - 13.0f, y = low + 10.0f;

            if (m->page > 0) {
                ac_arrow(l->c, back, y, 6.0f, 2, AC_INK);
                turn_spot(&m->prev, back, y);
            }
            if (m->page < m->pages - 1) {
                ac_arrow(l->c, l->right - 3.0f, y, 6.0f, 3, AC_INK);
                turn_spot(&m->next, l->right - 3.0f, y);
            }
        }
    }
}

void ac_manual(EidosUiCtx *c, UiManualPage *m)
{
    Look l = { c, m, ac_page_sheet(&m->in, PAPER_X, AC_GREEN), m->in.look == AC_LOOK_WHITE2, 0, (float)(m->in.w - m->in.safe_r - 12),
               (float)(m->in.h - AC_FOOT_H(m->in.large_bars)) };
    FxPart f;

    ac_page_all(&m->in, &m->panel);
    memset(&m->prev, 0, sizeof m->prev);
    memset(&m->next, 0, sizeof m->next);
    memset(&m->back_spot, 0, sizeof m->back_spot);
    memset(&m->list, 0, sizeof m->list);
    if (fx_part_begin(c, &f, "manual ground", fx_key(0, &l.light, sizeof l.light), 0, 0, m->in.w, m->in.h)) {
        ac_cross_ground(c, &m->in);
        ac_black_side(c, ac_edge(&l.s, 360.0f) - 4.0f, 360, l.light);
        ac_sheet(c, &l.s, &ac_paper);
        fx_part_end(c, &f);
    }
    m->seen = ui_clamp((int)((l.foot - ROW_TOP) / ROW_STEP), 6, UI_MANUAL_ROWS);
    l.n = ui_min(m->n, m->seen);
    if (m->hints.right == NULL || m->hints.right[0] == '\0') {
        m->hints.right = m->say;        /* "Please select a category." */
    }
    draw_list(&l);
    if (m->step <= UI_MANUAL_CATEGORIES) {
        draw_open(&l);
    } else {
        draw_topic(&l);
    }
    ac_page_top(c, &m->in, &m->top, AC_GREEN, AC_GREEN);
    ac_hints(c, &m->in, &m->hints, AC_GREEN, l.light);
}
