/*
 * engine/ui/pages/bw_battle.c -- the battle's Bag and the party's list with
 * its menu.  No window over the fight: they stand where the theme's FIGHT
 * menu stands, and the plates and both sides' Pokemon stay in sight
 * (UiThemePages.battle_lists).  Harmonia: dark tiles with a coloured edge in
 * the corner, the words in the message's place.  Plasma: leaning plates on
 * the band, which has a step up beside the player's own plate.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../ui_lang.h"

#define AT(x)  ((x) * FP)         /* rx_slab's edges */
#define PALE   0xF8F8F8u
#define SHADE  0x101014
#define COUNT  0xC8C8D0u
#define NONE   0x88888Fu
#define WELL   0x40D028u        /* the edge of a Pokemon that can fight, and of one that cannot */
#define DOWN_  0xD03030u
#define INK_ON(lit)    ((lit) ? RX_INK : PALE)
#define SHADE_ON(lit)  ((lit) ? (s32)RX_INK_SH : SHADE)

static const UiSpot k_nowhere;

static void spots_clear(UiBattle *m)
{
    int i;

    for (i = 0; i < UI_BATTLE_ROWS; i++) {
        m->row[i].spot = m->mon[i].spot = k_nowhere;
    }
    for (i = 0; i < 4; i++) {
        m->lasts[i].spot = k_nowhere;
    }
    m->last.spot = m->back = m->prev = m->next = k_nowhere;
}

static void small(EidosUiCtx *c, int x, int y, const char *s, u32 rgb, s32 shadow)
{
    bw_text_small(c, x, y, ui_text_w(s, UI_FONT_SMALL), s, rgb, shadow, 0);
}

static void small_right(EidosUiCtx *c, int right, int y, const char *s, u32 rgb, s32 shadow)
{
    small(c, right - ui_text_w(s, UI_FONT_SMALL), y, s, rgb, shadow);
}

/* "x7" as the plain arrangement writes it. */
static const char *count_of(const UiBattleRow *r, char *t, size_t n)
{
    if (r->right == NULL || r->right[0] != 'x') {
        return r->right != NULL ? r->right : "";
    }
    snprintf(t, n, "\xC3\x97%s", r->right + 1);
    return t;
}

/* The rows of a picture that hold something. */
static void ink_rows(const UiImage *im, int *first, int *last)
{
    int x, y;

    *first = im->h;
    *last = -1;
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4u + 3u] > 127) {
                *first = ui_min(*first, y);
                *last = y;
                break;
            }
        }
    }
}

/* A picture whose ink has its middle at (cx, cy), k times as large; dim: one that cannot fight. */
static void ink_middle(EidosUiCtx *c, int cx, int cy, const UiImage *im, int k)
{
    int x, y, x0 = im->w, x1 = -1, y0, y1;

    ink_rows(im, &y0, &y1);
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (im->rgba[((size_t)y * (size_t)im->w + (size_t)x) * 4u + 3u] > 127) {
                x0 = ui_min(x0, x);
                x1 = ui_max(x1, x);
            }
        }
    }
    ui_image(c, cx - (x0 + x1 + 1) * k / 2, cy - (y0 + y1 + 1) * k / 2, im, k);
}

/* One that has fainted shows through. */
static void icon_faint(EidosUiCtx *c, int x, int y, const UiImage *im, int faint)
{
    int i, j;

    if (!faint) {
        ui_image(c, x, y, im, 1);
        return;
    }
    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            const u8 *p = im->rgba + ((size_t)j * (size_t)im->w + (size_t)i) * 4u;

            if (p[3] != 0) {
                bw_box(c, x + i, y + j, 1, 1, (u32)p[0] << 16 | (u32)p[1] << 8 | p[2], 95);
            }
        }
    }
}

