/*
 * engine/ui/pages/bw_hall.c -- the Hall of Fame record.  Harmonia: the DS's
 * hall at twice its size, the team on its ellipse, and the frame of the DS's
 * upper screen with the team or the chosen one.  Plasma: a leaning plate in
 * its type's colour for each, the chosen one's opens.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../fine.h"
#include "../ui_lang.h"

#define PALE 0xF8F8F8u

static const UiSpot k_nowhere;

static void spots_clear(UiHallPage *m)
{
    int i;

    for (i = 0; i < UI_HALL_MONS; i++) {
        m->mon[i].spot = m->mon[i].row = k_nowhere;
    }
    m->prev = m->next = k_nowhere;
}

/* The front picture k times as large, its frame's foot on row `foot`, `dark` of 256 parts of the colour in it. */
static void front(EidosUiCtx *c, const UiHallMon *h, int x, int foot, int k, u32 rgb, int dark)
{
    const UiImage *f = ui_mon_front((u16)h->mon.species, (u8)h->mon.form, h->mon.gender, h->mon.shiny);

    if (f != NULL) {
        fx_image(c, (float)(x - (int)f->w * k / 2), (float)(foot - (int)f->h * k), f, 3 * k, 255, rgb, dark);
    }
}

static const char *level_of(const UiHallMon *h, char *t, size_t n)
{
    snprintf(t, n, "%s%d", ui_tr("Lv."), h->mon.level);
    return t;
}

