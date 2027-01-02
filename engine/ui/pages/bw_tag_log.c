/*
 * engine/ui/pages/bw_tag_log.c -- the Tag Log.  Harmonia: the C-Gear's
 * screen over the whole page, the passers-by as its hexagons and the chosen
 * one on a golden card.  Plasma: the names on the wall at the left, the
 * chosen one and the place before the map at the right; the profile's lines
 * come in over the map.
 */
#include <stdio.h>

#include "bw_parts.h"

#define PALE   0xF8F8F8u
#define SHADE  0x101014
#define INK    0x504010u        /* on the golden card */
#define NAME   0x705000u
#define GOLD_S 0xF8E080
#define HUE    0xE03028u        /* Plasma's page */
#define BAND   71

static void face_at(EidosUiCtx *c, const UiImage *im, int cx, int foot)
{
    if (im != NULL) {
        ui_image(c, cx - im->w / 2, foot - im->h, im, 1);
    }
}

/* What they were doing: on one line, or on two of the small letters (the Italian words have a line break). */
static void doing_at(EidosUiCtx *c, int x, int y, int w, const char *s)
{
    char one[200];
    int i;

    for (i = 0; s[i] != '\0' && i < (int)sizeof one - 1; i++) {
        one[i] = s[i] == '\n' ? ' ' : s[i];
    }
    one[i] = '\0';
    if (ui_text_w(one, UI_FONT_LARGE) <= w || ui_wrap(one, w, UI_FONT_SMALL, NULL, NULL) < 2) {
        bw_text_in(c, x, y, w, one, 0xF8F8F8u, SHADE, 0);
    } else {
        (void)ui_text_wrapped(c, x, y - 1, w, 9, 2, one, R(0xF8F8F8u), (s32)R(SHADE), UI_FONT_SMALL);
    }
}

