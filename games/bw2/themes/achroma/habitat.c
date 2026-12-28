/*
 * games/bw2/themes/achroma/habitat.c -- the Habitat List: the place on the
 * black side with its strip of the map, and on the paper all places with
 * what can be met there, or those who live in one.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"
#include "ui_lang.h"

#define PAPER_X 202.0f          /* the paper's edge on row 360, at 640 dots */
#define TABS_Y  54.0f           /* the paper's top under its tabs */
#define MAP_Y   108.0f          /* the strip of the map */
#define MAP_H   146.0f
#define MAP_K   2.0f            /* dots a map pixel takes */
#define GREY    0x909090u
#define ROWS    7

typedef struct Page {
    EidosUiCtx *c;
    UiHabitatPage *m;
    AcSheet s;
    int   light;
    float left, right;          /* where words begin and end */
    float foot;                 /* the key bar's top */
} Page;

/* ---- the three ways: grass, waves, a hook ---- */

#define MARK_W 15
#define MARK_H 12
static const char *const k_mark[UI_HAB_WAYS][MARK_H] = {
    {
        "##.....##....##",
        "##.....##....##",
        "##.....##...##.",
        ".##....##...##.",
        ".##...##....##.",
        ".##...##...##..",
        ".##...##...##..",
        "..##..##...##..",
        "..##..##..##...",
        "..##..##..##...",
        "..#######.##...",
        "...#########...",
    },
    {
        "..##.....##....",
        ".####...####...",
        "##..##.##..##.#",
        "#....###....###",
        "......#......#.",
        "...............",
        "...............",
        "..##.....##....",
        ".####...####...",
        "##..##.##..##.#",
        "#....###....###",
        "......#......#.",
    },
    {
        ".......####....",
        ".......#..#....",
        ".......####....",
        "........##.....",
        "........##.....",
        "........##.....",
        "...#....##.....",
        "...##...##.....",
        "...##...##.....",
        "...##...##.....",
        "....######.....",
        ".....####......",
    },
};

static void draw_mark(EidosUiCtx *c, int way, int x, int y, u32 rgb)
{
    int i, j;

    for (j = 0; j < MARK_H; j++) {
        const char *row = k_mark[way][j];

        for (i = 0; i < MARK_W; i++) {
            int n = 0;

            while (i + n < MARK_W && row[i + n] == '#') {
                n++;
            }
            if (n > 0) {
                ac_box(c, x + i, y + j, n, 1, rgb);
                i += n;
            }
        }
    }
}

/* ---- the black side ---- */

/* The white slanted frame round the place. */
static void draw_frame(EidosUiCtx *c, float x, float y)
{
    const float w = 13.0f, h = 11.0f;
    int k;

    for (k = 0; k < 2; k++) {                   /* its dark edge, then the white */
        const float o = k == 0 ? 1.0f : 0.0f, t = 2.0f + o;
        const u32 rgb = k == 0 ? AC_BLACK : AC_WHITE;
        int i;

        for (i = 0; i < 2; i++) {
            const float d = i == 0 ? -1.0f : 1.0f;
            const float a = d * h - (i == 0 ? o : t - o), b = a + t + o;        /* the level sides, from the middle */
            const float l = d * w - (i == 0 ? o : t - o), r = l + t + o;        /* the leaning ones */
            const float e = w + o, v = h + o;
            const FxPoint across[4] = {
                { x - e - a * AC_LEAN, y + a }, { x + e - a * AC_LEAN, y + a }, { x + e - b * AC_LEAN, y + b }, { x - e - b * AC_LEAN, y + b },
            };
            const FxPoint down[4] = {
                { x + l + v * AC_LEAN, y - v }, { x + r + v * AC_LEAN, y - v }, { x + r - v * AC_LEAN, y + v }, { x + l - v * AC_LEAN, y + v },
            };

            ac_shape(c, across, 4, rgb, rgb, 255, 0);
            ac_shape(c, down, 4, rgb, rgb, 255, 0);
        }
    }
}

