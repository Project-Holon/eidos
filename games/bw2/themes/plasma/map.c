/*
 * games/bw2/themes/plasma/map.c -- the Town Map and Fly.  The map fills the
 * page and moves under the ring.  Horos' point stands at the ring's height
 * and a line goes from its tip to it, so the page bends where the cursor is;
 * in Helix a copy of the leaning line goes through the ring, the place's
 * words stand at the left and what is there in six lanes at the foot.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "plasma.h"

#include "map_ends.inc"

#define MAP_W 256
_Static_assert(WEST == PL_MAP_WEST, "the map's ends");
#define WIDE (WEST + EAST_FROM + EAST)
#define FACTS UI_TOWNMAP_FACTS
#define FAR 150.0f
/* Horos: the pieces beside the map */
#define HO_WORDS 232.5f         /* from the page's right end to the line   */
#define NAME_H 42.75f
#define TEXT_H 78.0f
/* Helix: its words at the left, the lanes at the foot */
#define HE_X 177.0f
#define HE_NAME_H 46.5f
#define LANES_H 46.5f
#define RING 14.25f
#define RING_ZOOMED 24.0f

typedef struct MapPage {
    EidosUiCtx *c;
    const PlSet *s;
    UiTownMapPage *m;
    PlLine line;
    float x;                    /* the line                                */
    float w, foot, low;         /* the page's right end and foot; the map's lower end */
    int dots;                   /* dots a view pixel takes                 */
    float k;                    /* dots a map pixel takes                  */
    int ox, oy;                 /* where the map's corner stands           */
    int ringed;                 /* there is a ring, */
    float rx, ry, r;            /* and where                               */
    u32 rgb;
} MapPage;

/* The map pixel under the ring, and where that stood: what stays while the stylus is used. */
static struct { float x, y, px, py; int kept; } g_last;

/* The game's map ends at the picture's ends; this one goes on, put together from its own dots.  A picture of another
 * size stays as it is. */
const UiImage *pl_wide_map(const UiImage *map, int again)
{
    static u8 *dots;            /* on the heap: the 32-bit program has little room (cmake/check_image.cmake) */
    static UiImage wide;
    static const u8 *made_of;
    const u8 (*west)[3] = k_west, (*east)[3] = k_east;
    int x, y;

    if (map == NULL || map->rgba == NULL || map->w != MAP_W || map->h != UI_TOWNMAP_H) {
        return map;
    }
    if (dots == NULL && (dots = (u8 *)malloc(WIDE * UI_TOWNMAP_H * 4)) == NULL) {
        return map;
    }
    if (again || made_of != map->rgba) {
        for (y = 0; y < UI_TOWNMAP_H; y++) {
            u8 *row = dots + y * WIDE * 4;

            for (x = 0; x < WEST; x += (*west++)[2]) {
                memcpy(row + x * 4, map->rgba + ((*west)[1] * MAP_W + (*west)[0]) * 4, (size_t)(*west)[2] * 4u);
            }
            memcpy(row + WEST * 4, map->rgba + y * MAP_W * 4, EAST_FROM * 4);
            for (x = WEST + EAST_FROM; x < WIDE; x += (*east++)[2]) {
                memcpy(row + x * 4, map->rgba + ((*east)[1] * MAP_W + (*east)[0]) * 4, (size_t)(*east)[2] * 4u);
            }
        }
        made_of = map->rgba;
        wide.w = WIDE;
        wide.h = UI_TOWNMAP_H;
        wide.rgba = dots;
    }
    return &wide;
}

static float between(float v, float lo, float hi)
{
    return v > hi ? hi : v < lo ? lo : v;
}

/* The line on the page, Horos' point at the ring's height. */
static PlLine line_at(int leans, float y, float foot)
{
    return pl_line(leans, leans ? (PL_TOP + foot) / 2.0f : between(y, PL_TOP + 4.5f, foot - 4.5f));
}

/* Where the ring stands when it is on map pixel (x, y): in the middle of what is seen of the map, but never so that
 * the map would have to go past its own ends further than the line needs. */