static void hp_bar(EidosUiCtx *c, int x, int y, int w, int hp, int max)
{
    const u32 rgb = hp * 5 <= max ? 0xF04030u : hp * 2 <= max ? 0xF0B820u : 0x18C020u;
    int fill = max > 0 ? hp * (w - 2) / max : 0;

    fill = hp > 0 && fill < 1 ? 1 : fill;
    bw_box(c, x, y, w, 4, SHADE, 255);
    bw_box(c, x + 1, y + 1, w - 2, 2, 0x404048u, 255);
    if (fill > 0) {
        bw_box(c, x + 1, y + 1, fill, 2, rgb, 255);
        bw_box(c, x + 1, y + 1, fill, 1, rx_mix(rgb, 0xFFFFFFu, 45, 100), 255);
    }
}

static int fits(const UiPageMon *p, int max)
{
    return !p->egg && max > 0;
}

/* The words in the smaller type, three lines or, closer, four: the fourth is `last` wide at most. */
typedef struct Lines {
    EidosUiCtx *c;
    int x, y, step, left, last;
} Lines;

static void lines_line(void *user, const char *start, int len)
{
    Lines *l = (Lines *)user;
    char line[200];

    if (l->left-- > 0) {
        snprintf(line, sizeof line, "%.*s", len, start);
        bw_text_small(l->c, l->x, l->y, l->left == 0 ? l->last : 400, line, 0xE8E8F0u, SHADE, 0);
        l->y += l->step;
    }
}

