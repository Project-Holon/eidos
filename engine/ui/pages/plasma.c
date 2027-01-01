/*
 * engine/ui/pages/plasma.c -- the pages Plasma draws whole (theme_pages.h):
 * leaning plates (one dot across for two down), the band at the foot with
 * all that can be done, one white line.  Made for 640 x 360 dots; a larger
 * canvas gives the room to the part that can use it.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../ui_lang.h"

#define PAPER_SHADOW 0x101014

/* ---------------------------------------------------------------- */
/* The ground and the plates                                         */
/* ---------------------------------------------------------------- */

/* The page's ground in its colour, darker at the top, with the DS's mesh. */
void plasma_page_ground(EidosUiCtx *c, u32 hue, int w, int h)
{
    const u32 top = rx_mix(0x0C0C0Eu, hue, 16, 100), foot = rx_mix(0x18181Au, hue, 36, 100);
    int x, y;

    for (y = 0; y < h; y++) {
        bw_box(c, 0, y, w, 1, rx_mix(top, foot, y, h), 255);
    }
    for (y = 4; y < h - 2; y += 5) {
        for (x = 3; x < w - 3; x += 5) {
            bw_box(c, x, y, 2, 2, rx_mix(0x3A3A3Au, hue, 25, 100), 70);
        }
    }
}

/* What can be done, a plate on the band; (x, y) its lower left corner's column and its top. */
void plasma_key_plate(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 hue, int lit, UiSpot *spot)
{
    plasma_chip(c, x, y, w, h, lit ? hue : 0x8C8C94u, lit, 255);
    if (ui_text_w(label, UI_FONT_LARGE) <= w - 22) {
        ui_text(c, x + LEAN(h) / 2 + 4 + (w - ui_text_w(label, UI_FONT_LARGE)) / 2, y + ui_text_y(h, UI_FONT_LARGE), label,
                R(lit ? RX_INK : 0xF8F8F8u), (s32)R(lit ? RX_INK_SH : PAPER_SHADOW), UI_FONT_LARGE, 1);
    } else {
        bw_label(c, x + LEAN(h) / 2 + 15, y, w - 22, h, label, lit ? RX_INK : 0xF8F8F8u,
                 lit ? (s32)RX_INK_SH : PAPER_SHADOW, 1, 3);
    }
    if (spot != NULL) {
        *spot = bw_spot(x + LEAN(h), y, w, h);
        spot->lean_l = spot->lean_r = 0.5f;
    }
}

/* ---------------------------------------------------------------- */
/* The Town Map                                                      */
/* ---------------------------------------------------------------- */

#define MAP_HUE  0x3878C8u
#define MAP_BAND 53             /* the band's height over the key bar        */

/* The wall's right side on row y. */
static int wall(int left, int y)
{
    return left + 274 - y / 2;
}

/* The map slides under the wall as the cursor goes over it, so the place it
 * is on never lies behind the wall or the band. */
static void townmap_place(EidosUiCtx *c, UiTownMapPage *m, int line)
{
    const int first = wall(m->in.safe_l, 0) + 16, dots = m->in.w - wall(m->in.safe_l, line) > 560 ? 3 : 2,
              last = m->in.w - 247 * dots;
    int cx = m->cursor_x, cy = m->cursor_y, px, py;

    (void)c;
    if (m->there) {                     /* the place itself, so that nothing moves while the arrow is drawn to it */
        ui_townmap_at(m, 0, 0, 1, m->place_x, m->place_y, &px, &py);
        cx = px;
        cy = py;
    }
    cx = ui_clamp(cx, 0, 248);
    m->map.dots = dots;                 /* a wide page takes the map larger, so that it fills it */
    m->map.x = first + (last - first) * cx / 232;
    m->map.y = dots * cy > line - 38 ? line - 38 - dots * cy : 0;
}

