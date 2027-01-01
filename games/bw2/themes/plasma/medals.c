/*
 * games/bw2/themes/plasma/medals.c -- what Horos and Helix share of the
 * Medal Box: the chosen Medal at the left and the words under it, the
 * manual; and the whole page of another player's Medal Rally.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define MEDAL_Y 172.5f          /* the middle of the large picture         */
#define MEDAL_THIRDS 7
#define FLOOR 75.0f             /* the field's foot, up from the page's    */
#define SHINES 20               /* frames                                  */
#define BOX_ITEM 627            /* the Medal Box                           */
#define BOX_THIRDS 9
#define BOX_TYPE 10

u32 pl_medal_tick(const PlSet *s, int chosen)
{
    return chosen ? PL_MEDAL_RGB : s->light ? 0xB07800u : 0xF8C020u;
}

/* The type whose colours the picture's go with. */
static const PlType *tone_type(const UiMedal *q)
{
    static const int k_type[6] = { 9, 10, 1, 3, 12, 8 };

    return pl_type_colours(k_type[q == NULL || q->tone < 0 || q->tone > 5 ? 5 : q->tone]);
}

void pl_tick(EidosUiCtx *c, float x, float y, u32 rgb)
{
    const float a = 1.5f, d = 1.06f;            /* half the stroke, and that on a slope */
    const FxPoint down[4] = { { x - 6.0f - d, y + d }, { x - 6.0f + d, y - d }, { x - 1.5f + d, y + 5.25f - d }, { x - 1.5f, y + 5.25f + a } };
    const FxPoint up[4] = { { x - 1.5f - d, y + 5.25f - d }, { x + 7.5f - d, y - 5.25f - d }, { x + 7.5f + d, y - 5.25f + d }, { x - 1.5f, y + 5.25f + a } };

    pl_fill(c, down, 4, rgb, 255);
    pl_fill(c, up, 4, rgb, 255);
}

static const UiMedal *chosen_medal(const UiMedalsPage *m)
{
    const int i = m->cur - m->first;

    return m->cur >= 0 && i >= 0 && i < m->n ? &m->medal[i] : NULL;
}

u32 pl_medals_key(const UiMedalsPage *m)
{
    const int v[10] = { m->total, m->first, m->n, m->cur, m->favorite, m->show.n, m->show.cur, m->n_manual, m->in.w, m->in.h };
    u32 key = fx_key(fx_key(0, v, sizeof v), &m->in.safe_r, sizeof m->in.safe_r);
    int i;

    for (i = 0; i < m->n && i < UI_MEDALS_VIEW; i++) {
        const UiMedal *q = &m->medal[i];
        const int own[3] = { q->id, q->hint, q->is_new };

        key = fx_key_text(fx_key(fx_key(key, own, sizeof own), &q->icon, sizeof q->icon), q->name);
    }
    for (i = 0; i < m->show.n && i < UI_ANSWERS_MAX; i++) {
        key = fx_key_text(key, m->show.label[i]);
    }
    for (i = 0; i < m->n_manual && i < UI_MEDAL_MANUAL; i++) {
        key = fx_key_text(fx_key_text(key, m->manual[i].key), m->manual[i].text);
    }
    return fx_key_text(key, m->date);
}

void pl_medal_left(EidosUiCtx *c, const UiMedalsPage *m, const PlLine *l, float x, float at)
{
    const UiMedal *q = chosen_medal(m);
    const float foot = (float)(m->in.h - pl_foot_h(&m->in)), left = (float)m->in.safe_l, y = MEDAL_Y;
    const PlType *t = m->n_manual > 0 ? pl_type_colours(BOX_TYPE) : tone_type(q);
    float least, most;

    pl_off_ends(l, PL_TOP, foot, &least, &most);
    pl_field(c, &m->in, t, foot - FLOOR, x + most);
    if (m->n_manual > 0) {
        pl_goods_icon(c, ui_item_icon(BOX_ITEM), at, y - 11.0f, BOX_THIRDS);
        return;
    }
    if (q == NULL) {
        return;
    }
    if (q->icon != NULL) {
        const float d = fx_dot(c, MEDAL_THIRDS) / 2.0f;
        const int shine = m->turning >= 0 && m->turning < SHINES ? 170 - 170 * m->turning / SHINES : 0;

        fx_image(c, at - (float)q->icon->w * d, y - (float)q->icon->h * d, q->icon, MEDAL_THIRDS, 255, PL_PAPER, shine);
    }
    if (m->show.n == 0) {
        const float words = left + 13.5f, room = x + pl_off(l, 46.5f) - words - 12.0f;

        pl_text(c, words, 46.5f, q->name, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(c, q->name, room, 6));
        pl_text(c, words, 69.0f, m->date_label, PL_PAPER, (s32)PL_SHADOW, 3);
        pl_text(c, words + 6.0f + fx_text_w(c, m->date_label, UI_FONT_LARGE, 3), 66.0f, m->date, PL_PAPER, (s32)PL_SHADOW, 4);
    }
}

