/*
 * engine/ui/pages/bw_settings.c -- eidos' own settings as a page
 * (settings.h).  Harmonia: the DS's OPTIONS, its explanation at the left with
 * the tabs under each other, its notched rows at the right.  Plasma: a desk
 * of switches, every setting a rail from the white line to the right edge.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../padglyph.h"
#include "../ui_lang.h"

#define VIOLET   0x9478D8u
#define P_SHADE  0x101014
#define H_SHADE  0x303038
#define SLOTS    16             /* tabs in view at most */

static const UiSpot k_nowhere;

static void spots_clear(UiSettingsPage *m)
{
    int i, j;

    for (i = 0; i < m->n_row; i++) {
        UiSettingsRow *o = &m->row[i];

        o->spot = o->less = o->more = o->bar = k_nowhere;
        for (j = 0; j < UI_SETTINGS_VALUES; j++) {
            o->value[j].spot = k_nowhere;
        }
    }
    for (i = 0; i < UI_SETTINGS_TABS; i++) {
        m->tab_spot[i] = k_nowhere;
    }
    for (i = 0; i < m->ask.n; i++) {
        m->ask.spot[i] = k_nowhere;
    }
    m->ask.up = m->ask.down = m->ask.panel = m->panel = k_nowhere;
    m->tab_before = m->tab_after = k_nowhere;
}

/* The tabs in view: the open one is among them when it has just been opened, the arrows may leave it. */
static void tabs_window(UiSettingsPage *m, int slots)
{
    static int open = -1;

    if (m->tab != open || m->in.age == 0) {
        open = m->tab;
        m->tab_first = ui_clamp(m->tab_first, m->tab - slots + 1, m->tab);
    }
    m->tab_first = ui_clamp(m->tab_first, 0, ui_max(m->n_tab - slots, 0));
}

/* Whether every value has room in a cell w wide. */
static int cells_fit(const UiSettingsRow *o, int w)
{
    int i;

    for (i = 0; i < o->n; i++) {
        if (ui_text_w(o->value[i].label, UI_FONT_LARGE) > w) {
            return 0;
        }
    }
    return o->n > 0;
}

/* The words of a value that changes step by step, or is typed. */
static const char *said(const UiSettingsRow *o, char *t, size_t n)
{
    snprintf(t, n, "%s%s", o->kind == UI_SETTING_CHOICE && o->at >= 0 && o->at < o->n ? o->value[o->at].label : o->text,
             o->busy && o->kind != UI_SETTING_KEY ? "_" : "");
    return t;
}

/* What the row's value takes at least, so that a long name leaves it its room. */
static int value_least(const UiSettingsRow *o)
{
    char t[100];

    switch (o->kind) {
    case UI_SETTING_CHOICE:
    case UI_SETTING_NUMBER:
        return ui_clamp(ui_text_w(said(o, t, sizeof t), UI_FONT_LARGE) + 34, 84, 150);
    case UI_SETTING_BAR:
        return 130;
    case UI_SETTING_KEY:
        return 84;
    case UI_SETTING_TEXT:
    case UI_SETTING_INFO:
        return ui_min(ui_text_w(said(o, t, sizeof t), UI_FONT_LARGE), 150);
    default:
        return 0;
    }
}

typedef struct Ink {
    u32 now, dim;               /* the value that is set, the others */
    s32 shade, dim_shade;
    int half;                   /* half the way between the arrows at least */
} Ink;

/* < value > round the middle mx. */
static void step_value(EidosUiCtx *c, UiSettingsRow *o, int mx, int room, int y, int h, const Ink *k, u32 arrows)
{
    char t[100];
    const int words = ui_min(ui_text_w(said(o, t, sizeof t), UI_FONT_LARGE), room - 34), half = ui_max(words / 2 + 12, k->half);

    bw_text_in(c, mx - half + 6, y + ui_text_y(h, UI_FONT_LARGE), 2 * half - 12, t, k->now, k->shade, 1);
    bw_arrow(c, mx - half - 3, y + h / 2 - 4, -1, arrows);
    bw_arrow(c, mx + half - 2, y + h / 2 - 4, 1, arrows);
    o->less = bw_spot(mx - half - 12, y, 24, h);
    o->more = bw_spot(mx + half - 12, y, 24, h);
}

