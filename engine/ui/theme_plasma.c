/*
 * engine/ui/theme_plasma.c -- Plasma: the one-screen interface in Black and
 * White's own language, laid out for a wide screen (docs/ui-themes.md).
 *
 * The battle is one band across the bottom, as the DS's message band: its
 * text at the left, the four commands (or the four moves) as chips set into
 * it at the right.  The rules, kept everywhere:
 *   - two surfaces, the DS's HP plates' own: the white strip and the dark
 *     band (see-through, with the DS's dot mesh);
 *   - one lean: every slanted edge leans the same way at the same angle
 *     (one pixel across for two down), drawn smooth (anti-aliased);
 *   - the chosen piece turns to the white surface and lifts;
 *   - a piece's colour (a command's, a move's type) sits on its end cap.
 *
 * The plates run in from the screen's edges (the foe's top left, yours above
 * the band at the right) and end in the lean; your party's balls sit on your
 * plate's band, the foe's under its plate.  The chosen move's PP, power and
 * description (scrolling when long) take the band's text place.  An
 * Ability's plate slides in from its Pokemon's edge.
 *
 * The canvas is 640 x 360 at 720p and smaller at other sizes (a whole-number
 * interface scale), so places scale from 640 x 360.
 *
 * The plates, the balls, the Ability's plate and the move's facts are shared
 * with the other Black-and-White-styled themes (engine/ui/theme_bw.h).  A
 * second design of the same trial is built beside this one
 * (engine/ui/theme_harmonia.c).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "theme_bw.h"
#include "pages/bw_parts.h"
#include "textbox.h"
#include "ui_lang.h"

/* The commands as Scarlet and Violet order them: FIGHT (the game's 0),
 * POKEMON (2), BAG (1), RUN (3). */
static const int k_place_of[4] = { 0, 2, 1, 3 };

/* What the battle shows and for how many frames (the backdrop counts):
 * the chips rise into place when the commands or the moves appear. */
static int g_what, g_age;

/* ---------------------------------------------------------------- */
/* The band and its chips                                            */
/* ---------------------------------------------------------------- */

/* The band: the dark see-through surface (darker toward its foot, the DS's
 * dot mesh), the white strip along its top. */
static void band(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    int yy, xx;

    ui_fill(c, x, y, w, 1, R(RX_PLATE_OL), a);
    ui_fill(c, x, y + 1, w, 2, R(RX_WHITE), a);
    ui_fill(c, x, y + 3, w, 1, R(RX_DARK_RIM), a);
    for (yy = 4; yy < h; yy++) {
        ui_fill(c, x, y + yy, w, 1, R(rx_mix(0x343434u, 0x1A1A1Au, yy - 4, h - 5)), a * 225 / 255);
    }
    for (yy = 7; yy < h - 2; yy += 5) {
        for (xx = 3; xx < w - 3; xx += 5) {
            ui_fill(c, x + xx, y + yy, 2, 2, R(0x3A3A3Au), a * 110 / 255);
        }
    }
}

/*
 * A chip of the band: a leaning box (x its bottom left corner), its left end
 * a cap in `tip`.  Not chosen it is glass over the band (the mesh shows
 * through), a light line along its top; chosen it is the white surface, a
 * step higher, with a shadow.
 */
static void chip(EidosUiCtx *c, int x, int y, int w, int h, u32 tip, int sel, int a)
{
    int lean = LEAN(h), cap = sel ? 9 : 7;
    int xl0 = (x + lean) * FP, xl1 = x * FP, xr0 = (x + w + lean) * FP, xr1 = (x + w) * FP;

    if (sel) {
        rx_slab(c, y + 3, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, 0x000000u, 0x000000u, a * 90 / 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, RX_OUTLINE, RX_OUTLINE, a);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, h - 1, INSET, INSET, RX_WHITE, RX_WHITE_LO, a);
    } else {
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, 0x000000u, 0x000000u, a * 120 / 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, h - 1, INSET, INSET, 0xFFFFFFu, 0xFFFFFFu, a * 30 / 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, 2, INSET, INSET, 0xFFFFFFu, 0xFFFFFFu, a * 80 / 255);
    }
    /* the cap, and a dark line where it meets the body */
    rx_slab(c, y, h, xl0, xl1, xl0 + cap * FP, xl1 + cap * FP, 1, h - 1, INSET, 0, rx_mix(tip, 0xFFFFFFu, 40, 100), tip,
         a);
    rx_slab(c, y, h, xl0 + cap * FP, xl1 + cap * FP, xl0 + (cap + 1) * FP, xl1 + (cap + 1) * FP, 1, h - 1, 0, 0,
         RX_OUTLINE, RX_OUTLINE, a * (sel ? 255 : 170) / 255);
}

/*
 * The Multiplayer screen's cards and its Start button: the band's chips,
 * leaning, a cap on the left end (gold when the part can be chosen, grey
 * when the port cannot run it yet), the white surface when chosen.  A tall
 * card leans no more than a chip of the band does (10 px across), so the
 * column of cards still stands.
 */
static void plasma_mp_part(EidosUiCtx *c, int kind, int x, int y, int w, int h, int lit, int hover, int on)
{
    int lean = LEAN(h) < 10 ? LEAN(h) : 10, sel = on && (lit || hover), a = on ? 255 : 140;
    int cap = kind == 2 ? 9 : 7, bx = x - lean / 2;
    int xl0 = (bx + lean) * FP, xl1 = bx * FP, xr0 = (bx + w + lean) * FP, xr1 = (bx + w) * FP;
    u32 tip = !on ? 0x5A5A5Au : kind == 2 ? 0xF8BC28u : RX_ACCENT;

    if (sel) {
        rx_slab(c, y + 3, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, 0x000000u, 0x000000u, 90);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, h - 1, INSET, INSET, RX_WHITE, RX_WHITE_LO, 255);
    } else {
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, 0x000000u, 0x000000u, a * 150 / 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, h - 1, INSET, INSET, 0x383838u, 0x1A1A1Au, a * 235 / 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, 2, INSET, INSET, 0xFFFFFFu, 0xFFFFFFu, a * 90 / 255);
    }
    rx_slab(c, y, h, xl0, xl1, xl0 + cap * FP, xl1 + cap * FP, 1, h - 1, INSET, 0, rx_mix(tip, 0xFFFFFFu, 40, 100), tip,
            a);
    rx_slab(c, y, h, xl0 + cap * FP, xl1 + cap * FP, xl0 + (cap + 1) * FP, xl1 + (cap + 1) * FP, 1, h - 1, 0, 0,
            RX_OUTLINE, RX_OUTLINE, a * (sel ? 255 : 170) / 255);
}

/*
 * A command button outside the battle's own (the party's and the Bag's in
 * battle: BACK, the faint's next-Pokemon and run): the band's chip, leaning
 * inside its box (the lean taken from its width, so neither end leaves the
 * box), its colour on the cap at the left end, the white surface when
 * chosen.  The word is centred over the part right of the cap.
 */
static void plasma_cmd_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 color, int selected)
{
    int lean = LEAN(h) < 10 ? LEAN(h) : 10, cap = selected ? 9 : 7;
    int xl0 = (x + lean) * FP, xl1 = x * FP, xr0 = (x + w) * FP, xr1 = (x + w - lean) * FP;
    int room = w - lean - cap - 8, font = UI_FONT_LARGE, tx;
    u32 tip = rx_accent_of(color);

    if (selected) {
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, h - 1, INSET, INSET, RX_WHITE, RX_WHITE_LO, 255);
    } else {
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, 0x000000u, 0x000000u, 150);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, h - 1, INSET, INSET, 0x383838u, 0x1A1A1Au, 235);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 1, 2, INSET, INSET, 0xFFFFFFu, 0xFFFFFFu, 90);
    }
    rx_slab(c, y, h, xl0, xl1, xl0 + cap * FP, xl1 + cap * FP, 1, h - 1, INSET, 0, rx_mix(tip, 0xFFFFFFu, 40, 100), tip,
            255);
    rx_slab(c, y, h, xl0 + cap * FP, xl1 + cap * FP, xl0 + (cap + 1) * FP, xl1 + (cap + 1) * FP, 1, h - 1, 0, 0,
            RX_OUTLINE, RX_OUTLINE, selected ? 255 : 170);
    /* a smaller type when the word is wider than the button (a longer word in another language) */
    if (ui_text_w(label, font) > room) {
        font = UI_FONT_MEDIUM;
    }
    if (ui_text_w(label, font) > room) {
        font = UI_FONT_SMALL;
    }
    tx = x + cap + 1 + (w - cap - 1 - ui_text_w(label, font)) / 2;
    rx_label(c, tx, y + ui_text_y(h, font), label, selected, selected ? RX_TEXT : rx_mix(tip, 0xFFFFFFu, 30, 100), font);
}

/* ---------------------------------------------------------------- */
/* Battle: places                                                    */
/* ---------------------------------------------------------------- */

#define BAND_H  56
#define CHIP_H  44
#define CHIP_GAP 5
#define CHIP_LIFT 3

static void plasma_battle_layout(UiBattleLayout *l, int what)
{
    int m = AT_LEAST(SX(12), 8), hb = l->h - l->bar, by = hb - BAND_H, i;
    int ownw = AT_LEAST(SX(220), 190), foew = AT_LEAST(SX(210), 180);
    int text_w = AT_LEAST(SX(190), 142), lean = LEAN(CHIP_H);
    int cw = (l->w - m - lean - text_w - 3 * CHIP_GAP) / 4;

    /* the band on the hint bar: the text's place at its left, the four
     * chips to the right edge.  A chip's place is its box moved half its
     * lean (the click). */
    for (i = 0; i < 4; i++) {
        EidosUiRect r;

        r.x = text_w + k_place_of[i] * (cw + CHIP_GAP) + lean / 2;
        r.y = by + 7;
        r.w = cw;
        r.h = CHIP_H;
        l->cmd[i] = r;
        r.x = text_w + i * (cw + CHIP_GAP) + lean / 2;
        l->move[i] = r;
    }
    l->msg.x = 0;
    l->msg.y = by;
    l->msg.h = BAND_H;
    l->msg.w = what == UI_BATTLE_MESSAGE ? l->w : text_w;
    l->info_x = 10;
    l->info_y = by + 8;
    /* your plates stand on the band at the right, the foe's top left */
    for (i = 0; i < l->n_own && i < 3; i++) {
        l->own[i].x = l->w - m - ownw;
        l->own[i].w = ownw;
        l->own[i].h = OWN_H;
        l->own[i].y = by - 6 - OWN_H - (l->n_own - 1 - i) * (OWN_H + 2);
    }
    /* your balls on your last plate's band, the foe's under its plates */
    l->own_balls_x = l->w - m - ownw + LEAN(BAR_OWN) + 16;
    l->own_balls_y = by - 6 - OWN_H + NAME_H + STRIP_H + 7;
    l->own_balls_right = 0;
    l->foe_x = m;
    l->foe_y = m;
    l->foe_w = foew;
    l->foe_step = FOE_H + 2;
    l->foe_balls_x = m + 6;
    l->foe_balls_y = -1;
}

/* ---------------------------------------------------------------- */
/* Battle: the band                                                  */
/* ---------------------------------------------------------------- */

/* The message's band.  With the commands or the moves up it is under them
 * already (the backdrop), across the screen. */
static void plasma_battle_box(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    if (g_what == UI_BATTLE_MESSAGE) {
        band(c, x, y, w, h, a);
    }
}

static void plasma_battle_backdrop(EidosUiCtx *c, const UiBattleLayout *l, int what)
{
    if (what != g_what) {
        g_what = what;
        g_age = 0;
    } else if (g_age < 100000) {
        g_age++;
    }
    if (what != UI_BATTLE_MESSAGE) {
        band(c, 0, l->msg.y, l->w, l->msg.h, 255);
    }
}

/* The chips' rise into place: their y offset and alpha for the first
 * frames after the commands or the moves appear. */
#define RISE 6

static int rise_y(void)
{
    return g_age < RISE ? (RISE - g_age) * (RISE - g_age) / 4 : 0;
}

static int rise_a(int a)
{
    return g_age < RISE ? a * (g_age + 2) / (RISE + 2) : a;
}

/* The middle of a chip's face (past its cap). */
static int chip_mid(int x, int w, int h, int sel)
{
    return x + LEAN(h) / 2 + w / 2 + (sel ? 5 : 4);
}

/* The commands' icons stand on all four chips or on none: whether every
 * word of the row before had room for its icon, and the row being drawn. */
static int g_cmd_icons = 1, g_cmd_fit = 1, g_cmd_seen;

static void plasma_battle_command(EidosUiCtx *c, int x, int y, int w, int h, int which, const char *name,
                                 u32 color, int sel, int enabled)
{
    /* the game's own icons: the physical move's badge, the field menu's
     * Bag and Pokemon, the touch bar's return arrow; and the room each
     * takes */
    static const int icon_of[4] = { UI_APP_ICON_PHYSICAL, UI_APP_ICON_BAG, UI_APP_ICON_POKEMON, UI_APP_ICON_BACK };
    static const int icon_w[4] = { 34, 22, 22, 16 };
    int a = rise_a(enabled ? 255 : 120), font = UI_FONT_LARGE, tw = ui_text_w(name, font), cx, gw;

    (void)color;
    which &= 3;
    x -= LEAN(h) / 2;
    y += rise_y() - (sel ? CHIP_LIFT : 0);
    chip(c, x, y, w, h, rx_cmd_color[which], sel, a);
    cx = chip_mid(x, w, h, sel);
    gw = icon_w[which] + 5 + tw;
    if (g_cmd_seen & (1 << which)) {
        /* this chip again: a new row begins */
        g_cmd_icons = g_cmd_fit;
        g_cmd_fit = 1;
        g_cmd_seen = 0;
    }
    g_cmd_seen |= 1 << which;
    if (gw > w - 18) {
        g_cmd_fit = 0;
    }
    if (gw <= w - 18 && g_cmd_icons) {
        rx_game_icon(c, cx - gw / 2 + icon_w[which] / 2, y + h / 2, icon_of[which]);
        rx_label(c, cx - gw / 2 + icon_w[which] + 5, y + ui_text_y(h, font), name, sel, enabled ? RX_TEXT : RX_MUTED,
              font);
    } else {
        rx_label(c, cx - tw / 2, y + ui_text_y(h, font), name, sel, enabled ? RX_TEXT : RX_MUTED, font);
    }
}

/* A name too long for a chip, on two small lines cut at the space nearest its middle.  0: it has no space. */
static int chip_name_two(EidosUiCtx *c, int cx, int y, int room, const char *name, int sel, u32 col)
{
    char line[2][48], cut[48];
    size_t len = strlen(name), at = 0, i;
    int k;

    for (i = 1; i + 1 < len && len < sizeof line[0]; i++) {
        size_t off = 2 * i > len ? 2 * i - len : len - 2 * i, best = 2 * at > len ? 2 * at - len : len - 2 * at;

        if (name[i] == ' ' && (at == 0 || off < best)) {
            at = i;
        }
    }
    if (at == 0) {
        return 0;
    }
    snprintf(line[0], sizeof line[0], "%.*s", (int)at, name);
    snprintf(line[1], sizeof line[1], "%s", name + at + 1);
    for (k = 0; k < 2; k++) {
        const char *s = ui_text_fit(cut, sizeof cut, line[k], room, UI_FONT_SMALL);

        rx_label(c, cx + 3 - ui_text_w(s, UI_FONT_SMALL) / 2, y + 4 + 10 * k, s, sel, col, UI_FONT_SMALL);
    }
    return 1;
}

static void plasma_battle_move(EidosUiCtx *c, int x, int y, int w, int h, int type, const char *name, int pp,
                              int maxpp, int sel, int enabled)
{
    int a = rise_a(enabled ? 255 : 130), cx, font;
    const u32 col = enabled && pp > 0 ? RX_TEXT : RX_MUTED;
    char cut[48];

    (void)maxpp;
    x -= LEAN(h) / 2;
    y += rise_y();
    if (name == NULL) {
        /* an empty place: the chip, faint, nothing on it */
        chip(c, x, y, w, h, 0x4A4A4Au, 0, a * 110 / 255);
        return;
    }
    y -= sel ? CHIP_LIFT : 0;
    chip(c, x, y, w, h, ui_type_color(type), sel, a);
    cx = chip_mid(x, w, h, sel);
    if (ui_text_w(name, UI_FONT_MEDIUM) <= w - 14 || !chip_name_two(c, cx, y, w - 14, name, sel, col)) {
        font = ui_text_w(name, UI_FONT_LARGE) <= w - 20 ? UI_FONT_LARGE : UI_FONT_MEDIUM;
        name = ui_text_fit(cut, sizeof cut, name, w - 14, font);
        rx_label(c, cx + 3 - ui_text_w(name, font) / 2, y + 8, name, sel, col, font);
    }
    rx_type_word(c, cx - 3 - ui_text_w(ui_type_name(type), UI_FONT_SMALL) / 2, y + h - 18, type, sel);
}

/* A wordless button: a chip of the band, its cap in the accent. */
static int plasma_battle_button(EidosUiCtx *c, int x, int y, int w, int h, int sel)
{
    x -= LEAN(h) / 2;
    y -= sel ? CHIP_LIFT : 0;
    chip(c, x, y, w, h, RX_ACCENT, sel, 255);
    return sel ? CHIP_LIFT : 0;
}

/* The chosen move in the band's text place. */
static void plasma_battle_move_info(EidosUiCtx *c, const UiBattleLayout *l, const UiMoveInfo *m)
{
    rx_move_info(c, l->info_x, l->info_y, l->msg.w - l->info_x - 14, m, g_age);
}