static float between(float v, float lo, float hi)
{
    return v > hi ? hi : v < lo ? lo : v;
}

static void draw_map(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiHabitatPage *m = p->m;
    const float wide = ac_edge(&p->s, MAP_Y) + 6.0f, x = wide * 0.44f, y = MAP_Y + MAP_H / 2.0f;
    EidosUiRect saved;
    float ox, oy;

    ac_box(c, 0, (int)MAP_Y - 1, (int)wide, 1, p->light ? 0x808080u : 0xD0D0D0u);
    ac_box(c, 0, (int)(MAP_Y + MAP_H), (int)wide, 1, p->light ? 0x808080u : 0xD0D0D0u);
    if (m->map == NULL) {
        return;
    }
    ox = between(m->on_map ? floorf(x - (float)m->map_x * MAP_K) : 0.0f, fminf(0.0f, wide - (float)m->map->w * MAP_K), 0.0f);
    oy = between(m->on_map ? floorf(y - (float)m->map_y * MAP_K) : MAP_Y, MAP_Y + MAP_H - (float)m->map->h * MAP_K, MAP_Y);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, (int)MAP_Y, (int)wide, (int)MAP_H);
    fx_image(c, ox, oy, m->map, 6, 255, 0, 0);
    if (m->on_map) {
        draw_frame(c, ox + (float)m->map_x * MAP_K, oy + (float)m->map_y * MAP_K);
    }
    ui_pop(c, 0, 0, &saved);
}

static void draw_neighbour(const Page *p, const char *name, float y, int how, UiSpot *spot)
{
    if (name[0] == '\0') {
        return;
    }
    ac_arrow(p->c, p->left - 5.0f, y + 7.0f, 3.5f, how, AC_ACCENT(p->m->in.look));
    ac_text(p->c, p->left + 6.0f, y, name, GREY, p->light, UI_FONT_LARGE, 3);
    spot->r.x = 0;
    spot->r.y = (int)y - 3;
    spot->r.w = (int)(p->left + 14.0f + fx_text_w(p->c, name, UI_FONT_LARGE, 3));
    spot->r.h = 20;
}

