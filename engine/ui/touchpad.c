/*
 * engine/ui/touchpad.c -- a phone's on-screen controller: a stick, A B X Y,
 * L and R, SELECT and START, over every scene while the player keeps it on.
 *
 * Phones only (EIDOS_PHONE, host/main.c: Android and iOS).  The button that
 * turns it on and off stands at the right end of the bottom hint bar
 * (ui_touchpad_hint_button, from ui_hints); the choice is kept in
 * <user folder>/touch_controls.txt, beside the profiles, for battles and for
 * the rest apart (a player may want it in one and not the other).
 *
 * This file lays the controls out and draws them, in canvas pixels, last in
 * the frame (over fades, never in the picture kept for crossfades).  The
 * platform does the rest (engine/platform/platform.c): it is given the
 * controls in window pixels (eidos_ui_touch_controls), follows every finger,
 * holds the keys of the controls under them as a pad's buttons (every finger
 * at once: a direction held with A pressed), and keeps a touch that began on
 * a control from also being a tap on the interface.  The keys it holds come
 * back in EidosUiFrame.touch_keys, and the pressed controls light up.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "input.h"
#include "theme.h"
#include "ui_lang.h"

#define TP_MAX  12

static int g_avail = -1;        /* -1: not asked yet */
static int g_on[2];             /* the player's choice: [0] the overworld and menus, [1] battles */
static int g_battle;            /* this frame's scene is a battle */
static int g_loaded;
static EidosTouchControl g_ctl[TP_MAX];     /* window pixels, this frame's */
static int g_nctl;
static u32 g_sig, g_sig_last;   /* what the overlay looked like */
static u32 g_base_last, g_out_gen, g_out_n;     /* the generations sent with it */
#define TP_HITS 96
static EidosUiRect g_hit[TP_HITS];  /* the frame's hit regions (ui_touchpad_note) */
static int g_nhit;
static int g_bat_l, g_bat_r;        /* in a battle, the lowest the two sides have stood (0 none yet) */

int eidos_ui_touchpad_available(void)
{
    if (g_avail < 0) {
        const char *v = getenv("EIDOS_PHONE");

        g_avail = v != NULL && v[0] == '1';
    }
    return g_avail;
}

static int keep_path(char *out, size_t n)
{
    const char *dir = getenv("EIDOS_USER_DIR");

    return dir != NULL && dir[0] != '\0' && snprintf(out, n, "%s/touch_controls.txt", dir) < (int)n;
}

static void load(void)
{
    char path[1100];
    FILE *f;
    int any = 0;

    g_loaded = 1;
    g_on[0] = g_on[1] = 0;
    if (keep_path(path, sizeof path) && (f = fopen(path, "r")) != NULL) {
        char line[64];

        /* Unified single virtual controller state across all scenes. */
        while (fgets(line, sizeof line, f) != NULL) {
            if (strncmp(line, "overworld=", 10) == 0 && line[10] == '1') {
                any = 1;
            } else if (strncmp(line, "battle=", 7) == 0 && line[7] == '1') {
                any = 1;
            }
        }
        fclose(f);
    }
    g_on[0] = g_on[1] = any;
}

void ui_touchpad_scene(int battle)
{
    g_battle = battle != 0;
}

int eidos_ui_touchpad_on(void)
{
    if (!eidos_ui_touchpad_available()) {
        return 0;
    }
    if (!g_loaded) {
        load();
    }
    return g_on[0];
}

void eidos_ui_touchpad_set(int on)
{
    char path[1100];
    FILE *f;
    int v = on != 0;

    if (!eidos_ui_touchpad_available()) {
        return;
    }
    if (!g_loaded) {
        load();
    }
    g_on[0] = g_on[1] = v;              /* unified across overworld, dialogues, menus, battles */
    if (keep_path(path, sizeof path) && (f = fopen(path, "w")) != NULL) {
        fprintf(f, "overworld=%d\nbattle=%d\n", g_on[0], g_on[1]);
        fclose(f);
    }
}

