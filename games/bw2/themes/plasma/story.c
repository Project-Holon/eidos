/*
 * games/bw2/themes/plasma/story.c -- a Pokestar Studios film that is being
 * made, as a page: who stars in it on a coloured field at the left, as in the
 * summary, and right of the line what it is about, the scenes of its script
 * or what a costar has; the other pages are rows at the foot.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"
#include "ui_lang.h"

#define LIST_X 268.0f           /* the line on a page of 640 dots              */
#define FAR 150.0f
#define FLOOR 75.0f             /* the feet, up from the page's foot           */
#define BUTTON 36.0f            /* a row of another page                       */
#define ASK_BUTTON 24.0f        /* an answer under the list: its question has two lines */
#define LIST_ROWS 7
#define LIST_ROW 27.0f
#define ROWS_OF(m) ((m)->list_rows > 0 ? (m)->list_rows : LIST_ROWS)
#define CAST_ROWS 6             /* Ability, item, four moves                   */

typedef struct Story {
    EidosUiCtx *c;
    const PlSet *s;
    UiBattle *m;
    PlLine line;
    float x, w, foot, low, right;       /* the rows end at `low`, their words at `right` */
    float button;               /* how high a row of another page is           */
    u32 rgb, named;             /* its colour, and that as letters on a row    */
} Story;

static float beside(const Story *p, float y)
{
    return p->x + 24.0f + pl_off(&p->line, y);
}

/* ---- the left side ---- */

static void draw_left(const Story *p)
{
    EidosUiCtx *c = p->c;
    const UiBattle *m = p->m;
    const UiPageMon *q = &m->mon[0];
    const int cast = m->story == UI_STORY_CAST;
    const PlType film = pl_field_type(p->rgb);
    const float left = (float)m->in.safe_l, x = left + 15.0f, floor_y = p->foot - FLOOR, room = floor_y - PL_TOP - 4.5f;
    const s32 shadow = (s32)PL_SHADOW;
    float least, most, h, w = pl_mon_width(c, q, room, &h), at = left + 132.0f + fmaxf(0.0f, p->w - 640.0f) / 4.0f;
    char t[24], line[2][PL_LINE];
    int i, n, thirds = 6;

    if (p->line.leans) {
        at = fminf((left + p->x) / 2.0f + pl_off(&p->line, floor_y - 45.0f) / 2.0f, p->x + pl_off(&p->line, floor_y) - 9.0f - w / 2.0f);
    }
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    pl_field(c, &m->in, cast ? pl_mon_type(q) : &film, floor_y, p->x + most);
    if (m->poster != NULL && !cast) {
        const float px = x + 1.0f, py = 122.0f;

        pl_box(c, px - 2.0f, py - 2.0f, px + (float)m->poster->w + 2.0f, py + (float)m->poster->h + 2.0f, 0xF8F8F8u, 255);
        fx_image(c, px, py, m->poster, 3, 255, 0, 0);
        for (i = 0; i < 3; i++) {
            if (m->star[i] != NULL) {
                fx_image(c, px + 4.0f + 28.0f * (float)i, py + (float)(m->poster->h - m->star[i]->h) - 4.0f, m->star[i], 3, 255, 0, 0);
            }
        }
    } else if (m->person != NULL && !cast) {
        const float dot = fx_dot(c, 4), fw = (float)m->person->w * dot, fh = (float)m->person->h * dot;

        fx_image(c, floorf(at - fw / 2.0f), floorf(floor_y - fh), m->person, 4, 255, 0, 0);
    } else {
        pl_mon_shadow(c, q, at, floor_y, room);
        pl_mon(c, q, at, floor_y, room, m->in.age);
    }
    if (!cast) {
        const float wide = p->x + fminf(pl_off(&p->line, 45.0f), pl_off(&p->line, 90.0f)) - x - 12.0f;

        pl_text(c, x, 42.0f, m->part_title, PL_PAPER, shadow, 4);
        while ((n = pl_lines(c, m->film, wide, thirds, 2, line)) > 1 && thirds > 4 && strlen(line[0]) + strlen(line[1]) + 1 < strlen(m->film)) {
            thirds--;
        }
        for (i = 0; i < n; i++) {
            pl_text(c, x, 64.5f + 24.0f * (float)i, line[i], PL_PAPER, shadow, thirds);
        }
        return;
    }
    pl_text(c, x, 42.75f, q->name, PL_PAPER, shadow, 6);
    pl_sex(c, x + 6.0f + fx_text_w(c, q->name, UI_FONT_LARGE, 6), 42.75f, q->gender, 4);
    snprintf(t, sizeof t, ui_tr("Lv. %d"), q->level);
    pl_text(c, x, 64.5f, t, PL_PAPER, shadow, 4);
    pl_type(c, x - 3.0f, 78.0f, m->type[0]);
    if (m->type[1] != UI_NO_VALUE) {
        pl_type(c, x + 33.0f, 78.0f, m->type[1]);
    }
}

