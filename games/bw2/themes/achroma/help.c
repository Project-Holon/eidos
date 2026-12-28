/*
 * games/bw2/themes/achroma/help.c -- a page of help: the topics on paper, the
 * open one's words on the black side.  A help without topics has them on the
 * paper, beside the game's picture of the page.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"

#define BLACK_X 232.0f
#define PAPER_X 260.0f
#define FIRST_ROW 54.0f
#define STEP 43.0f
#define PAGES_ROW 326.0f        /* the arrows and the page's number */
/* a help without topics: its picture on the black side, its words on a wider paper */
#define ALONE_X 118.0f
#define ALONE_LINES 80.0f
#define ALONE_MID 88.0f         /* the picture's middle */

static void turn_spot(UiSpot *s, float x, float y, int shown)
{
    memset(s, 0, sizeof *s);
    if (shown) {
        s->r.x = (int)x - 10;
        s->r.y = (int)y - 12;
        s->r.w = 24;
        s->r.h = 24;
    }
}

/* "2/12" between its two arrows. */
static void draw_turn(EidosUiCtx *c, UiHelpPage *m, float x, float row, int pages)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const u32 ink = light ? AC_INK : AC_WHITE;
    char t[24];
    float end;

    turn_spot(&m->prev, x + 8.0f, row, pages > 1);
    turn_spot(&m->next, x + 8.0f, row, 0);
    if (pages > 1) {
        snprintf(t, sizeof t, "%d/%d", m->page + 1, pages);
        ac_arrow(c, x + 8.0f, row, 6.0f, 2, ink);
        ac_text(c, x + 22.0f, row - 10.0f, t, AC_WHITE, light, UI_FONT_LARGE, 4);
        end = x + 22.0f + fx_text_w(c, t, UI_FONT_LARGE, 4) + 14.0f;
        ac_arrow(c, end, row, 6.0f, 3, ink);
        turn_spot(&m->next, end, row, 1);
    }
}

static void draw_words(EidosUiCtx *c, UiHelpPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, pages = m->cur >= 0 && m->cur < m->n ? m->topic[m->cur].pages : 1;
    const float x = (float)(m->in.safe_l + 18), row = (float)(m->in.h - 360) + PAGES_ROW - (m->in.large_bars ? 10.0f : 0.0f);
    const float wide = 262.0f - 18.0f + (float)(m->in.w - 640);
    const AcPara p = { NULL, x, 70.0f, x + wide, 21.0f, (int)((row - 80.0f) / 21.0f), 4, 0, AC_WHITE, light };
    char t[1024];

    ac_text(c, x, 40.0f, m->title, AC_WHITE, light, UI_FONT_LARGE, ac_size_for(c, m->title, wide + 20.0f, 4));
    ac_join_lines(t, sizeof t, m->words);
    ac_para(c, &p, t);
    draw_turn(c, m, x, row, pages);
}

