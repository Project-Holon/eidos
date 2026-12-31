/*
 * engine/ui/pages/harmonia.c -- the pages Harmonia draws whole
 * (theme_pages.h): the DS's page made wide, what it showed one after the
 * other side by side.  Made for 640 x 360 dots; a larger canvas gives the
 * room to the part that can use it.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../ui_lang.h"

/* ink on the DS's white paper, and the dark blue ground of its upper screen */
#define INK        0x404048u
#define INK_SHADOW 0xC4C4CC
#define NIGHT      0x10202Cu
#define NIGHT_LINE 0x183040u

/* ---------------------------------------------------------------- */
/* The DS's own windows and answers                                  */
/* ---------------------------------------------------------------- */

/* The return arrow at the end of a "back" plate. */
void harmonia_return_arrow(EidosUiCtx *c, int x, int y)
{
    static const char *const rows[7] = {
        "..#......", ".##......", "########.", ".##....##", "..#....##", ".......##", "..######."
    };
    int i, j;

    for (j = 0; j < 7; j++) {
        for (i = 0; rows[j][i] != '\0'; i++) {
            if (rows[j][i] == '#') {
                bw_box(c, x + i, y + j, 1, 1, 0x3068F8u, 255);
            }
        }
    }
}

/* The DS's answer plate, pointed at both ends: blue in a pale line when it
 * is chosen, slate otherwise.  Its place goes into spot. */
void harmonia_plate(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, int back, UiSpot *spot)
{
    const int p = h * 9 / 20;

    harmonia_point_box(c, x + 1, y + 2, w, h, p, 0, 0, 0, 90);
    harmonia_point_box(c, x, y, w, h, p, 0, 0x101018u, 0x101018u, 255);
    harmonia_point_box(c, x, y, w, h, p, 1, lit ? 0xE8F8FFu : 0x9896B0u, lit ? 0xA0D8F0u : 0x7C7A96u, 255);
    harmonia_point_box(c, x, y, w, h, p, 2, lit ? 0x1078B8u : 0x44435Eu, lit ? 0x004C80u : 0x302F48u, 255);
    bw_label(c, x + p + 4, y, w - 2 * p - (back ? 20 : 6), h, label, 0xF8F8F8u, lit ? 0x083050 : 0x1C1B2C, 0, 0);
    if (back) {
        harmonia_return_arrow(c, x + w - p - 12, y + h / 2 - 3);
    }
    if (spot != NULL) {
        *spot = bw_spot(x, y, w, h);
    }
}

/* The DS's white message window. */
void harmonia_white_window(EidosUiCtx *c, int x, int y, int w, int h)
{
    bw_box(c, x + 2, y + h, w - 1, 2, 0, 90);
    bw_box(c, x, y, w, h, 0x101010u, 255);
    bw_box(c, x + 1, y + 1, w - 2, h - 2, 0x585860u, 255);
    bw_box(c, x + 2, y + 2, w - 4, h - 4, 0xF8F8F8u, 255);
}

/* The DS PC's window: a dark strip with a cyan dot, white paper, a grey rim
 * at the right and the foot. */
void harmonia_paper_window(EidosUiCtx *c, int x, int y, int w, int h)
{
    bw_box(c, x + 2, y + 2, w, h, 0x6A6A72u, 255);
    bw_box(c, x, y, w, h, 0x2A2A2Eu, 255);
    bw_box(c, x + 1, y + 1, w - 2, 4, 0x4A4A4Eu, 255);
    bw_box(c, x + 3, y + 2, 2, 2, 0x5AE6F6u, 255);
    bw_box(c, x + 1, y + 6, w - 2, h - 7, 0xF0F0F2u, 255);
}

/* ---------------------------------------------------------------- */
/* The Town Map                                                      */
/* ---------------------------------------------------------------- */

#define MAP_COLUMN 128          /* the words' column at the left             */

/* The Pokemon Center's sign. */
static void center_sign(EidosUiCtx *c, int x, int y)
{
    bw_box(c, x, y, 14, 14, 0xE85050u, 255);
    bw_box(c, x + 1, y + 1, 12, 12, 0xF8F8F8u, 255);
    bw_box(c, x + 5, y + 2, 4, 10, 0xE85050u, 255);
    bw_box(c, x + 2, y + 5, 10, 4, 0xE85050u, 255);
}

