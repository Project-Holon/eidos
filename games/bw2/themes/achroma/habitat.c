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

#define PAPER_X 196.0f          /* the paper's edge on row 360, at 640 dots */
#define TABS_Y  49.0f           /* the paper's top under its tabs */
#define MAP_Y   108.0f          /* the strip of the map */
#define MAP_H   142.0f
#define MAP_T   8               /* thirds of a dot a map pixel takes */
#define RED     0xE83838u       /* the page's own */
#define GREY    0x909090u
#define BALL    4               /* a Poke Ball, among the items */
#define ROWS    7

typedef struct Page {
    EidosUiCtx *c;
    UiHabitatPage *m;
    AcSheet s;
    int   light;
    float left, right;          /* where words begin and end */
    float foot;                 /* the key bar's top */
    float under;                /* the Pokemon end above this row */
} Page;

/* ---- the three ways: grass, waves, a hook ---- */

/* One of the three, 19 dots wide and as high. */
static void draw_mark(EidosUiCtx *c, int way, float x, float y, u32 rgb)
{
    static const float blade[3][2] = { { 3.0f, -2.0f }, { 8.0f, 0.5f }, { 13.0f, 3.0f } };
    int i, k;

    if (way == 0) {
        for (i = 0; i < 3; i++) {
            const float a = x + blade[i][0], top = a + blade[i][1], high = y + (i == 1 ? 1.0f : 3.0f);
            const FxPoint p[4] = { { top - 1.0f, high }, { top + 1.0f, high }, { a + 2.0f, y + 17.0f }, { a - 2.0f, y + 17.0f } };

            ac_shape(c, p, 4, rgb, rgb, 255, 0);
        }
    } else if (way == 1) {
        for (i = 0; i < 8; i++) {
            k = i & 3;
            {
                const float a = x + 4.5f * (float)k, b = y + (i < 4 ? 4.0f : 11.0f);
                const float l = b + (k & 1 ? 4.0f : 0.0f), r = b + (k & 1 ? 0.0f : 4.0f);
                const FxPoint p[4] = { { a, l }, { a + 4.5f, r }, { a + 4.5f, r + 2.2f }, { a, l + 2.2f } };

                ac_shape(c, p, 4, rgb, rgb, 255, 0);
            }
        }
    } else {
        ac_box(c, (int)x + 11, (int)y, 1, 9, rgb);
        ac_box(c, (int)x + 10, (int)y + 8, 3, 2, rgb);
        ac_box(c, (int)x + 11, (int)y + 10, 2, 5, rgb);
        ac_box(c, (int)x + 5, (int)y + 15, 7, 2, rgb);
        ac_box(c, (int)x + 3, (int)y + 11, 2, 5, rgb);
        ac_box(c, (int)x + 5, (int)y + 11, 2, 2, rgb);
    }
}

/* ---- the black side ---- */

/* The white slanted frame round the place. */
static void draw_frame(EidosUiCtx *c, float x, float y)
{
    const float w = 13.0f, h = 12.0f;
    int i;

    for (i = 0; i < 2; i++) {
        const float a = i == 0 ? -h : h - 2.0f, b = a + 2.0f, l = i == 0 ? -w : w - 2.4f, r = l + 2.4f;
        const FxPoint across[4] = { { x - w - a * AC_LEAN, y + a }, { x + w - a * AC_LEAN, y + a }, { x + w - b * AC_LEAN, y + b }, { x - w - b * AC_LEAN, y + b } };
        const FxPoint down[4] = { { x + l + h * AC_LEAN, y - h }, { x + r + h * AC_LEAN, y - h }, { x + r - h * AC_LEAN, y + h }, { x + l - h * AC_LEAN, y + h } };

        ac_shape(c, across, 4, AC_WHITE, AC_WHITE, 255, 0);
        ac_shape(c, down, 4, AC_WHITE, AC_WHITE, 255, 0);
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
    const float wide = ac_edge(&p->s, MAP_Y) + 4.0f;
    EidosUiRect saved;
    const float k = fx_dot(c, MAP_T);
    float ox, oy;

    ac_box(c, 0, (int)MAP_Y - 2, (int)wide + 4, (int)MAP_H + 4, AC_WHITE);
    ac_box(c, 0, (int)MAP_Y - 1, (int)wide + 4, (int)MAP_H + 2, AC_BLACK);
    if (m->map == NULL) {
        return;
    }
    /* the place in the strip's middle, as far as the map reaches */
    ox = m->on_map ? 104.0f + (float)(m->in.w - 640) / 2.0f - (float)m->map_x * k : 0.0f;
    oy = m->on_map ? 168.0f - (float)m->map_y * k : 0.0f;
    ox = between(floorf(ox * 3.0f + 0.5f) / 3.0f, fminf(0.0f, floorf((wide - (float)m->map->w * k) * 3.0f + 0.5f) / 3.0f), 0.0f);
    oy = between(floorf(oy * 3.0f + 0.5f) / 3.0f, MAP_Y + MAP_H - (float)m->map->h * k, MAP_Y);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, (int)MAP_Y, (int)wide, (int)MAP_H);
    fx_image(c, ox, oy, m->map, MAP_T, 255, 0, 0);
    if (m->on_map) {
        draw_frame(c, ox + (float)m->map_x * k + 0.5f, oy + (float)m->map_y * k + 0.5f);
    }
    ui_pop(c, 0, 0, &saved);
}