static void place_ring(const MapPage *p, float x, float y, float *px, float *py)
{
    const UiTownMapPage *m = p->m;
    const float at_x = (x + 0.5f) * p->k, at_y = (y + 0.5f) * p->k, h = (float)UI_TOWNMAP_H * p->k, seen_h = p->low - PL_TOP;
    const float zoom = (float)(m->zoom - 256) / 256.0f, left = p->line.leans ? p->x + pl_off(&p->line, p->low) : (float)m->in.safe_l;
    const float seen = (p->line.leans ? p->w - (float)m->in.safe_r : p->x) - left;
    const float most = fmaxf(0.0f, (float)MAP_W * p->k - seen - (p->line.leans ? 0.0f : 88.5f));

    *px = left + at_x - between(at_x - seen * 0.55f, 0.0f, most);
    *py = PL_TOP + at_y - (h < seen_h ? 0.0f : between(at_y - seen_h / 2.0f, 0.0f, h - seen_h));
    if (p->line.leans) {
        *px = fmaxf(*px, p->x + pl_off(&p->line, *py) + 36.0f + 10.5f * zoom);
    } else {
        *px = between(*px, left + 25.5f, p->x - 46.5f);
    }
}

/* A step of a slow slide towards `to`. */
static float slide(float from, float to)
{
    return from + between((to - from) * 0.125f, -6.0f, 6.0f);
}

static void place_map(MapPage *p)
{
    const UiTownMapPage *m = p->m;
    const float view = 256.0f / (float)m->zoom;
    float x, y, px, py;

    if (m->in.age == 0) {
        g_last.kept = 0;
    }
    if (m->cursor_on || !g_last.kept) {
        x = (float)m->view_x / 256.0f + (float)m->cursor_x * view;
        y = (float)m->view_y / 256.0f + (float)m->cursor_y * view;
        place_ring(p, x, y, &px, &py);
        p->ringed = m->cursor_on;
    } else {                    /* the map lies still under a finger, until a place too near its ends is chosen */
        x = g_last.x;
        y = g_last.y;
        px = g_last.px;
        py = g_last.py;
        if (m->there) {
            const float sx = px + ((float)m->place_x - x) * p->k, sy = py + ((float)m->place_y - y) * p->k;
            const PlLine at = line_at(p->line.leans, sy, p->foot);
            const float left = p->line.leans ? p->x + pl_off(&at, sy) + 36.0f : (float)m->in.safe_l + 25.5f;
            const float right = p->line.leans ? p->w - (float)m->in.safe_r - 22.5f : p->x - 46.5f;

            x = (float)m->place_x;
            y = (float)m->place_y;
            px = slide(sx, between(sx, left, right));
            py = slide(sy, between(sy, PL_TOP + 22.5f, p->low - 22.5f));
        }
        p->ringed = m->there;
    }
    g_last.x = x;
    g_last.y = y;
    g_last.px = px;
    g_last.py = py;
    g_last.kept = 1;
    p->ox = (int)floorf(px - (x + 0.5f) * p->k + 0.5f);
    p->oy = (int)floorf(py - (y + 0.5f) * p->k + 0.5f);
    p->rx = (float)p->ox + (x + 0.5f) * p->k;
    p->ry = (float)p->oy + (y + 0.5f) * p->k;
    p->r = RING + (RING_ZOOMED - RING) * (float)(m->zoom - 256) / 256.0f;
    p->line = line_at(p->line.leans, p->ry, p->foot);
}

static u32 map_key(const MapPage *p)
{
    const UiTownMapPage *m = p->m;
    const int at[6] = { p->ox, p->oy, m->zoom, p->dots, m->in.look, (int)(p->low * 4.0f) };
    u32 key = fx_key(fx_key(0, at, sizeof at), &m->picture, sizeof m->picture);
    int i;

    for (i = 0; i < m->n_mark; i++) {
        const UiTownMapMark *k = &m->mark[i];
        const int of[4] = { k->x, k->y, k->ox, k->oy };

        key = fx_key(fx_key(key, &k->im, sizeof k->im), of, sizeof of);
    }
    return key;
}

