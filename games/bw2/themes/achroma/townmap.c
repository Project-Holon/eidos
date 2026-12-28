/*
 * games/bw2/themes/achroma/townmap.c -- the Town Map and Fly: the game's own
 * map under the bars, the place's words on the paper beside it.
 *
 * The paper covers a part of the map.  So the map slides: it follows the
 * pointer, and a chosen place never comes under the paper.  Under the stylus
 * it stands still, until a place too near the paper (or the canvas's end) is
 * touched; then it goes on slowly, as long as it has to.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"
#include "pages/townmap.h"
#include "sea.inc"

#define MAP_GOLD   0xF8B830u
#define PAPER_X    330.0f
#define NEAR_PAPER 61.0f        /* a chosen place stays this far from the paper, */
#define NEAR_END   40.0f        /* and this far from the canvas's other ends */
#define SEA_X      256          /* the map's own width; what the picture has beyond is only sea */

typedef struct Page {
    EidosUiCtx *c;
    UiTownMapPage *m;
    AcSheet s;
    float top, foot;            /* the bars' inner ends */
    float k;                    /* dots a map pixel takes */
    float mid_x, mid_y;         /* where the pointer stands while the map can slide */
} Page;

/* The game's map ends in the middle of the sea.  The same picture with more sea east of it: ours, put together from
 * the map's own dots (sea.inc).  A picture of another size stays as it is.
 * `again`: the page has just opened, the map may be another one at the same place. */
static const UiImage *with_sea(const UiImage *map, int again)
{
    static u8 dots[SEA_WIDE * UI_TOWNMAP_H * 4];
    static UiImage wide;
    static const u8 *made_of;
    const u8 (*from)[3] = k_sea;
    int x, y;

    if (map == NULL || map->rgba == NULL || map->w != SEA_X || map->h != UI_TOWNMAP_H) {
        return map;
    }
    if (again || made_of != map->rgba) {
        for (y = 0; y < UI_TOWNMAP_H; y++) {
            u8 *row = dots + y * SEA_WIDE * 4;

            memcpy(row, map->rgba + y * SEA_X * 4, SEA_FROM * 4);
            for (x = SEA_FROM; x < SEA_WIDE; x += (*from++)[2]) {
                memcpy(row + x * 4, map->rgba + ((*from)[1] * SEA_X + (*from)[0]) * 4, (size_t)(*from)[2] * 4u);
            }
        }
        made_of = map->rgba;
        wide.w = SEA_WIDE;
        wide.h = UI_TOWNMAP_H;
        wide.rgba = dots;
    }
    return &wide;
}

/* The map pixel that stands at (mid_x, mid_y): what stays when the map's size changes. */
static struct { float x, y; int kept; } g_mid;

static float between(float v, float lo, float hi)
{
    return v > hi ? hi : v < lo ? lo : v;
}

/* A step towards `to`, all of it when it is small. */
static float glide(float from, float to)
{
    const float d = to - from;

    return fabsf(d) < 12.0f ? to : from + d * 0.25f;
}

/* Where the map's corner stands, in dots. */
static void slide(const Page *p, float *ox, float *oy)
{
    const UiTownMapPage *m = p->m;
    const float k = p->k, low = p->foot + 4.0f - (float)UI_TOWNMAP_H * k;
    const float east = fminf(ac_edge(&p->s, p->top + 1.0f) - (float)SEA_X * k, 0.0f);
    float x, y;

    if (m->in.age == 0) {
        g_mid.kept = 0;
    }
    if (m->cursor_on || !g_mid.kept) {
        const float at_x = (float)m->view_x / 256.0f + (float)m->cursor_x * 256.0f / (float)m->zoom;
        const float at_y = (float)m->view_y / 256.0f + (float)m->cursor_y * 256.0f / (float)m->zoom;

        y = between(p->mid_y - at_y * k, low, p->top + 1.0f);
        x = between(p->mid_x - at_x * k, east, 0.0f);
        x = fminf(x, ac_edge(&p->s, y + at_y * k) - NEAR_PAPER - at_x * k);
        if (g_mid.kept) {
            x = glide(p->mid_x - g_mid.x * k, x);
            y = glide(p->mid_y - g_mid.y * k, y);
        }
    } else {
        x = p->mid_x - g_mid.x * k;
        y = between(p->mid_y - g_mid.y * k, low, p->top + 1.0f);
        if (m->there) {
            const float px = (float)m->place_x * k, py = (float)m->place_y * k;
            const float to_y = between(y, fmaxf(low, p->top + NEAR_END - py), fminf(p->top + 1.0f, p->foot - NEAR_END - py));
            const float to_x = between(x, NEAR_END - px, ac_edge(&p->s, to_y + py) - NEAR_PAPER - px);

            x += between((to_x - x) * 0.125f, -6.0f, 6.0f);
            y += between((to_y - y) * 0.125f, -6.0f, 6.0f);
        }
        x = fminf(x, 0.0f);
    }
    g_mid.x = (p->mid_x - x) / k;
    g_mid.y = (p->mid_y - y) / k;
    g_mid.kept = 1;
    *ox = x;
    *oy = y;
}

