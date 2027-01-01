/*
 * engine/ui/pages/bw_name.c -- the name entry.  Harmonia: the DS's own
 * keyboard, a dot of the DS to a dot of the page, its flag at the left of
 * the strip one writes on.  Plasma: the letters lean below the name without
 * keys, the chosen one stands on a plate.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bw_parts.h"
#include "../assets.h"
#include "../core/core.h"
#include "../fine.h"
#include "../ui_lang.h"

#define SHADE 0x101014

static const UiSpot k_nowhere;

static void spots_clear(UiNamePage *m)
{
    int i;

    for (i = 0; i < m->n_key; i++) {
        m->key[i].spot = k_nowhere;
    }
    for (i = 0; i < 4; i++) {
        m->tabs[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        m->button[i].spot = k_nowhere;
    }
}

/* The key at a place, or -1: an empty one. */
static int key_at(const UiNamePage *m, int col, int row)
{
    int i;

    for (i = 0; i < m->n_key; i++) {
        if (m->key[i].col == col && m->key[i].row == row) {
            return i;
        }
    }
    return -1;
}

/* Who gets the name: the player's walking figure, or the Pokemon's icon; NULL for a Box. */
static const UiImage *who(const UiNamePage *m)
{
    if (m->kind == UI_NAME_POKEMON) {
        return (m->in.age / 24u & 1u) && m->mon.icon2 != NULL ? m->mon.icon2 : m->mon.icon;
    }
    if (m->kind == UI_NAME_BOX) {
        return NULL;
    }
    return ui_overworld(m->girl ? 33 : 0, 0, (int)(m->in.age / 10u & 3u));
}

static const char *count_of(const UiNamePage *m, char *t, size_t n)
{
    snprintf(t, n, "%d/%d", m->n, m->max);
    return t;
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

#define H_X    145              /* the first key, on a page of 640         */
#define H_W    350              /* all keys                                */
#define H_STEP 27
#define H_ROW  33
#define EDGE   0x20B49Cu
#define EDGE_D 0x186A62u
#define NIGHT  0x182939u

/* The flag of the DS's upper screen, with the grid that runs on under it. */
static const UiImage *flag(void)
{
    static UiImage im;
    static u32 gen;

    if (im.rgba == NULL || gen != eidos_ui_data_generation()) {
        free((void *)im.rgba);
        gen = eidos_ui_data_generation();
        im = ui_arc_screen(UI_ARC_NAMEIN, 1, 0, 2, 64, 40);
    }
    return im.rgba != NULL ? &im : NULL;
}

static int fade(int y, int foot)
{
    const int low = foot - 123;

    return y < 60 ? 200 : y < low ? 200 - (y - 60) * 142 / (low - 60) : 58;
}

/* The DS's corner mark round the key the cursor is on. */
static void h_cursor(EidosUiCtx *c, int x, int y, int w, int h)
{
    int a, b;

    for (a = 0; a < 4; a++) {
        for (b = 0; b < 2; b++) {
            const int cx = a & 1 ? x + w + 1 - b : x - 2 + b, cy = a & 2 ? y + h + 1 - b : y - 2 + b;
            const u32 ink = b ? 0x9CD4DCu : 0xE6FFFFu;

            bw_box(c, a & 1 ? cx - 6 : cx, cy, 7, 1, ink, 255);
            bw_box(c, cx, a & 2 ? cy - 6 : cy, 1, 7, ink, 255);
        }
    }
}

static void h_key(EidosUiCtx *c, int x, int y, int w, int h, int empty, int on)
{
    const int a = empty ? 120 : 255;
    int k;

    for (k = 0; k < h; k++) {
        const u32 edge = k < h / 2 ? EDGE : rx_mix(EDGE, EDGE_D, k - h / 2, h - 1 - h / 2);

        if (k == 0 || k == h - 1) {
            bw_box(c, x + 1, y + k, w - 2, 1, edge, a);
        } else {
            bw_box(c, x, y + k, 1, 1, edge, a);
            bw_box(c, x + w - 1, y + k, 1, 1, edge, a);
            bw_box(c, x + 1, y + k, w - 2, 1, on ? 0x26465Au : NIGHT, 255);
        }
    }
    for (k = 0; k < 4; k++) {
        const int cx = k & 1 ? x + w - 2 : x + 1, cy = k & 2 ? y + h - 2 : y + 1;

        bw_box(c, cx, cy, 1, 1, EDGE_D, a);
        bw_box(c, k & 1 ? cx - 1 : cx + 1, cy, 1, 1, 0x3A5560u, a);
        bw_box(c, cx, k & 2 ? cy - 1 : cy + 1, 1, 1, 0x3A5560u, a);
    }
}

/* A button of the DS's last row: `here` the page that is open, `on` under the cursor. */
static void h_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int here, int on, UiSpot *spot)
{
    int k;

    for (k = 0; k < h; k++) {
        const u32 edge = here ? rx_mix(0xE8E8F0u, 0xB8B0B8u, k, h - 1) : rx_mix(0xACCDCDu, 0x73949Cu, k, h - 1);

        bw_box(c, x, y + k, w, 1, edge, 255);
        if (k > 0 && k < h - 1) {
            bw_box(c, x + 1, y + k, w - 2, 1, here ? rx_mix(0x5A7088u, 0x6A7090u, k, h) : on ? 0x26465Au : NIGHT, 255);
        }
    }
    if (here) {
        bw_box(c, x + 3, y + 3, w - 6, h - 6, 0x6A6A80u, 255);
    }
    if (on) {
        h_cursor(c, x, y, w, h);
    }
    bw_text_in(c, x + 1, y + ui_text_y(h, UI_FONT_LARGE), w - 2, label, here ? 0xF8F8F8u : 0xCDEEE6u, here ? 0x404050 : 0x0C1C28, 1);
    *spot = bw_spot(x - 1, y - 2, w + 2, h + 4);
}