/* ---------------------------------------------------------------- */
/* The field's X menu                                                */
/* ---------------------------------------------------------------- */

#define MENU_BAND_H 50
#define MENU_CHIP_H 38

/* The band along the bottom, as the battle's: the menu's entries are chips
 * set into it, from the left edge to the right. */
static void plasma_field_menu_layout(UiFieldMenuLayout *l)
{
    int m = AT_LEAST(SX(12), 8), lean = LEAN(MENU_CHIP_H), by = l->h - MENU_BAND_H, i;
    int n = l->n > 0 ? l->n : 1, cw = (l->w - 2 * m - lean - (n - 1) * CHIP_GAP) / n;

    for (i = 0; i < l->n; i++) {
        l->btn[i].x = m + i * (cw + CHIP_GAP) + lean / 2;
        l->btn[i].y = by + 7;
        l->btn[i].w = cw;
        l->btn[i].h = MENU_CHIP_H;
    }
    l->party_x = 0;                     /* it runs in from the screen's edge */
    l->party_y = m;
    l->party_w = AT_LEAST(l->party_w, 176);     /* a long name, its sign and its level */
    if (l->party_y + 24 + 6 * l->party_pitch > by) {
        /* a small window: the six rows above the band, closer together */
        l->party_y = 1;
        l->party_pitch = (by - 25) / 6 < 27 ? 27 : (by - 25) / 6;
        l->party_pitch = l->party_pitch > 32 ? 32 : l->party_pitch;
    }
}

static void plasma_field_menu_backdrop(EidosUiCtx *c, const UiFieldMenuLayout *l)
{
    band(c, 0, l->h - MENU_BAND_H, l->w, MENU_BAND_H, 255);
}

static void plasma_field_menu_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                                     const UiImage *icon, int state)
{
    int sel = state != 0, font = UI_FONT_LARGE, tw = ui_text_w(label, font), iw = icon != NULL ? 26 : 0, cx, gw;

    x -= LEAN(h) / 2;
    y -= sel ? CHIP_LIFT : 0;
    chip(c, x, y, w, h, sel ? RX_ACCENT : 0x8A8A8Au, sel, 255);
    cx = chip_mid(x, w, h, sel);
    if (w < 84 && icon != NULL) {
        /* a narrow tile (a small window): the icon over its word, each on the lean */
        int iy = y + 1, ty = y + h - 9, in = (h / 2 - (iy - y + icon->h / 2)) / 2, tn = (h / 2 - (ty - y + 4)) / 2;

        ui_image(c, cx + in - icon->w / 2, iy, icon, 1);
        tw = ui_text_w(label, UI_FONT_SMALL);
        rx_label(c, cx + tn - tw / 2, ty, label, sel, RX_TEXT, UI_FONT_SMALL);
        return;
    }
    gw = iw + tw;
    if (gw > w - 14) {
        font = UI_FONT_MEDIUM;
        tw = ui_text_w(label, font);
        gw = iw + tw;
    }
    if (icon != NULL) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + 8, y + 2, w, h - 4);
        ui_image(c, cx - gw / 2 + (22 - icon->w) / 2, y + (h - icon->h) / 2 + 1, icon, 1);
        ui_pop(c, 0, 0, &saved);
    }
    rx_label(c, cx - gw / 2 + iw, y + ui_text_y(h, font), label, sel, RX_TEXT, font);
}

/* ---------------------------------------------------------------- */
/* The title's menu                                                  */
/* ---------------------------------------------------------------- */

/* CONTINUE's card under the logo in the middle; the other entries chips of
 * the band along the bottom, as the X menu's: one row, however many. */
static int g_title_band_h = MENU_BAND_H;
/* The row's one type (set by the layout from the names). */
static int g_title_font = UI_FONT_LARGE;

/* A name's two lines for a plate: broken at the space, or after the hyphen,
 * nearest its middle (b empty: one word). */
static void title_two_lines(const char *label, char *a, char *b, int cap)
{
    int n = (int)strlen(label), i, best = -1;

    for (i = 1; i < n - 1; i++) {
        if ((label[i] == ' ' || label[i] == '-') && (best < 0 || abs(2 * i - n) < abs(2 * best - n))) {
            best = i;
        }
    }
    b[0] = '\0';
    if (best < 0) {
        snprintf(a, (size_t)cap, "%s", label);
        return;
    }
    snprintf(a, (size_t)cap, "%.*s", best + (label[best] == '-' ? 1 : 0), label);
    snprintf(b, (size_t)cap, "%s", label + best + 1);
}

/* The width a name needs in a type: its one line, or the wider of its two. */
static int title_need(const char *label, int font, int two)
{
    char a[48], b[48];
    int wa, wb;

    if (!two) {
        return ui_text_w(label, font);
    }
    title_two_lines(label, a, b, (int)sizeof a);
    if (b[0] == '\0') {
        return ui_text_w(label, font);
    }
    wa = ui_text_w(a, font);
    wb = ui_text_w(b, font);
    return wa > wb ? wa : wb;
}

static void plasma_title_menu_layout(UiTitleMenuLayout *l, int phase)
{
    static const int k_fonts[3] = { UI_FONT_LARGE, UI_FONT_MEDIUM, UI_FONT_SMALL };
    int m = AT_LEAST(SX(12), 8), lean = LEAN(MENU_CHIP_H), i;
    int n = l->n_rows, cw, total, x0, avail, cardw, cardh, block, top, lh, by;
    int wide[8], room, f, pad = 20, x;

    if (n < 1 || n > 8) {
        return;                         /* too many for the band: Kosmos's */
    }
    if (phase == 0) {
        l->across = n;
        return;
    }
    g_title_band_h = 12 + MENU_CHIP_H;
    by = l->h - g_title_band_h;
    room = l->w - 2 * m - lean - (n - 1) * CHIP_GAP;      /* for the n plates */
    cw = room / n;
    cw = cw > 168 ? 168 : cw;
    for (i = 0; i < n; i++) {
        wide[i] = cw;
    }
    g_title_font = UI_FONT_LARGE;
    if (l->label[0] != NULL) {
        /* from the large type down: equal plates if every name fits one,
         * else plates as wide as their names need if the row fits the
         * screen; the next type only when neither does */
        int done = 0;

        pad = 20;       /* 10 px clear each side of a name: the plate's leaning rule takes 5 of its left */
        for (f = 0; f < 3 && !done; f++) {
            int need[8], sum = 0, equal = 1;

            for (i = 0; i < n; i++) {
                need[i] = l->label[i] != NULL ? title_need(ui_tr(l->label[i]), k_fonts[f], 1) : 0;
                if (need[i] > cw - pad) {
                    equal = 0;
                }
                sum += need[i] + pad < 40 ? 40 : need[i] + pad;
            }
            if (!equal && f == 2 && sum > room && pad > 10) {
                pad -= pad > 14 ? 6 : 4;        /* the small type: less clear space before an overflow */
                f--;
                continue;
            }
            if (equal) {
                done = 1;
            } else if (sum <= room || f == 2) {
                int spare = sum < room ? (room - sum) / n : 0;

                for (i = 0; i < n; i++) {
                    wide[i] = (need[i] + pad < 40 ? 40 : need[i] + pad) + spare;
                }
                done = 1;
            }
            if (done) {
                g_title_font = k_fonts[f];
            }
        }
    }
    total = lean + (n - 1) * CHIP_GAP;
    for (i = 0; i < n; i++) {
        total += wide[i];
    }
    x0 = (l->w - total) / 2;
    x = x0 + lean / 2;
    for (i = 0; i < n; i++) {
        l->row[i].x = x;
        l->row[i].y = by + 7;
        l->row[i].w = wide[i];
        l->row[i].h = MENU_CHIP_H;
        x += wide[i] + CHIP_GAP;
    }
    avail = by - 12;
    cardw = l->w * 50 / 100;
    cardw = cardw < 260 ? 260 : cardw > 340 ? 340 : cardw;
    lh = l->logo_h;
    if (!l->has_card) {
        l->logo.w = lh > 0 && lh <= avail ? l->logo_w : 0;
        l->logo.h = lh;
        l->logo.x = (l->w - l->logo_w) / 2;
        l->logo.y = 6 + (avail - lh) / 2;
        return;
    }
    cardh = avail - lh - 8;
    if (lh <= 0 || cardh < 100) {
        lh = 0;
        cardh = avail - 8;
    }
    cardh = cardh < 100 ? 100 : cardh > 150 ? 150 : cardh;
    block = (lh > 0 ? lh + 8 : 0) + cardh;
    top = 6 + (avail - block) / 2;
    l->logo.w = lh > 0 ? l->logo_w : 0;
    l->logo.h = lh;
    l->logo.x = (l->w - l->logo_w) / 2;
    l->logo.y = top;
    l->card.x = (l->w - cardw) / 2;
    l->card.y = top + (lh > 0 ? lh + 8 : 0);
    l->card.w = cardw;
    l->card.h = cardh;
}

static void plasma_title_menu_backdrop(EidosUiCtx *c, const UiTitleMenuLayout *l)
{
    rx_cool(1);
    if (l->across) {
        band(c, 0, l->h - g_title_band_h, l->w, g_title_band_h, 255);
    }
}

static void plasma_title_menu_row(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int selected,
                                  int hover)
{
    int sel = selected || hover, font = g_title_font, cx;
    const char *name = label;      /* (the caller's words, in the game's language) */

    if (h != MENU_CHIP_H) {
        /* Kosmos's places (too many entries for the band): a list's row */
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, sel ? UI_CYAN2 : UI_BODY, UI_EDGE, 240);
        rx_label(c, x + 17, y + ui_text_y(h, UI_FONT_LARGE), label, sel, RX_TEXT, UI_FONT_LARGE);
        return;
    }
    x -= LEAN(h) / 2;
    y -= selected ? CHIP_LIFT : 0;
    chip(c, x, y, w, h, selected ? RX_PLASMA_BLUE : 0x8A8A8Au, sel, 255);
    cx = chip_mid(x, w, h, sel);
    if (ui_text_w(name, font) <= w - 12) {
        rx_label(c, cx - ui_text_w(name, font) / 2, y + ui_text_y(h, font), name, sel, RX_TEXT, font);
    } else {
        /* two lines, each at the leaning plate's middle at its own height
         * (the plate leans one pixel across for two down) */
        char a[48], b[48];
        int pitch = font == UI_FONT_LARGE ? 13 : 11, ty = y + ui_text_y(h, font);

        title_two_lines(name, a, b, (int)sizeof a);
        rx_label(c, cx + pitch / 4 - ui_text_w(a, font) / 2, ty - pitch / 2, a, sel, RX_TEXT, font);
        rx_label(c, cx - pitch / 4 - ui_text_w(b, font) / 2, ty - pitch / 2 + pitch, b, sel, RX_TEXT, font);
    }
}

/* [party] */
/* ---------------------------------------------------------------- */
/* The party screen                                                  */
/* ---------------------------------------------------------------- */

#define PARTY_TOP 28

/* A screen's ground: dark glass in the screen's own hue, the lean drawn
 * large across it (a lighter field from `at` percent of the width, two thin
 * stripes of the hue before it), the dot mesh over all. */
static void plasma_ground(EidosUiCtx *c, int w, int h, int at, u32 hue)
{
    int x, y, sx = w * at / 100, l = LEAN(h);
    u32 top = rx_mix(0x0C0C0Cu, hue, 20, 100), bot = rx_mix(0x1C1C1Cu, hue, 42, 100);

    for (y = 0; y < h; y++) {
        ui_fill(c, 0, y, w, 1, R(rx_mix(top, bot, y, h - 1)), 236);
    }
    rx_slab(c, 0, h, (sx + l) * FP, sx * FP, w * FP, w * FP, 0, h, 0, 0, rx_mix(hue, 0xFFFFFFu, 30, 100),
            rx_mix(hue, 0xFFFFFFu, 30, 100), 26);
    rx_slab(c, 0, h, (sx - 14 + l) * FP, (sx - 14) * FP, (sx - 8 + l) * FP, (sx - 8) * FP, 0, h, 0, 0, hue, hue, 150);
    rx_slab(c, 0, h, (sx - 24 + l) * FP, (sx - 24) * FP, (sx - 22 + l) * FP, (sx - 22) * FP, 0, h, 0, 0, hue, hue, 110);
    for (y = 6; y < h - 2; y += 5) {
        for (x = 3; x < w - 3; x += 5) {
            ui_fill(c, x, y, 2, 2, R(rx_mix(0x3A3A3Au, hue, 25, 100)), 70);
        }
    }
}


/* The party as a leaning column of plates at the left, the chosen Pokemon
 * standing at the right over the battle's own HP plate, and the band along
 * the bottom: the prompt at its left, the menu's entries its chips. */
static void plasma_party_layout(UiPartyLayout *l)
{
    int m = AT_LEAST(SX(12), 8), by = l->h - MENU_BAND_H, i;
    int avail = by - PARTY_TOP - 8, ph = (avail - 5 * 3) / 6, pw = l->w * 42 / 100;
    int text_w = AT_LEAST(SX(200), 150);

    ph = ph < 24 ? 24 : ph > 36 ? 36 : ph;
    l->frame.x = 0;
    l->frame.y = 0;
    l->frame.w = l->w;
    l->frame.h = l->h;
    l->header = 0;
    l->column = 1;
    l->no_exit = 1;
    for (i = 0; i < 6; i++) {
        l->slot[i].x = m + (5 - i) * (ph + 3) / 2;
        l->slot[i].y = PARTY_TOP + 4 + i * (ph + 3);
        l->slot[i].w = pw;
        l->slot[i].h = ph;
    }
    l->detail.x = m + pw + 5 * (ph + 3) / 2 + LEAN(ph) + 10;
    l->detail.y = PARTY_TOP + 2;
    l->detail.w = l->w - m - l->detail.x;
    l->detail.h = by - 6 - l->detail.y;
    l->msg.x = 10;
    l->msg.y = by + 8;
    l->msg.w = text_w;
    l->msg.h = MENU_BAND_H - 12;
    l->menu_apart = 1;
    if (l->menu_n > 0 && l->menu_n <= 5) {
        int cw = (l->w - m - text_w - 16 - LEAN(MENU_CHIP_H)) / l->menu_n;

        cw = cw > 120 ? 120 : cw;
        l->menu_across = 1;
        l->menu.w = cw * l->menu_n;
        l->menu.x = l->w - m - LEAN(MENU_CHIP_H) / 2 - l->menu.w;
        l->menu.y = by + 7;
        l->menu.h = MENU_CHIP_H;
        l->msg.w = l->menu.x - 16;
    } else {
        l->menu.w = 136;
        l->menu.x = l->w - m - l->menu.w;
        l->menu.y = PARTY_TOP + 20;
        l->menu.h = by - 8 - l->menu.y;
    }
}

static void plasma_party_backdrop(EidosUiCtx *c, const UiPartyLayout *l, const char *title, const char *sub,
                                  const char *right)
{
    int by = l->h - MENU_BAND_H;

    plasma_ground(c, l->w, by, 46, 0x1478D0u);
    ui_header(c, 0, 3, l->w, title, sub, right, UI_SKY);
    band(c, 0, by, l->w, MENU_BAND_H, 255);
}

/* The held-item mark in Plasma: the game's jar with its body in Plasma's
 * gold (the levels'), its own black edge (kit.h, ui_held_icon). */
static const u32 k_plasma_held[4] = { RX_OUTLINE, 0xDCDEE8u, 0xF8BC28u, 0xC88C10u };

static void plasma_party_plate(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m)
{
    int x = r->x, y = r->y, w = r->w, h = r->h, sel = m->sel, lean = LEAN(h), nx, tw, fainted;
    char s[48];

    if (m->name == NULL) {
        rx_slab(c, y, h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 0, h, 0, 0, 0x000000u, 0x000000u,
                70);
        return;
    }
    fainted = m->level > 0 && m->hp == 0;
    x += sel ? 8 : 0;
    chip(c, x, y, w, h, fainted ? 0xC02010u : sel ? UI_SKY : 0x8A8A8Au, sel, 255);
    if (m->icon != NULL) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x, y - 6, w, h + 6);
        ui_image(c, x + lean / 2 + 12 + (30 - m->icon->w) / 2, y + (h - m->icon->h) / 2 - 3, m->icon, 1);
        ui_pop(c, 0, 0, &saved);
    }
    /* the game's mark for what it holds, on the feet of the icon where the
     * game has it (it was a plain dot at the start of the HP bar, read as
     * the bar's end): the jar's body in Plasma's gold (its levels'), its own
     * black edge */
    ui_held_mark_swap(c, x + lean / 2 + 11, y + (h - 32) / 2 - 3, m->item, k_plasma_held);
    nx = rx_label(c, x + lean / 2 + 48, y + 2, m->name, sel, RX_TEXT, UI_FONT_LARGE);
    ui_gender(c, nx + 3, y + 2, m->gender, UI_FONT_LARGE);
    if (m->level <= 0) {
        return;
    }
    snprintf(s, sizeof(s), "%s%d", ui_tr("Lv."), m->level);
    tw = ui_text_w(s, UI_FONT_SMALL);
    rx_label(c, x + w + lean / 2 - 8 - tw, y + 4, s, sel, sel ? RX_INK : RX_ACCENT, UI_FONT_SMALL);
    if (m->status >= 0) {
        ui_status_badge(c, x + w + lean / 2 - 8 - tw - 30, y + 3, m->status);
    }
    if (m->moving) {
        rx_label(c, x + w + lean / 2 - 8 - tw - 34, y + 4, ui_tr("MOVE"), sel, sel ? 0x0878C0u : UI_SKY, UI_FONT_SMALL);
    }
    if (m->note != NULL) {
        ui_text(c, x + 48, y + h - 12, m->note, sel ? R(rx_mix(m->note_rgb, 0x000000u, 40, 100)) : R(m->note_rgb),
                sel ? -1 : (s32)R(0x0C0C0Cu), UI_FONT_SMALL, 1);
        return;
    }
    snprintf(s, sizeof(s), "%d/%d", m->hp, m->maxhp);
    tw = ui_text_w(s, UI_FONT_SMALL);
    ui_bar(c, x + 48, y + h - 9, w - 48 - tw - 14, 5, m->hp, m->maxhp);
    rx_label(c, x + w - 8 - tw, y + h - 12, s, sel, RX_TEXT, UI_FONT_SMALL);
}