static void small_words(EidosUiCtx *c, int x, int y, int w, int last, const char *s)
{
    Lines l = { c, x, y, ui_wrap(s, w, UI_FONT_SMALL, NULL, NULL) > 3 ? 11 : 13, 4, last };

    (void)ui_wrap(s, w, UI_FONT_SMALL, lines_line, &l);
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

#define H_YELLOW 0xF0B820u
#define H_SIDE   12             /* free at both sides                          */
#define H_BLOCK  304            /* the corner's two columns, 150 each          */
#define NO_EDGE  1u             /* a tile without a coloured edge              */

/* theme_harmonia.c's battle tile: dark with a grid and a light corner, white when chosen, its edge in a colour. */
static void h_tile(EidosUiCtx *c, int x, int y, int w, int h, u32 edge, int lit, int a)
{
    int i, j;

    bw_box(c, x + 2, y + 2, w, h, 0, a * 60 / 255);
    bw_box(c, x, y, w, h, RX_OUTLINE, a);
    if (lit) {
        rx_slab(c, y, h, AT(x + 1), AT(x + 1), AT(x + w - 1), AT(x + w - 1), 1, h - 1, 0, 0, RX_WHITE, RX_WHITE_LO, a);
    } else {
        bw_box(c, x + 1, y + 1, w - 2, h - 2, 0x4E4E4Eu, a);
        bw_box(c, x + 2, y + 2, w - 3, h - 3, 0x161616u, a);
        rx_slab(c, y, h, AT(x + 2), AT(x + 2), AT(x + w - 2), AT(x + w - 2), 2, h - 2, 0, 0, 0x303030u, 0x1E1E1Eu, a);
        rx_slab(c, y, h, AT(x + w * 45 / 100 + LEAN(h)), AT(x + w * 45 / 100 + 4 * LEAN(h)), AT(x + w - 2), AT(x + w - 2), 2, h - 2,
                0, 0, 0xFFFFFFu, 0xFFFFFFu, a * 18 / 255);
        for (j = y + 4; j < y + h - 3; j += 4) {
            for (i = x + 5; i < x + w - 3; i += 4) {
                bw_box(c, i, j, 1, 1, 0, a * 90 / 255);
            }
        }
    }
    if (edge != NO_EDGE) {
        bw_box(c, x + 1, y + 1, 3, h - 2, edge, a);
        bw_box(c, x + 1, y + 1, 3, 1, rx_mix(edge, 0xFFFFFFu, 55, 100), a);
    }
}

static void h_button(EidosUiCtx *c, int x, int y, int w, int h, const char *s, int lit, UiSpot *spot)
{
    h_tile(c, x, y, w, h, NO_EDGE, lit, 255);
    bw_text_small(c, x + 1, y + ui_text_y(h, UI_FONT_SMALL), w, s, INK_ON(lit), SHADE_ON(lit), 1);
    *spot = bw_spot(x, y, w, h);
}

/* A picture in a row, cut where the row ends. */
static void h_icon(EidosUiCtx *c, const UiImage *im, int cx, int y, int h, int up, int faint)
{
    EidosUiRect clip;

    if (im != NULL) {
        ui_push(c, 0, 0, &clip);
        ui_clip(c, cx - 17, y + 1, 34, h - 2);
        icon_faint(c, cx - im->w / 2, y + (h - im->h) / 2 - up, im, faint);
        ui_pop(c, 0, 0, &clip);
    }
}

/* BACK over the words' end, with the pages before it. */
static void h_back(EidosUiCtx *c, UiBattle *m, int right, int y)
{
    char n[24];

    h_button(c, right - 40, y, 40, 15, ui_tr("BACK"), m->back_hover, &m->back);
    if (m->state == UI_BTL_ITEMS && m->pages > 1) {
        const int x = right - 82;

        h_tile(c, x, y, 39, 15, NO_EDGE, 0, 255);
        bw_arrow(c, x + 5, y + 3, -1, PALE);
        bw_arrow(c, x + 29, y + 3, 1, PALE);
        snprintf(n, sizeof n, "%d/%d", m->page + 1, m->pages);
        bw_text_small(c, x, y + ui_text_y(15, UI_FONT_SMALL), 39, n, PALE, SHADE, 1);
        m->prev = bw_spot(x, y, 19, 15);
        m->next = bw_spot(x + 19, y, 20, 15);
    }
}

/* The items used last, the newest beside the pockets; the one the cursor is on has its name. */
static void h_lasts(EidosUiCtx *c, UiBattle *m, int x, int right, int y)
{
    const int open = ui_clamp(m->last_cur, 0, 3), wide = ui_min(right - x - 120, 260);
    char t[24];
    int i;

    if (m->n_last == 0) {
        bw_box(c, x, y, right - x, 56, SHADE, 170);
        small(c, x + 10, y + 7, m->last_label, NONE, SHADE);
        bw_text_in(c, x + 10, y + 24, right - x - 20, ui_tr("No item used yet"), NONE, SHADE, 0);
        return;
    }
    x = right;
    for (i = 0; i < m->n_last; i++) {
        UiBattleRow *r = &m->lasts[i];
        const int w = i == open ? wide - 4 : 36, lit = m->cur == m->n_row && i == open;
        const char *n = count_of(r, t, sizeof t);

        x -= w;
        h_tile(c, x, y, w, 56, H_YELLOW, lit, 255);
        if (i == open) {
            small(c, x + 12, y + 4, m->last_label, lit ? 0x906808u : H_YELLOW, SHADE_ON(lit));
            if (r->icon != NULL) {
                ui_image(c, x + 8, y + 20, r->icon, 1);
            }
            bw_text_in(c, x + 44, y + 28, w - 78, r->words, INK_ON(lit), SHADE_ON(lit), 0);
            bw_text_right(c, x + w - 8, y + 28, n, lit ? 0x404048u : COUNT, -1);
        } else {
            if (r->icon != NULL) {
                ui_image(c, x + 20 - r->icon->w / 2, y + 6, r->icon, 1);
            }
            small_right(c, x + 32, y + 42, n, COUNT, -1);
        }
        r->spot = bw_spot(x, y, w, 56);
        x -= 4;
    }
}

/* An item with its count, a row of the corner's two columns. */
static void h_item(EidosUiCtx *c, UiBattleRow *r, int x, int y, int lit)
{
    char t[24];

    h_tile(c, x, y, 150, 26, r->empty ? 0x606068u : H_YELLOW, lit, r->empty ? 150 : 255);
    if (r->empty) {
        return;
    }
    h_icon(c, r->icon, x + 19, y, 26, 0, 0);
    bw_text_in(c, x + 36, y + ui_text_y(26, UI_FONT_LARGE), 82, r->words, INK_ON(lit), SHADE_ON(lit), 0);
    bw_text_right(c, x + 144, y + ui_text_y(26, UI_FONT_LARGE), count_of(r, t, sizeof t), lit ? 0x404048u : COUNT, -1);
    r->spot = bw_spot(x, y, 150, 26);
}

void harmonia_battle_bag(EidosUiCtx *c, UiBattle *m)
{
    const int foot = bw_foot(c, &m->in), base = foot - 7, right = m->in.w - H_SIDE, x = right - H_BLOCK, end = x - 8;
    char n[24];
    int i;

    spots_clear(m);
    if (m->state == UI_BTL_POCKETS) {
        h_back(c, m, end, base - 74);
        h_lasts(c, m, H_SIDE, end, base - 56);
        for (i = 0; i < m->n_row; i++) {
            const int y = base - 86 + 22 * i, lit = i == m->cur;

            h_tile(c, x, y, H_BLOCK, 20, H_YELLOW, lit, 255);
            h_icon(c, m->row[i].icon, x + 20, y, 20, 0, 0);
            bw_text_in(c, x + 40, y + ui_text_y(20, UI_FONT_LARGE), H_BLOCK - 80, m->row[i].words, INK_ON(lit), SHADE_ON(lit), 0);
            snprintf(n, sizeof n, "%d", m->pocket_n[i]);
            bw_text_right(c, x + 294, y + ui_text_y(20, UI_FONT_LARGE), n, lit ? 0x606068u : COUNT, -1);
            m->row[i].spot = bw_spot(x, y - 1, H_BLOCK, 22);
        }
    } else {
        h_tile(c, H_SIDE, base - 56, end - H_SIDE, 56, NO_EDGE, 0, 240);
        bw_words(c, H_SIDE + 10, base - 52, end - H_SIDE - 16, 17, 0, 3, m->info.about, 0xF0F0F0u, SHADE);
        if (m->state == UI_BTL_ITEMS) {
            h_back(c, m, end, base - 74);
            for (i = 0; i < m->n_row; i++) {
                h_item(c, &m->row[i], x + 154 * (i & 1), base - 86 + 30 * (i >> 1), i == m->cur);
            }
        } else {
            h_tile(c, x, base - 86, H_BLOCK, 56, H_YELLOW, 0, 255);
            if (m->info.icon != NULL) {
                ink_middle(c, x + 34, base - 58, m->info.icon, 2);
            }
            bw_text_in(c, x + 66, base - 86 + ui_text_y(56, UI_FONT_LARGE), 186, m->info.name, PALE, SHADE, 0);
            snprintf(n, sizeof n, "\xC3\x97%d", m->info.count);
            bw_text_right(c, x + 294, base - 86 + ui_text_y(56, UI_FONT_LARGE), n, COUNT, -1);
            for (i = 0; i < m->n_row; i++) {
                const int bx = x + 154 * i, lit = i == m->cur;

                h_tile(c, bx, base - 26, 150, 26, i == 0 ? H_YELLOW : 0x8C8C94u, lit, 255);
                bw_text_in(c, bx + 6, base - 26 + ui_text_y(26, UI_FONT_LARGE), 140, m->row[i].words, INK_ON(lit), SHADE_ON(lit), 1);
                m->row[i].spot = bw_spot(bx, base - 26, 150, 26);
            }
        }
    }
    m->foot_h = m->in.h - foot;
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* What the game asks, or why it cannot be: two lines at most over the menu, three without it. */
static void asks(EidosUiCtx *c, const UiBattle *m, int x, int y, int w, int max)
{
    bw_words(c, x, y, w, 17, 0, max, m->say.words, PALE, SHADE);
}

static void h_mon(EidosUiCtx *c, UiPageMon *p, int x, int y, int lit, int mark)
{
    const int badge = p->status != UI_NO_VALUE ? 28 : 0, off = p->species == 0, down = !p->egg && p->hp <= 0;
    const u32 ink = down ? 0xA8A8B0u : INK_ON(lit);
    char t[32];

    h_tile(c, x, y, 150, 26, off ? 0x606068u : down ? DOWN_ : WELL, lit, off ? 150 : 255);
    if (off) {
        return;
    }
    h_icon(c, p->icon, x + 19, y, 26, 3, down);
    if (p->held != 0 && !p->egg) {
        ui_held_mark(c, x + 19 - 16, y - 6, p->held);
    }
    bw_text_in(c, x + 36, y + 1, 82, p->name, ink, SHADE_ON(lit), 0);
    p->spot = bw_spot(x, y, 150, 26);
    if (mark == 2) {
        ui_cursor_corners(c, x, y, 150, 26, UI_CYAN);
    }
    if (!fits(p, p->maxhp)) {
        return;
    }
    if (p->gender < 2) {
        ui_gender(c, x + 38 + ui_min(82, ui_text_w(p->name, UI_FONT_LARGE)), y + 1, p->gender, UI_FONT_LARGE);
    }
    snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), p->level);
    small_right(c, x + 145, y + 4, t, lit ? 0x606068u : RX_ACCENT, -1);
    if (badge != 0) {
        ui_status_badge(c, x + 36, y + 14, p->status);
    }
    hp_bar(c, x + 36 + badge, y + 18, 66 - badge, p->hp, p->maxhp);
    snprintf(t, sizeof t, "%d/%d", p->hp, p->maxhp);
    small_right(c, x + 145, y + 15, t, down ? 0xF08070u : INK_ON(lit), -1);
}