static void townmap_words(EidosUiCtx *c, const UiTownMapPage *m, int left, int end)
{
    char words[400];
    int i, n = 0, y, h, step = 18;

    if (!m->there) {
        return;
    }
    words[0] = '\0';
    for (i = 0; i < m->n_line; i++) {
        n += snprintf(words + n, sizeof words - (size_t)n, "%s%s", i > 0 ? " " : "", m->line[i]);
        if (n >= (int)sizeof words) {
            break;
        }
    }
    n = ui_wrap(words, 98, UI_FONT_LARGE, NULL, NULL);
    h = 50 + 18 * (n < 3 ? 3 : n);
    harmonia_paper_window(c, left + 4, 6, 120, h);
    bw_text_in(c, left + 12, 16, 108, m->name, INK, INK_SHADOW, 0);
    ui_text_wrapped(c, left + 12, 42, 98, 18, n, words, R(INK), (s32)R(INK_SHADOW), UI_FONT_LARGE);
    if (m->n_fact == 0) {
        return;
    }
    y = 6 + h + 8;
    if (y + 28 + step * m->n_fact > end) {      /* a city with many places: closer, still clear of the buttons */
        y -= 4;
        step = ui_clamp((end - y - 18) / m->n_fact, 13, 18);
    }
    harmonia_paper_window(c, left + 4, y, 120, (step < 18 ? 18 : 28) + step * m->n_fact);
    for (i = 0; i < m->n_fact; i++) {
        const int row = y + (step < 18 ? 9 : 13) + step * i;

        if (m->fact_center[i]) {
            center_sign(c, left + 12, row + 1);
        } else {
            bw_box(c, left + 17, row + 6, 4, 4, INK, 255);
        }
        bw_text_in(c, left + 32, row, 88, m->fact[i], INK, INK_SHADOW, 0);
    }
}