/* The chosen Pokemon: its picture large, the battle's own HP plate under it
 * and its types. */
static void plasma_party_detail(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m, u32 frame)
{
    int x = r->x, y = r->y, w = r->w, h = r->h, k = 1, pw = 96, phh = 96, py, plw;

    if (m == NULL || m->name == NULL) {
        return;
    }
    if (m->front != NULL) {
        pw = m->front->w;
        phh = m->front->h;
        k = (w - 8) / pw < (h - OWN_H - 24) / phh ? (w - 8) / pw : (h - OWN_H - 24) / phh;
        k = k < 1 ? 1 : k > 3 ? 3 : k;
    }
    py = y + ((h - OWN_H - 22) - phh * k) / 2;
    py = py < y ? y : py;
    /* a stand: the white strip's lean under its feet */
    rx_slab(c, py + phh * k - 10, 8, (x + w / 2 - 30 * k) * FP, (x + w / 2 - 30 * k - 4) * FP,
            (x + w / 2 + 30 * k + 4) * FP, (x + w / 2 + 30 * k) * FP, 0, 8, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 40);
    if (m->front != NULL) {
        ui_mon_front_form_draw(c, (u16)m->species, (u8)m->form, m->gender, m->shiny, frame, x + (w - pw * k) / 2, py, pw * k,
                               phh * k);
    } else if (m->icon != NULL) {
        ui_image(c, x + (w - m->icon->w * 2) / 2, py + 16, m->icon, 2);
    }
    plw = w > 230 ? 230 : w;
    if (m->level > 0) {
        rx_plate(c, x + w - plw, y + h - OWN_H - 18, plw, m->name, m->gender, m->level, m->hp, m->maxhp, 0, 1);
        ui_type_tag(c, x + w - plw + 14, y + h - 14, 46, m->type1);
        if (m->type2 != m->type1) {
            ui_type_tag(c, x + w - plw + 14 + 50, y + h - 14, 46, m->type2);
        }
    } else {
        rx_otext(c, x + (w - ui_text_w(m->name, UI_FONT_LARGE)) / 2, y + h - 30, m->name, RX_TEXT, RX_PLATE_OL,
                 UI_FONT_LARGE);
    }
}

static void plasma_party_prompt(EidosUiCtx *c, const EidosUiRect *r, const char *text)
{
    rx_label(c, r->x, r->y + ui_text_y(r->h, UI_FONT_LARGE), text, 0, RX_TEXT, UI_FONT_LARGE);
}

static void plasma_party_menu_entry(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int sel,
                                    int across)
{
    int font = UI_FONT_LARGE, cx;

    if (!across) {
        chip(c, x - LEAN(h) / 2, y, w, h, sel ? RX_ACCENT : 0x8A8A8Au, sel, 255);
        rx_label(c, x + 14, y + ui_text_y(h, font), label, sel, RX_TEXT, font);
        return;
    }
    x -= LEAN(h) / 2;
    y -= sel ? CHIP_LIFT : 0;
    chip(c, x, y, w, h, sel ? RX_ACCENT : 0x8A8A8Au, sel, 255);
    cx = chip_mid(x, w, h, sel);
    if (ui_text_w(label, font) > w - 20) {
        font = UI_FONT_MEDIUM;
    }
    if (ui_text_w(label, font) > w - 20) {
        font = UI_FONT_SMALL;
    }
    rx_label(c, cx - ui_text_w(label, font) / 2, y + ui_text_y(h, font), label, sel, RX_TEXT, font);
}


/* A Pokemon's row in a list (the X menu's party, the battle's): the party
 * screen's leaning plate, small. */
static void plasma_party_row(EidosUiCtx *c, int x, int y, int w, int slot, const char *name, int gender, int level,
                             int hp, int maxhp, const UiImage *icon, int selected)
{
    const int h = ui_party_row_height_now();
    int lean = LEAN(h), nx, tw, fainted = level > 0 && hp == 0;
    char s[48];

    (void)slot;
    w -= lean;
    if (name == NULL) {
        rx_slab(c, y, h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 0, h, 0, 0, 0x000000u, 0x000000u,
                70);
        return;
    }
    chip(c, x, y, w, h, fainted ? 0xC02010u : selected ? UI_SKY : 0x8A8A8Au, selected, 255);
    if (icon != NULL) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x, y - 6, w, h + 6);
        ui_image(c, x + lean / 2 + 10 + (28 - icon->w) / 2, y + (h - icon->h) / 2 - 2, icon, 1);
        ui_pop(c, 0, 0, &saved);
        /* what it holds, on the icon's feet (ui_party_row_held) */
        ui_held_mark_swap(c, x + lean / 2 + 10 + (28 - icon->w) / 2, y + (h - icon->h) / 2 - 2, ui_party_row_take_held(),
                          k_plasma_held);
    }
    {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + lean / 2 + 42, y, w - 42 - 34, h);
        nx = rx_label(c, x + lean / 2 + 42, y + 2, name, selected, RX_TEXT, UI_FONT_LARGE);
        ui_gender(c, nx + 3, y + 2, gender, UI_FONT_LARGE);
        ui_pop(c, 0, 0, &saved);
    }
    if (level <= 0) {
        return;
    }
    snprintf(s, sizeof(s), "%s%d", ui_tr("Lv."), level);
    tw = ui_text_w(s, UI_FONT_SMALL);
    rx_label(c, x + w + lean / 2 - 8 - tw, y + 4, s, selected, selected ? RX_INK : RX_ACCENT, UI_FONT_SMALL);
    snprintf(s, sizeof(s), "%d/%d", hp, maxhp);
    tw = ui_text_w(s, UI_FONT_SMALL);
    ui_bar(c, x + 42, y + h - 9, w - 42 - tw - 12, 5, hp, maxhp);
    rx_label(c, x + w - 6 - tw, y + h - 12, s, selected, RX_TEXT, UI_FONT_SMALL);
}
/* [/party] */
/* [bag] */
/* ---------------------------------------------------------------- */
/* The Bag                                                           */
/* ---------------------------------------------------------------- */

/* The pockets are the band's chips; the list a column of leaning rows at
 * the left; the chosen item stands large at the right, its words under it. */
static void plasma_bag_layout(UiBagLayout *l)
{
    int m = AT_LEAST(SX(12), 8), by = l->h - MENU_BAND_H, lean = LEAN(MENU_CHIP_H), i;
    int cw = (l->w - 2 * m - lean - 4 * CHIP_GAP) / 5, lw = l->w * 48 / 100;

    l->frame.x = 0;
    l->frame.y = 0;
    l->frame.w = l->w;
    l->frame.h = l->h;
    for (i = 0; i < 5; i++) {
        l->pocket[i].x = m + i * (cw + CHIP_GAP) + lean / 2;
        l->pocket[i].y = by + 7;
        l->pocket[i].w = cw;
        l->pocket[i].h = MENU_CHIP_H;
    }
    l->list.x = m;
    l->list.y = PARTY_TOP + 6;
    l->list.w = lw;
    l->list.h = by - 8 - l->list.y;
    l->rowh = (l->list.h - 5 * 2) / 6;
    l->rowh = l->rowh < 22 ? 22 : l->rowh > 32 ? 32 : l->rowh;
    l->detail.x = m + lw + 26;
    l->detail.y = PARTY_TOP + 6;
    l->detail.w = l->w - m - l->detail.x;
    l->detail.h = by - 8 - l->detail.y;
}

static void plasma_bag_backdrop(EidosUiCtx *c, const UiBagLayout *l, const char *pocket)
{
    int by = l->h - MENU_BAND_H;

    plasma_ground(c, l->w, by, 52, 0xC82850u);
    ui_header(c, 0, 3, l->w, ui_tr("BAG"), pocket, "", UI_PINK);
    band(c, 0, by, l->w, MENU_BAND_H, 255);
}

static void plasma_bag_pocket(EidosUiCtx *c, const EidosUiRect *r, int which, const char *name, int count, int sel,
                              int hover)
{
    int x = r->x - LEAN(r->h) / 2, y = r->y - (sel ? CHIP_LIFT : 0), font = UI_FONT_LARGE, cx;
    char s[12];

    (void)which;
    chip(c, x, y, r->w, r->h, sel ? UI_PINK : hover ? 0xC8C8C8u : 0x8A8A8Au, sel, 255);
    cx = chip_mid(x, r->w, r->h, sel);
    if (ui_text_w(name, font) > r->w - 24) {
        font = UI_FONT_SMALL;
    }
    rx_label(c, cx - ui_text_w(name, font) / 2, y + ui_text_y(r->h, font) - (count > 0 && !sel ? 4 : 0), name, sel,
             RX_TEXT, font);
    if (count > 0 && !sel) {
        snprintf(s, sizeof(s), "%d", count);
        rx_label(c, cx - ui_text_w(s, UI_FONT_SMALL) / 2, y + r->h - 13, s, 0, RX_MUTED, UI_FONT_SMALL);
    }
}

static void plasma_bag_row(EidosUiCtx *c, int x, int y, int w, int h, const UiImage *icon, const char *name,
                           int count, int sel, int hover)
{
    int lean = LEAN(h), ty = ui_text_y(h, UI_FONT_LARGE), tx = lean / 2 + 16, on = sel || hover;
    EidosUiRect saved;
    char s[16];

    w -= lean;
    if (name == NULL) {
        rx_slab(c, y, h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 0, h, 0, 0, 0x000000u, 0x000000u,
                60);
        return;
    }
    x += sel ? 6 : 0;
    chip(c, x, y, w, h, sel ? UI_PINK : 0x8A8A8Au, on, 255);
    if (icon != NULL) {
        ui_image(c, x + tx, y + (h - icon->h) / 2, icon, 1);
        tx += icon->w + 4;
    }
    s[0] = '\0';
    if (count > 0) {
        snprintf(s, sizeof(s), "\xC3\x97%d", count);
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, x + tx, y, w - tx - 10 - ui_text_w(s, UI_FONT_LARGE), h);
    rx_label(c, x + tx, y + ty, name, on, RX_TEXT, UI_FONT_LARGE);
    ui_pop(c, 0, 0, &saved);
    if (count > 0) {
        rx_label(c, x + w + lean / 2 - 8 - ui_text_w(s, UI_FONT_LARGE), y + ty, s, on, RX_TEXT, UI_FONT_LARGE);
    }
}

/* The item's pane: no box; a leaning stand under the picture, a white rule
 * between the name and the words. */
static void plasma_bag_detail_frame(EidosUiCtx *c, const EidosUiRect *r, int shown)
{
    int cx = r->x + r->w / 2, fh = 64, t = LEAN(fh) / 2, x0 = r->x + 6, x1 = r->x + r->w - 6;

    /* the field: across the pane's head, leaning, the pink fading down */
    rx_slab(c, r->y + 2, fh, (x0 + 2 * t) * FP, x0 * FP, x1 * FP, (x1 - 2 * t) * FP, 0, fh, 0, 0, 0xF04878u, 0x802040u,
            shown ? 150 : 70);
    rx_slab(c, r->y + 2, fh, (x0 + 2 * t) * FP, x0 * FP, (x0 + 2 * t + 2) * FP, (x0 + 2) * FP, 0, fh, 0, 0, RX_WHITE,
            RX_WHITE, 255);
    rx_slab(c, r->y + 2, fh, (x1 - 2) * FP, (x1 - 2 * t - 2) * FP, x1 * FP, (x1 - 2 * t) * FP, 0, fh, 0, 0, RX_WHITE,
            RX_WHITE, 255);
    if (!shown) {
        return;
    }
    ui_ellipse(c, cx - 26, r->y + 46, 52, 10, R(0x000000u), UI_NONE, 80);
    ui_fill(c, r->x + 8, r->y + 74, r->w - 16, 1, R(RX_OUTLINE), 255);
    ui_fill(c, r->x + 8, r->y + 75, r->w - 16, 2, R(RX_WHITE), 255);
}
/* [/bag] */
/* [app] */
/* ---------------------------------------------------------------- */
/* A screen's ground and window                                      */
/* ---------------------------------------------------------------- */

/* A box with its top left and bottom right corners cut (the theme's cut),
 * smooth, in an ink line. */
static void dex_cutbox(EidosUiCtx *c, int x, int y, int w, int h, int cut, u32 top, u32 bot, u32 ink)
{
    int i;

    for (i = 0; i < 2; i++) {
        int in = i * 2, X = x + in, Y = y + in, W = w - 2 * in, Hh = h - 2 * in, C = cut - in;
        u32 a = i ? top : ink, b = i ? bot : ink, m1, m2;

        C = C < 1 ? 1 : C;
        m1 = rx_mix(a, b, C, Hh - 1);
        m2 = rx_mix(a, b, Hh - C, Hh - 1);
        rx_slab(c, Y, C, (X + C) * FP, X * FP, (X + W) * FP, (X + W) * FP, 0, C, 0, 0, a, m1, 255);
        rx_slab(c, Y + C, Hh - 2 * C, X * FP, X * FP, (X + W) * FP, (X + W) * FP, 0, Hh - 2 * C, 0, 0, m1, m2, 255);
        rx_slab(c, Y + Hh - C, C, X * FP, X * FP, (X + W) * FP, (X + W - C) * FP, 0, C, 0, 0, m2, b, 255);
    }
}

/* A screen of the device: dark glass with a leaning glint when it is off,
 * the screen's wine ground coming on (lit 0..256), a line in the hue. */
static void dex_glass(EidosUiCtx *c, const EidosUiRect *r, int lit, u32 line)
{
    int y, a = lit >= 256 ? 255 : lit * 255 / 256, gx = r->x + r->w * 16 / 100, gw = r->w * 14 / 100;

    ui_fill(c, r->x - 4, r->y - 4, r->w + 8, r->h + 8, R(0x101014u), 255);
    if (a < 255) {
        for (y = 0; y < r->h; y++) {
            ui_fill(c, r->x, r->y + y, r->w, 1, R(rx_mix(0x2A2A32u, 0x121216u, y, r->h - 1)), 255);
        }
        rx_slab(c, r->y, r->h, (gx + r->h / 4) * FP, gx * FP, (gx + gw + r->h / 4) * FP, (gx + gw) * FP, 0, r->h, 0, 0,
                0xFFFFFFu, 0xFFFFFFu, 22);
    }
    if (a > 0) {
        for (y = 0; y < r->h; y++) {
            ui_fill(c, r->x, r->y + y, r->w, 1, R(rx_mix(0x1C1014u, 0x3A1820u, y, r->h - 1)), a);
        }
        for (y = r->y + 3; y < r->y + r->h; y += 4) {
            ui_fill(c, r->x, y, r->w, 1, R(0x000000u), a * 36 / 255);
        }
        ui_fill(c, r->x - 1, r->y - 1, r->w + 2, 1, R(line), a);
        ui_fill(c, r->x - 1, r->y + r->h, r->w + 2, 1, R(line), a);
        ui_fill(c, r->x - 1, r->y, 1, r->h, R(line), a);
        ui_fill(c, r->x + r->w, r->y, 1, r->h, R(line), a);
    }
}

/* The Pokedex as the device, the theme's take: the silver body with the
 * pink ball, its corners cut, the white strip along the upper half. */
static void plasma_dex(EidosUiCtx *c, int open)
{
    const u32 ink = 0x16161Au, top = 0xDCDCE2u, bot = 0x9C9CA8u, hue = 0xF04860u;
    RxDex g;

    rx_dex_geom(c, open, &g);
    if (g.slide > 0) {
        int x = g.s2.x - 14, w = g.l_end - x, y = g.top + 3, h = g.hh - 6, tx = g.s2.x + g.sw * 62 / 100;

        ui_fill(c, tx, y + h - 2, 26, 5, R(ink), 255);
        ui_fill(c, tx + 1, y + h - 1, 24, 3, R(0x30B868u), 255);
        dex_cutbox(c, x, y, w, h, 12, rx_mix(top, 0x000000u, 14, 100), rx_mix(bot, 0x000000u, 14, 100), ink);
        dex_glass(c, &g.s2, g.lit, hue);
    }
    dex_cutbox(c, g.x0, g.top, g.u_end - g.x0, g.hh, 14, top, bot, ink);
    ui_fill(c, g.x0 + 16, g.top + 3, g.u_end - g.x0 - 22, 2, R(0xFFFFFFu), 255);
    if (g.slide > 0) {
        ui_fill(c, g.u_end, g.top + 9, 3, g.hh - 18, R(0x000000u), 80);
    }
    rx_dex_lid(c, &g, 0xE8507Au, top, ink, 0x1C1014u, 0x3A1820u, 0xF04860u, 0, 14, 0);
    dex_glass(c, &g.s1, g.lit, hue);
    rx_head_pad(2);     /* the screen's line runs along a title's left end: the cap keeps 2 px from it */
}

