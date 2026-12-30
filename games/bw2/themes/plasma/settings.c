/*
 * games/bw2/themes/plasma/settings.c -- eidos' own settings: the game itself
 * stays at the left with what the chosen row does under it, the rows of the
 * open tab at the right of the page's line, the tabs in the bar.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define LIST_POINT 252.0f       /* the line's place: Horos', Helix's       */
#define LIST_LEANS 276.0f
#define ROW_H 34.5f             /* a row is at least this high             */
#define SEEN 12                 /* and there are at most this many         */
#define CUT 3.75f               /* a value's plate leans                   */
#define SUB 12.0f               /* a setting of the mod above it stands further in */
#define ICON 24.0f
#define TOLD_LINE 16.5f
#define FAR 150.0f

typedef struct List {
    EidosUiCtx *c;
    const PlSet *s;
    PlLine line;
    float x, words_end, end;    /* its place, where a row's values end, where its ground does */
    float top, row, foot;
    int shown;
    u32 rgb;
} List;

static const UiSpot k_nowhere;

static List list_at(EidosUiCtx *c, int leans, const UiPageIn *in)
{
    List l;

    l.c = c;
    l.s = pl_set(in->look);
    l.foot = (float)(in->h - pl_foot_h(in));
    l.top = PL_TOP;
    l.line = pl_line(leans, leans ? l.foot / 2.0f : (l.top + l.foot) / 2.0f);
    l.x = leans ? LIST_LEANS : LIST_POINT;
    l.words_end = (float)(in->w - in->safe_r) - 13.5f;
    l.end = (float)in->w + FAR;
    l.shown = (int)((l.foot - l.top) / ROW_H);
    l.shown = l.shown > SEEN ? SEEN : l.shown;
    l.row = (l.foot - l.top) / (float)l.shown;
    l.rgb = pl_entry_rgb(UI_ENTRY_OPTIONS);
    return l;
}

static UiSpot box_spot(float x0, float x1, float y0, float y1)
{
    UiSpot s = k_nowhere;

    s.r.x = (int)floorf(x0 + 0.5f);
    s.r.y = (int)floorf(y0 + 0.5f);
    s.r.w = (int)floorf(x1 + 0.5f) - s.r.x;
    s.r.h = (int)floorf(y1 + 0.5f) - s.r.y;
    return s;
}

/* A part for what stands on a row of the list, or left of it. */
static int row_part(const List *l, const UiPageIn *in, FxPart *part, const char *name, int i, u32 key, float y0, float y1, int left)
{
    float least, most;

    pl_off_ends(&l->line, y0, y1, &least, &most);
    return pl_part(l->c, part, name, i, key, left ? 0.0f : l->x + least, y0 - 1.0f, left ? l->x + most : (float)in->w, y1);
}

/* ---- what a row is set to ---- */

typedef struct Row {
    const List *l;
    UiSettingsRow *o;
    float y;                    /* its middle                              */
    int chosen;
    u32 ink, dim;
    s32 shadow;
} Row;

static float choice_w(EidosUiCtx *c, const UiSettingsRow *o)
{
    float w = 0.0f;
    int i;

    for (i = 0; i < o->n && i < UI_SETTINGS_VALUES; i++) {
        w += fx_text_w(c, o->value[i].label, UI_FONT_LARGE, 3) + 13.5f;
    }
    return w;
}

/* All its values beside each other, the one it has on a plate. */
static void draw_choice(const Row *r)
{
    const List *const l = r->l;
    const PlSet *const s = l->s;
    const u32 plate = r->chosen ? l->rgb : s->light ? s->dim : pl_mix(s->row_top, s->dim, 0.45f);
    float x = l->words_end - choice_w(l->c, r->o) + 3.0f;
    int i;

    for (i = 0; i < r->o->n && i < UI_SETTINGS_VALUES; i++) {
        UiSettingsValue *v = &r->o->value[i];
        const float words = fx_text_w(l->c, v->label, UI_FONT_LARGE, 3), w = words + 10.5f;
        const int set = i == r->o->at;

        if (set) {
            pl_lean(l->c, x + CUT, x + w, r->y - 7.425f, x, x + w - CUT, r->y + 8.4f, plate, r->o->off ? 110 : 255);
        }
        pl_text(l->c, x + (w - words) / 2.0f, r->y, v->label, set && !r->o->off ? 0xFFFFFFu : r->dim, set && !r->o->off ? (s32)PL_SHADOW : r->shadow, 3);
        v->spot = box_spot(x - 1.5f, x + w + 1.5f, r->y - l->row / 2.0f, r->y + l->row / 2.0f);
        x += w + 3.0f;
    }
}

