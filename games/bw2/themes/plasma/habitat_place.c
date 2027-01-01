/*
 * games/bw2/themes/plasma/habitat_place.c -- one place of the Habitat List:
 * its neighbours, the ways to meet Pokemon there and who is met that way.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "habitat_parts.h"

/* Horos */
#define NEIGHBOUR_H 31.5f
#define NAME_H 36.0f
#define WAY_H 27.0f
#define WORDS_X 19.5f
/* Helix */
#define LIST_X 225.0f           /* the line beside the places              */
#define PLACE_H 45.0f
#define LANES 10                /* more than these stand in cells          */
#define COLS 6
#define NOTE_LEAST 43.5f

/* What stands under the page: what the game has to say (its lines are made for the DS), or how many are known. */
static const char *words(const UiHabitatPage *m, char *t, size_t n)
{
    char *at;

    if (m->news[0] == '\0' && m->whole[0] == '\0') {
        snprintf(t, n, "%s %d     %s %d", m->seen_label, m->seen, m->owned_label, m->owned);
        return t;
    }
    snprintf(t, n, "%s", m->news[0] != '\0' ? m->news : m->whole);
    for (at = strchr(t, '\n'); at != NULL; at = strchr(at, '\n')) {
        *at = ' ';
    }
    return t;
}

static u32 place_key(const UiHabitatPage *m)
{
    const int v[7] = { m->cur_tab, m->n_mon, m->cur_mon, m->in.w, m->in.h, m->in.safe_r, m->whole[0] != '\0' };
    u32 key = fx_key(0, v, sizeof v);
    int i;

    for (i = 0; i < m->n_mon; i++) {
        const int own[4] = { m->mon[i].species, m->mon[i].form, m->mon[i].gender, m->mon[i].caught };

        key = fx_key(fx_key(key, own, sizeof own), &m->mon[i].icon, sizeof m->mon[i].icon);
    }
    for (i = 0; i < UI_HAB_WAYS; i++) {
        key = fx_key_text(fx_key(key, &m->tab[i].off, sizeof m->tab[i].off), m->tab[i].label);
    }
    return fx_key_text(fx_key_text(fx_key_text(fx_key_text(key, m->nobody), m->place), m->before), m->after);
}

/* An icon that fills a place w x h, and a Ball when it is caught. */
static void cell_icon(const HbPage *p, const UiHabitatMon *q, float x, float y, float w, float h, int dark)
{
    const int thirds = w >= 52.0f && h >= 48.0f ? 5 : w >= 41.0f && h >= 37.0f ? 4 : 3;

    if (q->icon != NULL) {
        const float d = fx_dot(p->c, thirds) / 2.0f;

        fx_image(p->c, x - (float)q->icon->w * d, y - (float)q->icon->h * d - 2.0f, q->icon, thirds, 255, PL_INK, dark ? 150 : 0);
    }
    if (q->caught) {
        hb_ball(p->c, x + fminf(w / 2.0f - 7.5f, 18.0f), y + fminf(h / 2.0f - 9.0f, 15.0f));
    }
}

/* ---- Horos ---- */

/* The place's own piece, and in it the Pokemon of the open way. */
typedef struct Open {
    float y0, y1;
    float mons, low;            /* the Pokemon's rows, from and to         */
    float x, w, h;              /* the first column, a cell                */
    float way[UI_HAB_WAYS];     /* the ways' rows; < 0: there is none      */
    int cols;
} Open;

static Open open_at(const HbPage *p)
{
    const UiHabitatPage *m = p->m;
    Open o;
    float y, up, down;
    int i, rows;

    o.y0 = PL_TOP + (m->before[0] != '\0' ? NEIGHBOUR_H : 0.0f);
    o.y1 = p->foot - (m->after[0] != '\0' ? NEIGHBOUR_H : 0.0f);
    y = o.y0 + NAME_H;
    down = 0.0f;
    for (i = 0; i < UI_HAB_WAYS; i++) {
        o.way[i] = -1.0f;
        down += i > m->cur_tab && !m->tab[i].off ? WAY_H : 0.0f;
    }
    o.mons = y;
    o.low = o.y1 - 6.0f - down;
    for (i = 0; i < UI_HAB_WAYS; i++) {
        if (m->tab[i].off) {
            continue;
        }
        o.way[i] = y;
        y += WAY_H;
        if (i == m->cur_tab) {
            o.mons = y;
            y = o.low;
        }
    }
    o.cols = m->n_mon <= 10 ? 5 : m->n_mon <= 24 ? COLS : 8;
    rows = (m->n_mon + o.cols - 1) / o.cols;
    pl_off_ends(&p->line, o.mons, o.low, &up, &down);
    o.x = p->x + 15.0f;
    o.w = (p->w - (float)m->in.safe_r - 9.0f - down - o.x) / (float)o.cols;
    o.h = rows > 0 ? fminf((o.low - o.mons) / (float)rows, 72.0f) : 0.0f;
    return o;
}