static void bar_value(EidosUiCtx *c, UiSettingsRow *o, int x, int w, int y, int h, const Ink *k, u32 rail)
{
    const int words = 44, bar = ui_min(w - words, 180), at = o->max > o->min
              ? bar * (ui_clamp(o->now, o->min, o->max) - o->min) / (o->max - o->min) : 0;

    bw_box(c, x, y + h / 2 - 3, bar, 6, 0x101014u, 255);
    bw_box(c, x + 1, y + h / 2 - 2, bar - 2, 4, rail, 255);
    bw_box(c, x + 1, y + h / 2 - 2, ui_clamp(at - 1, 0, bar - 2), 4, k->now, 255);
    bw_box(c, x + at - 3, y + h / 2 - 7, 6, 14, 0x101014u, 255);
    bw_box(c, x + at - 2, y + h / 2 - 6, 4, 12, 0xF8F8F8u, 255);
    bw_text_right(c, x + w, y + ui_text_y(h, UI_FONT_LARGE), o->text, k->now, k->shade);
    o->bar = bw_spot(x, y, bar, h);
}

/* The keyboard's key and the controller's button that do it, or what the row waits for. */
static void key_value(EidosUiCtx *c, const UiSettingsRow *o, int right, int w, int y, int h, const Ink *k)
{
    const int ty = y + ui_text_y(h, UI_FONT_LARGE);
    int x = right;

    if (o->busy || (o->pad < 0 && o->key[0] == '\0')) {
        const int words = ui_min(ui_text_w(o->text, UI_FONT_LARGE), w);

        bw_text_in(c, right - words, ty, words, o->text, o->busy ? k->now : k->dim, k->shade, 0);
        return;
    }
    if (o->pad >= 0) {
        x -= ui_pad_glyph_w(ui_pad_family(), o->pad);
        (void)ui_pad_glyph(c, x, y + (h - 13) / 2, ui_pad_family(), o->pad);
        x -= 8;
    }
    if (o->key[0] != '\0') {
        const int words = ui_min(ui_text_w(o->key, UI_FONT_LARGE), w - (right - x) - 10), cap = words + 10;

        bw_box(c, x - cap, y + 2, cap, h - 4, 0xE8E8F0u, 255);
        bw_box(c, x - cap + 1, y + 3, cap - 2, h - 6, 0x202028u, 255);
        bw_text_in(c, x - cap + 5, ty, words, o->key, 0xF8F8F8u, H_SHADE, 0);
    }
}

/* All that is no row of values beside each other. */
static void other_value(EidosUiCtx *c, UiSettingsRow *o, int x, int w, int y, int h, const Ink *k, u32 arrows, u32 rail)
{
    char t[100];
    int words;

    switch (o->kind) {
    case UI_SETTING_CHOICE:
    case UI_SETTING_NUMBER:
        step_value(c, o, x + w / 2, w, y, h, k, arrows);
        break;
    case UI_SETTING_BAR:
        bar_value(c, o, x, w, y, h, k, rail);
        break;
    case UI_SETTING_KEY:
        key_value(c, o, x + w, w, y, h, k);
        break;
    case UI_SETTING_TEXT:
    case UI_SETTING_INFO:
        words = ui_min(ui_text_w(said(o, t, sizeof t), UI_FONT_LARGE), w);
        bw_text_in(c, x + w - words, y + ui_text_y(h, UI_FONT_LARGE), words, t, o->kind == UI_SETTING_INFO ? k->dim : k->now, k->shade, 0);
        break;
    default:
        break;
    }
}

static void row_icon(EidosUiCtx *c, const UiImage *im, int x, int y, int h)
{
    EidosUiRect saved;

    ui_push(c, 0, 0, &saved);
    ui_clip(c, x, y + 1, 32, h - 2);
    ui_image(c, x + (32 - (int)im->w) / 2, y + (h - (int)im->h) / 2, im, 1);
    ui_pop(c, 0, 0, &saved);
}

