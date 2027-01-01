/*
 * engine/ui/pages/bw_diploma.c -- the diploma, on a canvas of 480 x 270
 * dots.  Harmonia hangs it in a golden frame between two curtains on the
 * blue of the game's other screen; Plasma lays it on golden light, the name
 * on the band below.
 */
#include <string.h>

#include "bw_parts.h"

static void paper(EidosUiCtx *c, const UiDiplomaPage *m, int x, int y)
{
    if (m->paper != NULL) {
        ui_image(c, x, y, m->paper, 1);
    } else {
        bw_box(c, x, y, UI_DIPLOMA_W, UI_DIPLOMA_H, 0, 255);
    }
}

void harmonia_diploma(EidosUiCtx *c, UiDiplomaPage *m)
{
    static const u32 k_frame[3] = { 0x3C2408u, 0xD8A848u, 0x7C5418u };
    const int foot = bw_foot(c, &m->in), x = (m->in.w - UI_DIPLOMA_W) / 2, y = (foot - UI_DIPLOMA_H) / 2;
    const int left = m->in.safe_l + 20, right = m->in.w - m->in.safe_r - 36;
    int i;

    for (i = 0; i < foot; i++) {
        bw_box(c, 0, i, m->in.w, 1, i % 6 < 2 ? 0x0C3850u : i % 6 < 4 ? 0x104460u : 0x0A3048u, 255);
    }
    for (i = 0; i < 3; i++) {
        bw_box(c, x - 14 + 4 * i, y - 14 + 4 * i, UI_DIPLOMA_W + 28 - 8 * i, UI_DIPLOMA_H + 28 - 8 * i, k_frame[i], 255);
    }
    bw_box(c, x - 10, y + UI_DIPLOMA_H + 14, UI_DIPLOMA_W + 16, 14, 0, 60);
    paper(c, m, x, y);
    for (i = 0; i < 2; i++) {
        const int cx = i ? right : left;

        bw_box(c, cx, y - 10, 16, UI_DIPLOMA_H + 20, 0x082838u, 255);
        bw_box(c, cx + 2, y - 10, 12, UI_DIPLOMA_H + 20, 0xC02838u, 255);
        bw_box(c, cx + 6, y - 10, 4, UI_DIPLOMA_H + 20, 0xF86070u, 255);
    }
    memset(&m->panel, 0, sizeof m->panel);
    bw_hints(c, &m->in, &m->hints, 0);
}

#define HUE  0xD8A010u
#define BAND 41

void plasma_diploma(EidosUiCtx *c, UiDiplomaPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - BAND, left = m->in.safe_l, right = m->in.w - m->in.safe_r;
    const int x = (m->in.w - UI_DIPLOMA_W) / 2, y = 16 + (line - 212) / 2, ty = line + 12;
    const u32 top = rx_mix(HUE, 0xFFFFFFu, 20, 100), bot = rx_mix(HUE, 0x101014u, 60, 100);
    int i, at, rim;

    for (i = 0; i < foot; i++) {
        bw_box(c, 0, i, m->in.w, 1, rx_mix(rx_mix(0x0C0C0Cu, HUE, 20, 100), rx_mix(0x1C1C1Cu, HUE, 42, 100), i, foot - 1), 255);
    }
    /* the light: the two bars behind the paper are left out */
    for (i = -4; i < (m->in.w + line / 2) / 104 + 1; i++) {
        at = x - 202 + 104 * i;
        if (i != 2 && i != 3 && at + 46 + (line + 4) / 2 > 0) {
            plasma_lean(c, at, 0, 46, line + 4, top, bot, 70);
        }
    }
    rim = line - y - UI_DIPLOMA_H > 4 ? 4 : 10;       /* where the band is close it goes on below it */
    bw_box(c, x - 3, y - 3, UI_DIPLOMA_W + 6, UI_DIPLOMA_H + rim + 2, 0x141414u, 255);
    bw_box(c, x - 2, y - 2, UI_DIPLOMA_W + 4, UI_DIPLOMA_H + rim, 0xFFFFFFu, 255);
    paper(c, m, x, y);
    plasma_band(c, 0, line, m->in.w, BAND, 255);
    at = bw_text(c, left + 14, ty, m->player, 0xFFFFFFu, 0x101014);
    if (at + 20 + ui_text_w(m->what, UI_FONT_LARGE) <= right - 12) {
        bw_text_right(c, right - 12, ty, m->what, 0xF0C858u, 0x101014);
    } else {
        bw_text_small(c, at + 20, ty + 2, right - 12 - at - 20, m->what, 0xF0C858u, 0x101014, 0);
    }
    memset(&m->panel, 0, sizeof m->panel);
    bw_hints(c, &m->in, &m->hints, 0);
}
