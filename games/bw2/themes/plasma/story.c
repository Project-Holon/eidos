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
#define CAST_ROWS 6             /* Ability, item, four moves                   */

typedef struct Story {
    EidosUiCtx *c;
    const PlSet *s;
    UiBattle *m;
    PlLine line;
    float x, w, foot, low, right;       /* the rows end at `low`, their words at `right` */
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
    pl_mon_shadow(c, q, at, floor_y, room);
    pl_mon(c, q, at, floor_y, room, m->in.age);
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
        pl_text(p->c, beside(p, y), y, p->m->part[i].label, p->named, shadow, 4);
        y = pl_para(p->c, &p->line, p->m->part[i].text, p->x + 24.0f, p->right + 40.0f, p->right, y + 22.0f, 21.0f, 4, p->s->ink, shadow) + 14.0f;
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
        const float y = p->low + BUTTON * (float)i, mid = y + BUTTON / 2.0f;
        const int on = i == m->cur;

        m->row[i].spot = pl_band_spot(&p->line, p->x, p->w, y, y + BUTTON);
        if (draw) {
            pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y, y + BUTTON, on ? PL_CHOSEN : PL_REST, p->rgb);
            pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, y);
            pl_text(p->c, beside(p, mid), mid, m->row[i].words, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 5);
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
    for (i = 0; i < 4 && m->story == UI_STORY_CAST; i++) {
        key = fx_key(fx_key_text(key, m->cast[i].words), &m->cast[i].type, sizeof m->cast[i].type);
    }
    key = fx_key(key, &m->mark, sizeof m->mark);
    for (i = 0; i < m->n_row; i++) {
        key = fx_key_text(key, m->row[i].words);
    }
    return key;
}

void pl_story(EidosUiCtx *c, int leans, UiBattle *m)
{
    float least, most;
    int draw;
    Story p;
    FxPart part;

    m->foot_h = pl_foot_h(&m->in);
    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - m->foot_h);
    p.x = LIST_X + (p.w - 640.0f) / 2.0f;
    p.low = p.foot - BUTTON * (float)m->n_row;
    p.right = p.w - (float)m->in.safe_r - 12.0f;
    p.line = pl_line(leans, (PL_TOP + p.foot) / 2.0f);
    p.rgb = m->row[0].rgb;
    p.named = p.s->light ? pl_mix(p.rgb, 0u, 0.45f) : p.rgb;
    draw_left(&p);
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    draw = pl_part(c, &part, "story rows", leans, story_key(&p), p.x + least, PL_TOP, p.w, p.foot);
    if (draw && m->story == UI_STORY_CAST) {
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