static void draw_neighbour(const HbPage *p, const char *name, float y0, float y1, UiSpot *spot)
{
    const float mid = (y0 + y1) / 2.0f, x = p->x + WORDS_X + pl_off(&p->line, mid);

    if (spot != NULL) {
        *spot = name[0] != '\0' ? hb_spot(p, p->x, y0, y1) : *spot;
        return;
    }
    if (name[0] != '\0') {
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, y0, y1, PL_REST, 0);
        pl_text(p->c, x, mid, name, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, name, p->w - 24.0f - x, 4));
        pl_arrow(p->c, p->w - (float)p->m->in.safe_r - 13.5f, mid, y0 < p->line.mid ? -1.0f : 1.0f, 3.75f, p->s->ink);
    }
}

static void draw_way(const HbPage *p, const Open *o, int i)
{
    const UiHabitatPage *m = p->m;
    const int on = i == m->cur_tab;
    const float y0 = o->way[i], mid = y0 + WAY_H / 2.0f, x = p->x + WORDS_X + pl_off(&p->line, mid);
    const u32 dim = pl_mix(p->s->on_ink, p->s->on_low, 0.35f);

    if (on) {
        pl_band(p->c, &p->line, p->x + 9.0f, p->end, y0 + 1.5f, y0 + WAY_H - 1.5f, p->s->light ? 0x3A4048u : 0xD4D8DEu, 255);
    }
    hb_pennant(p->c, 0, x + 4.5f, mid, i, 15.0f, 12.0f);
    pl_text(p->c, x + 18.0f, mid, m->tab[i].label, on ? p->s->on_ink : dim, pl_row_shadow(p->s, 1), on ? 4 : 3);
    if (on && m->whole[0] != '\0') {
        hb_ball(p->c, p->w - (float)m->in.safe_r - 24.0f, mid);
    }
}

static void draw_open(const HbPage *p, const Open *o)
{
    const UiHabitatPage *m = p->m;
    const float mid = o->y0 + NAME_H / 2.0f + 1.5f, x = p->x + WORDS_X + pl_off(&p->line, mid);
    int i;

    draw_neighbour(p, m->before, PL_TOP, o->y0, NULL);
    draw_neighbour(p, m->after, o->y1, p->foot, NULL);
    pl_band_row(p->c, p->s, &p->line, p->x, p->end, o->y0, o->y1, PL_CHOSEN, HB_RED);
    for (i = 0; i < UI_HAB_WAYS; i++) {
        if (o->way[i] >= 0.0f) {
            draw_way(p, o, i);
        }
    }
    pl_text(p->c, x, mid, m->place, p->s->on_ink, pl_row_shadow(p->s, 1), pl_text_fit(p->c, m->place, p->w - 15.0f - x, 6));
    for (i = 0; i < m->n_mon; i++) {
        const float y = o->mons + ((float)(i / o->cols) + 0.5f) * o->h, at = o->x + ((float)(i % o->cols) + 0.5f) * o->w + pl_off(&p->line, y);

        cell_icon(p, &m->mon[i], at, y, o->w, o->h, 0);
    }
    if (m->nobody[0] != '\0') {
        const float y = (o->mons + o->low) / 2.0f, from = p->x + WORDS_X + pl_off(&p->line, y);

        pl_text(p->c, from, y, m->nobody, p->s->on_ink, pl_row_shadow(p->s, 1), pl_text_fit(p->c, m->nobody, p->w - 12.0f - from, 4));
    }
    pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, o->y0 + 0.75f, o->y1 - 0.75f, 2.775f, HB_RED);
    if (m->cur_mon >= 0 && m->cur_mon < m->n_mon) {
        const float y = o->mons + (float)(m->cur_mon / o->cols) * o->h, l = o->x + (float)(m->cur_mon % o->cols) * o->w;

        pl_band_frame(p->c, &p->line, l, l + o->w, y, y + o->h, 2.775f, HB_RED);
    }
}

