/*
 * games/bw2/themes/achroma/pc.c -- the PC boxes: folders in a drawer.  The
 * open one lies on the page in its wallpaper, the others show their tabs
 * behind it; the party's folder stands in front, and the Pokemon chosen is
 * the sheet that comes out of the open one.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

/* Black 2's Battle Box has its tab at the row's right end; the model does not know it yet. */
#ifndef BATTLE_TAB
#define BATTLE_TAB 0
#endif

#define CYAN     0x40D8E8u
#define SHEET_X  352.0f
#define OPEN_TAB 78.0f          /* the open box's tab, and the one the cursor is on */
#define SEEN_TAB 66.0f
#define FACT_X   47.0f          /* a fact's value, from its name */
#define CARDS    4              /* boxes or wallpapers side by side */
#define DARKER   141            /* of 256: what is not chosen steps back */

enum { ONE, GROUP, ITEMS };
static const u32 k_mode[3] = { 0xF85868u, 0xF8C028u, 0x38C878u };

/* The game's six marks, a bit a dot. */
static const u8 k_mark[6][7] = {
    { 0x1C, 0x3E, 0x7F, 0x7F, 0x7F, 0x3E, 0x1C },
    { 0x00, 0x08, 0x1C, 0x1C, 0x3E, 0x3E, 0x7F },
    { 0x00, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F, 0x3F },
    { 0x36, 0x7F, 0x7F, 0x7F, 0x3E, 0x1C, 0x08 },
    { 0x08, 0x1C, 0x7F, 0x3E, 0x3E, 0x7F, 0x63 },
    { 0x08, 0x1C, 0x3E, 0x7F, 0x3E, 0x1C, 0x08 },
};

typedef struct Page {
    EidosUiCtx *c;
    UiPcPage *m;
    AcSheet s;                  /* the sheet of the Pokemon chosen */
    int light, mode;
    float top, party;           /* the open folder's upper edge, and the party's */
    float cw, ch;               /* a place */
    float squeeze;              /* the sheet's rows stand closer under large bars */
    float right;                /* where the sheet's lines end */
    int seen;                   /* the box whose tab the cursor is on, or -1 */
    int on_box;                 /* what is open is about the box, not a Pokemon */
    int on_tab;                 /* the keys are on the open box's tab */
    int filter;                 /* the filter's own pages are open */
    int listed;                 /* the drawer pulled out: every box or wallpaper */
} Page;

/* A row of the approved page (its folder begins at 48). */
static float row_at(const Page *p, float y)
{
    return floorf(p->top + (y - 48.0f) * p->squeeze);
}

static float edge(const Page *p, float y)
{
    return ac_edge(&p->s, y);
}

/* ---- wallpapers ---- */

static int in_shape(const FxPoint *q, int n, float x, float y)
{
    int i;

    for (i = 0; i < n; i++) {
        const FxPoint a = q[i], b = q[(i + 1) % n];

        if ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x) < 0.0f) {
            return 0;
        }
    }
    return 1;
}

/* A shape cut out of a wallpaper: the wallpaper's dot (ox, oy) stands at the shape's corner, `thirds` a dot.  Past its
 * end it goes on mirrored.  dark: parts of 256. */
static void wall_in(EidosUiCtx *c, const UiImage *im, u32 hue, const FxPoint *q, int n, int thirds, int ox, int oy, int dark)
{
    const int sub = fx_sub(c), k = fx_px(c, thirds);
    float x0 = q[0].x, x1 = q[0].x, y0 = q[0].y, y1 = q[0].y;
    int i, y, left, up, w, h;

    if (!fx_bounds_px(c, &left, &up, &w, &h)) {
        return;
    }
    for (i = 1; i < n; i++) {
        x0 = fminf(x0, q[i].x);
        x1 = fmaxf(x1, q[i].x);
        y0 = fminf(y0, q[i].y);
        y1 = fmaxf(y1, q[i].y);
    }
    for (y = ui_max((int)(y0 * (float)sub), up); (float)y < y1 * (float)sub && y < h; y++) {
        const float row = ((float)y + 0.5f) / (float)sub;
        const int from = (int)(x0 * (float)sub);
        int a = ui_max(from, left), b = ui_min((int)ceilf(x1 * (float)sub), w), sy;

        while (a < b && !in_shape(q, n, ((float)a + 0.5f) / (float)sub, row)) {
            a++;
        }
        while (b > a && !in_shape(q, n, ((float)b - 0.5f) / (float)sub, row)) {
            b--;
        }
        if (im == NULL || im->rgba == NULL) {
            fx_run_px(c, a, b, y, ac_mix(hue, 0x101018u, (float)dark / 256.0f), 255);
            continue;
        }
        sy = 41 + oy + (y - (int)(y0 * (float)sub)) / k;
        sy = sy > 150 ? ui_max(301 - sy, 11) : sy;
        while (a < b) {
            const int dot = (a - from) / k, end = ui_min(from + (dot + 1) * k, b), o = (ox + dot) % 306;
            const u8 *v = im->rgba + (sy * im->w + 7 + (o < 153 ? o : 305 - o)) * 4;

            fx_run_px(c, a, end, y, ac_mix((u32)v[0] << 16 | (u32)v[1] << 8 | v[2], 0x101018u, (float)dark / 256.0f), 255);
            a = end;
        }
    }
}

/* ---- the drawer ---- */

enum { TAB_REST, TAB_EMPTY, TAB_FOUND, TAB_OPEN };

/* A folder's tab: its left side leans as every edge here, its right one falls back.  lit: the keys are on it.
   Returns its words' middle. */