float pl_medal_note(EidosUiCtx *c, const PlSet *s, const UiMedalsPage *m, const PlLine *l, float x)
{
    static float high;          /* it does not get lower from one Medal to the next */
    static u32 age;
    const int list = m->show.n == 0 && m->n_manual == 0;
    const char *const text = m->n_manual > 0 ? m->manual_note : m->show.n > 0 ? m->question : m->total == 0 ? m->empty : m->text;
    const float foot = (float)(m->in.h - pl_foot_h(&m->in)), left = (float)m->in.safe_l;
    PlNote note = pl_note(c, l, left, x, text, foot, 4);

    if (m->in.age < age) {
        high = 0.0f;
    }
    age = m->in.age;
    if (list) {
        high = fmaxf(high, note.h);
        note.h = note.h > 0.0f ? high : 0.0f;
    }
    pl_note_draw(c, s, l, left, x, &note, foot);
    return note.h;
}

void pl_medal_manual(EidosUiCtx *c, const PlSet *s, const UiMedalsPage *m, const PlLine *l, float x, float right)
{
    const float from = x + 25.5f, far_x = (float)m->in.w + 150.0f;
    const s32 shadow = pl_row_shadow(s, 0);
    float y = PL_TOP + 33.0f;
    int i;

    pl_text(c, from + pl_off(l, y), y, m->manual_title, s->ink, shadow, pl_text_fit(c, m->manual_title, right - from - pl_off(l, y), 6));
    y += 34.5f;
    for (i = 0; i < m->n_manual && i < UI_MEDAL_MANUAL; i++) {
        if (i > 0) {
            pl_band(c, l, x, far_x, y + 2.0f, y + 3.2f, s->dim, 255);
            y += 24.75f;
        }
        if (m->manual[i].key[0] != '\0') {
            pl_text(c, from + pl_off(l, y), y, m->manual[i].key, s->accent, shadow, 5);
            y += 20.25f;
        }
        y = pl_para(c, l, m->manual[i].text, from, right, right, y, 20.25f, 4, s->ink, shadow);
    }
}

/* ---- the Medal Rally ---- */

#define RALLY_X 300.75f
#define ROW_H 40.5f
#define FACTS 3

/* The ground's colour is the rank's, as in the game, which never names the rank. */
static const u32 k_rank[6] = { 0x38B8F0u, 0xE07028u, 0xA8B4C0u, 0xE8A828u, 0x3058C0u, 0xE8E8F0u };

typedef struct Rally {
    PlLine line;
    float x, w, foot, low;      /* the line's place, the page's end and foot, the rows' foot */
    int n;
    const char *label[FACTS], *value[FACTS];
} Rally;

static Rally rally_at(int leans, const UiRallyPage *m)
{
    Rally p;
    int n = 0;

    p.w = (float)m->in.w;
    p.x = RALLY_X - fmaxf(0.0f, 640.0f - p.w);
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.line = pl_line(leans, leans ? p.foot / 2.0f : PL_TOP + (float)FACTS * ROW_H);
    p.label[n] = m->count_label;
    p.value[n++] = m->count;
    p.label[n] = m->favorite_label;
    p.value[n++] = m->name;
    if (m->date[0] != '\0') {
        p.label[n] = m->date_label;
        p.value[n++] = m->date;
    }
    p.n = n;
    p.low = PL_TOP + (float)n * ROW_H;
    return p;
}