void hb_place_open(const HbPage *p)
{
    UiHabitatPage *m = p->m;
    const Open o = open_at(p);
    const float left = (float)m->in.safe_l;
    float least, most;
    char t[256];
    const PlNote note = pl_note(p->c, &p->line, left, p->x, words(m, t, sizeof t), p->foot, 4);
    FxPart part;
    int i;

    m->mon_cols = o.cols;
    hb_map(p, p->x, PL_TOP, p->foot - note.h, left + 135.0f);
    pl_note_draw(p->c, p->s, &p->line, left, p->x, &note, p->foot);
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (pl_part(p->c, &part, "habitat open", 0, place_key(m), p->x + least, PL_TOP, p->w, p->foot)) {
        draw_open(p, &o);
        fx_part_end(p->c, &part);
    }
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
    draw_neighbour(p, m->before, PL_TOP, o.y0, &m->up);
    draw_neighbour(p, m->after, o.y1, p->foot, &m->down);
    for (i = 0; i < UI_HAB_WAYS; i++) {
        if (o.way[i] >= 0.0f) {
            m->tab[i].spot = hb_spot(p, p->x, o.way[i], o.way[i] + WAY_H);
        }
    }
    for (i = 0; i < m->n_mon; i++) {
        const float y = o.mons + (float)(i / o.cols) * o.h, l = o.x + (float)(i % o.cols) * o.w;

        m->mon[i].spot = pl_band_spot(&p->line, l, l + o.w, y, y + o.h);
    }
}

/* ---- Helix ---- */

/* The places at the left: the one before, this one, the next. */
static void draw_list(const HbPage *p)
{
    UiHabitatPage *m = p->m;
    const char *const name[3] = { m->before, m->place, m->after };
    UiSpot *const spot[3] = { &m->up, NULL, &m->down };
    const float left = (float)m->in.safe_l;
    int i;

    for (i = 0; i < 3; i++) {
        const float y = PL_TOP + (float)i * PLACE_H, mid = y + PLACE_H / 2.0f, x = left + 13.5f, edge = p->x + pl_off(&p->line, y + PLACE_H);
        const int on = i == 1;

        pl_slab(p->c, p->s, &p->line, p->x, y, y + PLACE_H, on, HB_RED);
        pl_text(p->c, x, mid, name[i], pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, name[i], edge - x - (on ? 12.0f : 27.0f), on ? 5 : 4));
        if (!on && name[i][0] != '\0') {
            pl_arrow(p->c, edge - 9.0f, mid, i == 0 ? -1.0f : 1.0f, 3.75f, p->s->ink);
            *spot[i] = pl_band_spot(&p->line, -p->line.mid * 0.30f, p->x, y, y + PLACE_H);
            spot[i]->r.w += spot[i]->r.x;
            spot[i]->r.x = 0;
            spot[i]->lean_l = 0.0f;
        }
    }
}

static UiPageMon front_of(const UiHabitatMon *q)
{
    UiPageMon m;

    memset(&m, 0, sizeof m);
    m.name = "";
    m.species = q->species;
    m.form = q->form;
    m.gender = q->gender;
    m.status = UI_NO_VALUE;
    m.icon = q->icon;
    return m;
}