static float tab(EidosUiCtx *c, const UiPcBox *b, float x0, float x1, float y0, float y1, int how, int light, int lit)
{
    const float h = y1 - y0, l = h * AC_LEAN;
    const u32 rim = lit ? k_mode[0] : how == TAB_OPEN ? (light ? AC_INK : AC_WHITE) : 0x909090u;
    const FxPoint o[4] = { { x0 + l, y0 }, { x1, y0 }, { x1 + h * 0.5f, y1 }, { x0, y1 } };
    const FxPoint m[4] = { { x0 + l + 1.0f, y0 + 1.0f }, { x1 - 0.5f, y0 + 1.0f }, { x1 + h * 0.5f - 1.3f, y1 }, { x0 + 1.4f, y1 } };
    const FxPoint w[4] = { { x0 + l + 2.4f, y0 + 2.4f }, { x1 - 1.2f, y0 + 2.4f }, { x1 + h * 0.5f - 2.8f, y1 }, { x0 + 2.8f, y1 } };

    ac_shape(c, o, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(c, m, 4, rim, rim, 255, 0);
    if (b != NULL) {
        wall_in(c, b->wall, b->hue, w, 4, how == TAB_OPEN ? 5 : 3, how == TAB_OPEN ? 10 : 40, how == TAB_OPEN ? 20 : 30,
                how == TAB_OPEN || how == TAB_FOUND ? 0 : how == TAB_REST ? 72 : 169);
    } else {
        ac_shape(c, w, 4, light ? 0xD8D8D0u : 0x383838u, light ? 0xE8E8E0u : 0x282828u, 255, 1);
    }
    return (x0 + x1 + h * 0.43f) / 2.0f;
}

static void tab_word(EidosUiCtx *c, float mid, float y, const char *utf8, u32 rgb, int light, int thirds)
{
    ac_text(c, mid - fx_text_w(c, utf8, UI_FONT_LARGE, thirds) / 2.0f, y, utf8, rgb, light, UI_FONT_LARGE, thirds);
}

static float open_width(const EidosUiCtx *c, const UiPcPage *m)
{
    return fmaxf(OPEN_TAB, fx_text_w(c, m->boxes[m->box].name, UI_FONT_LARGE, 4) + 24.0f);
}

static void tab_places(const Page *p, float x[UI_PC_BOXES + 1])
{
    const UiPcPage *m = p->m;
    const float open = open_width(p->c, m), all = (float)m->in.w - (BATTLE_TAB ? 104.3f : 24.0f);
    const float rest = (all - open - (p->seen >= 0 ? SEEN_TAB : 0.0f)) / (float)ui_max(1, m->n_box - 1 - (p->seen >= 0));
    int i;

    x[0] = 4.0f;
    for (i = 0; i < m->n_box; i++) {
        x[i + 1] = x[i] + (i == m->box ? open : i == p->seen ? SEEN_TAB : fminf(rest, OPEN_TAB));
    }
}

static void draw_tabs(const Page *p, const float *x)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const float w = (float)m->in.w, t = p->top;
    const FxPoint back[4] = { { 0.0f, t - 108.0f }, { w, t - 108.0f }, { w, t + 12.0f }, { 0.0f, t + 12.0f } };
    const FxPoint l0[4] = { { 0.0f, t - 2.0f }, { w, t - 2.0f }, { w, t }, { 0.0f, t } };
    const FxPoint l1[4] = { { 0.0f, t - 1.0f }, { w, t - 1.0f }, { w, t + 1.0f }, { 0.0f, t + 1.0f } };
    const u32 rim = p->light ? AC_INK : AC_WHITE;
    char s[12];
    int i;

    ac_shape(c, back, 4, p->light ? 0xC0C0B8u : 0x282828u, p->light ? 0xA8A8A0u : 0x181818u, 255, 1);
    if (BATTLE_TAB) {
        const char *const word = ui_tr("BATTLE BOX");

        tab_word(c, tab(c, NULL, w - 92.0f, w - 14.0f, t - 20.0f, t + 2.0f, TAB_REST, p->light, 0), t - 16.0f, word, AC_WHITE, p->light, 3);
    }
    for (i = m->n_box - 1; i >= 0; i--) {
        if (i != m->box && i != p->seen) {
            const int used = m->filter.shows ? !m->boxes[i].miss : m->boxes[i].n > 0;
            const int how = !used ? TAB_EMPTY : m->filter.shows ? TAB_FOUND : TAB_REST;

            snprintf(s, sizeof s, "%d", i + 1);
            tab_word(c, tab(c, &m->boxes[i], x[i], x[i + 1] + 2.0f, t - 17.0f, t + 2.0f, how, p->light, 0), t - 16.0f, s,
                     used ? AC_WHITE : 0x909090u, 0, 3);
        }
    }
    ac_shape(c, l0, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(c, l1, 4, rim, rim, 255, 0);
}

static void draw_front_tabs(const Page *p, const float *x)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    UiPcBox b = m->boxes[m->box];
    float mid;

    b.wall = m->wall;
    mid = tab(c, &b, x[m->box], x[m->box + 1], p->top - 21.0f, p->top + 2.0f, TAB_OPEN, p->light, p->on_tab);
    tab_word(c, mid, p->top - 18.0f, b.name, AC_WHITE, 0, 4);
    if (p->seen >= 0) {
        const UiPcBox *q = &m->boxes[p->seen];

        (void)tab(c, q, x[p->seen] - 3.0f, x[p->seen + 1] + 3.0f, p->top - 21.0f, p->top + 2.0f, TAB_OPEN, p->light, 0);
        tab_word(c, (x[p->seen] + x[p->seen + 1] + 10.0f) / 2.0f, p->top - 15.0f, q->name, AC_WHITE, 0, 3);
    }
}

static void tab_spots(const Page *p, const float *x)
{
    UiPcPage *m = p->m;
    const int y = AC_BAR_H(m->in.large_bars) + 1;
    int i;

    for (i = 0; i < m->n_box; i++) {
        UiSpot s = { { (int)x[i] + 5, y, (int)(x[i + 1] - x[i]), (int)p->top - y }, 0.0f, 0.0f, 0 };

        if (i == m->box) {
            m->name = s;        /* a press on the open one opens the box's own menu */
        } else {
            m->boxes[i].spot = s;
        }
    }
}

/* ---- the drawer pulled out ---- */

static int n_cards(const UiPcPage *m)
{
    int n = 0;

    if (m->open == UI_PC_BOXLIST) {
        return m->n_box;
    }
    while (n < m->n_row && n < UI_PC_BOXES && (m->row[n].wall != NULL || n < m->n_row - 1)) {
        n++;                    /* the last entry is the way out */
    }
    return n;
}

#define BOX_ROWS 2              /* 6: the cards of 8 boxes are as low as those of 24 */

/* A card's height with the gap under it: the rows fill the drawer, with the 8 boxes of a new game too. */
static float card_h(const Page *p)
{
    const int rows = ((p->m->open == UI_PC_BOXLIST ? p->m->n_box : UI_PC_BOXES) + CARDS - 1) / CARDS;

    return (p->party - p->top - 1.6f) / (float)ui_max(BOX_ROWS, rows);
}

/* A word on a ground that is dark or light in both versions. */
static void word_on(EidosUiCtx *c, float x, float y, const char *utf8, int dark, u32 rgb)
{
    fx_text(c, floorf(x), floorf(y), utf8, rgb != 0 ? rgb : dark ? AC_INK : AC_WHITE, dark ? 0xB8B8B0 : (s32)AC_BLACK, UI_FONT_LARGE, 3);
}

static void draw_file(const Page *p, int i, int on)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const int papers = m->open == UI_PC_WALLPAPERS, dark = on != p->light;
    const UiPcBox *b = &m->boxes[i];
    const float h = card_h(p);
    const float y = p->top + 3.0f + (float)(i / CARDS) * h, wide = (edge(p, y + h - 3.0f) - 19.0f) / (float)CARDS;
    const float x0 = 5.0f + (float)(i % CARDS) * wide, x1 = x0 + wide - 5.0f, z = y + h - 5.0f, d = (h - 5.0f) * AC_LEAN;
    const float a = y + h - 21.0f, da = (z - 2.0f - a) * AC_LEAN;
    const FxPoint under[4] = { { x0 + d + 2.0f, y + 2.0f }, { x1 + d + 2.0f, y + 2.0f }, { x1 + 2.0f, z + 2.0f }, { x0 + 2.0f, z + 2.0f } };
    const FxPoint o[4] = { { x0 + d, y }, { x1 + d, y }, { x1, z }, { x0, z } };
    const FxPoint q[4] = { { x0 + d + 1.6f, y + 2.0f }, { x1 + d - 2.6f, y + 2.0f }, { x1 - 1.6f, z - 2.0f }, { x0 + 2.6f, z - 2.0f } };
    const FxPoint foot[4] = { { x0 + 2.6f + da, a }, { x1 - 1.6f + da, a }, { x1 - 1.6f, z - 2.0f }, { x0 + 2.6f, z - 2.0f } };
    const u32 rim = on ? k_mode[ONE] : AC_BLACK, ground = dark ? 0xF0F0E8u : AC_INK;
    const char *const name = papers ? m->row[i].label : b->name;

    ac_shape(c, under, 4, 0x101018u, 0x101018u, 89, 0);
    ac_shape(c, o, 4, rim, rim, 255, 0);
    wall_in(c, papers ? m->row[i].wall : b->wall, papers ? 0x808088u : b->hue, q, 4, 4, 30, 20, 0);
    ac_shape(c, foot, 4, ground, ground, 255, 0);
    fx_clip_right(c, x1 - (papers ? 2.0f : 22.0f), a, 0.0f, 0.0f);
    word_on(c, x0 + 9.0f, a, name, dark, papers && m->row[i].marked ? (dark ? 0x0030F0u : 0x40F0F8u) : 0);
    fx_clip_open(c);
    if (!papers) {
        char t[12];

        snprintf(t, sizeof t, "%d", b->n);
        word_on(c, x1 - 5.0f - (float)ui_text_w(t, UI_FONT_LARGE), a, t, dark,
                b->n >= UI_PC_PARTY ? (dark ? 0xC02020u : 0xF8C028u) : b->n > 0 ? 0 : dark ? 0x909088u : 0x808080u);
    }
    if (!papers && b->miss && !on) {
        ac_shape(c, q, 4, 0x101018u, 0x101018u, 153, 0);
    }
}

