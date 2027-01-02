/*
 * engine/ui/pages/bw_save.c -- the save as a page: Harmonia's report stands
 * on a sheet at the right, Plasma's lies on the band at the foot with the
 * player over it.  The world stays in sight beside them.
 */
#include "bw_parts.h"
#include "../ui_lang.h"

#define AT(x) ((x) * FP)          /* rx_slab's edges */

#define PAPER_INK    0x484850u
#define PAPER_NAME   0x707078u
#define PAPER_SHADE  0xD0D0D8
#define TEAL         0x20B0A0u
#define PANEL_W      296
#define BLUE         0x4890D8u
#define SHADE        0x101014
#define BAND_H       111

static void fact(EidosUiCtx *c, int x, int y, const char *name, const char *value)
{
    const int w = ui_min(ui_text_w(value, UI_FONT_LARGE), 140);

    bw_text_in(c, x + 24, y, 238 - w, name, PAPER_NAME, PAPER_SHADE, 0);
    bw_text_in(c, x + 268 - w, y, w, value, PAPER_INK, PAPER_SHADE, 0);
}

void harmonia_save(EidosUiCtx *c, UiSavePage *m)
{
    const int x = m->in.w - PANEL_W, foot = bw_foot(c, &m->in), paper = foot - 99, busy = m->step == UI_SAVE_BUSY;
    int i, y;

    bw_box(c, x - 4, 0, PANEL_W + 4, foot, 0x101014u, 255);
    for (y = 0; y < foot; y++) {
        bw_box(c, x - 2, y, PANEL_W + 2, 1, y & 1 ? 0xA0A0A8u : 0x9898A0u, 255);
    }
    harmonia_say(c, x + 4, 6, 286, 44, m->message);
    bw_box(c, x + 10, 60, 276, paper, 0x606068u, 255);
    bw_box(c, x + 12, 62, 272, paper - 4, 0xF8F8F8u, 255);
    bw_box(c, x + 12, 62, 272, 5, TEAL, 255);
    for (y = 94; y < paper + 56; y += 24) {
        bw_box(c, x + 20, y, 256, 1, 0xA8D8D4u, 255);
    }
    bw_text(c, x + 24, 75, m->date, PAPER_INK, PAPER_SHADE);
    bw_text_in(c, x + 24, 99, 244, m->place, PAPER_INK, PAPER_SHADE, 0);
    for (i = 0; i < m->n_mon; i++) {
        if (m->mon[i].icon != NULL) {
            ui_image(c, x + 22 + 42 * i, 124, m->mon[i].icon, 1);
        }
    }
    fact(c, x, 171, ui_tr("Player"), m->player);
    for (i = 0; i < m->n_fact; i++) {
        fact(c, x, 195 + 24 * i, m->fact[i].name, m->fact[i].value);
    }
    if (busy) {
        bw_box(c, x + 24, foot - 67, 244, 12, PAPER_INK, 255);
        bw_box(c, x + 25, foot - 66, 242, 10, 0xE0E0E8u, 255);
        bw_box(c, x + 25, foot - 66, 242 * ui_clamp(m->done, 0, 1000) / 1000, 10, TEAL, 255);
    }
    bw_box(c, x - 2, foot - 31, PANEL_W + 2, 31, 0x08080Au, 255);
    bw_text_in(c, x + 4, foot - 25, 286, m->last_saved, 0xF8F8F8u, -1, 1);
    for (i = 0; i < m->ask.n; i++) {
        harmonia_plate(c, x + 188, 46 + 32 * i, 110, 29, m->ask.label[i], i == m->ask.cur, i == m->ask.n - 1, &m->ask.spot[i]);
    }
    m->panel = bw_spot(x - 4, 0, PANEL_W + 4, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

void plasma_save(EidosUiCtx *c, UiSavePage *m)
{
    const int foot = bw_foot(c, &m->in), y = foot - BAND_H, right = m->in.w - m->in.safe_r - 12, up = y - 232;
    const u32 edge = rx_mix(BLUE, 0xFFFFFFu, 35, 100);
    EidosUiRect saved;
    int i, w;

    plasma_band(c, 0, y, m->in.w, BAND_H, 255);
    /* the plate the player stands on, cut by the band */
    if (m->hero != NULL) {
        const int s = m->in.safe_l;

        rx_slab(c, 170 + up, 65, AT(58 + s), AT(26 + s), AT(198 + s), AT(166 + s), 0, 65, 0, 0, 0x141414u, 0x141414u, 255);
        rx_slab(c, 170 + up, 65, AT(58 + s), AT(26 + s), AT(198 + s), AT(166 + s), 1, 65, INSET, INSET, edge, BLUE, 255);
        ui_push(c, 0, 0, &saved);
        ui_clip(c, 32 + s, 154 + up, 160, 80);
        ui_image(c, 32 + s, 154 + up, m->hero, 2);
        ui_pop(c, 0, 0, &saved);
    }
    bw_box(c, 0, y, m->in.w, 1, 0x202020u, 255);
    bw_box(c, 0, y + 1, m->in.w, 2, 0xF8F8F8u, 255);
    for (i = 0; i < m->n_mon; i++) {
        if (m->mon[i].icon != NULL) {
            ui_image(c, m->in.safe_l + 12 + 38 * i, y + 7, m->mon[i].icon, 1);
        }
    }
    for (i = 0; i < m->n_fact; i++) {
        bw_text_small(c, m->in.safe_l + 16 + 80 * i, y + 50, 76, m->fact[i].name, 0xA8A8B4u, SHADE, 0);
        bw_text(c, m->in.safe_l + 16 + 80 * i, y + 61, m->fact[i].value, 0xFFFFFFu, SHADE);
    }
    plasma_lean(c, 240, y + 8, 1, 98, 0xFFFFFFu, 0xFFFFFFu, 90);
    w = ui_text_w(m->date, UI_FONT_LARGE);
    bw_text_in(c, 304, y + 9, right - w - 12 - 304, m->place, 0xFFFFFFu, SHADE, 0);
    bw_text_right(c, right, y + 9, m->date, 0xC8C8D0u, SHADE);
    bw_words(c, 292, y + 33, right - 292, 16, 8, m->ask.n > 0 ? 1 : 2, m->message, 0xFFFFFFu, SHADE);
    bw_text_small(c, 264, y + 86, m->ask.n > 0 ? 136 : 340, m->last_saved, 0xA8A8B4u, SHADE, 0);
    for (i = 0; i < m->ask.n; i++) {
        plasma_key_plate(c, m->in.w - m->in.safe_r - 244 + 118 * i, y + 66, 106, 34, m->ask.label[i], BLUE, i == m->ask.cur, &m->ask.spot[i]);
    }
    if (m->step == UI_SAVE_BUSY) {
        plasma_lean(c, 271, y + 68, 348, 14, 0x08080Au, 0x08080Au, 255);
        plasma_lean(c, 272, y + 69, 346 * ui_clamp(m->done, 0, 1000) / 1000, 12, rx_mix(BLUE, 0xFFFFFFu, 40, 100), BLUE, 255);
    }
    m->panel = bw_spot(0, y, m->in.w, BAND_H);
    if (m->hints.n >= 3) {
        m->hints.hint[2].key = "Left Right";
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, BLUE);
}