/* One value between two arrows; returns its left end. */
static float draw_step(const Row *r, const char *word, float least)
{
    const List *const l = r->l;
    const int size = pl_text_fit(l->c, word, 160.0f, 3);
    const float words = fx_text_w(l->c, word, UI_FONT_LARGE, size), w = fmaxf(words + 25.5f, least), x = l->words_end - w, y = r->y;
    const FxPoint left[3] = { { x, y }, { x + 6.0f, y - 4.5f }, { x + 6.0f, y + 4.5f } };
    const FxPoint right[3] = { { x + w, y }, { x + w - 6.0f, y + 4.5f }, { x + w - 6.0f, y - 4.5f } };
    const u32 mark = r->chosen && !r->o->off ? l->rgb : l->s->dim;

    pl_fill(l->c, left, 3, mark, r->o->off ? 110 : 255);
    pl_fill(l->c, right, 3, mark, r->o->off ? 110 : 255);
    pl_text(l->c, x + (w - words) / 2.0f, y, word, r->ink, r->shadow, size);
    r->o->less = box_spot(x - 7.0f, x + 14.0f, y - l->row / 2.0f, y + l->row / 2.0f);
    r->o->more = box_spot(x + w - 14.0f, x + w + 7.0f, y - l->row / 2.0f, y + l->row / 2.0f);
    return x;
}

static void draw_bar(const Row *r, float room)
{
    const List *const l = r->l;
    const UiSettingsRow *const o = r->o;
    const float w = fminf(90.0f, room - 46.5f), x = l->words_end - w - 33.0f, y = r->y;
    const float part = o->max > o->min ? (float)(o->now - o->min) / (float)(o->max - o->min) : 0.0f, at = x + w * fmaxf(0.0f, fminf(1.0f, part));
    const u32 plate = r->chosen ? l->rgb : l->s->light ? l->s->dim : pl_mix(l->s->row_top, l->s->dim, 0.45f);

    pl_box(l->c, x, y - 3.0f, x + w, y + 3.0f, l->s->dim, o->off ? 110 : 255);
    pl_box(l->c, x, y - 3.0f, at, y + 3.0f, plate, o->off ? 110 : 255);
    pl_box(l->c, at - 2.25f, y - 6.0f, at + 2.25f, y + 6.0f, r->ink, 255);
    pl_text_right(l->c, l->words_end, y, o->text, r->ink, r->shadow, 4);
    r->o->bar = box_spot(x, x + w, y - l->row / 2.0f, y + l->row / 2.0f);
}

static void draw_key(const Row *r)
{
    const List *const l = r->l;
    const UiSettingsRow *const o = r->o;
    float x = l->words_end;

    if (o->busy) {
        pl_text_right(l->c, x, r->y, o->text, r->chosen ? l->rgb : r->ink, r->shadow, 4);
        return;
    }
    if (o->pad < 0 && o->key[0] == '\0') {
        pl_text_right(l->c, x, r->y, o->text, r->dim, r->shadow, 3);
        return;
    }
    if (o->pad >= 0) {
        x -= pl_pad_cap(l->c, x, r->y, o->pad, r->chosen != l->s->light);
        x -= 6.0f;
    }
    if (o->key[0] != '\0') {
        (void)pl_key_cap(l->c, x, r->y, o->key);
    }
}

/* What stands at the right end of a row; `room` from its name on. */
static void draw_value(const Row *r, float room)
{
    const List *const l = r->l;
    UiSettingsRow *const o = r->o;
    char typed[100];

    switch (o->kind) {
    case UI_SETTING_CHOICE:
        if (choice_w(l->c, o) <= room) {
            draw_choice(r);
        } else {
            (void)draw_step(r, o->at >= 0 && o->at < o->n ? o->value[o->at].label : o->text, 64.5f);
        }
        break;
    case UI_SETTING_NUMBER:
        snprintf(typed, sizeof typed, "%s%s", o->text, o->busy ? "_" : "");
        (void)draw_step(r, typed, 64.5f);
        break;
    case UI_SETTING_BAR:
        draw_bar(r, room);
        break;
    case UI_SETTING_KEY:
        draw_key(r);
        break;
    case UI_SETTING_TEXT:
    case UI_SETTING_INFO:
        snprintf(typed, sizeof typed, "%s%s", o->text, o->busy ? "_" : "");
        pl_text_right(l->c, l->words_end, r->y, typed, o->kind == UI_SETTING_INFO ? r->dim : r->ink, r->shadow, pl_text_fit(l->c, typed, room, 4));
        break;
    default:
        break;
    }
}