/* A name in a place w wide, its sign behind it. */
static void name_sign(EidosUiCtx *c, const UiPageMon *p, int x, int y, int w, u32 ink, s32 shadow, int gap)
{
    bw_text_in(c, x, y, w, p->name, ink, shadow, 0);
    if (p->gender < 2) {
        ui_gender(c, x + ui_min(ui_text_w(p->name, UI_FONT_LARGE), w) + gap, y, p->gender, UI_FONT_LARGE);
    }
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

#define INK   0x380808
#define GOLD  0xE0A038u
#define PANEL 168

static void h_frame(EidosUiCtx *c, int x, int y, int w, int h)
{
    static const u32 line[4] = { 0x50200Cu, 0xE0A038u, 0xB07820u, 0x50200Cu };
    int i;

    for (i = 0; i < 4; i++) {
        harmonia_oct(c, x, y, w, h, 10, i, line[i], line[i], 255);
    }
    harmonia_oct(c, x, y, w, h, 10, 4, 0x681010u, 0x580C0Cu, 255);
}

/* The hall's floor, the DS's Poke Ball (a/2/1/3, screen 2: 164 x 84 dots) twice as large. */
static void h_floor(EidosUiCtx *c, int cx, int cy)
{
    int x, y;

    for (y = -84; y < 84; y++) {
        int from = 0, on = 0;

        for (x = -164; x <= 164; x++) {
            const double u = (x + 0.5) / 2.0, v = (y + 0.5) / 2.0, r = u * u / 6724.0 + v * v / 1764.0;
            int now = 0;

            if (x < 164 && r <= 1.0) {
                if (u * u / 529.0 + v * v / 162.5625 > 1.0) {
                    now = v > 2.25 || v < -2.25;
                } else {
                    now = u * u / 240.25 + v * v / 56.25 < 1.0
                          || (u * u / 361.0 + v * v / 105.0625 < 1.0 && u * u / 309.76 + v * v / 82.81 > 1.0);
                }
            }
            if (now && !on) {
                from = x;
            } else if (!now && on) {
                bw_box(c, cx + from, cy + y, x - from, 1, (cy + y) & 2 ? 0x9C8468u : 0x94805Fu, 255);
            }
            on = now;
        }
    }
}

/* The light under the one that is looked at. */
static void h_light(EidosUiCtx *c, int cx, int cy, int foot)
{
    int y;

    for (y = -34; y < 34 && cy + y < foot; y++) {
        const double d = (y + 0.5) / 34.0;
        const int w = (int)(97.0 * sqrt(1.0 - d * d)), q = d * d < 0.77 ? (int)(88.0 * sqrt(1.0 - d * d / 0.77)) : 0;

        bw_box(c, cx - w, cy + y, 2 * w, 1, 0xF8D070u, 255);
        if (q > 0) {
            bw_box(c, cx - q, cy + y, 2 * q, 1, 0xF8B040u, 255);
        }
    }
}

/* A place's x, moved so that nothing of the picture (twice its size) is cut by the page's side or the frame. */
static int h_inside(const UiImage *f, int x, int from, int to)
{
    int l = (int)f->w, r = -1, i, k;

    for (k = 0; k < (int)f->h; k++) {
        for (i = 0; i < (int)f->w; i++) {
            if (f->rgba[4 * (k * (int)f->w + i) + 3] != 0) {
                l = ui_min(l, i);
                r = ui_max(r, i);
            }
        }
    }
    if (r < 0) {
        return x;
    }
    x += ui_max(0, from - (x - (int)f->w + 2 * l));
    return x - ui_max(0, x - (int)f->w + 2 * r + 2 - to);
}

/* The team, those at the back first. */
static void h_team(EidosUiCtx *c, UiHallPage *m, int cx, int cy, int from, int to)
{
    int order[UI_HALL_MONS], i, j;

    for (i = 0; i < m->n; i++) {
        order[i] = i;
        for (j = i; j > 0 && sin(m->mon[order[j]].angle * 0.01745329252) < sin(m->mon[order[j - 1]].angle * 0.01745329252) - 0.0002; j--) {
            const int t = order[j];

            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    }
    for (i = 0; i < m->n; i++) {
        UiHallMon *h = &m->mon[order[i]];
        const double a = h->angle * 3.14159265358979 / 180.0;
        const int y = cy + 2 * (int)floor(sin(a) * 44.0 + 0.5);
        int x = cx + 2 * (int)floor(cos(a) * 100.0 + 0.5);

        const UiImage *f = ui_mon_front((u16)h->mon.species, (u8)h->mon.form, h->mon.gender, h->mon.shiny);

        if (f != NULL) {
            x = h_inside(f, x, from, to);
        }
        /* (the DS's place is the picture's middle, also of one that is taller than its frame) */
        front(c, h, x, y + (f != NULL ? (int)f->h : 0), 2, 0x080202u, h->dark * 16);
        h->spot = bw_spot(x - 56, y - 60, 112, 140);
    }
}

static void h_one(EidosUiCtx *c, const UiHallMon *h, int x, int y)
{
    char t[16];
    int i, end;

    h_frame(c, x, y, PANEL, 306);
    bw_text_right(c, x + PANEL - 14, y + 17, level_of(h, t, sizeof t), PALE, INK);
    end = PANEL - 28 - ui_text_w(t, UI_FONT_LARGE) - 18;
    name_sign(c, &h->mon, x + 14, y + 17, end, PALE, INK, 3);
    bw_text_in(c, x + 14, y + 53, PANEL - 28, h->nick, PALE, INK, 0);
    bw_text_in(c, x + 14, y + 89, PANEL - 28, h->trainer, PALE, INK, 0);
    for (i = 0; i < 3; i++) {
        bw_box(c, x + 12, y + 35 + 36 * i, PANEL - 24, 1, GOLD, 255);
    }
    for (i = 0; i < 4; i++) {
        if (h->move[i][0] != '\0') {
            bw_box(c, x + 12, y + 145 + 36 * i, 2, 8, GOLD, 255);
            bw_text_in(c, x + 22, y + 140 + 36 * i, PANEL - 36, h->move[i], PALE, INK, 0);
        }
    }
}

static void h_list(EidosUiCtx *c, UiHallPage *m, int x, int middle)
{
    const int high = 18 + 48 * m->n, y0 = middle - high / 2;
    char t[16];
    int i;

    h_frame(c, x, y0, PANEL, high);
    for (i = 0; i < m->n; i++) {
        UiHallMon *h = &m->mon[i];
        const int y = y0 + 9 + 48 * i, ty = y + ui_text_y(48, UI_FONT_LARGE);

        if (i > 0) {
            bw_box(c, x + 12, y, PANEL - 24, 1, 0x9C6828u, 255);
        }
        if (h->mon.icon != NULL) {
            ui_image(c, x + 9, y + 6, h->mon.icon, 1);
        }
        name_sign(c, &h->mon, x + 42, ty, 68, PALE, INK, 2);
        bw_text_right(c, x + PANEL - 13, ty, level_of(h, t, sizeof t), PALE, INK);
        h->row = bw_spot(x, y, PANEL, 48);
    }
}

void harmonia_hall(EidosUiCtx *c, UiHallPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l + ui_max(0, m->in.w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int dy = ui_max(0, foot - 343) / 2, look = m->step == UI_HALL_ONE;
    const int cx = left + (m->n == 4 || m->n == 5 ? 241 : 234), end = m->in.w - m->in.safe_r - 12;
    int y, x;

    spots_clear(m);
    for (y = 0; y < foot; y++) {
        bw_box(c, 0, y, m->in.w, 1, y & 2 ? 0x701010u : 0x641010u, 255);
    }
    h_floor(c, cx, 226 + dy);
    if (look) {
        h_light(c, cx, 310 + dy, foot);
    }
    h_team(c, m, cx, 170 + dy, m->in.safe_l, left + 476);
    /* the first line of the DS's upper screen */
    bw_box(c, 0, 0, m->in.w, 22, 0x280808u, 255);
    x = bw_text(c, m->in.safe_l + 12, 3, m->what, PALE, 0x501010);
    bw_text(c, ui_max(x + 12, m->in.safe_l + 198), 3, m->date, 0xF85050u, 0x501010);
    if (m->records > 1 && !look) {
        const int w = ui_text_w(m->number, UI_FONT_LARGE);

        bw_text_right(c, end - 12, 3, m->number, PALE, 0x501010);
        bw_arrow(c, end - 24 - w, 6, -1, m->at > 0 ? PALE : 0x885050u);
        bw_arrow(c, end - 5, 6, 1, m->at + 1 < m->records ? PALE : 0x885050u);
        m->prev = bw_spot(end - 36 - w, 0, 24 + w / 2, 24);
        m->next = bw_spot(end - 12 - w / 2, 0, 24 + w / 2, 24);
    } else {
        bw_text_right(c, end, 3, m->number, PALE, 0x501010);
    }
    if (look) {
        h_one(c, &m->mon[m->cur], left + 468, 30 + dy);
    } else {
        h_list(c, m, left + 468, 183 + dy);
    }
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define HUE    0xC03028u
#define SHADE  0x101014
#define BAND_H 77
#define PLATE  266              /* the plates' height on a page of 343 rows */

/* The six places of a full team stand a little aside from their plates' middles, as the page was drawn. */
static int p_middle(const UiHallPage *m, int i, int xb, int w, int l, int r)
{
    if (m->n < UI_HALL_MONS || (m->step == UI_HALL_ONE && m->cur == 0)) {
        return (l + r) / 2;
    }
    if (m->step == UI_HALL_TEAM) {
        return xb + w / 2 + (i & 1 ? 38 : 76);
    }
    return i == m->cur ? xb + w / 2 + 80 : xb + w / 2 + (i & 1 ? 48 : 80);
}

static void p_plates(EidosUiCtx *c, UiHallPage *m, int high, int left)
{
    const int n = m->n, look = m->step == UI_HALL_ONE, up = high - PLATE, tail = m->in.w - left - 640 + 190;
    const int part = n == 1 ? 0 : look ? (m->cur ? 78 + (6 - n) * 20 : 68 + (6 - n) * 17) : 648 / n;
    const int open = n == 1 ? 780 : look ? 596 - (n - 1) * part : 0;
    int i, k, x = left - 66;

    for (i = 0; i < n; i++) {
        UiHallMon *h = &m->mon[i];
        const int sel = look && i == m->cur, w = n == 1 ? 776 : (sel ? open : part) - 4, xb = look ? x : left - 62 + 648 * i / n;
        const int big = sel || (!look && n < 4), hue = (int)ui_type_color(h->type);
        const int fy = up / 2 + (sel ? 196 : big ? i & 1 ? 252 : n == 1 ? 246 : 228 : i & 1 ? look ? 212 : 240 : look ? 146 : 166);
        const int my = fy - (big ? 80 : 40), from = i > 0 ? xb : xb - 150 - left, last = i == n - 1;
        const int to = last ? xb + w + tail : xb + w;
        const int l = ui_max(i > 0 ? xb + (high - my) / 2 : left, left), r = last ? left + 640 : xb + w + (high - my) / 2;

        x += w + 4;
        plasma_lean(c, from, 0, to - from, high, rx_mix((u32)hue, 0x101014u, sel ? 85 : look ? 40 : 70, 100),
                    rx_mix((u32)hue, 0x101014u, sel ? 45 : look ? 16 : 34, 100), 255);
        if (sel && i > 0) {
            plasma_lean(c, xb, 0, 3, high, 0xFFFFFFu, 0xFFFFFFu, 255);
        }
        if (sel && !last) {
            plasma_lean(c, xb + w - 3, 0, 3, high, 0xFFFFFFu, 0xFFFFFFu, 255);
        }
        front(c, h, p_middle(m, i, xb, w, l, r), fy, big ? 2 : 1, 0x101014u, look && !sel ? 90 : 0);
        h->spot = bw_spot(from + LEAN(high), 0, to - from, high);
        h->spot.lean_l = h->spot.lean_r = 0.5f;
        for (k = 0; sel && k < 4; k++) {
            const int y = high - 50 + 22 * (k >> 1), a = (i > 0 ? xb + (high - y - 10) / 2 : left), b = last ? left + 640 : xb + w + (high - y - 10) / 2;
            int q = (a + b) / 2 - 100 + 94 * (k & 1) + (n == 1 ? (238 - (y - up)) / 2 : 0) + (m->cur == 0 && n > 4 ? 4 : 0);

            if (n == UI_HALL_MONS && m->cur > 0) {
                q = xb + 8 + 94 * (k & 1) + (high - 20 - y) / 2;
            }
            if (h->move[k][0] != '\0') {
                plasma_lean(c, q, y, 90, 20, 0, 0, 150);
                bw_text_in(c, q + 14, y + ui_text_y(20, UI_FONT_LARGE), 78, h->move[k], 0xFFFFFFu, SHADE, 0);
            }
        }
    }
}

/* The names under the plates. */
static void p_names(EidosUiCtx *c, UiHallPage *m, int left, int y)
{
    const int step = 612 / m->n, w = ui_min(step - 5, 210);
    char t[16];
    int i;

    for (i = 0; i < m->n; i++) {
        UiHallMon *h = &m->mon[i];
        const int x = left + 5 + step * i + (step - 5 - w) / 2, low = m->n < 4, at = y + (low ? 34 : 31);
        const u32 hue = ui_type_color(h->type);

        plasma_chip(c, x, at, w, low ? 34 : 42, hue, 0, 255);
        level_of(h, t, sizeof t);
        if (low) {
            const int ty = at + ui_text_y(34, UI_FONT_LARGE);

            name_sign(c, &h->mon, x + 30, ty, w - 90, 0xFFFFFFu, SHADE, 3);
            bw_text_right(c, x + w + 2, ty, t, RX_ACCENT, SHADE);
        } else {
            name_sign(c, &h->mon, x + 30, at + 2, 70, 0xFFFFFFu, SHADE, 2);
            bw_text(c, x + 21, at + 21, t, RX_ACCENT, SHADE);
        }
        h->row = bw_spot(x, at, w + 5, low ? 34 : 42);
    }
}

void plasma_hall(EidosUiCtx *c, UiHallPage *m)
{
    const int foot = bw_foot(c, &m->in), y = foot - BAND_H, look = m->step == UI_HALL_ONE, ty = y + 6 + ui_text_y(20, UI_FONT_LARGE);
    const int left = m->in.safe_l + ui_max(0, m->in.w - m->in.safe_l - m->in.safe_r - 640) / 2, right = left + 628;
    const int ry = y + 34 + ui_text_y(34, UI_FONT_LARGE), plate = ui_max(left + 130, left + 14 + ui_text_w(m->top.title, UI_FONT_LARGE) + 24);
    char t[128];

    spots_clear(m);
    plasma_page_ground(c, HUE, m->in.w, foot);
    p_plates(c, m, y, left);
    plasma_band(c, 0, y, m->in.w, BAND_H, 255);
    bw_text(c, left + 14, ty, m->top.title, 0xFFFFFFu, SHADE);
    plasma_key_plate(c, plate, y + 6, ui_max(84, ui_text_w(m->record, UI_FONT_LARGE) + 26), 20, m->record, HUE, !look, NULL);
    if (m->records > 1 && !look) {
        const int end = plate + ui_max(84, ui_text_w(m->record, UI_FONT_LARGE) + 26);

        bw_arrow(c, plate - 8, y + 11, -1, m->at > 0 ? 0xFFFFFFu : 0x606068u);
        bw_arrow(c, end + 14, y + 11, 1, m->at + 1 < m->records ? 0xFFFFFFu : 0x606068u);
        m->prev = bw_spot(plate - 16, y, (end - plate) / 2 + 16, 30);
        m->next = bw_spot((plate + end) / 2, y, (end - plate) / 2 + 26, 30);
    }
    snprintf(t, sizeof t, "%s %s", m->what, m->date);
    bw_text_right(c, right, ty, t, 0xF0D8D8u, SHADE);
    if (!look) {
        p_names(c, m, left, y);
    } else {
        const UiHallMon *h = &m->mon[m->cur];
        const u32 hue = ui_type_color(h->type);

        plasma_chip(c, left + 5, y + 34, 210, 34, hue, 1, 255);
        name_sign(c, &h->mon, left + 32, ry, 120, RX_INK, (s32)RX_INK_SH, 3);
        level_of(h, t, sizeof t);
        bw_text_right(c, left + 214, ry, t, RX_INK, (s32)RX_INK_SH);
        plasma_chip(c, left + 221, y + 34, 210, 34, 0x8C8C94u, 0, 255);
        bw_text_in(c, left + 246, ry, 184, h->nick, PALE, SHADE, 0);
        plasma_chip(c, left + 437, y + 34, 180, 34, 0x8C8C94u, 0, 255);
        bw_text_in(c, left + 462, ry, 154, h->trainer, PALE, SHADE, 0);
    }
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, HUE);
}