static void draw_lane(const HbPage *p, int i, float l, float r, float low, int last)
{
    const UiHabitatMon *q = &p->m->mon[i];
    const UiPageMon mon = front_of(q);
    const PlType *const t = pl_mon_type(&mon);
    const float feet = low - 11.25f, room = low - PL_TOP - 60.0f, far_r = last ? p->end : r, z = low - 54.0f;
    float h, w = pl_mon_width(p->c, &mon, room, &h), x;

    pl_band(p->c, &p->line, l, far_r, PL_TOP, low, t->field, 255);
    pl_band(p->c, &p->line, l, l + (r - l) * 0.34f, PL_TOP, low, t->stripe, 255);
    pl_band_dots(p->c, &p->line, l, far_r, PL_TOP, low, t->foot, 61, 7.5f, 1.65f);
    pl_band(p->c, &p->line, l, far_r, z, low, t->foot, 255);
    pl_band(p->c, &p->line, l, far_r, z - 1.5f, z, t->stripe, 255);
    if (last) {                             /* the page ends upright: more of it is seen at its foot */
        r = fminf(r + 60.0f, p->w - pl_off(&p->line, feet - 30.0f));
    }
    x = (l + r) / 2.0f + pl_off(&p->line, feet - h * 0.5f) + (w > r - l - 6.0f ? pl_mon_shift(p->c, &mon, room, r - l - 6.0f) : 0.0f);
    fx_clip_left(p->c, l + pl_off(&p->line, 0.0f), 0.0f, 0.30f, 0.0f);
    fx_clip_right(p->c, (last ? p->end : r) + pl_off(&p->line, 0.0f), 0.0f, 0.30f, 0.0f);
    pl_mon_shadow(p->c, &mon, x, feet, room);
    pl_mon(p->c, &mon, x, feet, room, 0);
    fx_clip_open(p->c);
}

static void draw_lanes(const HbPage *p, float low, float w)
{
    const UiHabitatPage *m = p->m;
    int i;

    for (i = 0; i < m->n_mon; i++) {
        const float l = p->x + (float)i * w;

        draw_lane(p, i, l, l + w, low, i + 1 == m->n_mon);
    }
    for (i = 1; i < m->n_mon; i++) {
        const float x = p->x + (float)i * w;

        pl_band(p->c, &p->line, x - 3.3f, x + 3.3f, PL_TOP, low, PL_INK, 255);
        pl_band(p->c, &p->line, x - 2.175f, x + 2.175f, PL_TOP, low, p->s->edge, 255);
    }
    for (i = 0; i < m->n_mon; i++) {
        if (m->mon[i].caught) {
            hb_ball(p->c, p->x + ((float)i + 0.5f) * w + pl_off(&p->line, PL_TOP + 15.0f), PL_TOP + 15.0f);
        }
    }
    if (m->cur_mon >= 0 && m->cur_mon < m->n_mon) {
        const float x = p->x + (float)m->cur_mon * w;

        pl_band_frame(p->c, &p->line, x + 1.5f, m->cur_mon + 1 == m->n_mon ? p->end : x + w - 1.5f, PL_TOP + 1.5f, low - 1.5f, 4.2f, HB_RED);
    }
}

/* Many: icons in leaning cells. */
static void draw_cells(const HbPage *p, float low, float w, float h, int rows)
{
    const UiHabitatPage *m = p->m;
    int i;

    for (i = 0; i < rows * COLS; i++) {
        const float l = p->x + (float)(i % COLS) * w, y = PL_TOP + (float)(i / COLS) * h, mid = y + h / 2.0f;
        const float r = i % COLS == COLS - 1 ? p->end : l + w;
        const int on = i == m->cur_mon;

        pl_band_row(p->c, p->s, &p->line, l, r, y, y + h, i >= m->n_mon ? PL_NONE : on ? PL_CHOSEN : PL_REST, HB_RED);
        if (i < m->n_mon) {
            cell_icon(p, &m->mon[i], l + w / 2.0f + pl_off(&p->line, mid), mid, w, h, 0);
        }
    }
    for (i = 1; i < rows; i++) {
        pl_rule(p->c, p->s, &p->line, p->x, p->end, PL_TOP + (float)i * h);
    }
    for (i = 1; i < COLS; i++) {
        const float x = p->x + (float)i * w;

        pl_band(p->c, &p->line, x - 0.675f, x + 0.675f, PL_TOP, low, p->s->dim, 255);
    }
    if (m->cur_mon >= 0 && m->cur_mon < m->n_mon) {
        const float l = p->x + (float)(m->cur_mon % COLS) * w, y = PL_TOP + (float)(m->cur_mon / COLS) * h;

        pl_band_frame(p->c, &p->line, l + 1.5f, m->cur_mon % COLS == COLS - 1 ? p->end : l + w - 1.5f, y + 0.75f, y + h - 0.75f, 2.775f, HB_RED);
    }
}