/* What a value needs beside a row's name. */
static float value_needs(const List *l, const UiSettingsRow *o)
{
    switch (o->kind) {
    case UI_SETTING_CHOICE:
        return o->n == 2 ? choice_w(l->c, o) + 10.5f : 72.0f;
    case UI_SETTING_NUMBER:
        return 72.0f;
    case UI_SETTING_BAR:
        return 100.0f;
    case UI_SETTING_KEY:
        return 48.0f;
    case UI_SETTING_TEXT:
    case UI_SETTING_INFO:
        return fminf(fx_text_w(l->c, o->text, UI_FONT_LARGE, 3), 120.0f) + 10.5f;
    default:
        return 0.0f;
    }
}

/* ---- the rows ---- */

static void draw_row(const List *l, UiSettingsPage *m, int place)
{
    const int i = m->first + place;
    UiSettingsRow *const o = &m->row[i];
    const int head = o->kind == UI_SETTING_HEADING, chosen = i == m->cur && !head;
    const float y = l->top + (float)place * l->row, mid = y + l->row / 2.0f + (head ? 4.5f : 0.0f);
    const float x = l->x + pl_off(&l->line, mid) + 19.5f + (o->sub ? SUB : 0.0f) + (o->icon != NULL ? ICON + 6.0f : 0.0f);
    const float room = l->words_end - x;
    const int size = pl_text_fit(l->c, o->label, room - value_needs(l, o), head ? 3 : 4);
    const u32 dim = chosen ? pl_mix(l->s->on_ink, 0x808890u, 0.5f) : l->s->dim;
    const Row r = { l, o, mid, chosen, o->off ? dim : pl_row_ink(l->s, chosen), dim, pl_row_shadow(l->s, chosen) };
    const int state = chosen ? PL_CHOSEN : head ? PL_NONE : PL_REST;
    const u32 key = fx_key(pl_row_key(o->label, x, y, l->row, l->end, state, size, r.ink), &o->icon, sizeof o->icon);
    FxPart part;

    if (row_part(l, &m->in, &part, "settings", place, key, y, y + l->row, 0)) {
        pl_band_row(l->c, l->s, &l->line, l->x, l->end, y, y + l->row, state, l->rgb);
        if (o->icon != NULL) {
            const int large = o->icon->w > (int)ICON || o->icon->h > (int)ICON;
            const float k = large ? 2.0f / 3.0f : 1.0f;

            fx_image(l->c, x - 6.0f - ICON / 2.0f - (float)o->icon->w * k / 2.0f, mid - (float)o->icon->h * k / 2.0f, o->icon, large ? 2 : 3, 255, 0, 0);
        }
        pl_text(l->c, x, mid, o->label, head ? l->s->dim : r.ink, r.shadow, size);
        if (head) {
            pl_band(l->c, &l->line, l->x, l->end, y + l->row - 0.75f, y + l->row + 0.75f, l->s->dim, 255);
        }
        fx_part_end(l->c, &part);
    }
    if (head) {
        return;
    }
    o->spot = pl_band_spot(&l->line, l->x, (float)m->in.w - pl_off(&l->line, y), y, y + l->row);
    o->spot.lean_r = 0.0f;
    draw_value(&r, room - fx_text_w(l->c, o->label, UI_FONT_LARGE, size) - 7.5f);
}

static void draw_list(const List *l, UiSettingsPage *m)
{
    const float arrow = (float)(m->in.w - m->in.safe_r) - 6.75f;
    int i;

    for (i = 0; i < l->shown; i++) {
        const float y = l->top + (float)i * l->row;
        FxPart part;

        if (m->first + i < m->n_row) {
            draw_row(l, m, i);
        } else if (row_part(l, &m->in, &part, "settings", i, pl_row_key("", l->x, y, l->row, l->end, -1, 0, 0), y, y + l->row, 0)) {
            pl_band_row(l->c, l->s, &l->line, l->x, l->end, y, y + l->row, PL_NONE, 0);
            fx_part_end(l->c, &part);
        }
    }
    for (i = 1; i < l->shown && m->first + i <= m->n_row; i++) {
        if (m->first + i != m->cur && m->first + i - 1 != m->cur) {
            pl_rule(l->c, l->s, &l->line, l->x, l->end, l->top + (float)i * l->row);
        }
    }
    if (m->first > 0) {
        pl_arrow(l->c, arrow, l->top + 6.75f, -1.0f, 3.75f, l->s->accent);
    }
    if (m->first + l->shown < m->n_row) {
        pl_arrow(l->c, arrow, l->foot - 6.75f, 1.0f, 3.75f, l->s->accent);
    }
}

/* ---- under the game ---- */