/* The bar at the right edge: a finger may take it. */
static void side_bar(EidosUiCtx *c, const UiSettingsPage *m, int x, int y, int w, int h, u32 rail, int a)
{
    if (m->n_row > m->show) {
        const int part = ui_max(h * m->show / m->n_row, 12);

        bw_box(c, x, y, w, h, rail, a);
        bw_box(c, x, y + (h - part) * m->first / (m->n_row - m->show), w, part, 0xF8F8F8u, 255);
        bw_note_bar(x, y, w, h, m->first, m->show, m->n_row);
    }
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

#define H_STEP 26
#define H_ROW  23
#define TAB_Y  48

static void h_row(EidosUiCtx *c, UiSettingsPage *m, int i, int x, int y, int w)
{
    UiSettingsRow *const o = &m->row[i];
    const int sel = i == m->cur && o->kind != UI_SETTING_HEADING, ty = y + ui_text_y(H_ROW, UI_FONT_LARGE);
    const u32 edge = sel ? 0x58F0E0u : 0xE8E8F0u;
    const Ink k = { o->off ? 0x686870u : 0xF8D048u, sel ? 0x509890u : 0x686870u, sel ? 0x0C3830 : H_SHADE, -1, 36 };
    int left = x + 16 + (o->sub ? 12 : 0), vw = (w - 14 - 158), vx = x + 158, name, j;

    if (o->kind == UI_SETTING_HEADING) {
        bw_text_in(c, x + 4, ty + 2, w - 8, o->label, 0xA0D8F0u, 0x202024, 0);
        bw_box(c, x + 2, y + H_ROW - 1, w - 4, 1, 0x585860u, 255);
        return;
    }
    harmonia_oct(c, x, y, w, H_ROW, 5, 0, edge, edge, 255);
    harmonia_oct(c, x, y, w, H_ROW, 5, 1, sel ? 0x0C4038u : 0x101418u, sel ? 0x0C4038u : 0x101418u, 255);
    if (sel) {
        harmonia_oct(c, x, y, w, H_ROW, 5, 2, 0x1C6058u, 0x104038u, 255);
    }
    bw_box(c, x + 2, y + H_ROW / 2 - 4, 3, 8, edge, 255);
    bw_box(c, x + w - 5, y + H_ROW / 2 - 4, 3, 8, edge, 255);
    if (o->icon != NULL) {
        row_icon(c, o->icon, x + 8, y, H_ROW);
        left += 30;
    }
    /* the name gets what the value leaves; the values lie open beside each other where all of them have room */
    name = ui_text_w(o->label, UI_FONT_LARGE);
    if (o->kind != UI_SETTING_CHOICE || o->n < 2 || left + name + 6 > vx || !cells_fit(o, vw / ui_max(o->n, 1) - 6)) {
        const int need = value_least(o);

        name = ui_min(name, x + w - 16 - need - 6 - left);
        bw_text_in(c, left, ty, name, o->label, o->off ? 0x808088u : 0xF8F8F8u, k.shade, 0);
        if (left + name + 8 > vx || o->kind == UI_SETTING_TEXT || o->kind == UI_SETTING_INFO) {
            vx = left + name + 8;
        }
        other_value(c, o, vx, x + w - 14 - vx, y, H_ROW, &k, o->off ? 0x686870u : 0xF8F8F8u, 0x404048u);
    } else {
        bw_text(c, left, ty, o->label, o->off ? 0x808088u : 0xF8F8F8u, k.shade);
        for (j = 0; j < o->n; j++) {
            const int cw = vw / o->n, set = j == o->at;

            bw_text_in(c, vx + cw * j, ty, cw, o->value[j].label, set ? k.now : k.dim, set ? 0x403818 : -1, 1);
            o->value[j].spot = bw_spot(vx + cw * j, y, cw, H_ROW);
        }
    }
    o->spot = bw_spot(x, y, w, H_STEP);
}

/* A key by its name; a controller's button is a picture. */
static void key_name(EidosUiCtx *c, int x, int y, const char *key)
{
    const char *name = ui_key_label(key);

    if (name[0] == UI_PAD_TOKEN) {
        (void)ui_def_keycap(c, x, y + 2, key);
    } else {
        bw_text(c, x, y, name, 0xF8F8F8u, -1);
    }
}

static void h_tabs(EidosUiCtx *c, UiSettingsPage *m, int x, int w, int foot)
{
    const int slots = ui_clamp((foot - 113) / 23, 1, SLOTS);
    int i;

    if (m->n_tab < 1) {
        return;
    }
    tabs_window(m, slots);
    if (m->n_tab > 1) {
        key_name(c, x + 2, 30, "L");
        key_name(c, x + 2, TAB_Y + 23 * ui_min(slots, m->n_tab), "R");
    }
    if (m->n_tab > slots) {
        const int low = TAB_Y + 23 * slots;

        if (m->tab_first > 0) {
            bw_box(c, x + 28, 38, 1, 1, 0xF8F8F8u, 255);
            for (i = 0; i < 5; i++) {
                bw_box(c, x + 30 - i, 34 + i, 2 * i + 1, 1, 0xF8F8F8u, 255);
            }
            m->tab_before = bw_spot(x, 26, w, 22);
        }
        if (m->tab_first + slots < m->n_tab) {
            for (i = 0; i < 5; i++) {
                bw_box(c, x + 30 - i, low + 10 - i, 2 * i + 1, 1, 0xF8F8F8u, 255);
            }
            m->tab_after = bw_spot(x, low, w, 18);
        }
    }
    for (i = m->tab_first; i < m->n_tab && i < m->tab_first + slots; i++) {
        const int on = i == m->tab, y = TAB_Y + 23 * (i - m->tab_first);

        bw_box(c, x, y + 3, 13, 13, on ? 0xF8E8A0u : 0x707078u, 255);
        bw_box(c, x + 1, y + 4, 11, 11, on ? 0xF8D048u : 0x505058u, 255);
        bw_text_in(c, x + 22, y + 2, w - 22, m->tab_label[i], on ? 0xF8D048u : 0xA0A0A8u, 0x202024, 0);
        m->tab_spot[i] = bw_spot(x - 4, y - 2, w + 4, 23);
    }
}

void harmonia_settings(EidosUiCtx *c, UiSettingsPage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l + 14;
    const int x = m->in.safe_l + 206, w = m->in.w - m->in.safe_r - 10 - x, show = ui_max((foot - 5) / H_STEP, 1);
    int i, a, b;

    spots_clear(m);
    ui_settings_window(m, show, 1);
    bw_box(c, 0, 0, m->in.w, foot, 0x08080Au, 255);
    /* the ground's crosses, none under the words */
    for (b = 12; b < foot; b += 20) {
        for (a = 10; a < m->in.w; a += 20) {
            if (a < x - 6 && (b < 30 || a < x - 66 || b > foot - 61)) {
                continue;
            }
            bw_box(c, a - 3, b, 7, 1, 0x2E2E32u, 255);
            bw_box(c, a, b - 3, 1, 7, 0x2E2E32u, 255);
        }
    }
    bw_text_in(c, left, 8, x - left - 8, m->top.title, 0xF8F8F8u, H_SHADE, 0);
    h_tabs(c, m, left, x - left - 8, foot);
    bw_words(c, left, foot - 51, x - left - 8, 16, 0, 3, m->help, 0xF8F8F8u, H_SHADE);
    for (i = 0; i < show && m->first + i < m->n_row; i++) {
        h_row(c, m, m->first + i, x, 6 + H_STEP * i, w);
    }
    side_bar(c, m, m->in.w - m->in.safe_r - 6, 6, 3, foot - 8, 0x404048u, 255);
    if (m->question[0] != '\0') {
        const int qw = ui_min(w - 20, 380), qx = x + (w - qw) / 2, qy = foot / 2 - 66;

        bw_box(c, 0, 0, m->in.w, foot, 0, 130);
        harmonia_say(c, qx, qy, qw, 62, m->question);
        for (i = 0; i < m->ask.n; i++) {
            harmonia_plate(c, qx + qw - 130, qy + 70 + 34 * i, 130, 30, m->ask.label[i], i == m->ask.cur, i == m->ask.n - 1, &m->ask.spot[i]);
        }
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define P_STEP 22
#define P_ROW  20
#define P_BAND 75

/* A rail's piece, its ends leaning with the line. */
static void rail(EidosUiCtx *c, int y, int l0, int l1, int r0, int r1, u32 top, u32 bot, int a)
{
    rx_slab(c, y, P_ROW, l0 * FP, l1 * FP, r0 * FP, r1 * FP, 0, P_ROW, 0, 0, top, bot, a);
}

/* xl: the line at the row's foot. */
static void p_row(EidosUiCtx *c, UiSettingsPage *m, int i, int xl, int y, int right)
{
    UiSettingsRow *const o = &m->row[i];
    const int head = o->kind == UI_SETTING_HEADING, sel = i == m->cur && !head, ty = y + ui_text_y(P_ROW, UI_FONT_LARGE);
    const u32 lit = rx_mix(VIOLET, 0x101014u, 60, 100), low = rx_mix(VIOLET, 0x101014u, 35, 100);
    const Ink k = { o->off ? 0x8C88A0u : 0xFFFFFFu, 0x8C88A0u, P_SHADE, P_SHADE, 48 };
    const int start = m->in.safe_l + 12, title = y < 40 ? 84 : 0;     /* the page's name stands before the first rows */
    int room = xl - 2 - start - title - (o->sub ? 6 : 0), vx = xl + 14, vw = right - 8 - vx, need, j, spill;

    if (sel) {
        rail(c, y, 0, 0, xl + 10, xl, lit, low, 255);
    }
    rail(c, y, xl + 13, xl + 3, m->in.w, m->in.w, sel ? lit : 0x08080Cu, sel ? low : 0x08080Cu, sel ? 255 : head ? 60 : 120);
    if (head) {
        bw_text_in(c, vx + 4, ty, vw - 4, o->label, rx_mix(VIOLET, 0xFFFFFFu, 50, 100), P_SHADE, 0);
        return;
    }
    if (o->icon != NULL) {
        room -= 34;
    }
    j = ui_text_w(o->label, UI_FONT_LARGE);
    spill = j > room && o->kind != UI_SETTING_CHOICE && o->kind != UI_SETTING_BAR;
    if (spill) {                                /* a long name goes over the line, its value stands behind it */
        need = value_least(o);
        j = ui_min(j, vw - need - 10);
        bw_text_in(c, vx + 2, ty, j, o->label, sel ? 0xFFFFFFu : o->off ? 0x8C88A0u : 0xC8C4D8u, P_SHADE, 0);
        vx += j + 10;
        vw -= j + 10;
        j = 0;
    } else {
        j = ui_min(j, room);
        bw_text_in(c, xl - 2 - j, ty, j, o->label, sel ? 0xFFFFFFu : o->off ? 0x8C88A0u : 0xC8C4D8u, P_SHADE, 0);
    }
    if (o->icon != NULL) {
        row_icon(c, o->icon, xl - 2 - j - 36, y, P_ROW);
    }
    if (o->kind == UI_SETTING_CHOICE && o->n > 1) {
        const int cw = ui_min(104, (right - 12 - xl) / o->n);

        if (cells_fit(o, cw - 18)) {
            for (j = 0; j < o->n; j++) {
                const int kx = xl + 12 + j * cw, set = j == o->at;

                if (set) {
                    plasma_lean(c, kx + 1, y + 3, cw - 6, 18, 0, 0, 90);
                    plasma_lean(c, kx, y + 1, cw - 6, 18, 0x141414u, 0x141414u, 255);
                    plasma_lean(c, kx + 1, y + 2, cw - 8, 16, o->off ? 0xA0A0A8u : 0xFFFFFFu, o->off ? 0x9094A0u : 0xDCDEE8u, 255);
                    if (sel) {
                        plasma_lean(c, kx + 1, y + 2, 7, 16, rx_mix(VIOLET, 0xFFFFFFu, 40, 100), VIOLET, 255);
                    }
                }
                bw_text_in(c, kx + 5, ty, cw - 6, o->value[j].label, set ? RX_INK : k.dim, set ? (s32)RX_INK_SH : P_SHADE, 1);
                o->value[j].spot = bw_spot(kx + 5, y, cw, P_STEP);
                o->value[j].spot.lean_l = o->value[j].spot.lean_r = 0.5f;
            }
            o->spot = bw_spot(0, y, m->in.w, P_STEP);
            return;
        }
    }
    if (o->kind == UI_SETTING_CHOICE || o->kind == UI_SETTING_NUMBER) {
        vx = xl + 3;                            /* the middle of the whole rail */
        vw = right - 4 - vx;
    }
    other_value(c, o, vx + (o->kind == UI_SETTING_BAR ? 6 : 0), vw - (o->kind == UI_SETTING_BAR ? 6 : 0), y, P_ROW, &k,
                o->off ? 0x8C88A0u : 0xFFFFFFu, 0x3C3850u);
    o->spot = bw_spot(0, y, m->in.w, P_STEP);
}

static void p_tabs(EidosUiCtx *c, UiSettingsPage *m, int y)
{
    const int cols = 5, slots = 2 * cols;
    const int whole = m->in.w - m->in.safe_l - m->in.safe_r;
    const int more = m->n_tab > slots, x = m->in.safe_l + 8 + (more ? 12 : 0), step = (whole - 16 - (more ? 24 : 0)) / cols;
    int i;

    if (m->n_tab < 1) {
        return;
    }
    tabs_window(m, slots);
    for (i = m->tab_first; i < m->n_tab && i < m->tab_first + slots; i++) {
        const int at = i - m->tab_first;

        plasma_key_plate(c, x + step * (at % cols), y + 25 * (at / cols), step - 10, 22, m->tab_label[i], VIOLET, i == m->tab, &m->tab_spot[i]);
    }
    if (more && m->tab_first > 0) {
        bw_arrow(c, m->in.safe_l + 6, y + 19, -1, 0xFFFFFFu);
        m->tab_before = bw_spot(m->in.safe_l, y - 2, 20, 50);
    }
    if (more && m->tab_first + slots < m->n_tab) {
        bw_arrow(c, m->in.w - m->in.safe_r - 11, y + 19, 1, 0xFFFFFFu);
        m->tab_after = bw_spot(m->in.w - m->in.safe_r - 20, y - 2, 20, 50);
    }
}

void plasma_settings(EidosUiCtx *c, UiSettingsPage *m)
{
    const int foot = bw_foot(c, &m->in), band = foot - P_BAND, right = m->in.w - m->in.safe_r - 6;
    const int base = m->in.safe_l + 190, show = ui_max((band - 4) / P_STEP, 1);
    const char *const tab = m->n_tab > 0 ? m->tab_label[m->tab] : "";
    int i, y;

    spots_clear(m);
    ui_settings_window(m, show, 1);
    plasma_page_ground(c, VIOLET, m->in.w, foot);
    for (i = 0; i < show && m->first + i < m->n_row; i++) {
        y = 6 + P_STEP * i;
        p_row(c, m, m->first + i, base + (band - (y + P_ROW)) / 2, y, right);
    }
    /* (over the first rows' bar, when the arrows are there) */
    bw_text(c, m->in.safe_l + 12, 8, m->top.title, 0xFFFFFFu, P_SHADE);
    bw_text_in(c, m->in.safe_l + 12, 24, 84, tab, rx_mix(VIOLET, 0xFFFFFFu, 50, 100), P_SHADE, 0);
    for (y = 0; y < band; y++) {                /* the white line */
        const int x = (base + (band - y) / 2) * FP + FP / 2;

        rx_slab(c, y, 1, x, x, x + 2 * FP, x + 2 * FP, 0, 1, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
    }
    side_bar(c, m, right, 6, 2, band - 6, 0xFFFFFFu, 50);
    plasma_band(c, 0, band, m->in.w, P_BAND, 255);
    if (m->question[0] != '\0') {
        bw_box(c, 0, 0, m->in.w, band, 0, 130);
        bw_words(c, m->in.safe_l + 14, band + 8, m->in.w - m->in.safe_l - m->in.safe_r - 276, 16, 0, 3, m->question, 0xFFFFFFu, P_SHADE);
        for (i = 0; i < m->ask.n; i++) {
            plasma_key_plate(c, m->in.w - m->in.safe_r - 244 + 118 * i, band + 26, 106, 34, m->ask.label[i], VIOLET, i == m->ask.cur, &m->ask.spot[i]);
        }
    } else {
        bw_text_in(c, m->in.safe_l + 14, band + 6, m->in.w - m->in.safe_l - m->in.safe_r - 28, m->help, 0xF0F0F0u, P_SHADE, 0);
        p_tabs(c, m, band + 24);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, VIOLET);
}