/* ---- right of the line ---- */

static void draw_about(const Story *p)
{
    const s32 shadow = pl_row_shadow(p->s, 0);
    float y = PL_TOP + 30.0f;
    int i;

    pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, PL_TOP, p->low, PL_REST, 0);
    for (i = 0; i < p->m->n_part; i++) {
        if (p->m->part[i].label[0] != '\0') {
            pl_text(p->c, beside(p, y), y, p->m->part[i].label, p->named, shadow, 4);
            y += 22.0f;
        }
        y = pl_para(p->c, &p->line, p->m->part[i].text, p->x + 24.0f, p->right + 40.0f, p->right, y, 21.0f, 4, p->s->ink, shadow) + 14.0f;
    }
    for (i = 0; i < p->m->n_icon; i++) {
        const float row = y - 6.0f + 34.0f * (float)(i / 6);

        fx_image(p->c, floorf(beside(p, row + 16.0f)) - 4.0f + 38.0f * (float)(i % 6), row, p->m->icon[i], 3, 255, 0, 0);
    }
}

/* The films, and under them what the chosen one is about, or what to do with it. */
static void draw_list(const Story *p)
{
    const UiBattle *m = p->m;
    const int rows = ROWS_OF(m);
    float y = PL_TOP + LIST_ROW * (float)rows;
    int i;

    pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y, p->low, PL_REST, 0);
    for (i = 0; i < rows; i++) {
        const float top = PL_TOP + LIST_ROW * (float)i, mid = top + LIST_ROW / 2.0f, x = beside(p, mid);
        const int on = i < m->n_list && m->list_first + i == m->list_cur;
        const u32 ink = pl_row_ink(p->s, on);
        const s32 shadow = pl_row_shadow(p->s, on);
        const UiBattleRow *r = &m->list[i];
        float right = p->right;

        pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, top, top + LIST_ROW, on ? PL_CHOSEN : PL_REST, i < m->n_list ? r->rgb : 0u);
        if (i > 0) {
            pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, top);
        }
        if (i >= m->n_list) {
            continue;
        }
        if (r->right[0] != '\0') {
            pl_text_right(p->c, right, mid, r->right, ink, shadow, 3);
            right -= fx_text_w(p->c, r->right, UI_FONT_LARGE, 3) + 8.0f;
        }
        if (r->fresh) {
            const char *const fresh = ui_tr("NEW");

            pl_text_right(p->c, right, mid, fresh, on != p->s->light ? pl_mix(r->rgb, 0u, 0.35f) : r->rgb, shadow, 3);
            right -= fx_text_w(p->c, fresh, UI_FONT_LARGE, 3) + 8.0f;
        }
        pl_text(p->c, x, mid, r->words, ink, shadow, pl_text_fit(p->c, r->words, right - x, 4));
    }
    pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, y);
    if (m->list_all > rows) {           /* there are more above, below */
        const float at = p->w - 7.0f, high = LIST_ROW * (float)rows - 6.0f;
        const float len = fmaxf(16.0f, high * (float)rows / (float)m->list_all), from = PL_TOP + 3.0f + (high - len) * (float)m->list_first / (float)(m->list_all - rows);

        pl_box(p->c, at, from, at + 3.0f, from + len, p->s->ink, 160);
    }
    if (m->question != NULL) {
        const float mid = (y + p->low) / 2.0f, x = p->x + 24.0f, edge = p->right + 40.0f;
        int size = 4;
        float step = 21.0f, high = pl_para(p->c, &p->line, m->question, x, edge, p->right, mid, step, size, PL_MEASURE, 0) - mid;

        if (high > step * 2.5f) {
            size = 3;
            step = 15.0f;
            high = pl_para(p->c, &p->line, m->question, x, edge, p->right, mid, step, size, PL_MEASURE, 0) - mid;
        }
        (void)pl_para(p->c, &p->line, m->question, x, edge, p->right, mid - (high - step) / 2.0f, step, size, p->s->ink, pl_row_shadow(p->s, 0));
        return;
    }
    y += 14.0f;
    for (i = 0; i < m->n_part; i++) {
        const s32 shadow = pl_row_shadow(p->s, 0);

        pl_text(p->c, beside(p, y), y, m->part[i].label, p->named, shadow, 3);
        y += 15.0f;
        if (m->part[i].text[0] != '\0') {
            y = pl_para(p->c, &p->line, m->part[i].text, p->x + 24.0f, p->right + 40.0f, p->right, y, 15.0f, 3, p->s->ink, shadow) + 5.0f;
        }
    }
}