/* What the chosen row does. */
static void draw_told(const List *l, const UiSettingsPage *m)
{
    const float left = (float)m->in.safe_l + 15.0f, room = l->x + pl_off(&l->line, l->foot - 37.5f) - 15.0f - left;
    char line[6][PL_LINE];
    const int n = pl_lines(l->c, m->help, room, 3, 6, line);
    const float h = 34.5f + (float)(n - 1) * TOLD_LINE - (n > 1 ? 3.0f : 0.0f);
    FxPart part;
    int i;

    if (n == 0 || !row_part(l, &m->in, &part, "settings told", 0, pl_row_key(m->help, l->x, left, h, l->foot, n, 0, 0), l->foot - h, l->foot, 1)) {
        return;
    }
    pl_slab(l->c, l->s, &l->line, l->x, l->foot - h, l->foot, 0, 0);
    for (i = 0; i < n; i++) {
        pl_text(l->c, left, l->foot - h + 11.25f + (float)i * TOLD_LINE, line[i], l->s->ink, pl_row_shadow(l->s, 0), 3);
    }
    fx_part_end(l->c, &part);
}

/* A question, its answers under it; the list gets dark. */
static void draw_question(const List *l, UiSettingsPage *m)
{
    const float left = (float)m->in.safe_l, low = l->foot - (float)m->ask.n * l->row, room = l->x + pl_off(&l->line, low - 30.0f) - 27.0f - left;
    char line[5][PL_LINE];
    const int n = pl_lines(l->c, m->question, room, 4, 5, line);
    const float y = low - 36.0f - (float)(n - 1) * 18.75f;
    int i;

    pl_band(l->c, &l->line, l->x, l->end, l->top, l->foot, 0x06080Cu, 140);
    pl_slab(l->c, l->s, &l->line, l->x, y, low, 0, 0);
    for (i = 0; i < n; i++) {
        pl_text(l->c, left + 15.0f, y + 18.0f + (float)i * 18.75f, line[i], l->s->ink, pl_row_shadow(l->s, 0), 4);
    }
    for (i = 0; i < m->ask.n; i++) {
        const int chosen = i == m->ask.cur;
        const float at = low + (float)i * l->row;

        pl_slab(l->c, l->s, &l->line, l->x, at, at + l->row, chosen, l->rgb);
        pl_text(l->c, left + 18.0f, at + l->row / 2.0f, m->ask.label[i], pl_row_ink(l->s, chosen), pl_row_shadow(l->s, chosen), 4);
        m->ask.spot[i] = pl_band_spot(&l->line, -pl_off(&l->line, at), l->x, at, at + l->row);
        m->ask.spot[i].lean_l = 0.0f;
    }
}

/* ---- the page ---- */

static void draw_tabs(const List *l, int leans, UiSettingsPage *m)
{
    const float right = (float)(m->in.w - m->in.safe_r) - 3.0f;
    char title[64];
    float x;

    pl_upper(title, sizeof title, m->top.title);
    x = fmaxf(112.5f + (float)m->in.safe_l, pl_page_head(l->c, &m->in, UI_ENTRY_OPTIONS, title));
    pl_bar_words(l->c, l->s, leans, x, right, m->tab_label, m->n_tab, m->tab, l->rgb, m->tab_spot);
    m->tab_before = m->tab_after = k_nowhere;
    if (m->tab_spot[0].r.w == 0 || m->tab_spot[m->n_tab - 1].r.w == 0) {       /* not all have room: an arrow at both ends */
        m->tab_before = box_spot(x, x + 12.0f, 0.0f, 23.0f);
        m->tab_after = box_spot(right - 12.0f, right + 3.0f, 0.0f, 23.0f);
    }
}

void pl_settings(EidosUiCtx *c, int leans, UiSettingsPage *m)
{
    const List l = list_at(c, leans, &m->in);
    const char *const right = m->hints.right;
    int i, j;

    for (i = 0; i < m->n_row; i++) {
        UiSettingsRow *o = &m->row[i];

        o->spot = o->less = o->more = o->bar = k_nowhere;
        for (j = 0; j < UI_SETTINGS_VALUES; j++) {
            o->value[j].spot = k_nowhere;
        }
    }
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    m->ask.up = m->ask.down = k_nowhere;
    ui_settings_window(m, l.shown, 1);
    draw_list(&l, m);
    if (m->question[0] != '\0') {
        draw_question(&l, m);
    } else {
        draw_told(&l, m);
    }
    pl_seam(c, l.s, &l.line, l.x, l.top, l.foot, 1);
    ui_page_world_right(l.top, l.x + pl_off(&l.line, l.top), leans ? l.foot : l.line.mid,
                        l.x + pl_off(&l.line, leans ? l.foot : l.line.mid));
    pl_top_bar(c, l.s, &m->in);
    if (m->n_tab > 0) {
        draw_tabs(&l, leans, m);
    }
    m->panel = m->ask.panel = k_nowhere;
    if (right[0] == '\0') {
        m->hints.right = m->count;
    }
    pl_hints(c, &m->in, &m->hints, 0);
    m->hints.right = right;
}
