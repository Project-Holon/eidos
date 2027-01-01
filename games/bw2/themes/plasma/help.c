/*
 * games/bw2/themes/plasma/help.c -- a page of help: its picture on a
 * coloured field at the left, its words beside the line.  With topics the
 * line's right side has their list and the words stand under the picture.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define HELP_RGB 0x28A8F8u
#define FAR 150.0f
#define WORDS_X 247.5f          /* the line on a page of 640 dots          */
#define LIST_X 303.75f
#define STEP 5.25f              /* from line to line, for every third of the letters */

typedef struct Help {
    EidosUiCtx *c;
    const PlSet *s;
    UiHelpPage *m;
    PlLine line;
    float x, w, foot;
} Help;

static u32 help_key(const Help *p)
{
    const UiHelpPage *m = p->m;
    const float at[4] = { p->line.mid, p->x, p->w, p->foot };
    const int v[4] = { m->n, m->cur, m->page, m->in.safe_r };
    u32 key = fx_key_text(fx_key(fx_key(0, at, sizeof at), v, sizeof v), m->words);
    int i;

    for (i = 0; i < m->n; i++) {
        key = fx_key_text(key, m->topic[i].label);
    }
    return key;
}

/* The game's own lines in `text`, when they have room at that size; else its words in one run.  How high they are, or 0. */
static float words_h(const Help *p, char *text, size_t size, int thirds, int own, float left, float right)
{
    const UiHelpPage *m = p->m;
    const float top = PL_TOP + 24.0f, step = STEP * (float)thirds, room = p->foot - PL_TOP - 36.0f;
    float widest = 0.0f, h;
    int i, n = 0;

    if (!own) {
        snprintf(text, size, "%s", m->words);
        h = pl_para(p->c, &p->line, text, left, right, right, top, step, thirds, PL_MEASURE, -1) - top;
        return h <= room ? h : 0.0f;
    }
    for (i = 0; i < m->n_line; i++) {
        widest = fmaxf(widest, fx_text_w(p->c, m->line[i], UI_FONT_LARGE, thirds));
        n += snprintf(text + n, size - (size_t)n, "%s%s", i > 0 ? "\n" : "", m->line[i]);
        if (n >= (int)size) {
            return 0.0f;
        }
    }
    h = (float)m->n_line * step;
    return m->n_line > 0 && h <= room && left + widest + fmaxf(pl_off(&p->line, top), pl_off(&p->line, top + h)) <= right ? h : 0.0f;
}

/* The words beside the line, in the middle of the page's height. */
static void draw_words(const Help *p)
{
    static const int k_size[5][2] = { { 5, 1 }, { 4, 1 }, { 5, 0 }, { 4, 0 }, { 3, 0 } };       /* thirds; the game's lines */
    const float right = p->w - (float)p->m->in.safe_r - 15.0f, left = p->x + 27.0f;
    float h = 0.0f, y;
    char text[640];
    int i;

    for (i = 0; i < 5; i++) {
        h = words_h(p, text, sizeof text, k_size[i][0], k_size[i][1], left, right);
        if (h > 0.0f) {
            break;
        }
    }
    i = i > 4 ? 4 : i;
    y = h > 0.0f ? (PL_TOP + p->foot - h) / 2.0f + STEP * (float)k_size[i][0] / 2.0f : PL_TOP + 12.0f;
    (void)pl_para(p->c, &p->line, text, left, right, right, y, STEP * (float)k_size[i][0], k_size[i][0], p->s->ink, pl_row_shadow(p->s, 0));
}

static void topics(const Help *p, int draw)
{
    UiHelpPage *m = p->m;
    const float h = (p->foot - PL_TOP) / (float)m->n, right = p->w - (float)m->in.safe_r - 12.0f;
    int i;

    for (i = 0; i < m->n && i < UI_HELP_TOPICS; i++) {
        const float y = PL_TOP + (float)i * h, mid = y + h / 2.0f, at = p->x + 18.0f + pl_off(&p->line, mid);
        const int on = i == m->cur;
        char t[16];

        m->topic[i].spot = pl_band_spot(&p->line, p->x, p->w, y, y + h);
        if (!draw) {
            continue;
        }
        snprintf(t, sizeof t, "%d", m->topic[i].pages);
        pl_band_row(p->c, p->s, &p->line, p->x, p->w + FAR, y, y + h, on ? PL_CHOSEN : PL_REST, HELP_RGB);
        pl_text(p->c, at, mid, m->topic[i].label, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, m->topic[i].label, right - 24.0f - at, 4));
        pl_text_right(p->c, right, mid, t, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 4);
        if (i > 0) {
            pl_rule(p->c, p->s, &p->line, p->x, p->w + FAR, y);
        }
    }
}