static void draw_files(const Page *p)
{
    UiPcPage *m = p->m;
    const int papers = m->open == UI_PC_WALLPAPERS, n = n_cards(m), cur = papers ? m->row_cur : m->box_cur;
    int i;

    for (i = 0; i < n; i++) {
        const float h = card_h(p), y = p->top + 3.0f + (float)(i / CARDS) * h;
        const float wide = (edge(p, y + h - 3.0f) - 19.0f) / (float)CARDS;
        const UiSpot s = { { (int)(5.0f + (float)(i % CARDS) * wide + (h - 5.0f) * AC_LEAN), (int)y, (int)wide, (int)h }, AC_LEAN, AC_LEAN, 0 };

        if (papers) {
            m->row[i].spot = s;
        } else {
            m->boxes[i].file = s;
        }
    }
    if (cur >= 0 && cur < n) {
        draw_file(p, cur, 1);
    }
    m->across_rows = m->across_boxes = CARDS;
}

/* ---- the open folder ---- */

/* Where a place's picture stands. */
static void place_at(const Page *p, int i, float *x, float *y)
{
    const EidosUiCtx *c = p->c;

    if (i >= UI_PC_PARTY) {
        *x = ac_floor(c, (float)(i - UI_PC_PARTY) * ((float)p->m->in.w - 7.0f) / 6.0f + 7.0f);
        *y = p->party + 1.0f;
        return;
    }
    *x = ac_floor(c, 6.0f + (float)(i % 6) * p->cw + (p->cw - 53.3f) / 2.0f);
    *y = ac_floor(c, p->top + 2.0f + (float)(i / 6) * p->ch + (p->ch - 53.3f) / 2.0f - 5.0f);
}

static int size_at(int i)
{
    return i >= UI_PC_PARTY ? 4 : 5;
}

/* The place under the cursor or the hand, -1: none. */
static int lit_place(const Page *p)
{
    const UiPcPage *m = p->m;
    const int at = m->hand.on ? m->hand.over : m->at_lit && m->at < UI_PC_PLACES ? m->at : m->chosen;

    return p->on_box || (!m->hand.on && p->seen >= 0) || at < 0 || at >= UI_PC_PLACES ? -1 : at;
}

/* A frame two dots thick round places a to b of the box. */
static void frame(const Page *p, int a, int b, u32 rgb)
{
    EidosUiCtx *c = p->c;
    const float sub = (float)fx_sub(c);
    const int x0 = (int)((6.0f + (float)(a % 6) * p->cw + 1.0f) * sub), x1 = (int)ceilf((6.0f + (float)(b % 6 + 1) * p->cw - 1.0f) * sub);
    const int y0 = (int)((p->top + 3.0f + (float)(a / 6) * p->ch) * sub), y1 = (int)ceilf((p->top + 2.0f + (float)(b / 6 + 1) * p->ch) * sub);
    const int k = 2 * fx_sub(c);
    int y;

    for (y = y0; y < y1; y++) {
        if (y < y0 + k || y >= y1 - k) {
            fx_run_px(c, x0, x1, y, rgb, 255);
        } else {
            fx_run_px(c, x0, x0 + k, y, rgb, 255);
            fx_run_px(c, x1 - k, x1, y, rgb, 255);
        }
    }
}

/* Its places' corners, when more than one is picked together. */
static int group_box(const UiPcPage *m, int *a, int *b)
{
    int i, x0 = 6, x1 = -1, y0 = 5, y1 = -1;

    for (i = 0; i < m->n_group; i++) {
        const int at = m->group[i].place;

        if (at >= 0 && at < UI_PC_PARTY) {
            x0 = ui_min(x0, at % 6);
            x1 = ui_max(x1, at % 6);
            y0 = ui_min(y0, at / 6);
            y1 = ui_max(y1, at / 6);
        }
    }
    *a = y0 * 6 + x0;
    *b = y1 * 6 + x1;
    return x1 >= 0;
}

static void draw_places(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const int lit = lit_place(p), back = m->open != UI_PC_LOOK && !p->on_box && !p->filter, items = p->mode == ITEMS;
    int i, a, b;

    for (i = 0; i < UI_PC_PARTY; i++) {
        const UiPcPlace *q = &m->place[i];
        float x, y;

        place_at(p, i, &x, &y);
        if (q->icon != NULL) {
            fx_image(c, x, y, q->icon, 5, 255, 0x182018u, q->miss || ((back || (items && q->item == NULL)) && i != lit) ? DARKER : 0);
        } else if (m->hand.on && !m->hand.item && m->hand.from == i && m->hand.icon != NULL) {
            fx_image(c, x, y, m->hand.icon, 5, 71, 0x101018u, 256);
        }
        if (items && q->icon != NULL && q->item != NULL && !(m->hand.item && m->hand.from == i)) {
            fx_image(c, x + 30.0f, y + 27.0f, q->item, 3, 255, 0, 0);
        }
    }
    if (m->n_group > 0 && group_box(m, &a, &b)) {
        frame(p, a, b, k_mode[GROUP]);
    } else if (lit >= 0 && lit < UI_PC_PARTY) {
        frame(p, lit, lit, m->hand.bad ? 0x909090u : k_mode[p->mode]);
    }
}

static void draw_hand(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const int over = m->hand.over, thirds = m->hand.item ? 4 : over >= UI_PC_PARTY && !m->hand.follows ? 4 : 5;
    float x, y;

    if (!m->hand.on || m->hand.icon == NULL) {
        return;
    }
    if (over >= 0 && over < UI_PC_PLACES) {
        const int taken = m->place[over].icon != NULL;

        place_at(p, over, &x, &y);
        if (m->hand.item) {
            x += 9.0f;
            y += 2.0f;
        } else {
            fx_image(c, x + 3.0f, y + 4.0f, m->hand.icon, size_at(over), 89, 0x101018u, 256);
            x += taken ? 12.0f : -2.0f;
            y -= taken ? 20.0f : 11.0f;
        }
    } else if (!m->hand.follows) {
        return;
    }
    if (m->hand.follows) {      /* above the finger */
        x = (float)m->hand.x - (float)m->hand.icon->w * fx_dot(c, thirds) / 2.0f;
        y = (float)m->hand.y - (float)m->hand.icon->h * fx_dot(c, thirds) * 0.8f;
    }
    fx_image(c, x, y, m->hand.icon, thirds, 255, 0x182018u, m->hand.bad ? 100 : 0);
}

/* ---- the sheet ---- */

static void mark(EidosUiCtx *c, float x, float y, int i, u32 rgb, int thirds)
{
    const int k = fx_px(c, thirds), sub = fx_sub(c), px = (int)(x * (float)sub), py = (int)(y * (float)sub);
    int a, b, j;

    for (b = 0; b < 7; b++) {
        for (a = 0; a < 7; a++) {
            for (j = 0; j < k && (k_mark[i][b] >> a & 1) != 0; j++) {
                fx_run_px(c, px + a * k, px + (a + 1) * k, py + b * k + j, rgb, 255);
            }
        }
    }
}