/* The ground of row i of n, and its middle. */
static float row_ground(const Story *p, int i, int n)
{
    const float h = (p->low - PL_TOP) / (float)n, y = PL_TOP + h * (float)i;

    pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y, y + h, PL_REST, 0);
    if (i > 0) {
        pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, y);
    }
    return y + h / 2.0f;
}

/* Where a scene begins: the tick has its place between the line and the words. */
static float scene(const Story *p, float y)
{
    return beside(p, y) + 15.0f;
}

static void draw_script(const Story *p)
{
    const s32 shadow = pl_row_shadow(p->s, 0);
    int i, k;

    for (i = 0; i < UI_STORY_ROWS; i++) {
        const float mid = row_ground(p, i, UI_STORY_ROWS);
        const UiBattlePart *q = &p->m->part[i];
        char line[2][PL_LINE];
        float y = mid - 10.5f, at = scene(p, y);
        int n = 1, thirds = 4;

        if (i >= p->m->n_part) {
            continue;
        }
        if (strchr(q->text, '\n') != NULL || at + fx_text_w(p->c, q->text, UI_FONT_LARGE, 4) > p->right) {
            thirds = 3;
            y = mid - 14.0f;
        }
        n = pl_lines(p->c, q->text, p->right - at, thirds, 2, line);
        at = scene(p, y);
        pl_text(p->c, at, y, q->label, p->named, shadow, 4);
        if (q->now && p->m->mark != NULL) {
            const float dot = fx_dot(p->c, 4);

            fx_image(p->c, at + p->m->mark_x * dot, y + p->m->mark_y * dot, p->m->mark, 4, 255, 0, 0);
        }
        for (k = 0; k < n; k++) {
            const float row = thirds == 4 ? mid + 10.5f : y + 17.0f + 13.0f * (float)k;

            pl_text(p->c, scene(p, row), row, line[k], p->s->ink, shadow, thirds);
        }
    }
}

static void draw_cast(const Story *p)
{
    const UiBattle *m = p->m;
    const s32 shadow = pl_row_shadow(p->s, 0);
    int i;

    for (i = 0; i < CAST_ROWS; i++) {
        const float mid = row_ground(p, i, CAST_ROWS), at = beside(p, mid);
        const UiBattleRow *move = &m->cast[i >= 2 ? i - 2 : 0];

        if (i < 2) {
            const float x = at + fx_text_w(p->c, m->part[i].label, UI_FONT_LARGE, 4) + 14.0f;

            pl_text(p->c, at, mid, m->part[i].label, p->named, shadow, 4);
            pl_text(p->c, x, mid, m->part[i].text, p->s->ink, shadow, pl_text_fit(p->c, m->part[i].text, p->right - x, 4));
        } else if (!move->empty) {
            pl_type(p->c, at, mid - 8.0f, move->type);
            pl_text(p->c, at + 44.0f, mid, move->words, p->s->ink, shadow, 4);
        }
    }
}