static void draw_neighbour(const Page *p, const char *name, float y, int how, UiSpot *spot)
{
    if (name[0] == '\0') {
        return;
    }
    ac_arrow(p->c, p->left - 6.0f, y + (how == 0 ? 6.0f : 5.0f), 4.0f, how, p->light ? 0xC02020u : 0x40F0F8u);
    ac_text(p->c, p->left + 6.0f, y, name, GREY, p->light, UI_FONT_LARGE, 3);
    spot->r.x = 0;
    spot->r.y = (int)y - 3;
    spot->r.w = (int)(p->left + 14.0f + fx_text_w(p->c, name, UI_FONT_LARGE, 3));
    spot->r.h = 20;
}

/* The big words "everybody here is caught" stand under the Pokemon; where these leave no room there is a ball beside the number. */
static int whole_fits(const Page *p, float under)
{
    return under < p->foot - 84.0f;
}

static float number(const Page *p, float y, const char *label, int n, float least)
{
    const float x = p->left + fmaxf(least, 8.0f + fx_text_w(p->c, label, UI_FONT_LARGE, 3));
    char t[16];

    snprintf(t, sizeof t, "%d", n);
    ac_text(p->c, p->left, y, label, GREY, p->light, UI_FONT_LARGE, 3);
    ac_text(p->c, x, y, t, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    return x + fx_text_w(p->c, t, UI_FONT_LARGE, 3);
}

static void draw_side(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiHabitatPage *m = p->m;
    const int size = ac_size_for(c, m->place, ac_edge(&p->s, 60.0f) - 14.0f - p->left, 6);

    ac_text(c, p->left, size == 6 ? 36.0f : 41.0f, m->place, AC_WHITE, p->light, UI_FONT_LARGE, size);
    ac_text(c, p->left, 62.0f, m->season, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    draw_neighbour(p, m->before, 87.0f, 0, &m->up);
    draw_neighbour(p, m->after, 257.0f, 1, &m->down);
    if (m->step == UI_HAB_PLACE) {
        float end;

        (void)number(p, 284.0f, m->seen_label, m->seen, 50.0f);
        end = number(p, 302.0f, m->owned_label, m->owned, 66.0f);
        if (m->whole[0] != '\0' && !whole_fits(p, p->under) && ui_item_icon(BALL) != NULL) {
            fx_image(c, end + 6.0f, 300.0f, ui_item_icon(BALL), 2, 255, 0, 0);
        }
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

        ac_shape(c, under, 4, 0x101018u, 0x101018u, 77, 0);
        ac_shape(c, edge, 4, AC_BLACK, AC_BLACK, 255, 0);
        ac_shape(c, face, 4, 0x404040u, 0x202020u, 255, 0);
        ac_shape(c, cap, 4, AC_CAP_TOP(RED), AC_CAP_LOW(RED), 255, 0);
    } else {
        ac_shape(c, edge, 4, 0x707068u, 0x707068u, 255, 0);
        ac_shape(c, face, 4, 0xFCFCF8u, 0xECECE4u, 255, 0);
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
    const UiImage *const ball = ui_item_icon(BALL);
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
            const float at = (float)(m->in.w - 116 + k * 34), up = my - 10.0f;

            if (r->way[k] == UI_HAB_NONE) {
                continue;
            }
            draw_mark(c, k, at, up, r->way[k] == UI_HAB_PARTLY ? (chosen ? AC_WHITE : AC_INK) : known[k]);
            if (r->way[k] == UI_HAB_ALL_CAUGHT && ball != NULL) {
                fx_image(c, at + 16.0f, up + 5.0f, ball, 2, 255, 0, 0);
            }
        }
    }
    ui_pop(c, 0, 0, &saved);
    if (m->first > 0) {
        ac_arrow(c, p->right - 20.0f, first - 28.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + m->seen_rows < m->n) {
        ac_arrow(c, p->right - 20.0f, first + (float)m->seen_rows * step - step + 27.0f, 4.0f, 1, 0x606060u);
    }
}

/* ---- one place ---- */

/* How the Pokemon stand: large ones, small ones when there are many. */
typedef struct Cells {
    int cols, large;
    float top, w, h, across, down;
} Cells;

static Cells cells(const Page *p)
{
    const UiHabitatPage *m = p->m;
    Cells q = { 5, 0, TABS_Y + 15.0f, 54.0f, 50.0f, 60.0f, 56.0f };
    const float room = p->foot - 6.0f - q.top, wide = p->right - 4.0f - ac_edge(&p->s, q.top) - 18.0f;
    int rows;
    float k;

    if (m->n_mon <= 9) {
        const Cells large = { 3, 1, q.top, 98.0f, 82.0f, 104.0f, 88.0f };

        q = large;
    }
    rows = (m->n_mon + q.cols - 1) / q.cols;
    k = rows > 0 ? fminf(1.0f, room / ((float)rows * q.down)) : 1.0f;
    q.down *= k;
    q.h = q.down - 6.0f;
    k = fminf(1.0f, (wide + 6.0f) / ((float)q.cols * q.across));
    q.across *= k;
    q.w = q.across - 6.0f;
    return q;
}

static void slab(const Page *p, float x, float y, float w, float h, u32 top, u32 low)
{
    const FxPoint q[4] = { { x + h * AC_LEAN, y }, { x + w + h * AC_LEAN, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(p->c, q, 4, top, low, 255, 0);
}

static void draw_cell(const Page *p, const Cells *q, UiHabitatMon *o, float x, float y, int chosen)
{
    EidosUiCtx *c = p->c;
    const UiImage *const ball = o->caught ? ui_item_icon(BALL) : NULL;
    const int icon = q->large ? (q->h > 70.0f ? 8 : 6) : q->h > 42.0f ? 4 : 3;

    slab(p, x - 1.0f, y, q->w, q->h, chosen ? AC_BLACK : 0xC8C8C0u, chosen ? AC_BLACK : 0xC8C8C0u);
    slab(p, x + 0.2f, y + 1.2f, q->w - 2.4f, q->h - 2.4f, chosen ? 0x404040u : 0xFCFCF8u, chosen ? 0x202020u : 0xE4E4DCu);
    if (chosen) {
        slab(p, x - 1.0f, y, 5.0f, q->h, RED, RED);
    }
    if (o->icon != NULL) {
        const float dx = q->large ? 24.0f + (98.0f - q->w) / -2.0f : 15.0f + (54.0f - q->w) / -2.0f, k = fx_dot(c, icon);
        const float full = q->large ? 32.0f * 8.0f / 3.0f : 32.0f * 4.0f / 3.0f;

        fx_image(c, floorf(x) + dx + floorf((full - (float)o->icon->w * k) / 2.0f), y + (q->large ? -2.0f : 2.0f) + floorf((full - (float)o->icon->h * k) / 2.0f - ((q->large ? 82.0f : 50.0f) - q->h) / 2.0f),
                 o->icon, icon, 255, 0, 0);
    }
    if (ball != NULL) {
        fx_image(c, x + 4.0f, y + q->h - (q->large ? 26.0f : 22.0f), ball, q->large ? 3 : 2, 255, 0, 0);
    }
    o->spot.r.x = (int)(x + q->h * AC_LEAN);
    o->spot.r.y = (int)y;
    o->spot.r.w = (int)q->w;
    o->spot.r.h = (int)q->h;
    o->spot.lean_l = o->spot.lean_r = AC_LEAN;
}

/* What is said when everybody here is caught: up to two lines beside a large ball. */
static void draw_whole(const Page *p)
{
    EidosUiCtx *c = p->c;
    const char *t = p->m->whole, *cut = NULL, *s;
    const float right = p->right - 66.0f, all = fx_text_w(c, t, UI_FONT_LARGE, 4), y = p->foot - 80.0f;
    char line[128];

    if (ui_item_icon(BALL) != NULL) {
        fx_image(c, p->right - 54.0f, y - 8.0f, ui_item_icon(BALL), 6, 255, 0, 0);
    }
    if (all > 170.0f) {
        /* as many words as 170 dots take, all others under them */
        for (s = strpbrk(t, " \n"); s != NULL && (size_t)(s - t) < sizeof line; s = strpbrk(s + 1, " \n")) {
            snprintf(line, sizeof line, "%.*s", (int)(s - t), t);
            if (cut != NULL && fx_text_w(c, line, UI_FONT_LARGE, 4) > 170.0f) {
                break;
            }
            cut = s;
        }
    }
    if (cut == NULL) {
        ac_ink_in(c, right - all, y + 9.0f, t, 0x303030u, 4);
        return;
    }
    snprintf(line, sizeof line, "%.*s", (int)(cut - t), t);
    ac_ink_in(c, right - fx_text_w(c, line, UI_FONT_LARGE, 4), y, line, 0x303030u, 4);
    ac_ink_in(c, right - fx_text_w(c, cut + 1, UI_FONT_LARGE, 4), y + 19.0f, cut + 1, 0x303030u, 4);
}

static void draw_place(Page *p)
{
    EidosUiCtx *c = p->c;
    UiHabitatPage *m = p->m;
    const Cells q = cells(p);
    int i;

    m->mon_cols = q.cols;
    if (m->nobody[0] != '\0') {
        const float x = ac_edge(&p->s, 160.0f) + 40.0f;

        ac_ink_in(c, x, 150.0f, m->nobody, 0x606058u, ac_size_for(c, m->nobody, p->right - 4.0f - x, 4));
        return;
    }
    for (i = 0; i < m->n_mon; i++) {
        const float y = q.top + (float)(i / q.cols) * q.down;

        draw_cell(p, &q, &m->mon[i], ac_edge(&p->s, y + q.h) + 18.0f + (float)(i % q.cols) * q.across, y, i == m->cur_mon);
    }
    if (m->whole[0] != '\0' && whole_fits(p, p->under)) {
        draw_whole(p);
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
        p->s.name_up = 2;
        for (i = 0; i < UI_HAB_WAYS; i++) {
            name[i] = m->tab[i].label;
            key = fx_key_text(key, name[i]);
        }
        key = fx_key(key, &m->cur_tab, sizeof m->cur_tab);
        ac_tab_spots(&p->s, &m->in, 0.0f, UI_HAB_WAYS, name, spot);
        for (i = 0; i < UI_HAB_WAYS; i++) {
            m->tab[i].spot = spot[i];
        }
    }
    if (fx_part_begin(c, &f, "habitat paper", key, 0, 0, m->in.w, m->in.h)) {
        if (tabs) {
            ac_tabs(c, &p->s, &ac_paper, &m->in, 0.0f, UI_HAB_WAYS, name, m->cur_tab);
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
        c, m, ac_page_sheet(&m->in, PAPER_X, RED), light, (float)(m->in.safe_l + 16), (float)(m->in.w - m->in.safe_r - 8),
        (float)(m->in.h - AC_FOOT_H(m->in.large_bars)), 0.0f,
    };
    FxPart f;

    if (m->in.w < 640) {
        p.s.x += (float)(640 - m->in.w) * 0.3f;           /* a narrow window: both sides give way */
    }
    ac_page_all(&m->in, &m->panel);
    no_spots(m);
    if (fx_part_begin(c, &f, "habitat ground", fx_key(0, &light, sizeof light), 0, 0, m->in.w, m->in.h)) {
        const float w = (float)m->in.w + 20.0f, h = (float)m->in.h;
        const FxPoint all[4] = { { -20.0f, 0.0f }, { w, 0.0f }, { w, h }, { -20.0f, h } };

        ac_shape(c, all, 4, light ? 0xD0D0C8u : 0x383838u, light ? 0xC0C0B8u : 0x282828u, 255, !light);
        fx_part_end(c, &f);
    }
    if (m->step != UI_HAB_OPENING) {
        draw_map(&p);
    }
    draw_paper(&p);
    if (m->step != UI_HAB_OPENING) {
        const Cells q = cells(&p);
        const int rows = (m->n_mon + q.cols - 1) / q.cols, last = m->n_mon - (rows - 1) * q.cols;

        /* the words fit beside a last row that is at most a third full, too */
        p.under = m->n_mon > 0 ? q.top + (float)(last * 3 <= q.cols ? rows - 1 : rows) * q.down : 0.0f;
        draw_side(&p);
    }
    if (m->step == UI_HAB_PLACES) {
        draw_places(&p);
    } else if (m->step == UI_HAB_PLACE) {
        draw_place(&p);
    }
    ac_page_top(c, &m->in, &m->top, RED, RED);
    if (m->news[0] != '\0') {
        const float top = ac_say_top(&m->in, 2);
        char t[256];

        ac_join_lines(t, sizeof t, m->news);
        ui_fill(c, 0, 0, m->in.w, (int)top, UI_RAW(0x000000u), 110);
        ac_say_strip(c, &m->in, top);
        ac_text_wrapped(c, p.left, top + 9.0f, p.right - p.left - 16.0f, AC_SAY_LINE, 2, t, AC_WHITE, light, 4);
    }
    ac_hints(c, &m->in, &m->hints, RED, light);
}