/* A picture that stands on the sheet with its own shadow, its middle at x, its feet at `foot`. */
static void stands(EidosUiCtx *c, const UiImage *im, float x, float foot, int thirds)
{
    const int k = fx_px(c, thirds), sub = fx_sub(c), ground = (int)(foot * (float)sub);
    int x0 = 999, x1 = -1, y1 = -1, i, j, n, left;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
#define SOLID(x, y) (im->rgba[((y) * im->w + (x)) * 4 + 3] != 0)
    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            if (SOLID(i, j)) {
                x0 = ui_min(x0, i);
                x1 = ui_max(x1, i);
                y1 = j;
            }
        }
    }
    left = (int)(x * (float)sub) - (x0 + x1 + 1) * k / 2;
    for (j = y1; j >= 0; j -= 4) {      /* laid flat: a quarter of its height, leaning to the right */
        const int up = (y1 - j) * k, over = left + up * 5 / 8 / k * k, y = ground - up / 4 - k;

        for (i = 0; i < im->w; i++) {
            for (n = 0; n < k && SOLID(i, j); n++) {
                fx_run_px(c, over + i * k, over + (i + 1) * k, y + n, 0x000008u, 71);
            }
        }
    }
#undef SOLID
    fx_image(c, (float)left / (float)sub, (float)(ground - (y1 + 1) * k) / (float)sub, im, thirds, 255, 0, 0);
}

static void sheet_line(const Page *p, float y, float mid, const char *utf8, float right, int thirds)
{
    const float x = edge(p, mid) + 14.0f;

    ac_ink(p->c, &ac_paper, x, y, utf8, UI_FONT_LARGE, ac_size_for(p->c, utf8, right - x, thirds));
}

static void sheet_words(const Page *p, float y, const char *utf8, int max)
{
    const AcPara q = { &p->s, 14.0f, y, p->right - 8.0f, 20.0f, max, 4, 1, 0, 0 };

    (void)ac_para(p->c, &q, utf8);
}

/* A name in large letters. */
static void sheet_name(const Page *p, const char *name, int gender)
{
    EidosUiCtx *c = p->c;
    const float x = edge(p, row_at(p, 72.0f)) + 14.0f, y = row_at(p, 56.0f);
    const int thirds = ac_size_for(c, name, p->right - x - (gender < 2 ? 18.0f : 0.0f), 6);
    const UiImage *im = gender < 2 ? ac_picture(gender == 0 ? "sex-male" : "sex-female") : NULL;

    ac_ink(c, &ac_paper, thirds == 6 ? floorf(x) : x, y + (thirds == 6 ? 0.0f : 6.0f), name, UI_FONT_LARGE, thirds);
    if (im != NULL) {
        fx_image(c, floorf(x + fx_text_w(c, name, UI_FONT_LARGE, thirds) + 7.0f), y + 6.0f, im, 3, 255, 0, 0);
    }
}

static void sheet_head(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const float x = edge(p, row_at(p, 94.0f)) + 14.0f, y = row_at(p, 84.0f);

    sheet_name(p, m->who.name, m->who.gender);
    if (!m->who.egg) {
        const float at = floorf(x) + fmaxf(48.0f, fx_text_w(c, m->who.level, UI_FONT_LARGE, 4) + 6.0f);

        ac_ink(c, &ac_paper, x, y, m->who.level, UI_FONT_LARGE, 4);
        ac_type(c, at, y + 4.0f, m->who.type[0]);
        if (m->who.type[1] != m->who.type[0]) {
            ac_type(c, at + 35.0f, y + 4.0f, m->who.type[1]);
        }
    }
}

/* The Pokemon on the sheet; an Egg has its own picture. */
static void sheet_mon(const Page *p, float foot)
{
    const float x = (float)p->m->in.w - 66.0f;

    if (p->m->who.egg) {
        (void)fx_mon(p->c, x, foot, 650, 0, 2, 0, 0, 4, 0, 0, NULL);
    } else {
        stands(p->c, p->m->who.picture, x, foot, 4);
    }
}

static void sheet_facts(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const char *const name[3] = { m->label.nature, m->label.ability, m->label.item };
    const char *const value[3] = { m->who.nature, m->who.ability, m->who.item };
    const float foot = p->party - 24.0f;
    float at = FACT_X;
    int i;

    if (m->who.egg) {
        sheet_mon(p, foot);
        return;
    }
    for (i = 0; i < 3; i++) {
        at = fmaxf(at, (float)ui_text_w(name[i], UI_FONT_LARGE) + 5.0f);
    }
    for (i = 0; i < 3; i++) {
        const float y = row_at(p, 105.0f + (float)i * 16.0f), x = edge(p, y + 8.0f) + 14.0f;

        if (i % 2 == 0) {
            const FxPoint q[4] = { { x - 4.0f + 9.0f * AC_LEAN, y - 2.0f }, { p->right, y - 2.0f }, { p->right, y + 14.0f },
                                   { x - 4.0f - 9.0f * AC_LEAN, y + 14.0f } };

            ac_shape(c, q, 4, 0, 0, 18, 0);
        }
        ac_ink(c, &ac_paper, x, y, name[i], UI_FONT_LARGE, 3);
        ac_ink(c, &ac_paper, x + at, y, value[i], UI_FONT_LARGE, 3);
    }
    for (i = 0; i < 4; i++) {
        const float y = row_at(p, 172.0f + (float)i * 17.0f);

        ac_ink(c, &ac_paper, edge(p, y + 8.0f) + 14.0f, y, m->who.move[i], UI_FONT_LARGE, 3);
    }
    for (i = 0; i < 6; i++) {
        const float y = row_at(p, 245.0f);

        mark(c, edge(p, y + 5.0f) + 14.0f + (float)i * 15.0f, y, i, (m->who.marks >> i & 1) != 0 ? 0x2060D0u : 0xB0B0A8u, 4);
    }
    sheet_line(p, row_at(p, 265.0f), row_at(p, 270.0f), m->who.met, p->right, 3);
    sheet_mon(p, foot);
}

static void sheet_sign(const Page *p, float x, float y, int gender)
{
    const UiImage *im = gender < 2 ? ac_picture(gender == 0 ? "sex-male" : "sex-female") : NULL;

    if (im != NULL) {
        fx_image(p->c, floorf(x), y, im, 3, 255, 0, 0);
    }
}

/* An item: the one the Pokemon chosen holds, or the one in the hand and where it would go. */
static void sheet_item(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const int held = !m->hand.on;
    const float y = row_at(p, 88.0f), x = edge(p, y + 10.0f) + 14.0f;
    const AcPara q = { &p->s, 14.0f, row_at(p, 214.0f), p->right - 8.0f, 15.0f, 4, 3, 1, 0, 0 };
    const char *const line = held ? m->who.name : m->words;
    const int thirds = ac_size_for(c, line, p->right - x - 16.0f, 4);

    sheet_name(p, held ? m->who.item : m->hand.name, 2);
    ac_ink(c, &ac_paper, x, y, line, UI_FONT_LARGE, thirds);
    if (held) {
        sheet_sign(p, x + fx_text_w(c, line, UI_FONT_LARGE, thirds) + 7.0f, y + 4.0f, m->who.gender);
    }
    fx_image(c, ac_floor(c, edge(p, row_at(p, 150.0f)) + 64.0f), row_at(p, 112.0f), held ? m->who.item_picture : m->hand.icon, 9, 255, 0, 0);
    (void)ac_para(c, &q, held ? m->who.item_text : m->hand.text);
}