/* What is known, right of the line under the lanes: returns the row it begins on. */
static float draw_words(const HbPage *p)
{
    const UiHabitatPage *m = p->m;
    const float from = p->x + 18.0f, right = p->w - (float)m->in.safe_r - 45.0f;
    char t[256], line[4][PL_LINE];
    const char *const say = words(m, t, sizeof t);
    const int large = pl_lines(p->c, say, right - from, 4, 4, line) <= 3, thirds = large ? 4 : 3;
    const int n = pl_lines(p->c, say, right - from, thirds, 4, line);
    const float step = large ? 19.5f : 15.0f, h = fmaxf(NOTE_LEAST, (float)n * step + 13.5f), y0 = p->foot - h;
    const float at[2] = { y0, right };
    float y = y0 + (h - (float)(n - 1) * step) / 2.0f;
    u32 key = fx_key(0, at, sizeof at);
    FxPart part;
    int i;

    for (i = 0; i < n; i++) {
        key = fx_key_text(key, line[i]);
    }
    if (pl_part(p->c, &part, "habitat words", m->whole[0] != '\0', key, p->x + pl_off(&p->line, p->foot), y0 - 2.0f, p->w, p->foot)) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, y0, p->foot, PL_REST, 0);
        pl_band(p->c, &p->line, p->x, p->end, y0 - 1.05f, y0 + 1.05f, p->s->edge, 255);
        for (i = 0; i < n; i++, y += step) {
            pl_text(p->c, from + pl_off(&p->line, y), y, line[i], p->s->ink, pl_row_shadow(p->s, 0), thirds);
        }
        if (m->whole[0] != '\0') {
            hb_ball(p->c, p->w - (float)m->in.safe_r - 21.0f, y0 + h / 2.0f);
        }
        fx_part_end(p->c, &part);
    }
    return y0;
}

void hb_place_lanes(const HbPage *whole)
{
    HbPage page = *whole;
    const HbPage *const p = &page;
    UiHabitatPage *m = page.m;
    const int cells = m->n_mon > LANES, rows = (m->n_mon + COLS - 1) / COLS;
    float least, most, low, w, h;
    FxPart part;
    int i;

    page.x = LIST_X - 0.5f * fmaxf(0.0f, 640.0f - page.w) + (float)m->in.safe_l;
    hb_map(p, p->x, PL_TOP + 3.0f * PLACE_H, p->foot, (float)m->in.safe_l + 82.5f);
    draw_list(p);
    low = draw_words(p);
    w = (p->w - p->x - (cells ? 46.5f : 0.0f)) / (float)(cells ? COLS : m->n_mon > 0 ? m->n_mon : 1);
    h = cells ? (low - PL_TOP) / (float)rows : 0.0f;
    m->mon_cols = cells ? COLS : LANES;
    pl_off_ends(&p->line, PL_TOP, low, &least, &most);
    if (pl_part(p->c, &part, "habitat lanes", cells, fx_key(place_key(m), &low, sizeof low), p->x + least, PL_TOP, p->w, low)) {
        if (m->n_mon == 0) {
            const float y = (PL_TOP + low) / 2.0f, x = p->x + 25.5f + pl_off(&p->line, y);

            pl_band_row(p->c, p->s, &p->line, p->x, p->end, PL_TOP, low, PL_NONE, 0);
            pl_text(p->c, x, y, m->nobody, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, m->nobody, p->w - 12.0f - x, 5));
        } else if (cells) {
            draw_cells(p, low, w, h, rows);
        } else {
            draw_lanes(p, low, w);
        }
        fx_part_end(p->c, &part);
    }
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
    for (i = 0; i < m->n_mon; i++) {
        const float l = p->x + (float)(cells ? i % COLS : i) * w, y = PL_TOP + (cells ? (float)(i / COLS) * h : 0.0f), y1 = cells ? y + h : low;
        const int last = cells ? i % COLS == COLS - 1 : i + 1 == m->n_mon;

        m->mon[i].spot = pl_band_spot(&p->line, l, last ? p->w + 60.0f : l + w, y, y1);
    }
}
