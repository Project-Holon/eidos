/*
 * games/bw2/themes/plasma/options.c -- the options: the held picture of the
 * world at the left with what the chosen row does under it, the rows at the
 * right of the page's line, the pages' names in the bar.
 */
#include <math.h>
#include <string.h>

#include "plasma.h"

#define LIST_POINT 252.0f       /* the line's place: Horos', Helix's       */
#define LIST_LEANS 276.0f
#define ROW_H 34.5f             /* a row is at least this high             */
#define ROWS 12
#define CUT 3.75f               /* a value's plate leans                   */
#define TOLD_LINE 16.5f

typedef struct List {
    EidosUiCtx *c;
    const PlSet *s;
    PlLine line;
    float x, words_end;         /* its place, where a row's values end     */
    float top, row, foot;
    int first, shown, total;    /* rows, "Confirm" and "Quit" with them    */
    u32 rgb;
} List;

static const UiSpot k_nowhere;

static List list_at(EidosUiCtx *c, int leans, const UiOptionsPage *m)
{
    List l;

    l.c = c;
    l.s = pl_set(m->in.look);
    l.foot = (float)(m->in.h - pl_foot_h(&m->in));
    l.top = PL_TOP;
    l.line = pl_line(leans, leans ? l.foot / 2.0f : (l.top + l.foot) / 2.0f);
    l.x = leans ? LIST_LEANS : LIST_POINT;
    l.words_end = (float)(m->in.w - m->in.safe_r) - 13.5f;
    l.shown = (int)((l.foot - l.top) / ROW_H);
    l.shown = l.shown > ROWS ? ROWS : l.shown;
    l.row = (l.foot - l.top) / (float)l.shown;
    l.total = m->n_row + 2;
    l.first = m->cur - l.shown / 2;
    l.first = l.first > l.total - l.shown ? l.total - l.shown : l.first;
    l.first = l.first < 0 ? 0 : l.first;
    l.rgb = pl_entry_rgb(UI_ENTRY_OPTIONS);
    return l;
}

static UiSpot box_spot(float x0, float x1, float y0, float y1)
{
    UiSpot s = k_nowhere;

    s.r = (EidosUiRect){ (int)floorf(x0), (int)floorf(y0), (int)ceilf(x1) - (int)floorf(x0), (int)ceilf(y1) - (int)floorf(y0) };
    return s;
}

/* The value between two arrows: a stepper's, or one of several that have no room beside each other. */
static void draw_step(const List *l, UiOptionRow *o, float y, int chosen)
{
    const char *word = o->n == 1 ? o->value[0] : o->cur >= 0 ? o->value[o->cur] : "---";
    const float words = fx_text_w(l->c, word, UI_FONT_LARGE, 3), w = fmaxf(words + 25.5f, 64.5f), x = l->words_end - w;
    const FxPoint left[3] = { { x, y }, { x + 6.0f, y - 4.5f }, { x + 6.0f, y + 4.5f } };
    const FxPoint right[3] = { { x + w, y }, { x + w - 6.0f, y + 4.5f }, { x + w - 6.0f, y - 4.5f } };
    const UiSpot less = box_spot(x - 7.0f, x + 14.0f, y - l->row / 2.0f, y + l->row / 2.0f);
    const UiSpot more = box_spot(x + w - 14.0f, x + w + 7.0f, y - l->row / 2.0f, y + l->row / 2.0f);
    const u32 mark = chosen ? l->rgb : l->s->dim;

    pl_fill(l->c, left, 3, mark, 255);
    pl_fill(l->c, right, 3, mark, 255);
    pl_text(l->c, x + (w - words) / 2.0f, y, word, pl_row_ink(l->s, chosen), pl_row_shadow(l->s, chosen), 3);
    if (o->n == 1) {
        o->less = less;
        o->more = more;
        return;
    }
    if (o->cur > 0) {
        o->value_spot[o->cur - 1] = less;
    }
    if (o->cur + 1 < o->n) {
        o->value_spot[o->cur + 1] = more;
    }
}