/* The one the list is about: under the cursor, the menu's, or the one that is being moved. */
static int is_lit(const UiBattle *m, int i)
{
    return m->mon_mark[i] == 3 || (m->state == UI_BTL_PARTY_MENU ? i == m->chosen : i == m->cur);
}

void harmonia_battle_party(EidosUiCtx *c, UiBattle *m)
{
    const int foot = bw_foot(c, &m->in), base = foot - 7, x = m->in.w - H_SIDE - H_BLOCK, end = x - 8;
    const int menu = m->state == UI_BTL_PARTY_MENU, w = (end - H_SIDE - 12) / 4;
    int i;

    spots_clear(m);
    h_tile(c, H_SIDE, base - 56, end - H_SIDE, 56, NO_EDGE, 0, 240);
    if (m->can_back) {
        h_back(c, m, end, base - 74);
    }
    for (i = 0; i < 6; i++) {
        h_mon(c, &m->mon[i], x + 154 * (i & 1), base - 86 + 30 * (i >> 1), is_lit(m, i), m->mon_mark[i]);
    }
    asks(c, m, H_SIDE + 10, base - 49, end - H_SIDE - 20, menu ? 1 : 2);
    for (i = 0; menu && i < m->n_row; i++) {
        h_button(c, H_SIDE + 7 + w * i, base - 24, w - 3, 18, m->row[i].words, i == m->cur, &m->row[i].spot);
    }
    m->foot_h = m->in.h - foot;
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define P_BAG   0xF05070u
#define P_MON   0x40A0F0u
#define P_BAND  55              /* theme_plasma.c's battle band                */
#define P_TOP   93              /* the step's height                           */
#define P_PLATE 246             /* the player's own plate and what is free beside it */
#define P_GREY  0x8C8C94u

/* The band with its step: up to `step` it is P_TOP high, the edge comes down leaning. */
static void p_ground(EidosUiCtx *c, int foot, int step, int w)
{
    const int top = foot - P_TOP, low = foot - P_BAND;
    int x, y;

    for (y = top; y < foot; y++) {
        const int k = y - top, edge = y < low ? step + (low - y) / 2 : w;
        const u32 rgb = k < 1 ? RX_PLATE_OL : k < 3 ? RX_WHITE : k == 3 ? RX_DARK_RIM : rx_mix(0x343434u, 0x1A1A1Au, k - 4, P_TOP - 5);

        bw_box(c, 0, y, edge, 1, rgb, k < 4 ? 255 : 228);
        if (k >= 3 && y < low + 3) {
            bw_box(c, y >= low ? step - 1 : edge - 3, y, 3, 1, RX_WHITE, 255);
        }
        if (y >= low && y < low + 4) {
            bw_box(c, step - 1, y, w + 1 - step, 1, y == low + 3 ? RX_DARK_RIM : y == low ? RX_PLATE_OL : RX_WHITE, 255);
        }
        for (x = 3; k > 7 && k % 5 == 2 && y < foot - 2 && x < (y < low ? edge - 6 : w - 3); x += 5) {
            if (y < low || x < step || y > low + 5) {
                bw_box(c, x, y, 2, 2, 0x3A3A3Au, 110);
            }
        }
    }
}

/* A picture on a leaning plate, its ink in the row's middle. */
static void p_icon(EidosUiCtx *c, const UiImage *im, int cx, int y, int h, int faint)
{
    int y0, y1;

    if (im != NULL) {
        ink_rows(im, &y0, &y1);
        icon_faint(c, cx - im->w / 2, y + (h - (y1 - y0 + 1)) / 2 - y0, im, faint);
    }
}

static UiSpot p_spot(int x, int y, int w, int h)
{
    UiSpot s = bw_spot(x + h / 2, y, w, h);

    s.lean_l = s.lean_r = 0.5f;
    return s;
}

/* BACK, as high as the band. */
static void p_back(EidosUiCtx *c, UiBattle *m, int x, int w, int y)
{
    const char *s = ui_tr("BACK");
    const int font = ui_text_w(s, UI_FONT_LARGE) <= w - 14 ? UI_FONT_LARGE : UI_FONT_SMALL, lit = m->back_hover;

    plasma_chip(c, x, y, w, 44, P_GREY, lit, 255);
    if (font == UI_FONT_LARGE) {
        bw_text(c, x + 15 + (w - ui_text_w(s, font)) / 2, y + ui_text_y(44, font), s, INK_ON(lit), SHADE_ON(lit));
    } else {
        bw_text_small(c, x + 15, y + ui_text_y(44, font), w, s, INK_ON(lit), SHADE_ON(lit), 1);
    }
    m->back = p_spot(x, y, w, 44);
}

/* A small leaning plate on the band. */
static void p_tab(EidosUiCtx *c, int x, int y, int w, const char *s, u32 hue, int lit)
{
    plasma_lean(c, x - 1, y - 1, w + 2, 16, SHADE, SHADE, 255);
    plasma_lean(c, x, y, w, 14, lit ? RX_WHITE : 0x3A3A3Cu, lit ? RX_WHITE_LO : 0x222224u, 255);
    plasma_lean(c, x, y, 4, 14, rx_mix(hue, 0xFFFFFFu, 25, 100), hue, 255);
    if (s != NULL) {
        bw_text_small(c, x + 6, y + ui_text_y(14, UI_FONT_SMALL), w, s, INK_ON(lit), SHADE_ON(lit), 1);
    }
}

static void p_last(EidosUiCtx *c, UiBattle *m, int x, int y)
{
    UiBattleRow *r = &m->lasts[0];
    const int lit = m->cur == m->n_row;
    char t[24];

    if (m->n_last == 0) {
        plasma_lean(c, x, y, 152, 44, SHADE, SHADE, 150);
        bw_text_small(c, x + 32, y + 4, 110, m->last_label, NONE, SHADE, 0);
        bw_text_in(c, x + 22, y + 20, 118, ui_tr("No item used yet"), NONE, SHADE, 0);
        return;
    }
    plasma_chip(c, x, y, 152, 44, P_BAG, lit, 255);
    bw_text_small(c, x + 34, y + 4, 110, m->last_label, lit ? 0xA02848u : rx_mix(P_BAG, 0xFFFFFFu, 45, 100), SHADE_ON(lit), 0);
    if (r->icon != NULL) {
        ui_image(c, x + 21, y + 13, r->icon, 1);
    }
    bw_text_in(c, x + 49, y + 21, 78, r->words, INK_ON(lit), SHADE_ON(lit), 0);
    bw_text_right(c, x + 153, y + 21, count_of(r, t, sizeof t), lit ? 0x404048u : COUNT, -1);
    r->spot = p_spot(x, y, 152, 44);
}

static void p_pockets(EidosUiCtx *c, UiBattle *m, int top, int foot, int step)
{
    static const u32 hue[4] = { 0xA868F0u, 0xF04040u, 0xF0C030u, 0xF07090u };
    const int h = foot - top - 12, lean = h / 2, pitch = (step - 42) / 4, w = pitch - 2;
    char n[24];
    int i;

    for (i = 0; i < m->n_row; i++) {
        const int x = 4 + pitch * i, lit = i == m->cur;

        plasma_chip(c, x, top + 7, w, h, hue[i & 3], lit, 255);
        if (m->row[i].icon != NULL) {
            ink_middle(c, x + lean * 62 / 100 + w / 2 + 4, top + 7 + h * 42 / 100, m->row[i].icon, 2);
        }
        bw_text_small(c, x + lean * 20 / 100 + 5, foot - 24, w, m->row[i].words, INK_ON(lit), SHADE_ON(lit), 1);
        snprintf(n, sizeof n, "%d", m->pocket_n[i]);
        small_right(c, x + w + lean - 8, top + 11, n, lit ? 0x606068u : COUNT, -1);
        m->row[i].spot = p_spot(x, top + 7, w, h);
    }
}

void plasma_battle_bag(EidosUiCtx *c, UiBattle *m)
{
    const int foot = bw_foot(c, &m->in), top = foot - P_TOP, step = m->in.w - P_PLATE, x = step + 14, y = foot - 49;
    const int pitch = (step - 8) / 2, w = pitch - 10;
    char t[24];
    int i;

    spots_clear(m);
    p_ground(c, foot, step, m->in.w);
    if (m->state == UI_BTL_POCKETS) {
        p_pockets(c, m, top, foot, step);
        p_last(c, m, x, y);
        p_back(c, m, x + 158, 50, y);
    } else if (m->state == UI_BTL_ITEMS) {
        for (i = 0; i < m->n_row; i++) {
            UiBattleRow *r = &m->row[i];
            const int rx = 5 + pitch * (i & 1), ry = top + 7 + 28 * (i >> 1), lit = i == m->cur;

            plasma_chip(c, rx, ry, w, 25, lit ? P_BAG : P_GREY, lit, r->empty ? 120 : 255);
            if (r->empty) {
                continue;
            }
            p_icon(c, r->icon, rx + 34, ry, 25, 0);
            bw_text_in(c, rx + 54, ry + ui_text_y(25, UI_FONT_LARGE), w - 93, r->words, INK_ON(lit), SHADE_ON(lit), 0);
            bw_text_right(c, rx + w, ry + ui_text_y(25, UI_FONT_LARGE), count_of(r, t, sizeof t), lit ? 0x404048u : COUNT, -1);
            r->spot = p_spot(rx, ry, w, 25);
        }
        small_words(c, x + 6, y, m->in.w - x - 12, 106, m->info.about);
        p_tab(c, x + 174, foot - 17, 46, ui_tr("BACK"), P_BAG, m->back_hover);
        m->back = p_spot(x + 174, foot - 17, 46, 14);
        if (m->pages > 1) {
            p_tab(c, x + 114, foot - 17, 52, NULL, P_BAG, 0);
            bw_arrow(c, x + 126, foot - 14, -1, PALE);
            bw_arrow(c, x + 157, foot - 14, 1, PALE);
            snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
            bw_text_small(c, x + 122, foot - 17 + ui_text_y(14, UI_FONT_SMALL), 48, t, PALE, SHADE, 1);
            m->prev = p_spot(x + 114, foot - 17, 26, 14);
            m->next = p_spot(x + 140, foot - 17, 26, 14);
        }
    } else {
        if (m->info.icon != NULL) {
            ink_middle(c, 40, foot - 46, m->info.icon, 2);
        }
        i = bw_text(c, 78, top + 12, m->info.name, PALE, SHADE);
        snprintf(t, sizeof t, "\xC3\x97%d", m->info.count);
        bw_text(c, i + 10, top + 12, t, RX_ACCENT, SHADE);
        bw_words(c, 78, top + 32, step - 98, 16, 0, 3, m->info.about, 0xE8E8F0u, SHADE);
        for (i = 0; i < m->n_row; i++) {
            plasma_key_plate(c, x + 104 * i, y, 94, 44, m->row[i].words, P_BAG, i == m->cur, &m->row[i].spot);
        }
    }
    m->foot_h = m->in.h - foot;
    ui_theme_pages()->hints(c, &m->in, &m->hints, P_BAG);
}

static void p_mon(EidosUiCtx *c, UiPageMon *p, int x, int y, int w, int lit, int mark)
{
    const int badge = p->status != UI_NO_VALUE ? 28 : 0, off = p->species == 0, down = !p->egg && p->hp <= 0, at = x + 58, right = x + w + 3;
    const int bar = w - 99;
    char t[32];

    plasma_chip(c, x, y, w, 25, lit ? P_MON : off || !down ? P_GREY : DOWN_, lit, off ? 120 : 255);
    if (off) {
        return;
    }
    p_icon(c, p->icon, x + 36, y, 25, down);
    if (p->held != 0 && !p->egg) {
        ui_held_mark(c, x + 20, y - 6, p->held);
    }
    bw_text_in(c, at, y, w - 98, p->name, down ? 0xA8A8B0u : INK_ON(lit), SHADE_ON(lit), 0);
    p->spot = p_spot(x, y, w, 25);
    if (mark == 2) {
        ui_cursor_corners(c, x + 6, y, w, 25, UI_CYAN);
    }
    if (!fits(p, p->maxhp)) {
        return;
    }
    if (p->gender < 2) {
        ui_gender(c, at + 2 + ui_min(w - 98, ui_text_w(p->name, UI_FONT_LARGE)), y, p->gender, UI_FONT_LARGE);
    }
    snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), p->level);
    small_right(c, right, y + 3, t, lit ? 0x606068u : RX_ACCENT, -1);
    if (badge != 0) {
        ui_status_badge(c, at - 3, y + 13, p->status);
    }
    hp_bar(c, at - 3 + badge, y + 17, bar - badge, p->hp, p->maxhp);
    snprintf(t, sizeof t, "%d/%d", p->hp, p->maxhp);
    small_right(c, right - 5, y + 14, t, down ? 0xF08070u : INK_ON(lit), -1);
}