/* The Trainer Card's stage colours: green, purple, red, silver, gold, black. */
static const u32 k_card_stage[6] = { 0x58C058u, 0xA878E0u, 0xE85858u, 0xC8CCD8u, 0xF0C028u, 0x40404Cu };

/* A screen's own hue. */
static u32 app_hue(const char *app)
{
    static const struct {
        const char *app;
        u32 hue;
    } k[] = {
        { "summary", 0x1478D0u }, { "relearn", 0x1478D0u }, { "pc", 0x1890C8u },  { "dex", 0xD02840u },    { "card", 0x18B078u },
        { "shop", 0x2060D0u },    { "save", 0x20A0E0u }, { "options", 0x8A6AD8u }, { "settings", 0x8A6AD8u },
        { "namein", 0x18A8A0u },  { "xtrans", 0x18A8A0u }, { "mystery", 0xD86090u }, { "battle-bag", 0xC82850u },
        { "battle-party", 0x1478D0u }, { "battle-forget", 0x1478D0u }, { "wireless", 0xE08020u }, { "entree", 0x30A040u }, { "survey", 0x30A040u },
    };
    unsigned i;

    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        if (strcmp(app, k[i].app) == 0) {
            return k[i].hue;
        }
    }
    return 0x707070u;
}

/*
 * No screen stands in a window over the world: each is on the glass.  The
 * summary takes the whole screen; the others keep their place on it, a
 * darker leaning field behind them between two white rules.
 */
/* The feet of the top bar's buttons' rules (left, right; canvas pixels at
 * the bar's foot), as "bar-button" last drew them: a sheet that is a button
 * carried on starts exactly there. */
static int g_bb_l[8], g_bb_r[8], g_bb_at;

/* a thin band across the screen between two white rules */
static int pf_press_start(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w;

    ui_fill(c, 0, frame->y, w, frame->h, R(0x101010u), 200);
    ui_fill(c, 0, frame->y, w, 1, R(RX_WHITE), 255);
    ui_fill(c, 0, frame->y + frame->h - 1, w, 1, R(RX_WHITE), 255);
    return 1;
}

/* the glass card in its stage's colour: the colour along its top and
 * in its accents, a pale ring across it */
static int pf_card(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    u32 col = k_card_stage[ui_card_stage(app)];
    int cx = frame->x + frame->w * 70 / 100, cy = frame->y + frame->h / 2, r = frame->h * 60 / 100;
    EidosUiRect saved;

    rx_accent(col);
    ui_panel(c, frame->x, frame->y, frame->w, frame->h, UI_CUT_TL | UI_CUT_BR, 10, UI_BODY, UI_EDGE, 244);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, frame->x + 3, frame->y + 3, frame->w - 6, frame->h - 6);
    ui_ellipse(c, cx - r, cy - r, 2 * r, 2 * r, UI_NONE, R(col), 70);
    ui_ellipse(c, cx - r + 6, cy - r + 6, 2 * r - 12, 2 * r - 12, UI_NONE, R(col), 40);
    ui_pop(c, 0, 0, &saved);
    ui_fill(c, frame->x + 12, frame->y + frame->h - 3, frame->w - 24, 2, R(col), 255);
    return 1;
}

/* an item obtained: a leaning dark plate, the white strip along its
 * top, a gold cap on its left end; white letters (the answer 0) */
static int pf_item_card(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int h = frame->h, lean = LEAN(h), x = frame->x - lean / 2, w = frame->w + 4;

    rx_slab(c, frame->y + 2, h, (x + lean + 2) * FP, (x + 2) * FP, (x + w + lean + 2) * FP, (x + w + 2) * FP, 0, h, 0, 0,
            0x000000u, 0x000000u, 90);
    rx_slab(c, frame->y, h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 0, h, 0, 0, RX_OUTLINE,
            RX_OUTLINE, 255);
    rx_slab(c, frame->y, h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 1, h - 1, INSET, INSET,
            0x383838u, 0x1A1A1Au, 255);
    rx_slab(c, frame->y, h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 1, 3, INSET, INSET, RX_WHITE,
            RX_WHITE, 255);
    rx_slab(c, frame->y, h, (x + lean) * FP, x * FP, (x + lean + 6) * FP, (x + 6) * FP, 1, h - 1, INSET, 0,
            0xFFD060u, RX_ACCENT, 255);
    p->light = 0;
    return 1;
}

static int pf_item_well(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    (void)frame;
    (void)c;
    return 1;                       /* the picture stands on the plate */
}

/* The DS's stage for the chosen Pokemon, remade with the theme's
 * means: the ground is a leaning wall of the type's colour down
 * the left edge behind a white rule, the DS's beam a leaning shaft
 * of light in it; the caption a white strip that passes the wall's
 * edge; the question in the message band, its answers in the band. */
/* The choice of the starter. */
#define ASK_H 30                       /* the question's band, on the key bar */
static int g_stage_foot, g_stage_edge, g_stage_type;    /* the stage's: its feet, its edge there, the Pokemon's type */
#define WALL_X(yy) (g_stage_edge + (g_stage_foot - (yy)) / 4)   /* the wall's edge at a row: half the theme's lean */

static void plasma_starter_stage(EidosUiCtx *c, UiStarterStage *s)
{
    const int h = c->canvas->h - ui_bar_h(c), bandy = h - ASK_H, foot = h - 94;
    u32 rgb = s->rgb;
    int cx, xf, pw = s->pic_w > 0 ? s->pic_w : 64, ph = s->pic_h > 0 ? s->pic_h : 64, k = 4;

    g_stage_type = s->type;
    g_stage_foot = foot;
    /* the leaning edge clear of the ball at its widest (its glow) */
    g_stage_edge = xf = ui_clamp(c->canvas->w / 2 - 132, 104, 190) - 28;
    cx = xf / 2;
    /* the wall: the colour at the feet, dark toward the top */
    while (k > 1 && (pw * k > xf - 16 || ph * k > h / 2)) {
        k--;
    }
    /* the wall stops at the band; a deep shade of the colour at the
     * top (not black: orange went brown), the colour itself at the feet */
    rx_slab(c, 0, h, 0, 0, WALL_X(0) * FP, WALL_X(h) * FP, 0, bandy, 0, 0, rx_mix(rgb, 0x000000u, 30, 100),
            rx_mix(rgb, 0xFFFFFFu, 8, 100), 255);
    /* the shaft of light, parallel to the edge, on the Pokemon */
    rx_slab(c, 0, h, (WALL_X(0) - xf + cx - xf / 5) * FP, (WALL_X(h) - xf + cx - xf / 5) * FP,
            (WALL_X(0) - xf + cx + xf / 5) * FP, (WALL_X(h) - xf + cx + xf / 5) * FP, 0, bandy, 0, 0, 0xFFFFFFu,
            0xFFFFFFu, 46);
    /* the white rule down the edge, a dark line outside it */
    rx_slab(c, 0, h, WALL_X(0) * FP, WALL_X(h) * FP, (WALL_X(0) + 4) * FP, (WALL_X(h) + 4) * FP, 0, bandy, 0, 0,
            RX_WHITE, RX_WHITE, 255);
    rx_slab(c, 0, h, (WALL_X(0) + 4) * FP, (WALL_X(h) + 4) * FP, (WALL_X(0) + 6) * FP, (WALL_X(h) + 6) * FP, 0, bandy,
            0, 0, RX_OUTLINE, RX_OUTLINE, 150);
    s->x = cx;
    s->foot = foot;
    s->scale = k;
}

static void plasma_starter_caption(EidosUiCtx *c, const char *line1, const char *line2, const char *name)
{
    /* the name in ink on a white strip under the feet; the strip
     * passes the wall's edge (the plates' strip); the type as its
     * word in its colour, where the DS writes a sentence */
    int y0 = g_stage_foot + 8, bh = 24, xa = WALL_X(y0) + 22, xb = xa - LEAN(bh);
    int ty = y0 + ui_text_y(bh, UI_FONT_LARGE), nw = ui_text_w(name, UI_FONT_LARGE);

    (void)line1;
    (void)line2;                /* (the DS's sentence: here the name, and the type's word) */
    rx_slab(c, y0 + 2, bh, 0, 0, (xa + 2) * FP, (xb + 2) * FP, 0, bh, 0, 0, RX_OUTLINE, RX_OUTLINE, 140);
    rx_slab(c, y0, bh, 0, 0, xa * FP, xb * FP, 0, bh, 0, 0, RX_WHITE, RX_WHITE, 255);
    ui_text(c, 12, ty, name, R(0x181818u), -1, UI_FONT_LARGE, 1);
    if (g_stage_type != UI_TYPE_UNKNOWN) {
        /* at the strip's right end: the name and the type hold its two ends */
        int tw = ui_text_w(ui_type_name(g_stage_type), UI_FONT_SMALL);

        if (12 + nw + 10 + tw + 10 < xb) {
            rx_type_word(c, xb - 10 - tw, y0 + ui_text_y(bh, UI_FONT_SMALL), g_stage_type, 1);
        }
    }
}

static int plasma_starter_ask(EidosUiCtx *c, const char *q, int over_case)
{
    const int w = c->canvas->w, bandy = c->canvas->h - ui_bar_h(c) - ASK_H;

    if (over_case) {
        return 0;               /* the band as it is */
    }
    /* the question in the message band, clear of the wall */
    {
        u32 tf, te, ti, ts;

        rx_textbox(c, UI_TEXTBOX_SYSTEM | 16, 0, bandy, w, ASK_H, &tf, &te, &ti, &ts);
    }
    ui_text(c, WALL_X(bandy) + 28, bandy + ui_text_y(ASK_H, UI_FONT_LARGE), q, R(0xF8F8F8u),
            (s32)R(0x101010u), UI_FONT_LARGE, 1);
    return 1;
}

static void plasma_starter_answer_rect(EidosUiCtx *c, int n, EidosUiRect *r)
{
    /* the answers inside the band at its right end, side by side */
    const int bandy = c->canvas->h - ui_bar_h(c) - ASK_H, bw = 66, bh = 18;

    *r = ui_rect(c->canvas->w - 18 - 2 * bw - 8 + n * (bw + 8), bandy + (ASK_H - bh) / 2 + 1, bw, bh);
}

static void plasma_starter_answer(EidosUiCtx *c, const EidosUiRect *r, const char *label, int lit)
{
    /* a leaning chip: white with ink letters when chosen, else dark
     * glass under a white rule */
    int hot = lit, h2 = r->h, lean = LEAN(h2) / 2;
    int xl0 = (r->x + lean) * FP, xl1 = (r->x - lean) * FP;
    int xr0 = (r->x + r->w + lean) * FP, xr1 = (r->x + r->w - lean) * FP;
    int tx = r->x + (r->w - ui_text_w(label, UI_FONT_LARGE)) / 2;

    if (hot) {
        rx_slab(c, r->y, h2, xl0, xl1, xr0, xr1, 0, h2, 0, 0, RX_WHITE, RX_WHITE, 255);
        ui_text(c, tx, r->y + ui_text_y(h2, UI_FONT_LARGE), label, R(0x181818u), -1, UI_FONT_LARGE, 1);
    } else {
        rx_slab(c, r->y, h2, xl0, xl1, xr0, xr1, 0, h2, 0, 0, 0x000000u, 0x000000u, 150);
        rx_slab(c, r->y, h2, xl0, xl1, xr0, xr1, 0, 2, 0, 0, RX_WHITE, RX_WHITE, 200);
        ui_text(c, tx, r->y + ui_text_y(h2, UI_FONT_LARGE), label, R(0xF8F8F8u), (s32)R(0x101010u), UI_FONT_LARGE,
                1);
    }
}
#undef WALL_X

/* the chosen Pokemon's box: a dark plate under the white strip with
 * its right edge leaning (the battle plates' shape), a white rule
 * over the name; white letters (answer 0) */
static int pf_starter_pic(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int x = frame->x, y = frame->y - 40, fw = frame->w, fh = frame->h, lean = 10;

    frame->y = y;                   /* on the message band, not under it */
    rx_slab(c, y, fh, x * FP, x * FP, (x + fw + lean) * FP, (x + fw - lean) * FP, 0, fh, 0, 0, RX_OUTLINE, RX_OUTLINE,
            255);
    rx_slab(c, y, fh, x * FP, x * FP, (x + fw + lean) * FP, (x + fw - lean) * FP, 1, fh - 1, FP, INSET, 0x383838u,
            0x1A1A1Au, 255);
    rx_slab(c, y, fh, x * FP, x * FP, (x + fw + lean) * FP, (x + fw - lean) * FP, 1, 3, FP, INSET, RX_WHITE, RX_WHITE,
            255);
    ui_fill(c, x + 6, y + fh - 28, fw - 16, 1, R(RX_WHITE), 120);
    p->light = 0;
    return 1;
}

/* a caught Pokemon: the theme's leaning field in the DS screen's
 * teal across a dark ground, between two white rules, the Pokemon
 * on it (its light is the field, not a disc) */
static int pf_catch_ground(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c);
    int cx = frame->x + frame->w / 2, fw = frame->w * 2, lean2 = LEAN(h) / 2, x0 = cx - fw / 2, x1 = cx + fw / 2;

    ui_fill(c, 0, 0, w, h, R(0x101418u), 255);
    rx_slab(c, 0, h, (x0 + lean2) * FP, (x0 - lean2) * FP, (x1 + lean2) * FP, (x1 - lean2) * FP, 0, h, 0, 0, 0x18B8A0u,
            0x0C5860u, 255);
    rx_slab(c, 0, h, (x0 + lean2) * FP, (x0 - lean2) * FP, (x0 + lean2 + 3) * FP, (x0 - lean2 + 3) * FP, 0, h, 0, 0,
            RX_WHITE, RX_WHITE, 255);
    rx_slab(c, 0, h, (x1 + lean2 - 3) * FP, (x1 - lean2 - 3) * FP, (x1 + lean2) * FP, (x1 - lean2) * FP, 0, h, 0, 0,
            RX_WHITE, RX_WHITE, 255);
    rx_slab(c, 0, h, (x1 + lean2 + 4) * FP, (x1 - lean2 + 4) * FP, (x1 + lean2 + 5) * FP, (x1 - lean2 + 5) * FP, 0, h, 0,
            0, RX_WHITE, RX_WHITE, 110);
    ui_ellipse(c, cx - frame->w * 34 / 100, frame->y + frame->h - 12, frame->w * 68 / 100, 12, R(0x000000u), UI_NONE, 70);
    return 1;
}

/* a target: leaning ticks at its four corners (the theme's lean, one
 * across for two down), white with a gold foot pair when chosen,
 * faint and short on the others */
static int pf_target_mark(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int sel = p->lit, h2 = frame->h, x = frame->x, y = frame->y, fw = frame->w;
    int n = sel ? 24 : 10, t = sel ? 4 : 1, i;

    for (i = 0; i < 4; i++) {
        int bx = (i & 1) ? x + fw + 3 - t : x - 3, by = (i & 2) ? y + h2 - n : y;

        if (sel) {
            rx_slab(c, by - 1, n + 2, (bx + n / 2) * FP, (bx - 1) * FP, (bx + n / 2 + t + 2) * FP, (bx + t + 1) * FP, 0,
                    n + 2, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        }
        rx_slab(c, by, n, (bx + n / 2) * FP, bx * FP, (bx + n / 2 + t) * FP, (bx + t) * FP, 0, n, 0, 0,
                sel && (i & 2) ? RX_ACCENT : RX_WHITE, sel && (i & 2) ? RX_ACCENT : RX_WHITE, sel ? 255 : 130);
    }
    return 1;
}

/* the level-up box: the band's dark glass under a white rule, as
 * the plate it stands on; white letters (the answer 0) */
static int pf_levelup(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int yy;

    for (yy = 0; yy < frame->h; yy++) {
        ui_fill(c, frame->x, frame->y + yy, frame->w, 1, R(rx_mix(0x343434u, 0x1A1A1Au, yy, frame->h - 1)), 235);
    }
    ui_fill(c, frame->x, frame->y, frame->w, 1, R(RX_PLATE_OL), 255);
    ui_fill(c, frame->x, frame->y + 1, frame->w, 2, R(RX_WHITE), 255);
    p->light = 0;
    return 1;
}

/* the trade's two Pokemon: a leaning dark plate under the white
 * strip, a gold slash between the two */
static int pf_trade_head(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int h2 = frame->h, lean = LEAN(h2) / 2, x = frame->x, fw = frame->w;

    rx_slab(c, frame->y, h2, (x + lean) * FP, (x - lean) * FP, (x + fw + lean) * FP, (x + fw - lean) * FP, 0, h2, 0, 0,
            RX_OUTLINE, RX_OUTLINE, 255);
    rx_slab(c, frame->y, h2, (x + lean) * FP, (x - lean) * FP, (x + fw + lean) * FP, (x + fw - lean) * FP, 1, h2 - 1,
            INSET, INSET, 0x383838u, 0x1A1A1Au, 255);
    rx_slab(c, frame->y, h2, (x + lean) * FP, (x - lean) * FP, (x + fw + lean) * FP, (x + fw - lean) * FP, 1, 3, INSET,
            INSET, RX_WHITE, RX_WHITE, 255);
    return 1;
}

/* the trainer at the window's right: a leaning field in the theme's
 * blue between two white rules, a shadow under the feet */
static int pf_save_pic(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int t = LEAN(frame->h) / 2, x = frame->x, y = frame->y, fw = frame->w, fh = frame->h;

    rx_slab(c, y, fh, (x + 2 * t) * FP, x * FP, (x + fw) * FP, (x + fw) * FP, 0, fh, 0, 0, RX_PLASMA_BLUE, 0x1060A0u,
            120);
    rx_slab(c, y, fh, (x + 2 * t) * FP, x * FP, (x + 2 * t + 2) * FP, (x + 2) * FP, 0, fh, 0, 0, RX_WHITE, RX_WHITE,
            255);
    rx_slab(c, y, fh, (x + 2 * t + 5) * FP, (x + 5) * FP, (x + 2 * t + 6) * FP, (x + 6) * FP, 0, fh, 0, 0, RX_WHITE,
            RX_WHITE, 110);
    ui_ellipse(c, x + fw / 2 - 26, y + fh - 14, 56, 10, R(0x000000u), UI_NONE, 90);
    return 1;
}

/* the picked row holds its choices: a dark leaning plate, the
 * screen's pink on its end */
static int pf_bag_menu_row(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int lean = LEAN(frame->h), x = frame->x + 6, w = frame->w - lean;

    rx_slab(c, frame->y, frame->h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 0, frame->h, 0, 0,
            RX_OUTLINE, RX_OUTLINE, 255);
    rx_slab(c, frame->y, frame->h, (x + lean) * FP, x * FP, (x + w + lean) * FP, (x + w) * FP, 1, frame->h - 1, INSET,
            INSET, 0x2A2A30u, 0x16161Au, 255);
    rx_slab(c, frame->y, frame->h, (x + lean) * FP, x * FP, (x + lean + 8) * FP, (x + 8) * FP, 1, frame->h - 1, INSET, 0,
            0xFF8AB0u, 0xF04878u, 255);
    frame->x += lean / 2 + 4;
    frame->w -= lean + 8;
    return 1;
}

/* the lid shows the counts (frame: seen, own, the share owned) */
static int pf_dex_head(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    (void)frame;
    (void)c;
    return 1;                       /* the header stands on the glass */
}

/* no box: the Pokemon on the glass, a white rule under its head */
static int pf_dex_panel(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x + 6, frame->y + 53, frame->w - 12, 1, R(RX_OUTLINE), 255);
    ui_fill(c, frame->x + 6, frame->y + 54, frame->w - 12, 2, R(RX_WHITE), 255);
    return 1;
}