static void turn(const Help *p, float x, float y, float way, UiSpot *spot)
{
    const FxPoint q[3] = { { x + way * 3.75f, y }, { x - way * 2.25f, y + way * 4.5f }, { x - way * 2.25f, y - way * 4.5f } };

    pl_fill(p->c, q, 3, PL_PAPER, 255);
    spot->r = (EidosUiRect){ (int)x - 12, (int)y - 12, 24, 24 };
}

/* The page's name on the field, and which of them it is between two arrows. */
static void draw_name(const Help *p)
{
    static const UiSpot nowhere;
    UiHelpPage *m = p->m;
    const float left = (float)m->in.safe_l + 14.25f, y = PL_TOP + 42.0f, room = p->x + pl_off(&p->line, PL_TOP + 24.0f) - left - 12.0f;
    char t[24];

    pl_text_deep(p->c, left, PL_TOP + 9.0f, m->title, PL_PAPER, pl_text_fit(p->c, m->title, room, 5));
    m->prev = m->next = nowhere;
    if (m->n_page < 2) {
        return;
    }
    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->n_page);
    pl_text(p->c, left + 14.25f, y, t, PL_PAPER, (s32)PL_SHADOW, 4);
    if (m->page > 0) {
        turn(p, left + 4.5f, y, -1.0f, &m->prev);
    }
    if (m->page < m->n_page - 1) {
        turn(p, left + 24.0f + fx_text_w(p->c, t, UI_FONT_LARGE, 4), y, 1.0f, &m->next);
    }
}

void pl_help(EidosUiCtx *c, int leans, UiHelpPage *m)
{
    const PlType field = pl_field_type(HELP_RGB);
    const float left = (float)m->in.safe_l;
    float least, most, floor_y;
    PlNote note = { "", 0.0f, 3 };
    int draw;
    Help p;
    FxPart part;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.x = (m->n > 0 ? LIST_X : WORDS_X) + (p.w - 640.0f) / 2.0f;
    p.line = pl_line(leans, (PL_TOP + p.foot) / 2.0f);
    if (m->n > 0) {
        if (!leans) {
            p.line.mid = PL_TOP + ((float)ui_clamp(m->cur, 0, m->n - 1) + 0.5f) * (p.foot - PL_TOP) / (float)m->n;
        }
        note = pl_note(c, &p.line, left + 15.0f, p.x, m->words, p.foot, 4);
    }
    floor_y = m->n > 0 ? fminf(p.foot - note.h - 12.0f, p.foot - 75.0f) : p.foot - 97.5f;
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    pl_field(c, &m->in, &field, floor_y, p.x + most);
    if (m->mark != NULL) {
        const float d = fx_dot(c, 9), mid = (left + p.x + pl_off(&p.line, floor_y - 60.0f)) / 2.0f;
        const float x = floorf(mid - (float)m->mark->w * d / 2.0f), y = floorf(floor_y - 18.0f - (float)m->mark->h * d);
        int i;

        for (i = 0; i < 4; i++) {       /* its letters are cut out of the C-Gear's black: a dot of it around the sign */
            fx_image(c, x + d * (float)((i == 0) - (i == 1)), y + d * (float)((i == 2) - (i == 3)), m->mark, 9, 255, 0x101010, 256);
        }
        fx_image(c, x, y, m->mark, 9, 255, 0, 0);
    }
    draw_name(&p);
    if (m->n > 0) {
        pl_note_draw(c, p.s, &p.line, left + 15.0f, p.x, &note, p.foot);
    }
    draw = pl_part(c, &part, "help words", leans, help_key(&p), p.x + least, PL_TOP, p.w, p.foot);
    if (m->n > 0) {
        topics(&p, draw);
    } else if (draw) {
        pl_band_row(c, p.s, &p.line, p.x, p.w + FAR, PL_TOP, p.foot, PL_REST, 0);
        draw_words(&p);
    }
    if (draw) {
        fx_part_end(c, &part);
    }
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_OPTIONS, m->top.title);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