static void draw_alone(EidosUiCtx *c, UiHelpPage *m, const AcSheet *s)
{
    const float up = (float)(m->in.h - 360) / 2.0f, right = (float)(m->in.w - m->in.safe_r - 12);
    const float mid = ALONE_MID + (float)m->in.safe_l + (float)(m->in.w - 640) / 6.0f, x = ac_edge(s, 58.0f) + 16.0f;
    float wide = 0.0f;
    int i, n = ui_min(m->n_line, UI_HELP_LINES), thirds = 5;
    char t[1024];

    if (m->mark != NULL) {
        fx_image(c, mid - (float)m->mark->w * 4.0f / 3.0f, up + 130.0f - (float)m->mark->h * 4.0f / 3.0f, m->mark, 8, 255, 0, 0);
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->n_page);
    draw_turn(c, m, floorf(mid - fx_text_w(c, t, UI_FONT_LARGE, 4) / 2.0f) - 22.0f, up + 222.0f, m->n_page);
    ac_ink(c, &ac_paper, x, 40.0f, m->title, UI_FONT_LARGE, ac_size_for(c, m->title, right - x, 6));
    for (i = 0; i < n; i++) {
        wide = fmaxf(wide, fx_text_w(c, m->line[i], UI_FONT_LARGE, 3));
    }
    if (n == 0 || wide * 5.0f / 3.0f > right - ac_edge(s, ALONE_LINES) - 16.0f) {
        thirds = 4;
    }
    if (n > 0 && wide * (float)thirds / 3.0f <= right - ac_edge(s, ALONE_LINES) - 16.0f) {
        for (i = 0; i < n; i++) {                               /* as the game breaks them */
            const float y = ALONE_LINES + (float)i * (thirds == 5 ? 29.0f : 22.0f);

            ac_ink(c, &ac_paper, floorf(ac_edge(s, y + 8.0f) + 16.0f), y, m->line[i], UI_FONT_LARGE, thirds);
        }
    } else {
        const AcPara p = { s, 16.0f, ALONE_LINES, right, 22.0f, (m->in.h - AC_FOOT_H(m->in.large_bars) - 84) / 22, 4, 1, 0, 0 };

        ac_join_lines(t, sizeof t, m->words);
        ac_para(c, &p, t);
    }
}

void ac_help(EidosUiCtx *c, UiHelpPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, alone = m->n == 0, key[2] = { light, alone };
    const AcSheet s = ac_page_sheet(&m->in, alone ? ALONE_X - (float)(m->in.w - 640) * 2.0f / 3.0f : PAPER_X, AC_GREEN);
    const float right = (float)(m->in.w - m->in.safe_r - 12), foot = (float)(m->in.h - AC_FOOT_H(m->in.large_bars));
    const float step = m->n > 0 ? fminf(STEP, (foot - 24.0f) / (float)m->n) : STEP, h = step < STEP ? step - 5.0f : 36.0f;
    const float first = step < STEP ? 24.0f + step / 2.0f : FIRST_ROW;
    int i, thirds = step < 34.0f ? 4 : 6;
    FxPart f;

    ac_page_all(&m->in, &m->panel);
    if (fx_part_begin(c, &f, "help ground", fx_key(0, key, sizeof key), 0, 0, m->in.w, m->in.h)) {
        ac_cross_ground(c, &m->in);
        ac_black_side(c, alone ? ac_edge(&s, 360.0f) + 4.0f : BLACK_X + (float)(m->in.w - 640), 360, light);
        ac_sheet(c, &s, &ac_paper);
        fx_part_end(c, &f);
    }
    if (alone) {
        draw_alone(c, m, &s);
    } else {
        draw_words(c, m);
    }
    for (i = 0; i < m->n && i < UI_HELP_TOPICS; i++) {      /* one size for all */
        const float y = first + (float)i * step;

        thirds = ac_size_for(c, m->topic[i].label, right - ac_edge(&s, y) - 60.0f, thirds);
    }
    for (i = 0; i < m->n && i < UI_HELP_TOPICS; i++) {
        const float y = first + (float)i * step, x = ac_edge(&s, y) + 26.0f;
        const float end = ac_list_row(c, &s, &m->in, y, h, 14.0f, i == m->cur ? AC_RUN(m->cur_age) : 0.0f, AC_GREEN, &m->topic[i].spot);
        char t[16];

        snprintf(t, sizeof t, "%d", m->topic[i].pages);
        ac_row_text(c, &ac_paper, end, y, x, y - (thirds > 4 ? 14.0f * (float)thirds / 6.0f : 9.0f), m->topic[i].label, thirds);
        ac_row_text(c, &ac_paper, end, y, right - fx_text_w(c, t, UI_FONT_LARGE, 4), y - 9.0f, t, 4);
    }
    ac_page_top(c, &m->in, &m->top, AC_GREEN, AC_GREEN);
    ac_hints(c, &m->in, &m->hints, AC_GREEN, light);
}