/* The map and the marks on it, with what lies beyond its ends. */
static void draw_map(const MapPage *p)
{
    static UiTownMapPage all;
    UiTownMapPage *m = p->m;
    const EidosUiRect box = { 0, (int)PL_TOP, m->in.w, (int)ceilf(p->low) - (int)PL_TOP };
    int zero_x, zero_y, i;
    FxPart part;

    /* the view's corner that brings the map's own to (ox, oy) */
    ui_townmap_at(m, 0, 0, p->dots, 0, 0, &zero_x, &zero_y);
    m->map.x = p->ox - (zero_x - m->zoom * p->dots / 512);
    m->map.y = p->oy - (zero_y - m->zoom * p->dots / 512);
    m->map.dots = p->dots;
    if (!fx_part_begin(p->c, &part, "town map", map_key(p), 0, box.y, box.w, box.h)) {
        return;
    }
    pl_box(p->c, 0.0f, PL_TOP, p->w, p->low, p->s->ground, 255);
    all = *m;
    all.picture = pl_wide_map(m->picture, m->in.age == 0);
    if (all.picture != NULL && all.picture != m->picture) {
        all.view_x += WEST * 256;
        for (i = 0; i < all.n_mark; i++) {
            all.mark[i].x += WEST;
        }
    }
    ui_townmap_draw(p->c, &all, m->map.x, m->map.y, p->dots, box);
    fx_part_end(p->c, &part);
}

/* The line to the ring, and the ring. */
static void draw_ring(const MapPage *p)
{
    static const float thick[2][2] = { { 2.55f, 1.95f }, { 1.425f, 0.9f } };
    const float r = p->r - 2.0f;
    int i;

    if (!p->ringed) {
        return;
    }
    for (i = 0; i < 2; i++) {
        const u32 rgb = i == 0 ? PL_INK : p->s->accent;
        const float t = thick[i][p->line.leans];

        if (p->line.leans) {
            const float x = p->rx - pl_off(&p->line, p->ry), d = r * 0.958f;

            if (p->ry - d > PL_TOP) {
                pl_band(p->c, &p->line, x - t, x + t, PL_TOP, p->ry - d, rgb, 255);
            }
            if (p->ry + d < p->low) {
                pl_band(p->c, &p->line, x - t, x + t, p->ry + d, p->low, rgb, 255);
            }
        } else {
            pl_box(p->c, p->rx + r, p->ry - t, p->x + 1.5f, p->ry + t, rgb, 255);
        }
    }
    pl_ring(p->c, p->rx, p->ry, p->r + 1.35f, 5.7f, PL_INK);
    pl_ring(p->c, p->rx, p->ry, p->r, 3.0f, p->s->accent);
    pl_ring(p->c, p->rx, p->ry, p->r - 0.15f, 1.05f, PL_PAPER);
}

/* The player's pin stands before the line. */
static void draw_pin(const MapPage *p)
{
    static UiTownMapPage pin;
    const UiTownMapPage *m = p->m;
    const EidosUiRect box = { 0, (int)PL_TOP, m->in.w, (int)ceilf(p->low) - (int)PL_TOP };

    if (m->n_mark > 0 && !m->mark[m->n_mark - 1].grows) {
        pin = *m;
        pin.picture = NULL;
        pin.n_mark = 1;
        pin.mark[0] = m->mark[m->n_mark - 1];
        ui_townmap_draw(p->c, &pin, m->map.x, m->map.y, p->dots, box);
    }
}

/* ---- the place's words ---- */

static u32 place_key(const MapPage *p)
{
    const UiTownMapPage *m = p->m;
    const float at[3] = { p->line.mid, p->x, p->foot };
    const int v[4] = { m->there, m->pick && m->can_fly, m->in.safe_l, m->in.safe_r };
    u32 key = fx_key(fx_key(0, at, sizeof at), v, sizeof v);
    int i;

    if (!m->there) {
        return key;
    }
    key = fx_key_text(key, m->name);
    for (i = 0; i < m->n_line; i++) {
        key = fx_key_text(key, m->line[i]);
    }
    for (i = 0; i < m->n_fact; i++) {
        key = fx_key_text(key, m->fact[i]);
    }
    return key;
}

/* The description without the line ends of the DS's window; a hyphen there holds two parts of one word together. */
static const char *description(const UiTownMapPage *m)
{
    static char text[400];
    size_t n = 0, l;
    int i;

    text[0] = '\0';
    for (i = 0; m->there && i < m->n_line; i++) {
        l = strlen(m->line[i]);
        if (n + l + 2u > sizeof text) {
            break;
        }
        if (n > 0 && text[n - 1] != ' ' && text[n - 1] != '-') {
            text[n++] = ' ';
        }
        memcpy(text + n, m->line[i], l + 1u);
        n += l;
    }
    return text;
}

static const char *fact_of(const UiTownMapPage *m, int i)
{
    return m->there && i < m->n_fact ? m->fact[i] : NULL;
}