/* The strip one writes on, with the flag and who gets the name. */
static void h_strip(EidosUiCtx *c, const UiNamePage *m, int left, int x)
{
    const UiImage *f = flag(), *w = who(m);
    char t[16];
    int i;

    bw_box(c, 0, 11, m->in.w, 1, 0x41849Cu, 255);
    bw_box(c, 0, 12, m->in.w, 24, 0x081829u, 255);
    bw_box(c, 0, 36, m->in.w, 1, 0x41849Cu, 255);
    if (f != NULL) {
        EidosUiRect saved;

        if (left > 0) {
            bw_box(c, 0, 3, left, 35, 0x418C62u, 255);
        }
        ui_push(c, 0, 0, &saved);
        ui_clip(c, left, 2, 64, 37);
        ui_image(c, left, 0, f, 1);
        ui_pop(c, 0, 0, &saved);
    }
    if (w != NULL) {
        ui_image(c, left + 33 - (int)w->w / 2, 38 - (int)w->h, w, 1);
    }
    for (i = 0; i < m->max; i++) {
        const int at = x + 1 + 16 * i;

        bw_box(c, at - 1, 31, 14, 3, 0x205870u, 255);
        bw_box(c, at, 32, 12, 1, i == m->n ? 0xE6FFFFu : 0x5AB4D8u, 255);
        if (i < m->n) {
            bw_text_in(c, at - 2, 17, 16, m->letter[i], 0xF6F6F6u, 0x7B7B7B, 1);
        }
    }
    bw_text_right(c, x + H_W - 1, 18, count_of(m, t, sizeof t), 0x78C0D8u, 0x081829);
}

/* The frame's two round brackets. */
static void h_brackets(EidosUiCtx *c, int x0, int x1, int y, int h)
{
    static const u8 bx[7] = { 0, 1, 1, 2, 3, 4, 6 }, by[7] = { 6, 5, 4, 3, 2, 1, 1 };
    int i, k, q;

    for (i = 0; i < 2; i++) {
        const int x = i ? x1 : x0, d = i ? -1 : 1;

        bw_box(c, x, y + 6, 1, h - 12, 0xACCDCDu, 255);
        for (k = 0; k < 2; k++) {
            const int at = k ? y + h : y, e = k ? -1 : 1;

            for (q = 0; q < 7; q++) {
                bw_box(c, x + d * bx[q], at + e * by[q], 1, 1, 0xACCDCDu, 230);
            }
            for (q = 6; q < 13; q++) {
                bw_box(c, x + d * q, at, 1, 1, 0xACCDCDu, 255 - (q - 6) * 24);
            }
        }
    }
}