/* The map, `num` / 2 as large, its dot (0, 0) at (ox, oy), row y0 to y1 of the page and from column left(y) on. */
static void map_rows(EidosUiCtx *c, const UiImage *map, int ox, int oy, int num, int y0, int y1, int x0, int lean, int right)
{
    int y;

    for (y = y0; map != NULL && y < y1; y++) {
        const int at = ui_max(ox, x0 - (lean ? (y - y0) / 2 : 0)), sy = (y - oy) * 2 / num, sx = (at - ox) * 2 / num;
        const int n = ui_min(right - at, (map->w - sx) * num / 2);

        if (n > 0 && sy >= 0 && sy < map->h && sx < map->w) {
            bw_picture_row(c, at, y, n, map, sx, sy, 2, num, 0, 255);
        }
    }
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

static void h_row(EidosUiCtx *c, UiTagLogPage *m, int i, int right)
{
    const int there = i < m->n, on = there && i == m->cur, y = 38 + 36 * i, cx = m->in.safe_l + (i & 1 ? 56 : 40), x = cx + 26;
    UiTagRow *r = &m->row[i];
    const u32 line = on ? PALE : !there ? 0x12402Au : r->hover ? 0x80E0A8u : 0x30A868u;
    int k;

    if (there) {
        harmonia_oct(c, x - 14, y + 2, right - x + 14, 31, 6, 0, line, line, 255);
        harmonia_oct(c, x - 14, y + 2, right - x + 14, 31, 6, on ? 2 : 1, on ? 0x1880C8u : 0x0C2C1Cu, on ? 0x005088u : 0x081C10u, 255);
    }
    bw_hexagon(c, cx, y + 17, 22, 17, on ? 3 : 2, line, !there ? 0x08140Cu : on ? r->rgb : rx_mix(r->rgb, 0x101014u, 38, 100), 255);
    if (!there) {
        return;
    }
    face_at(c, r->face, cx, y + 28);
    bw_text_in(c, x + 4, y + 3, right - 66 - x, r->name, PALE, on ? 0x083050 : SHADE, 0);
    bw_text_in(c, x + 4, y + 16, right - 14 - x, r->greeting, on ? 0xD0F0FFu : 0x90D8B0u, on ? 0x083050 : SHADE, 0);
    for (k = 0; k < 5; k++) {
        bw_box(c, right - 46 + 8 * k, y + 8, 5, 5, k < r->rank ? 0xF8D048u : on ? 0x003860u : 0x143828u, 255);
    }
    r->spot = bw_spot(cx - 22, y, right - cx + 22, 35);
}

static void h_card(EidosUiCtx *c, UiTagLogPage *m, int x, int y, int h)
{
    static const u32 k_edge[4] = { 0x50200Cu, 0xE0A038u, 0xB07820u, 0x50200Cu };
    const int map_h = h - 228, there = m->has_profile;
    int i;

    for (i = 0; i < 4; i++) {
        harmonia_oct(c, x, y, 262, h, 10, i, k_edge[i], k_edge[i], 255);
    }
    harmonia_oct(c, x, y, 262, h, 10, 4, 0xF8D048u, 0xE8B820u, 255);
    bw_text_in(c, x + 16, y + 12, 150, m->profile_title, 0x604400u, GOLD_S, 0);
    for (i = 0; i < UI_TAG_FACTS; i++) {
        const int yy = y + 34 + 18 * i, right = x + (i < 4 ? 166 : 246), name = ui_text_w(m->fact[i].label, UI_FONT_LARGE);
        const int w = ui_min(ui_text_w(m->fact[i].value, UI_FONT_LARGE), right - x - 22 - ui_min(name, 70));

        bw_text_in(c, x + 16, yy, right - x - 22 - w, m->fact[i].label, NAME, GOLD_S, 0);
        if (there) {
            bw_text_in(c, right - w, yy, w, m->fact[i].value, INK, GOLD_S, 0);
        }
        bw_box(c, x + 16, yy + 15, right - x - 16, 1, 0xF8E898u, 255);
    }
    bw_box(c, x + 174, y + 10, 74, 78, 0x806010u, 255);
    bw_box(c, x + 175, y + 11, 72, 76, there ? 0xF8F0B0u : 0xE8C850u, 255);
    if (!there) {
        bw_box(c, x + 16, y + 178, 230, map_h + 38, 0xD8B030u, 255);
        return;
    }
    if (m->picture != NULL) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + 175, y + 11, 72, 76);
        ui_image(c, x + 213 - m->picture->w / 2, y + 87 - m->picture->h, m->picture, 1);
        ui_pop(c, 0, 0, &saved);
    }
    if (m->rank_mark != NULL) {
        ui_image(c, x + 246 - m->rank_mark->w, y + 86 - m->rank_mark->h, m->rank_mark, 1);
    }
    bw_text_in(c, x + 16, y + 127, 230, m->sentence, INK, GOLD_S, 0);
    for (i = 0; i < 2; i++) {
        const int w = ui_text_w(m->count_of[i].value, UI_FONT_LARGE);

        bw_text_in(c, x + 16, y + 144 + 16 * i, 222 - w, m->count_of[i].label, 0x604400u, GOLD_S, 0);
        bw_text_right(c, x + 246, y + 144 + 16 * i, m->count_of[i].value, INK, GOLD_S);
    }
    bw_box(c, x + 16, y + 178, 230, map_h + 38, INK, 255);
    if (m->map != NULL) {
        const int on = m->map_x != UI_NO_VALUE, px = on ? m->map_x : 129, py = on ? m->map_y : 82;
        const int sx = ui_clamp(16, ui_max(px - 210, 0), ui_clamp(px - 16, 0, m->map->w - 226));
        const int most = ui_max(m->map->h - map_h, 0), sy = ui_clamp(ui_clamp(40, py - map_h + 6, py - 22), 0, most);
        const int left = x + 18, top = y + 180, tall = ui_min(map_h, m->map->h);
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, left, top, 226, tall);
        ui_image(c, left - sx, top - sy, m->map, 1);
        if (on) {
            face_at(c, m->row[m->cur].face, left + px - sx, top + py - sy + 3);
            if (m->doing_mark != NULL) {
                ui_image(c, left + px - sx - 22 - m->doing_mark->w / 2, top + py - sy - 8 - m->doing_mark->h / 2, m->doing_mark, 1);
            }
        }
        ui_pop(c, 0, 0, &saved);
    }
    bw_box(c, x + 18, y + h - 48, 226, 34, 0x101014u, 255);
    bw_text_in(c, x + 24, y + h - 48, 216, m->came, PALE, SHADE, 0);
    doing_at(c, x + 24, y + h - 32, 216, m->doing);
}