void plasma_battle_party(EidosUiCtx *c, UiBattle *m)
{
    const int foot = bw_foot(c, &m->in), top = foot - P_TOP, step = m->in.w - P_PLATE, x = step + 14, y = foot - 49;
    const int pitch = (step - 8) / 2, menu = m->state == UI_BTL_PARTY_MENU;
    int i;

    spots_clear(m);
    p_ground(c, foot, step, m->in.w);
    for (i = 0; i < 6; i++) {
        p_mon(c, &m->mon[i], 5 + pitch * (i & 1), top + 7 + 28 * (i >> 1), pitch - 10, is_lit(m, i), m->mon_mark[i]);
    }
    for (i = 0; menu && i < m->n_row; i++) {
        const int bx = x + 83 * (i & 1), by = y + 23 * (i >> 1), lit = i == m->cur, wide = ui_text_w(m->row[i].words, UI_FONT_LARGE);

        plasma_chip(c, bx, by, 78, 21, lit ? P_MON : P_GREY, lit, 255);
        if (wide <= 72) {
            bw_text(c, bx + 9 + (78 - wide) / 2, by + ui_text_y(21, UI_FONT_LARGE), m->row[i].words, INK_ON(lit), SHADE_ON(lit));
        } else {
            bw_text_small(c, bx + 14, by + ui_text_y(21, UI_FONT_SMALL), 68, m->row[i].words, INK_ON(lit), SHADE_ON(lit), 1);
        }
        m->row[i].spot = p_spot(bx, by, 78, 21);
    }
    if (!menu) {
        const int one = ui_text_w(m->say.words, UI_FONT_LARGE) <= 140;

        bw_words(c, x + 10, one ? y + ui_text_y(44, UI_FONT_LARGE) : y + 5, 140, 17, 0, 2, m->say.words, PALE, SHADE);
    }
    if (m->can_back) {
        p_back(c, m, menu ? x + 166 : x + 158, menu ? 44 : 50, y);
    }
    m->foot_h = m->in.h - foot;
    ui_theme_pages()->hints(c, &m->in, &m->hints, P_MON);
}