void harmonia_name(EidosUiCtx *c, UiNamePage *m)
{
    static const u8 order[3] = { UI_NAME_DELETE, UI_NAME_SPACE, UI_NAME_OK };
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, x = left + (m->in.w - left - m->in.safe_r - H_W) / 2;
    const int dy = ui_max(0, foot - 343) / 2, y0 = 60 + dy, y1 = 229 + dy;
    const int side = (26 - m->cols) * H_STEP / 4;
    int i, k, at, room, sum, slots;
    char one[192];

    spots_clear(m);
    bw_box(c, 0, 0, m->in.w, foot, 0x081829u, 255);
    for (i = 1; i < foot; i += 8) {
        bw_box(c, 0, i, m->in.w, 1, 0x10425Au, fade(i, foot));
    }
    for (i = 3; i < m->in.w; i += 8) {
        for (k = 0; k < foot; k++) {
            bw_box(c, i, k, 1, 1, 0x10425Au, fade(k, foot));
        }
    }
    h_strip(c, m, left, x);
    if (!m->done) {
        h_brackets(c, x - 19, x + H_W + 18, 70 + dy, 198);
        /* the whole field, also its empty places on the pages that have a field */
        for (k = 0; k < m->rows; k++) {
            for (i = 0; i < m->cols; i++) {
                const int key = key_at(m, i, k), on = m->cur_col == i && m->cur_row == k;
                const int kx = x + side + i * H_STEP / 2, ky = y0 + H_ROW * k;

                if (key < 0 && !on && (m->cols != 26 || (i & 1))) {
                    continue;
                }
                h_key(c, kx, ky, 25, 30, key < 0, on || (key >= 0 && key == m->hot));
                if (key >= 0) {
                    bw_text_in(c, kx, ky + ui_text_y(30, UI_FONT_LARGE), 25, m->key[key].word, 0xF6F6F6u, 0x7B7B7B, 1);
                    m->key[key].spot = bw_spot(kx - 1, ky - 1, H_STEP, H_ROW);
                }
                if (on) {
                    h_cursor(c, kx, ky, 25, 30);
                }
            }
        }
        for (i = 0; i < m->n_tab; i++) {
            h_button(c, x + 42 * i, y1, 40, 27, m->tabs[i].label, i == m->tab, m->cur_col < 0 && i == m->cur_tab, &m->tabs[i].spot);
        }
        /* the others share what is left; Shift stands before them on the page that has it */
        slots = m->button[UI_NAME_SHIFT].shown;
        for (i = 0; i < 3; i++) {
            slots += m->button[order[i]].shown;
        }
        room = H_W - 171 - 2 * (slots - 1);
        sum = 54 * (slots - 1) + 67;
        at = x + 171;
        for (i = -1; i < 3; i++) {
            UiPageButton *b = &m->button[i < 0 ? UI_NAME_SHIFT : order[i]];
            const int w = i == 2 ? x + H_W - at : 54 * room / sum;

            if (b->shown) {
                h_button(c, at, y1, w, 27, b->label, b == &m->button[UI_NAME_SHIFT] && m->shift, b->lit, &b->spot);
                at += w + 2;
            }
        }
    }
    bw_one_line(one, sizeof one, m->question);
    harmonia_say(c, x - 19, foot - 57 - dy / 2, H_W + 38, 38, ui_text_w(one, UI_FONT_LARGE) <= H_W + 10 ? one : m->question);
    if (m->button[UI_NAME_BACK].shown) {
        UiPageButton *b = &m->button[UI_NAME_BACK];

        h_button(c, x - 19 - 84, foot - 52 - dy / 2, 76, 27, b->label, 0, b->lit, &b->spot);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define HUE 0x28A890u

/* The two sizes of the page (EIDOS_UI_NAME_SMALL=1 the second one). */
typedef struct Sizes {
    int step, row, x, strip, keys, thirds, high;
} Sizes;
static const Sizes k_sizes[2] = { { 39, 34, 42, 62, 122, 4, 22 }, { 34, 31, 77, 72, 130, 3, 20 } };

static const Sizes *sizes(void)
{
    static int small = -1;

    if (small < 0) {
        const char *e = ui_getenv("EIDOS_UI_NAME_SMALL");

        small = e != NULL && e[0] == '1';
    }
    return &k_sizes[small];
}

/* A letter in the middle of a place w wide and h high; a letter's dot a third larger than the page's in the first size. */
static void letter(EidosUiCtx *c, int x, int y, int w, int h, const char *s, u32 ink, s32 shadow, int thirds)
{
    if (thirds == 3 || fx_sub(c) == 1) {
        bw_text_in(c, x, y + ui_text_y(h, UI_FONT_LARGE), w, s, ink, shadow, 1);
    } else {
        const float d = fx_dot(c, thirds);

        fx_text(c, (float)x + ((float)w - fx_text_w(c, s, UI_FONT_LARGE, thirds)) / 2.0f,
                (float)y + (float)h / 2.0f - (10.0f - (float)ui_text_y(20, UI_FONT_LARGE)) * d, s, ink, shadow, UI_FONT_LARGE, thirds);
    }
}

/* The dark strip with who it is, the name, and how long it is. */
static void p_strip(EidosUiCtx *c, const UiNamePage *m, const Sizes *z, int x, int y, int end)
{
    const UiImage *w = who(m);
    const int step = ui_min(z->step - 4, (end - 52 - x - 66) / ui_max(m->max, 1));
    char t[16];
    int i;

    bw_box(c, 0, y, m->in.w, 46, 0x101014u, 110);
    bw_box(c, 0, y, m->in.w, 1, 0xFFFFFFu, 70);
    bw_box(c, 0, y + 45, m->in.w, 1, 0xFFFFFFu, 70);
    plasma_lean(c, x, y + 4, 40, 38, 0, 0, 120);
    if (w != NULL) {
        ui_image(c, x + 30 - (int)w->w / 2, m->kind == UI_NAME_POKEMON ? y + 4 : y + 39 - (int)w->h, w, 1);
    }
    for (i = 0; i < m->max; i++) {
        const int at = x + 66 + step * i;

        plasma_lean(c, at, y + 8, step - 4, 30, 0, 0, i < m->n ? 150 : 90);
        if (i <= m->n) {
            plasma_lean(c, at, y + 36, step - 4, 2, i == m->n ? 0xFFFFFFu : rx_mix(HUE, 0xFFFFFFu, 40, 100), i == m->n ? 0xFFFFFFu : HUE, 255);
        }
        if (i < m->n) {
            letter(c, at + 7, y + 8, step - 4, 28, m->letter[i], 0xFFFFFFu, SHADE, z->thirds);
        }
    }
    bw_text_right(c, end - 10, y + 15, count_of(m, t, sizeof t), rx_mix(HUE, 0xFFFFFFu, 55, 100), SHADE);
}

/* The plate under the chosen letter. */
static void p_plate(EidosUiCtx *c, int x, int y, int w, int h)
{
    plasma_lean(c, x + 1, y + 2, w, h, 0, 0, 90);
    plasma_lean(c, x, y, w, h, 0x141414u, 0x141414u, 255);
    plasma_lean(c, x + 1, y + 1, w - 2, h - 2, 0xFFFFFFu, 0xDCDEE8u, 255);
    plasma_lean(c, x + 1, y + 1, 4, h - 2, rx_mix(HUE, 0xFFFFFFu, 40, 100), HUE, 255);
}

/* The letters: a row of the field without any letter has no row of its own; the cursor is a bar on the line there. */
static void p_keys(EidosUiCtx *c, UiNamePage *m, const Sizes *z, int x, int y, int room)
{
    int shown[8], place[8], rows = 0, high, i, k;
    const int side = (26 - m->cols) * z->step / 4;

    for (k = 0; k < m->rows && k < 8; k++) {
        shown[k] = 0;
        for (i = 0; i < m->n_key; i++) {
            shown[k] |= m->key[i].row == k;
        }
        place[k] = rows;
        rows += shown[k];
    }
    if (rows == 0) {
        return;
    }
    high = ui_min(z->row, room / rows);
    for (k = 0; k < m->rows && k < 8; k++) {
        const int py = y + high * place[k], px = x + side + (ui_max(rows, 4) - 1 - place[k]) * (high / 2);
        const int here = m->cur_row == k && m->cur_col >= 0, cx = px + m->cur_col * z->step / 2;

        if (!shown[k]) {
            if (here) {
                plasma_lean(c, cx + high / 4 + 2, py - 3, z->step - 4, 4, 0xFFFFFFu, 0xFFFFFFu, 255);
            }
            continue;
        }
        if (here) {
            p_plate(c, cx, py + 1, z->step - 4, high - 2);
        }
        for (i = 0; i < m->n_key; i++) {
            UiNameKey *q = &m->key[i];
            const int qx = px + q->col * z->step / 2, on = i == m->cur;

            if (q->row != k) {
                continue;
            }
            if (i == m->hot && !on) {
                plasma_lean(c, qx, py + 1, z->step - 4, high - 2, 0xFFFFFFu, 0xFFFFFFu, 40);
            }
            letter(c, qx + high / 4 + on, py, z->step - 4, high, q->word, on ? RX_INK : 0xF0F8F6u, on ? (s32)RX_INK_SH : 0x0C2820, z->thirds);
            q->spot = bw_spot(qx - 2 + LEAN(high), py, z->step, high);
            q->spot.lean_l = q->spot.lean_r = 0.5f;
        }
        if (place[k] + 1 < rows) {
            bw_box(c, px - high / 2, py + high - 1, 13 * z->step, 1, 0xFFFFFFu, 30);
        }
    }
}

/* The slim row of buttons, as wide as the letters. */
static void p_buttons(EidosUiCtx *c, UiNamePage *m, const Sizes *z, int x, int y)
{
    static const u8 order[4] = { UI_NAME_SHIFT, UI_NAME_DELETE, UI_NAME_SPACE, UI_NAME_OK };
    const int all = 13 * z->step - 8, a = (all * 52 / 100 - 9) / 4;
    int i, slots = 0, at = x + 4 * (a + 3) + 8, w;

    for (i = 0; i < m->n_tab; i++) {
        plasma_key_plate(c, x + (a + 3) * i, y, a, z->high, m->tabs[i].label, HUE,
                         i == m->tab || (m->cur_col < 0 && i == m->cur_tab), &m->tabs[i].spot);
        if (m->cur_col < 0 && i == m->cur_tab) {
            plasma_lean(c, x + (a + 3) * i, y + z->high + 2, a, 2, 0xFFFFFFu, 0xFFFFFFu, 255);
        }
    }
    for (i = 0; i < 4; i++) {
        slots += m->button[order[i]].shown;
    }
    w = (x + 13 * z->step - at) / ui_max(slots, 1);
    for (i = 0; i < 4; i++) {
        UiPageButton *b = &m->button[order[i]];
        const int more = slots == 3 ? (order[i] == UI_NAME_SPACE ? 16 : order[i] == UI_NAME_OK ? -16 : 0)
                         : order[i] == UI_NAME_DELETE ? 10 : order[i] == UI_NAME_OK ? -10 : 0;

        if (b->shown) {
            plasma_key_plate(c, at, y, w - 3 + more, z->high, b->label, HUE, b->lit || (order[i] == UI_NAME_SHIFT && m->shift), &b->spot);
            at += w + more;
        }
    }
    if (m->button[UI_NAME_BACK].shown) {
        UiPageButton *b = &m->button[UI_NAME_BACK];

        plasma_key_plate(c, x - 15, y + z->high + 8, a, z->high, b->label, HUE, b->lit, &b->spot);
    }
}

void plasma_name(EidosUiCtx *c, UiNamePage *m)
{
    const Sizes *z = sizes();
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l, dy = ui_max(0, foot - 343) / 2;
    const int x = left + ui_max(0, m->in.w - left - m->in.safe_r - 640) / 2 + z->x, end = x + 13 * z->step + 3 * (z->row / 2);
    const char *second = strchr(m->question, '\n');
    char one[192], whole[192];

    spots_clear(m);
    plasma_page_ground(c, HUE, m->in.w, foot);
    /* what is asked: a second line stands over the first one's place */
    bw_one_line(whole, sizeof whole, m->question);
    if (second != NULL && ui_text_w(whole, UI_FONT_LARGE) > end - x - 60) {
        snprintf(one, sizeof one, "%.*s", (int)(second - m->question), m->question);
        bw_text_in(c, x + 3 * (z->row / 2), z->strip - 36 + dy, end - x - 60, one, 0xFFFFFFu, SHADE, 0);
        bw_text_in(c, x + 3 * (z->row / 2), z->strip - 20 + dy, end - x - 60, second + 1, 0xFFFFFFu, SHADE, 0);
    } else {
        bw_text_in(c, x + 3 * (z->row / 2), z->strip - 20 + dy, end - x - 60, whole, 0xFFFFFFu, SHADE, 0);
    }
    p_strip(c, m, z, x, z->strip + dy, end);
    if (!m->done) {
        p_keys(c, m, z, x, z->keys + dy, 4 * z->row + 2);
        p_buttons(c, m, z, x, z->keys + dy + 4 * z->row + (z->thirds == 3 ? 14 : 12));
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}