static void draw_rally(EidosUiCtx *c, const PlSet *s, const UiRallyPage *m, const Rally *p)
{
    const float far_x = p->w + 150.0f, edge = p->w - (float)m->in.safe_r - 12.0f;
    const s32 shadow = pl_row_shadow(s, 0);
    int i;

    pl_band_row(c, s, &p->line, p->x, far_x, PL_TOP, p->foot, PL_NONE, 0);
    for (i = 0; i < p->n; i++) {
        const float y = PL_TOP + (float)i * ROW_H, mid = y + ROW_H / 2.0f, off = pl_off(&p->line, mid), at = p->x + 19.5f + off;
        const float end = p->line.leans ? fminf(p->w - (float)m->in.safe_r - 60.0f + off, edge) : edge;
        const float room = end - at - fx_text_w(c, p->label[i], UI_FONT_LARGE, 4) - 12.0f;

        pl_band_row(c, s, &p->line, p->x, far_x, y, y + ROW_H, PL_REST, 0);
        if (i > 0) {
            pl_rule(c, s, &p->line, p->x, far_x, y);
        }
        pl_text(c, at, mid, p->label[i], s->ink, shadow, 4);
        pl_text_right(c, end, mid, p->value[i], s->ink, shadow, pl_text_fit(c, p->value[i], room, 4));
    }
    if (m->icon != NULL) {
        const float y = (p->low + p->foot) / 2.0f;

        pl_goods_icon(c, m->icon, (p->x + p->w) / 2.0f + 15.0f + (p->line.leans ? pl_off(&p->line, y) : 0.0f), y, 8);
    }
}

void pl_rally(EidosUiCtx *c, int leans, UiRallyPage *m)
{
    const PlSet *s = pl_set(m->in.look);
    const Rally p = rally_at(leans, m);
    const PlType t = pl_field_type(k_rank[m->rank >= 0 && m->rank < 6 ? m->rank : 0]);
    const float left = (float)m->in.safe_l, arrow = p.w - (float)m->in.safe_r - 12.0f;
    const PlNote note = pl_note(c, &p.line, left, p.x, m->text, p.foot, 4);
    const float floor_y = p.foot - fmaxf(45.0f, note.h > 0.0f ? note.h + 10.5f : 0.0f);
    const int v[4] = { m->in.w, m->in.h, m->in.safe_r, m->prev * 2 + m->next };
    u32 key = fx_key(fx_key(0, v, sizeof v), &m->icon, sizeof m->icon);
    float least, most, x = left + 132.0f, room = floor_y - PL_TOP - 34.0f;
    const UiSpot nowhere = { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    FxPart part;
    int i;

    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    if (leans) {
        x = (left + p.x) / 2.0f + pl_off(&p.line, floor_y - 45.0f) / 2.0f;
    }
    pl_field(c, &m->in, &t, floor_y, p.x + most);
    pl_figure(c, m->player, x, floor_y, room);
    pl_text(c, left + 13.5f, 46.5f, m->title, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(c, m->title, p.x + pl_off(&p.line, 46.5f) - left - 25.5f, 6));
    for (i = 0; i < p.n; i++) {
        key = fx_key_text(fx_key_text(key, p.label[i]), p.value[i]);
    }
    if (pl_part(c, &part, "rally", leans, key, p.x + least, PL_TOP, p.w, p.foot)) {
        draw_rally(c, s, m, &p);
        fx_part_end(c, &part);
    }
    pl_note_draw(c, s, &p.line, left, p.x, &note, p.foot);
    pl_seam(c, s, &p.line, p.x, PL_TOP, p.foot, 1);
    m->prev_spot = m->next_spot = nowhere;
    if (m->prev) {
        pl_arrow(c, arrow, p.foot - 25.5f, -1.0f, 3.75f, s->ink);
        m->prev_spot.r = (EidosUiRect){ (int)arrow - 14, (int)p.foot - 34, 26, 16 };
    }
    if (m->next) {
        pl_arrow(c, arrow, p.foot - 10.5f, 1.0f, 3.75f, s->ink);
        m->next_spot.r = (EidosUiRect){ (int)arrow - 14, (int)p.foot - 18, 26, 18 };
    }
    pl_top_bar(c, s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_CARD, m->top.title);
    pl_hints(c, &m->in, &m->hints, s->accent);
}