/* The Pokemon that are picked together: a row for each, or their pictures when they are many. */
static void sheet_group(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    char t[48];
    int i;

    snprintf(t, sizeof t, ui_tr("%d Pok\xC3\xA9mon"), m->n_group);
    ac_ink(c, &ac_paper, floorf(edge(p, row_at(p, 70.0f)) + 14.0f), row_at(p, 56.0f), t, UI_FONT_LARGE, 6);
    for (i = 0; i < m->n_group; i++) {
        const int at = m->group[i].place, row = i / 6;
        const float y = row_at(p, 106.0f + (float)i * 30.0f);
        float x;

        if (m->n_group > 6) {
            x = edge(p, row_at(p, 112.0f + (float)row * 32.0f)) + 14.0f + (float)(i % 6) * 31.0f;
            fx_image(c, floorf(x), row_at(p, 92.0f + (float)row * 32.0f), m->group[i].icon, 3, 255, 0, 0);
            continue;
        }
        (void)ac_list_row(c, &p->s, &m->in, y, 27.0f, 46.0f, 0.0f, k_mode[GROUP], NULL);
        ac_fit(c, edge(p, y), y, y, 46.0f, 8.0f, m->group[i].icon);
        x = edge(p, y) + 54.0f;
        ac_ink(c, &ac_paper, x, y - 10.0f, m->group[i].name, UI_FONT_LARGE, 4);
        if (at >= 0 && at < UI_PC_PARTY) {
            sheet_sign(p, x + fx_text_w(c, m->group[i].name, UI_FONT_LARGE, 4) + 7.0f, y - 6.0f, m->place[at].gender);
        }
        if (at >= 0 && at < UI_PC_PARTY && m->place[at].level > 0) {
            snprintf(t, sizeof t, ui_tr("Lv.%d"), m->place[at].level);
            ac_ink_right(c, p->right - 4.0f, y - 10.0f, t, 4);
        }
    }
}

/* What is in a box, small, on its wallpaper. */
static void sheet_peek(const Page *p, int box, const UiImage *wall, float y0)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const float cw = 27.52f, ch = 23.04f, h = ch * 5.0f + 8.0f, w = cw * 6.0f + 6.0f, d = h * AC_LEAN;
    const float x0 = edge(p, y0 + 123.0f) + 14.0f;
    const FxPoint o[4] = { { x0 + d - 2.0f, y0 - 2.0f }, { x0 + d + w + 2.6f, y0 - 2.0f }, { x0 + w + 2.0f, y0 + h + 2.0f }, { x0 - 2.6f, y0 + h + 2.0f } };
    const FxPoint q[4] = { { x0 + d, y0 }, { x0 + d + w, y0 }, { x0 + w, y0 + h }, { x0, y0 + h } };
    int i;

    ac_shape(c, o, 4, AC_BLACK, AC_BLACK, 255, 0);
    wall_in(c, wall, m->boxes[box].hue, q, 4, 5, 1, 1, 0);
    for (i = 0; i < UI_PC_PARTY; i++) {
        const UiImage *im = box == m->box ? m->place[i].icon : m->peek[i];
        const float row = (float)(i / 6);

        if (im != NULL) {
            fx_image(c, ac_floor(c, x0 + d - (row + 0.6f) * ch * AC_LEAN + 1.0f + (float)(i % 6) * cw), ac_floor(c, y0 - 2.0f + row * ch), im, 3,
                     255, 0, 0);
        }
    }
}

static void sheet_box(const Page *p, int box)
{
    const UiPcBox *b = &p->m->boxes[box];
    char t[16];

    sheet_name(p, b->name, 2);
    snprintf(t, sizeof t, "%d/%d", b->n, UI_PC_PARTY);
    sheet_line(p, row_at(p, 84.0f), row_at(p, 94.0f), t, p->right, 4);
}

/* A small one, 22 dots high; its place is a little larger. */
static void plate(const Page *p, float l, float r, float y, const char *label, u32 rgb, int lit, int off, UiSpot *spot)
{
    const UiSpot s = { { (int)(l + 11.0f * AC_LEAN) - 4, (int)y - 1, (int)(r - l) + 8, 24 }, AC_LEAN, AC_LEAN, 0 };
    AcCard k = { 0 };

    k.x0 = l;
    k.x1 = r;
    k.y = y;
    k.h = 22.0f;
    k.cap = 5.0f;
    k.cap_rgb = rgb;
    k.paint = lit ? AC_CHOSEN : AC_REST;
    k.light = p->light;
    ac_card(p->c, &k, &ac_paper);
    tab_word(p->c, (l + r) / 2.0f + 3.0f, y + 4.0f, label, off ? 0x909090u : AC_WHITE, p->light && !lit, 3);
    *spot = s;
}

/* A button of the sheet, i of them side by side. */
static void button(const Page *p, int i, float my, float w, float h, const char *label, int lit, int off, UiSpot *spot)
{
    EidosUiCtx *c = p->c;
    const float x = edge(p, my) + 12.0f + (float)i * (w + 6.0f);
    const int thirds = ac_size_for(c, label, w - 24.0f, 4);
    AcCard k = { 0 };
    const UiSpot s = { { (int)(x + h / 2.0f * AC_LEAN), (int)(my - h / 2.0f), (int)w, (int)h }, AC_LEAN, AC_LEAN, 0 };

    k.x0 = x;
    k.x1 = x + w;
    k.y = my - h / 2.0f;
    k.h = h;
    k.cap = 7.0f;
    k.cap_rgb = CYAN;
    k.paint = lit ? AC_CHOSEN : AC_REST;
    k.light = p->light;
    ac_card(c, &k, &ac_paper);
    ac_text(c, x + w / 2.0f + 3.0f - fx_text_w(c, label, UI_FONT_LARGE, thirds) / 2.0f, my - (thirds == 4 ? 9.0f : 7.0f), label, off ? 0x909090u : AC_WHITE,
            p->light && !lit, UI_FONT_LARGE, thirds);
    *spot = s;
}

/* The menu's rows, from row `y0` on. */
static void sheet_rows(const Page *p, float y0)
{
    EidosUiCtx *c = p->c;
    UiPcPage *m = p->m;
    const float room = p->party - 18.0f - y0;
    const float fits = m->n_row > 1 ? floorf(room / (float)(m->n_row - 1)) : 30.0f, step = fminf(30.0f, fmaxf(21.0f, fits));
    const int seen = ui_min(m->n_row, 1 + (int)(room / step)), first = ui_clamp(m->row_first, 0, m->n_row - seen);
    int i;

    for (i = first; i < first + seen; i++) {
        const UiPcRow *r = &m->row[i];
        const float my = y0 + (float)(i - first) * step, h = fminf(27.0f, step - 3.0f), x = edge(p, my) + 26.0f;
        const int on = i == m->row_cur, thirds = ac_size_for(c, r->label, p->right - x, 4);
        const float end = ac_list_row(c, &p->s, &m->in, my, h, 14.0f, on ? AC_RUN(m->open_age) : 0.0f, CYAN, &m->row[i].spot);
        const float y = my - (thirds == 4 ? 10.0f : 7.0f);

        if (r->off) {
            ac_text(c, x, y, r->label, on ? 0x909090u : 0x909088u, !on, UI_FONT_LARGE, thirds);
        } else {
            ac_row_text(c, &ac_paper, end, my, x, y, r->label, thirds);
        }
    }
    if (seen < m->n_row) {
        const float x = p->right - 8.0f;

        ac_arrow(c, x, y0 - 16.0f, 4.0f, 0, first > 0 ? 0x606060u : 0xC0C0B8u);
        ac_arrow(c, x, y0 + (float)(seen - 1) * step + 13.0f, 4.0f, 1, first + seen < m->n_row ? 0x606060u : 0xC0C0B8u);
        m->rows_seen = seen;
    }
}