/* a part of the entry: darker glass, a leaning cap in the hue on
 * its head, a light line along its top */
static int pf_dex_sect(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int x = frame->x, y = frame->y, w = frame->w, h = frame->h;

    ui_fill(c, x, y, w, h, R(0x08040Cu), 150);
    ui_fill(c, x, y, w, 1, R(0xFFFFFFu), 46);
    ui_fill(c, x, y + 13, w, 1, R(0xF04860u), 110);
    rx_slab(c, y + 2, 10, (x + 9) * FP, (x + 4) * FP, (x + 14) * FP, (x + 9) * FP, 0, 10, 0, 0, 0xFF7890u, 0xF04860u,
            255);
    return 1;
}

/* a row: a leaning chip, the chosen one white with the screen's red
 * on its end; its contents stand past the cap and move with it */
static int pf_dex_row(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int sel = strcmp(app, "dex-row-sel") == 0, hot = strcmp(app, "dex-row-hot") == 0;
    int lean = LEAN(frame->h);

    chip(c, frame->x + (sel ? 4 : 0), frame->y, frame->w - lean - 6, frame->h, sel ? 0xF04860u : 0x8A8A8Au, sel || hot,
         255);
    frame->x += lean / 2 + 8 + (sel ? 4 : 0);
    return 1;
}

/* no box: the Pokemon stands on the ground's light field, a white
 * rule under its name */
static int pf_pc_detail(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x + 6, frame->y + 23, frame->w - 12, 1, R(RX_OUTLINE), 255);
    ui_fill(c, frame->x + 6, frame->y + 24, frame->w - 12, 2, R(RX_WHITE), 255);
    return 1;
}

/* a cell: a flat pane of light, no frame; under the pointer the
 * white surface */
static int pf_pc_cell(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int hot = p->lit, ph = frame->h;

    if (hot) {
        ui_fill(c, frame->x, frame->y, frame->w, ph, R(RX_OUTLINE), 255);
        rx_slab(c, frame->y, ph, (frame->x + 1) * FP, (frame->x + 1) * FP, (frame->x + frame->w - 1) * FP,
                (frame->x + frame->w - 1) * FP, 1, ph - 1, 0, 0, RX_WHITE, RX_WHITE_LO, 255);
    } else {
        ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, ph - 2, R(0xFFFFFFu), 20);
    }
    return 1;
}

/* the box: a darker field with the white rule at its head */
static int pf_pc_box(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x000000u), 110);
    ui_fill(c, frame->x, frame->y, frame->w, 1, R(RX_OUTLINE), 255);
    ui_fill(c, frame->x, frame->y + 1, frame->w, 2, R(RX_WHITE), 255);
    return 1;
}

/* the Pokemon stands on the ground's light field, in no box */
static int pf_summary_card(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    (void)frame;
    (void)c;
    return 1;
}

/* the device (frame->x: how far open) */
static void plasma_dex_device(EidosUiCtx *c, int open)
{
    plasma_dex(c, open);
    rx_accent(app_hue("dex"));
}

static int pf_pc(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c);

    (void)frame;
    plasma_ground(c, w, h, 58, app_hue(app));
    rx_accent(app_hue(app));
    return 1;
}

/* the title menu's flag: one of the menu's own plates, hanging from
 * the screen's top (its top is off the screen); blue when under
 * the pointer, as the chosen plate's rule */
static int pf_style_flag(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int hot = p->lit, fh = frame->h, lean = LEAN(fh + 4);

    chip(c, frame->x - lean, frame->y - 4, frame->w, fh + 4, hot ? RX_PLASMA_BLUE : 0x8A8A8Au, 0, 255);
    frame->x = frame->x - lean + 13;
    p->lean = lean * fh / (fh + 4);
    return 1;
}

/* a sheet hanging from the top bar: the bar's own glass, from the
 * bar's foot rule down to a foot rule of its own; thin white rules
 * down its sides */
static int pf_sheet(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int x = frame->x, y = frame->y, fw = frame->w, fh = frame->h, yy;

    for (yy = 0; yy < fh - 2; yy++) {
        ui_fill(c, x, y + yy, fw, 1, R(rx_mix(0x303030u, 0x1A1A1Au, yy, fh - 3)), 235);
    }
    ui_fill(c, x, y, 1, fh - 2, R(0xFFFFFFu), 130);
    ui_fill(c, x + fw - 1, y, 1, fh - 2, R(0xFFFFFFu), 130);
    ui_fill(c, x, y + fh - 2, fw, 2, R(RX_WHITE), 255);
    ui_fill(c, x, y + fh, fw, 1, R(RX_PLATE_OL), 255);
    return 1;
}

/* the battle Bag's pockets: one row of leaning plates */
/* A plate of that row ( / / : its top to the right, a fifth of its
 * height), drawn so that its right side is the next one's left:
 * white when chosen (answer 1: dark letters), else dark under a
 * white hairline.  Answers its lean in w. */
static int pf_bag_plate(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int sel = p->lit, ph = frame->h, lean = ph / 5;
    int xl0 = (frame->x + lean) * FP, xl1 = frame->x * FP, xr0 = xl0 + frame->w * FP, xr1 = xl1 + frame->w * FP;

    rx_slab(c, frame->y, ph, xl0, xl1, xr0, xr1, 0, ph, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
    if (sel) {
        rx_slab(c, frame->y, ph, xl0, xl1, xr0, xr1, 0, ph, INSET, INSET, 0xFCFCFEu, 0xDCDCE4u, 255);
    } else {
        rx_slab(c, frame->y, ph, xl0, xl1, xr0, xr1, 0, ph, INSET, INSET, 0x323236u, 0x1A1A1Cu, 255);
        rx_slab(c, frame->y, ph, xl0, xl1, xr0, xr1, 0, 2, INSET, INSET, RX_WHITE, RX_WHITE, 220);
    }
    p->lean = lean;
    p->light = sel;
    return 1;
}

/* The C-Gear's sheet: the top bar itself, carried on downward from
 * the C-GEAR button.  The bar's own paint at the bar's own alpha,
 * from the shade the bar ends on back to the one it starts with; no
 * line under the C-GEAR button (the bar leaves its rule out between
 * the button's two leaning rules, cut along them; the rule stays
 * under the Item button); the bar's foot rule at the sheet's foot.
 * Its left side is the button's left rule carried on, its right side
 * the clock notch's left edge carried on (both down to the right,
 * one across for two down).  Plain rows, a hairline between them, a
 * small square in the channel's colour; the row under the pointer
 * is the white chip. */
/* The C-Gear's rows: a leaning sheet hung from the button.  The first rows
 * have two lines (a name and its state: engine/ui/field/ CG_STATE); the
 * others one, and are shorter so the sheet does not reach far over the
 * world. */
#define CG_TWO  4
#define CG_NECK 3
static int g_cg_l, g_cg_r, g_cg_y;      /* the two sides at the sheet's top, in 1/256 of a pixel; the top */
#define CG_L(dd) (g_cg_l + (dd) * FP / 2)
#define CG_R(dd) (g_cg_r + (dd) * FP / 2)

static int cg_row_h(int row)
{
    return row < CG_TWO ? 22 : 15;
}

static int cg_top(int row)              /* a row's top, from the sheet's */
{
    return CG_NECK + (row < CG_TWO ? row : CG_TWO) * 22 + (row > CG_TWO ? row - CG_TWO : 0) * 15;
}

static int plasma_cgear_sheet(EidosUiCtx *c, int x, int y, int button_w, int rows)
{
    int hh = cg_top(rows) + 2, yy;
    int a = rx_bar_alpha > 0 ? rx_bar_alpha : 205;
    /* the C-GEAR button's two rules at the bar's foot, as "bar-button" drew them: the noted
     * button whose left rule is nearest the place the screen gives */
    int sep_l = x, sep_r = x + button_w, best = 1 << 20, i;
    int k = LEAN(y + 3) / 2 + 1;     /* the notch's lean (rx_clock_tab) */

    for (i = 0; i < 8; i++) {
        int far = g_bb_l[i] > x ? g_bb_l[i] - x : x - g_bb_l[i];

        if (g_bb_r[i] > g_bb_l[i] && far < best) {
            best = far;
            sep_l = g_bb_l[i];
            sep_r = g_bb_r[i];
        }
    }

    g_cg_y = y;
    g_cg_l = sep_l * FP;
    /* the notch's left edge reaches rx_clock_x0 + k three rows under the bar's foot */
    g_cg_r = rx_clock_x1 > rx_clock_x0 ? (rx_clock_x0 + k) * FP - 3 * FP / 2 : g_cg_l + 95 * FP;
    if (g_cg_r < g_cg_l + 84 * FP) {
        g_cg_r = g_cg_l + 84 * FP;
    }
    rx_bar_gap_x0 = g_cg_l + FP;
    rx_bar_gap_x1 = sep_r * FP;
    rx_bar_gap_ttl = 2;
    for (yy = 0; yy < hh; yy++) {
        rx_span(c, g_cg_y + yy, CG_L(yy), CG_R(yy), rx_mix(0x303030u, 0x1A1A1Au, yy, hh - 1), a);
        ui_fill(c, CG_L(yy) / FP, g_cg_y + yy, 1, 1, R(0xFFFFFFu), 110);
        ui_fill(c, (CG_R(yy) - 1) / FP, g_cg_y + yy, 1, 1, R(0xFFFFFFu), 110);
    }
    rx_span(c, g_cg_y + hh, CG_L(hh), CG_R(hh), RX_WHITE, 255);
    rx_span(c, g_cg_y + hh + 1, CG_L(hh + 1), CG_R(hh + 1), RX_WHITE, 255);
    rx_span(c, g_cg_y + hh + 2, CG_L(hh + 2), CG_R(hh + 2), RX_PLATE_OL, 255);
    return 1;                   /* the button stays the bar's glass: the sheet is the same piece */
}

static void plasma_cgear_row_rect(EidosUiCtx *c, int row, EidosUiRect *r)
{
    const int rh = cg_row_h(row), d = cg_top(row);

    (void)c;
    *r = ui_rect(CG_L(d) / FP + 2, g_cg_y + d, (CG_R(d + rh) - CG_L(d)) / FP - 4, rh);
}

static int plasma_cgear_row(EidosUiCtx *c, int row, int hover, u32 colour, int state, UiPart *out)
{
    const int rh = cg_row_h(row), d = cg_top(row);
    int tx = CG_L(d + rh / 2) / FP + 16;

    if (hover) {
        rx_slab(c, g_cg_y + d + 1, rh - 2, CG_L(d + 1) + 3 * FP, CG_L(d + rh - 1) + 3 * FP, CG_R(d + 1) - 3 * FP,
                CG_R(d + rh - 1) - 3 * FP, 0, rh - 2, 0, 0, RX_WHITE, RX_WHITE_LO, 255);
    } else if (row > 0) {
        ui_fill(c, CG_L(d) / FP + 6, g_cg_y + d, (CG_R(d) - CG_L(d)) / FP - 12, 1, R(0xFFFFFFu), 46);
    }
    if (colour != 0) {             /* a tile with a mark (a channel, the power) */
        ui_fill(c, tx - 9, g_cg_y + d + rh / 2 - 2, 4, 4, R(colour), state == 0 ? 120 : state == 2 ? 255 : 210);
    }
    out->r = ui_rect(tx, g_cg_y + d + 2, 0, 0);
    out->light = hover;         /* dark letters on the white chip */
    return 1;                   /* the mark is drawn here */
}
#undef CG_L
#undef CG_R

/* the colour inside a tile's left edge, along its leaning cut (in: accent) */
static int pf_tile_strip(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    rx_edge_strip(c, frame->x, frame->y, frame->h, 8, 3, 4, p->accent, 255);
    return 1;
}

/* a tile of a sheet: a leaning chip of glass (the X menu's), the
 * white surface under the pointer */
static int pf_sheet_tile(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int hot = p->lit, h2 = frame->h, lean = LEAN(h2) / 2;
    int xl0 = (frame->x + lean) * FP, xl1 = (frame->x - lean) * FP;
    int xr0 = (frame->x + frame->w + lean) * FP, xr1 = (frame->x + frame->w - lean) * FP;

    rx_slab(c, frame->y, h2, xl0, xl1, xr0, xr1, 0, h2, 0, 0, 0x000000u, 0x000000u, 140);
    rx_slab(c, frame->y, h2, xl0, xl1, xr0, xr1, 1, h2 - 1, INSET, INSET, 0xFFFFFFu, 0xFFFFFFu, hot ? 70 : 30);
    rx_slab(c, frame->y, h2, xl0, xl1, xr0, xr1, 1, 2, INSET, INSET, 0xFFFFFFu, 0xFFFFFFu, hot ? 255 : 90);
    return 1;
}

/* a button of the top bar: a segment of the bar between two leaning
 * rules parallel to the clock's edge on its side ( \ \ at the
 * clock's left, / / at its right); neighbours share a rule.  Lit
 * (under the pointer or held open): lighter glass,
 * the bar's foot rule thicker under it. */
static int pf_bar_button(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w;
    int hot = p->lit, bh = frame->h, t = LEAN(bh) / 2;
    int left = frame->x + frame->w / 2 < w / 2, d = left ? t : -t;
    int xa = frame->x - 2, xb = frame->x + frame->w + 2, ra = 1, rb = 1;

    /* beside the clock, the clock's own edge is the segment's end */
    if (left && rx_clock_x1 > rx_clock_x0 && xb >= rx_clock_x0 - 10) {
        xb = rx_clock_x0;
        rb = 0;
    }
    if (!left && rx_clock_x1 > rx_clock_x0 && xa <= rx_clock_x1 + 10) {
        xa = rx_clock_x1;
        ra = 0;
    }
    g_bb_l[g_bb_at & 7] = xa + d;
    g_bb_r[g_bb_at & 7] = xb + d;
    g_bb_at++;
    if (hot) {
        rx_slab(c, frame->y, bh, (xa - d) * FP, (xa + d) * FP, (xb - d) * FP, (xb + d) * FP, 0, bh - 2, 0, 0, 0xFFFFFFu,
                0xFFFFFFu, 56);
        rx_slab(c, frame->y, bh, (xa - d) * FP, (xa + d) * FP, (xb - d) * FP, (xb + d) * FP, bh - 4, bh - 2, 0, 0,
                RX_WHITE, RX_WHITE, 255);
    }
    if (ra) {
        rx_slab(c, frame->y, bh, (xa - d) * FP, (xa + d) * FP, (xa - d + 1) * FP, (xa + d + 1) * FP, 2, bh - 2, 0, 0,
                0xFFFFFFu, 0xFFFFFFu, hot ? 255 : 130);
    }
    if (rb) {
        rx_slab(c, frame->y, bh, (xb - d) * FP, (xb + d) * FP, (xb - d + 1) * FP, (xb + d + 1) * FP, 2, bh - 2, 0, 0,
                0xFFFFFFu, 0xFFFFFFu, hot ? 255 : 130);
    }
    return 1;
}

static int pf_summary(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c);

    plasma_ground(c, w, h, 46, app_hue(app));
    rx_accent(app_hue(app));
    frame->x = -4;
    frame->y = -1;
    frame->w = w + 8;
    frame->h = h + 1;
    return 1;
}