/* Four marks round a place, along the lean. */
static void corners(EidosUiCtx *c, float x, float y)
{
    const float wide = 15.0f, high = 14.0f;
    int i;

    for (i = 0; i < 4; i++) {
        const float d = i & 1 ? -1.0f : 1.0f, e = i & 2 ? -1.0f : 1.0f, end = x - d * wide, y0 = y - e * high;
        const float y1 = y0 + e * 2.0f, y2 = y0 + e * high;
        const float l = fminf(end, end + d * 20.0f), r = fmaxf(end, end + d * 20.0f);
        const float n = fminf(end, end + d * 2.4f), q = fmaxf(end, end + d * 2.4f);
        const float a = fminf(y0, y1), b = fmaxf(y0, y1), g = fminf(y0, y2), h = fmaxf(y0, y2);
        const FxPoint across[4] = {
            { l + (y - a) * AC_LEAN, a }, { r + (y - a) * AC_LEAN, a }, { r + (y - b) * AC_LEAN, b }, { l + (y - b) * AC_LEAN, b },
        };
        const FxPoint down[4] = {
            { n + (y - g) * AC_LEAN, g }, { q + (y - g) * AC_LEAN, g }, { q + (y - h) * AC_LEAN, h }, { n + (y - h) * AC_LEAN, h },
        };

        ac_shape(c, across, 4, AC_WHITE, AC_WHITE, 255, 0);
        ac_shape(c, down, 4, AC_WHITE, AC_WHITE, 255, 0);
    }
}

static u32 map_key(const UiTownMapPage *m, int x, int y, int dots)
{
    const int at[5] = { x, y, m->zoom, dots, m->in.look };
    u32 key = fx_key(fx_key(0, at, sizeof at), &m->picture, sizeof m->picture);
    int i;

    for (i = 0; i < m->n_mark; i++) {
        const UiTownMapMark *k = &m->mark[i];
        const int of[4] = { k->x, k->y, k->ox, k->oy };

        key = fx_key(fx_key(key, &k->im, sizeof k->im), of, sizeof of);
    }
    return key;
}

static void draw_map(const Page *p, int dots)
{
    EidosUiCtx *c = p->c;
    UiTownMapPage *m = p->m;
    const EidosUiRect box = { 0, (int)p->top, (int)ac_edge(&p->s, p->top) + 4, (int)(p->foot - p->top) };
    const UiImage *const own = m->picture;
    const UiImage *const sea = with_sea(own, m->in.age == 0);
    const int wide = sea != NULL ? sea->w : UI_TOWNMAP_W;
    float ox, oy;
    int x, y, at_x, at_y;
    FxPart f;

    slide(p, &ox, &oy);
    x = (int)floorf(ox + 0.5f);
    y = (int)floorf(oy + 0.5f);
    /* the view's corner that brings the map's own to (x, y) */
    ui_townmap_at(m, 0, 0, dots, 0, 0, &at_x, &at_y);
    m->map.x = x - (at_x - m->zoom * dots / 512);
    m->map.y = y - (at_y - m->zoom * dots / 512);
    m->map.dots = dots;
    if (fx_part_begin(c, &f, "map", map_key(m, x, y, dots), 0, 0, box.w, m->in.h)) {
        if (x > 0 || y > box.y || y + (int)((float)UI_TOWNMAP_H * p->k) < box.y + box.h || x + (int)((float)wide * p->k) < box.w) {
            ac_grid(c, &m->in);         /* past the map's end: the ground it lies on */
            ac_box(c, x - 2, y - 2, (int)((float)wide * p->k) + 4, (int)((float)UI_TOWNMAP_H * p->k) + 4, AC_WHITE);
            ac_box(c, x - 1, y - 1, (int)((float)wide * p->k) + 2, (int)((float)UI_TOWNMAP_H * p->k) + 2, AC_BLACK);
        }
        m->picture = sea;
        ui_townmap_draw(c, m, m->map.x, m->map.y, dots, box);
        m->picture = own;
        fx_part_end(c, &f);
    }
    if (m->cursor_on) {
        corners(c, (float)(m->map.x + m->cursor_x * dots), (float)(m->map.y + m->cursor_y * dots));
    } else if (m->there) {
        corners(c, (float)x + (float)m->place_x * p->k, (float)y + (float)m->place_y * p->k);
    }
    if (m->n_mark > 0 && !m->mark[m->n_mark - 1].grows) {       /* the player's pin stands before them */
        static UiTownMapPage pin;

        pin = *m;
        pin.picture = NULL;
        pin.n_mark = 1;
        pin.mark[0] = m->mark[m->n_mark - 1];
        ui_townmap_draw(c, &pin, m->map.x, m->map.y, dots, box);
    }
    memset(&m->map.spot, 0, sizeof m->map.spot);
    m->map.spot.r.y = (int)p->top;
    m->map.spot.r.w = (int)ac_edge(&p->s, p->top);
    m->map.spot.r.h = (int)(p->foot - p->top);
    m->map.spot.lean_r = AC_LEAN;
}