static void horos_place(const MapPage *p, int fly)
{
    const UiTownMapPage *m = p->m;
    const PlLine *l = &p->line;
    const float right = p->w - (float)m->in.safe_r - 9.0f, end = p->w + FAR, y1 = PL_TOP + NAME_H, y2 = y1 + TEXT_H, step = (p->foot - y2) / (float)FACTS;
    const float mid = PL_TOP + NAME_H / 2.0f, x = p->x + 15.0f + pl_off(l, mid);
    int i;

    pl_band_row(p->c, p->s, l, p->x, end, PL_TOP, y1, fly ? PL_CHOSEN : PL_REST, p->rgb);
    pl_band_row(p->c, p->s, l, p->x, end, y1, y2, PL_REST, 0);
    if (m->there) {
        const char *const text = description(m);
        const float edge = right - fmaxf(pl_off(l, y1 + 15.0f), pl_off(l, y2 - 15.0f));
        const int thirds = pl_para(p->c, l, text, p->x + 15.0f, edge, right, y1 + 15.0f, 15.75f, 3, PL_MEASURE, -1) > y2 - 8.0f ? 2 : 3;

        pl_text(p->c, x, mid, m->name, pl_row_ink(p->s, fly), pl_row_shadow(p->s, fly), pl_text_fit(p->c, m->name, right - x, 6));
        (void)pl_para(p->c, l, text, p->x + 15.0f, edge, right, y1 + 15.0f, thirds == 3 ? 15.75f : 12.0f, thirds, p->s->ink, pl_row_shadow(p->s, 0));
    }
    for (i = 0; i < FACTS; i++) {
        const float y = y2 + (float)i * step, at = y + step / 2.0f, from = p->x + 15.0f + pl_off(l, at);
        const char *const fact = fact_of(m, i);

        pl_band_row(p->c, p->s, l, p->x, end, y, i + 1 < FACTS ? y + step : p->foot, fact != NULL ? PL_REST : PL_NONE, 0);
        if (fact != NULL) {
            pl_text(p->c, from, at, fact, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, fact, right - from, 3));
        }
    }
    for (i = 0; i <= FACTS; i++) {
        const float y = i == 0 ? y1 : y2 + (float)(i - 1) * step;

        pl_band(p->c, l, p->x, end, y - 0.675f, y + 0.675f, p->s->dim, 255);
    }
}

/* The description at the left end, every line as long as the line beside it allows. */
static float helix_words(const MapPage *p, const char *s, float y, float step, int thirds, int draw)
{
    const float x = (float)p->m->in.safe_l + 15.0f;
    char line[1][PL_LINE];

    while (*s != '\0' && pl_lines(p->c, s, p->x + pl_off(&p->line, y + 6.0f) - 10.5f - x, thirds, 1, line) > 0) {
        if (draw) {
            pl_text(p->c, x, y, line[0], p->s->ink, pl_row_shadow(p->s, 0), thirds);
        }
        s += strlen(line[0]);
        s += *s == ' ';
        y += step;
    }
    return y;
}

static void helix_place(const MapPage *p, int fly)
{
    const UiTownMapPage *m = p->m;
    const PlLine *l = &p->line;
    const float y1 = PL_TOP + HE_NAME_H, mid = PL_TOP + HE_NAME_H / 2.0f, x = (float)m->in.safe_l + 15.0f, end = p->w + FAR;
    const float wide = (p->w - (float)m->in.safe_r + 37.5f - p->x) / (float)FACTS;
    int i;

    pl_band_row(p->c, p->s, l, -FAR, p->x, PL_TOP, y1, fly ? PL_CHOSEN : PL_REST, p->rgb);
    if (fly) {
        pl_band(p->c, l, p->x - 6.75f, p->x, PL_TOP, y1, p->rgb, 255);
    }
    pl_band_row(p->c, p->s, l, -FAR, p->x, y1, p->foot, PL_REST, 0);
    pl_band(p->c, l, -FAR, p->x, y1 - 0.675f, y1 + 0.675f, p->s->dim, 255);
    if (m->there) {
        const char *const text = description(m);
        const int thirds = helix_words(p, text, y1 + 21.0f, 20.25f, 4, 0) > p->foot ? 3 : 4;

        pl_text(p->c, x, mid, m->name, pl_row_ink(p->s, fly), pl_row_shadow(p->s, fly),
                pl_text_fit(p->c, m->name, p->x + pl_off(l, mid + 9.0f) - 9.0f - x, 6));
        (void)helix_words(p, text, y1 + 21.0f, thirds == 4 ? 20.25f : 15.75f, thirds, 1);
    }
    for (i = 0; i < FACTS; i++) {
        const float a = p->x + (float)i * wide;
        const char *const fact = fact_of(m, i);

        pl_band_row(p->c, p->s, l, a, i + 1 < FACTS ? a + wide : end, p->low, p->foot, fact != NULL ? PL_REST : PL_NONE, 0);
        if (fact != NULL) {
            pl_two_lines(p->c, l, a + wide / 2.0f, (p->low + p->foot) / 2.0f + 1.5f, wide - 9.0f, fact, p->s->ink, pl_row_shadow(p->s, 0), 3);
        }
    }
    for (i = 1; i < FACTS; i++) {
        pl_band(p->c, l, p->x + (float)i * wide - 0.675f, p->x + (float)i * wide + 0.675f, p->low, p->foot, p->s->dim, 255);
    }
    pl_band(p->c, l, p->x, end, p->low - 1.05f, p->low + 3.6f, PL_INK, 255);
    pl_band(p->c, l, p->x, end, p->low, p->low + 2.55f, p->s->accent, 255);
}