/* The pieces by name and what draws each, as app_frame (theme.h); no function: the plain piece is right. */
static const UiAppFrameRow k_frame[] = {
    { "press-start",  0, pf_press_start, NULL },
    { "card-row",     0, NULL, NULL },
    { "card-case",    0, NULL, NULL },
    { "item-card",    0, pf_item_card, NULL },
    { "item-well",    0, pf_item_well, NULL },
    { "starter-pic",  0, pf_starter_pic, NULL },
    { "catch-ground", 0, pf_catch_ground, NULL },
    { "target-mark",  0, pf_target_mark, NULL },
    { "levelup",      0, pf_levelup, NULL },
    { "trade-head",   0, pf_trade_head, NULL },
    { "save-pic",     0, pf_save_pic, NULL },
    { "bag-menu-row", 0, pf_bag_menu_row, NULL },
    { "dex-head",     0, pf_dex_head, NULL },
    { "dex-panel",    0, pf_dex_panel, NULL },
    { "pc-detail",    0, pf_pc_detail, NULL },
    { "pc-cell",      0, pf_pc_cell, NULL },
    { "pc-box",       0, pf_pc_box, NULL },
    { "summary-card", 0, pf_summary_card, NULL },
    { "pc",           0, NULL, pf_pc },
    { "style-flag",   0, pf_style_flag, NULL },
    { "sheet",        0, pf_sheet, NULL },
    { "bag-plate",    0, pf_bag_plate, NULL },
    { "tile-strip",   0, pf_tile_strip, NULL },
    { "sheet-tile",   0, pf_sheet_tile, NULL },
    { "bar-button",   0, pf_bar_button, NULL },
    { "summary",      0, NULL, pf_summary },
    { "dex-sect-",    1, pf_dex_sect, NULL },
    { "dex-row",      1, NULL, pf_dex_row },
};

static int plasma_app_frame(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int drawn;

    if (ui_app_frame_rows(k_frame, sizeof(k_frame) / sizeof(k_frame[0]), c, app, p, &drawn)) {
        return drawn;
    }
    if (ui_card_stage(app) >= 0) {
        return pf_card(c, app, p);
    }
    /* a windowed screen: a glass card over the world, nothing behind it */
    rx_accent(app_hue(app));
    ui_panel(c, frame->x, frame->y, frame->w, frame->h, UI_CUT_TL | UI_CUT_BR, 10, UI_BODY, UI_EDGE, 244);
    return 1;
}
/* [/app] */

/* ---------------------------------------------------------------- */
/* The Tag Log                                                       */
/* ---------------------------------------------------------------- */

/*
 * The Tag Log in Plasma's make.  One plate of dark glass from under the
 * field's bar to the key hints: its left edge leans as every edge of the
 * style does (one pixel across for two down, "/"), a white stripe along it,
 * and it runs to the right edge of the screen.  The passers-by are the
 * band's chips on it, each a step along the lean from the one above, its
 * cap and a leaning box the passer-by's own colour with their small picture;
 * the chosen one is the white surface.  The game's message is along the
 * plate's foot, the player's own greeting and counts at its right.
 *
 * The profile is a second sheet of the same lean, brought in from the right
 * over the plate when a passer-by is chosen (m->slide) and taken out again:
 * the name, the facts, the whole picture, the sentence, the counts and the
 * map, each line starting on the sheet's lean.
 */
#define TL_HUE 0x30A040u

/* A leaning line of text: where it starts when its foot is at row `foot` of an edge that is at xb at row y1. */
static int tl_lean_x(int xb, int y1, int foot)
{
    return xb + (y1 - foot) / 2;
}

static void plasma_taglog(EidosUiCtx *c, UiTagLog *m)
{
    const int rh = 31, rw = 200;
    int W = c->canvas->w, y0 = 20, y1 = c->canvas->h - ui_bar_h(c), h = y1 - y0;
    int xb = c->safe_l + (W >= 600 ? 16 : 4), wide = W - c->safe_l - c->safe_r >= 600;
    int i, n, x, y, yy;
    /* a screen with no room for the profile's sheet beside the chips: the sheet covers the whole plate */
    int over = xb + 10 + rw + LEAN(rh - 2) + 6 > W - 392;
    char head[100];

    m->sheet_style = 1;
    m->shown = (h - 30 - 28) / rh;
    m->shown = m->shown < 1 ? 1 : m->shown > UI_TAGLOG_ROWS ? UI_TAGLOG_ROWS : m->shown;
    n = m->nrows < m->shown ? m->nrows : m->shown;
    rx_accent(TL_HUE);

    /* the plate: dark glass with the dot mesh, a white stripe on its leaning edge and two thin ones of the
     * screen's hue before it (the ground's), white rules along its top and foot */
    rx_slab(c, y0, h, (xb + LEAN(h)) * FP, xb * FP, W * FP, W * FP, 0, h, 0, 0, 0x303030u, 0x181818u, 236);
    for (yy = y0 + 6; yy < y1 - 2; yy += 5) {
        for (x = tl_lean_x(xb, y1, yy) + 8 + (yy % 2); x < W - 3; x += 5) {
            ui_fill(c, x, yy, 2, 2, R(0x3A3A3Au), 110);
        }
    }
    rx_slab(c, y0, h, (xb + LEAN(h)) * FP, xb * FP, (xb + LEAN(h) + 3) * FP, (xb + 3) * FP, 0, h, 0, 0, RX_WHITE, RX_WHITE, 255);
    rx_slab(c, y0, h, (xb - 8 + LEAN(h)) * FP, (xb - 8) * FP, (xb - 5 + LEAN(h)) * FP, (xb - 5) * FP, 0, h, 0, 0, TL_HUE,
            TL_HUE, 170);
    rx_slab(c, y0, h, (xb - 14 + LEAN(h)) * FP, (xb - 14) * FP, (xb - 13 + LEAN(h)) * FP, (xb - 13) * FP, 0, h, 0, 0, TL_HUE,
            TL_HUE, 120);
    ui_fill(c, xb + LEAN(h), y0, W - xb - LEAN(h), 1, R(RX_PLATE_OL), 255);
    ui_fill(c, xb + LEAN(h), y0 + 1, W - xb - LEAN(h), 2, R(RX_WHITE), 255);

    /* the head, on the lean */
    x = tl_lean_x(xb, y1, y0 + 22) + 12;
    x = ui_text(c, x, y0 + 7, m->title, R(RX_WHITE), (s32)R(0x000000u), UI_FONT_LARGE, 1);
    snprintf(head, sizeof head, "%s   %s", m->people, m->total);
    ui_text(c, x + 12, y0 + 10, head, R(RX_ACCENT), (s32)R(0x000000u), UI_FONT_SMALL, 1);

    /* the passers-by: chips on the plate's lean */
    for (i = 0; i < n; i++) {
        UiTagLogRow *r = &m->row[i];
        int sel = i == m->sel, hot = i == m->hover && !sel, k, lean = LEAN(rh - 2), cx;
        u32 ink = sel ? R(RX_INK) : R(RX_TEXT);
        s32 sh = sel ? -1 : (s32)R(0x000000u);
        EidosUiRect saved;

        y = y0 + 28 + i * rh;
        x = tl_lean_x(xb, y1, y + rh - 2) + 10;        /* the chip's bottom left corner */
        r->box.x = x;
        r->box.y = y;
        r->box.w = rw + lean;
        r->box.h = rh - 2;
        chip(c, x, y, rw, rh - 2, r->colour, sel, 255);
        if (hot) {
            rx_slab(c, y, rh - 2, (x + lean) * FP, x * FP, (x + rw + lean) * FP, (x + rw) * FP, 1, rh - 3, INSET, INSET,
                    0xFFFFFFu, 0xFFFFFFu, 40);
        }
        /* a leaning box of their colour with their picture, after the cap */
        cx = x + 12;
        rx_slab(c, y, rh - 2, (cx + lean) * FP, cx * FP, (cx + 28 + lean) * FP, (cx + 28) * FP, 2, rh - 4, 0, 0, r->colour,
                rx_mix(r->colour, 0x000000u, 25, 100), 255);
        if (r->icon != NULL) {
            ui_push(c, 0, 0, &saved);
            ui_clip(c, cx, y + 2, 28 + lean, rh - 6);
            ui_image(c, cx + lean / 2 + (28 - r->icon->w) / 2, y + rh - 4 - r->icon->h, r->icon, 1);
            ui_pop(c, 0, 0, &saved);
        }
        ui_text(c, cx + 34 + (rh - 17) / 2, y + 1, r->name, ink, sh, UI_FONT_LARGE, 1);
        ui_text(c, cx + 34 + 2, y + rh - 17, r->greeting, sel ? R(0x50545Cu) : R(RX_MUTED), sh, UI_FONT_LARGE, 1);
        for (k = 0; k < 5; k++) {
            ui_fill(c, x + rw + lean - 16 - 5 * 6 + k * 6, y + 6, 4, 4,
                    k >= 5 - r->rank ? (sel ? R(RX_INK) : R(RX_ACCENT)) : (sel ? R(0xB8B8C0u) : R(0x4A4A4Au)), 255);
        }
    }
    /* more rows above or under the ones shown: a small mark at the list's right */
    if (n > 0 && m->first > 0) {
        x = m->row[0].box.x + m->row[0].box.w + 4;
        rx_slab(c, m->row[0].box.y + 2, 5, (x + 4) * FP, x * FP, (x + 5) * FP, (x + 9) * FP, 0, 5, 0, 0, RX_ACCENT, RX_ACCENT,
                255);
    }
    if (n > 0 && m->first + n < m->count) {
        x = m->row[n - 1].box.x + m->row[n - 1].box.w - 10;
        rx_slab(c, m->row[n - 1].box.y + m->row[n - 1].box.h - 7, 5, x * FP, (x + 4) * FP, (x + 9) * FP, (x + 5) * FP, 0, 5, 0,
                0, RX_ACCENT, RX_ACCENT, 255);
    }
    /* the game's message along the plate's foot (on the sheet's own foot while the sheet covers the plate) */
    if (!over || m->slide == 0 || !m->has_profile) {
        ui_taglog_news(c, tl_lean_x(xb, y1, y1 - 3) + 12, y1 - 25, 230, m->news, R(RX_WHITE), (s32)R(0x000000u));
    }

    /* the player's own greeting and counts at the plate's right, while no sheet covers them */
    if (wide && m->slide < 256 && m->own_greeting[0] != '\0') {
        int ox = W - c->safe_r - 196, oy = y0 + 44;

        ui_text(c, ox + 12, oy, m->own_title, R(RX_ACCENT), (s32)R(0x000000u), UI_FONT_SMALL, 1);
        ui_text(c, ox + 6, oy + 12, m->own_greeting, R(RX_WHITE), (s32)R(0x000000u), UI_FONT_LARGE, 1);
        for (i = 0; i < 2; i++) {
            ui_text(c, ox - 6 - i * 6, oy + 38 + i * 12, m->count_label[i], R(RX_MUTED), (s32)R(0x000000u), UI_FONT_SMALL, 1);
            ui_text(c, W - c->safe_r - 14 - ui_text_w(m->own_value[i], UI_FONT_SMALL), oy + 38 + i * 12, m->own_value[i],
                    R(RX_WHITE), (s32)R(0x000000u), UI_FONT_SMALL, 1);
        }
    }

    /* the profile's sheet, dragged in from the right */
    if (m->slide > 0 && m->has_profile) {
        /* its left edge at its foot when it is in: beside the chips where the screen has the room, else over them */
        int in_x = xb + 10 + rw + LEAN(rh - 2) + 6, e = m->slide, sx, sy, fx, right, lw, nl;
        EidosUiRect saved;

        /* over the whole plate (the plate's white stripe stays), so no row is cut by the sheet's edge, and the
         * game's message is on the sheet's foot */
        if (over) {
            in_x = xb + 7;
        }
        e = e * e * (768 - 2 * e) / (256 * 256);           /* eased: slow at both ends */
        sx = W - (W - in_x) * e / 256;
        ui_push(c, 0, 0, &saved);
        ui_clip(c, sx, y0, W - sx, h);
        /* a shadow on the plate, the sheet, its stripe in the accent */
        rx_slab(c, y0, h, (sx - 6 + LEAN(h)) * FP, (sx - 6) * FP, (sx + LEAN(h)) * FP, sx * FP, 0, h, 0, 0, 0x000000u, 0x000000u,
                70);
        ui_pop(c, 0, 0, &saved);
        rx_slab(c, y0, h, (sx + LEAN(h)) * FP, sx * FP, W * FP, W * FP, 0, h, 0, 0, 0x3A3C40u, 0x202226u, 255);
        rx_slab(c, y0, h, (sx + LEAN(h)) * FP, sx * FP, (sx + LEAN(h) + 4) * FP, (sx + 4) * FP, 0, h, 0, 0, RX_ACCENT, RX_ACCENT,
                255);
        ui_fill(c, sx + LEAN(h), y0, W - sx - LEAN(h), 1, R(RX_PLATE_OL), 255);
        ui_fill(c, sx + LEAN(h), y0 + 1, W - sx - LEAN(h), 2, R(RX_WHITE), 255);
        ui_push(c, 0, 0, &saved);
        ui_clip(c, sx, y0 + 3, W - sx, h - 3);
        right = sx + (W - in_x) - c->safe_r;               /* the sheet's right end as it will stand */
        /* the name, large; the whole picture at the right with the research rank's mark under it */
        ui_text(c, tl_lean_x(sx, y1, y0 + 38) + 14, y0 + 8, m->value[0], R(RX_WHITE), (s32)R(0x000000u), UI_FONT_LARGE, 2);
        if (m->picture != NULL) {
            ui_image(c, right - 12 - m->picture->w, y0 + 6, m->picture, 1);
        }
        if (m->rank_mark != NULL) {
            ui_image(c, right - 12 - m->rank_mark->w, y0 + 88, m->rank_mark, 1);
        }
        /* the facts */
        for (i = 1; i < 5; i++) {
            sy = y0 + 44 + (i - 1) * 15;
            fx = tl_lean_x(sx, y1, sy + 15) + 14;
            lw = ui_text(c, fx, sy, m->label[i], R(RX_MUTED), (s32)R(0x000000u), UI_FONT_LARGE, 1) - fx;
            ui_taglog_value(c, right - 100, sy, right - 100 - fx - lw - 6, m->value[i], R(RX_WHITE), (s32)R(0x000000u));
            ui_fill(c, fx - 2, sy + 14, right - 98 - fx, 1, R(0x55585Eu), 255);
        }
        sy = y0 + 108;
        ui_text(c, tl_lean_x(sx, y1, sy + 15) + 14, sy, m->sentence, R(RX_WHITE), (s32)R(0x000000u), UI_FONT_LARGE, 1);
        for (i = 0; i < 2; i++) {
            sy = y0 + 127 + i * 11;
            ui_text(c, tl_lean_x(sx, y1, sy + 10) + 14, sy, m->count_label[i], R(RX_MUTED), (s32)R(0x000000u), UI_FONT_SMALL, 1);
            ui_text(c, right - 14 - ui_text_w(m->count_value[i], UI_FONT_SMALL), sy, m->count_value[i], R(RX_WHITE),
                    (s32)R(0x000000u), UI_FONT_SMALL, 1);
        }
        sy = y0 + 152;
        ui_fill(c, tl_lean_x(sx, y1, sy) + 12, sy - 2, right - 12 - tl_lean_x(sx, y1, sy) - 12, 1, R(0x55585Eu), 255);
        ui_text(c, tl_lean_x(sx, y1, sy + 10) + 14, sy, m->came, R(RX_ACCENT), (s32)R(0x000000u), UI_FONT_SMALL, 1);
        nl = ui_taglog_lines(c, tl_lean_x(sx, y1, sy + 21) + 14, sy + 11, m->doing, R(RX_TEXT), (s32)R(0x000000u),
                             UI_FONT_SMALL, 11, -5);
        /* the map in the room under them, at the sheet's right */
        sy = y0 + 169 + 11 * nl;
        if (y1 - 8 - sy >= 36) {
            (void)m->map(c, m, right - 12 - 192, sy, 192, y1 - 8 - sy, R(RX_ACCENT));
        }
        if (over) {
            ui_taglog_news(c, tl_lean_x(sx, y1, y1 - 3) + 14, y1 - 25, right - 12 - 192 - 8 - tl_lean_x(sx, y1, y1 - 3) - 14,
                           m->news, R(RX_WHITE), (s32)R(0x000000u));
        }
        ui_pop(c, 0, 0, &saved);
    }
}

/* [title] */
/* (Plasma's title menu is with its X menu, above.) */
/* [/title] */

/* ---------------------------------------------------------------- */
/* The Musical's dress-up                                            */
/* ---------------------------------------------------------------- */

/*
 * From the DS's dress-up (a ring of props round the Pokemon, its parts
 * tapped to sort the ring), in Plasma's own arrangement, the one its party
 * and its Bag have: the props a column of leaning plates at the left, each
 * with its picture, its name and the part it looks nice on; the Pokemon
 * standing at the right in its heart, on the game's own room; the body
 * parts the chips of the band along the bottom, as the Bag's pockets are,
 * and DONE the band's last chip with the gold cap of a thing that ends a
 * screen.  A worn prop's cap is the room's pink.  The game's line for a
 * prop has no box: the plate says its name and its part.
 */
#define DRESS_BAND_H 40
#define DRESS_CHIP_H 28
#define DRESS_ROW_H  24
#define DRESS_PINK   0xF0608Cu

/* ---------------------------------------------------------------- */
/* ONLINE and GAME SYNC                                              */
/* ---------------------------------------------------------------- */

/*
 * The ONLINE page in Plasma's make: one leaning plate in the middle, both
 * ends alike (the channel's colour and a white rule), the words centred on
 * the lean; the question in the plate's own width under it.  GAME SYNC's
 * scene is the same plate as violet glass, the light in its middle, the
 * game's line in a band along its foot.
 */