int eidos_ui_touch_controls(EidosTouchControl *out, int max)
{
    int i, n = g_nctl < max ? g_nctl : max;

    for (i = 0; i < n; i++) {
        out[i] = g_ctl[i];
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* The button on the hint bar                                          */
/* ------------------------------------------------------------------ */

/* A pad's outline, the D-pad's cross and two buttons, in a w x h box. */
static void pad_glyph(EidosUiCtx *c, int x, int y, int w, int h, u32 col, int a)
{
    int cx = x + w / 4 + 1, cy = y + h / 2;

    ui_fill(c, x + 1, y, w - 2, 1, col, a);
    ui_fill(c, x + 1, y + h - 1, w - 2, 1, col, a);
    ui_fill(c, x, y + 1, 1, h - 2, col, a);
    ui_fill(c, x + w - 1, y + 1, 1, h - 2, col, a);
    ui_fill(c, cx - 2, cy, 5, 1, col, a);
    ui_fill(c, cx, cy - 2, 1, 5, col, a);
    ui_fill(c, x + w - w / 4 - 2, cy - 2, 2, 2, col, a);
    ui_fill(c, x + w - w / 4, cy, 2, 2, col, a);
}

/* The button: a hint like the bar's others, a key's cap with the pad's
 * mark in it and what it does, "Show controller" or "Hide controller". */
static const char *button_word(void)
{
    return eidos_ui_touchpad_on() ? ui_tr("Hide controller") : ui_tr("Show controller");
}

/* A blank cap of the style's own (ui_keycap draws it), wide enough for the mark. */
static const char *blank_cap(void)
{
    static const char *const blanks[] = { " ", "  ", "   ", "    ", "     ", "      " };
    int i;

    for (i = 0; i < 5 && ui_keycap_w(blanks[i]) < 19; i++) {
    }
    return blanks[i];
}

static int is_style(const char *id)
{
    const UiThemeOps *t = ui_theme_active();

    return t != NULL && t->id != NULL && strcmp(t->id, id) == 0;
}

int ui_touchpad_hint_w(void)
{
    if (!eidos_ui_touchpad_available()) {
        return 0;
    }
    /* as a hint takes it: the cap, 4, the words, 10 */
    return ui_keycap_w(blank_cap()) + 4 + ui_text_w(button_word(), UI_FONT_SMALL) + 10;
}

int ui_touchpad_hint_button(EidosUiCtx *c, int right, int top, int bh)
{
    EidosUiRect r;
    int state, w, x, y, kw, rx = is_style("plasma") || is_style("harmonia");

    if (!eidos_ui_touchpad_available()) {
        return right;
    }
    w = ui_touchpad_hint_w() - 10;
    x = right - w;
    y = top + (bh - 17) / 2;            /* the keys' row, as ui_hints has it */
    kw = ui_keycap_w(blank_cap());
    r.x = x - 2;
    r.y = top;
    r.w = w + 4;
    r.h = bh;
    state = eidos_ui_hit(r);
    if (state & EIDOS_UI_HOVER) {
        if (rx) {
            ui_fill(c, x - 2, top + 3, w + 4, bh - 4, UI_RAW(0x3A3A3Au), 255);
        } else {
            ui_fill(c, x - 2, top + 1, w + 4, bh - 2, UI_EDGE, 255);
        }
    }
    if (state & EIDOS_UI_CLICK) {
        eidos_ui_touchpad_set(!eidos_ui_touchpad_on());
    }
    (void)ui_keycap(c, x, y + 2, blank_cap());
    /* Plasma's cap is a white chip with ink on it; the others are dark */
    pad_glyph(c, x + (kw - 13) / 2, y + 5, 13, 7, is_style("plasma") ? UI_RAW(0x202020u) : UI_RAW(0xFFFFFFu), 255);
    if (rx) {
        ui_text(c, x + kw + 4, y + 3 + ui_text_y(13, UI_FONT_SMALL), button_word(), UI_RAW(0xD8D8D8u),
                (s32)UI_RAW(0x0C0C0Cu), UI_FONT_SMALL, 1);
    } else {
        ui_text(c, x + kw + 4, y + 3 + ui_text_y(13, UI_FONT_SMALL), button_word(), UI_LIGHT, UI_EDGE,
                UI_FONT_SMALL, 1);
    }
    return x - 10;
}

/* ------------------------------------------------------------------ */
/* The overlay                                                         */
/* ------------------------------------------------------------------ */

static void add(int k, int x, int y, int w, int h, u32 keys, int stick)
{
    if (g_nctl < TP_MAX) {
        EidosTouchControl *t = &g_ctl[g_nctl++];

        t->x = x * k;
        t->y = y * k;
        t->w = w * k;
        t->h = h * k;
        t->keys = keys;
        t->dpad = stick;
    }
}

/* Each style draws the controller its own way, in its own colours (UI_RAW:
 * not mapped again): Kosmos as the field's floating stick (dark glass,
 * white rings, cyan when pressed), Plasma in leaning slabs of black and
 * white with its blue, Harmonia in the DS's bevelled grey with the app's
 * colour. */
enum { TP_KOSMOS, TP_PLASMA, TP_HARMONIA };

static int style_now(void)
{
    const UiThemeOps *t = ui_theme_active();

    if (t != NULL && t->id != NULL && strcmp(t->id, "plasma") == 0) {
        return TP_PLASMA;
    }
    if (t != NULL && t->id != NULL && strcmp(t->id, "harmonia") == 0) {
        return TP_HARMONIA;
    }
    return TP_KOSMOS;
}

#define K_INK    UI_RAW(0x000000u)
#define K_WHITE  UI_RAW(0xFFFFFFu)
#define K_CYAN   UI_RAW(0x00D5C5u)
#define K_CYAN2  UI_RAW(0x008BACu)
#define P_BLACK  UI_RAW(0x141414u)
#define P_WHITE  UI_RAW(0xFFFFFFu)
#define P_BLUE   UI_RAW(0x38B0FFu)
#define H_RIM    UI_RAW(0x141414u)
#define H_BODY   UI_RAW(0x3A3A3Au)
#define H_LIGHT  UI_RAW(0x6A6A6Au)
#define H_TEXT   UI_RAW(0xE8E8E8u)
#define H_HOT    UI_RAW(0x28B8FFu)

static void ring(EidosUiCtx *c, int cx, int cy, int r, u32 fill, u32 edge, int a)
{
    ui_ellipse(c, cx - r, cy - r, 2 * r + 1, 2 * r + 1, fill, edge, a);
}

static void label(EidosUiCtx *c, int cx, int cy, const char *s, u32 col)
{
    ui_text(c, cx - ui_text_w(s, UI_FONT_SMALL) / 2, cy - 5 + ui_text_y(11, UI_FONT_SMALL), s, col, -1,
            UI_FONT_SMALL, 1);
}

/* Plasma's slab: a box leaning right, its outline one pixel. */
static void slab(EidosUiCtx *c, int x, int y, int w, int h, u32 fill, int fa, u32 edge, int ea)
{
    int r;

    for (r = 0; r < h; r++) {
        const int off = (h - 1 - r) / 2;

        if (r == 0 || r == h - 1) {
            ui_fill(c, x + off, y + r, w, 1, edge, ea);
        } else {
            ui_fill(c, x + off, y + r, 1, 1, edge, ea);
            ui_fill(c, x + off + 1, y + r, w - 2, 1, fill, fa);
            ui_fill(c, x + off + w - 1, y + r, 1, 1, edge, ea);
        }
    }
}

/* Harmonia's bevelled box: a dark rim, a lighter top and left edge. */
static void bevel(EidosUiCtx *c, int x, int y, int w, int h, u32 body, u32 light, int a)
{
    ui_fill(c, x + 1, y, w - 2, h, H_RIM, a);
    ui_fill(c, x, y + 1, w, h - 2, H_RIM, a);
    ui_fill(c, x + 1, y + 1, w - 2, h - 2, light, a);
    ui_fill(c, x + 2, y + 2, w - 3, h - 3, body, a);
}

/* A face button, round (Kosmos, Harmonia) or a slab (Plasma). */
static void face_button(EidosUiCtx *c, int st, int cx, int cy, int r, const char *s, int held)
{
    switch (st) {
    case TP_PLASMA:
        /* a black disc in a white ring; white with the blue ring when held */
        ring(c, cx, cy, r, held ? P_WHITE : P_BLACK, UI_NONE, held ? 240 : 150);
        ring(c, cx, cy, r, UI_NONE, held ? P_BLUE : P_WHITE, 235);
        ring(c, cx, cy, r - 2, UI_NONE, held ? P_BLUE : P_WHITE, 90);
        label(c, cx, cy, s, held ? P_BLACK : P_WHITE);
        break;
    case TP_HARMONIA:
        ring(c, cx, cy, r, H_RIM, UI_NONE, 200);
        ring(c, cx, cy, r - 1, held ? H_HOT : H_LIGHT, UI_NONE, 210);
        ui_ellipse(c, cx - r + 2, cy - r + 3, 2 * r - 2, 2 * r - 3, held ? UI_RAW(0x1480C8u) : H_BODY, UI_NONE, 220);
        label(c, cx, cy + 1, s, H_TEXT);
        break;
    default:
        ring(c, cx, cy, r, held ? K_CYAN2 : K_INK, UI_NONE, held ? 200 : 110);
        ring(c, cx, cy, r, UI_NONE, held ? K_CYAN : K_WHITE, held ? 255 : 150);
        label(c, cx, cy, s, K_WHITE);
        break;
    }
}

/* L, R, SELECT, START. */
static void pill(EidosUiCtx *c, int st, int x, int y, int w, int h, const char *s, int held)
{
    switch (st) {
    case TP_PLASMA:
        slab(c, x, y, w, h, held ? P_WHITE : P_BLACK, held ? 240 : 150, held ? P_BLUE : P_WHITE, 230);
        label(c, x + (h - 1) / 4 + w / 2, y + h / 2, s, held ? P_BLACK : P_WHITE);
        break;
    case TP_HARMONIA:
        bevel(c, x, y, w, h, held ? UI_RAW(0x1480C8u) : H_BODY, held ? H_HOT : H_LIGHT, 215);
        label(c, x + w / 2, y + h / 2 + 1, s, H_TEXT);
        break;
    default:
        ui_panel(c, x, y, w, h, 0, 3, held ? K_CYAN2 : K_INK, held ? K_CYAN : K_WHITE, held ? 200 : 120);
        label(c, x + w / 2, y + h / 2, s, K_WHITE);
        break;
    }
}

/* The stick: its ring at (cx, cy), radius R, the knob (kx, ky) from the
 * middle; `full`: pushed to the ring. */
static void stick(EidosUiCtx *c, int st, int cx, int cy, int R, int kx, int ky, int pushed, int full)
{
    const int kr = R * 2 / 5;

    switch (st) {
    case TP_PLASMA:
        /* a black well with a white rim, four ticks; a white knob, blue
         * while pushed */
        ring(c, cx, cy, R, P_BLACK, UI_NONE, 140);
        ring(c, cx, cy, R, UI_NONE, full ? P_BLUE : P_WHITE, 230);
        ring(c, cx, cy, R - 1, UI_NONE, full ? P_BLUE : P_WHITE, 120);
        ui_fill(c, cx, cy - R + 3, 1, 3, P_WHITE, 200);
        ui_fill(c, cx, cy + R - 5, 1, 3, P_WHITE, 200);
        ui_fill(c, cx - R + 3, cy, 3, 1, P_WHITE, 200);
        ui_fill(c, cx + R - 5, cy, 3, 1, P_WHITE, 200);
        ring(c, cx + kx, cy + ky, kr, pushed ? P_BLUE : P_WHITE, P_BLACK, 235);
        ring(c, cx + kx, cy + ky, kr - 3, UI_NONE, pushed ? P_WHITE : UI_RAW(0xDCDEE8u), 200);
        break;
    case TP_HARMONIA:
        /* the DS's dark well with its grey rim; a bevelled grey knob,
         * the app's colour while pushed */
        ring(c, cx, cy, R, H_RIM, UI_NONE, 170);
        ring(c, cx, cy, R - 1, UI_NONE, full ? H_HOT : H_LIGHT, 220);
        ring(c, cx, cy, R - 3, UI_RAW(0x202020u), UI_NONE, 120);
        ring(c, cx + kx, cy + ky, kr, H_RIM, UI_NONE, 230);
        ring(c, cx + kx, cy + ky, kr - 1, pushed ? H_HOT : H_LIGHT, UI_NONE, 235);
        ui_ellipse(c, cx + kx - kr + 2, cy + ky - kr + 3, 2 * kr - 2, 2 * kr - 3,
                   pushed ? UI_RAW(0x1480C8u) : H_BODY, UI_NONE, 240);
        break;
    default:
        /* the field's floating stick, as it is (recipe_field.c) */
        ring(c, cx, cy, R, K_INK, UI_NONE, 90);
        ring(c, cx, cy, R, UI_NONE, full ? K_CYAN : K_WHITE, full ? 220 : 120);
        ring(c, cx + kx, cy + ky, kr, K_WHITE, UI_NONE, 150);
        ring(c, cx + kx, cy + ky, kr, UI_NONE, K_WHITE, 230);
        break;
    }
}

void ui_touchpad_note(EidosUiRect r)
{
    if (g_nhit < TP_HITS && g_battle) {
        g_hit[g_nhit++] = r;
    }
}

/* The lowest a side of the controller spanning x0..x1 may reach in a
 * battle: above every hit region under it in the screen's lower part
 * (the battle's commands, moves, targets), the hint bar's left out. */
static int clear_of_hits(int x0, int x1, int below, int bar_top, int bottom)
{
    int i;

    for (i = 0; i < g_nhit; i++) {
        const EidosUiRect *r = &g_hit[i];

        if (r->w <= 0 || r->h <= 0 || r->y < below || r->y >= bar_top - 2 || r->x >= x1 || r->x + r->w <= x0) {
            continue;
        }
        if (r->y - 4 < bottom) {
            bottom = r->y - 4;
        }
    }
    return bottom;
}

static int tp_base_scale(int win_w, int win_h)
{
    int kw = win_w / 360, kh = win_h / 270;
    int s = kw < kh ? kw : kh;

    return s < 1 ? 1 : s;
}

void ui_touchpad_draw(EidosUiCtx *c, const EidosUiFrame *in, EidosUiCanvas *cv)
{
    const int battle = g_battle;
    const int cw = c->canvas->w, ch = c->canvas->h, k = c->canvas->k > 0 ? c->canvas->k : 1;
    const int base_k = in != NULL && in->win_w > 0 && in->win_h > 0 ? tp_base_scale(in->win_w, in->win_h) : k;
    const int scaled = k > base_k && base_k > 0;
    const int base_ch = scaled ? in->win_h / base_k : ch;
    const u32 held = in->touch_keys;
    const int st = style_now();
    int bottom, S, R, B, O, scx, scy, fcx, fcy, sl, sr, kx = 0, ky = 0, full = 0, i, lb, rb;
    int margin, bar_pad, pill_h, pill_gap, sel_w, sel_h;
    static const char *const face[4] = { "X", "A", "B", "Y" };   /* top, right, bottom, left */
    static const u32 fkey[4] = { BW_KEY_X, BW_KEY_A, BW_KEY_B, BW_KEY_Y };
    static const int fdx[4] = { 0, 1, 0, -1 }, fdy[4] = { -1, 0, 1, 0 };

    g_nctl = 0;
    if (!eidos_ui_touchpad_on()) {
        /* the canvas's own generations never have the top bit: the first
         * picture without the overlay differs from the last one with it */
        g_sig_last = 0;
        return;
    }
    /* the whole canvas, whatever the last recipe left set */
    c->ox = c->oy = 0;
    c->clip.x = c->clip.y = 0;
    c->clip.w = cw;
    c->clip.h = ch;
    /* Keep physical screen size and position constant even when a dialogue
     * temporarily switches the canvas to a larger DS scale (k > base_k). */
    S = base_ch * 2 / 9;
    S = S < 48 ? 48 : S > 96 ? 96 : S;
    if (scaled) {
        S = (S * base_k + k / 2) / k;
        if (S < 24) S = 24;
        margin = (10 * base_k + k / 2) / k;
        bar_pad = ((ui_bar_h(c) + 6) * base_k + k / 2) / k;
        pill_h = (15 * base_k + k / 2) / k;
        if (pill_h < 10) pill_h = 10;
        pill_gap = (10 * base_k + k / 2) / k;
        sel_w = (44 * base_k + k / 2) / k;
        sel_h = (13 * base_k + k / 2) / k;
        if (sel_h < 10) sel_h = 10;
    } else {
        margin = 10;
        bar_pad = ui_bar_h(c) + 6;
        pill_h = 15;
        pill_gap = 10;
        sel_w = 44;
        sel_h = 13;
    }
    R = S / 2;
    B = S * 2 / 5;
    O = S * 9 / 25;
    sl = c->safe_l + margin;
    sr = cw - c->safe_r - margin;
    bottom = ch - bar_pad;
    scx = sl + R;
    fcx = sr - O - B / 2;
    lb = rb = bottom;
    if (battle) {
        /* each side over the battle's own buttons under it (the commands,
         * the moves: each style has them somewhere else), and only ever
         * higher while the battle lasts, so it does not jump about */
        const int bar_top = ch - ui_bar_h(c), below = ch / 3;

        lb = clear_of_hits(scx - S * 3 / 4, scx + S * 3 / 4, below, bar_top, bottom);
        rb = clear_of_hits(fcx - O - B / 2 - 3, fcx + O + B / 2 + 3, below, bar_top, bottom);
        lb = g_bat_l > 0 && g_bat_l < lb ? g_bat_l : lb;
        rb = g_bat_r > 0 && g_bat_r < rb ? g_bat_r : rb;
        g_bat_l = lb;
        g_bat_r = rb;
    } else {
        g_bat_l = g_bat_r = 0;
    }
    /* clear by the touch boxes: the stick's reaches S * 3 / 4 from its
     * middle, the buttons' O + B / 2 + 3 */
    scy = lb - (battle ? S * 3 / 4 : R);
    fcy = rb - (battle ? O + B / 2 + 3 : R);

    /* the stick: the knob where the finger is, kept inside the ring; the
     * platform reads the direction from the middle (eight ways) and keeps
     * the finger on the stick when it slides off it */
    if (in->touch_stick) {
        int dx = in->touch_stick_dx / k, dy = in->touch_stick_dy / k;
        int d2 = dx * dx + dy * dy, lim = R - R * 2 / 5 + 2;

        if (d2 > lim * lim) {
            /* integer square root, a handful of steps */
            int d = lim, j;

            for (j = 0; j < 12; j++) {
                d = (d + d2 / d) / 2;
            }
            dx = dx * lim / d;
            dy = dy * lim / d;
            full = 1;
        }
        kx = dx;
        ky = dy;
    }
    stick(c, st, scx, scy, R, kx, ky, in->touch_stick != 0, full);
    add(k, scx - S * 3 / 4, scy - S * 3 / 4, S * 3 / 2, S * 3 / 2,
        BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT, 1);

    /* A B X Y as the DS has them: X on top, A right, B under, Y left */
    for (i = 0; i < 4; i++) {
        int x = fcx + fdx[i] * O, y = fcy + fdy[i] * O;

        face_button(c, st, x, y, B / 2, face[i], (held & fkey[i]) != 0);
        add(k, x - B / 2 - 3, y - B / 2 - 3, B + 6, B + 6, fkey[i], 0);
    }

    /* L over the stick, R over the buttons */
    {
        const int pw = S * 3 / 4, ph = pill_h, ly = scy - S * 3 / 4 - ph - pill_gap, ry = fcy - S * 3 / 4 - ph - pill_gap;

        pill(c, st, scx - pw / 2, ly, pw, ph, "L", (held & BW_KEY_L) != 0);
        add(k, scx - pw / 2 - 4, ly - 4, pw + 8, ph + 8, BW_KEY_L, 0);
        pill(c, st, fcx - pw / 2, ry, pw, ph, "R", (held & BW_KEY_R) != 0);
        add(k, fcx - pw / 2 - 4, ry - 4, pw + 8, ph + 8, BW_KEY_R, 0);
    }

    /* SELECT and START side by side in the middle, over the bar (not in a
     * battle: it has no use for them, and its message and buttons are there) */
    if (!battle) {
        const int pw = sel_w, ph = sel_h, py = bottom - ph, mid = (c->safe_l + cw - c->safe_r) / 2;

        pill(c, st, mid - pw - 4, py, pw, ph, "SELECT", (held & BW_KEY_SELECT) != 0);
        add(k, mid - pw - 6, py - 4, pw + 4, ph + 8, BW_KEY_SELECT, 0);
        pill(c, st, mid + 4, py, pw, ph, "START", (held & BW_KEY_START) != 0);
        add(k, mid + 2, py - 4, pw + 4, ph + 8, BW_KEY_START, 0);
    }

    /* The canvas's own test (keep_prev, engine/ui/ui.c) saw the picture
     * without the overlay and may give back an older generation: the
     * picture sent has generations of its own (the top bit set), a new one
     * when either the picture under it or the overlay changed. */
    g_sig = 1u | ((held << 1) ^ ((u32)cw << 16) ^ ((u32)ch << 24) ^ (u32)(lb * 4099 + rb) * 2654435761u ^
                  ((u32)(kx + 128) << 8) ^ ((u32)(ky + 128) << 20) ^ ((u32)st << 30) ^ (u32)in->touch_stick);
    if (g_sig != g_sig_last || cv->generation != g_base_last || g_out_n == 0) {
        g_out_gen = 0x80000000u | (++g_out_n & 0x7FFFFFFFu);
    }
    g_sig_last = g_sig;
    g_base_last = cv->generation;
    cv->generation = g_out_gen;
}

/* The frame's start: the canvas takes back the generation it had before the
 * overlay's own was put in its place (its generations go on from it). */
void ui_touchpad_restore(EidosUiCanvas *cv)
{
    if (g_out_n != 0 && cv->generation == g_out_gen) {
        cv->generation = g_base_last;
    }
    g_nhit = 0;                     /* a new frame's hit regions */
}
