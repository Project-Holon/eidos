/*
 * games/bw2/themes/plasma/habitat.c -- the Habitat List.  All places: the
 * region's map with the chosen one ringed, and the list.  One place: Horos
 * opens it at the line's point with its habitats under each other, Helix
 * keeps the map in a corner and gives every Pokemon a lane.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "habitat_parts.h"

#define LINE_X 300.75f
#define ROWS 7
#define OPEN_H 69.0f            /* the chosen row in Horos                 */
#define REST_LEAST 40.0f
#define FAR 150.0f
#define BALL 4                  /* the item whose picture is the Poke Ball */
#define SEASON_W 78.0f

static const u32 k_way[UI_HAB_WAYS] = { 0x58B030u, 0x38B4E0u, 0x2460C8u };
static const UiSpot k_nowhere;

/* ---- marks ---- */

static void ring(EidosUiCtx *c, float x, float y, float r, float w, u32 rgb)
{
    int i;

    for (i = 0; i < 32; i++) {
        const float a = (float)i * 0.19635f, b = (float)(i + 1) * 0.19635f + 0.004f;
        const FxPoint p[4] = { { x + cosf(a) * r, y + sinf(a) * r },
                               { x + cosf(b) * r, y + sinf(b) * r },
                               { x + cosf(b) * (r - w), y + sinf(b) * (r - w) },
                               { x + cosf(a) * (r - w), y + sinf(a) * (r - w) } };

        pl_fill(c, p, 4, rgb, 255);
    }
}

void hb_ball(EidosUiCtx *c, float x, float y)
{
    pl_goods_icon(c, ui_item_icon(BALL), x, y, 2);
}

void hb_pennant(EidosUiCtx *c, int leans, float x, float y, int way, float w, float h)
{
    const u32 rgb = k_way[way], light = pl_mix(rgb, 0xFFFFFFu, 0.25f);
    const float a = x - w / 2.0f, b = x + w / 2.0f, u = y - h / 2.0f, d = y + h / 2.0f;

    if (leans) {
        const float e = h * 0.15f;
        const FxPoint p[4] = { { a + e, u }, { b + e, u }, { b - e, d }, { a - e, d } };

        pl_lean(c, a + e - 1.2f, b + e + 1.35f, u - 1.2f, a - e - 1.35f, b - e + 1.2f, d + 1.2f, PL_INK, 255);
        pl_shade(c, p, 4, light, rgb);
    } else {
        const float t = 5.25f;
        const FxPoint edge[6] = { { a - 1.5f, y },           { a + t - 0.75f, u - 1.275f }, { b - t + 0.75f, u - 1.275f },
                                  { b + 1.5f, y },           { b - t + 0.75f, d + 1.275f }, { a + t - 0.75f, d + 1.275f } };
        const FxPoint p[6] = { { a, y }, { a + t, u }, { b - t, u }, { b, y }, { b - t, d }, { a + t, d } };

        pl_fill(c, edge, 6, PL_INK, 255);
        pl_shade(c, p, 6, light, rgb);
    }
}

/* With how far it is known. */
static void known(EidosUiCtx *c, int leans, float x, float y, int way, int far, float h)
{
    if (far == UI_HAB_NONE) {
        return;
    }
    hb_pennant(c, leans, x, y, way, 25.5f, h);
    if (far == UI_HAB_ALL_SEEN) {
        pl_tick(c, x - 0.75f + 0.9f, y + 0.9f, PL_INK);
        pl_tick(c, x - 0.75f, y, PL_PAPER);
    } else if (far == UI_HAB_ALL_CAUGHT) {
        hb_ball(c, x, y);
    }
}

/* ---- the map ---- */

void hb_map(const HbPage *p, float x, float y0, float y1, float at)
{
    const UiHabitatPage *m = p->m;
    const UiImage *const im = m->map;
    const float place[6] = { (float)m->map_x, (float)m->map_y, x, y0, y1, p->line.mid };
    float least, most, k, ox = 0.0f, oy = y0, dot;
    int thirds = 7;
    FxPart part;

    pl_off_ends(&p->line, y0, y1, &least, &most);
    if (!pl_part(p->c, &part, "habitat map", m->on_map, fx_key(fx_key(0, place, sizeof place), &im, sizeof im), 0.0f, y0, x + most, y1)) {
        return;
    }
    pl_box(p->c, 0.0f, y0, x + most, y1, p->s->ground, 255);
    if (im != NULL) {
        while (thirds < 15 && ((float)im->h * fx_dot(p->c, thirds) < y1 - y0 || (float)im->w * fx_dot(p->c, thirds) < x + most)) {
            thirds++;
        }
        k = fx_dot(p->c, thirds);
        dot = 1.0f / (float)fx_sub(p->c);
        if (m->on_map) {                    /* its place in the middle, as far as the map reaches */
            ox = floorf((at - ((float)m->map_x + 0.5f) * k) / dot) * dot;
            oy = floorf(((y0 + y1) / 2.0f - ((float)m->map_y + 0.5f) * k) / dot) * dot;
            ox = fminf(0.0f, fmaxf(ox, x + most - (float)im->w * k));
            oy = fminf(y0, fmaxf(oy, y1 - (float)im->h * k));
        }
        fx_image(p->c, ox, oy, im, thirds, 255, 0, 0);
        if (m->on_map) {
            const float rx = ox + ((float)m->map_x + 0.5f) * k, ry = oy + ((float)m->map_y + 0.5f) * k;

            ring(p->c, rx, ry, 15.6f, 5.7f, PL_INK);
            ring(p->c, rx, ry, 14.25f, 3.0f, p->s->accent);
            ring(p->c, rx, ry, 14.1f, 1.05f, PL_PAPER);
        }
    }
    fx_part_end(p->c, &part);
}