static float values_w(EidosUiCtx *c, const UiOptionRow *o)
{
    float w = 0.0f;
    int i;

    for (i = 0; i < o->n; i++) {
        w += fx_text_w(c, o->value[i], UI_FONT_LARGE, 3) + 13.5f;
    }
    return w;
}

static void draw_values(const List *l, UiOptionRow *o, float y, int chosen)
{
    const PlSet *s = l->s;
    const u32 dim = chosen ? pl_mix(s->on_ink, 0x808890u, 0.5f) : s->dim;
    const u32 plate = chosen ? l->rgb : s->light ? s->dim : pl_mix(s->row_top, s->dim, 0.45f);
    float x = l->words_end - values_w(l->c, o) + 3.0f;
    int i;

    for (i = 0; i < o->n; i++) {
        const float words = fx_text_w(l->c, o->value[i], UI_FONT_LARGE, 3), w = words + 10.5f;
        const int set = i == o->cur;

        if (set || i == o->hover) {
            pl_lean(l->c, x + CUT, x + w, y - 7.425f, x, x + w - CUT, y + 8.4f, plate, set ? 255 : 80);
        }
        pl_text(l->c, x + (w - words) / 2.0f, y, o->value[i], set ? 0xFFFFFFu : dim, set ? (s32)PL_SHADOW : pl_row_shadow(s, chosen), 3);
        o->value_spot[i] = box_spot(x - 1.5f, x + w + 1.5f, y - l->row / 2.0f, y + l->row / 2.0f);
        x += w + 3.0f;
    }
}

/* A part for what stands on a row of the list, or left of it. */
static int row_part(const List *l, const UiOptionsPage *m, FxPart *part, const char *name, int i, u32 key, float y0, float y1, int left)
{
    float least, most;

    pl_off_ends(&l->line, y0, y1, &least, &most);
    return pl_part(l->c, part, name, i, key, left ? 0.0f : l->x + least, y0 - 1.0f, left ? l->x + most : (float)m->in.w, y1);
}

static void draw_row(const List *l, UiOptionsPage *m, int place, float y)
{
    const int i = l->first + place;
    UiOptionRow *o = i < m->n_row ? &m->row[i] : NULL;
    const char *word = o != NULL ? o->label : i == m->n_row ? m->confirm : m->quit;
    const int chosen = i == m->cur;
    const float mid = y + l->row / 2.0f, x = l->x + pl_off(&l->line, mid) + 19.5f, end = (float)m->in.w + 150.0f;
    const float room = l->words_end - x, name = fx_text_w(l->c, word, UI_FONT_LARGE, 4), values = o != NULL ? values_w(l->c, o) : 0.0f;
    const int size = name > room - (o != NULL ? 72.0f : 0.0f) || (o != NULL && o->n == 2 && name + values + 10.5f > room) ? 3 : 4;
    UiSpot spot = pl_band_spot(&l->line, l->x, (float)m->in.w - pl_off(&l->line, y), y, y + l->row);
    FxPart part;

    spot.lean_r = 0.0f;
    if (row_part(l, m, &part, "options", place, pl_row_key(word, l->x, y, l->row, end, chosen, size, l->rgb), y, y + l->row, 0)) {
        pl_band_row(l->c, l->s, &l->line, l->x, end, y, y + l->row, chosen ? PL_CHOSEN : PL_REST, l->rgb);
        pl_text(l->c, x, mid, word, pl_row_ink(l->s, chosen), pl_row_shadow(l->s, chosen), size);
        fx_part_end(l->c, &part);
    }
    if (o == NULL) {
        *(i == m->n_row ? &m->confirm_spot : &m->quit_spot) = spot;
        return;
    }
    o->spot = spot;
    if (o->n == 1 || values > room - fx_text_w(l->c, word, UI_FONT_LARGE, size) - 7.5f) {
        draw_step(l, o, mid, chosen);
    } else {
        draw_values(l, o, mid, chosen);
    }
}