static void townmap(EidosUiCtx *c, UiTownMapPage *m)
{
    const int left = m->in.safe_l, x0 = left + MAP_COLUMN + 4, foot = bw_foot(c, &m->in);
    const EidosUiRect box = { x0, 0, m->in.w - x0, foot };
    int i, x, y, px, py;

    bw_box(c, 0, 0, m->in.w, foot, 0x0A0C10u, 255);
    m->map.dots = 2;
    m->map.x = x = x0 + (box.w - 508) / 2 - 8;
    m->map.y = y = 4 + (foot - 343) / 2;
    m->map.spot = bw_spot(box.x, box.y, box.w, box.h);
    ui_townmap_draw(c, m, x, y, 2, box);
    if (m->there) {
        ui_townmap_at(m, x, y, 2, m->place_x, m->place_y, &px, &py);
        bw_ring(c, px, py, 15 + 11 * (m->zoom - 256) / 256, 0x40E8E0u);
    }
    if (m->cursor_on) {
        ui_image(c, x + (m->cursor_x + m->cursor_ox) * 2, y + (m->cursor_y + m->cursor_oy) * 2, m->cursor, 2);
    }
    /* the place's sign, as it hangs on the DS's map */
    if (m->there || m->pick) {
        harmonia_white_window(c, x0 + 10, 10, 174, 26);
        bw_text_in(c, x0 + 28, 15, 150, m->there ? m->name : m->prompt, 0x484850u, 0xC8C8D0, 0);
        bw_box(c, x0 + 15, 19, 6, 8, 0x20C060u, 255);
    }
    /* the DS's upper screen beside it: the place in words */
    bw_box(c, x0 - 4, 0, 4, foot, 0x202428u, 255);
    bw_box(c, x0 - 1, 0, 1, foot, 0x88E8F0u, 255);
    bw_box(c, 0, 0, x0 - 4, foot, NIGHT, 255);
    for (y = 0; y < foot; y += 8) {
        bw_box(c, 0, y, x0 - 4, 1, NIGHT_LINE, 255);
    }
    for (i = 0; i < x0 - 4; i += 8) {
        bw_box(c, i, 0, 1, foot, NIGHT_LINE, 255);
    }
    townmap_words(c, m, left, foot - (m->fly.shown ? 100 : 68));
    if (m->fly.shown) {
        harmonia_plate(c, left + 4, foot - 97, 120, 26, m->fly.label, !m->fly.off, 0, &m->fly.spot);
    }
    harmonia_plate(c, left + 4, foot - 65, 120, 26, m->zoom_button.label, !m->fly.shown || m->zoom_button.lit, 0, &m->zoom_button.spot);
    harmonia_plate(c, left + 4, foot - 33, 120, 26, m->back.label, m->back.lit, 1, &m->back.spot);
    bw_hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* The shop                                                         */
/* ---------------------------------------------------------------- */

#define SHOP_X    204           /* the goods' window begins here; the game's own view stays at its left */
#define SHOP_FOOT 79            /* the plate under it, over the key bar      */
#define SHOP_ROW  23
#define SHOP_INK  0x3C4C68u
#define SAID      0x484850u     /* the message window's letters             */
#define SAID_SH   0xC8C8D0

/* The DS shop's grey metal. */
void harmonia_slate(EidosUiCtx *c, int x, int y, int w, int h)
{
    int i;

    for (i = 0; i < h; i++) {
        bw_box(c, x, y + i, w, 1, i & 1 ? 0x5C5A6Cu : 0x565466u, 255);
    }
    bw_box(c, x, y, w, 1, 0x8A88A0u, 255);
    bw_box(c, x, y + h - 1, w, 1, 0x2C2A38u, 255);
}

/* The message window with its words, as many lines as it holds, in its middle. */
void harmonia_say(EidosUiCtx *c, int x, int y, int w, int h, const char *words)
{
    const int lines = ui_wrap(words, w - 22, UI_FONT_LARGE, NULL, NULL), max = (h - 3) / 17;

    harmonia_white_window(c, x, y, w, h);
    if (lines <= 1) {
        bw_text(c, x + 12, y + ui_text_y(h, UI_FONT_LARGE), words, SAID, SAID_SH);
    } else {
        bw_words(c, x + 12, y + (h - 17 * (lines < max ? lines : max)) / 2, w - 22, 17, 0, max, words, SAID, SAID_SH);
    }
}

static void shop_goods(EidosUiCtx *c, UiShopPage *m, int x, int foot, int rows)
{
    const int w = m->in.w - x, right = m->in.w - m->in.safe_r, h = foot - 4;
    const int most = rows + (m->slide != 0), n = m->n_row < most ? m->n_row : most;
    EidosUiRect saved;
    char t[24];
    int i, y;

    bw_box(c, x, 0, w, foot + 2, 0x2A2A36u, 255);
    bw_box(c, x + 2, 2, w - 2, foot - 2, 0x88D8F8u, 255);
    for (y = 0; y < h - 2; y++) {
        bw_box(c, x + 5, 4 + y, w - 5, 1, rx_mix(0xC4F0FFu, 0xA4DCF8u, y, h - 2), 255);
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, x + 5, 4, w - 5, h - 2);
    for (i = 0; i < n; i++) {
        UiShopRow *r = &m->row[i];
        const int chosen = i == m->cur;
        const u32 sh = chosen ? 0xC0CCD8u : 0x90C4DCu;
        int end = right - 20;

        y = 6 + SHOP_ROW * i - m->slide * SHOP_ROW / 256;
        if (chosen) {
            bw_box(c, x + 5, y - 1, w - 5, 24, 0x58B8E8u, 255);
            bw_box(c, x + 5, y, w - 5, 22, 0xFFFFFFu, 255);
            bw_box(c, x + 5, y + 13, w - 5, 9, 0xE4F6FFu, 255);
        }
        if (r->item.icon != NULL) {
            ui_image(c, x + 16 + (32 - r->item.icon->w) / 2, y + (22 - r->item.icon->h) / 2, r->item.icon, 1);
        } else if (r->item.move.there) {
            ui_type_tag(c, x + 8, y + 5, 46, r->item.move.type);
        }
        if (r->price != UI_NO_VALUE) {
            bw_price(m, t, sizeof t, r->price);
            bw_text_right(c, end, y + ui_text_y(22, UI_FONT_LARGE), t, SHOP_INK, (s32)sh);
            end -= ui_text_w(t, UI_FONT_LARGE) + 10;
        }
        bw_text_in(c, x + 58, y + ui_text_y(22, UI_FONT_LARGE), end - x - 58, r->item.name, SHOP_INK, (s32)sh, 0);
        r->spot = bw_spot(x + 5, y - 1, w - 5, SHOP_ROW);
    }
    ui_pop(c, 0, 0, &saved);
    if (m->n > rows) {
        const int track = SHOP_ROW * rows + 1 < h - 10 ? SHOP_ROW * rows + 1 : h - 10, thumb = ui_clamp(track * rows / m->n, 12, track);
        const int at = (track - thumb) * (m->first * 256 + m->slide) / ((m->n - rows) * 256);

        bw_box(c, right - 9, 8, 4, track, 0x5CA8CCu, 255);
        bw_box(c, right - 9, 8 + at, 4, thumb, 0xF8F8F8u, 255);
        bw_note_bar(right - 9, 8, 4, track, m->first, rows, m->n);
    }
    m->seen = rows;
    m->across = 1;
    m->list = bw_spot(x + 5, 5, w - 5, SHOP_ROW * rows);
}

/* How many the Bag has, and the amount with its price. */
static void shop_amount(EidosUiCtx *c, UiShopPage *m, int x, int y)
{
    const int right = m->in.w - m->in.safe_r - 8, asked = m->step == UI_SHOP_AMOUNT, ty = y + ui_text_y(36, UI_FONT_LARGE);
    char t[24];
    int k;

    if (m->shown.count != UI_NO_VALUE) {
        harmonia_white_window(c, x + 18, y, 130, 36);
        bw_text_in(c, x + 30, ty, 76, ui_tr("In Bag"), SAID, SAID_SH, 0);
        snprintf(t, sizeof t, "%d", m->shown.count);
        bw_text_right(c, x + 136, ty, t, SAID, SAID_SH);
    }
    x += 152;
    harmonia_white_window(c, x, y, right - x, 36);
    if (asked) {
        for (k = 0; k < 5; k++) {
            bw_box(c, x + 100 - k, y + 4 + k, 2 * k + 1, 1, 0x30A8E8u, 255);
            bw_box(c, x + 100 - k, y + 32 - k, 2 * k + 1, 1, 0x30A8E8u, 255);
        }
    }
    bw_text_in(c, x + 10, ty, 34, "-10", 0x8890A0u, -1, 1);
    bw_arrow(c, x + 54, y + 13, -1, SAID);
    snprintf(t, sizeof t, "\xC3\x97%d", m->amount);
    bw_text_in(c, x + 68, ty, 66, t, SAID, SAID_SH, 1);
    bw_arrow(c, x + 144, y + 13, 1, SAID);
    bw_text_in(c, x + 158, ty, 34, "+10", 0x8890A0u, -1, 1);
    bw_price(m, t, sizeof t, m->price * m->amount);
    bw_text_right(c, right - 10, ty, t, SAID, SAID_SH);
    if (asked) {
        m->less10 = bw_spot(x, y, 64, 36);
        m->more10 = bw_spot(x + 138, y, 58, 36);
        m->more1 = bw_spot(x + 66, y - 6, 70, 24);
        m->less = bw_spot(x + 66, y + 18, 70, 24);
    }
}

static void shop(EidosUiCtx *c, UiShopPage *m)
{
    const int left = m->in.safe_l, right = m->in.w - m->in.safe_r, x = left + SHOP_X, foot = bw_foot(c, &m->in);
    const int line = foot - SHOP_FOOT, sums = m->step == UI_SHOP_AMOUNT || m->step == UI_SHOP_ASK;
    const int rows = ui_clamp((line - 10) / SHOP_ROW, 3, UI_SHOP_ROWS - 1) - (sums ? 2 : 0);
    const int buttons = m->ask.n > 0 && (m->step != UI_SHOP_AMOUNT || m->in.device == UI_DEV_TOUCH);
    char t[24];
    int i;

    harmonia_slate(c, 0, 0, x, 50);
    bw_text_in(c, left + 12, 8, 180, bw_pay_name(m), 0xF8F8F8u, 0x2C2A38, 0);
    bw_purse(m, t, sizeof t);
    bw_text_right(c, x - 12, 26, t, 0xF8F8F8u, 0x2C2A38);
    bw_box(c, 0, 50, x, 3, 0x20202Au, 255);
    memset(&m->less, 0, sizeof m->less);
    m->more1 = m->less10 = m->more10 = m->less;
    shop_goods(c, m, x, line, rows);
    if (sums) {
        shop_amount(c, m, x, line - 38);
    }
    /* the plate under both: the chosen item and its words, or what the shop says */
    bw_box(c, 0, line, m->in.w, 3, 0x20202Au, 255);
    harmonia_slate(c, 0, line + 3, m->in.w, foot - line - 3);
    bw_box(c, left + 8, line + 9, 66, 64, 0x2C2A38u, 255);
    bw_box(c, left + 10, line + 11, 62, 60, 0xA8E4FCu, 255);
    bw_box(c, left + 12, line + 13, 58, 56, 0xD8F4FFu, 255);
    if (m->shown.icon != NULL) {
        ui_image(c, left + 41 - m->shown.icon->w, line + 41 - m->shown.icon->h, m->shown.icon, 2);
    } else if (m->shown.move.there) {
        ui_type_tag(c, left + 18, line + 35, 46, m->shown.move.type);
    }
    if (m->step == UI_SHOP_LIST) {
        const UiPageMove *v = &m->shown.move;
        const char *words = m->shown.id == 0 ? "" : v->there ? v->text : m->shown.text;

        bw_words(c, left + 88, line + 12, v->there ? right - left - 100 : 404, 18, 0, v->there ? 2 : 3, words, 0xF8F8F8u, 0x2C2A38);
        if (v->there && m->shown.id != 0) {
            int px = left + 88;

            if (m->shown.icon != NULL) {
                ui_type_tag(c, px, line + 54, 46, v->type);
                px += 58;
            }
            px = bw_text(c, px, line + 50, ui_tr("Power"), 0xC8C6D8u, 0x2C2A38) + 8;
            bw_number(t, sizeof t, v->power);
            px = bw_text(c, px, line + 50, t, 0xF8F8F8u, 0x2C2A38) + 20;
            px = bw_text(c, px, line + 50, ui_tr("Accuracy"), 0xC8C6D8u, 0x2C2A38) + 8;
            bw_number(t, sizeof t, v->accuracy);
            bw_text(c, px, line + 50, t, 0xF8F8F8u, 0x2C2A38);
        }
    } else {
        harmonia_say(c, left + 82, line + 6, right - 8 - left - 82 - (buttons ? 116 : 0), 68, m->said);
        if (m->more) {
            bw_arrow(c, right - 22, line + 58, 1, 0x30A8E8u);
        }
    }
    for (i = 0; i < m->ask.n; i++) {
        memset(&m->ask.spot[i], 0, sizeof m->ask.spot[i]);
        if (buttons && i < 2) {
            harmonia_plate(c, right - 120, line + 10 + 32 * i, 114, 29, m->ask.label[i], i == m->ask.cur, i == 1, &m->ask.spot[i]);
        }
    }
    memset(&m->panel, 0, sizeof m->panel);
    bw_hints(c, &m->in, &m->hints, 0);
}

const UiThemePages harmonia_pages = {
    .large = UI_LARGE_CARD | UI_LARGE_CGEAR | UI_LARGE_DIPLOMA | UI_LARGE_MAIL,
    .hints = bw_hints,
    .card = harmonia_card,
    .shop = shop,
    .townmap = townmap,
    .pc = harmonia_pc,
    .cgear = harmonia_cgear,
    .cgear_custom = harmonia_cgear_custom,
    .settings = harmonia_settings,
    .summary = harmonia_summary,
    .save = harmonia_save,
    .bag = harmonia_bag,
    .wireless = harmonia_wireless,
    .online = harmonia_gear_online,
    .help = harmonia_gear_help,
    .tag_log = harmonia_tag_log,
    .diploma = harmonia_diploma,
    .mail = harmonia_mail,
    .moves = harmonia_moves,
    .name = harmonia_name,
    .hall = harmonia_hall,
    .trade = harmonia_trade,
    .together = harmonia_together,
    .look = harmonia_look,
    .gift = harmonia_gift,
    .album = harmonia_album,
    .words = harmonia_words,
    .manual = harmonia_manual,
    .battle_bag = harmonia_battle_bag,
    .battle_party = harmonia_battle_party,
    .battle_lists = 1,
};