static void sheet_marks(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiPcPage *m = p->m;
    int i;

    sheet_line(p, row_at(p, 106.0f), row_at(p, 112.0f), m->words, p->right, 4);
    for (i = 0; i < 6; i++) {
        const float y = row_at(p, 154.0f + (float)(i / 3) * 50.0f), x = edge(p, y) + 16.0f + (float)(i % 3) * 56.0f;
        const UiSpot s = { { (int)(x + 22.0f * AC_LEAN), (int)y - 22, 52, 44 }, AC_LEAN, AC_LEAN, 0 };
        AcCard k = { 0 };

        k.x0 = x;
        k.x1 = x + 52.0f;
        k.y = y - 22.0f;
        k.h = 44.0f;
        k.paint = i == m->mark_cur ? AC_CHOSEN : AC_REST;
        k.light = p->light;
        ac_card(c, &k, &ac_paper);
        mark(c, x + 14.0f, y - 12.0f, i, (m->marks >> i & 1) != 0 ? 0x40B0F8u : 0x9C9C94u, 10);
        m->mark[i].spot = s;
    }
    for (i = 6; i < UI_PC_MARKS; i++) {
        button(p, i - 6, row_at(p, 250.0f), 92.0f, 28.0f, m->mark[i].label, i == m->mark_cur, m->mark[i].off, &m->mark[i].spot);
    }
}

/* The filter: a row for each condition, then ON and RESET. */
static void sheet_filter(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiPcPage *m = p->m;
    float at = 92.0f;
    int i;

    sheet_name(p, m->filter.found_brief, 2);
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        at = fmaxf(at, (float)ui_text_w(m->filter.row[i].label, UI_FONT_LARGE) + 36.0f);
    }
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        UiPcCondition *r = &m->filter.row[i];
        const float my = row_at(p, 94.0f + (float)i * 22.0f), x = edge(p, my);
        const int on = i == m->filter.cur;
        const float end = ac_list_row(c, &p->s, &m->in, my, 21.0f, 14.0f, on ? 1.0f : 0.0f, CYAN, &r->spot);

        ac_row_text(c, &ac_paper, end, my, x + 26.0f, my - 7.0f, r->label, 3);
        if (on) {
            ac_text(c, x + at, my - 7.0f, r->value, r->set ? 0x40F0F8u : 0x909090u, 0, UI_FONT_LARGE, 3);
        } else {
            ac_ink_in(c, x + at, my - 7.0f, r->value, r->set ? 0x0030F0u : 0x909088u, 3);
        }
    }
    button(p, 0, row_at(p, 255.0f), 86.0f, 24.0f, m->filter.turn.label, m->filter.cur == UI_PC_TURN, m->filter.turn.off, &m->filter.turn.spot);
    button(p, 1, row_at(p, 255.0f), 86.0f, 24.0f, m->filter.reset.label, m->filter.cur == UI_PC_RESET, m->filter.reset.off, &m->filter.reset.spot);
}

/* What a condition can be: small cards in rows, the list slides. */
static void sheet_choices(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiPcPage *m = p->m;
    const int cols = m->choice.letters ? 6 : m->choice.of == UI_PC_BY_GENDER || m->choice.of == UI_PC_BY_ITEM ? 1 : m->choice.of == UI_PC_BY_MARK ? 3 : 2;
    const float y0 = row_at(p, 82.0f) + 42.0f, room = p->party - 26.0f - y0;
    const int rows = ui_min(1 + (int)(room / 22.0f), UI_PC_CHOICES / cols), all = (m->choice.n + cols - 1) / cols;
    const AcPara note = { &p->s, 14.0f, row_at(p, 82.0f), p->right - 8.0f, 15.0f, 2, 3, 1, 0, 0 };
    int i;

    sheet_line(p, row_at(p, 58.0f), row_at(p, 68.0f), m->choice.ask, p->right, 4);
    (void)ac_para(c, &note, m->choice.note[0] != '\0' ? m->choice.note : m->choice.what);
    for (i = 0; i < rows * cols && m->choice.first + i < m->choice.n; i++) {
        UiPcChoice *r = &m->choice.row[i];
        const float my = y0 + (float)(i / cols) * 22.0f, left = edge(p, my) + 14.0f, wide = (p->right - 12.0f - left) / (float)cols;
        const int at = m->choice.first + i, on = at == m->choice.cur, light = p->light && !on;
        const int symbol = m->choice.of == UI_PC_BY_MARK && at > 0 && at <= 6;
        const u32 ink = r->off ? 0x808080u : r->set ? 0x40F0F8u : AC_WHITE;
        const UiSpot s = { { (int)(left + (float)(i % cols) * wide + 11.0f * AC_LEAN), (int)my - 11, (int)wide, 22 }, AC_LEAN, AC_LEAN, 0 };
        AcCard k = { 0 };
        float mid;

        k.x0 = left + (float)(i % cols) * wide;
        k.x1 = k.x0 + wide - 3.0f;
        k.y = my - 10.0f;
        k.h = 20.0f;
        k.cap = 5.0f;
        k.cap_rgb = r->type != UI_NO_VALUE ? ac_type_rgb(r->type) : r->set ? CYAN : 0x808080u;
        k.paint = on ? AC_CHOSEN : AC_REST;
        k.light = p->light;
        ac_card(c, &k, &ac_paper);
        mid = (k.x0 + k.x1) / 2.0f + 2.0f;
        if (symbol) {
            mark(c, mid - 7.0f, my - 7.0f, at - 1, r->set ? 0x40B0F8u : 0x9C9C94u, 6);
        } else {
            const int font = (float)ui_text_w(r->label, UI_FONT_LARGE) > wide - 16.0f ? UI_FONT_SMALL : UI_FONT_LARGE;

            ac_text(c, mid - (float)ui_text_w(r->label, font) / 2.0f, my - 7.0f, r->label, ink, light, font, 3);
        }
        r->spot = s;
    }
    m->choice.across = cols;
    m->choice.seen = rows * cols;
    m->choice.paged = 0;
    if (all > rows) {
        const int first = m->choice.first / cols;

        ac_arrow(c, p->right - 5.0f, y0 - 6.0f, 4.0f, 0, first > 0 ? 0x606060u : 0xC0C0B8u);
        ac_arrow(c, p->right - 5.0f, y0 + (float)(rows - 1) * 22.0f + 4.0f, 4.0f, 1, first + rows < all ? 0x606060u : 0xC0C0B8u);
    }
}