/* What the map says about the place. */
static void draw_words(const Page *p, float foot)
{
    EidosUiCtx *c = p->c;
    const UiTownMapPage *m = p->m;
    const float right = (float)(m->in.w - m->in.safe_r) - 8.0f, x = ac_floor(c, ac_edge(&p->s, 56.0f) + 18.0f);
    const AcPara words = { &p->s, 18.0f, 80.0f, right, 21.0f, 4, 4, 1, 0, 0 };
    const int thirds = ac_size_for(c, m->name, right - x, 6);
    char text[400];
    size_t n = 0;
    float y, step;
    int i;

    if (!m->there) {
        return;
    }
    ac_ink(c, &ac_paper, x, thirds == 6 ? 42.0f : 46.0f, m->name, UI_FONT_LARGE, thirds);
    text[0] = '\0';
    for (i = 0; i < m->n_line; i++) {
        const size_t l = strlen(m->line[i]);

        if (n + l + 2u > sizeof text) {
            break;
        }
        memcpy(text + n, m->line[i], l);
        n += l;
        text[n++] = '\n';
        text[n] = '\0';
    }
    if (n > 0) {
        text[n - 1] = '\0';
        ac_join_lines(text, (int)sizeof text, text);
    }
    y = 80.0f + (float)(n > 0 ? ac_para(c, &words, text) : 0) * 21.0f + 25.0f;
    /* what is there: closer together when the page's foot is near */
    step = m->n_fact > 1 ? fminf(25.0f, (foot - 11.0f - y) / (float)(m->n_fact - 1)) : 25.0f;
    for (i = 0; i < m->n_fact; i++) {
        const float my = y + (float)i * step, e = ac_edge(&p->s, my), h = fminf(21.0f, step - 1.0f);
        const AcRow row = { ac_edge(&p->s, my - h / 2.0f), my - h / 2.0f, h, 12.0f, 6.0f, 0.0f, 0.0f, 0.0f, MAP_GOLD };

        (void)ac_row(c, &row);
        ac_ink(c, &ac_paper, e + 21.0f, my - 10.0f, m->fact[i], UI_FONT_LARGE, ac_size_for(c, m->fact[i], right - e - 21.0f, 4));
    }
}

/* The paper with its words, drawn again only for another place. */
static void draw_place(const Page *p, float foot)
{
    const UiTownMapPage *m = p->m;
    u32 key = fx_key(fx_key(fx_key(0, &m->in.look, sizeof m->in.look), &m->there, sizeof m->there), &foot, sizeof foot);
    FxPart f;
    int i;

    for (i = 0; m->there && i < m->n_line; i++) {
        key = fx_key_text(key, m->line[i]);
    }
    for (i = 0; m->there && i < m->n_fact; i++) {
        key = fx_key_text(key, m->fact[i]);
    }
    if (fx_part_begin(p->c, &f, "map paper", fx_key_text(key, m->there ? m->name : ""), 0, 0, m->in.w, m->in.h)) {
        ac_sheet(p->c, &p->s, &ac_paper);
        draw_words(p, foot);
        fx_part_end(p->c, &f);
    }
}

void ac_townmap(EidosUiCtx *c, UiTownMapPage *m)
{
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, MAP_GOLD), (float)AC_BAR_H(m->in.large_bars), (float)(m->in.h - AC_FOOT_H(m->in.large_bars)),
               0.0f, 0.0f, 0.0f };
    const int fly = m->pick && m->can_fly;
    const float buttons = ac_foot_row(&m->in, 317.0f);
    UiPageTop top = m->top;
    int i, dots = 2;

    while (dots < 8 && (float)(UI_TOWNMAP_H * dots) < p.foot - p.top + 3.0f) {
        dots++;
    }
    p.k = (float)(m->zoom * dots) / 256.0f;
    p.mid_y = (float)(m->in.h + 20) / 2.0f;
    p.mid_x = ac_edge(&p.s, p.mid_y) * 0.52f;
    draw_map(&p, dots);
    draw_place(&p, fly ? buttons - 20.0f : p.foot - 4.0f);

    memset(&m->fly.spot, 0, sizeof m->fly.spot);
    memset(&m->back.spot, 0, sizeof m->back.spot);
    if (fly) {
        UiPageButton *const b[2] = { &m->fly, &m->back };

        ac_pair(c, &p.s, &m->in, buttons, b, MAP_GOLD);
    }
    for (i = 0; m->pick && i < m->hints.n; i++) {
        m->hints.hint[i].off |= !m->can_fly && strcmp(m->hints.hint[i].key, "A") == 0;
    }
    if (m->pick) {
        top.right = m->prompt;
    }
    ac_page_top(c, &m->in, &top, MAP_GOLD, MAP_GOLD);
    ac_hints(c, &m->in, &m->hints, MAP_GOLD, m->in.look == AC_LOOK_WHITE2);
    /* the mouse zooms on the key's hint (a finger's hints are buttons anyway) */
    m->zoom_button.spot = ac_hint_spot(&m->in, &m->hints, m->in.device == UI_DEV_TOUCH ? "" : "SELECT");
}
