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
#define ASK_BUTTON 24.0f        /* an answer under the list: its question has two lines */
#define LIST_ROWS 7
#define LIST_ROW 25.0f
#define ROWS_OF(m) ((m)->list_rows > 0 ? (m)->list_rows : LIST_ROWS)
#define CAST_ROWS 6             /* Ability, item, four moves                   */
#define MARKED 39.0f            /* from the edge to a scene: room for the tick */

typedef struct Page {
    EidosUiCtx *c;
    UiBattle *m;
    AcSheet s;
    int light;
    float right, up, low;       /* the lines' end; the left side stands that much higher; the rows end here */
    float button;               /* how high a row of another page is           */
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

/* The poster of the film under the cursor, on its own paper as on the DS. */
static void draw_poster(const Page *p)
{
    const UiImage *im = p->m->poster;
    const float x = (float)p->m->in.safe_l + 14.0f, y = 52.0f - p->up / 2.0f;
    const FxPoint rim[4] = { { x - 2.0f, y - 2.0f }, { x + (float)im->w + 2.0f, y - 2.0f }, { x + (float)im->w + 2.0f, y + (float)im->h + 2.0f }, { x - 2.0f, y + (float)im->h + 2.0f } };
    int i;

    ac_shape(p->c, rim, 4, 0xF8F8F8u, 0xF8F8F8u, 255, 0);
    fx_image(p->c, x, y, im, 3, 255, 0, 0);
    for (i = 0; i < 3; i++) {
        if (p->m->star[i] != NULL) {
            fx_image(p->c, x + 4.0f + 28.0f * (float)i, y + (float)(im->h - p->m->star[i]->h) - 4.0f, p->m->star[i], 3, 255, 0, 0);
        }
    }
}

/* The films, and under them what the chosen one is about, or what to do with it. */
static void draw_list(const Page *p)
{
    UiBattle *m = p->m;
    const float y0 = TOP + 4.0f, h = LIST_ROW;
    const int rows = ROWS_OF(m);
    float y = y0 + h * (float)rows + 9.0f;
    int i;

    for (i = 0; i < m->n_list; i++) {
        UiBattleRow *r = &m->list[i];
        const float mid = y0 + h * ((float)i + 0.5f);
        const int on = m->list_first + i == m->list_cur;
        const float end = ac_list_row(p->c, &p->s, &m->in, mid, h - 3.0f, 10.0f, !on ? 0.0f : m->question != NULL ? 1.0f : AC_RUN(m->cur_age), r->rgb, &r->spot);
        const float x = floorf(ac_edge(&p->s, mid) + 22.0f);
        float right = p->right - 4.0f;

        if (r->right[0] != '\0') {
            right -= fx_text_w(p->c, r->right, UI_FONT_LARGE, 3);
            ac_row_text(p->c, &ac_paper, end, mid, right, mid - 7.0f, r->right, 3);
            right -= 8.0f;
        }
        if (r->fresh) {
            const char *const fresh = ui_tr("NEW");

            right -= fx_text_w(p->c, fresh, UI_FONT_LARGE, 3);
            ac_text(p->c, right, mid - 7.0f, fresh, on ? r->rgb : ac_mix(r->rgb, 0u, 0.25f), 0, UI_FONT_LARGE, 3);
            right -= 8.0f;
        }
        {
            const int thirds = ac_size_for(p->c, r->words, right - x, 4);

            ac_row_text(p->c, &ac_paper, end, mid, x, mid - (thirds == 4 ? 10.0f : 7.0f), r->words, thirds);
        }
    }
    m->list_box.r = (EidosUiRect){ (int)p->s.x, (int)y0, m->in.w - (int)p->s.x, (int)(h * (float)rows) };
    if (m->list_first > 0) {
        ac_arrow(p->c, p->right - 2.0f, y0 - 3.0f, 4.0f, 0, p->named);
    }
    if (m->list_first + m->n_list < m->list_all) {
        ac_arrow(p->c, p->right - 2.0f, y0 + h * (float)rows + 3.0f, 4.0f, 1, p->named);
    }
    if (m->question != NULL) {
        const float mid = (y0 + h * (float)rows + p->low) / 2.0f;
        const AcPara ask = { &p->s, 20.0f, mid - (strchr(m->question, '\n') != NULL ? 20.0f : 10.0f), p->right, 20.0f, 2, 4, 1, 0, p->light };

        ac_para(p->c, &ask, m->question);
        return;
    }
    for (i = 0; i < m->n_part; i++) {
        const AcPara words = { &p->s, 20.0f, y + 15.0f, p->right, 15.0f, 3, 3, 1, 0, p->light };

        ac_ink_in(p->c, floorf(ac_edge(&p->s, y + 7.0f) + 20.0f), y, m->part[i].label, p->named, 3);
        y += m->part[i].text[0] == '\0' ? 18.0f : 15.0f + 15.0f * (float)ac_para(p->c, &words, m->part[i].text) + 5.0f;
    }
}

static void draw_about(const Page *p)
{
    float y = TOP + 16.0f;
    int i;

    for (i = 0; i < p->m->n_part; i++) {
        const float under = p->m->part[i].label[0] != '\0' ? 23.0f : 0.0f;
        const AcPara words = { &p->s, 20.0f, y + under, p->right, 22.0f, 5, 4, 1, 0, p->light };

        if (under > 0.0f) {
            ac_ink_in(p->c, floorf(ac_edge(&p->s, y + 9.0f) + 20.0f), y, p->m->part[i].label, p->named, 4);
        }
        y += under + 22.0f * (float)ac_para(p->c, &words, p->m->part[i].text) + 16.0f;
    }
    for (i = 0; i < p->m->n_icon; i++) {
        const float row = y - 8.0f + 34.0f * (float)(i / 6);

        fx_image(p->c, floorf(ac_edge(&p->s, row + 16.0f)) + 14.0f + 38.0f * (float)(i % 6), row, p->m->icon[i], 3, 255, 0, 0);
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

/* A map, a board or a certificate on a wall of its colour, and what the game says about it on a sheet beside it, or under
 * it where the page is too narrow. */
static void draw_picture(EidosUiCtx *c, UiBattle *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const u32 rgb = m->row[0].rgb, wall = ac_mix(rgb, 0u, 0.25f), grid = ac_mix(rgb, 0u, 0.45f);
    const UiImage *im = m->poster;
    const char *t = m->n_part > 0 ? m->part[0].text : "";
    const float left = (float)m->in.safe_l + 16.0f, right = (float)(m->in.w - m->in.safe_r) - 16.0f;
    const float up = (float)AC_BAR_H(m->in.large_bars), foot = (float)(m->in.h - AC_FOOT_H(m->in.large_bars));
    const int wide = right - left >= 256.0f * fx_dot(c, 4) + 160.0f;
    const int size = t[0] == '\0' || wide ? 4 : 3;
    const float dot = fx_dot(c, size), w = 256.0f * dot, h = 192.0f * dot;
    const float x = t[0] != '\0' && wide ? left : floorf((left + right - w) / 2.0f), y = t[0] == '\0' || wide ? up + floorf((foot - up - h) / 2.0f) : up + 6.0f;
    const UiPageTop top = { .title = m->title, .right = "", .clock = m->clock, .colon = m->clock_colon };
    int i;

    m->foot_h = AC_FOOT_H(m->in.large_bars);
    ac_box(c, 0, 0, m->in.w, m->in.h, wall);
    for (i = 0; i < m->in.w; i += 8) {
        ac_box(c, i, 0, 1, m->in.h, grid);
    }
    for (i = 0; i < m->in.h; i += 8) {
        ac_box(c, 0, i, m->in.w, 1, grid);
    }
    if (im != NULL) {
        const FxPoint shade[4] = { { x + 5.0f, y + 6.0f }, { x + w + 5.0f, y + 6.0f }, { x + w + 5.0f, y + h + 6.0f }, { x + 5.0f, y + h + 6.0f } };

        ac_shape(c, shade, 4, 0, 0, 89, 0);
        fx_image(c, x, y, im, size, 255, 0, 0);
    }
    if (t[0] != '\0') {
        const float x0 = wide ? x + w + 12.0f : left, y0 = wide ? y : y + h + 8.0f, x1 = right, y1 = wide ? y + h : foot - 6.0f;
        const FxPoint sheet[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
        const FxPoint shade[4] = { { x0 + 5.0f, y0 + 6.0f }, { x1 + 5.0f, y0 + 6.0f }, { x1 + 5.0f, y1 + 6.0f }, { x0 + 5.0f, y1 + 6.0f } };
        const AcPara words = { NULL, x0 + 10.0f, y0 + 8.0f, x1 - 8.0f, wide ? 20.0f : 15.0f, wide ? 13 : 7, wide ? 4 : 3, 1, 0, light };

        ac_shape(c, shade, 4, 0, 0, 89, 0);
        ac_shape(c, sheet, 4, 0xF8F8F8u, 0xF8F8F8u, 255, 0);
        (void)ac_para(c, &words, t);
    }
    ac_page_top(c, &m->in, &top, rgb, rgb);
    ac_hints(c, &m->in, &m->hints, rgb, light);
}

static void draw_page(EidosUiCtx *c, UiBattle *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float foot = (float)(m->in.h - AC_FOOT_H(m->in.large_bars)) - 2.0f, dx = (float)(m->in.w - 640), feet = STRIP_Y - 7.0f;
    const UiPageTop top = { m->title, m->clock, m->clock_colon, "" };
    const u32 rgb = m->row[0].rgb;
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, rgb), light, (float)(m->in.w - m->in.safe_r - 10), 0.0f, 0.0f, m->question != NULL ? ASK_BUTTON : BUTTON, rgb, ac_mix(rgb, 0u, 0.45f) };
    const int key[4] = { light, m->in.large_bars, (int)rgb, m->in.h };
    int i;
    FxPart f;

    m->foot_h = AC_FOOT_H(m->in.large_bars);
    p.up = m->in.large_bars && m->in.h < 372 ? 15.0f : 0.0f;
    p.low = foot - p.button * (float)m->n_row - 4.0f;
    if (fx_part_begin(c, &f, "story ground", fx_key(0, key, sizeof key), 0, 0, m->in.w, m->in.h)) {
        ac_mon_side(c, &m->in, STRIP_Y - p.up, light);
        fx_part_end(c, &f);
    }
    draw_strip(&p);
    if (m->poster != NULL && m->story != UI_STORY_CAST) {
        draw_poster(&p);
    } else if (m->person == NULL) {
        ac_mon_shadow(c, &m->mon[0], 104.0f + dx / 2.0f, feet - p.up, m->in.age);
    }
    if (fx_part_begin(c, &f, "story paper", fx_key(1, key, sizeof key), 0, 0, m->in.w, m->in.h)) {
        ac_sheet(c, &p.s, &ac_paper);
        fx_part_end(c, &f);
    }
    if (m->story == UI_STORY_LIST) {
        draw_list(&p);
    } else if (m->story == UI_STORY_CAST) {
        draw_cast(&p);
    } else if (m->story == UI_STORY_SCRIPT) {
        draw_script(&p);
    } else {
        draw_about(&p);
    }
    for (i = 0; i < m->n_row; i++) {
        const float mid = foot - p.button * ((float)(m->n_row - i) - 0.5f);
        const float end = ac_list_row(c, &p.s, &m->in, mid, p.button - (p.button < BUTTON ? 2.0f : 4.0f), 14.0f, i == m->cur ? AC_RUN(m->cur_age) : 0.0f, rgb, &m->row[i].spot);

        ac_row_text(c, &ac_paper, end, mid, floorf(ac_edge(&p.s, mid) + 26.0f), mid - (p.button < BUTTON ? 10.0f : 12.0f), m->row[i].words, p.button < BUTTON ? 4 : 5);
    }
    if (m->person != NULL) {
        const float dot = fx_dot(c, 4);

        fx_image(c, floorf(104.0f + dx / 2.0f - (float)m->person->w * dot / 2.0f), floorf(feet - p.up - (float)m->person->h * dot), m->person, 4, 255, 0, 0);
    } else if (m->poster == NULL || m->story == UI_STORY_CAST) {
        ac_mon(c, &m->mon[0], 104.0f + dx / 2.0f, feet - p.up, m->in.age);
    }
    ac_page_top(c, &m->in, &top, rgb, rgb);
    draw_turn(&p);
    ac_hints(c, &m->in, &m->hints, rgb, light);
}

void ac_story(EidosUiCtx *c, UiBattle *m)
{
    (m->story == UI_STORY_PICTURE ? draw_picture : draw_page)(c, m);
}