/* ---- all places ---- */

typedef struct Rows {
    float open, rest, over;     /* how high; how far the list is dragged   */
    int n, at;                  /* how many are seen; the open one, or -1  */
} Rows;

static Rows rows_of(const HbPage *p)
{
    const UiHabitatPage *m = p->m;
    const float h = p->foot - PL_TOP;
    Rows r;

    r.open = p->line.leans ? 0.0f : OPEN_H;
    r.n = p->line.leans ? (int)(h / REST_LEAST) : 1 + (int)((h - r.open) / REST_LEAST);
    r.n = r.n > UI_HAB_ROWS - 1 ? UI_HAB_ROWS - 1 : r.n;
    r.at = m->slide == 0 && m->cur < r.n ? m->cur : -1;
    if (p->line.leans || r.at < 0) {
        r.rest = r.open = h / (float)r.n;
    } else {
        r.rest = (h - r.open) / (float)(r.n - 1);
    }
    r.over = (float)m->slide * r.rest / 256.0f;
    return r;
}

static void row_at(const Rows *r, int i, float *y, float *h)
{
    *h = i == r->at ? r->open : r->rest;
    *y = PL_TOP + (float)i * r->rest + (r->at >= 0 && i > r->at ? r->open - r->rest : 0.0f) - r->over;
}

static void draw_place(const HbPage *p, const Rows *r, int i, float y, float h)
{
    const UiHabitatRow *q = &p->m->row[i];
    const int on = i == r->at, large = on && !p->line.leans;
    const float mid = y + h / 2.0f, x = p->x + 19.5f + pl_off(&p->line, mid);
    const float first = p->w - (p->line.leans ? 129.0f - pl_off(&p->line, mid) : 84.0f) - (float)p->m->in.safe_r;
    int k;

    pl_text(p->c, x, mid, q->name, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, q->name, first - 18.0f - x, large ? 6 : 4));
    for (k = 0; k < UI_HAB_WAYS; k++) {
        known(p->c, p->line.leans, first + (float)k * 31.5f, mid, k, q->way[k], large ? 21.0f : 18.0f);
    }
}

static u32 places_key(const UiHabitatPage *m)
{
    const int v[8] = { m->n, m->first, m->n_row, m->cur, m->slide, m->in.w, m->in.h, m->in.safe_r };
    u32 key = fx_key(0, v, sizeof v);
    int i;

    for (i = 0; i < m->n_row; i++) {
        key = fx_key_text(fx_key(key, m->row[i].way, sizeof m->row[i].way), m->row[i].name);
    }
    return key;
}

static void draw_places(const HbPage *p)
{
    UiHabitatPage *m = p->m;
    const Rows r = rows_of(p);
    float least, most, y, h;
    FxPart part;
    int i;

    m->seen_rows = r.n;
    m->list = pl_band_spot(&p->line, p->x, p->w, PL_TOP, p->foot);
    m->list.r.h = (int)(p->foot - PL_TOP);
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    for (i = 0; i < m->n_row; i++) {
        row_at(&r, i, &y, &h);
        m->row[i].spot = hb_spot(p, p->x, fmaxf(y, PL_TOP), fminf(y + h, p->foot));
    }
    if (!pl_part(p->c, &part, "habitat places", p->line.leans, places_key(m), p->x + least, PL_TOP, p->w, p->foot)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, p->x, p->end, PL_TOP, p->foot, PL_NONE, 0);
    for (i = 0; i < m->n_row; i++) {
        row_at(&r, i, &y, &h);
        if (i + 1 == r.n && r.over == 0.0f) {
            h = p->foot - y;
        }
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, y, y + h, i == r.at ? PL_CHOSEN : PL_REST, HB_RED);
        if (i > 0 && (r.at < 0 || (i != r.at && i - 1 != r.at))) {
            pl_rule(p->c, p->s, &p->line, p->x, p->end, y);
        }
        draw_place(p, &r, i, y, h);
    }
    if (r.at >= 0) {
        row_at(&r, r.at, &y, &h);
        pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, y + 0.75f, y + h - 0.75f, 2.775f, HB_RED);
    }
    if (m->first > 0) {
        pl_arrow(p->c, p->w - 7.5f, PL_TOP + 10.5f, -1.0f, 3.75f, p->s->ink);
    }
    if (m->first + r.n < m->n) {
        pl_arrow(p->c, p->w - 7.5f, p->foot - 10.5f, 1.0f, 3.75f, p->s->ink);
    }
    fx_part_end(p->c, &part);
}