typedef struct OnPlate { int cx2, mid; } OnPlate;      /* the axis: 2 * x, the row it crosses */

/* Where the edge x (from the axis) is at row yy, in 1/256 of a pixel. */
static int on_x(const OnPlate *p, int x, int yy)
{
    return p->cx2 * FP / 2 + x * FP + (p->mid - yy) * FP / 2;
}

static void on_piece(EidosUiCtx *c, const OnPlate *p, int x0, int x1, int y0, int y1, u32 top, u32 bot, int a)
{
    rx_slab(c, y0, y1 - y0, on_x(p, x0, y0), on_x(p, x0, y1), on_x(p, x1, y0), on_x(p, x1, y1), 0, y1 - y0, 0, 0, top, bot, a);
}

static void on_ends(EidosUiCtx *c, const OnPlate *p, int half, int y0, int y1, u32 col)
{
    on_piece(c, p, half, half + 10, y0, y1, col, col, 255);
    on_piece(c, p, -half - 10, -half, y0, y1, col, col, 255);
    on_piece(c, p, half + 13, half + 16, y0, y1, RX_WHITE, RX_WHITE, 255);
    on_piece(c, p, -half - 16, -half - 13, y0, y1, RX_WHITE, RX_WHITE, 255);
}

/* Words centred on the axis at their own row. */
static void on_words(EidosUiCtx *c, const OnPlate *p, int y, const char *s, u32 col, int font, int k)
{
    int mid = y + 8 * k;

    ui_text(c, on_x(p, 0, mid) / FP - ui_text_w(s, font) * k / 2, y, s, R(col), (s32)R(0x000000u), font, k);
}

static void plasma_online(EidosUiCtx *c, UiOnline *m)
{
    const u32 blue = 0x2F7FE8u, violet = 0xB070F0u;
    int W = c->canvas->w - c->safe_l - c->safe_r, avail = c->canvas->h - ui_bar_h(c) - c->safe_t;
    int h = m->scene ? 168 : 112, qh = 0, total, half, y, i, mw = 0, mh = 0;
    OnPlate p;

    if (m->msg != NULL) {
        (void)ui_letters(NULL, m->msg, 0, 0, 0, 0, &mw, &mh);
    }
    if (!m->scene && m->msg != NULL) {
        qh = mh + 16 < 32 ? 32 : mh + 16;
    }
    total = h + (qh > 0 ? 5 + qh : 0);
    y = c->safe_t + (avail - total) / 2;
    half = W / 2 - 24 - total / 4;
    half = half > 212 ? 212 : half;
    p.cx2 = 2 * c->safe_l + W;
    p.mid = y + total / 2;
    rx_accent(m->scene ? violet : blue);

    if (m->letter) {
        /* a long message: the plate as tall as its words, the answers under its right end */
        int bw = 74;

        ui_online_letter(NULL, m, 0, 0, 0, 0, &mw, &mh);
        h = 34 + mh + 18;
        qh = m->answer[0] != NULL ? 30 : 0;
        total = h + (qh > 0 ? 5 + qh : 0);
        y = c->safe_t + (avail - total) / 2;
        half = W / 2 - 24 - total / 4;
        half = half > 212 ? 212 : half;
        p.mid = y + total / 2;
        on_piece(c, &p, -half, half, y, y + h, 0x2A1E48u, 0x17112Cu, 252);
        on_piece(c, &p, -half, half, y, y + 1, RX_WHITE, RX_WHITE, 255);
        on_piece(c, &p, -half, half, y + h - 1, y + h, violet, violet, 255);
        on_ends(c, &p, half, y, y + h, violet);
        on_words(c, &p, y + 10, m->name, RX_WHITE, UI_FONT_LARGE, 1);
        ui_online_letter(c, m, on_x(&p, 0, y + 34 + mh / 2) / FP - mw / 2, y + 34, R(RX_WHITE), R(0x000000u), NULL, NULL);
        if (m->busy) {
            ui_spinner(c, on_x(&p, half - 30, y + h - 18) / FP, y + h - 26, (int)(m->frame / 4u), R(violet));
        }
        for (i = 0; i < 2 && qh > 0; i++) {
            int tw = ui_text_w(m->answer[i], UI_FONT_LARGE) + 34;

            bw = tw > bw ? tw : bw;
        }
        for (i = 0; i < 2 && qh > 0; i++) {
            int qy = y + h + 5, x0 = half + 16 - 2 * bw - 4 + i * (bw + 4), on = m->cur == i;

            on_piece(c, &p, x0, x0 + bw, qy, qy + qh, on ? RX_WHITE : 0x303236u, on ? 0xDCDCE4u : 0x1A1B1Eu, 252);
            on_piece(c, &p, x0, x0 + 6, qy, qy + qh, on ? violet : 0x606468u, on ? violet : 0x606468u, 255);
            ui_text(c, on_x(&p, x0 + bw / 2 + 3, qy + qh / 2) / FP - ui_text_w(m->answer[i], UI_FONT_LARGE) / 2,
                    qy + ui_text_y(qh, UI_FONT_LARGE), m->answer[i], R(on ? 0x101216u : RX_WHITE), on ? -1 : (s32)R(0x000000u),
                    UI_FONT_LARGE, 1);
            m->answer_box[i].x = on_x(&p, x0, qy + qh / 2) / FP;
            m->answer_box[i].y = qy;
            m->answer_box[i].w = bw;
            m->answer_box[i].h = qh;
        }
        return;
    }
    if (m->scene) {
        static const u8 at[6][2] = { { 84, 13 }, { 71, 35 }, { 57, 12 }, { 43, 26 }, { 78, 56 }, { 28, 11 } };
        int foot = y + h - 46, cx = p.cx2 / 2;

        on_piece(c, &p, -half, half, y, foot, 0x221640u, 0x4E34A0u, 250);
        on_piece(c, &p, -half, half, foot, y + h, 0x2C2D30u, 0x17181Bu, 250);
        on_piece(c, &p, -half, half, y, y + 1, RX_WHITE, RX_WHITE, 255);
        on_piece(c, &p, -half, half, foot, foot + 1, violet, violet, 255);
        on_ends(c, &p, half, y, y + h, violet);
        for (i = 0; i < 12; i++) {
            int sy = y + h * at[i / 2][1] / 100, sx = on_x(&p, half * at[i / 2][0] / 100 * (i & 1 ? -1 : 1), sy) / FP;

            ui_fill(c, sx - 1, sy, 3, 1, R(violet), 160);
            ui_fill(c, sx, sy - 1, 1, 3, R(violet), 160);
            ui_fill(c, sx, sy, 1, 1, R(RX_WHITE), 255);
        }
        on_words(c, &p, y + 10, m->name, RX_WHITE, UI_FONT_LARGE, 1);
        rx_light(c, cx, foot - 18, 128, 28, 6, 0xC898FFu);
        for (i = 0; i < UI_ONLINE_DRIFT; i++) {
            if (m->drift[i].im != NULL) {
                int dy = y + 30 + m->drift[i].y;

                ui_online_stand(c, m->drift[i].im, on_x(&p, half * (m->drift[i].x - 128) / 128, dy) / FP, dy + 16, 1);
            }
        }
        if (m->mon != NULL) {
            ui_online_stand(c, m->mon, cx, foot - 16, m->mon_k);
        }
        if (m->msg != NULL) {
            (void)ui_letters(c, m->msg, on_x(&p, 0, foot + 23) / FP - mw / 2, foot + (46 - mh) / 2, R(RX_WHITE), R(0x000000u), NULL, NULL);
        }
        if (m->busy) {
            ui_spinner(c, on_x(&p, half - 30, foot + 23) / FP, foot + 16, (int)(m->frame / 4u), R(violet));
        }
        return;
    }
    on_piece(c, &p, -half, half, y, y + h, 0x333538u, 0x18191Cu, 250);
    on_piece(c, &p, -half, half, y, y + 1, RX_WHITE, RX_WHITE, 255);
    on_piece(c, &p, -half, half, y + h - 1, y + h, 0x505256u, 0x505256u, 255);
    on_ends(c, &p, half, y, y + h, blue);
    on_words(c, &p, y + 10, m->title, 0x6CB0FFu, UI_FONT_LARGE, 1);
    on_words(c, &p, y + 32, m->name, RX_WHITE, UI_FONT_LARGE, 2);
    i = ui_online_line(NULL, 0, 0, 2 * half - 60, m->line, 0, -1, 12, 1);
    (void)ui_online_line(c, on_x(&p, -half + 30, y + 84) / FP, y + 70 + (i < 3 ? 6 : 0), 2 * half - 60, m->line, R(0xC8CCD0u),
                         (s32)R(0x000000u), 12, 1);
    m->tile.x = p.cx2 / 2 - half;
    m->tile.y = y;
    m->tile.w = 2 * half;
    m->tile.h = h;
    if (qh > 0) {
        int qy = y + h + 5, x1 = half + 16, end = x1, bw = 74, tx;

        for (i = 0; i < 2 && m->answer[0] != NULL; i++) {
            int tw = ui_text_w(m->answer[i], UI_FONT_LARGE) + 34;

            bw = tw > bw ? tw : bw;
        }
        if (m->answer[0] != NULL) {
            end = x1 - 2 * bw - 8;
        }
        on_piece(c, &p, -x1, end, qy, qy + qh, 0x2A2C2Fu, 0x17181Bu, 250);
        on_piece(c, &p, -x1, end, qy, qy + 1, 0x505256u, 0x505256u, 255);
        tx = on_x(&p, -x1 + 16, qy + 4) / FP;
        (void)ui_letters(c, m->msg, tx, qy + (qh - (mh < 15 ? 13 : mh)) / 2, R(RX_WHITE), R(0x000000u), NULL, NULL);
        for (i = 0; i < 2 && m->answer[0] != NULL; i++) {
            int x0 = x1 - 2 * bw - 4 + i * (bw + 4), on = m->cur == i, mid = qy + qh / 2;

            on_piece(c, &p, x0, x0 + bw, qy, qy + qh, on ? RX_WHITE : 0x303236u, on ? 0xDCDCE4u : 0x1A1B1Eu, 252);
            on_piece(c, &p, x0, x0 + 6, qy, qy + qh, on ? blue : 0x606468u, on ? blue : 0x606468u, 255);
            ui_text(c, on_x(&p, x0 + bw / 2 + 3, mid) / FP - ui_text_w(m->answer[i], UI_FONT_LARGE) / 2,
                    qy + ui_text_y(qh, UI_FONT_LARGE), m->answer[i], R(on ? 0x101216u : RX_WHITE), on ? -1 : (s32)R(0x000000u),
                    UI_FONT_LARGE, 1);
            m->answer_box[i].x = on_x(&p, x0, mid) / FP;
            m->answer_box[i].y = qy;
            m->answer_box[i].w = bw;
            m->answer_box[i].h = qh;
        }
        if (m->busy) {
            ui_spinner(c, on_x(&p, x1 - 30, qy + qh / 2) / FP, qy + (qh - 14) / 2, (int)(m->frame / 4u), R(blue));
        }
    }
}

static void plasma_dressup_layout(UiDressupLayout *l)
{
    int m = AT_LEAST(SX(12), 8), by = l->h - DRESS_BAND_H, top = 26, lean = LEAN(DRESS_ROW_H);
    int rw = l->w * 42 / 100, avail = by - top - 6, rows = (avail + 2) / (DRESS_ROW_H + 2), left, done_w = 58;

    /* the plates end where the heart begins (45 columns into the stage,
     * which cannot stand further right than the window's edge) */
    rw = rw > l->w - 245 - m ? l->w - 245 - m : rw;
    rw = rw < 120 ? 120 : rw > 190 ? 190 : rw;
    rows = rows < 1 ? 1 : rows;
    l->kind = 0;
    l->cols = 1;
    l->rows = rows;
    l->tile_w = rw;
    l->tile_h = DRESS_ROW_H;
    l->gap = 2;
    l->grid.x = m;
    l->grid.y = top + (avail - (rows * (DRESS_ROW_H + 2) - 2)) / 2;
    l->grid.w = rw;
    l->grid.h = rows * (DRESS_ROW_H + 2) - 2;
    left = m + rw + lean + 18;                  /* (the chosen plate stands 8 to the right, the scroll bar past it) */
    l->bar_x = m + rw + lean + 10;              /* (past the plates' leaning ends and the chosen plate's) */
    l->stage_x = left + (l->w - l->safe_r - left) / 2 - 128;
    l->stage_x = l->stage_x > l->w - 256 ? l->w - 256 : l->stage_x;
    l->stage_x = l->stage_x < 0 ? 0 : l->stage_x;
    l->show_x0 = left - l->stage_x < 26 ? 26 : left - l->stage_x;
    l->show_x1 = 230;
    l->stage_y = (top + by) / 2 - 85;           /* the heart's middle between the title and the band */
    l->stage_y = l->stage_y < 0 ? 0 : l->stage_y;
    l->show_y0 = top - l->stage_y > 0 ? top - l->stage_y : 0;      /* (from under the title: it fades with the room) */
    l->show_y1 = by - l->stage_y < 158 ? by - l->stage_y : 158;
    l->part_tabs = 1;
    l->part.x = m + LEAN(DRESS_CHIP_H) / 2;
    l->part.y = by + 7;
    l->part.w = l->w - l->safe_r - 2 * m - LEAN(DRESS_CHIP_H) - done_w - 12;
    l->part.h = DRESS_CHIP_H;
    l->done.w = done_w;
    l->done.h = DRESS_CHIP_H;
    l->done.x = l->w - l->safe_r - m - done_w - LEAN(DRESS_CHIP_H) / 2;
    l->done.y = by + 7;
    l->info.w = 0;
    if (l->asking) {
        /* the game's question stands on the band, where the chips were
         * (Plasma's messages are a band along the bottom) */
        l->info.x = m;
        l->info.y = by;
        l->info.w = l->w - l->safe_r - 2 * m;
        l->info.h = DRESS_BAND_H;
    }
}

static void plasma_dressup_backdrop(EidosUiCtx *c, const UiDressupLayout *l, const char *part, const char *note)
{
    (void)part;
    ui_header(c, 0, 3, l->w, ui_tr("MUSICAL"), note != NULL ? note : ui_tr("DRESS UP"), "", UI_PINK);
    band(c, 0, l->h - DRESS_BAND_H, l->w, DRESS_BAND_H, 255);
}

/* A word in the middle of a chip's face. */
static void dress_chip_word(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int sel, int font)
{
    rx_label(c, chip_mid(x, w, h, sel) - ui_text_w(label, font) / 2, y + ui_text_y(h, font), label, sel, RX_TEXT, font);
}

static void plasma_dressup_part(EidosUiCtx *c, const EidosUiRect *r, const char *label, int sel, int hover)
{
    int x = r->x - LEAN(r->h) / 2, y = r->y - (sel ? CHIP_LIFT : 0);
    /* one size for the whole row, from the chips' width (they are all the
     * same width): the large font from 50 wide, where a five-letter part
     * ("WAIST") has its room; under that, a Pokemon with six parts in a
     * 1920 x 1080 window, the small one */
    int font = r->w >= 50 ? UI_FONT_LARGE : UI_FONT_SMALL;

    chip(c, x, y, r->w, r->h, sel ? DRESS_PINK : hover ? 0xC8C8C8u : 0x8A8A8Au, sel, 255);
    dress_chip_word(c, x, y, r->w, r->h, label, sel, font);
}

static void plasma_dressup_done(EidosUiCtx *c, const EidosUiRect *r, const char *label, int lit)
{
    int x = r->x - LEAN(r->h) / 2, y = r->y - (lit ? CHIP_LIFT : 0);
    int font = ui_text_w(label, UI_FONT_LARGE) <= r->w - 18 ? UI_FONT_LARGE : UI_FONT_SMALL;

    chip(c, x, y, r->w, r->h, 0xF8BC28u, lit, 255);
    dress_chip_word(c, x, y, r->w, r->h, label, lit, font);
}

static void plasma_dressup_tile(EidosUiCtx *c, const EidosUiRect *r, const char *name, const char *part, int state,
                                EidosUiRect *pic)
{
    int x = r->x, y = r->y, w = r->w, h = r->h, sel = (state & UI_DRESSUP_LIT) != 0, lean = LEAN(h), pw = 0, font;
    EidosUiRect saved;

    pic->x = x;
    pic->y = y;
    pic->w = pic->h = 0;
    if (state & UI_DRESSUP_EMPTY) {
        return;                 /* (no plate where there is no prop) */
    }
    x += sel ? 8 : 0;
    chip(c, x, y, w, h, (state & UI_DRESSUP_WORN) ? DRESS_PINK : 0x8A8A8Au, sel, 255);
    pic->x = x + lean / 2 + 12;
    pic->y = y + 1;
    pic->w = 24;
    pic->h = h - 2;
    if (state & UI_DRESSUP_NEW) {
        ui_fill(c, x + lean / 2 + 9, y + 4, 3, 3, R(0xF8BC28u), 255);
    }
    if (part != NULL && part[0] != '\0' && w >= 160) {
        /* the part it looks nice on, at the plate's right end, as the
         * party's "Lv." (a plate under 160 wide, a 1920 x 1080 window's,
         * has the room for the name alone: the band's chips sort the
         * props by part there) */
        pw = ui_text_w(part, UI_FONT_SMALL);
        rx_label(c, x + w + lean / 2 - 8 - pw, y + ui_text_y(h, UI_FONT_SMALL), part, sel,
                 sel ? 0xC83264u : (state & UI_DRESSUP_WORN) ? 0xFF9CB8u : RX_MUTED, UI_FONT_SMALL);
    }
    if (name != NULL) {
        /* (one size for the whole column on the narrow plates; on the wide
         * ones only a name too long for the plate is smaller) */
        font = w >= 160 && ui_text_w(name, UI_FONT_LARGE) <= w - 40 - pw - 12 ? UI_FONT_LARGE : UI_FONT_MEDIUM;
        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + lean / 2 + 40, y, w - 40 - pw - 10, h);
        rx_label(c, x + lean / 2 + 40, y + ui_text_y(h, font), name, sel, RX_TEXT, font);
        ui_pop(c, 0, 0, &saved);
    }
}