static void draw_place(const MapPage *p)
{
    UiTownMapPage *m = p->m;
    const int fly = m->pick && m->there && m->can_fly;
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (p->line.leans) {
        if (pl_part(p->c, &part, "map place", 1, place_key(p), 0.0f, PL_TOP, p->w, p->foot)) {
            helix_place(p, fly);
            fx_part_end(p->c, &part);
        }
        m->map.spot = pl_band_spot(&p->line, p->x, p->w + FAR, PL_TOP, p->low);
        m->map.spot.r.w = m->in.w - m->map.spot.r.x;
        m->map.spot.lean_r = 0.0f;
        if (fly) {
            m->fly.spot = pl_band_spot(&p->line, p->x - 1.0f, p->x, PL_TOP, PL_TOP + HE_NAME_H);
            m->fly.spot.r.w += m->fly.spot.r.x;
            m->fly.spot.r.x = 0;
            m->fly.spot.lean_l = 0.0f;
        }
    } else {
        if (pl_part(p->c, &part, "map place", 0, place_key(p), p->x + least, PL_TOP, p->w, p->foot)) {
            horos_place(p, fly);
            fx_part_end(p->c, &part);
        }
        m->map.spot = pl_band_spot(&p->line, p->x - 1.0f, p->x, PL_TOP, p->foot);
        m->map.spot.r.w += m->map.spot.r.x;
        m->map.spot.r.x = 0;
        m->map.spot.lean_l = 0.0f;
        if (fly) {
            m->fly.spot = pl_band_spot(&p->line, p->x, p->w, PL_TOP, PL_TOP + NAME_H);
            m->fly.spot.r.w = m->in.w - m->fly.spot.r.x;
            m->fly.spot.lean_r = 0.0f;
        }
    }
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
}

/* ---- the page ---- */

void pl_townmap(EidosUiCtx *c, int leans, UiTownMapPage *m)
{
    static const UiSpot nowhere;
    const float w = (float)m->in.w;
    MapPage p;
    int i;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = w;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.low = leans ? p.foot - LANES_H : p.foot;
    p.x = leans ? (float)m->in.safe_l + HE_X : w - (float)m->in.safe_r - HO_WORDS;
    p.line = line_at(leans, p.foot / 2.0f, p.foot);
    p.rgb = pl_entry_rgb(UI_ENTRY_OPTIONS);
    p.dots = 1;
    while (p.dots < 8 && ((float)(MAP_W * p.dots) < (leans ? w - p.x + 34.0f : w - 129.0f) || (float)(UI_TOWNMAP_H * p.dots) < p.low - PL_TOP)) {
        p.dots++;
    }
    p.k = (float)(m->zoom * p.dots) / 256.0f;
    m->fly.spot = m->back.spot = m->zoom_button.spot = nowhere;
    place_map(&p);
    draw_map(&p);
    draw_ring(&p);
    draw_pin(&p);
    draw_place(&p);
    pl_top_bar(c, p.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_OPTIONS, m->top.title);
    for (i = 0; m->pick && i < m->hints.n; i++) {
        m->hints.hint[i].off |= !m->can_fly && strcmp(m->hints.hint[i].key, "A") == 0;
    }
    if (m->pick) {
        m->hints.right = m->prompt;
    }
    pl_hints_words(c, &m->in, &m->hints, p.s->accent);
}