void harmonia_tag_log(EidosUiCtx *c, UiTagLogPage *m)
{
    const int foot = bw_foot(c, &m->in), right = m->in.w - m->in.safe_r - 298, bottom = foot - 29;
    const int more = m->count > (m->shown = ui_clamp((foot - 87) / 36, 1, UI_TAG_ROWS));
    char t[100];
    int x, y, i;

    bw_box(c, 0, 0, m->in.w, foot, 0x101014u, 255);
    harmonia_gear_screen(c, 2, m->in.w - 4, foot);
    x = m->in.safe_l + 72 + ui_min(ui_text_w(m->top.title, UI_FONT_LARGE), 120) + 12;
    bw_text(c, m->in.safe_l + 36, 18, m->top.clock, 0x20C060u, 0x062010);
    bw_text_in(c, m->in.safe_l + 72, 18, 120, m->top.title, PALE, 0x202428, 0);
    snprintf(t, sizeof t, "%s  %s", m->people, m->total);
    bw_text_in(c, x, 18, right - 44 - x, t, 0x20C060u, 0x062010, 0);
    bw_box(c, right - 62, 20, 26, 9, 0x20C060u, 255);
    bw_box(c, right - 61, 21, 24, 7, 0x060A06u, 255);
    for (i = 0; i < 3; i++) {
        bw_box(c, right - 59 + 7 * i, 22, 6, 5, 0x20C060u, 255);
    }
    for (i = 0; i < m->shown; i++) {
        h_row(c, m, i, right - (more ? 40 : 26));
    }
    if (more) {
        const int h = 36 * m->shown - 4, tall = ui_max(h * m->shown / m->count, 12);

        y = 40 + (h - tall) * m->first / (m->count - m->shown);
        bw_box(c, right - 24, 40, 6, h, 0x0C2C1Cu, 255);
        bw_box(c, right - 23, y, 4, tall, 0x30A868u, 255);
        bw_note_bar(right - 28, 40, 14, h, m->first, m->shown, m->count);
    }
    harmonia_say(c, m->in.safe_l + 24, bottom - 20, right - 34 - m->in.safe_l, 30, m->news);
    i = ui_min(foot - 343, 68);
    h_card(c, m, m->in.w - m->in.safe_r - 288, 14 + (foot - 343 - i) / 2, 312 + i);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

static void p_row(EidosUiCtx *c, UiTagLogPage *m, int i, int wall)
{
    const int h = 31, y = 32 + 34 * i, e = wall - 12 - (y + h) / 2, there = i < m->n, on = there && i == m->cur, l = m->in.safe_l;
    UiTagRow *r = &m->row[i];
    int k;

    rx_slab(c, y, h, 0, 0, (e + h / 2) * FP, e * FP, 0, h, 0, 0, 0x101014u, 0x101014u, !there ? 70 : r->hover ? 210 : 150);
    if (!there) {
        return;
    }
    if (on) {
        rx_slab(c, y, h, 0, 0, (e + h / 2) * FP, e * FP, 0, h, 0, 0, 0xFFFFFFu, 0xDCDEE8u, 255);
    }
    rx_slab(c, y, h, (e + h / 2 - 6) * FP, (e - 6) * FP, (e + h / 2) * FP, e * FP, 0, h, 0, 0, rx_mix(r->rgb, 0xFFFFFFu, 40, 100),
            r->rgb, on ? 255 : 90);
    face_at(c, r->face, l + 26, y + 26);
    bw_text_in(c, l + 48, y, e - l - 110, r->name, on ? RX_INK : PALE, on ? (s32)RX_INK_SH : SHADE, 0);
    bw_text_in(c, l + 48, y + 14, e - l - 110, r->greeting, on ? 0x606068u : 0xE0C8C8u, on ? -1 : SHADE, 0);
    for (k = 0; k < 5; k++) {
        const u32 rgb = k < r->rank ? RX_ACCENT : on ? 0xB0B0B8u : 0x503030u;

        plasma_lean(c, e - 54 + 8 * k, y + 12, 5, 6, rgb, rgb, 255);
    }
    r->spot = bw_spot(0, y, e + h / 2, h);
    r->spot.lean_r = 0.5f;
}

static void p_map(EidosUiCtx *c, UiTagLogPage *m, int wall, int line)
{
    const int on = m->map_x != UI_NO_VALUE, px = on ? m->map_x : 128, py = on ? m->map_y : 84;
    const int k = ui_max((2 * (line - 110) + 167) / 168, 3), vis = (line - 110) * 2 / k;
    const int top = ui_clamp(ui_clamp(34, py - vis + 12, py - 40), 0, ui_max(m->map != NULL ? m->map->h - vis : 0, 0));
    const int y = 110 + (py - top) * k / 2, slope = wall + 3 - y / 2;
    int ox = m->in.w - 491 * k / 4;

    ox = ui_max(ox, slope + 28 - px * k / 2);
    if (m->map == NULL) {
        return;
    }
    map_rows(c, m->map, ox, 110 - top * k / 2, k, 110, line, wall + 3 - 55, 1, m->in.w);
    bw_box(c, wall - 52, 109, m->in.w - wall + 52, 1, 0xFFFFFFu, 90);
    if (on) {
        const int x = ox + px * k / 2;

        bw_ring(c, x, y, 11, 0xFFFFFFu);
        face_at(c, m->row[m->cur].face, x, y - 9);
        if (m->doing_mark != NULL) {
            ui_image(c, x - 26 - m->doing_mark->w / 2, y - 20 - m->doing_mark->h / 2, m->doing_mark, 1);
        }
    }
}

/* The profile's lines, `away` dots to the right of their place. */
static void p_facts(EidosUiCtx *c, UiTagLogPage *m, int wall, int away)
{
    const int right = m->in.w - m->in.safe_r - 12 + away;
    int i;

    for (i = 0; i < 6; i++) {
        const int y = 108 + 26 * i, x = wall + 10 - (y + 24) / 2 + away, mid = y + ui_text_y(24, UI_FONT_LARGE);
        const char *name = i < 4 ? m->fact[i + 1].label : m->count_of[i - 4].label;
        const char *value = i < 4 ? m->fact[i + 1].value : m->count_of[i - 4].value;
        const int w = ui_min(ui_text_w(value, UI_FONT_LARGE), right - x - 16 - ui_min(ui_text_w(name, UI_FONT_LARGE) + 8, 120));

        rx_slab(c, y, 24, (x + 12) * FP, x * FP, (m->in.w + away) * FP, (m->in.w + away) * FP, 0, 24, 0, 0, 0x101014u, 0x101014u, 150);
        bw_text_in(c, x + 16, mid, right - w - 8 - x - 16, name, rx_mix(HUE, 0xFFFFFFu, 55, 100), SHADE, 0);
        bw_text_in(c, right - w, mid, w, value, 0xFFFFFFu, SHADE, 0);
    }
}

void plasma_tag_log(EidosUiCtx *c, UiTagLogPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - BAND, wall = 246 + m->in.safe_l + line / 2, l = m->in.safe_l;
    const int right = m->in.w - m->in.safe_r, more = m->count > (m->shown = ui_clamp((line - 34) / 34, 1, UI_TAG_ROWS));
    char t[100];
    int i, x, y;

    m->sheet = 1;
    plasma_page_ground(c, HUE, m->in.w, foot);
    for (y = 0; y < line; y++) {
        bw_box(c, 0, y, wall - y / 2, 1, 0x101014u, 120);
    }
    bw_text(c, l + 14, 8, m->top.title, 0xFFFFFFu, SHADE);
    x = l + 28 + ui_text_w(m->top.title, UI_FONT_LARGE);
    snprintf(t, sizeof t, "%s  %s", m->people, m->total);
    bw_text_in(c, x, 8, wall - 20 - x, t, RX_ACCENT, SHADE, 0);
    for (i = 0; i < m->shown; i++) {
        p_row(c, m, i, wall);
    }
    if (m->has_profile && m->slide < 256) {
        p_map(c, m, wall, line);
    }
    if (m->has_profile && m->slide > 0) {
        /* the ground comes back with the lines */
        const int away = (256 - m->slide) * (m->in.w - wall + 146) / 256;

        if (away > 0) {
            for (y = 109; y < line; y++) {
                const int from = wall + 3 - y / 2 + away;

                bw_box(c, from, y, m->in.w - from, 1, rx_mix(0x100C0Eu, HUE, 24, 100), 255);
            }
        }
        p_facts(c, m, wall, away);
    }
    rx_slab(c, 0, line, wall * FP, (wall - line / 2) * FP, (wall + 3) * FP, (wall + 3 - line / 2) * FP, 0, line, 0, 0, 0xFFFFFFu,
            0xFFFFFFu, 255);
    if (more) {
        const int h = 34 * m->shown - 3, tall = ui_max(h * m->shown / m->count, 12), at = 32 + (h - tall) * m->first / (m->count - m->shown);

        bw_box(c, l + 3, 32, 4, h, 0xFFFFFFu, 40);
        bw_box(c, l + 3, at, 4, tall, 0xFFFFFFu, 255);
        bw_note_bar(l, 32, 12, h, m->first, m->shown, m->count);
    }
    if (m->has_profile) {
        if (m->picture != NULL) {
            EidosUiRect saved;

            ui_push(c, 0, 0, &saved);
            ui_clip(c, wall - 30, 0, 130, 109);
            ui_image(c, wall + 56 - m->picture->w / 2, 100 - m->picture->h, m->picture, 1);
            ui_pop(c, 0, 0, &saved);
        }
        if (m->rank_mark != NULL) {
            ui_image(c, wall + 90 - m->rank_mark->w, 100 - m->rank_mark->h, m->rank_mark, 1);
        }
        bw_text_in(c, wall + 104, 24, right - wall - 110, m->fact[UI_TAG_NAME].value, 0xFFFFFFu, SHADE, 0);
        bw_text_in(c, wall + 104, 42, right - wall - 110, m->sentence, 0xE8E8F0u, SHADE, 0);
        bw_text_in(c, wall + 94, 62, right - wall - 100, m->came, RX_ACCENT, SHADE, 0);
        doing_at(c, wall + 84, 80, right - wall - 90, m->doing);
    }
    plasma_band(c, 0, line, m->in.w, BAND, 255);
    bw_text(c, l + 14, line + 9, m->own_title, rx_mix(HUE, 0xFFFFFFu, 55, 100), SHADE);
    x = l + 30 + ui_text_w(m->own_title, UI_FONT_LARGE);
    bw_text_in(c, x, line + 9, m->in.w / 2 - 4 - x, m->own_greeting, 0xFFFFFFu, SHADE, 0);
    bw_text_in(c, l + 14, line + 37, m->in.w / 2 - 20 - l, m->news, RX_ACCENT, SHADE, 0);
    x = m->in.w / 2 + 2;
    bw_box(c, x, line + 12, 1, 46, 0xFFFFFFu, 50);
    for (i = 0; i < 2; i++) {
        const int w = ui_text_w(m->own_count[i], UI_FONT_LARGE);

        bw_text_in(c, x + 18, line + 9 + 28 * i, right - 22 - w - x - 18, m->count_of[i].label, 0xC8C8D0u, SHADE, 0);
        bw_text_right(c, right - 14, line + 9 + 28 * i, m->own_count[i], 0xFFFFFFu, SHADE);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}