static void draw_buttons(const Story *p, int draw)
{
    UiBattle *m = p->m;
    int i;

    for (i = 0; i < m->n_row; i++) {
        const float y = p->low + p->button * (float)i, mid = y + p->button / 2.0f;
        const int on = i == m->cur;

        m->row[i].spot = pl_band_spot(&p->line, p->x, p->w, y, y + p->button);
        if (draw) {
            pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y, y + p->button, on ? PL_CHOSEN : PL_REST, p->rgb);
            pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, y);
            pl_text(p->c, beside(p, mid), mid, m->row[i].words, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), p->button < BUTTON ? 4 : 5);
        }
    }
}

/* The page's number at the end of the top bar, its arrows round it. */
static void draw_turn(const Story *p)
{
    UiBattle *m = p->m;
    const float end = p->right - 3.0f, y = 11.6f;
    const u32 off = pl_mix(p->s->ink, p->s->row_low, 0.65f);
    char t[24];
    float w;

    if (m->pages < 2) {
        return;
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
    w = fx_text_w(p->c, t, UI_FONT_LARGE, 4);
    {
        const FxPoint next[3] = { { end + 3.0f, y }, { end - 4.0f, y + 6.0f }, { end - 4.0f, y - 6.0f } };
        const FxPoint prev[3] = { { end - w - 23.0f, y }, { end - w - 16.0f, y - 6.0f }, { end - w - 16.0f, y + 6.0f } };

        pl_fill(p->c, next, 3, m->next_off ? off : p->s->ink, 255);
        pl_fill(p->c, prev, 3, m->prev_off ? off : p->s->ink, 255);
    }
    pl_text(p->c, end - w - 10.0f, y, t, p->s->ink, pl_row_shadow(p->s, 0), 4);
    m->next.r = (EidosUiRect){ (int)end - 9, 0, (int)(p->w - end) + 9, 24 };
    m->prev.r = (EidosUiRect){ (int)(end - w) - 34, 0, 24, 24 };
}

/* A map, a board or a certificate on the wall, and what the game says about it beside it, or under it where the page is
 * too narrow. */
static void draw_picture(EidosUiCtx *c, UiBattle *m)
{
    const PlSet *s = pl_set(m->in.look);
    const u32 rgb = m->row[0].rgb;
    const PlType wall = pl_field_type(rgb);
    const UiImage *im = m->poster;
    const char *t = m->n_part > 0 ? m->part[0].text : "";
    const float left = (float)m->in.safe_l + 16.0f, right = (float)(m->in.w - m->in.safe_r) - 16.0f, foot = (float)(m->in.h - pl_foot_h(&m->in));
    const int wide = right - left >= 256.0f * fx_dot(c, 4) + 160.0f;
    const int size = t[0] == '\0' || wide ? 4 : 3;
    const float dot = fx_dot(c, size), w = 256.0f * dot, h = 192.0f * dot;
    const float x = t[0] != '\0' && wide ? left : floorf((left + right - w) / 2.0f), y = t[0] == '\0' || wide ? PL_TOP + floorf((foot - PL_TOP - h) / 2.0f) : PL_TOP + 6.0f;
    int i, n, thirds = 4;
    char line[16][PL_LINE];

    m->foot_h = pl_foot_h(&m->in);
    pl_field(c, &m->in, &wall, foot - 40.0f, (float)m->in.w);
    if (im != NULL) {
        pl_box(c, x + 5.0f, y + 6.0f, x + w + 5.0f, y + h + 6.0f, 0u, 90);
        fx_image(c, x, y, im, size, 255, 0, 0);
    }
    if (t[0] != '\0') {
        const float tx = wide ? x + w + 18.0f : left, room = right - tx, top = wide ? y + 12.0f : y + h + 14.0f, space = foot - 6.0f - top;
        float step = 21.0f;

        n = pl_lines(c, t, room, thirds, 16, line);
        if ((float)n * step > space) {
            thirds = 3;
            step = 16.0f;
            n = pl_lines(c, t, room, thirds, 16, line);
        }
        for (i = 0; i < n; i++) {
            pl_text(c, tx, top + step * (float)i, line[i], PL_PAPER, (s32)PL_SHADOW, thirds);
        }
    }
    pl_top_bar(c, s, &m->in);
    (void)pl_page_head_in(c, &m->in, UI_ENTRY_SAVE, rgb, m->title);
    pl_hints(c, &m->in, &m->hints, rgb);
}

static u32 story_key(const Story *p)
{
    const UiBattle *m = p->m;
    const float at[5] = { p->x, p->w, p->foot, p->low, p->right };
    const int v[5] = { m->story, m->n_part, m->cur, (int)p->rgb, p->s->light };
    u32 key = fx_key(fx_key(0, at, sizeof at), v, sizeof v);
    int i;

    for (i = 0; i < m->n_part; i++) {
        key = fx_key(fx_key_text(fx_key_text(key, m->part[i].label), m->part[i].text), &m->part[i].now, sizeof m->part[i].now);
    }
    for (i = 0; i < m->n_list; i++) {
        const int row[4] = { (int)m->list[i].rgb, m->list[i].fresh, m->list_first + i == m->list_cur, i };

        key = fx_key(fx_key_text(fx_key_text(key, m->list[i].words), m->list[i].right), row, sizeof row);
    }
    if (m->question != NULL) {
        key = fx_key_text(key, m->question);
    }
    for (i = 0; i < 4 && m->story == UI_STORY_CAST; i++) {
        key = fx_key(fx_key_text(key, m->cast[i].words), &m->cast[i].type, sizeof m->cast[i].type);
    }
    key = fx_key(fx_key(key, &m->mark, sizeof m->mark), m->icon, sizeof m->icon);
    for (i = 0; i < m->n_row; i++) {
        key = fx_key_text(key, m->row[i].words);
    }
    return key;
}

void pl_story(EidosUiCtx *c, int leans, UiBattle *m)
{
    float least, most;
    int draw, i;
    Story p;
    FxPart part;

    if (m->story == UI_STORY_PICTURE) {
        draw_picture(c, m);
        return;
    }
    m->foot_h = pl_foot_h(&m->in);
    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - m->foot_h);
    p.x = LIST_X + (p.w - 640.0f) / 2.0f;
    p.button = m->question != NULL ? ASK_BUTTON : BUTTON;
    p.low = p.foot - p.button * (float)m->n_row;
    p.right = p.w - (float)m->in.safe_r - 12.0f;
    p.line = pl_line(leans, (PL_TOP + p.foot) / 2.0f);
    p.rgb = m->row[0].rgb;
    p.named = p.s->light ? pl_mix(p.rgb, 0u, 0.45f) : p.rgb;
    draw_left(&p);
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    draw = pl_part(c, &part, "story rows", leans, story_key(&p), p.x + least, PL_TOP, p.w, p.foot);
    for (i = 0; i < m->n_list; i++) {
        m->list[i].spot = pl_band_spot(&p.line, p.x, p.w, PL_TOP + LIST_ROW * (float)i, PL_TOP + LIST_ROW * (float)(i + 1));
    }
    m->list_box.r = (EidosUiRect){ (int)(p.x + least), (int)PL_TOP, (int)(p.w - p.x - least), (int)(LIST_ROW * (float)ROWS_OF(m)) };
    if (draw && m->story == UI_STORY_LIST) {
        draw_list(&p);
    } else if (draw && m->story == UI_STORY_CAST) {
        draw_cast(&p);
    } else if (draw && m->story == UI_STORY_SCRIPT) {
        draw_script(&p);
    } else if (draw) {
        draw_about(&p);
    }
    draw_buttons(&p, draw);
    if (draw) {
        fx_part_end(c, &part);
    }
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head_in(c, &m->in, UI_ENTRY_SAVE, p.rgb, m->title);
    draw_turn(&p);
    pl_hints(c, &m->in, &m->hints, p.rgb);
}