/* ---- the bar ---- */

static void side_arrow(const HbPage *p, float x, float way)
{
    const float y = 11.625f;

    pl_fill(p->c, way < 0.0f ? (const FxPoint[3]){ { x - 3.75f, y }, { x + 2.25f, y - 4.5f }, { x + 2.25f, y + 4.5f } }
                             : (const FxPoint[3]){ { x + 3.75f, y }, { x - 2.25f, y + 4.5f }, { x - 2.25f, y - 4.5f } }, 3, p->s->ink, 255);
}

/* The season at the bar's right end; in one place it can be another.  Returns where the bar's words have to end. */
static float draw_season(const HbPage *p)
{
    UiHabitatPage *m = p->m;
    const float right = p->w - (float)m->in.safe_r - 6.0f, w = fx_text_w(p->c, m->season, UI_FONT_LARGE, 3), all = fmaxf(SEASON_W, w + 30.0f);

    if (m->season[0] == '\0') {
        return right;
    }
    if (m->step != UI_HAB_PLACE) {
        pl_text_right(p->c, right - 4.5f, 11.625f, m->season, p->s->ink, pl_row_shadow(p->s, 0), 3);
        return right - w - 12.0f;
    }
    pl_text(p->c, right - (all + w) / 2.0f, 11.625f, m->season, p->s->ink, pl_row_shadow(p->s, 0), 3);
    side_arrow(p, right - all + 6.0f, -1.0f);
    side_arrow(p, right - 6.0f, 1.0f);
    m->season_less.r = (EidosUiRect){ (int)(right - all) - 3, 0, (int)(all / 2.0f), 23 };
    m->season_more.r = (EidosUiRect){ m->season_less.r.x + m->season_less.r.w, 0, (int)p->w - m->season_less.r.x - m->season_less.r.w, 23 };
    return right - all - 9.0f;
}

static void draw_bar(const HbPage *p)
{
    UiHabitatPage *m = p->m;
    const char *word[UI_HAB_WAYS];
    char name[UI_HAB_WAYS][40];
    UiSpot spot[UI_HAB_WAYS];
    int from[UI_HAB_WAYS], i, n = 0, cur = 0;
    float head, end;

    pl_top_bar(p->c, p->s, &m->in);
    head = pl_page_head(p->c, &m->in, UI_ENTRY_DEX, m->top.title);
    if (m->step == UI_HAB_OPENING) {
        return;
    }
    end = draw_season(p);
    if (m->step != UI_HAB_PLACE || !p->line.leans) {
        return;
    }
    for (i = 0; i < UI_HAB_WAYS; i++) {
        if (!m->tab[i].off) {
            cur = i == m->cur_tab ? n : cur;
            pl_upper(name[n], sizeof name[n], m->tab[i].label);
            word[n] = name[n];
            from[n++] = i;
        }
    }
    pl_bar_words(p->c, p->s, 1, fmaxf(247.5f, head + 9.0f), end, word, n, cur, k_way[m->cur_tab], spot);
    for (i = 0; i < n; i++) {
        m->tab[from[i]].spot = spot[i];
    }
}

/* ---- the page ---- */

UiSpot hb_spot(const HbPage *p, float x, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, x, p->w + (p->line.leans ? 60.0f : -pl_off(&p->line, y0)), y0, y1);

    if (!p->line.leans) {
        s.lean_r = 0.0f;
    }
    return s;
}

static HbPage page_at(EidosUiCtx *c, int leans, UiHabitatPage *m)
{
    HbPage p;
    float y, h;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.end = p.w + FAR;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.line = pl_line(leans, leans ? p.foot / 2.0f : (PL_TOP + p.foot) / 2.0f);
    p.x = LINE_X - fmaxf(0.0f, 640.0f - p.w);
    if (!leans && m->step == UI_HAB_PLACES && m->cur >= 0 && m->slide == 0) {
        const Rows r = rows_of(&p);

        if (r.at >= 0) {
            row_at(&r, r.at, &y, &h);
            p.line = pl_line(0, y + h / 2.0f);
        }
    }
    return p;
}

static void clear_spots(UiHabitatPage *m)
{
    int i;

    m->list = m->up = m->down = m->season_less = m->season_more = k_nowhere;
    for (i = 0; i < UI_HAB_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_HAB_MONS; i++) {
        m->mon[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_HAB_WAYS; i++) {
        m->tab[i].spot = k_nowhere;
    }
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
}

void pl_habitat(EidosUiCtx *c, int leans, UiHabitatPage *m)
{
    const HbPage p = page_at(c, leans, m);

    clear_spots(m);
    if (m->step == UI_HAB_PLACES) {
        hb_map(&p, p.x, PL_TOP, p.foot, (float)m->in.safe_l + 135.0f);
        draw_places(&p);
        pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    } else if (m->step == UI_HAB_PLACE && leans) {
        hb_place_lanes(&p);
    } else if (m->step == UI_HAB_PLACE) {
        hb_place_open(&p);
    } else {
        pl_field(c, &m->in, pl_type_colours(10), p.foot - 75.0f, p.w);
    }
    draw_bar(&p);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