static void draw_side(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiHabitatPage *m = p->m;
    const int size = ac_size_for(c, m->place, ac_edge(&p->s, 60.0f) - 14.0f - p->left, 6);
    char t[16];

    ac_text(c, p->left, size == 6 ? 36.0f : 41.0f, m->place, AC_WHITE, p->light, UI_FONT_LARGE, size);
    ac_text(c, p->left, 64.0f, m->season, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    draw_neighbour(p, m->before, 88.0f, 0, &m->up);
    draw_neighbour(p, m->after, 260.0f, 1, &m->down);
    if (m->step == UI_HAB_PLACE) {
        const float end = p->left + fmaxf(fx_text_w(c, m->seen_label, UI_FONT_LARGE, 3), fx_text_w(c, m->owned_label, UI_FONT_LARGE, 3)) + 34.0f;

        snprintf(t, sizeof t, "%d", m->seen);
        ac_text(c, p->left, 286.0f, m->seen_label, GREY, p->light, UI_FONT_LARGE, 3);
        ac_text_right(c, end, 286.0f, t, AC_WHITE, p->light, 3);
        snprintf(t, sizeof t, "%d", m->owned);
        ac_text(c, p->left, 304.0f, m->owned_label, GREY, p->light, UI_FONT_LARGE, 3);
        ac_text_right(c, end, 304.0f, t, AC_WHITE, p->light, 3);
    }
}

/* ---- all places ---- */

/* A place's card: white, the chosen one dark with a red cap.  x: its left end on its lowest row. */
static void draw_card(const Page *p, float x, float end, float y, float h, int chosen)
{
    EidosUiCtx *c = p->c;
    const float d = h * AC_LEAN;
    const FxPoint edge[4] = { { x + d, y }, { end + d, y }, { end, y + h }, { x, y + h } };
    const FxPoint face[4] = { { x + d + 1.0f, y + 1.3f }, { end + d - 1.5f, y + 1.3f }, { end - 1.0f, y + h - 1.3f }, { x + 1.6f, y + h - 1.3f } };

    if (chosen) {
        const FxPoint under[4] = { { x + d + 3.0f, y + 3.0f }, { end + d + 3.0f, y + 3.0f }, { end + 3.0f, y + h + 3.0f }, { x + 3.0f, y + h + 3.0f } };
        const FxPoint cap[4] = { face[0], { x + d + 10.0f, y + 1.3f }, { x + 10.6f, y + h - 1.3f }, face[3] };

        ac_shape(c, under, 4, 0x101018u, 0x101018u, 77, 1);
        ac_shape(c, edge, 4, AC_BLACK, AC_BLACK, 255, 1);
        ac_shape(c, face, 4, 0x404040u, 0x202020u, 255, 1);
        ac_shape(c, cap, 4, AC_CAP_TOP(AC_RED), AC_CAP_LOW(AC_RED), 255, 1);
    } else {
        ac_shape(c, edge, 4, 0x707068u, 0x707068u, 255, 1);
        ac_shape(c, face, 4, 0xFCFCF8u, 0xECECE4u, 255, 1);
    }
}

static void draw_places(const Page *p)
{
    static const u32 known[UI_HAB_WAYS] = { 0x58C048u, 0x3898F0u, 0xF89030u };
    EidosUiCtx *c = p->c;
    UiHabitatPage *m = p->m;
    const int tight = m->in.large_bars && m->in.h < 372;
    const float first = tight ? 56.0f : 58.0f, step = tight ? 40.0f : 41.0f, h = tight ? 34.0f : 36.0f, over = (float)m->slide * step / 256.0f;
    const int rows = m->in.h > 372 ? (int)((p->foot - first + step / 2.0f) / step) : ROWS;
    const UiImage *const ball = ac_picture("ball-0");
    EidosUiRect saved;
    int i, k, thirds = 4;

    m->seen_rows = rows > UI_HAB_ROWS - 1 ? UI_HAB_ROWS - 1 : rows;
    m->list.r.x = (int)ac_edge(&p->s, first - 18.0f);
    m->list.r.y = (int)(first - step / 2.0f);
    m->list.r.w = m->in.w - m->list.r.x;
    m->list.r.h = (int)step * m->seen_rows;
    m->list.lean_l = AC_LEAN;
    for (i = 0; i < m->n_row; i++) {
        thirds = ac_size_for(c, m->row[i].name, (float)m->in.w - 124.0f - ac_edge(&p->s, first + (float)i * step + h / 2.0f) - 40.0f, thirds);
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, AC_BAR_H(m->in.large_bars), m->in.w, (int)p->foot - AC_BAR_H(m->in.large_bars));
    for (i = 0; i < m->n_row; i++) {
        UiHabitatRow *r = &m->row[i];
        const int chosen = i == m->cur;
        const float my = first + (float)i * step - over;
        const float low = my + h / 2.0f, x = ac_edge(&p->s, low) + 16.0f, end = (float)m->in.w - 12.0f;
        const float y = my - (thirds == 4 ? 10.0f : 7.0f);

        draw_card(p, x, end, my - h / 2.0f, h, chosen);
        r->spot.r.x = (int)(x + h * AC_LEAN);
        r->spot.r.y = (int)(my - step / 2.0f);
        r->spot.r.w = (int)(end - x);
        r->spot.r.h = (int)step;
        r->spot.lean_l = r->spot.lean_r = AC_LEAN;
        if (chosen) {
            ac_text(c, x + 24.0f, y, r->name, AC_WHITE, 0, UI_FONT_LARGE, thirds);
        } else {
            ac_ink(c, &ac_paper, x + 24.0f, y, r->name, UI_FONT_LARGE, thirds);
        }
        for (k = 0; k < UI_HAB_WAYS; k++) {
            const int at = m->in.w - 114 + k * 34;

            if (r->way[k] == UI_HAB_NONE) {
                continue;
            }
            draw_mark(c, k, at, (int)my - 6, r->way[k] == UI_HAB_PARTLY ? (chosen ? AC_WHITE : AC_INK) : known[k]);
            if (r->way[k] == UI_HAB_ALL_CAUGHT && ball != NULL) {
                fx_image(c, (float)(at + 13), my - 1.0f, ball, 2, 255, 0, 0);
            }
        }
    }
    ui_pop(c, 0, 0, &saved);
    if (m->first > 0) {
        ac_arrow(c, p->right - 28.0f, first - 21.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + m->seen_rows < m->n) {
        ac_arrow(c, p->right - 28.0f, first + (float)m->seen_rows * step - step + 20.5f, 4.0f, 1, 0x606060u);
    }
}

/* ---- one place ---- */

static void draw_cell(const Page *p, UiHabitatMon *o, float x, float y, float w, float h, int icon, int chosen)
{
    EidosUiCtx *c = p->c;
    const float up = h * AC_LEAN;
    const FxPoint q[4] = { { x + up, y }, { x + w + up, y }, { x + w, y + h }, { x, y + h } };
    const UiImage *const ball = o->caught ? ac_picture("ball-0") : NULL;

    ac_shape(c, q, 4, chosen ? 0x181818u : 0xFCFCF8u, chosen ? 0x303030u : 0xF0F0E8u, 255, chosen);
    if (chosen) {
        const FxPoint cap[4] = { { x + up, y }, { x + 5.0f + up, y }, { x + 5.0f, y + h }, { x, y + h } };

        ac_shape(c, cap, 4, AC_CAP_TOP(AC_RED), AC_CAP_LOW(AC_RED), 255, 0);
    }
    if (o->icon != NULL) {
        const float k = (float)icon / 3.0f;

        fx_image(c, floorf(x + (w + up) / 2.0f + 4.0f - (float)o->icon->w * k / 2.0f), floorf(y + h / 2.0f - (float)o->icon->h * k / 2.0f) - 1.0f,
                 o->icon, icon, 255, 0, 0);
    }
    if (ball != NULL) {
        fx_image(c, floorf(x + 9.0f), floorf(y + h - (float)ball->h - 3.0f), ball, 3, 255, 0, 0);
    }
    o->spot.r.x = (int)(x + up);
    o->spot.r.y = (int)y;
    o->spot.r.w = (int)w;
    o->spot.r.h = (int)h;
    o->spot.lean_l = o->spot.lean_r = AC_LEAN;
}

static void draw_place(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiHabitatPage *m = p->m;
    const int few = m->n_mon <= 9, cols = few ? 3 : 5, rows = (m->n_mon + cols - 1) / cols;
    const float top = TABS_Y + 14.0f, room = p->foot - 8.0f - top;
    const float step = fminf(few ? 82.0f : 56.0f, rows > 0 ? room / (float)rows : room), h = step - 4.0f;
    const float wide = (p->right - ac_edge(&p->s, top) - 20.0f - 4.0f) / (float)cols;
    const int icon = few && h > 60.0f ? 6 : h > 44.0f ? 4 : 3;
    const float under = top + (float)rows * step;
    int i;

    m->mon_cols = cols;
    if (m->nobody[0] != '\0') {
        ac_ink(c, &ac_paper, ac_edge(&p->s, 150.0f) + 26.0f, 140.0f, m->nobody, UI_FONT_LARGE, 4);
        return;
    }
    for (i = 0; i < m->n_mon; i++) {
        const float y = top + (float)(i / cols) * step, x = ac_edge(&p->s, y + h) + 20.0f + (float)(i % cols) * wide;

        draw_cell(p, &m->mon[i], x, y, wide - 4.0f, h, icon, i == m->cur_mon);
    }
    if (m->whole[0] != '\0' && under < p->foot - 58.0f) {
        const UiImage *const ball = ac_picture("ball-0");
        const float size = fx_text_w(c, m->whole, UI_FONT_LARGE, 4), x = p->right - 44.0f - size, y = p->foot - 46.0f;

        ac_ink(c, &ac_paper, x, y, m->whole, UI_FONT_LARGE, 4);
        if (ball != NULL) {
            fx_image(c, p->right - 34.0f, y + 9.0f - (float)ball->h, ball, 6, 255, 0, 0);
        }
    }
}

/* ---- the page ---- */

static void no_spots(UiHabitatPage *m)
{
    static const UiSpot none;
    int i;

    m->list = m->up = m->down = m->season_less = m->season_more = none;
    for (i = 0; i < UI_HAB_ROWS; i++) {
        m->row[i].spot = none;
    }
    for (i = 0; i < UI_HAB_MONS; i++) {
        m->mon[i].spot = none;
    }
    for (i = 0; i < UI_HAB_WAYS; i++) {
        m->tab[i].spot = none;
    }
}

static void draw_paper(Page *p)
{
    EidosUiCtx *c = p->c;
    UiHabitatPage *m = p->m;
    const int tabs = m->step == UI_HAB_PLACE;
    const char *name[UI_HAB_WAYS];
    UiSpot spot[UI_HAB_WAYS];
    u32 key = fx_key(fx_key(0, &p->light, sizeof p->light), &tabs, sizeof tabs);
    FxPart f;
    int i;

    if (tabs) {
        p->s.y = TABS_Y;
        for (i = 0; i < UI_HAB_WAYS; i++) {
            name[i] = m->tab[i].label;
            key = fx_key_text(key, name[i]);
        }
        key = fx_key(key, &m->cur_tab, sizeof m->cur_tab);
        ac_tab_spots(&p->s, &m->in, 40.0f, UI_HAB_WAYS, name, spot);
        for (i = 0; i < UI_HAB_WAYS; i++) {
            m->tab[i].spot = spot[i];
        }
    }
    if (fx_part_begin(c, &f, "habitat paper", key, 0, 0, m->in.w, m->in.h)) {
        if (tabs) {
            ac_tabs(c, &p->s, &ac_paper, &m->in, 40.0f, UI_HAB_WAYS, name, m->cur_tab);
        } else {
            ac_sheet(c, &p->s, &ac_paper);
        }
        fx_part_end(c, &f);
    }
}

void ac_habitat(EidosUiCtx *c, UiHabitatPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    Page p = {
        c, m, ac_page_sheet(&m->in, PAPER_X, AC_RED), light, (float)(m->in.safe_l + 16), (float)(m->in.w - m->in.safe_r - 8),
        (float)(m->in.h - AC_FOOT_H(m->in.large_bars)),
    };
    const float edge = p.s.x + 12.0f;
    FxPart f;

    ac_page_all(&m->in, &m->panel);
    no_spots(m);
    if (fx_part_begin(c, &f, "habitat ground", fx_key(0, &light, sizeof light), 0, 0, m->in.w, m->in.h)) {
        ac_black_side(c, edge, 360, light);
        fx_part_end(c, &f);
    }
    if (m->step != UI_HAB_OPENING) {
        draw_map(&p);
    }
    draw_paper(&p);
    if (m->step != UI_HAB_OPENING) {
        draw_side(&p);
    }
    if (m->step == UI_HAB_PLACES) {
        draw_places(&p);
    } else if (m->step == UI_HAB_PLACE) {
        draw_place(&p);
    }
    ac_page_top(c, &m->in, &m->top, AC_RED, AC_RED);
    if (m->news[0] != '\0') {
        const float top = ac_say_top(&m->in, 2);
        char t[256];

        ac_join_lines(t, sizeof t, m->news);
        ui_fill(c, 0, 0, m->in.w, (int)top, UI_RAW(0x000000u), 110);
        ac_say_strip(c, &m->in, top);
        ac_text_wrapped(c, p.left, top + 9.0f, p.right - p.left - 16.0f, AC_SAY_LINE, 2, t, AC_WHITE, light, 4);
    }
    ac_hints(c, &m->in, &m->hints, AC_RED, light);
}