static void townmap(EidosUiCtx *c, UiTownMapPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - MAP_BAND, left = m->in.safe_l;
    const EidosUiRect box = { 0, 0, m->in.w, line };
    int i, y, px, py;

    plasma_page_ground(c, MAP_HUE, m->in.w, foot);
    townmap_place(c, m, line);
    m->map.spot = bw_spot(wall(left, 0), 0, m->in.w - wall(left, 0), line);
    m->map.spot.lean_l = 0.5f;
    ui_townmap_draw(c, m, m->map.x, m->map.y, m->map.dots, box);
    if (m->there) {
        /* the place is held by a white plate on its own line */
        const int r = (15 + 11 * (m->zoom - 256) / 256) * m->map.dots / 2;
        int bx, tie;

        ui_townmap_at(m, m->map.x, m->map.y, m->map.dots, m->place_x, m->place_y, &px, &py);
        bw_ring(c, px, py, r, 0xFFFFFFu);
        bx = px - r - 212;
        tie = px - r - 34;
        if (bx < wall(left, py) + 8) {          /* no room at its left: at its right */
            bx = px + r + 34;
            tie = px + r;
        }
        bw_box(c, tie, py - 2, 34, 3, 0x141414u, 255);
        bw_box(c, tie, py - 1, 34, 1, 0xFFFFFFu, 255);
        plasma_chip(c, bx, py - 14, 170, 28, MAP_HUE, 1, 255);
        bw_text_in(c, bx + 22, py - 14 + ui_text_y(28, UI_FONT_LARGE), 158, m->name, RX_INK, (s32)RX_INK_SH, 1);
    }
    if (m->cursor_on && !m->there) {
        ui_image(c, m->map.x + (m->cursor_x + m->cursor_ox) * m->map.dots, m->map.y + (m->cursor_y + m->cursor_oy) * m->map.dots,
                 m->cursor, m->map.dots);
    }
    /* the wall with the words */
    for (y = 0; y < line + 2; y++) {
        const int x = wall(left, y);

        bw_box(c, 0, y, x, 1, rx_mix(rx_mix(0x0C0C0Eu, MAP_HUE, 20, 100), rx_mix(0x18181Au, MAP_HUE, 44, 100), y, line + 2), 255);
        rx_slab(c, y, 1, x * FP, x * FP, (x + 3) * FP, (x + 3) * FP, 0, 1, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
    }
    bw_text(c, left + 14, 8, m->pick ? m->prompt : m->top.title, 0xFFFFFFu, PAPER_SHADOW);
    if (m->there) {
        char words[400];
        int n = 0, rows;

        words[0] = '\0';
        for (i = 0; i < m->n_line && n < (int)sizeof words; i++) {
            n += snprintf(words + n, sizeof words - (size_t)n, "%s%s", i > 0 ? " " : "", m->line[i]);
        }
        rows = ui_text_wrapped(c, left + 14, 44, 130, 18, 6, words, R(0xE8F0F8u), (s32)R(PAPER_SHADOW), UI_FONT_LARGE);
        y = rows <= 3 ? 112 : 58 + 18 * rows;
        for (i = 0; i < m->n_fact; i++, y += 26) {
            rx_slab(c, y, 24, 0, 0, (wall(left, y) - 6) * FP, (wall(left, y + 24) - 6) * FP, 0, 24, 0, 0, 0, 0, 110);
            bw_text_in(c, left + 14, y + ui_text_y(24, UI_FONT_LARGE), wall(left, y + 24) - left - 26, m->fact[i], 0xFFFFFFu,
                       PAPER_SHADOW, 0);
        }
    }
    plasma_band(c, 0, line, m->in.w, MAP_BAND, 255);
    bw_text(c, left + 14, line + 11, m->name, 0xFFFFFFu, PAPER_SHADOW);
    {
        const int right = m->in.w - m->in.safe_r;

        if (m->fly.shown) {
            plasma_key_plate(c, right - 336, line + 11, 100, 32, m->fly.label, MAP_HUE, !m->fly.off, &m->fly.spot);
        }
        plasma_key_plate(c, right - 226, line + 11, 100, 32, m->zoom_button.label, MAP_HUE, !m->fly.shown || m->zoom_button.lit,
                  &m->zoom_button.spot);
        plasma_key_plate(c, right - 116, line + 11, 100, 32, m->back.label, MAP_HUE, m->back.lit, &m->back.spot);
    }
    bw_hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* The shop                                                         */
/* ---------------------------------------------------------------- */

#define SHOP_HUE  0x2060D0u
#define SHOP_CORNER 32          /* how far the room ends left of the slant's top */
#define SHOP_BAND 115           /* the band's height over the key bar       */
#define SHOP_ROW  50

/* A leaning piece, x the left end of its foot. */
void plasma_lean(EidosUiCtx *c, int x, int y, int w, int h, u32 top, u32 bot, int a)
{
    rx_slab(c, y, h, x * FP + h * FP / 2, x * FP, (x + w) * FP + h * FP / 2, (x + w) * FP, 0, h, 0, 0, top, bot, a);
}

/* The chosen thing on its own dark plate, standing on the white line. */
static void shop_shown(EidosUiCtx *c, const UiShopPage *m, int x, int line)
{
    const UiPageMove *v = &m->shown.move;
    const int y = line - 116;
    char t[24];

    plasma_lean(c, x, y, 272, 117, 0x141414u, 0x141414u, 255);
    plasma_lean(c, x + 1, y + 1, 270, 115, rx_mix(SHOP_HUE, 0x101014u, 42, 100), rx_mix(SHOP_HUE, 0x101014u, 20, 100), 255);
    plasma_lean(c, x + 58, y + 1, 270, 1, 0xFFFFFFu, 0xFFFFFFu, 90);
    plasma_lean(c, x + 26, y + 10, 58, 52, 0x141414u, 0x141414u, 255);
    plasma_lean(c, x + 27, y + 11, 56, 50, 0xFFFFFFu, 0xDCDEE8u, 255);
    if (m->shown.icon != NULL) {
        ui_image(c, x + 68 - m->shown.icon->w, y + 36 - m->shown.icon->h, m->shown.icon, 2);
    } else if (v->there) {
        ui_type_tag(c, x + 45, y + 30, 46, v->type);
    }
    if (m->shown.id != 0) {
        bw_text_in(c, x + 122, y + 8, 158, m->shown.name, 0xFFFFFFu, PAPER_SHADOW, 0);
        if (m->shown.count != UI_NO_VALUE) {
            bw_text(c, x + 114, y + 26, ui_tr("In Bag"), 0xA8B4D0u, PAPER_SHADOW);
            snprintf(t, sizeof t, "%d", m->shown.count);
            bw_text_right(c, x + 274, y + 26, t, 0xFFFFFFu, PAPER_SHADOW);
        } else if (v->there) {
            int px = x + 114;

            if (m->shown.icon != NULL) {
                ui_type_tag(c, px, y + 29, 46, v->type);
                px += 54;
            }
            bw_number(t, sizeof t, v->power);
            px = bw_text(c, px, y + 26, ui_tr("Power"), 0xA8B4D0u, PAPER_SHADOW) + 6;
            bw_text(c, px, y + 26, t, 0xFFFFFFu, PAPER_SHADOW);
        }
        bw_words(c, x + 38, y + 66, 236, 15, 7, 3, v->there ? v->text : m->shown.text, 0xE0E4F0u, PAPER_SHADOW);
    }
    bw_text_in(c, x + 106, y + 44, 84, bw_pay_name(m), 0xA8B4D0u, PAPER_SHADOW, 0);
    bw_purse(m, t, sizeof t);
    bw_text_right(c, x + 270, y + 44, t, RX_ACCENT, PAPER_SHADOW);
}

/* The goods on the band, four to a row. */
static void shop_goods(EidosUiCtx *c, UiShopPage *m, int left, int right, int line)
{
    const int pitch = (right - left - 24) / 4, w = pitch - 10;
    EidosUiRect saved;
    char t[24];
    int i;

    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, line + 4, m->in.w, 2 * SHOP_ROW + 4);
    for (i = 0; i < m->n_row; i++) {
        UiShopRow *r = &m->row[i];
        const int chosen = i == m->cur, x = left + 6 + pitch * (i & 3);
        const int y = line + 8 + SHOP_ROW * (i >> 2) - m->slide * SHOP_ROW / 256;

        plasma_chip(c, x, y, w, 46, chosen ? SHOP_HUE : 0x8C8C94u, chosen, 255);
        if (r->item.icon != NULL) {
            ui_image(c, x + 24 + (32 - r->item.icon->w) / 2, y + (46 - r->item.icon->h) / 2, r->item.icon, 1);
        } else if (r->item.move.there) {
            ui_type_tag(c, x + 18, y + 27, 46, r->item.move.type);
        }
        bw_text_in(c, r->item.icon != NULL ? x + 66 : x + 40, y + 5, r->item.icon != NULL ? w - 50 : w - 24, r->item.name,
                   chosen ? RX_INK : 0xF8F8F8u, chosen ? (s32)RX_INK_SH : PAPER_SHADOW, 0);
        if (r->price != UI_NO_VALUE) {
            bw_price(m, t, sizeof t, r->price);
            bw_text_right(c, x + w, y + 25, t, chosen ? 0x606068u : 0xC8C8D0u, -1);
        }
        r->spot = bw_spot(x + LEAN(46), y, w, 46);
        r->spot.lean_l = r->spot.lean_r = 0.5f;
    }
    ui_pop(c, 0, 0, &saved);
    m->seen = 8;
    m->across = 4;
    m->list = bw_spot(left, line + 8, right - left, 2 * SHOP_ROW);
    /* how much of the list shows */
    {
        const int track = right - left - 28, lines = (m->n + 3) / 4, thumb = lines <= 2 ? track : track * 2 / lines;
        const int at = lines <= 2 ? 0 : (track - thumb) * (m->first / 4 * 256 + m->slide) / ((lines - 2) * 256);

        bw_box(c, left + 14, line + 109, track, 2, 0xFFFFFFu, 60);
        bw_box(c, left + 14 + at, line + 109, thumb, 2, 0xFFFFFFu, 255);
    }
}

static void shop_amount(EidosUiCtx *c, UiShopPage *m, int left, int line)
{
    const int asked = m->step == UI_SHOP_AMOUNT, x = left + 14, y = line + 46, ty = y + ui_text_y(48, UI_FONT_LARGE);
    const u32 ink = asked ? RX_INK : 0xF8F8F8u;
    char t[24];

    plasma_lean(c, x, y, 236, 48, asked ? 0x141414u : 0, asked ? 0x141414u : 0, asked ? 255 : 120);
    if (asked) {
        plasma_lean(c, x + 1, y + 1, 234, 46, 0xFFFFFFu, 0xDCDEE8u, 255);
        plasma_lean(c, x + 1, y + 1, 9, 46, rx_mix(SHOP_HUE, 0xFFFFFFu, 40, 100), SHOP_HUE, 255);
        bw_text(c, x + 36, ty, "-10", 0x606068u, -1);
        bw_arrow(c, x + 70, y + 20, -1, ink);
        bw_arrow(c, x + 186, y + 20, 1, ink);
        bw_text(c, x + 206, ty, "+10", 0x606068u, -1);
        m->less10 = bw_spot(x + 24, y, 60, 48);
        m->more10 = bw_spot(x + 176, y, 60, 48);
        m->more1 = bw_spot(x + 90, y, 82, 24);
        m->less = bw_spot(x + 90, y + 24, 82, 24);
    }
    snprintf(t, sizeof t, "\xC3\x97%d", m->amount);
    ui_text(c, x + 134 - ui_text_w(t, UI_FONT_LARGE), y + 8, t, R(ink), (s32)R(asked ? RX_INK_SH : (u32)PAPER_SHADOW), UI_FONT_LARGE, 2);
    bw_text(c, left + 290, ty, ui_tr("Total"), 0xA8A8B0u, PAPER_SHADOW);
    bw_price(m, t, sizeof t, m->price * m->amount);
    bw_text_right(c, left + 380, ty, t, RX_ACCENT, PAPER_SHADOW);
}

static void shop(EidosUiCtx *c, UiShopPage *m)
{
    const int left = m->in.safe_l, right = m->in.w - m->in.safe_r, foot = bw_foot(c, &m->in), line = foot - SHOP_BAND;
    const int buttons = m->ask.n > 0 && (m->step != UI_SHOP_AMOUNT || m->in.device == UI_DEV_TOUCH);
    int i;

    /* The page's blue begins on the line of the card's left side, which runs on to the top.  The room stands as far to
     * the right as the clerks stay beside the card.  A Pokémon Center ends before the line's top end, along an upright
     * edge: there the blue fills the corner. */
    m->room_end = right - 288 + line / 2 - SHOP_CORNER;
    for (i = 0; i < line; i++) {
        const int x = right - 288 + (line - i) / 2, from = m->room_ends ? ui_min(x + 1, m->room_end - 3) : x + 1;

        bw_box(c, from, i, m->in.w - from, 1, rx_mix(rx_mix(0x0C0C0Eu, SHOP_HUE, 22, 100), rx_mix(0x18181Au, SHOP_HUE, 45, 100), i, line), 255);
        bw_box(c, x, i, 1, 1, 0x141414u, 255);
    }
    shop_shown(c, m, right - 288, line);
    bw_box(c, 0, line + 1, m->in.w, SHOP_BAND - 1, 0x141416u, 255);   /* the room's edge does not show through */
    plasma_band(c, 0, line, m->in.w, SHOP_BAND, 255);
    memset(&m->less, 0, sizeof m->less);
    m->more1 = m->less10 = m->more10 = m->less;
    if (m->step == UI_SHOP_LIST) {
        shop_goods(c, m, left, right, line);
    } else {
        for (i = 0; i < m->n_row; i++) {
            memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
        }
        bw_words(c, left + 14, line + 10, right - left - 28, 18, 0, m->step == UI_SHOP_SAY ? 4 : 2, m->said, 0xFFFFFFu, PAPER_SHADOW);
        if (m->step != UI_SHOP_SAY) {
            shop_amount(c, m, left, line);
        } else if (m->more) {
            bw_arrow(c, right - 24, line + 90, 1, 0xFFFFFFu);
        }
    }
    for (i = 0; i < m->ask.n; i++) {
        memset(&m->ask.spot[i], 0, sizeof m->ask.spot[i]);
        if (buttons && i < 2) {
            plasma_key_plate(c, right - 242 + 116 * i, line + 53, 106, 34, m->ask.label[i], SHOP_HUE, i == m->ask.cur, &m->ask.spot[i]);
        }
    }
    memset(&m->panel, 0, sizeof m->panel);
    bw_hints(c, &m->in, &m->hints, 0);
}

const UiThemePages plasma_pages = {
    .large = UI_LARGE_PC | UI_LARGE_CGEAR | UI_LARGE_DIPLOMA | UI_LARGE_MAIL,
    .cgear_fine = 1,
    .name_fine = 1,
    .hints = bw_hints,
    .card = plasma_card,
    .shop = shop,
    .townmap = townmap,
    .pc = plasma_pc,
    .cgear = plasma_cgear,
    .cgear_custom = plasma_cgear_custom,
    .settings = plasma_settings,
    .summary = plasma_summary,
    .save = plasma_save,
    .bag = plasma_bag,
    .wireless = plasma_wireless,
    .online = plasma_gear_online,
    .help = plasma_gear_help,
    .tag_log = plasma_tag_log,
    .diploma = plasma_diploma,
    .mail = plasma_mail,
    .moves = plasma_moves,
    .name = plasma_name,
    .hall = plasma_hall,
    .trade = plasma_trade,
    .together = plasma_together,
    .look = plasma_look,
    .gift = plasma_gift,
    .album = plasma_album,
    .words = plasma_words,
    .battle_bag = plasma_battle_bag,
    .battle_party = plasma_battle_party,
    .battle_lists = 1,
};