static void plasma_dressup_info(EidosUiCtx *c, const EidosUiRect *r, u32 *ink, s32 *shadow)
{
    (void)c;
    (void)r;
    *ink = R(RX_TEXT);          /* (Plasma's dress-up has no box for the line: l->info.w is 0) */
    *shadow = (s32)R(RX_OUTLINE);
}

/* ---------------------------------------------------------------- */
/* The Hall of Fame                                                  */
/* ---------------------------------------------------------------- */

/*
 * The DS's screen (overlay 180): two black bars with the type's line, one
 * from each edge, a slanted end each, the type's colour stepped at the
 * edge; the Pokemon bottom left, over the name bar's end.  Plasma keeps
 * the two pieces, their places and their slant, and makes them its own:
 * the heading a glass chip of the band with the type on its cap; the name
 * on the plates' white strip, one piece with a dark tail for the level
 * (the type on the tail's end cap, leaning as the tail does) and, under
 * the strip, a chip in each of the Pokemon's types with the type's name,
 * the strip's left edge carried on down.  The Pokemon is large (the
 * recipe's size) and the plate lies over it where the two meet, so the
 * name always reads.
 */
#define HOF_PLATE_H 44
#define HOF_FOOT_H  24

/* A type's chip under the name strip: `xt` its top left corner (1/256 of a
 * pixel); returns its top right one, the next chip's start. */
static int hof_type_chip(EidosUiCtx *c, int xt, int y, int type)
{
    const char *name = ui_type_name(type);
    u32 col = ui_type_color(type);
    int h = HOF_FOOT_H, fl = LEAN(h) * FP, w = (ui_text_w(name, UI_FONT_LARGE) + 32) * FP;

    rx_slab(c, y, h, xt, xt - fl, xt + w, xt + w - fl, 0, h, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
    rx_slab(c, y, h, xt, xt - fl, xt + w, xt + w - fl, 0, h - 1, INSET, INSET, rx_mix(col, 0xFFFFFFu, 22, 100),
            rx_mix(col, 0x000000u, 12, 100), 255);
    ui_text(c, xt / FP - LEAN(h) / 2 + 16, y + (h - 1 - 15) / 2, name, R(0xFFFFFFu), (s32)R(rx_mix(col, 0x000000u, 60, 100)),
            UI_FONT_LARGE, 1);
    return xt + w;
}

static void plasma_hof_mon(EidosUiCtx *c, const UiHofMon *m)
{
    int cw = c->canvas->w, ch = c->canvas->h, sz = 96 * m->k;
    u32 tcol = ui_type_color(m->type1);
    int name_w = ui_text_w(m->name, UI_FONT_LARGE) * 2 + 44, level_w = ui_text_w(m->level, UI_FONT_LARGE) * 2 + 46;

    if (m->part == 1) {
        if (m->p_title > 0) {
            int h = 42, w = ui_text_w(m->title, UI_FONT_LARGE) * 2 + 46, x0 = 22, y = 20 + m->jy[0];
            int x = -(w + LEAN(h)) + (x0 + w + LEAN(h)) * m->p_title / 256 + m->jx[0];

            chip(c, x, y, w, h, tcol, 0, 255);
            ui_text(c, x + LEAN(h) / 2 + 22, y + (h - 30) / 2, m->title, R(RX_TEXT), (s32)R(0x0C0C0Cu), UI_FONT_LARGE, 2);
        }
        return;
    }
    if (m->p_mon > 0) {
        /* (the picture's left end stays in the window) */
        int x0 = cw * 27 / 100 - sz / 2, least = 4 - (sz - m->w * m->k) / 2, y = ch - sz - 8 + m->jy[2];
        int x;

        x0 = x0 < least ? least : x0;
        x = -sz + (x0 + sz) * m->p_mon / 256 + m->jx[2];
        ui_mon_front_form_draw_at(c, (u16)m->species, (u8)m->form, m->gender, m->shiny, m->frame, x, y, sz, sz, m->k);
    }
    if (m->p_name > 0) {
        int h = HOF_PLATE_H, lean = LEAN(h), wa = name_w, wb = level_w, cap = 9;
        int xe = cw - 36, x0 = xe - wa - wb, y = ch - 30 - HOF_FOOT_H - h + m->jy[1];
        int x = x0 + (cw + lean - x0) * (256 - m->p_name) / 256 + m->jx[1];
        int xl0 = (x + lean) * FP, xl1 = x * FP, xm0 = (x + wa + lean) * FP, xm1 = (x + wa) * FP;
        int xr0 = (x + wa + wb + lean) * FP, xr1 = (x + wa + wb) * FP, xt;

        /* the shadow, the outline of the whole piece */
        rx_slab(c, y + 3, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, 0x000000u, 0x000000u, 90);
        rx_slab(c, y, h, xl0, xl1, xr0, xr1, 0, h, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        /* the white strip: the name */
        rx_slab(c, y, h, xl0, xl1, xm0, xm1, 1, h - 1, INSET, 0, RX_WHITE, RX_WHITE_LO, 255);
        /* the tail: the level; a light line along its top; the type on its end cap */
        rx_slab(c, y, h, xm0, xm1, xr0, xr1, 1, h - 1, 0, INSET, 0x3A3A3Au, 0x1C1C1Cu, 255);
        rx_slab(c, y, h, xm0, xm1, xr0, xr1, 1, 2, 0, INSET, 0xFFFFFFu, 0xFFFFFFu, 80);
        rx_slab(c, y, h, xm0, xm1, xm0 + FP, xm1 + FP, 1, h - 1, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        rx_slab(c, y, h, xr0 - cap * FP, xr1 - cap * FP, xr0, xr1, 1, h - 1, 0, INSET, rx_mix(tcol, 0xFFFFFFu, 40, 100), tcol,
                255);
        rx_slab(c, y, h, xr0 - (cap + 1) * FP, xr1 - (cap + 1) * FP, xr0 - cap * FP, xr1 - cap * FP, 1, h - 1, 0, 0,
                RX_OUTLINE, RX_OUTLINE, 255);
        ui_text(c, x + lean / 2 + 22, y + (h - 30) / 2, m->name, R(RX_INK), (s32)R(RX_INK_SH), UI_FONT_LARGE, 2);
        ui_text(c, x + wa + lean / 2 + 16, y + (h - 30) / 2, m->level, R(RX_TEXT), (s32)R(0x0C0C0Cu), UI_FONT_LARGE, 2);
        /* the types: a chip each, from the strip's own left edge on down */
        xt = hof_type_chip(c, xl1, y + h, m->type1);
        if (m->type2 != m->type1) {
            (void)hof_type_chip(c, xt, y + h, m->type2);
        }
    }
}

/*
 * The champion.  The DS: two bands across the screen, white lines over and
 * under a black body whose ends are teal steps; the words in the upper one,
 * the name, the ID and the time spread over the lower.  Plasma does not
 * keep the bands: the words are a banner of the white strip that comes in
 * from the window's left edge, the DS's teal on its end cap; the three
 * facts are one strip that comes in from the right edge at the window's
 * foot, the name on the white strip behind a teal cap and the ID and the
 * time its glass tail, which runs off the window.  The party stands
 * between the two, around the trainer.
 */
#define HOF_TEAL 0x18B0B0u

static void plasma_hof_champion(EidosUiCtx *c, UiHofChampion *m, int measure)
{
    int cw = c->canvas->w, ch = c->canvas->h, th = 44, bh = 40, cap = 9;

    m->top = 16 + th + 8;
    m->foot = bh + 18 + 8;
    if (measure || m->p_bands <= 0) {
        return;
    }
    {
        /* the banner: from the left edge to its leaning end */
        int tw = ui_text_w(m->title, UI_FONT_LARGE) * 2, x1 = 26 + tw + 22 + cap, l = LEAN(th), y = 16;
        int off = -(x1 + l + 4) * (256 - m->p_bands) / 256;
        int xl = (off - 8) * FP, xr0 = (off + x1 + l) * FP, xr1 = (off + x1) * FP;

        rx_slab(c, y + 3, th, xl, xl, xr0, xr1, 0, th, 0, 0, 0x000000u, 0x000000u, 90);
        rx_slab(c, y, th, xl, xl, xr0, xr1, 0, th, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        rx_slab(c, y, th, xl, xl, xr0, xr1, 1, th - 1, 0, INSET, RX_WHITE, RX_WHITE_LO, 255);
        rx_slab(c, y, th, xr0 - cap * FP, xr1 - cap * FP, xr0, xr1, 1, th - 1, 0, INSET, rx_mix(HOF_TEAL, 0xFFFFFFu, 40, 100),
                HOF_TEAL, 255);
        rx_slab(c, y, th, xr0 - (cap + 1) * FP, xr1 - (cap + 1) * FP, xr0 - cap * FP, xr1 - cap * FP, 1, th - 1, 0, 0,
                RX_OUTLINE, RX_OUTLINE, 255);
        if (m->show_title && m->p_bands >= 256) {
            ui_text(c, 26, y + (th - 30) / 2, m->title, R(RX_INK), (s32)R(RX_INK_SH), UI_FONT_LARGE, 2);
        }
    }
    {
        /* the strip: its right end past the window's edge */
        int lean = LEAN(bh), y = ch - 18 - bh, ty = y + (bh - 30) / 2;
        int w1 = cap + 16 + ui_text_w(m->name, UI_FONT_LARGE) * 2 + 18, w2 = 18 + ui_text_w(m->id, UI_FONT_LARGE) * 2 + 18;
        int w3 = 18 + ui_text_w(m->time, UI_FONT_LARGE) * 2 + 26, xb = cw - w1 - w2 - w3;
        int off = (cw - xb + lean + 8) * (256 - m->p_bands) / 256, x = xb + off;
        int xl0 = (x + lean) * FP, xl1 = x * FP, xa0 = (x + w1 + lean) * FP, xa1 = (x + w1) * FP;
        int xc0 = (x + w1 + w2 + lean) * FP, xc1 = (x + w1 + w2) * FP, xr = (cw + off + lean + 8) * FP;

        rx_slab(c, y + 3, bh, xl0, xl1, xr, xr, 0, bh, 0, 0, 0x000000u, 0x000000u, 90);
        rx_slab(c, y, bh, xl0, xl1, xr, xr, 0, bh, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        /* the name's part: the white strip, the cap */
        rx_slab(c, y, bh, xl0, xl1, xa0, xa1, 1, bh - 1, INSET, 0, RX_WHITE, RX_WHITE_LO, 255);
        rx_slab(c, y, bh, xl0, xl1, xl0 + cap * FP, xl1 + cap * FP, 1, bh - 1, INSET, 0, rx_mix(HOF_TEAL, 0xFFFFFFu, 40, 100),
                HOF_TEAL, 255);
        rx_slab(c, y, bh, xl0 + cap * FP, xl1 + cap * FP, xl0 + (cap + 1) * FP, xl1 + (cap + 1) * FP, 1, bh - 1, 0, 0,
                RX_OUTLINE, RX_OUTLINE, 255);
        /* the tail: the ID and the time, a light line along its top, a line between the two */
        rx_slab(c, y, bh, xa0, xa1, xr, xr, 1, bh - 1, 0, 0, 0x2A2A2Au, 0x161616u, 255);
        rx_slab(c, y, bh, xa0, xa1, xr, xr, 1, 2, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 60);
        rx_slab(c, y, bh, xa0, xa1, xa0 + FP, xa1 + FP, 1, bh - 1, 0, 0, RX_OUTLINE, RX_OUTLINE, 255);
        rx_slab(c, y, bh, xc0, xc1, xc0 + FP, xc1 + FP, 4, bh - 4, 0, 0, 0xFFFFFFu, 0xFFFFFFu, 50);
        if (m->show_info && m->p_bands >= 256) {
            ui_text(c, xb + lean / 2 + cap + 16, ty, m->name, R(RX_INK), (s32)R(RX_INK_SH), UI_FONT_LARGE, 2);
            ui_text(c, xb + w1 + lean / 2 + 18, ty, m->id, R(RX_TEXT), (s32)R(0x0C0C0Cu), UI_FONT_LARGE, 2);
            ui_text(c, xb + w1 + w2 + lean / 2 + 18, ty, m->time, R(RX_TEXT), (s32)R(0x0C0C0Cu), UI_FONT_LARGE, 2);
        }
    }
}

/* For the pages drawn whole (pages/bw_parts.h). */
void plasma_band(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    band(c, x, y, w, h, a);
}

void plasma_chip(EidosUiCtx *c, int x, int y, int w, int h, u32 tip, int sel, int a)
{
    chip(c, x, y, w, h, tip, sel, a);
}

const UiThemeOps ui_theme_plasma = {
    .id = "plasma",
    .name = "Plasma",
    .dressup_layout = plasma_dressup_layout,
    .dressup_backdrop = plasma_dressup_backdrop,
    .dressup_part = plasma_dressup_part,
    .dressup_tile = plasma_dressup_tile,
    .dressup_info = plasma_dressup_info,
    .dressup_done = plasma_dressup_done,
    .message_band = 1,
    .mp_part = plasma_mp_part,
    .mp_pad = 14,                       /* past the chip's gold cap */
    .color = rx_color,
    .frame_begin = rx_frame_begin,
    .text = rx_text,
    .panel = rx_panel,
    .header = rx_header,
    .row = rx_row,
    .row_label = rx_row_label,
    .menu_row = rx_menu_row,
    .message = rx_message,
    .tab = rx_tab,
    .move_row = rx_move_row,
    .tag = rx_tag,
    .cmd_button = plasma_cmd_button,
    .bar = rx_bar,
    .hints = rx_hints,
    .party_row = plasma_party_row,
    .app_frame = plasma_app_frame,
    .options_arrangement = 2,
    .card_picture_left = 1,
    .summary_card_right = 1,
    .bag_pocket_page = 2,
    .dex_screen = rx_dex_screen,
    .dex_device = plasma_dex_device,
    .cgear_sheet = plasma_cgear_sheet,
    .cgear_row_rect = plasma_cgear_row_rect,
    .cgear_row = plasma_cgear_row,
    .starter_stage = plasma_starter_stage,
    .starter_caption = plasma_starter_caption,
    .starter_ask = plasma_starter_ask,
    .starter_answer_rect = plasma_starter_answer_rect,
    .starter_answer = plasma_starter_answer,
    .dex_counts = rx_dex_stats,
    .bag_detail_frame = plasma_bag_detail_frame,
    .bag_row = plasma_bag_row,
    .bag_pocket = plasma_bag_pocket,
    .bag_backdrop = plasma_bag_backdrop,
    .bag_layout = plasma_bag_layout,
    .party_menu_entry = plasma_party_menu_entry,
    .party_prompt = plasma_party_prompt,
    .party_detail = plasma_party_detail,
    .party_plate = plasma_party_plate,
    .party_backdrop = plasma_party_backdrop,
    .party_layout = plasma_party_layout,
    .textbox = rx_textbox,
    .choice_row = rx_choice_row,
    .scrollbar = rx_scrollbar,
    .toast = rx_toast,
    .popup = rx_popup,
    .popup_w = rx_popup_w,
    .cursor_corners = rx_cursor_corners,
    .keycap = rx_keycap,
    .speed_badge = rx_speed_badge,
    .pocket_tab = rx_pocket_tab,
    .toggle = rx_toggle,
    .slider = rx_slider,
    .stepper = rx_stepper,
    .field = rx_field,
    .key = rx_key,
    .dialog = rx_dialog,
    .progress = rx_progress,
    .page_dots = rx_page_dots,
    .name_tag = rx_name_tag,
    .stat_row = rx_stat_row,
    .icon_well = rx_icon_well,
    .item_row = rx_item_row,
    .dex_row = rx_dex_row,
    .info_row = rx_info_row,
    .hof_mon = plasma_hof_mon,
    .hof_champion = plasma_hof_champion,
    .taglog = plasma_taglog,
    .online = plasma_online,
    .pages = &plasma_pages,
    .strip = rx_strip,
    .clock_tab = rx_clock_tab,
    .plate = rx_plate,
    .plate_status = rx_plate_status,
    .field_menu_layout = plasma_field_menu_layout,
    .field_menu_backdrop = plasma_field_menu_backdrop,
    .field_menu_button = plasma_field_menu_button,
    .title_menu_layout = plasma_title_menu_layout,
    .title_menu_backdrop = plasma_title_menu_backdrop,
    .title_menu_row = plasma_title_menu_row,
    .battle_layout = plasma_battle_layout,
    .battle_backdrop = plasma_battle_backdrop,
    .battle_box = plasma_battle_box,
    .battle_command = plasma_battle_command,
    .battle_move = plasma_battle_move,
    .battle_move_info = plasma_battle_move_info,
    .battle_balls = rx_battle_balls,
    .battle_button = plasma_battle_button,
    .battle_rotation = UI_ROT_STACK,
    .battle_gimmick = UI_GIM_PLATE,
    .battle_ability = rx_battle_ability,
    .battle_ability_flash = rx_battle_ability_flash,
};