static void draw_sheet(const Page *p)
{
    UiPcPage *m = p->m;
    int i;

    if (m->open == UI_PC_BOXLIST) {
        const int at = ui_clamp(m->box_cur, 0, ui_max(0, m->n_box - 1));

        sheet_box(p, at);
        sheet_peek(p, at, m->boxes[at].wall, row_at(p, 112.0f));
        sheet_line(p, row_at(p, 248.0f), row_at(p, 258.0f), m->words, p->right, 4);
    } else if (m->open == UI_PC_WALLPAPERS) {
        const int n = n_cards(m), on = m->row_cur < n;

        sheet_name(p, on ? m->row[ui_max(0, m->row_cur)].label : m->boxes[m->box].name, 2);
        sheet_peek(p, m->box, on ? m->row[ui_max(0, m->row_cur)].wall : m->boxes[m->box].wall, row_at(p, 108.0f));
        if (n < m->n_row) {     /* the way out, beside the words */
            const float w = fmaxf(52.0f, (float)ui_text_w(m->row[n].label, UI_FONT_LARGE) + 22.0f);

            sheet_line(p, row_at(p, 248.0f), row_at(p, 258.0f), m->words, p->right - w - 10.0f, 4);
            plate(p, p->right - w - 6.0f, p->right - 6.0f, row_at(p, 247.0f), m->row[n].label, CYAN, !on, m->row[n].off, &m->row[n].spot);
        } else {
            sheet_line(p, row_at(p, 248.0f), row_at(p, 258.0f), m->words, p->right, 4);
        }
    } else if (m->open == UI_PC_FILTER) {
        sheet_filter(p);
    } else if (m->open == UI_PC_CHOICE) {
        sheet_choices(p);
    } else if (m->open == UI_PC_MARK) {
        sheet_head(p);
        sheet_marks(p);
    } else if (m->open == UI_PC_MENU || (m->open == UI_PC_ASK && m->n_row > 2)) {
        const int asks = m->open == UI_PC_ASK;

        if (p->on_box) {
            sheet_box(p, m->box);
            {
                const char *const wall = m->boxes[m->box].wall_name;
                const float x = p->right - 12.0f - fx_text_w(p->c, wall, UI_FONT_LARGE, 4);

                ac_ink_in(p->c, x, row_at(p, 84.0f), wall, 0x606060u, 4);
            }
        } else {
            sheet_head(p);
        }
        if (asks) {
            sheet_words(p, row_at(p, 106.0f), m->words, 2);
        }
        sheet_rows(p, row_at(p, asks ? 164.0f : 118.0f));
    } else if (m->open == UI_PC_ASK) {
        sheet_head(p);
        sheet_words(p, row_at(p, 108.0f), m->words, 3);
        sheet_mon(p, row_at(p, 222.0f));
        for (i = 0; i < m->n_row; i++) {
            button(p, i, row_at(p, 250.0f), 92.0f, 30.0f, m->row[i].label, i == m->row_cur, m->row[i].off, &m->row[i].spot);
        }
    } else if (p->seen >= 0) {
        sheet_box(p, p->seen);
        sheet_peek(p, p->seen, m->boxes[p->seen].wall, row_at(p, 112.0f));
    } else if (m->n_group > 0) {
        sheet_group(p);
    } else if (m->hand.on && m->hand.item && !m->words_bad) {
        sheet_item(p);
    } else if (!m->who.there || p->on_box) {
        sheet_box(p, m->box);
        sheet_words(p, row_at(p, 116.0f), m->hand.on ? "" : m->words, 5);
    } else if (m->words[0] != '\0' && (m->words_bad || !m->hand.on)) {
        sheet_head(p);
        sheet_words(p, row_at(p, 116.0f), m->words, 5);
        sheet_mon(p, p->party - 24.0f);
    } else if (p->mode == ITEMS && m->who.item_picture != NULL) {
        sheet_item(p);
    } else {
        sheet_head(p);
        sheet_facts(p);
    }
}

/* ONE, GROUP, ITEMS on the sheet's edge. */
static void draw_tools(const Page *p)
{
    UiPcPage *m = p->m;
    int i;

    for (i = 0; i < m->n_tool && i < 3; i++) {
        const float y = p->top + 7.0f + (float)i * 24.0f, r = edge(p, y + 9.0f) - 5.0f;
        const float w = fmaxf(52.0f, (float)ui_text_w(m->tool[i].label, UI_FONT_LARGE) + 22.0f);

        plate(p, r - w, r, y, m->tool[i].label, k_mode[i], i == m->tool_cur, m->tool[i].off, &m->tool[i].spot);
    }
    if (m->filter.on) {         /* a tap on it opens the filter */
        const float y = p->top + 7.0f + (float)i * 24.0f, r = edge(p, y + 9.0f) - 5.0f;
        const float w = fmaxf(52.0f, (float)ui_text_w(m->filter.sign.label, UI_FONT_LARGE) + 22.0f);

        plate(p, r - w, r, y, m->filter.sign.label, CYAN, 1, m->filter.sign.off, &m->filter.sign.spot);
    }
}

/* ---- the party's folder ---- */

static void draw_party_ground(const Page *p)
{
    EidosUiCtx *c = p->c;
    const float w = (float)p->m->in.w, y = p->party;
    const float step = (w - 7.0f) / 6.0f;
    const u32 line = p->light ? 0x909088u : 0x585858u;
    AcSheet s = { 0 };
    int i;

    s.x = -90.0f;
    s.y = y;
    s.foot = 360;
    s.light = p->light;
    s.edge = AC_WHITE;
    ac_sheet(c, &s, &ac_paper);
    tab_word(c, tab(c, NULL, w - 66.0f, w - 18.0f, y - 14.0f, y + 2.0f, TAB_REST, p->light, 0), y - 13.0f, ui_tr("PARTY"), AC_WHITE, p->light, 3);
    for (i = 1; i < 6; i++) {
        const float x = (float)i * step + 2.0f;
        const FxPoint q[4] = { { x + 18.0f, y + 5.0f }, { x + 19.0f, y + 5.0f }, { x + 1.0f, y + 53.0f }, { x, y + 53.0f } };

        ac_shape(c, q, 4, line, line, 255, 0);
    }
}

static void draw_party(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiPcPage *m = p->m;
    const float step = ((float)m->in.w - 7.0f) / 6.0f, y = p->party;
    const int lit = lit_place(p), items = p->mode == ITEMS;
    int i;

    for (i = 0; i < 6; i++) {
        UiPcPlace *q = &m->place[UI_PC_PARTY + i];
        const float x = (float)i * step + 2.0f, d = 46.0f * AC_LEAN;
        const int on = lit == UI_PC_PARTY + i, away = m->hand.on && !m->hand.item && m->hand.from == UI_PC_PARTY + i, dark = on && !p->light;
        const UiSpot s = { { (int)(x + d) + 1, (int)y + 2, (int)step, 52 }, AC_LEAN, AC_LEAN, 0 };
        char t[16];

        q->spot = s;
        if (on) {
            const u32 rim = m->hand.bad ? 0x909090u : k_mode[p->mode], face = p->light ? AC_INK : 0xF0F0E8u;
            const FxPoint o[4] = { { x + d + 1.0f, y + 6.0f }, { x + step - 0.5f + d, y + 6.0f }, { x + step - 0.5f, y + 52.0f }, { x + 1.0f, y + 52.0f } };
            const FxPoint k[4] = { { x + d + 3.0f, y + 8.0f }, { x + step - 3.5f + d, y + 8.0f }, { x + step - 2.9f, y + 50.0f }, { x + 3.6f, y + 50.0f } };

            ac_shape(c, o, 4, rim, rim, 255, 0);
            ac_shape(c, k, 4, face, face, 255, 0);
        }
        if (away && m->hand.icon != NULL) {
            fx_image(c, x + 5.0f, y + 1.0f, m->hand.icon, 4, 153, 0x606060u, 256);
        }
        if (q->icon == NULL) {
            continue;
        }
        fx_image(c, ac_floor(c, x + 5.0f), y + 1.0f, q->icon, 4, 255, 0x101018u, q->miss ? 128 : 0);
        if (items && q->item != NULL && !(m->hand.item && m->hand.from == UI_PC_PARTY + i)) {
            fx_image(c, x + 24.0f, y + 22.0f, q->item, 3, 255, 0, 0);
        }
        {
            const int font = (float)ui_text_w(q->name, UI_FONT_LARGE) > step - 38.0f ? UI_FONT_SMALL : UI_FONT_LARGE;
            const u32 ink = dark ? AC_INK : AC_WHITE;
            const s32 sh = dark ? 0xB8B8B0 : (s32)AC_BLACK;

            snprintf(t, sizeof t, ui_tr("Lv.%d"), q->level);
            if (on) {
                fx_text(c, floorf(x + 48.0f), y + 13.0f, q->name, ink, sh, font, 3);
                fx_text(c, floorf(x + 46.0f), y + 30.0f, q->level > 0 ? t : "", ink, sh, UI_FONT_LARGE, 3);
            } else {
                ac_text(c, x + 48.0f, y + 13.0f, q->name, q->miss ? 0x909090u : AC_WHITE, p->light, font, 3);
                ac_text(c, x + 46.0f, y + 30.0f, q->level > 0 ? t : "", q->miss ? 0x808080u : 0xB8C0C8u, p->light, UI_FONT_LARGE, 3);
            }
        }
    }
}

