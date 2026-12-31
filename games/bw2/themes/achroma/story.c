/*
 * games/bw2/themes/achroma/story.c -- a Pokestar Studios film that is being
 * made, as a page: who stars in it on the page over a black strip, as in the
 * summary, and on the paper what it is about, the scenes of its script or
 * what a costar has; the other pages are rows at the paper's foot.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define PAPER_X 172.0f
#define STRIP_Y 238.0f
#define TOP 30.0f               /* the paper's first row                       */
#define BUTTON 32.0f            /* a row of another page                       */
#define CAST_ROWS 6             /* Ability, item, four moves                   */
#define MARKED 39.0f            /* from the edge to a scene: room for the tick */

typedef struct Page {
    EidosUiCtx *c;
    UiBattle *m;
    AcSheet s;
    int light;
    float right, up, low;       /* the lines' end; the left side stands that much higher; the rows end here */
    u32 rgb, named;             /* its colour, and that as letters on paper    */
} Page;

/* Who stands there, or the film's title. */
static void draw_strip(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiBattle *m = p->m;
    const UiPageMon *q = &m->mon[0];
    const float x = (float)m->in.safe_l + 14.0f, y = STRIP_Y - p->up + 7.0f, w = p->s.x - 6.0f - x;
    char t[32];
    int thirds;

    if (m->story != UI_STORY_CAST) {
        const AcPara title = { NULL, x, y + 21.0f, x + w, 24.0f, 3, ac_words_size(c, m->film, w, 5), 0, AC_WHITE, p->light };

        ac_text(c, x, y, m->part_title, p->rgb, p->light, UI_FONT_LARGE, 4);
        ac_para(c, &title, m->film);
        return;
    }
    thirds = ac_size_for(c, q->name, ac_strip_end(&p->s, y + 14.0f) - x - 24.0f, 6);
    ac_text(c, x, y + (thirds == 6 ? 0.0f : 4.0f), q->name, AC_WHITE, p->light, UI_FONT_LARGE, thirds);
    if (q->gender < 2) {
        const UiImage *im = ac_picture(q->gender == 0 ? "sex-male" : "sex-female");

        if (im != NULL) {
            fx_image(c, floorf(x + fx_text_w(c, q->name, UI_FONT_LARGE, thirds) + 6.0f), y + 4.0f, im, 3, 255, 0, 0);
        }
    }
    snprintf(t, sizeof t, ui_tr("Lv.%d"), q->level);
    ac_text(c, x, y + 27.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    ac_type(c, x, y + 54.0f, m->type[0]);
    if (m->type[1] != UI_NO_VALUE) {
        ac_type(c, x + 35.0f, y + 54.0f, m->type[1]);
    }
}

static void draw_about(const Page *p)
{
    float y = TOP + 16.0f;
    int i;

    for (i = 0; i < p->m->n_part; i++) {
        const AcPara words = { &p->s, 20.0f, y + 23.0f, p->right, 22.0f, 5, 4, 1, 0, p->light };

        ac_ink_in(p->c, floorf(ac_edge(&p->s, y + 9.0f) + 20.0f), y, p->m->part[i].label, p->named, 4);
        y += 23.0f + 22.0f * (float)ac_para(p->c, &words, p->m->part[i].text) + 16.0f;
    }
}

/* Every other row of the paper is a little darker, as in the summary's lists. */
static float row_ground(const Page *p, int i, int n)
{
    const float h = (p->low - TOP) / (float)n, y = TOP + h * (float)i;

    if (i % 2 == 0) {
        ac_shade(p->c, &p->s, &p->m->in, y, y + h);
    }
    return y + h / 2.0f;
}

static void draw_script(const Page *p)
{
    int i;

    for (i = 0; i < UI_STORY_ROWS; i++) {
        const float mid = row_ground(p, i, UI_STORY_ROWS), y = mid - 21.0f;
        const UiBattlePart *q = &p->m->part[i];
        const AcPara words = { &p->s, MARKED, y + 19.0f, p->right, 13.0f, 1, 4, 1, 0, p->light };
        const AcPara small = { &p->s, MARKED, y + 18.0f, p->right, 13.0f, 2, 3, 1, 0, p->light };
        float x;

        if (i >= p->m->n_part) {
            continue;
        }
        x = floorf(ac_edge(&p->s, y + 9.0f) + MARKED);
        ac_ink_in(p->c, x, y, q->label, p->named, 4);
        if (q->now && p->m->mark != NULL) {
            const float dot = fx_dot(p->c, 4);

            fx_image(p->c, x + p->m->mark_x * dot, y + 10.0f + p->m->mark_y * dot, p->m->mark, 4, 255, 0, 0);
        }
        ac_para(p->c, strchr(q->text, '\n') != NULL || fx_text_w(p->c, q->text, UI_FONT_LARGE, 4) > p->right - ac_edge(&p->s, y + 28.0f) - MARKED ? &small : &words,
                q->text);
    }
}

static void draw_cast(const Page *p)
{
    const UiBattle *m = p->m;
    int i;

    for (i = 0; i < CAST_ROWS; i++) {
        const float mid = row_ground(p, i, CAST_ROWS), x = floorf(ac_edge(&p->s, mid) + 20.0f);
        const UiBattleRow *move = &m->cast[i >= 2 ? i - 2 : 0];

        if (i < 2) {
            const float w = fx_text_w(p->c, m->part[i].label, UI_FONT_LARGE, 4) + 14.0f;
            const int thirds = ac_size_for(p->c, m->part[i].text, p->right - x - w, 4);

            ac_ink_in(p->c, x, mid - 10.0f, m->part[i].label, p->named, 4);
            ac_ink(p->c, &ac_paper, x + w, mid - (thirds == 4 ? 10.0f : 7.0f), m->part[i].text, UI_FONT_LARGE, thirds);
        } else if (!move->empty) {
            ac_type(p->c, x, mid - 7.0f, move->type);
            ac_ink(p->c, &ac_paper, x + 44.0f, mid - 10.0f, move->words, UI_FONT_LARGE, 4);
        }
    }
}

/* The page's number at the end of the top bar, its arrows round it. */
static void draw_turn(const Page *p)
{
    UiBattle *m = p->m;
    const float end = (float)(m->in.w - m->in.safe_r) - 14.0f, y = m->in.large_bars ? 12.0f : 10.0f;
    const u32 ink = p->light ? AC_INK : AC_WHITE;
    char t[24];
    float w;

    if (m->pages < 2) {
        return;
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
    w = fx_text_w(p->c, t, UI_FONT_LARGE, 3);
    ac_text(p->c, end - 10.0f - w, y - 9.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    ac_arrow(p->c, end, y, 5.0f, 3, m->next_off ? 0x707070u : ink);
    ac_arrow(p->c, end - 20.0f - w, y, 5.0f, 2, m->prev_off ? 0x707070u : ink);
    m->next.r = (EidosUiRect){ (int)end - 9, 0, m->in.w - (int)end + 9, AC_BAR_H(m->in.large_bars) };
    m->prev.r = (EidosUiRect){ (int)(end - w) - 34, 0, 24, AC_BAR_H(m->in.large_bars) };
}

void ac_story(EidosUiCtx *c, UiBattle *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float foot = (float)(m->in.h - AC_FOOT_H(m->in.large_bars)) - 2.0f, dx = (float)(m->in.w - 640), feet = STRIP_Y - 7.0f;
    const UiPageTop top = { m->title, m->clock, m->clock_colon, "" };
    const u32 rgb = m->row[0].rgb;
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, rgb), light, (float)(m->in.w - m->in.safe_r - 10), 0.0f, 0.0f, rgb, ac_mix(rgb, 0u, 0.45f) };
    const int key[4] = { light, m->in.large_bars, (int)rgb, m->in.h };
    int i;
    FxPart f;

    m->foot_h = AC_FOOT_H(m->in.large_bars);
    p.up = m->in.large_bars && m->in.h < 372 ? 15.0f : 0.0f;
    p.low = foot - BUTTON * (float)m->n_row - 4.0f;
    if (fx_part_begin(c, &f, "story ground", fx_key(0, key, sizeof key), 0, 0, m->in.w, m->in.h)) {
        ac_mon_side(c, &m->in, STRIP_Y - p.up, light);
        fx_part_end(c, &f);
    }
    draw_strip(&p);
    ac_mon_shadow(c, &m->mon[0], 104.0f + dx / 2.0f, feet - p.up, m->in.age);
    if (fx_part_begin(c, &f, "story paper", fx_key(1, key, sizeof key), 0, 0, m->in.w, m->in.h)) {
        ac_sheet(c, &p.s, &ac_paper);
        fx_part_end(c, &f);
    }
    if (m->story == UI_STORY_CAST) {
        draw_cast(&p);
    } else if (m->story == UI_STORY_SCRIPT) {
        draw_script(&p);
    } else {
        draw_about(&p);
    }
    for (i = 0; i < m->n_row; i++) {
        const float mid = foot - BUTTON * ((float)(m->n_row - i) - 0.5f);
        const float end = ac_list_row(c, &p.s, &m->in, mid, BUTTON - 4.0f, 14.0f, i == m->cur ? AC_RUN(m->cur_age) : 0.0f, rgb, &m->row[i].spot);

        ac_row_text(c, &ac_paper, end, mid, floorf(ac_edge(&p.s, mid) + 26.0f), mid - 12.0f, m->row[i].words, 5);
    }
    ac_mon(c, &m->mon[0], 104.0f + dx / 2.0f, feet - p.up, m->in.age);
    ac_page_top(c, &m->in, &top, rgb, rgb);
    draw_turn(&p);
    ac_hints(c, &m->in, &m->hints, rgb, light);
}