static void draw_list(const List *l, UiOptionsPage *m)
{
    const float end = (float)m->in.w + 150.0f;
    int i;

    for (i = 0; i < l->shown; i++) {
        const float y = l->top + (float)i * l->row;

        if (l->first + i < l->total) {
            draw_row(l, m, i, y);
        } else {
            FxPart part;

            if (row_part(l, m, &part, "options", i, pl_row_key("", l->x, y, l->row, end, -1, 0, 0), y, y + l->row, 0)) {
                pl_band_row(l->c, l->s, &l->line, l->x, end, y, y + l->row, PL_NONE, 0);
                fx_part_end(l->c, &part);
            }
        }
    }
    for (i = 1; i < l->shown && i <= l->total; i++) {
        if (l->first + i != m->cur && l->first + i - 1 != m->cur) {
            pl_rule(l->c, l->s, &l->line, l->x, end, l->top + (float)i * l->row);
        }
    }
    if (l->first > 0) {
        pl_arrow(l->c, (float)(m->in.w - m->in.safe_r) - 6.75f, l->top + 6.75f, -1.0f, 3.75f, l->s->accent);
    }
    if (l->first + l->shown < l->total) {
        pl_arrow(l->c, (float)(m->in.w - m->in.safe_r) - 6.75f, l->foot - 6.75f, 1.0f, 3.75f, l->s->accent);
    }
}

/* What the chosen row does, in a piece at the foot. */
static void draw_told(const List *l, const UiOptionsPage *m)
{
    const float left = (float)m->in.safe_l + 15.0f, room = l->x + pl_off(&l->line, l->foot - 37.5f) - 15.0f - left;
    char line[6][PL_LINE];
    const int n = pl_lines(l->c, m->help, room, 3, 6, line);
    const float h = 34.5f + (float)(n - 1) * TOLD_LINE - (n > 1 ? 3.0f : 0.0f);
    FxPart part;
    int i;

    if (n == 0 || !row_part(l, m, &part, "options told", 0, pl_row_key(m->help, l->x, left, h, l->foot, n, 0, 0), l->foot - h, l->foot, 1)) {
        return;
    }
    pl_slab(l->c, l->s, &l->line, l->x, l->foot - h, l->foot, 0, 0);
    for (i = 0; i < n; i++) {
        pl_text(l->c, left, l->foot - h + 11.25f + (float)i * TOLD_LINE, line[i], l->s->ink, pl_row_shadow(l->s, 0), 3);
    }
    fx_part_end(l->c, &part);
}

/* A question, or a message, at the left; its answers under it.  The list gets dark. */
static void draw_question(const List *l, UiOptionsPage *m)
{
    const float left = (float)m->in.safe_l, low = l->foot - (float)m->ask.n * l->row, room = l->x + pl_off(&l->line, low - 30.0f) - 27.0f - left;
    char line[4][PL_LINE];
    const int n = pl_lines(l->c, m->question, room, 4, 4, line);
    const float y = low - 36.0f - (float)(n - 1) * 18.75f;
    int i;

    pl_band(l->c, &l->line, l->x, (float)m->in.w + 150.0f, l->top, l->foot, 0x06080Cu, 140);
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

void pl_options(EidosUiCtx *c, int leans, UiOptionsPage *m)
{
    const List l = list_at(c, leans, m);
    float x;
    int i;

    for (i = 0; i < m->n_row; i++) {
        m->row[i].spot = m->row[i].less = m->row[i].more = k_nowhere;
        memset(m->row[i].value_spot, 0, sizeof m->row[i].value_spot);
    }
    m->confirm_spot = m->quit_spot = k_nowhere;
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    m->ask.up = m->ask.down = k_nowhere;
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
    x = fmaxf(112.5f + (float)m->in.safe_l, pl_page_head(c, &m->in, UI_ENTRY_OPTIONS, m->top.title));
    pl_bar_words(c, l.s, leans, x, (float)(m->in.w - m->in.safe_r) - 3.0f, m->tab_label, m->n_tab, m->tab, l.rgb, m->tab_spot);
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->ask.panel = m->panel;
    pl_hints(c, &m->in, &m->hints, 0);
}