/* ---- the page ---- */

static u32 ground_key(const Page *p)
{
    const UiPcPage *m = p->m;
    const int v[9] = { p->light, m->in.large_bars, m->box, m->n_box, p->seen, p->on_tab, p->listed ? m->open : 0, m->n_row, m->filter.shows };
    u32 key = fx_key(fx_key(0, v, sizeof v), &m->wall, sizeof m->wall);
    int i;

    for (i = 0; i < m->n_box; i++) {
        key = fx_key(fx_key_text(key, m->boxes[i].name), &m->boxes[i].wall, sizeof m->boxes[i].wall);
        key = fx_key(fx_key(key, &m->boxes[i].n, sizeof m->boxes[i].n), &m->boxes[i].miss, sizeof m->boxes[i].miss);
    }
    for (i = 0; m->open == UI_PC_WALLPAPERS && i < m->n_row; i++) {
        key = fx_key(fx_key_text(key, m->row[i].label), &m->row[i].wall, sizeof m->row[i].wall);
        key = fx_key(key, &m->row[i].marked, sizeof m->row[i].marked);
    }
    return key;
}

static void draw_ground(const Page *p, const float *x)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const float w = (float)m->in.w;
    const FxPoint q[4] = { { 0.0f, p->top + 1.0f }, { w, p->top + 1.0f }, { w, p->party + 4.0f }, { 0.0f, p->party + 4.0f } };
    int i;

    draw_tabs(p, x);
    if (p->listed) {
        const int n = n_cards(m);

        ac_shape(c, q, 4, p->light ? 0xD0D0C8u : 0x383838u, p->light ? 0xBCBCB4u : 0x242424u, 255, 1);
        draw_front_tabs(p, x);
        for (i = 0; i < n; i++) {
            draw_file(p, i, 0);
        }
        return;
    }
    wall_in(c, m->wall, m->boxes[m->box].hue, q, 4, 10, 1, 20, 0);
    draw_front_tabs(p, x);
}

void ac_pc(EidosUiCtx *c, UiPcPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const int at_box = m->at >= UI_PC_AT_BOX && m->at < UI_PC_AT_BOX + m->n_box ? m->at - UI_PC_AT_BOX : -1;
    float x[UI_PC_BOXES + 1];
    char where[48];
    Page p = { 0 };
    FxPart f;
    u32 key;
    int i;

    m->box = ui_clamp(m->box, 0, UI_PC_BOXES - 1);
    p.c = c;
    p.m = m;
    p.light = light;
    p.mode = m->hand.on && m->hand.item ? ITEMS : m->n_tool > 0 ? ui_clamp(m->tool_cur, ONE, ITEMS) : ONE;
    p.s = ac_page_sheet(&m->in, SHEET_X, CYAN);
    p.top = (float)(AC_BAR_H(m->in.large_bars) + 27);
    p.party = (float)(m->in.h - AC_FOOT_H(m->in.large_bars) - 54);
    p.s.y = p.top + 1.0f;
    p.cw = fminf(62.0f + (float)(m->in.w - 640) / 6.0f, (edge(&p, p.party) - 6.0f) / 6.0f);
    p.ch = (p.party - p.top - 1.0f) / 5.0f;
    p.squeeze = fminf(1.0f, (p.party - p.top) / 238.0f);
    p.right = (float)(m->in.w - m->in.safe_r - 6);
    p.listed = m->open == UI_PC_BOXLIST || m->open == UI_PC_WALLPAPERS;
    p.seen = m->open == UI_PC_LOOK && m->at_lit && at_box != m->box ? at_box : -1;
    p.on_box = m->open == UI_PC_WALLPAPERS || (m->open != UI_PC_BOXLIST && !m->hand.on && (m->open != UI_PC_LOOK || m->at_lit)
                                               && ((m->at >= UI_PC_AT_PREV && m->at <= UI_PC_AT_NEXT) || at_box == m->box));
    p.filter = m->open == UI_PC_FILTER || m->open == UI_PC_CHOICE;
    p.on_box = p.on_box && !p.filter;
    p.on_tab = m->open == UI_PC_LOOK && m->at_lit && ((m->at >= UI_PC_AT_PREV && m->at <= UI_PC_AT_NEXT) || at_box == m->box);
    m->across_rows = m->across_boxes = m->rows_seen = 0;
    tab_places(&p, x);
    key = ground_key(&p);
    if (fx_part_begin(c, &f, "pc ground", key, 0, 0, m->in.w, m->in.h)) {
        draw_ground(&p, x);
        fx_part_end(c, &f);
    }
    if (p.listed) {
        draw_files(&p);
        ac_page_all(&m->in, &m->panel);
    } else {
        draw_places(&p);
        for (i = 0; i < UI_PC_PARTY; i++) {
            const UiSpot s = { { (int)(6.0f + (float)(i % 6) * p.cw), (int)(p.top + 2.0f + (float)(i / 6) * p.ch), (int)p.cw, (int)p.ch }, 0.0f, 0.0f, 0 };

            m->place[i].spot = s;
        }
        tab_spots(&p, x);
        m->grid.r.y = (int)p.top;
        m->grid.r.w = (int)edge(&p, p.party);
        m->grid.r.h = (int)(p.party - p.top);
        if (m->open != UI_PC_LOOK) {
            m->panel.r.x = (int)edge(&p, p.top);
            m->panel.r.y = (int)p.top;
            m->panel.r.w = m->in.w - m->panel.r.x;
            m->panel.r.h = (int)(p.party - p.top);
            m->panel.lean_l = AC_LEAN;
        }
    }
    key = fx_key(fx_key(0, &light, sizeof light), &m->in.large_bars, sizeof m->in.large_bars);
    if (fx_part_begin(c, &f, "pc sheets", key, 0, 0, m->in.w, m->in.h)) {
        ac_sheet(c, &p.s, &ac_paper);
        draw_party_ground(&p);
        fx_part_end(c, &f);
    }
    if (!p.listed && !p.filter) {
        draw_tools(&p);
    }
    draw_sheet(&p);
    draw_party(&p);
    if (!p.listed) {
        draw_hand(&p);
    }
    if (m->top.right == NULL || m->top.right[0] == '\0') {
        snprintf(where, sizeof where, ui_tr("Box %d/%d"), (m->open == UI_PC_BOXLIST ? m->box_cur : p.seen >= 0 ? p.seen : m->box) + 1, m->n_box);
        m->top.right = where;
    }
    ac_page_top(c, &m->in, &m->top, CYAN, CYAN);
    m->top.right = "";
    ac_hints(c, &m->in, &m->hints, CYAN, light);
}
