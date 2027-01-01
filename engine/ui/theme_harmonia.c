/*
 * engine/ui/theme_harmonia.c -- Harmonia: the one-screen interface in the DS menu's folder
 * tiles (EIDOS_UI_THEME=harmonia).
 *
 * The commands and the moves are a 2 x 2 block of folder tiles in the bottom
 * right corner: a dark tile with a light bevel, a gloss across its upper
 * right, a soft shadow, and a folder's tab at its top left in the entry's
 * colour (a command's, a move's type).  The chosen tile turns white and
 * lifts.  The message is a wide tile beside the block, at the same foot; the
 * chosen move's PP, power and description stand in it.
 *
 * The plates, the party's balls and an Ability's plate are the ones Plasma
 * uses (engine/ui/theme_bw.h): your plate above the message at the left, the
 * foe's top right.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "theme_bw.h"
#include "pages/bw_parts.h"
#include "textbox.h"
#include "ui_lang.h"

/* What the battle shows and for how many frames (the backdrop counts):
 * the tiles rise into place when the commands or the moves appear. */
static int g_what, g_age;

#define TAB_H    6
#define TILE_H   36
#define TILE_GAP 4
#define MSG_H    56
#define LIFT     2

/* The dot mesh of the DS's dark surfaces. */
static void mesh(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    int yy, xx;

    for (yy = 4; yy < h - 4; yy += 5) {
        for (xx = 4; xx < w - 5; xx += 5) {
            ui_fill(c, x + xx, y + yy, 2, 2, R(0x383838u), a);
        }
    }
}

/*
 * A folder tile: a soft shadow, the outline, a light bevel, the dark body
 * (a gloss across its upper right, its edge smooth), and (tab) the folder's
 * tab at its top left in `tip`, wider at its foot.  Chosen: the white
 * surface.  `dots`: the mesh over the body (the message's tile).
 */
static void tile(EidosUiCtx *c, int x, int y, int w, int h, u32 tip, int tab, int sel, int dots, int a)
{
    int i;

    for (i = 0; i < 4; i++) {
        ui_fill(c, x + 1, y + h + i, w, 1, R(0x000000u), a * (sel ? 110 : 80) / (1 + i * i) / 255);
    }
    if (tab) {
        int tw = w * 2 / 5;

        rx_slab(c, y - TAB_H, TAB_H + 1, x * FP, x * FP, (x + tw - 2) * FP, (x + tw + 3) * FP, 0, TAB_H + 1, 0, 0,
                RX_OUTLINE, RX_OUTLINE, a);
        rx_slab(c, y - TAB_H, TAB_H + 1, x * FP, x * FP, (x + tw - 2) * FP, (x + tw + 3) * FP, 1, TAB_H + 1, FP,
                INSET, rx_mix(tip, 0xFFFFFFu, 45, 100), tip, a);
    }
    ui_fill(c, x, y, w, h, R(RX_OUTLINE), a);
    if (sel) {
        rx_slab(c, y, h, (x + 1) * FP, (x + 1) * FP, (x + w - 1) * FP, (x + w - 1) * FP, 1, h - 1, 0, 0, RX_WHITE,
                RX_WHITE_LO, a);
        return;
    }
    /* the bevel: light along the top and the left, dark at the foot */
    ui_fill(c, x + 1, y + 1, w - 2, h - 2, R(0x4E4E4Eu), a);
    ui_fill(c, x + 2, y + 2, w - 3, h - 3, R(0x161616u), a);
    rx_slab(c, y, h, (x + 2) * FP, (x + 2) * FP, (x + w - 2) * FP, (x + w - 2) * FP, 2, h - 2, 0, 0, 0x303030u,
            0x1E1E1Eu, a);
    /* the gloss: the upper right, cut by a leaning edge */
    rx_slab(c, y, h, (x + w * 45 / 100 + LEAN(h)) * FP, (x + w * 45 / 100 + 4 * LEAN(h)) * FP, (x + w - 2) * FP,
            (x + w - 2) * FP, 2, h - 2, 0, 0, 0xFFFFFFu, 0xFFFFFFu, a * 18 / 255);
    if (dots) {
        mesh(c, x, y, w, h, a * 150 / 255);
    }
}

/* ---------------------------------------------------------------- */
/* Places                                                            */
/* ---------------------------------------------------------------- */

static void harmonia_battle_layout(UiBattleLayout *l, int what)
{
    int m = AT_LEAST(SX(12), 8), hb = l->h - l->bar, base = hb - 7, i;
    int ownw = AT_LEAST(SX(220), 190), foew = AT_LEAST(SX(210), 180);
    int tw = AT_LEAST(SX(150), 132), bx = l->w - m - (2 * tw + TILE_GAP), foot;

    /* the block in the corner: the commands and the moves in the same four
     * places */
    for (i = 0; i < 4; i++) {
        EidosUiRect r;

        r.x = bx + (i % 2) * (tw + TILE_GAP);
        r.y = base - TILE_H - (1 - i / 2) * (TILE_H + TILE_GAP + TAB_H);
        r.w = tw;
        r.h = TILE_H;
        l->cmd[i] = l->move[i] = r;
    }
    /* the message's tile beside it, at the same foot */
    l->msg.x = m;
    l->msg.h = MSG_H;
    l->msg.y = base - MSG_H;
    l->msg.w = (what == UI_BATTLE_MESSAGE ? l->w - m : bx - 2 * TILE_GAP) - m;
    l->info_x = l->msg.x + 10;
    l->info_y = l->msg.y + 8;
    /* your plates above the message, the foe's top right; without room for
     * a plate beside the four tiles, above the tiles too, in every phase,
     * so the plates do not jump when the commands come */
    foot = l->msg.y - 7;
    if (m + ownw > bx - TILE_GAP) {
        foot = l->cmd[0].y - TAB_H - TILE_GAP;
    }
    for (i = 0; i < l->n_own && i < 3; i++) {
        l->own[i].x = m;
        l->own[i].w = ownw;
        l->own[i].h = OWN_H;
        l->own[i].y = foot - OWN_H - (l->n_own - 1 - i) * (OWN_H + 2);
    }
    l->foe_x = l->w - m - foew;
    l->foe_y = m;
    l->foe_w = foew;
    l->foe_step = FOE_H + 2;
    rx_place_balls(l, m, foot - OWN_H, l->foe_x);
}

/* ---------------------------------------------------------------- */
/* The hooks                                                         */
/* ---------------------------------------------------------------- */

static void harmonia_battle_box(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    tile(c, x, y, w, h, 0, 0, 0, 1, a * 240 / 255);
}

/* Under the moves: the message's tile (the chosen move's facts stand in
 * it; the battle draws the prompt's itself). */
static void harmonia_battle_backdrop(EidosUiCtx *c, const UiBattleLayout *l, int what)
{
    if (what != g_what) {
        g_what = what;
        g_age = 0;
    } else if (g_age < 100000) {
        g_age++;
    }
    if (what == UI_BATTLE_MOVES) {
        harmonia_battle_box(c, l->msg.x, l->msg.y, l->msg.w, l->msg.h, 255);
    }
}

#define RISE 6

static int rise_y(void)
{
    return g_age < RISE ? (RISE - g_age) * (RISE - g_age) / 4 : 0;
}

static int rise_a(int a)
{
    return g_age < RISE ? a * (g_age + 2) / (RISE + 2) : a;
}

/* A command: its tile, the game's own icon at the left as the DS menu's
 * tiles have theirs, its name after. */
static void harmonia_battle_command(EidosUiCtx *c, int x, int y, int w, int h, int which, const char *name,
                                 u32 color, int sel, int enabled)
{
    int a = rise_a(enabled ? 255 : 120), font = UI_FONT_LARGE;

    (void)color;
    which &= 3;
    y += rise_y() - (sel ? LIFT : 0);
    tile(c, x, y, w, h, rx_cmd_color[which], 1, sel, 0, a);
    rx_game_icon(c, x + 24, y + h / 2, rx_cmd_icon[which]);
    rx_label(c, x + 46, y + ui_text_y(h, font), name, sel, enabled ? RX_TEXT : RX_MUTED, font);
}

/* A move: its tile with the type's tab, its name, its type under. */
/* A wordless button: a tile with no tab. */
static int harmonia_battle_button(EidosUiCtx *c, int x, int y, int w, int h, int sel)
{
    tile(c, x, y - (sel ? LIFT : 0), w, h, 0x4A4A4Au, 0, sel, 0, 255);
    return sel ? LIFT : 0;
}

static void harmonia_battle_move(EidosUiCtx *c, int x, int y, int w, int h, int type, const char *name, int pp,
                              int maxpp, int sel, int enabled)
{
    int a = rise_a(enabled ? 255 : 130), font;

    (void)maxpp;
    y += rise_y();
    if (name == NULL) {
        /* an empty place: the tile, faint, nothing on it */
        tile(c, x, y, w, h, 0x4A4A4Au, 1, 0, 0, a * 110 / 255);
        return;
    }
    y -= sel ? LIFT : 0;
    tile(c, x, y, w, h, ui_type_color(type), 1, sel, 0, a);
    font = ui_text_w(name, UI_FONT_LARGE) <= w - 14 ? UI_FONT_LARGE : UI_FONT_MEDIUM;
    rx_label(c, x + (w - ui_text_w(name, font)) / 2, y + 4, name, sel, enabled && pp > 0 ? RX_TEXT : RX_MUTED, font);
    rx_type_word(c, x + (w - ui_text_w(ui_type_name(type), UI_FONT_SMALL)) / 2, y + h - 14, type, sel);
}

static void harmonia_battle_move_info(EidosUiCtx *c, const UiBattleLayout *l, const UiMoveInfo *m)
{
    rx_move_info(c, l->info_x, l->info_y, l->msg.w - 22, m, g_age);
}

/* ---------------------------------------------------------------- */
/* The field's X menu                                                */
/* ---------------------------------------------------------------- */

/* The menu's folder tiles in one column at the right; the party at the left. */
static void harmonia_field_menu_layout(UiFieldMenuLayout *l)
{
    int m = AT_LEAST(SX(12), 8), tw = AT_LEAST(SX(160), 128), n = l->n > 0 ? l->n : 1, i;
    int gap = 4 + TAB_H, avail = l->h - 2 * m - TAB_H, th = (avail - (n - 1) * gap) / n, y0;

    th = th > 40 ? 40 : th < 24 ? 24 : th;
    y0 = m + TAB_H + (avail - (n * th + (n - 1) * gap)) / 2;
    for (i = 0; i < l->n; i++) {
        l->btn[i].x = l->w - m - tw;
        l->btn[i].y = y0 + i * (th + gap);
        l->btn[i].w = tw;
        l->btn[i].h = th;
    }
    l->party_x = m;
    l->party_y = m;
}

static void harmonia_field_menu_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                                       const UiImage *icon, int state)
{
    int sel = state != 0, font = ui_text_w(label, UI_FONT_LARGE) <= w - 44 ? UI_FONT_LARGE : UI_FONT_MEDIUM;

    y -= sel ? LIFT : 0;
    tile(c, x, y, w, h, 0x626262u, 1, sel, 0, 255);
    if (icon != NULL) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + 3, y + 2, 34, h - 4);
        ui_image(c, x + 8 + (22 - icon->w) / 2, y + (h - icon->h) / 2 + 1, icon, 1);
        ui_pop(c, 0, 0, &saved);
    }
    rx_label(c, x + 38, y + ui_text_y(h, font), label, sel, RX_TEXT, font);
}

/* The title's menu: the DS's one column, CONTINUE's card on top. */
static void harmonia_title_menu_layout(UiTitleMenuLayout *l, int phase)
{
    if (phase == 0) {
        l->stacked = 1;
    }
}

/* [party] */
/* ---------------------------------------------------------------- */
/* The party screen                                                  */
/* ---------------------------------------------------------------- */

/*
 * The DS's party screen, made one screen.  Its own pieces, drawn from the
 * game's: the dark grid; the plates, long octagons in two blues split on a
 * slant, a light line inside a dark outline (the chosen one bright, its line
 * white), the icon on the left end, the green HP tag and thin bar, the level
 * at the lower left and the HP numbers at the lower right; the menu's
 * buttons, slate with pointed ends, the chosen one deep blue; the prompt's
 * white window in its black frame.  In the DS's arrangement: two staggered
 * columns.  The chosen Pokemon stands at the right, which the DS had no room
 * for.
 */

/* An octagon, `in` pixels inside the edge of the one at (x, y, w, h) with
 * corners cut `cut` deep: a blend from top to bot, its slanted edges smooth. */
static void oct(EidosUiCtx *c, int x, int y, int w, int h, int cut, int in, u32 top, u32 bot, int a)
{
    u32 c1, c2;

    if (w >= 120 && h >= 60) {
        rx_frame_note(c, x, y, cut, in);       /* a window's frame: its title's tab keeps inside its corner */
    }
    x += in;
    y += in;
    w -= 2 * in;
    h -= 2 * in;
    cut -= in * 2 / 5;
    cut = cut < 1 ? 1 : cut * 2 > h ? h / 2 : cut;
    c1 = rx_mix(top, bot, cut, h - 1);
    c2 = rx_mix(top, bot, h - cut, h - 1);
    rx_slab(c, y, cut, (x + cut) * FP, x * FP, (x + w - cut) * FP, (x + w) * FP, 0, cut, 0, 0, top, c1, a);
    rx_slab(c, y + cut, h - 2 * cut, x * FP, x * FP, (x + w) * FP, (x + w) * FP, 0, h - 2 * cut, 0, 0, c1, c2, a);
    rx_slab(c, y + h - cut, cut, x * FP, (x + cut) * FP, (x + w) * FP, (x + w - cut) * FP, 0, cut, 0, 0, c2, bot, a);
}

/* The plate's body: two blues split on a slant (the lighter at the left),
 * every edge smooth. */
static void plate_body(EidosUiCtx *c, int x, int y, int w, int h, int cut, u32 lite, u32 dark, int a)
{
    int in = 3, sx, s0, s1, s2, s3;

    oct(c, x, y, w, h, cut, in, dark, dark, a);
    x += in;
    y += in;
    w -= 2 * in;
    h -= 2 * in;
    cut -= in * 2 / 5;
    /* the split's x at the shape's top, at each corner's end, at its foot */
    sx = x + w * 36 / 100;
    s0 = (sx + h * 3 / 4) * FP;
    s1 = (sx + (h - cut) * 3 / 4) * FP;
    s2 = (sx + cut * 3 / 4) * FP;
    s3 = sx * FP;
    rx_slab(c, y, cut, (x + cut) * FP, x * FP, s0, s1, 0, cut, 0, 0, lite, lite, a);
    rx_slab(c, y + cut, h - 2 * cut, x * FP, x * FP, s1, s2, 0, h - 2 * cut, 0, 0, lite, lite, a);
    rx_slab(c, y + h - cut, cut, x * FP, (x + cut) * FP, s2, s3, 0, cut, 0, 0, lite, lite, a);
}

/* A button with pointed ends (`p` deep), `in` inside its edge, smooth. */
static void point_box(EidosUiCtx *c, int x, int y, int w, int h, int p, int in, u32 top, u32 bot, int a)
{
    int half;
    u32 mid;

    x += in;
    y += in;
    w -= 2 * in;
    h -= 2 * in;
    half = h / 2;
    mid = rx_mix(top, bot, half, h - 1);
    rx_slab(c, y, half, (x + p) * FP, x * FP, (x + w - p) * FP, (x + w) * FP, 0, half, 0, 0, top, mid, a);
    rx_slab(c, y + half, h - half, x * FP, (x + p) * FP, (x + w) * FP, (x + w - p) * FP, 0, h - half, 0, 0, mid, bot, a);
}

static int g_party_menu_n;      /* the party menu's entries, 0: closed */

static void harmonia_party_layout(UiPartyLayout *l)
{
    int m = AT_LEAST(SX(12), 8), top = 32, lw = l->w * 54 / 100, pw = (lw - m - 6) / 2, i;
    int msg_h = 32, room = l->h - 8 - msg_h - 8 - top, ph = (room - 10 - 2 * 6) / 3, y0;

    /* the DS's plate is 126 x 46: about three to one */
    ph = ph < 36 ? 36 : ph > 62 ? 62 : ph;
    ph = ph > pw * 37 / 100 ? pw * 37 / 100 : ph;
    y0 = top + (room - (3 * ph + 2 * 6 + 10)) / 2;
    l->frame.x = 0;
    l->frame.y = 0;
    l->frame.w = l->w;
    l->frame.h = l->h;
    l->header = 0;
    for (i = 0; i < 6; i++) {
        l->slot[i].x = m + (i & 1) * (pw + 6);
        l->slot[i].y = y0 + (i >> 1) * (ph + 6) + ((i & 1) ? 10 : 0);
        l->slot[i].w = pw;
        l->slot[i].h = ph;
    }
    l->msg.x = m;
    l->msg.y = l->h - 8 - msg_h;
    l->msg.w = lw - m;
    l->msg.h = msg_h;
    l->detail.x = lw + 10;
    l->detail.y = top;
    l->detail.w = l->w - m - lw - 10;
    l->detail.h = l->h - 8 - top;
    /* the menu's entries stand inside the chosen plate, which turns over
     * for them: two across (three for more than four) */
    l->menu_eh = 22;
    l->menu_apart = 1;
    {
        int at = l->sel >= 0 ? l->sel : 0;

        l->menu_cols = l->menu_n > 4 ? 3 : 2;       /* up to four: always two by two */
        l->menu.x = l->slot[at].x + 5;
        l->menu.y = l->slot[at].y + 4;
        l->menu.w = l->slot[at].w - 10;
        l->menu.h = l->slot[at].h - 8;
        if (l->menu_n > 6) {
            /* too many for a plate: a column beside it */
            l->menu_cols = 0;
            l->menu.w = 132;
            l->menu.x = l->slot[at].x + l->slot[at].w - 28;
            l->menu.h = l->menu_n * (l->menu_eh + 2) + 8;
            l->menu.y = l->slot[at].y + 10 + l->menu.h > l->h - 6 ? l->h - 6 - l->menu.h : l->slot[at].y + 10;
        }
    }
    g_party_menu_n = l->menu_n;
}

static void harmonia_party_backdrop(EidosUiCtx *c, const UiPartyLayout *l, const char *title, const char *sub,
                                    const char *right)
{
    int x, y;

    /* the DS's ground: near black, a faint blue grid with a mark where its
     * lines cross */
    ui_fill(c, 0, 0, l->w, l->h, R(0x10141Cu), 246);
    for (y = 14; y < l->h; y += 24) {
        ui_fill(c, 0, y, l->w, 1, R(0x1C2C40u), 255);
    }
    for (x = 12; x < l->w; x += 24) {
        ui_fill(c, x, 0, 1, l->h, R(0x1C2C40u), 255);
        for (y = 14; y < l->h; y += 24) {
            ui_fill(c, x - 1, y, 3, 1, R(0x2C4660u), 255);
            ui_fill(c, x, y - 1, 1, 3, R(0x2C4660u), 255);
        }
    }
    ui_header(c, 0, 3, l->w, title, sub, right, UI_SKY);
    rx_tone(rx_tone_blue);
}

static void harmonia_party_plate(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m)
{
    int x = r->x, y = r->y, w = r->w, h = r->h, sel = m->sel, fainted, tw, bx, bw, nx;
    const int cut = 6;
    char s[48];

    if (m->name == NULL) {
        /* an empty place: the DS's faint shape */
        oct(c, x, y, w, h, cut, 1, 0x16304Au, 0x16304Au, 150);
        oct(c, x, y, w, h, cut, 2, 0x10141Cu, 0x10141Cu, 200);
        return;
    }
    if (m->turned > 0) {
        /* turned over for the menu: the plate closes to its middle line and
         * opens on its back (a dark plate in the white line) */
        int t = m->turned - 1, hh = t < 3 ? h - t * h / 3 : t < 6 ? (t - 2) * h / 3 : h;

        hh = hh < 4 ? 4 : hh > h ? h : hh;
        y += (h - hh) / 2;
        oct(c, x, y, w, hh, cut < hh / 2 ? cut : hh / 2, 0, 0x0C4869u, 0x0C4869u, 255);
        oct(c, x, y, w, hh, cut < hh / 2 ? cut : hh / 2, 1, 0xFFFFFFu, 0xDCF4FFu, 255);
        if (hh > 6) {
            oct(c, x, y, w, hh, cut < hh / 2 ? cut : hh / 2, 2, 0x0A2238u, 0x0E2C48u, 255);
        }
        return;
    }
    fainted = m->level > 0 && m->hp == 0;
    oct(c, x, y, w, h, cut, 0, sel ? 0x0C4869u : 0x082438u, sel ? 0x0C4869u : 0x082438u, 255);
    oct(c, x, y, w, h, cut, 1, sel ? 0xFFFFFFu : fainted ? 0xE89090u : 0x58C0E8u,
        sel ? 0xDCF4FFu : fainted ? 0xC06060u : 0x3C9CCCu, 255);
    oct(c, x, y, w, h, cut, 2, sel ? 0x0C5C8Cu : 0x0A2C48u, sel ? 0x0C5C8Cu : 0x0A2C48u, 255);
    if (fainted) {
        plate_body(c, x, y, w, h, cut, sel ? 0xF07070u : 0xA03C3Cu, sel ? 0xC84848u : 0x7A2828u, 255);
    } else {
        plate_body(c, x, y, w, h, cut, sel ? 0x28B8FFu : 0x1C6CA8u, sel ? 0x1480C8u : 0x124C80u, 255);
    }
    if (m->icon != NULL) {
        ui_image(c, x + 6 + (32 - m->icon->w) / 2, y + (h - 12 - m->icon->h) / 2 + 1, m->icon, 1);
    }
    /* the game's mark for what it holds, where the DS's plate has it: on the
     * feet of the icon (it was a hand-drawn disc over "Lv.") */
    ui_held_mark_game(c, x + 6, y + (h - 12 - 32) / 2 + 1, m->item);
    ui_text(c, x + 44, y + 2 + (h - 36) / 4, m->name, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_LARGE, 1);
    ui_gender(c, x + w - 20, y + 2 + (h - 36) / 4, m->gender, UI_FONT_LARGE);
    if (m->level <= 0) {
        return;
    }
    snprintf(s, sizeof(s), "%s%d", ui_tr("Lv."), m->level);
    ui_text(c, x + 9, y + h - 13 - (h - 36) / 8, s, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_SMALL, 1);
    /* the note under the name, further left on a narrow plate; the badge then
     * stands over it, in the row of the HP that a note takes the place of */
    nx = x + 76;
    if (m->note != NULL && nx + ui_text_w(m->note, UI_FONT_SMALL) > x + w - 8) {
        nx = x + w - 8 - ui_text_w(m->note, UI_FONT_SMALL);
        nx = nx < x + 40 ? x + 40 : nx;
    }
    if (m->status >= 0) {
        ui_status_badge(c, x + 44, nx < x + 76 ? y + h / 2 - 4 : y + h - 13 - (h - 36) / 8, m->status);
    }
    if (m->moving) {
        ui_text(c, x + w - 20 - 30, y + 6, ui_tr("MOVE"), R(0xFFFFFFu), (s32)R(0x0A3050u), UI_FONT_SMALL, 1);
    }
    if (m->note != NULL) {
        ui_text(c, nx, y + h - 13 - (h - 36) / 8, m->note, R(rx_mix(m->note_rgb, 0xFFFFFFu, 50, 100)), (s32)R(0x0A3050u),
                UI_FONT_SMALL, 1);
        return;
    }
    /* the green HP tag and the thin bar */
    bx = x + 44;
    bw = w - 44 - 18;
    ui_text(c, bx, y + h / 2 - 3, ui_tr("HP"), R(0x60F070u), (s32)R(0x105020u), UI_FONT_SMALL, 1);
    ui_fill(c, bx + 15, y + h / 2, bw - 15, 5, R(0x202020u), 255);
    ui_fill(c, bx + 16, y + h / 2 + 1, bw - 17, 3, R(0x484848u), 255);
    if (m->maxhp > 0 && m->hp > 0) {
        int fw = (bw - 17) * (m->hp > m->maxhp ? m->maxhp : m->hp) / m->maxhp;
        u32 hi = m->hp * 2 > m->maxhp ? 0x60F070u : m->hp * 5 > m->maxhp ? 0xF8D030u : 0xF85838u;
        u32 lo = m->hp * 2 > m->maxhp ? 0x18B828u : m->hp * 5 > m->maxhp ? 0xD09000u : 0xB02810u;

        fw = fw < 1 ? 1 : fw;
        ui_fill(c, bx + 16, y + h / 2 + 1, fw, 2, R(hi), 255);
        ui_fill(c, bx + 16, y + h / 2 + 3, fw, 1, R(lo), 255);
    }
    snprintf(s, sizeof(s), "%d/%d", m->hp, m->maxhp);
    tw = ui_text_w(s, UI_FONT_SMALL);
    ui_text(c, x + w - 16 - tw, y + h - 13 - (h - 36) / 8, s, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_SMALL, 1);
}

/* The chosen Pokemon in a pane of the plates' make: its picture, and under
 * it its name, level, types and HP (the menu opens over these). */
static void harmonia_party_detail(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m, u32 frame)
{
    int x = r->x, y = r->y, w = r->w, h = r->h, k = 1, pw = 96, phh = 96, py, room, fy, nx, tw;
    char s[48];

    oct(c, x, y, w, h, 8, 0, 0x082438u, 0x082438u, 255);
    oct(c, x, y, w, h, 8, 1, 0x58C0E8u, 0x3C9CCCu, 255);
    oct(c, x, y, w, h, 8, 2, 0x0A2C48u, 0x0A2C48u, 255);
    oct(c, x, y, w, h, 8, 3, 0x0E2238u, 0x143454u, 255);
    if (m == NULL || m->name == NULL) {
        return;
    }
    room = h - 62;
    if (m->front != NULL) {
        pw = m->front->w;
        phh = m->front->h;
        k = (w - 12) / pw < room / phh ? (w - 12) / pw : room / phh;
        k = k < 1 ? 1 : k > 3 ? 3 : k;
    }
    py = y + 6 + (room - phh * k) / 2;
    py = py < y + 4 ? y + 4 : py;
    if (room < phh) {
        py = y + 4 + room - phh;         /* its feet on the room's foot */
    }
    ui_ellipse(c, x + w / 2 - 24 * k - 8, py + phh * k - 7 * k - 2, 48 * k + 16, 9 * k + 4, R(0x081828u), R(0x2C6C9Cu),
               255);
    if (m->front != NULL) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + 3, y + 3, w - 6, h - 6);
        ui_mon_front_form_draw(c, (u16)m->species, (u8)m->form, m->gender, m->shiny, frame, x + (w - pw * k) / 2, py, pw * k,
                               phh * k);
        ui_pop(c, 0, 0, &saved);
    } else if (m->icon != NULL) {
        ui_image(c, x + (w - m->icon->w * 2) / 2, py + 16, m->icon, 2);
    }
    fy = y + h - 56;
    ui_fill(c, x + 8, fy, w - 16, 1, R(0x3C9CCCu), 255);
    nx = ui_text(c, x + 12, fy + 5, m->name, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_LARGE, 1);
    ui_gender(c, nx + 3, fy + 5, m->gender, UI_FONT_LARGE);
    if (m->level <= 0) {
        return;
    }
    snprintf(s, sizeof(s), "%s%d", ui_tr("Lv."), m->level);
    tw = ui_text_w(s, UI_FONT_LARGE);
    ui_text(c, x + w - 12 - tw, fy + 5, s, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_LARGE, 1);
    ui_type_tag(c, x + 12, fy + 22, 46, m->type1);
    if (m->type2 != m->type1) {
        ui_type_tag(c, x + 12 + 50, fy + 22, 46, m->type2);
    }
    snprintf(s, sizeof(s), "%d/%d", m->hp, m->maxhp);
    ui_text(c, x + w - 12 - ui_text_w(s, UI_FONT_SMALL), fy + 24, s, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_SMALL, 1);
    ui_text(c, x + 12, fy + 39, ui_tr("HP"), R(0x60F070u), (s32)R(0x105020u), UI_FONT_SMALL, 1);
    ui_bar(c, x + 28, fy + 41, w - 40, 6, m->hp, m->maxhp);
}

/* The DS's white window in its black frame. */
static void harmonia_party_prompt(EidosUiCtx *c, const EidosUiRect *r, const char *text)
{
    char fit[160];

    ui_fill(c, r->x, r->y, r->w, r->h, R(0x000000u), 255);
    ui_fill(c, r->x + 2, r->y + 2, r->w - 4, r->h - 4, R(0xFFFFFFu), 255);
    ui_fill(c, r->x + 2, r->y + r->h - 5, r->w - 4, 3, R(0xD0D0D8u), 255);
    ui_text(c, r->x + 10, r->y + ui_text_y(r->h, UI_FONT_LARGE),
            ui_text_fit(fit, sizeof fit, text, r->w - 18, UI_FONT_LARGE), R(0x404048u), (s32)R(0xB8B8C0u),
            UI_FONT_LARGE, 1);
}

/* The DS's menu button: slate with pointed ends in a double outline; the
 * chosen one deep blue in a white line. */
static void harmonia_party_menu_entry(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int sel,
                                      int across)
{
    (void)across;
    if (h < 20) {
        /* a cell of the turned plate */
        point_box(c, x, y, w, h, 3, 0, sel ? 0xFFFFFFu : 0x74748Cu, sel ? 0xB8E8FFu : 0x74748Cu, 255);
        point_box(c, x, y, w, h, 3, 1, sel ? 0x0A68A4u : 0x40405Au, sel ? 0x085080u : 0x30304Au, 255);
        ui_text(c, x + (w - ui_text_w(label, UI_FONT_SMALL)) / 2, y + ui_text_y(h, UI_FONT_SMALL), label, R(RX_WHITE),
                (s32)R(sel ? 0x043048u : 0x181820u), UI_FONT_SMALL, 1);
        return;
    }
    point_box(c, x, y, w, h, 5, 0, 0x181820u, 0x181820u, 255);
    point_box(c, x, y, w, h, 5, 1, sel ? 0xFFFFFFu : 0xA0A0B8u, sel ? 0xB8E8FFu : 0x74748Cu, 255);
    point_box(c, x, y, w, h, 5, 2, sel ? 0x0C4869u : 0x22222Eu, sel ? 0x0C4869u : 0x22222Eu, 255);
    point_box(c, x, y, w, h, 5, 3, sel ? 0x0A68A4u : 0x40405Au, sel ? 0x085080u : 0x30304Au, 255);
    ui_text(c, x + (w - ui_text_w(label, UI_FONT_LARGE)) / 2, y + ui_text_y(h, UI_FONT_LARGE), label, R(RX_WHITE),
            (s32)R(sel ? 0x043048u : 0x181820u),
            UI_FONT_LARGE, 1);
}


/* A Pokemon's row in a list (the X menu's party, the battle's): the party
 * screen's plate, small. */
static void harmonia_party_row(EidosUiCtx *c, int x, int y, int w, int slot, const char *name, int gender, int level,
                               int hp, int maxhp, const UiImage *icon, int selected)
{
    const int h = 30, cut = 4;
    int fainted = level > 0 && hp == 0, nx, tw, bw;
    char s[48];

    (void)slot;
    if (name == NULL) {
        oct(c, x, y, w, h, cut, 1, 0x16304Au, 0x16304Au, 150);
        oct(c, x, y, w, h, cut, 2, 0x10141Cu, 0x10141Cu, 200);
        return;
    }
    if (rx_tone_now() == rx_tone_green && !fainted) {
        /* in battle the DS's plates are green in a lime line */
        oct(c, x, y, w, h, cut, 0, 0x0C2810u, 0x0C2810u, 255);
        oct(c, x, y, w, h, cut, 1, selected ? 0xFFFFFFu : 0x9CF040u, selected ? 0xE0FFC0u : 0x6CC028u, 255);
        oct(c, x, y, w, h, cut, 2, 0x103818u, 0x103818u, 255);
        plate_body(c, x, y, w, h, cut, selected ? 0x48C850u : 0x2C7C38u, selected ? 0x2C9838u : 0x1C5828u, 255);
    } else {
    oct(c, x, y, w, h, cut, 0, selected ? 0x0C4869u : 0x082438u, selected ? 0x0C4869u : 0x082438u, 255);
    oct(c, x, y, w, h, cut, 1, selected ? 0xFFFFFFu : fainted ? 0xE89090u : 0x58C0E8u,
        selected ? 0xDCF4FFu : fainted ? 0xC06060u : 0x3C9CCCu, 255);
    oct(c, x, y, w, h, cut, 2, selected ? 0x0C5C8Cu : 0x0A2C48u, selected ? 0x0C5C8Cu : 0x0A2C48u, 255);
    if (fainted) {
        plate_body(c, x, y, w, h, cut, selected ? 0xF07070u : 0xA03C3Cu, selected ? 0xC84848u : 0x7A2828u, 255);
    } else {
        plate_body(c, x, y, w, h, cut, selected ? 0x28B8FFu : 0x1C6CA8u, selected ? 0x1480C8u : 0x124C80u, 255);
    }
    }
    if (icon != NULL) {
        ui_image(c, x + 5 + (30 - icon->w) / 2, y + (h - icon->h) / 2 - 1, icon, 1);
        /* what it holds, on the icon's feet (ui_party_row_held): the game's own mark */
        ui_held_mark_game(c, x + 5 + (30 - icon->w) / 2, y + (h - icon->h) / 2 - 1, ui_party_row_take_held());
    }
    {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + 38, y, w - 38 - 40, h);
        nx = ui_text(c, x + 38, y + 2, name, R(RX_WHITE), (s32)R(0x0A2018u), UI_FONT_LARGE, 1);
        ui_gender(c, nx + 3, y + 2, gender, UI_FONT_LARGE);
        ui_pop(c, 0, 0, &saved);
    }
    if (level <= 0) {
        return;
    }
    snprintf(s, sizeof(s), "%s%d", ui_tr("Lv."), level);
    tw = ui_text_w(s, UI_FONT_SMALL);
    ui_text(c, x + w - 8 - tw, y + 4, s, R(RX_WHITE), (s32)R(0x0A2018u), UI_FONT_SMALL, 1);
    snprintf(s, sizeof(s), "%d/%d", hp, maxhp);
    tw = ui_text_w(s, UI_FONT_SMALL);
    bw = w - 38 - tw - 14;
    ui_fill(c, x + 38, y + 20, bw, 5, R(0x202020u), 255);
    ui_fill(c, x + 39, y + 21, bw - 2, 3, R(0x484848u), 255);
    if (maxhp > 0 && hp > 0) {
        int fw = (bw - 2) * (hp > maxhp ? maxhp : hp) / maxhp;
        u32 hi = hp * 2 > maxhp ? 0x60F070u : hp * 5 > maxhp ? 0xF8D030u : 0xF85838u;
        u32 lo = hp * 2 > maxhp ? 0x18B828u : hp * 5 > maxhp ? 0xD09000u : 0xB02810u;

        fw = fw < 1 ? 1 : fw;
        ui_fill(c, x + 39, y + 21, fw, 2, R(hi), 255);
        ui_fill(c, x + 39, y + 23, fw, 1, R(lo), 255);
    }
    ui_text(c, x + w - 8 - tw, y + 17, s, R(RX_WHITE), (s32)R(0x0A2018u), UI_FONT_SMALL, 1);
}
/* [/party] */
/* [bag] */
/* ---------------------------------------------------------------- */
/* The Bag                                                           */
/* ---------------------------------------------------------------- */

/*
 * The DS's Bag made one screen: its crimson ground with the rows of small
 * diamonds and the darker bands at its head and foot; the pink card that
 * holds the item's picture and name, the description under it on the dark
 * red; the list's grey labels with pointed ends in a white line; the pocket
 * bar along the bottom, black as the DS's, the pocket shown a pink label.
 */
static void harmonia_bag_layout(UiBagLayout *l)
{
    int m = AT_LEAST(SX(12), 8), top = 32, bar = 24, lw = l->w * 40 / 100, i;
    int foot = l->h - bar - 8, pw = (l->w - 2 * m) / 5;

    l->frame.x = 0;
    l->frame.y = 0;
    l->frame.w = l->w;
    l->frame.h = l->h;
    l->detail.x = m;
    l->detail.y = top;
    l->detail.w = lw - m;
    l->detail.h = foot - top;
    l->list.x = lw + 14;
    l->list.y = top + 2;
    l->list.w = l->w - m - l->list.x;
    l->list.h = foot - l->list.y;
    l->rowh = (l->list.h - 5 * 2) / 6;
    l->rowh = l->rowh < 22 ? 22 : l->rowh > 30 ? 30 : l->rowh;
    for (i = 0; i < 5; i++) {
        l->pocket[i].x = m + i * pw;
        l->pocket[i].y = l->h - bar + 3;
        l->pocket[i].w = pw - 4;
        l->pocket[i].h = bar - 6;
    }
}

static void harmonia_bag_backdrop(EidosUiCtx *c, const UiBagLayout *l, const char *pocket)
{
    int x, y, bar = 24;

    ui_fill(c, 0, 0, l->w, l->h, R(0x8B1029u), 248);
    /* the diamonds: a small mark every 8, each row half a step along */
    for (y = 30; y < l->h - bar; y += 8) {
        for (x = ((y / 8) & 1) ? 4 : 0; x < l->w; x += 8) {
            ui_fill(c, x + 1, y, 1, 3, R(0x7A0C22u), 255);
            ui_fill(c, x, y + 1, 3, 1, R(0x7A0C22u), 255);
        }
    }
    /* the darker band at the head, its edge a row of points */
    ui_fill(c, 0, 0, l->w, 27, R(0x5A0820u), 255);
    for (x = 0; x < l->w; x += 8) {
        ui_fill(c, x + 2, 27, 4, 1, R(0x5A0820u), 255);
        ui_fill(c, x + 3, 28, 2, 1, R(0x5A0820u), 255);
    }
    ui_header(c, 0, 3, l->w, ui_tr("BAG"), pocket, "", UI_PINK);
    /* the pocket bar: the DS's black bar */
    ui_fill(c, 0, l->h - bar, l->w, bar, R(0x000000u), 255);
    ui_fill(c, 0, l->h - bar, l->w, 1, R(0x5A0820u), 255);
    ui_fill(c, 0, l->h - bar + 1, l->w, 1, R(0x292929u), 255);
    rx_tone(rx_tone_crimson);
}

static void harmonia_bag_pocket(EidosUiCtx *c, const EidosUiRect *r, int which, const char *name, int count,
                                int sel, int hover)
{
    int font = ui_text_w(name, UI_FONT_LARGE) <= r->w - 14 ? UI_FONT_LARGE : UI_FONT_SMALL;
    int tw = ui_text_w(name, font);

    (void)which;
    (void)count;
    if (sel) {
        point_box(c, r->x, r->y, r->w, r->h, 4, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
        point_box(c, r->x, r->y, r->w, r->h, 4, 1, 0xF87098u, 0xD83C68u, 255);
    } else if (hover) {
        point_box(c, r->x, r->y, r->w, r->h, 4, 0, 0x5A5A5Au, 0x5A5A5Au, 255);
        point_box(c, r->x, r->y, r->w, r->h, 4, 1, 0x303030u, 0x202020u, 255);
    }
    ui_text(c, r->x + (r->w - tw) / 2, r->y + ui_text_y(r->h, font), name, R(sel || hover ? 0xFFFFFFu : 0xB4B4B4u),
            (s32)R(sel ? 0x8B1029u : 0x292929u), font, 1);
}

/* A row: the DS's grey label, pointed at both ends, in a white line; the
 * chosen one lighter with the cursor's red line. */
static void harmonia_bag_row(EidosUiCtx *c, int x, int y, int w, int h, const UiImage *icon, const char *name,
                             int count, int sel, int hover)
{
    int ty = ui_text_y(h, UI_FONT_LARGE), tx = 12;
    EidosUiRect saved;
    char s[16];

    if (name == NULL) {
        point_box(c, x, y, w, h, 5, 1, 0x6E0C20u, 0x6E0C20u, 170);
        return;
    }
    if (sel) {
        /* the chosen row: light, in a white line inside a black one */
        point_box(c, x - 1, y - 1, w + 2, h + 2, 6, 0, 0x181818u, 0x181818u, 255);
        point_box(c, x, y, w, h, 5, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
        point_box(c, x, y, w, h, 5, 2, 0xF4F4F8u, 0xC4C4D0u, 255);
    } else {
        point_box(c, x, y, w, h, 5, 0, 0x5A0010u, 0x5A0010u, 255);
        point_box(c, x, y, w, h, 5, 1, 0xF0F0F0u, 0xC8C8C8u, 255);
        point_box(c, x, y, w, h, 5, 2, 0x484848u, 0x484848u, 255);
        point_box(c, x, y, w, h, 5, 3, hover ? 0xA4A4ACu : 0x84848Cu, hover ? 0x84848Cu : 0x6C6C74u, 255);
    }
    if (icon != NULL) {
        ui_image(c, x + 9, y + (h - icon->h) / 2, icon, 1);
        tx = 9 + icon->w + 4;
    }
    s[0] = '\0';
    if (count > 0) {
        snprintf(s, sizeof(s), "\xC3\x97%d", count);
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, x + tx, y, w - tx - 14 - ui_text_w(s, UI_FONT_LARGE), h);
    ui_text(c, x + tx, y + ty, name, R(sel ? 0x202020u : 0xFFFFFFu), (s32)R(sel ? 0xB4B4BCu : 0x404048u), UI_FONT_LARGE, 1);
    ui_pop(c, 0, 0, &saved);
    if (count > 0) {
        ui_text(c, x + w - 12 - ui_text_w(s, UI_FONT_LARGE), y + ty, s, R(sel ? 0x202020u : 0xFFFFFFu),
                (s32)R(sel ? 0xB4B4BCu : 0x404048u), UI_FONT_LARGE, 1);
    }
}

/* The item's pane: the DS's pink card behind the picture and the name, the
 * description on the dark red under it. */
static void harmonia_bag_detail_frame(EidosUiCtx *c, const EidosUiRect *r, int shown)
{
    int ch = 76, cx = r->x + r->w / 2;

    oct(c, r->x, r->y, r->w, ch, 4, 0, 0x5A0820u, 0x5A0820u, 255);
    oct(c, r->x, r->y, r->w, ch, 4, 1, 0xF87098u, 0xE04870u, 255);
    oct(c, r->x, r->y, r->w, ch, 4, 2, 0xEE527Bu, 0xEE527Bu, 255);
    if (shown) {
        /* the lighter square the DS sets the picture on */
        ui_fill(c, cx - 32, r->y + 5, 64, 50, R(0xF8A8BCu), 255);
        ui_fill(c, cx - 30, r->y + 7, 60, 46, R(0xF890A8u), 255);
    }
    oct(c, r->x, r->y + ch + 6, r->w, r->h - ch - 6, 4, 0, 0x5A0820u, 0x5A0820u, 225);
}
/* [/bag] */
/* [app] */
/* ---------------------------------------------------------------- */
/* A screen's ground and window                                      */
/* ---------------------------------------------------------------- */

/* A pane of the party's make: a dark body in a light line and a dark
 * outline, its corners cut. */
static void pane(EidosUiCtx *c, const EidosUiRect *r, u32 line, u32 top, u32 bot)
{
    oct(c, r->x, r->y, r->w, r->h, 8, 0, 0x06101Cu, 0x06101Cu, 255);
    oct(c, r->x, r->y, r->w, r->h, 8, 1, rx_mix(line, 0xFFFFFFu, 25, 100), line, 255);
    oct(c, r->x, r->y, r->w, r->h, 8, 2, 0x06101Cu, 0x06101Cu, 255);
    oct(c, r->x, r->y, r->w, r->h, 8, 3, top, bot, 255);
}

/* A screen of the device: its black bezel, the grey glass of the DS's
 * closed Pokedex, the graph paper coming on over it (lit 0..256). */
static void dex_glass(EidosUiCtx *c, const EidosUiRect *r, int lit, u32 paper, u32 grid, u32 line)
{
    int x, y, a = lit >= 256 ? 255 : lit * 255 / 256;

    ui_fill(c, r->x - 4, r->y - 4, r->w + 8, r->h + 8, R(0x141416u), 255);
    if (a < 255) {
        for (y = 0; y < r->h; y++) {
            ui_fill(c, r->x, r->y + y, r->w, 1, R(rx_mix(0xA6A6AAu, 0x58585Cu, y, r->h - 1)), 255);
        }
    }
    if (a > 0) {
        ui_fill(c, r->x, r->y, r->w, r->h, R(paper), a);
        for (y = r->y + 6; y < r->y + r->h; y += 8) {
            ui_fill(c, r->x, y, r->w, 1, R(grid), a);
        }
        for (x = r->x + 6; x < r->x + r->w; x += 8) {
            ui_fill(c, x, r->y, 1, r->h, R(grid), a);
        }
        ui_fill(c, r->x - 1, r->y - 1, r->w + 2, 1, R(line), a);
        ui_fill(c, r->x - 1, r->y + r->h, r->w + 2, 1, R(line), a);
        ui_fill(c, r->x - 1, r->y, 1, r->h, R(line), a);
        ui_fill(c, r->x + r->w, r->y, 1, r->h, R(line), a);
    }
}

/* The Pokedex as the DS's own device (its opening screen, lying in
 * landscape): the charcoal body, the red ball lid, the lower half sliding
 * out from under the upper with the green tab on its foot. */
static void harmonia_dex(EidosUiCtx *c, int open)
{
    const u32 ink = 0x1A1A1Cu, top = 0x6A6A70u, bot = 0x404046u;
    RxDex g;

    rx_dex_geom(c, open, &g);
    if (g.slide > 0) {
        int x = g.s2.x - 14, w = g.l_end - x, y = g.top + 3, h = g.hh - 6, tx = g.s2.x + g.sw * 62 / 100;

        ui_fill(c, tx, y + h - 2, 26, 5, R(ink), 255);
        ui_fill(c, tx + 1, y + h - 1, 24, 3, R(0x30B868u), 255);
        ui_fill(c, tx + 1, y + h - 1, 24, 1, R(0x7CE0A4u), 255);
        oct(c, x, y, w, h, 8, 0, ink, ink, 255);
        oct(c, x, y, w, h, 8, 2, rx_mix(top, 0x000000u, 12, 100), rx_mix(bot, 0x000000u, 12, 100), 255);
        dex_glass(c, &g.s2, g.lit, 0x08B47Bu, 0x008362u, 0x94EE18u);
    }
    oct(c, g.x0, g.top, g.u_end - g.x0, g.hh, 9, 0, ink, ink, 255);
    oct(c, g.x0, g.top, g.u_end - g.x0, g.hh, 9, 2, top, bot, 255);
    ui_fill(c, g.x0 + 12, g.top + 2, g.u_end - g.x0 - 24, 1, R(rx_mix(top, 0xFFFFFFu, 38, 100)), 255);
    if (g.slide > 0) {
        ui_fill(c, g.u_end, g.top + 9, 3, g.hh - 18, R(0x000000u), 80);     /* the upper half's shadow */
    }
    rx_dex_lid(c, &g, 0xEE4A22u, top, ink, 0x08B47Bu, 0x008362u, 0x94EE18u, 1, 9, 9);
    dex_glass(c, &g.s1, g.lit, 0x08B47Bu, 0x008362u, 0x94EE18u);
}

/* The Trainer Card's stage colours: green, purple, red, silver, gold, black. */
static const u32 k_card_stage[6] = { 0x58C058u, 0xA878E0u, 0xE85858u, 0xC8CCD8u, 0xF0C028u, 0x40404Cu };

/*
 * Each screen on the ground of its own DS screen, not in Kosmos's window
 * over the world: the summary, the options and the settings on the party's
 * dark grid; the Pokedex on its red; the shop on blue diamonds, as the Bag's
 * crimson; the save and the Trainer Card as a pane on the grid.
 */
/*
 * The Multiplayer screen's cards and its Start button, as the DS's Union
 * Room draws what can be chosen: a white slot in a dark frame with a light
 * shade along its foot; the chosen one cyan, as the Union Room lights it;
 * one the port cannot run yet a grey slot.
 */
static void harmonia_mp_part(EidosUiCtx *c, int kind, int x, int y, int w, int h, int lit, int hover, int on)
{
    u32 face = !on ? 0xB4B4BCu : lit ? 0x70D0F8u : hover ? 0xE8F4FCu : 0xF8F8F8u;
    u32 foot = !on ? 0xA0A0A8u : lit ? 0x48B0E0u : 0xD8D8E0u;

    (void)kind;
    ui_fill(c, x + 2, y + h, w - 2, 2, R(0x000000u), 70);
    ui_fill(c, x, y, w, h, R(0x30303Au), 255);
    ui_fill(c, x + 1, y + 1, w - 2, h - 2, R(face), 255);
    ui_fill(c, x + 1, y + h - 4, w - 2, 3, R(foot), 255);
    if (lit) {
        ui_fill(c, x + 2, y + 2, w - 4, 1, R(0xFFFFFFu), 255);   /* the white line of a lit slot */
    }
}

/* a sheet hanging from the top bar: the bar's black, its bevelled
 * foot, a grey line down its sides */
static int hf_sheet(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int x = frame->x, y = frame->y, fw = frame->w, fh = frame->h;

    ui_fill(c, x, y, fw, fh, R(0x181818u), 245);
    ui_fill(c, x, y, 1, fh, R(0x4A5262u), 255);
    ui_fill(c, x + fw - 1, y, 1, fh, R(0x4A5262u), 255);
    ui_fill(c, x, y + fh - 2, fw, 1, R(0x313139u), 255);
    ui_fill(c, x, y + fh - 1, fw, 1, R(0x4A5262u), 255);
    ui_fill(c, x, y + fh, fw, 1, R(0x7B8B9Cu), 255);
    ui_fill(c, x, y + fh + 1, fw, 2, R(0x000000u), 60);
    return 1;
}

/* a tile of a sheet: the bar's own button (a dark box in a grey
 * line), lighter under the pointer */
static int hf_sheet_tile(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int hot = p->lit, h2 = frame->h;

    ui_fill(c, frame->x, frame->y, frame->w, h2, R(0x101010u), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, h2 - 2, R(hot ? 0x7B8B9Cu : 0x4A5262u), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, h2 - 4, R(hot ? 0x3A3A44u : 0x24242Au), 255);
    return 1;
}

/* the DS's: the words alone over the scene, a soft shade behind */
static int hf_press_start(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w;
    int i;

    for (i = 0; i < frame->h; i++) {
        int d = i < frame->h - 1 - i ? i : frame->h - 1 - i;

        ui_fill(c, 0, frame->y + i, w, 1, R(0x000000u), d * 150 / (frame->h / 2));
    }
    return 1;
}

/* the battle Bag's pockets: a column, and the last items used as a list beside it */
/* The C-Gear's sheet: a list under the C-GEAR button, the three
 * channels one under the other, then the C-Gear's power and the
 * other buttons of its foot, in the bar's own look (its sheet and
 * its buttons). */
/* The C-Gear's rows: a sheet under the button, a tile a row. */
#define CG_W     74
#define CG_H     25
#define CG_PITCH 28
static int g_cg_x, g_cg_y;              /* the sheet's place */

static int harmonia_cgear_sheet(EidosUiCtx *c, int x, int y, int button_w, int rows)
{
    UiPart sheet = { { x, y, CG_W + 12, rows * CG_PITCH + 6 }, 0, 0, 0, 0 };

    (void)button_w;
    if (sheet.r.x + sheet.r.w > c->canvas->w - 4) {
        sheet.r.x = c->canvas->w - 4 - sheet.r.w;
    }
    g_cg_x = sheet.r.x;
    g_cg_y = sheet.r.y;
    (void)hf_sheet(c, &sheet);
    return 0;
}

static void harmonia_cgear_row_rect(EidosUiCtx *c, int row, EidosUiRect *r)
{
    (void)c;
    *r = ui_rect(g_cg_x + 6, g_cg_y + 4 + row * CG_PITCH, CG_W, CG_H);
}

static int harmonia_cgear_row(EidosUiCtx *c, int row, int hover, u32 colour, int state, UiPart *out)
{
    UiPart tile = { { 0, 0, 0, 0 }, hover, 0, 0, 0 };

    (void)colour;
    (void)state;
    harmonia_cgear_row_rect(c, row, &tile.r);
    out->r = ui_rect(tile.r.x + 11, tile.r.y + 2, 0, 0);
    out->light = 0;
    (void)hf_sheet_tile(c, &tile);
    return 0;
}

/* the DS's badge case: dark olive in a pale line */
static int hf_card_case(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x181810u), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, frame->h - 2, R(0x8C8C6Cu), 255);
    rx_slab(c, frame->y, frame->h, (frame->x + 2) * FP, (frame->x + 2) * FP, (frame->x + frame->w - 2) * FP,
            (frame->x + frame->w - 2) * FP, 2, frame->h - 2, 0, 0, 0x4A4A30u, 0x343420u, 255);
    ui_fill(c, frame->x + frame->w / 2, frame->y + 2, 1, frame->h - 4, R(0x8C8C6Cu), 255);
    return 1;
}

/* an item obtained: the DS's white window in its dark frame, a teal
 * rule along its foot; ink letters (the answer 1) */
static int hf_item_card(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    oct(c, frame->x - 1, frame->y - 1, frame->w + 2, frame->h + 2, 5, 0, 0x202020u, 0x202020u, 255);
    oct(c, frame->x - 1, frame->y - 1, frame->w + 2, frame->h + 2, 5, 1, 0x6C6C74u, 0x6C6C74u, 255);
    oct(c, frame->x - 1, frame->y - 1, frame->w + 2, frame->h + 2, 5, 2, 0xFFFFFFu, 0xE4E4ECu, 255);
    ui_fill(c, frame->x + 36, frame->y + frame->h - 5, frame->w - 44, 1, R(0x18CDACu), 255);
    p->light = 1;
    return 1;
}

/* the picture's cell: the DS's grey square */
static int hf_item_well(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x505058u), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, frame->h - 2, R(0xC4C4CCu), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, 1, R(0xFFFFFFu), 255);
    return 1;
}

/* The DS's two screens for the chosen Pokemon on one.  The upper
 * screen (the stage) is a column down the left edge, as wide as the
 * room beside the ball; the lower screen's pieces keep their places
 * round the ball: the question under it, the answers at its right. */
/* The choice of the starter. */
static int g_stage_foot;                /* the stage's: where the Pokemon's feet are */

static int starter_wall(const EidosUiCtx *c)    /* the stage's width, to the ball's glow */
{
    return ui_clamp(c->canvas->w / 2 - 132, 104, 190);
}

static void harmonia_starter_stage(EidosUiCtx *c, UiStarterStage *s)
{
    /* the ground in the colour of the Pokemon's first type, as on
     * the DS (orange, green, blue), paler at the top; the DS's beam of light
     * from above, its pool at the feet; the screen's dark edge */
    u32 rgb = s->rgb, lit = rx_mix(rgb, 0xFFF4A0u, 62, 100);
    int pw = s->pic_w > 0 ? s->pic_w : 64, ph = s->pic_h > 0 ? s->pic_h : 64, k = 4;
    const int h = c->canvas->h - ui_bar_h(c), foot = h - 84, W = starter_wall(c), cx = W / 2;

    g_stage_foot = foot;
    /* the DS's share of the screen: the largest whole size that
     * stays in the column and under half the height */
    while (k > 1 && (pw * k > W - 36 || ph * k > h / 2)) {
        k--;
    }
    rx_slab(c, 0, h, 0, 0, W * FP, W * FP, 0, h, 0, 0, rx_mix(rgb, 0xFFFFFFu, 14, 100),
            rx_mix(rgb, 0x000000u, 16, 100), 255);
    rx_slab(c, 0, foot, (cx - W / 8) * FP, (cx - W / 3) * FP, (cx + W / 8) * FP, (cx + W / 3) * FP, 0, foot, 0, 0,
            lit, lit, 150);
    ui_ellipse(c, cx - W * 3 / 8, foot - 15, W * 3 / 4, 30, R(lit), UI_NONE, 140);
    ui_fill(c, W, 0, 2, h, R(0x18181Cu), 255);
    ui_fill(c, W + 2, 0, 1, h, R(0xFFFFFFu), 70);
    s->x = cx;
    s->foot = foot;
    s->scale = k;
}

static void harmonia_starter_caption(EidosUiCtx *c, const char *line1, const char *line2, const char *name)
{
    /* the DS's caption: a dark band across the stage under the feet,
     * its two lines centred in white, a pale line under it */
    const int W = starter_wall(c), cx = W / 2;
    int y0 = g_stage_foot + 6, bh = 52;

    ui_fill(c, 0, y0, W, bh, R(0x000000u), 125);
    ui_fill(c, 0, y0 + bh, W, 2, R(0xFFFFFFu), 70);
    if (line1[0] != '\0' && ui_text_w(line1, UI_FONT_LARGE) <= W - 8 && ui_text_w(line2, UI_FONT_LARGE) <= W - 8) {
        ui_text(c, cx - ui_text_w(line1, UI_FONT_LARGE) / 2, y0 + 8, line1, R(0xF8F8F8u), (s32)R(0x282828u),
                UI_FONT_LARGE, 1);
        ui_text(c, cx - ui_text_w(line2, UI_FONT_LARGE) / 2, y0 + 28, line2, R(0xF8F8F8u), (s32)R(0x282828u),
                UI_FONT_LARGE, 1);
    } else {
        ui_text(c, cx - ui_text_w(name, UI_FONT_LARGE) / 2, y0 + ui_text_y(bh, UI_FONT_LARGE), name, R(0xF8F8F8u),
                (s32)R(0x282828u), UI_FONT_LARGE, 1);
    }
}

static int harmonia_starter_ask(EidosUiCtx *c, const char *q, int over_case)
{
    /* the DS's question: bare white letters under the ball, on the
     * dark foot the DS lays over the scene (no window) */
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c), W = starter_wall(c);
    int tw = ui_text_w(q, UI_FONT_LARGE), tx = w / 2 - tw / 2, i;

    if (over_case) {
        /* over the case: the DS's line on the case's dark front */
        if (tw > w - 40) {
            return 0;
        }
        ui_text(c, tx, h - 31, q, R(0xF8F8F8u), (s32)R(0x101010u), UI_FONT_LARGE, 1);
        return 1;
    }
    for (i = 0; i < 64; i++) {
        ui_fill(c, W + 3, h - 64 + i, w - W - 3, 1, R(0x000000u), i * 3);
    }
    if (tx < W + 12) {
        tx = W + 12;
    }
    ui_text(c, tx, h - 31, q, R(0xF8F8F8u), (s32)R(0x101010u), UI_FONT_LARGE, 1);
    return 1;
}

static void harmonia_starter_answer_rect(EidosUiCtx *c, int n, EidosUiRect *r)
{
    /* the DS's two buttons: stacked at the right of the ball, their foot on
     * the question's ground */
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c), bw = 112, bh = 26;

    *r = ui_rect(w - 12 - bw, h - 56 - 4 - 2 * bh - 4 + n * (bh + 4), bw, bh);
}

static void harmonia_starter_answer(EidosUiCtx *c, const EidosUiRect *r, const char *label, int lit)
{
    /* the DS's task button: navy with pointed ends in a steel line,
     * the chosen one bright blue; the word at its left in white */
    int hot = lit, h2 = r->h;

    oct(c, r->x, r->y, r->w, h2, 9, 0, 0x0C1428u, 0x0C1428u, 255);
    oct(c, r->x, r->y, r->w, h2, 9, 1, hot ? 0xB0DCF8u : 0x7088B8u, hot ? 0x68B0E8u : 0x485C88u, 255);
    oct(c, r->x, r->y, r->w, h2, 9, 2, hot ? 0x2C80C8u : 0x2A3654u, hot ? 0x185C9Cu : 0x1A2238u, 255);
    ui_text(c, r->x + 18, r->y + ui_text_y(h2, UI_FONT_LARGE), label, R(0xF8F8F8u),
            (s32)R(0x0C1428u), UI_FONT_LARGE, 1);
}

/* the chosen Pokemon's box: the DS's white window in its dark
 * rounded frame, a grey rule over the name; ink letters (answer 1) */
static int hf_starter_pic(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    oct(c, frame->x, frame->y, frame->w, frame->h, 5, 0, 0x41414Au, 0x41414Au, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 5, 1, 0xC5C5CDu, 0xC5C5CDu, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 5, 2, 0xFFFFFFu, 0xF0F0F6u, 255);
    ui_fill(c, frame->x + 6, frame->y + frame->h - 28, frame->w - 12, 1, R(0xC5C5CDu), 255);
    p->light = 1;
    return 1;
}

/* the DS's screen for a caught Pokemon: a dark teal ground with a
 * fine grid (its name entry's), the Pokemon in a teal light */
static int hf_catch_ground(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c);
    int cx = frame->x + frame->w / 2, cy = frame->y + frame->h / 2, r = frame->w * 62 / 100, x, y, i;

    ui_fill(c, 0, 0, w, h, R(0x0C3440u), 255);
    for (y = 6; y < h; y += 8) {
        ui_fill(c, 0, y, w, 1, R(0x124450u), 255);
    }
    for (x = 6; x < w; x += 8) {
        ui_fill(c, x, 0, 1, h, R(0x124450u), 255);
    }
    for (i = 0; i < 6; i++) {
        int rr = r - i * r / 7;

        ui_ellipse(c, cx - rr, cy - rr, 2 * rr, 2 * rr, R(rx_mix(0x10A088u, 0x58F0D0u, i, 5)), UI_NONE, 255);
    }
    return 1;
}

/* a target: the DS battle cursor's red brackets when chosen (the
 * ones round FIGHT on the DS's own command screen), thin white ones
 * on the others that can be chosen */
static int hf_target_mark(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int sel = p->lit, h2 = frame->h, x = frame->x, y = frame->y, fw = frame->w;
    int n = sel ? 12 : 7, t = sel ? 3 : 1, i;
    u32 col = sel ? 0xF83858u : 0xFFFFFFu;

    for (i = 0; i < 4; i++) {
        int cx = (i & 1) ? x + fw : x, cy = (i & 2) ? y + h2 : y;
        int dx = (i & 1) ? -1 : 1, dy = (i & 2) ? -1 : 1;

        if (sel) {
            ui_fill(c, dx > 0 ? cx - 1 : cx - n - 1, dy > 0 ? cy - 1 : cy - t - 1, n + 2, t + 2, R(0x181818u), 255);
            ui_fill(c, dx > 0 ? cx - 1 : cx - t - 1, dy > 0 ? cy - 1 : cy - n - 1, t + 2, n + 2, R(0x181818u), 255);
        }
        ui_fill(c, dx > 0 ? cx : cx - n, dy > 0 ? cy : cy - t, n, t, R(col), sel ? 255 : 150);
        ui_fill(c, dx > 0 ? cx : cx - t, dy > 0 ? cy : cy - n, t, n, R(col), sel ? 255 : 150);
        if (sel) {
            ui_fill(c, dx > 0 ? cx : cx - n, dy > 0 ? cy : cy - 1, n, 1, R(0xFFB8C8u), 255);
        }
    }
    return 1;
}

/* the DS's level-up window: white in a dark frame, over the plate;
 * ink letters (the answer 1) */
static int hf_levelup(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x202020u), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, frame->h - 2, R(0x6C6C74u), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0xF8F8F8u), 255);
    ui_fill(c, frame->x + 2, frame->y + frame->h - 5, frame->w - 4, 3, R(0xD8D8E0u), 255);
    p->light = 1;
    return 1;
}

/* the trade's two Pokemon: one of the party's blue plates, split
 * down its middle */
static int hf_trade_head(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 0, 0x082438u, 0x082438u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 1, 0xFFFFFFu, 0xDCF4FFu, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 2, 0x18A0E8u, 0x0C68B0u, 255);
    ui_fill(c, frame->x + frame->w / 2 - 14, frame->y + 3, 28, frame->h - 6, R(0x0A4C84u), 255);
    return 1;
}

/* the DS's Union Room screens: grey paper with a fine dot in a dark
 * frame, white slots; the port's Multiplayer screen is the same
 * family (players gathering to play together) */
static int hf_union_trade(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int x, y;

    ui_fill(c, frame->x + 3, frame->y + frame->h, frame->w - 3, 3, R(0x000000u), 90);
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x30303Au), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0x8C8C94u), 255);
    for (y = frame->y + 4; y < frame->y + frame->h - 3; y += 4) {
        for (x = frame->x + 4 + ((y / 4) & 1) * 2; x < frame->x + frame->w - 3; x += 4) {
            ui_fill(c, x, y, 1, 1, R(0x9C9CA4u), 255);
        }
    }
    rx_paper(1);
    return 1;
}

/* the DS's move screens: the summary's ruled paper in a dark frame */
static int hf_relearn(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int y;

    ui_fill(c, frame->x + 3, frame->y + frame->h, frame->w - 3, 3, R(0x000000u), 90);
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x30303Au), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0xD4D4D8u), 255);
    for (y = frame->y + 8; y < frame->y + frame->h - 3; y += 8) {
        ui_fill(c, frame->x + 2, y, frame->w - 4, 1, R(0xC4C4CCu), 255);
    }
    rx_paper(1);
    return 1;
}

/* the picked row turned over for its choices: a dark plate in the
 * row's shape, in a white line */
static int hf_bag_menu_row(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    point_box(c, frame->x, frame->y, frame->w, frame->h, 5, 0, 0xF81038u, 0xF81038u, 255);
    point_box(c, frame->x, frame->y, frame->w, frame->h, 5, 1, 0xFFFFFFu, 0xE0E0E0u, 255);
    point_box(c, frame->x, frame->y, frame->w, frame->h, 5, 2, 0x26262Eu, 0x1A1A22u, 255);
    return 1;
}

/* the lid shows the counts (frame: seen, own, the share owned) */
/* the DS's black head over the paper, a lime line under it */
static int hf_dex_head(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y, frame->w, 24, R(0x181818u), 255);
    ui_fill(c, frame->x, frame->y + 24, frame->w, 1, R(0x94EE18u), 255);
    return 1;
}

/* the first screen: a black head for the name, the DS's grey band
 * across the paper where the Pokemon stands */
static int hf_dex_panel(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int ph = frame->h - 100;

    ui_fill(c, frame->x, frame->y, frame->w, 54, R(0x181818u), 255);
    ui_fill(c, frame->x, frame->y + 54, frame->w, 1, R(0x94EE18u), 255);
    ui_fill(c, frame->x, frame->y + 56 + ph * 38 / 100, frame->w, ph * 50 / 100, R(0x52525Au), 235);
    ui_fill(c, frame->x, frame->y + 56 + ph * 38 / 100, frame->w, 1, R(0x303034u), 255);
    ui_fill(c, frame->x, frame->y + 56 + ph * 88 / 100, frame->w, 1, R(0x303034u), 255);
    return 1;
}

/* a page of the DS's entry as a box: a black head with the page's
 * hatch, its body the page's own paper (INFO's is the dark band the
 * DS writes the text on) */
static int hf_dex_sect(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    u32 paper = 0x303034u, grid = 0x303034u, mark = 0x94EE18u;
    int x = frame->x, y = frame->y, w = frame->w, h = frame->h, i;

    if (app[9] == 'a') {
        /* the map stands on black in the page's orange line */
        ui_fill(c, x - 1, y - 1, w + 2, h + 2, R(0x101010u), 255);
        ui_fill(c, x, y + 13, w, h - 13, R(0xF8A018u), 255);
        ui_fill(c, x + 1, y + 14, w - 2, h - 15, R(0x181818u), 255);
        for (i = 0; i < 3; i++) {
            rx_slab(c, y + 2, 9, (x + 6 + i * 4) * FP, (x + 2 + i * 4) * FP, (x + 8 + i * 4) * FP, (x + 4 + i * 4) * FP,
                    0, 9, 0, 0, 0xF8A018u, 0xF8A018u, 255);
        }
        ui_fill(c, x, y, w, 13, R(0x181818u), 255);
        for (i = 0; i < 3; i++) {
            rx_slab(c, y + 2, 9, (x + 6 + i * 4) * FP, (x + 2 + i * 4) * FP, (x + 8 + i * 4) * FP, (x + 4 + i * 4) * FP,
                    0, 9, 0, 0, 0xF8A018u, 0xF8A018u, 255);
        }
        return 1;
    } else if (app[9] == 'c') {
        paper = 0xA868F0u; grid = 0x8C4CD8u; mark = 0xB888FFu;
    } else if (app[9] == 'f') {
        paper = 0x28A0F0u; grid = 0x1484D0u; mark = 0x58C0FFu;
    }
    ui_fill(c, x - 1, y - 1, w + 2, h + 2, R(0x101010u), 255);
    ui_fill(c, x, y, w, 13, R(0x181818u), 255);
    ui_fill(c, x, y + 13, w, h - 13, R(paper), 255);
    if (grid != paper) {
        for (i = y + 13 + 6; i < y + h; i += 8) {
            ui_fill(c, x, i, w, 1, R(grid), 255);
        }
        for (i = x + 6; i < x + w; i += 8) {
            ui_fill(c, i, y + 13, 1, h - 13, R(grid), 255);
        }
    }
    for (i = 0; i < 3; i++) {
        rx_slab(c, y + 2, 9, (x + 6 + i * 4) * FP, (x + 2 + i * 4) * FP, (x + 8 + i * 4) * FP, (x + 4 + i * 4) * FP, 0,
                9, 0, 0, mark, mark, 255);
    }
    ui_fill(c, x, y + 13, w, 1, R(mark), 255);
    return 1;
}

/* the DS's row: a black bar, its left end pointed, in a lime line;
 * the chosen one the lid's orange in a white line */
static int hf_dex_row(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int sel = strcmp(app, "dex-row-sel") == 0, hot = strcmp(app, "dex-row-hot") == 0;
    u32 line = sel ? 0xFFFFFFu : hot ? 0xD5FF7Bu : 0x94EE18u;
    u32 top = sel ? 0xF07038u : hot ? 0x303030u : 0x202020u, bot = sel ? 0xC84818u : 0x181818u;
    int x = frame->x, y = frame->y, w = frame->w, h = frame->h, tip = h / 4;

    point_box(c, x, y, w, h, tip, 0, 0x101010u, 0x101010u, 255);
    ui_fill(c, x + w - tip - 2, y, tip + 2, h, R(0x101010u), 255);
    point_box(c, x, y, w, h, tip, 1, line, line, 255);
    ui_fill(c, x + w - tip - 2, y + 1, tip + 1, h - 2, R(line), 255);
    point_box(c, x, y, w, h, tip, 2, top, bot, 255);
    rx_slab(c, y + 2, h - 4, (x + w - tip - 4) * FP, (x + w - tip - 4) * FP, (x + w - 2) * FP, (x + w - 2) * FP, 0,
            h - 4, 0, 0, top, bot, 255);
    return 1;
}

/* the DS's summary: light ruled paper, a dark band leaning across
 * its right, where the Pokemon stands */
static int hf_summary(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c);
    int y;

    ui_fill(c, 0, 0, w, h, R(0xD4D4D8u), 250);
    for (y = 6; y < h; y += 8) {
        ui_fill(c, 0, y, w, 1, R(0xC4C4CCu), 255);
    }
    /* the DS's grey band, slanted, a teal line along its edge */
    rx_slab(c, 0, h, (w * 62 / 100 + h / 4) * FP, (w * 62 / 100 - h / 4) * FP, (w + h) * FP, (w + h) * FP, 0, h,
            0, 0, 0x52525Au, 0x3A3A44u, 255);
    rx_slab(c, 0, h, (w * 62 / 100 + h / 4) * FP, (w * 62 / 100 - h / 4) * FP, (w * 62 / 100 + h / 4 + 2) * FP,
            (w * 62 / 100 - h / 4 + 2) * FP, 0, h, 0, 0, 0x18CDACu, 0x10AC9Cu, 255);
    rx_slab(c, 0, h, (w * 62 / 100 + h / 4 - 6) * FP, (w * 62 / 100 - h / 4 - 6) * FP,
            (w * 62 / 100 + h / 4 - 3) * FP, (w * 62 / 100 - h / 4 - 3) * FP, 0, h, 0, 0, 0x292929u, 0x292929u, 255);
    {
        /* the DS's checker on the band */
        int cx, cy2;

        for (cy2 = 0; cy2 < h; cy2 += 8) {
            int edge = w * 62 / 100 + h / 4 - cy2 / 2 + 3;

            for (cx = (edge + 7) / 8 * 8; cx < w; cx += 8) {
                if (((cx / 8) + (cy2 / 8)) & 1) {
                    ui_fill(c, cx, cy2, 8, 8, R(0xFFFFFFu), 13);
                } else {
                    ui_fill(c, cx, cy2, 8, 8, R(0x000000u), 16);
                }
            }
        }
    }
    rx_paper(1);
    frame->x = -4;
    frame->y = -1;
    frame->w = w + 8;
    frame->h = h + 1;
    return 1;
}

/* the DS's upper screen: a white plate in a dark line on the paper,
 * a darker band where the Pokemon stands */
static int hf_pc_detail(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x30303Au), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, frame->h - 2, R(0xF8F8F8u), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0xE4E4E8u), 255);
    ui_fill(c, frame->x + 2, frame->y + 26, frame->w - 4, frame->h * 40 / 100, R(0xC8C8D0u), 255);
    ui_fill(c, frame->x + 2, frame->y + 25, frame->w - 4, 1, R(0x9C9CA4u), 255);
    return 1;
}

/* the DS's cell: a white shape with cut corners on the wallpaper */
static int hf_pc_cell(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int hot = p->lit, ph = frame->h;

    oct(c, frame->x, frame->y, frame->w, ph, frame->w / 4, 0, hot ? 0xF85838u : 0x4C8C3Cu, hot ? 0xF85838u : 0x4C8C3Cu,
        255);
    oct(c, frame->x, frame->y, frame->w, ph, frame->w / 4, 1, 0xFFFFFFu, 0xE8F0E4u, 255);
    return 1;
}

/* the box: the DS's green wallpaper in a dark frame */
static int hf_pc_box(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int x, y;

    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x30303Au), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, frame->h - 2, R(0xF0F0F0u), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0x8CC870u), 255);
    for (y = frame->y + 2; y < frame->y + frame->h - 2; y += 4) {
        for (x = frame->x + 2 + ((y / 4) & 1) * 4; x < frame->x + frame->w - 4; x += 8) {
            ui_fill(c, x, y, 2, 2, R(0x7CB860u), 255);
        }
    }
    return 1;
}

/* the DS's PC: grey paper with a fine dot */
static int hf_pc(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    const int w = c->canvas->w, h = c->canvas->h - ui_bar_h(c);
    int x, y;

    (void)frame;
    ui_fill(c, 0, 0, w, h, R(0x8C8C94u), 250);
    for (y = 2; y < h; y += 4) {
        for (x = 2 + ((y / 4) & 1) * 2; x < w; x += 4) {
            ui_fill(c, x, y, 1, 1, R(0x9C9CA4u), 255);
        }
    }
    rx_paper(1);
    return 1;
}

/* the DS's Pokedex, the device itself (frame->x: how far open) */
static void harmonia_dex_device(EidosUiCtx *c, int open)
{
    static const u32 dex[6] = { 0x838383u, 0x202020u, 0x181818u, 0xFFFFFFu, 0xF07038u, 0xC84818u };

    harmonia_dex(c, open);
    rx_tone(dex);
    rx_accent(0xF07038u);
}

static int hf_shop(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    pane(c, frame, 0x58B0F0u, 0x0A2C50u, 0x0E3C68u);
    rx_tone(rx_tone_blue);
    return 1;
}

/* the DS's name entry: a teal grid, the keys dark with a teal line */
static int hf_namein(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    static const u32 teal[6] = { 0x2CA0A0u, 0x0E3040u, 0x08222Eu, 0xFFFFFFu, 0x24C0C0u, 0x108C8Cu };

    pane(c, frame, 0x2CA0A0u, 0x08202Cu, 0x0C2C3Cu);
    rx_tone(teal);
    return 1;
}

/* the DS's report: white ruled paper in a dark frame, the world
 * still in view behind it */
static int hf_save(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int y;

    ui_fill(c, frame->x + 3, frame->y + frame->h, frame->w - 3, 3, R(0x000000u), 90);
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x30303Au), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0xF8F8F8u), 255);
    ui_fill(c, frame->x + 3, frame->y + 3, frame->w - 6, frame->h - 6, R(0xECECF0u), 255);
    for (y = frame->y + 30; y < frame->y + frame->h - 6; y += 12) {
        ui_fill(c, frame->x + 8, y, frame->w - 16, 1, R(0xD0D0D8u), 255);
    }
    rx_paper(1);
    return 1;
}

/* the DS's Mystery Gift: bright cyan bands of light, a grey glass
 * panel, the entries grey pills in a white line (chosen: pink) */
static int hf_mystery(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    static const u32 gift[6] = { 0xE8E8F0u, 0x68787Cu, 0x566468u, 0xFF48B0u, 0x7C8C90u, 0x66767Au };
    int x;

    (void)x;
    ui_fill(c, frame->x, frame->y, frame->w, frame->h, R(0x202428u), 255);
    ui_fill(c, frame->x + 1, frame->y + 1, frame->w - 2, frame->h - 2, R(0x8C9CA0u), 255);
    ui_fill(c, frame->x + 2, frame->y + 2, frame->w - 4, frame->h - 4, R(0x48565Au), 255);
    rx_tone(gift);
    rx_accent(0xFF48B0u);
    return 1;
}

/* the DS's battle Bag: dark red over a silver foot, the pockets
 * dark dotted tiles in a gold line */
static int hf_battle_bag(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    static const u32 gold[6] = { 0xF0C020u, 0x3C3C3Cu, 0x202020u, 0xFFFFFFu, 0x6C5C20u, 0x4C4010u };
    int y;

    (void)y;
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 0, 0x181008u, 0x181008u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 1, 0xF0C020u, 0xB08810u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 2, 0x181008u, 0x181008u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 3, 0x2C2C2Cu, 0x181818u, 255);
    rx_tone(gold);
    rx_accent(0xF0C020u);
    return 1;
}

/* the DS's rows: the words on the plate over a white rule */
static int hf_card_row(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    ui_fill(c, frame->x, frame->y + frame->h - 2, frame->w, 1, R(0xFFFFFFu), 230);
    ui_fill(c, frame->x, frame->y + frame->h - 1, frame->w, 1, R(0x000000u), 50);
    return 1;
}

/* the DS's card: a bright plate in its stage's colour, a darker
 * frame, the Poke Ball's rings pale across it */
static int hf_card(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    u32 col = k_card_stage[ui_card_stage(app)];
    int cx = frame->x + frame->w * 42 / 100, cy = frame->y + frame->h * 55 / 100, r, i;
    EidosUiRect saved;

    ui_fill(c, frame->x + 3, frame->y + frame->h, frame->w - 3, 3, R(0x000000u), 90);
    oct(c, frame->x, frame->y, frame->w, frame->h, 6, 0, 0x202020u, 0x202020u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 6, 1, rx_mix(col, 0x000000u, 45, 100),
        rx_mix(col, 0x000000u, 55, 100), 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 6, 3, rx_mix(col, 0xFFFFFFu, 55, 100),
        rx_mix(col, 0xFFFFFFu, 55, 100), 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 6, 4, rx_mix(col, 0xFFFFFFu, 12, 100), col, 255);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, frame->x + 5, frame->y + 5, frame->w - 10, frame->h - 10);
    for (i = 0; i < 4; i++) {
        r = frame->h * (95 - i * 22) / 100;
        ui_ellipse(c, cx - r, cy - r, 2 * r, 2 * r, R(i & 1 ? col : rx_mix(col, 0xFFFFFFu, 28, 100)), UI_NONE, 255);
    }
    ui_fill(c, frame->x + 5, cy - 4, cx - frame->x, 8, R(col), 255);
    ui_pop(c, 0, 0, &saved);
    rx_accent(rx_mix(col, 0x000000u, 35, 100));
    rx_paper(ui_card_stage(app) != 5 && ui_card_stage(app) != 1 && ui_card_stage(app) != 2);
    rx_accent(rx_mix(col, 0x000000u, 35, 100));
    return 1;
}

/* the DS's options: black with a field of green crosses; the boxes
 * purple in a cyan line, the chosen row blue in a white one */
static int hf_options(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    static const u32 opt[6] = { 0x41DEFFu, 0x393162u, 0x312952u, 0xFFFFFFu, 0x0884C8u, 0x0073B4u };
    int x, y;

    oct(c, frame->x, frame->y, frame->w, frame->h, 5, 0, 0x000000u, 0x000000u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 5, 1, 0x41DEFFu, 0x20948Bu, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 5, 2, 0x000000u, 0x000000u, 255);
    /* the crosses, under the title bar */
    for (y = frame->y + 38; y < frame->y + frame->h - 4; y += 16) {
        for (x = frame->x + 10; x < frame->x + frame->w - 4; x += 16) {
            ui_fill(c, x - 3, y, 7, 1, R(0x183931u), 255);
            ui_fill(c, x, y - 3, 1, 7, R(0x183931u), 255);
            ui_fill(c, x - 1, y, 3, 1, R(0x20948Bu), 255);
            ui_fill(c, x, y - 1, 1, 3, R(0x20948Bu), 255);
        }
    }
    rx_tone(opt);
    return 1;
}

/* the DS's forget-a-move: its move page is grey-blue ruled paper
 * (0x39414A, rules 0x525A62) under a black header.  The window in
 * that grey-blue, its rows in a silver line (the user's choice of
 * three, 2026-11-11: not the battle party's green).  The title's
 * tab keeps the header's own pink: a grey accent leaves it, and it
 * is the pink of the DS's cursor on this screen. */
static int hf_battle_forget(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    static const u32 silver[6] = { 0xB4BCC8u, 0x525A62u, 0x39414Au, 0xFFFFFFu, 0x7C8894u, 0x5C6874u };

    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 0, 0x101418u, 0x101418u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 1, 0xDEE2EAu, 0x9CA4ACu, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 2, 0x101418u, 0x101418u, 255);
    oct(c, frame->x, frame->y, frame->w, frame->h, 8, 3, 0x39414Au, 0x24282Eu, 255);
    rx_tone(silver);
    rx_accent(0x9CA4ACu);
    return 1;
}

/* the DS's battle party: black with a faint grid, green plates */
static int hf_battle_party(EidosUiCtx *c, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    pane(c, frame, 0x9CF040u, 0x101810u, 0x182818u);
    rx_tone(rx_tone_green);
    rx_accent(0x9CF040u);
    return 1;
}

/* The summary's card: the Pokemon stands on the band, in no box. */
static int hf_summary_card(EidosUiCtx *c, UiPart *p)
{
    (void)c;
    (void)p;
    return 1;
}

/* The pieces by name and what draws each, as app_frame (theme.h); no function: the plain piece is right. */
static const UiAppFrameRow k_frame[] = {
    { "press-start",   0, hf_press_start, NULL },
    { "tile-strip",    0, NULL, NULL },   /* a square tile: the plain strip */
    { "style-flag",    0, NULL, NULL },   /* the title menu's flag: the menu's own box (the screen draws it through the panel) */
    { "sheet",         0, hf_sheet, NULL },
    { "sheet-tile",    0, hf_sheet_tile, NULL },
    { "bar-button",    0, NULL, NULL },
    { "card-case",     0, hf_card_case, NULL },
    { "item-card",     0, hf_item_card, NULL },
    { "item-well",     0, hf_item_well, NULL },
    { "starter-pic",   0, hf_starter_pic, NULL },
    { "catch-ground",  0, hf_catch_ground, NULL },
    { "target-mark",   0, hf_target_mark, NULL },
    { "levelup",       0, hf_levelup, NULL },
    { "trade-head",    0, hf_trade_head, NULL },
    { "union-trade",   0, hf_union_trade, NULL },
    { "union-lobby",   0, hf_union_trade, NULL },
    { "union-draw",    0, hf_union_trade, NULL },
    { "multiplayer",   0, hf_union_trade, NULL },
    { "relearn",       0, hf_relearn, NULL },
    { "relearn-list",  0, hf_relearn, NULL },
    { "save-pic",      0, NULL, NULL },   /* the DS's report has no picture */
    { "bag-menu-row",  0, hf_bag_menu_row, NULL },
    { "dex-head",      0, hf_dex_head, NULL },
    { "dex-panel",     0, hf_dex_panel, NULL },
    { "summary-card",  0, hf_summary_card, NULL },
    { "summary",       0, hf_summary, NULL },
    { "pc-detail",     0, hf_pc_detail, NULL },
    { "pc-cell",       0, hf_pc_cell, NULL },
    { "pc-box",        0, hf_pc_box, NULL },
    { "pc",            0, hf_pc, NULL },
    { "shop",          0, hf_shop, NULL },
    { "namein",        0, hf_namein, NULL },
    { "xtrans",        0, hf_namein, NULL },
    { "save",          0, hf_save, NULL },
    { "mystery",       0, hf_mystery, NULL },
    { "battle-bag",    0, hf_battle_bag, NULL },
    { "card-row",      0, hf_card_row, NULL },
    { "options",       0, hf_options, NULL },
    { "settings",      0, hf_options, NULL },
    { "battle-forget", 0, hf_battle_forget, NULL },
    { "battle-party",  0, hf_battle_party, NULL },
    { "dex-sect-",     1, NULL, hf_dex_sect },
    { "dex-row",       1, NULL, hf_dex_row },
};

static int harmonia_app_frame(EidosUiCtx *c, const char *app, UiPart *p)
{
    EidosUiRect *frame = &p->r;
    int drawn;

    if (ui_app_frame_rows(k_frame, sizeof(k_frame) / sizeof(k_frame[0]), c, app, p, &drawn)) {
        return drawn;
    }
    if (ui_card_stage(app) >= 0) {
        return hf_card(c, app, p);
    }
    /* save, wireless, the Entralink's and the survey's */
    pane(c, frame, 0x58C0E8u, 0x0E2238u, 0x143454u);
    rx_tone(rx_tone_blue);
    return 1;
}

/* ---------------------------------------------------------------- */
/* The Tag Log                                                       */
/* ---------------------------------------------------------------- */

/*
 * The Tag Log in Harmonia's make: the passers-by a column of the party's
 * plates in the style's window (a plate's left end the passer-by's own
 * colour with their small picture, as the DS's row has it; the chosen plate
 * lit in the white line), the game's message along the window's foot; the
 * chosen passer-by's profile the trainer card beside it (the bright card in
 * its dark frame, the facts on white rules, the picture in the card's round
 * field), with the map in the card's case.
 */

/*
 * ONLINE in Harmonia's make: a big window in WIRELESS's frame with the DS
 * screen's own parts in it: its teal band with the circuit line, the navy
 * ground of scan lines with the hexagon, the silver plaque, the white
 * message window and the slate pointed answers; GAME SYNC's scene its
 * violet night with the pool of light.
 */
typedef struct HmIn { int x, y, w, h, cut; } HmIn;     /* the window's inside */

/* A row of the inside, kept to the frame's cut corners. */
static void hm_row(EidosUiCtx *c, const HmIn *b, int yy, int x0, int x1, u32 col, int a)
{
    int e = yy < b->h - 1 - yy ? yy : b->h - 1 - yy, in = e < b->cut ? b->cut - e : 0;

    x0 = x0 < in ? in : x0;
    x1 = x1 > b->w - in ? b->w - in : x1;
    if (x1 > x0) {
        ui_fill(c, b->x + x0, b->y + yy, x1 - x0, 1, R(col), a);
    }
}

static void hm_band(EidosUiCtx *c, const HmIn *b, const char *title, int violet)
{
    const u32 ink = violet ? 0xD8A8FFu : 0xFFFFFFu;
    int yy, tw = ui_text_w(title, UI_FONT_LARGE), tx = (b->w - tw) / 2, q1 = b->w * 28 / 100, q2 = b->w * 72 / 100;

    for (yy = 0; yy < 24; yy++) {
        hm_row(c, b, yy, 0, b->w, 0x000000u, 255);
    }
    for (yy = 2; yy < 22; yy++) {
        int d = yy < 12 ? 12 - yy : yy - 12;

        hm_row(c, b, yy, 8 + d * 8 / 10, b->w, rx_mix(violet ? 0x50287Cu : 0x18D8B0u, violet ? 0x281440u : 0x0C8C74u, yy - 2, 19), 255);
        if (yy & 1) {
            hm_row(c, b, yy, 16, b->w, 0x000000u, 26);
        }
    }
    /* the circuit line: along the band's top, down to the title, along its foot after it */
    hm_row(c, b, 1, 0, q1, ink, 255);
    ui_line(c, b->x + q1, b->y + 1, b->x + q1 + 10, b->y + 11, R(ink), 255);
    ui_fill(c, b->x + q1 + 10, b->y + 11, tx - 16 - q1 - 10, 1, R(ink), 255);
    ui_fill(c, b->x + tx - 17, b->y + 10, 3, 3, R(ink), 255);
    ui_fill(c, b->x + tx + tw + 14, b->y + 10, 3, 3, R(ink), 255);
    ui_fill(c, b->x + tx + tw + 17, b->y + 11, q2 - 10 - tx - tw - 17, 1, R(ink), 255);
    ui_line(c, b->x + q2 - 10, b->y + 11, b->x + q2, b->y + 22, R(ink), 255);
    hm_row(c, b, 23, q2, b->w, ink, 255);
    ui_text(c, b->x + tx, b->y + 5, title, R(0xFFFFFFu), (s32)R(0x000000u), UI_FONT_LARGE, 1);
}

/* The DS's plaque: steel, its ends stepped to a point, `in` pixels inside its edge. */
static void hm_plaque(EidosUiCtx *c, int x, int y, int w, int h, int in, u32 col)
{
    const int s = 18;
    int step = h * 17 / 100, half = h / 2;

    x += in;
    y += in;
    w -= 2 * in;
    h -= 2 * in;
    half = h / 2;
    /* the head and the foot, then the wider middle that comes to a point at each side */
    rx_slab(c, y, step, (x + s * 2) * FP, (x + s * 3 / 2) * FP, (x + w - s * 2) * FP, (x + w - s * 3 / 2) * FP, 0, step, 0, 0, col, col, 255);
    rx_slab(c, y + step, half - step, (x + s * 7 / 10) * FP, x * FP, (x + w - s * 7 / 10) * FP, (x + w) * FP, 0, half - step, 0, 0, col,
            col, 255);
    rx_slab(c, y + half, h - half - step, x * FP, (x + s * 7 / 10) * FP, (x + w) * FP, (x + w - s * 7 / 10) * FP, 0, h - half - step, 0,
            0, col, col, 255);
    rx_slab(c, y + h - step, step, (x + s * 3 / 2) * FP, (x + s * 2) * FP, (x + w - s * 3 / 2) * FP, (x + w - s * 2) * FP, 0, step, 0, 0,
            col, col, 255);
}

/* The white message window with the game's words. */
static void hm_message(EidosUiCtx *c, int x, int y, int w, int h, const void *msg)
{
    ui_fill(c, x, y, w, h, R(0x000000u), 255);
    ui_fill(c, x + 2, y + 2, w - 4, h - 4, R(0x585858u), 255);
    ui_fill(c, x + 3, y + 3, w - 6, h - 6, R(0xF8F8F8u), 255);
    (void)ui_letters(c, msg, x + 12, y + 8, R(0x484848u), R(0xC8C8C8u), NULL, NULL);
}

static void harmonia_online(EidosUiCtx *c, UiOnline *m)
{
    int cw = c->canvas->w - c->safe_l - c->safe_r, avail = c->canvas->h - ui_bar_h(c) - c->safe_t;
    int w = cw - 48 < 460 ? cw - 48 : 460, h = avail - 32 < 252 ? avail - 32 : 252, violet = m->scene, i, yy, mw = 0, mh = 0;
    EidosUiRect fr;
    HmIn b;

    fr.x = c->safe_l + (cw - w) / 2;
    fr.y = c->safe_t + (avail - h) / 2;
    fr.w = w;
    fr.h = h;
    pane(c, &fr, violet ? 0xA878E8u : 0x58C0E8u, violet ? 0x141216u : 0x0A1626u, violet ? 0x141216u : 0x07101Cu);
    b.x = fr.x + 3;
    b.y = fr.y + 3;
    b.w = w - 6;
    b.h = h - 6;
    b.cut = 7;
    if (m->msg != NULL) {
        (void)ui_letters(NULL, m->msg, 0, 0, 0, 0, &mw, &mh);
        mh = mh < 14 ? 14 : mh;
    }
    if (violet) {
        int gy = b.h * 76 / 100, cx = b.x + b.w / 2;
        u32 seed;

        /* the night: two hills of violet light, as the DS's circles show */
        for (yy = 24; yy < b.h; yy++) {
            int k;

            for (k = 0; k < 2; k++) {
                int rx2 = k == 0 ? b.w * 72 / 100 : b.w * 54 / 100, top = k == 0 ? b.h * 10 / 100 : b.h * 50 / 100, ry = b.h;
                int dy = top + ry - yy, span;

                if (dy < ry && yy >= top) {
                    int e = yy < b.h - 1 - yy ? yy : b.h - 1 - yy, in = (e < b.cut ? b.cut - e : 0) * FP, xl, xr;

                    span = (int)((double)rx2 * FP * sqrt(1.0 - (double)dy * dy / ((double)ry * ry)));
                    xl = b.w * FP / 2 - span < in ? in : b.w * FP / 2 - span;
                    xr = b.w * FP / 2 + span > b.w * FP - in ? b.w * FP - in : b.w * FP / 2 + span;
                    rx_span(c, b.y + yy, b.x * FP + xl, b.x * FP + xr, k == 0 ? 0x5038A0u : 0x6850B8u, 255);
                }
            }
        }
        for (i = 0, seed = 7u; i < 44; i++) {
            static const u32 cols[4] = { 0xF0D080u, 0x80C0F0u, 0xF0A0C8u, 0xFFFFFFu };
            int sx, sy;

            seed = seed * 1103515245u + 12345u;
            sx = b.x + 10 + (int)((seed >> 16) % (u32)(b.w - 20));
            seed = seed * 1103515245u + 12345u;
            sy = b.y + 30 + (int)((seed >> 16) % (u32)(b.h * 62 / 100 - 30));
            ui_fill(c, sx, sy - 2, 1, 5, R(cols[i & 3]), 150);
            ui_fill(c, sx - 2, sy, 5, 1, R(cols[i & 3]), 150);
            ui_fill(c, sx, sy, 1, 1, R(0xFFFFFFu), 255);
        }
        if (!m->letter) {
            rx_light(c, cx, b.y + gy, b.w * 36 / 100, b.h * 20 / 100, 6, 0xC898FFu);
        }
        hm_band(c, &b, m->name, 1);
        if (m->letter) {
            /* a long message: the white window over the night, the answers at its right */
            int bw, bh, by;

            ui_online_letter(NULL, m, 0, 0, 0, 0, &mw, &mh);
            bw = mw + 24 < 318 ? (318 < b.w - 30 ? 318 : b.w - 30) : mw + 24;
            bh = mh + 18;
            by = b.y + 30 + (b.h - 30 - bh - (m->answer[0] != NULL ? 52 : 0)) / 2;
            ui_fill(c, b.x + (b.w - bw) / 2, by, bw, bh, R(0x000000u), 255);
            ui_fill(c, b.x + (b.w - bw) / 2 + 2, by + 2, bw - 4, bh - 4, R(0x585858u), 255);
            ui_fill(c, b.x + (b.w - bw) / 2 + 3, by + 3, bw - 6, bh - 6, R(0xF8F8F8u), 255);
            ui_online_letter(c, m, b.x + (b.w - bw) / 2 + 12, by + 8, R(0x484848u), R(0xC8C8C8u), NULL, NULL);
            if (m->busy) {
                ui_spinner(c, b.x + (b.w + bw) / 2 - 26, by + bh - 26, (int)(m->frame / 4u), R(0x585858u));
            }
            for (i = 0; i < 2 && m->answer[0] != NULL; i++) {
                EidosUiRect r;
                int on = m->cur == i;

                r.w = 104;
                r.h = 22;
                r.x = b.x + (b.w + bw) / 2 - r.w;
                r.y = by + bh + 4 + i * 25;
                point_box(c, r.x, r.y, r.w, r.h, 8, 0, 0x0C1018u, 0x0C1018u, 255);
                point_box(c, r.x, r.y, r.w, r.h, 8, 1, on ? 0xF0F0F8u : 0x98A0B0u, on ? 0xF0F0F8u : 0x98A0B0u, 255);
                point_box(c, r.x, r.y, r.w, r.h, 8, 2, on ? 0x1C6CA8u : 0x3A3C50u, on ? 0x124C80u : 0x3A3C50u, 255);
                ui_text(c, r.x + 16, r.y + ui_text_y(22, UI_FONT_LARGE), m->answer[i], R(0xFFFFFFu), (s32)R(0x000000u), UI_FONT_LARGE, 1);
                m->answer_box[i] = r;
            }
            return;
        }
        for (i = 0; i < UI_ONLINE_DRIFT; i++) {
            if (m->drift[i].im != NULL) {
                ui_online_stand(c, m->drift[i].im, b.x + b.w * m->drift[i].x / 256, b.y + b.h * 36 / 100 + m->drift[i].y, 1);
            }
        }
        if (m->mon != NULL) {
            ui_online_stand(c, m->mon, cx, b.y + gy + 6, m->mon_k);
        }
        if (m->msg != NULL) {
            int bw = mw + 24 < 318 ? (318 < b.w - 30 ? 318 : b.w - 30) : mw + 24;

            hm_message(c, b.x + (b.w - bw) / 2, b.y + 34, bw, mh + 18 < 46 ? 46 : mh + 18, m->msg);
            if (m->busy) {
                ui_spinner(c, b.x + (b.w + bw) / 2 - 26, b.y + 50, (int)(m->frame / 4u), R(0x585858u));
            }
        }
        return;
    }
    /* the DS's ground: scan lines, the hexagon behind the plaque */
    for (i = 0; i < b.w; i += 3) {
        ui_fill(c, b.x + i, b.y + 24, 1, b.h - 24 - b.cut, R(0x0C2E48u), 120);
    }
    for (i = 0; i < 2; i++) {
        int rx2 = b.w * (i == 0 ? 34 : 32) / 100, ry = i == 0 ? 92 : 84, cy = b.y + b.h / 2 + 12, cx = b.x + b.w / 2, in = rx2 * 38 / 100;
        u32 col = i == 0 ? 0x0E3A54u : 0x0A2236u;

        if (cy + ry > b.y + b.h - 4) {
            ry = b.y + b.h - 4 - cy;
        }
        rx_slab(c, cy - ry, ry, (cx - rx2 + in) * FP, (cx - rx2) * FP, (cx + rx2 - in) * FP, (cx + rx2) * FP, 0, ry, 0, 0, col, col, 120);
        rx_slab(c, cy, ry, (cx - rx2) * FP, (cx - rx2 + in) * FP, (cx + rx2) * FP, (cx + rx2 - in) * FP, 0, ry, 0, 0, col, col, 120);
    }
    ui_fill(c, b.x, b.y + b.cut, 2, b.h - 2 * b.cut, R(0x0C8C74u), 255);
    ui_fill(c, b.x + b.w - 2, b.y + b.cut, 2, b.h - 2 * b.cut, R(0x0C8C74u), 255);
    hm_band(c, &b, m->title, 0);
    {
        int pw = b.w - 60 < 340 ? b.w - 60 : 340, ph = 100, dim = m->msg != NULL;
        int px = b.x + (b.w - pw) / 2, py = b.y + 24 + (b.h - 24 - ph) / 2 + (dim ? 26 : 0);

        py = py + ph > b.y + b.h - 10 ? b.y + b.h - 10 - ph : py;
        hm_plaque(c, px - 2, py - 2, pw + 4, ph + 4, 0, 0x24384Cu);
        hm_plaque(c, px, py, pw, ph, 0, dim ? 0x5A6672u : 0xD8E8F8u);
        hm_plaque(c, px, py, pw, ph, 3, dim ? 0x2C343Cu : 0x5A7088u);
        hm_plaque(c, px, py, pw, ph, 5, 0x10181Eu);
        hm_plaque(c, px, py, pw, ph, 12, 0x04080Cu);
        ui_text(c, px + pw / 2 - ui_text_w(m->name, UI_FONT_LARGE), py + 18, m->name, R(dim ? 0x7A8086u : 0xFFFFFFu), (s32)R(0x000000u),
                UI_FONT_LARGE, 2);
        (void)ui_online_line(c, px + 34, py + 56, pw - 68, m->line, R(dim ? 0x4E5C66u : 0x9CC8E0u), (s32)R(0x000000u), 12, 1);
        m->tile.x = px;
        m->tile.y = py;
        m->tile.w = pw;
        m->tile.h = ph;
        if (dim) {
            int bw = b.w - 30 < 318 ? b.w - 30 : 318, bx = b.x + (b.w - bw) / 2, by = b.y + 30, bh = mh + 18, aw = 104;

            ui_fill(c, b.x + 2, b.y + 24, b.w - 4, b.h - 24 - b.cut, R(0x000000u), 70);
            hm_message(c, bx, by, bw, bh, m->msg);
            if (m->busy) {
                ui_spinner(c, bx + bw - 24, by + (bh - 14) / 2, (int)(m->frame / 4u), R(0x585858u));
            }
            for (i = 0; i < 2 && m->answer[0] != NULL; i++) {
                EidosUiRect r;

                r.w = aw;
                r.h = 22;
                r.x = bx + bw - aw;
                r.y = by + bh + 5 + i * 26;
                point_box(c, r.x, r.y, r.w, r.h, 8, 0, 0x0C1018u, 0x0C1018u, 255);
                point_box(c, r.x, r.y, r.w, r.h, 8, 1, m->cur == i ? 0xF0F0F8u : 0x98A0B0u, m->cur == i ? 0xF0F0F8u : 0x98A0B0u, 255);
                point_box(c, r.x, r.y, r.w, r.h, 8, 2, m->cur == i ? 0x5A5E88u : 0x3A3C50u, m->cur == i ? 0x5A5E88u : 0x3A3C50u, 255);
                ui_text(c, r.x + 16, r.y + ui_text_y(22, UI_FONT_LARGE), m->answer[i], R(0xFFFFFFu), (s32)R(0x000000u), UI_FONT_LARGE, 1);
                m->answer_box[i] = r;
            }
        }
    }
}

static void hm_taglog_fact(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value)
{
    int lw = ui_text(c, x, y, label, R(0x283048u), -1, UI_FONT_LARGE, 1) - x;

    ui_taglog_value(c, x + w, y, w - lw - 6, value, R(0x283048u), -1);
    ui_fill(c, x - 2, y + 14, w + 4, 1, R(0xFFFFFFu), 230);
}

static void harmonia_taglog(EidosUiCtx *c, UiTagLog *m)
{
    const int rh = 32, gap = 3, lw = 212, pw = 70;
    const u32 col = 0xF0C028u;          /* the card's gold */
    int cw = c->canvas->w - c->safe_l - c->safe_r, ch = c->canvas->h, kw, x, y, h, i, n, tw, narrow, card_only;
    EidosUiRect fr;
    char head[100];

    kw = cw >= 600 ? 240 : 224;
    /* a window with no room for the card beside the list: the list alone, and the card in its place while a
     * passer-by is looked at (a sheet's keys: A brings it, B takes it away) */
    narrow = cw < lw + 8 + kw + 8;
    card_only = narrow && m->slide >= 128 && m->has_profile;
    if (narrow) {
        m->sheet_style = 1;
        kw = cw - 8 < 240 ? cw - 8 : 240;
    }
    x = c->safe_l + (cw - (narrow ? (card_only ? kw : lw) : lw + 8 + kw)) / 2;
    y = 24;
    h = ch - ui_bar_h(c) - 8 - y;
    m->shown = (h - 24 - 28) / (rh + gap);
    m->shown = m->shown < 1 ? 1 : m->shown > UI_TAGLOG_ROWS ? UI_TAGLOG_ROWS : m->shown;
    n = m->nrows < m->shown ? m->nrows : m->shown;

    if (!card_only) {
        /* the list's window */
        fr.x = x;
        fr.y = y;
        fr.w = lw;
        fr.h = h;
        pane(c, &fr, 0x58C0E8u, 0x0E2238u, 0x143454u);
        ui_text(c, x + 10, y + 5, m->title, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_LARGE, 1);
        snprintf(head, sizeof head, "%s   %s", m->people, m->total);
        tw = ui_text_w(head, UI_FONT_SMALL);
        ui_text(c, x + lw - 10 - tw, y + 8, head, R(0x9CD8FFu), (s32)R(0x0A3050u), UI_FONT_SMALL, 1);
        ui_fill(c, x + 6, y + 21, lw - 12, 1, R(0x58C0E8u), 255);
        for (i = 0; i < n; i++) {
            UiTagLogRow *r = &m->row[i];
            int sel = i == m->sel, hot = i == m->hover && !sel, rx, ry, rw, k;
            const int cut = 5;
            EidosUiRect saved;

            rx = r->box.x = x + 7;
            ry = r->box.y = y + 25 + i * (rh + gap);
            rw = r->box.w = lw - 14 - (m->count > m->shown ? 6 : 0);
            r->box.h = rh;
            oct(c, rx, ry, rw, rh, cut, 0, sel ? 0x0C4869u : 0x082438u, sel ? 0x0C4869u : 0x082438u, 255);
            oct(c, rx, ry, rw, rh, cut, 1, sel || hot ? 0xFFFFFFu : 0x58C0E8u, sel || hot ? 0xDCF4FFu : 0x3C9CCCu, 255);
            oct(c, rx, ry, rw, rh, cut, 2, sel ? 0x0C5C8Cu : 0x0A2C48u, sel ? 0x0C5C8Cu : 0x0A2C48u, 255);
            plate_body(c, rx, ry, rw, rh, cut, sel ? 0x28B8FFu : 0x1C6CA8u, sel ? 0x1480C8u : 0x124C80u, 255);
            /* the passer-by's colour and picture at the plate's left end */
            ui_fill(c, rx + 5, ry + 4, 28, rh - 8, R(0x06101Cu), 255);
            ui_fill(c, rx + 6, ry + 5, 26, rh - 10, R(r->colour), 255);
            if (r->icon != NULL) {
                ui_push(c, 0, 0, &saved);
                ui_clip(c, rx + 6, ry + 5, 26, rh - 10);
                ui_image(c, rx + 6 + (26 - r->icon->w) / 2, ry + rh - 5 - r->icon->h, r->icon, 1);
                ui_pop(c, 0, 0, &saved);
            }
            ui_text(c, rx + 38, ry + 3, r->name, R(RX_WHITE), (s32)R(0x0A3050u), UI_FONT_LARGE, 1);
            ui_text(c, rx + 38, ry + rh - 16, r->greeting, R(sel ? 0xFFFFFFu : 0xB8DCF4u), (s32)R(0x0A3050u), UI_FONT_LARGE, 1);
            for (k = 0; k < 5; k++) {
                ui_fill(c, rx + rw - 7 - 5 * 6 + k * 6, ry + 7, 4, 4, R(k >= 5 - r->rank ? 0xFFFFFFu : 0x0A2C48u), 255);
            }
        }
        if (m->count > m->shown) {
            ui_scrollbar(c, x + lw - 11, y + 25, m->shown * (rh + gap) - gap, m->first, m->shown, m->count, UI_CYAN);
        }
        ui_fill(c, x + 6, y + h - 28, lw - 12, 1, R(0x58C0E8u), 255);
        ui_taglog_news(c, x + 10, y + h - 26, lw - 20, m->news, R(0x9CD8FFu), (s32)R(0x0A3050u));
    }

    /* the chosen passer-by's card */
    if (!narrow || card_only) {
        int kx = narrow ? x : x + lw + 8, fx = kx + 12, fw = kw - 24 - pw - 6, fy = y + 28, yy;
        const u32 ink = R(0x283048u);

        ui_fill(c, kx + 3, y + h, kw - 3, 3, R(0x000000u), 90);
        oct(c, kx, y, kw, h, 6, 0, 0x202020u, 0x202020u, 255);
        oct(c, kx, y, kw, h, 6, 1, rx_mix(col, 0x000000u, 45, 100), rx_mix(col, 0x000000u, 55, 100), 255);
        oct(c, kx, y, kw, h, 6, 3, rx_mix(col, 0xFFFFFFu, 55, 100), rx_mix(col, 0xFFFFFFu, 55, 100), 255);
        oct(c, kx, y, kw, h, 6, 4, rx_mix(col, 0xFFFFFFu, 12, 100), col, 255);
        /* the card's dark head */
        ui_fill(c, kx + 5, y + 5, kw - 10, 17, R(0x202028u), 255);
        ui_fill(c, kx + 5, y + 22, kw - 10, 1, R(0xFFFFFFu), 255);
        ui_text(c, kx + 12, y + 6, m->profile_title, R(RX_WHITE), -1, UI_FONT_LARGE, 1);
        if (!m->has_profile) {
            return;
        }
        {
            /* the picture in the card's round field, the research rank's mark at its foot */
            int cx = kx + kw - 12 - pw / 2, cy = fy + 37;
            EidosUiRect saved;

            ui_ellipse(c, cx - 35, cy - 35, 70, 70, R(0x3A6A4Au), UI_NONE, 255);
            ui_ellipse(c, cx - 22, cy - 22, 44, 44, R(0x2A5038u), UI_NONE, 255);
            if (m->picture != NULL) {
                ui_push(c, 0, 0, &saved);
                ui_clip(c, kx + 5, y + 23, kw - 10, 86);
                ui_image(c, cx - m->picture->w / 2, cy + 35 - m->picture->h, m->picture, 1);
                ui_pop(c, 0, 0, &saved);
            }
            if (m->rank_mark != NULL) {
                ui_image(c, cx + 35 - m->rank_mark->w, cy + 35 - m->rank_mark->h, m->rank_mark, 1);
            }
        }
        for (i = 0; i < 5; i++) {
            hm_taglog_fact(c, fx, fy + i * 15, fw, m->label[i], m->value[i]);
        }
        yy = fy + 79;
        ui_text(c, fx, yy, m->sentence, ink, -1, UI_FONT_LARGE, 1);
        yy += 17;
        for (i = 0; i < 2; i++) {
            ui_text(c, fx, yy + i * 11, m->count_label[i], ink, -1, UI_FONT_SMALL, 1);
            ui_text(c, kx + kw - 12 - ui_text_w(m->count_value[i], UI_FONT_SMALL), yy + i * 11, m->count_value[i], ink, -1,
                    UI_FONT_SMALL, 1);
        }
        yy += 24;
        ui_fill(c, fx - 2, yy, kw - 20, 1, R(0xFFFFFFu), 230);
        yy += 3;
        ui_text(c, fx, yy, m->came, ink, -1, UI_FONT_SMALL, 1);
        yy += 15 + 11 * ui_taglog_lines(c, fx, yy + 11, m->doing, ink, -1, UI_FONT_SMALL, 11, 0);
        /* the map in the card's case (the badges' on the trainer card) */
        {
            int room = y + h - 10 - yy, mh;

            ui_fill(c, kx + 9, yy - 3, kw - 18, room + 6, R(0x202020u), 255);
            ui_fill(c, kx + 10, yy - 2, kw - 20, room + 4, R(0x4A4A32u), 255);
            mh = m->map(c, m, kx + 12, yy, kw - 24, room, R(0x202020u));
            (void)mh;
        }
    }
}

/* A command button anywhere (the battle's party and Bag, a link's): the
 * DS's menu button. */
static void harmonia_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 color, int selected)
{
    (void)color;
    harmonia_party_menu_entry(c, x, y, w, h, label, selected, 0);
}
/* [/app] */
/* [title] */
/* The title's menu on the DS's make: black boxes in a white line, the
 * chosen one in the cyan line. */
static const u32 k_tone_title[6] = { 0xF0F0F0u, 0x14141Au, 0x000000u, 0x40E8E8u, 0x0C3C44u, 0x062428u };

static void harmonia_title_menu_backdrop(EidosUiCtx *c, const UiTitleMenuLayout *l)
{
    (void)c;
    (void)l;
    rx_tone(k_tone_title);
}
/* [/title] */

/* ---------------------------------------------------------------- */
/* The Musical's dress-up                                            */
/* ---------------------------------------------------------------- */

/*
 * The DS's own dress-up, fitted to one screen: the Pokemon in the middle
 * in its heart and the props on a ring round it, the one under the cursor
 * in front and the largest, the others smaller toward the back (the DS
 * turns the ring with the stylus; here LEFT and RIGHT turn it).  Each prop
 * lies on a small doily, the form of the DS's "OK!" button: cream with a
 * pink lace rim; the cursor's has the blue rim of the DS's return button,
 * a worn prop's is pink.  Along the bottom, the DS's message window (white
 * paper in a dark line, where the DS has it under its curtain) with the
 * game's line for the prop; at its left the body part the ring is sorted
 * for, at its right the "OK!" doily.
 */
static void doily(EidosUiCtx *c, int x, int y, int w, int h, u32 fill, u32 rim, int a)
{
    ui_ellipse(c, x, y, w, h, R(rim), R(rx_mix(rim, 0x000000u, 30, 100)), a);
    ui_ellipse(c, x + 2, y + 2, w - 4, h - 4, R(0xFFFFFFu), R(0xFFFFFFu), a);
    ui_ellipse(c, x + 3, y + 3, w - 6, h - 6, R(fill), R(fill), a);
}

static void harmonia_dressup_layout(UiDressupLayout *l)
{
    /* the ring's room: from under the head to over the message.  A prop's
     * doily is 24 wide at the ring's back and 36 at its front, so the ring
     * takes its two radii and 12 above, 18 below. */
    int m = AT_LEAST(SX(12), 8), top = 26, mh = 30, msg_y = l->h - 6 - mh, room = msg_y - 3 - top, ry = (room - 30) / 2, slack;

    ry = ry > 72 ? 72 : ry < 40 ? 40 : ry;
    slack = room - (2 * ry + 30);
    l->kind = 1;
    l->ring_n = 9;
    l->ring_rx = l->w / 2 - 30 > 150 ? 150 : l->w / 2 - 30;
    l->ring_ry = ry;
    l->ring_cx = l->w / 2;
    l->stage_x = l->w / 2 - 128;
    /* the Pokemon stands in the ring's middle (the heart's middle is 85
     * rows into the stage), the ring in the middle of its room */
    l->stage_y = top + 12 + ry + (slack > 0 ? slack / 2 : 0) - 85;
    l->stage_y = l->stage_y < 0 ? 0 : l->stage_y;
    l->ring_cy = l->stage_y + 85;
    l->show_x0 = 26;
    l->show_x1 = 230;
    l->show_y0 = top - l->stage_y > 0 ? top - l->stage_y : 0;      /* (from under the head: it fades with the room) */
    l->show_y1 = msg_y - 2 - l->stage_y < 158 ? msg_y - 2 - l->stage_y : 158;
    l->part.x = m;
    l->part.y = msg_y + (mh - 16) / 2;
    l->part.w = 92;
    l->part.h = 16;
    l->done.w = 44;
    l->done.h = mh;
    l->done.x = l->w - l->safe_r - m - l->done.w;
    l->done.y = msg_y;
    l->info.x = m + l->part.w + 6;
    l->info.y = msg_y;
    l->info.w = l->done.x - 6 - l->info.x;
    l->info.h = mh;
    l->white = 1;
    if (l->asking) {
        /* the question has the message window alone, in the middle */
        l->info.w = l->w - 2 * m - l->safe_r > 240 ? 240 : l->w - 2 * m - l->safe_r;
        l->info.x = (l->w - l->info.w) / 2;
    }
}

static void harmonia_dressup_backdrop(EidosUiCtx *c, const UiDressupLayout *l, const char *part, const char *note)
{
    char count[24];
    int x;

    (void)part;
    /* the head: a band of the room's deeper pink, its edge a row of points
     * (as the Bag's head on its red) */
    ui_fill(c, 0, 0, l->w, 22, R(0xD84878u), 255);
    for (x = 0; x < l->w; x += 8) {
        ui_fill(c, x + 2, 22, 4, 1, R(0xD84878u), 255);
        ui_fill(c, x + 3, 23, 2, 1, R(0xD84878u), 255);
    }
    /* at the head's right, which prop of the ring is in front and how many
     * the ring holds (the ring shows nine of them at a time) */
    count[0] = '\0';
    if (!l->asking && l->total > 0) {
        snprintf(count, sizeof count, "%d/%d", l->at, l->total);
    }
    (void)note;                 /* (the message window has it) */
    ui_header(c, 0, 3, l->w, ui_tr("MUSICAL"), ui_tr("DRESS UP"), count, UI_PINK);
}

static void harmonia_dressup_part(EidosUiCtx *c, const EidosUiRect *r, const char *label, int sel, int hover)
{
    int font = ui_text_w(label, UI_FONT_LARGE) <= r->w - 30 ? UI_FONT_LARGE : UI_FONT_SMALL, yy, top = r->y + (r->h - 7) / 2;

    (void)sel;
    (void)hover;
    /* the Bag's pocket label: white line, pink face */
    point_box(c, r->x, r->y, r->w, r->h, 4, 0, 0xFFFFFFu, 0xFFFFFFu, 255);
    point_box(c, r->x, r->y, r->w, r->h, 4, 1, 0xF87098u, 0xD83C68u, 255);
    ui_text(c, r->x + (r->w - ui_text_w(label, font)) / 2, r->y + ui_text_y(r->h, font), label, R(0xFFFFFFu),
            (s32)R(0x8B1029u), font, 1);
    for (yy = 0; yy < 7; yy++) {
        int span = yy < 4 ? yy + 1 : 7 - yy;

        ui_fill(c, r->x + 12 - span, top + yy, span, 1, R(0xFFFFFFu), 255);
        ui_fill(c, r->x + r->w - 12, top + yy, span, 1, R(0xFFFFFFu), 255);
    }
}

static void harmonia_dressup_tile(EidosUiCtx *c, const EidosUiRect *r, const char *name, const char *part, int state,
                                  EidosUiRect *pic)
{
    int lit = (state & UI_DRESSUP_LIT) != 0, dim = (state & UI_DRESSUP_DIM) != 0;
    u32 fill = (state & UI_DRESSUP_WORN) ? 0xFFC4D6u : dim ? 0xD8CCC8u : 0xFFF4E4u;
    u32 rim = lit ? 0x3090E8u : (state & UI_DRESSUP_WORN) ? 0xE83C74u : 0xF890B0u;

    (void)name;
    (void)part;
    pic->x = r->x + 4;
    pic->y = r->y + 4;
    pic->w = r->w - 8;
    pic->h = r->h - 8;
    if (state & UI_DRESSUP_EMPTY) {
        return;
    }
    if (lit) {
        ui_ellipse(c, r->x - 2, r->y - 2, r->w + 4, r->h + 4, R(0xFFFFFFu), R(0xFFFFFFu), 200);
    }
    doily(c, r->x, r->y, r->w, r->h, fill, rim, 255);
    if (state & UI_DRESSUP_NEW) {
        ui_ellipse(c, r->x + 1, r->y + 1, 6, 6, R(0xF8BC28u), R(0x8A5C00u), 255);
    }
}

static void harmonia_dressup_info(EidosUiCtx *c, const EidosUiRect *r, u32 *ink, s32 *shadow)
{
    u32 fill = 0, edge = 0, sh = 0;

    rx_textbox(c, UI_TEXTBOX_NARRATION | 16, r->x, r->y, r->w, r->h, &fill, &edge, ink, &sh);
    *shadow = (s32)sh;
}

static void harmonia_dressup_done(EidosUiCtx *c, const EidosUiRect *r, const char *label, int lit)
{
    static const char ok[] = "OK!";             /* the DS button's own word */

    (void)label;
    doily(c, r->x, r->y, r->w, r->h, 0xFFF4E4u, lit ? 0x3090E8u : 0xF06090u, 255);
    ui_text(c, r->x + (r->w - ui_text_w(ok, UI_FONT_LARGE)) / 2, r->y + ui_text_y(r->h, UI_FONT_LARGE), ok, R(0xF05088u),
            (s32)R(0xFFD0DCu), UI_FONT_LARGE, 1);
}

/* ---------------------------------------------------------------- */
/* The Hall of Fame                                                  */
/* ---------------------------------------------------------------- */

/*
 * The DS's own screen (overlay 180), at twice its size, on the window.
 *
 * A Pokemon's turn, the DS's lower screen: a bar from the left edge at the
 * top ("The Hall of Fame!") and one from the right edge at the foot (the
 * name, the level), each 19 DS rows: the type's line, a black row, the
 * body (15 rows, black, the type's colour in five steps of 6 at the
 * screen's edge), a black row, the line; the end away from the edge
 * slanted (9 across for the 19 down).  The Pokemon bottom left, in front
 * of the name bar's slanted end.  The colours are the type's (the DS loads
 * a palette for each: Water's line 57,148,246 and first step 0,82,197).
 */
#define HOF_BAR 38      /* 19 DS rows */

/* One bar: from x 0 to (xr0 top, xr1 foot) when `left`, else from (xl0,
 * xl1) to the window's right edge `xe`; `off` moves it along. */
static void hm_hof_bar(EidosUiCtx *c, int y, int left, int a0, int a1, int xe, u32 type)
{
    static const int k_step[5] = { 0, 17, 46, 58, 88 };
    u32 line = rx_mix(type, 0xFFFFFFu, 22, 100), base = rx_mix(type, 0x000000u, 18, 100);
    const int slant = 573;      /* the line's 2 px, measured across the slanted end */
    int k;

    if (left) {
        rx_slab(c, y, HOF_BAR, -4 * FP, -4 * FP, a0 * FP, a1 * FP, 0, HOF_BAR, 0, 0, line, line, 255);
        rx_slab(c, y, HOF_BAR, -4 * FP, -4 * FP, a0 * FP, a1 * FP, 2, HOF_BAR - 2, 0, slant, 0x000000u, 0x000000u, 255);
        for (k = 0; k < 5; k++) {
            int x = xe + k * 12;        /* xe: the bar's own left end (0, or less while it slides) */

            ui_fill(c, x, y + 4, 12, HOF_BAR - 8, R(rx_mix(base, 0x000000u, k_step[k], 100)), 255);
        }
    } else {
        rx_slab(c, y, HOF_BAR, a0 * FP, a1 * FP, (xe + 4) * FP, (xe + 4) * FP, 0, HOF_BAR, 0, 0, line, line, 255);
        rx_slab(c, y, HOF_BAR, a0 * FP, a1 * FP, (xe + 4) * FP, (xe + 4) * FP, 2, HOF_BAR - 2, slant, 0, 0x000000u, 0x000000u,
                255);
        for (k = 0; k < 5; k++) {
            ui_fill(c, xe - (k + 1) * 12, y + 4, 12, HOF_BAR - 8, R(rx_mix(base, 0x000000u, k_step[k], 100)), 255);
        }
    }
}

static void harmonia_hof_mon(EidosUiCtx *c, const UiHofMon *m)
{
    int cw = c->canvas->w, ch = c->canvas->h, sz = 96 * m->k, lean = HOF_BAR / 2;
    u32 tcol = ui_type_color(m->type1);

    if (m->part == 1) {
        if (m->p_title > 0) {
            /* the DS's: 172 DS pixels long, the words 3 in */
            int tw = ui_text_w(m->title, UI_FONT_LARGE) * 2, x1 = tw + 150 > 326 ? tw + 150 : 326, y = 28 + m->jy[0];
            int off = -(x1 + lean) * (256 - m->p_title) / 256 + m->jx[0];

            hm_hof_bar(c, y, 1, off + x1 + lean, off + x1, off < 0 ? off : 0, tcol);
            ui_text(c, off + 8, y + 4, m->title, R(0xFFFFFFu), (s32)R(0xA4A4ACu), UI_FONT_LARGE, 2);
        }
        return;
    }
    if (m->p_mon > 0) {
        /* (the DS's Pokemon stands over its bar's end; this one is larger
         * than the DS's, so the bar lies over it and the name reads) */
        int x0 = 6, least = 4 - (sz - m->w * m->k) / 2, y = ch - sz - 4 + m->jy[2];
        int x;

        x0 = x0 < least ? least : x0;
        x = -sz + (x0 + sz) * m->p_mon / 256 + m->jx[2];
        ui_mon_front_form_draw_at(c, (u16)m->species, (u8)m->form, m->gender, m->shiny, m->frame, x, y, sz, sz, m->k);
    }
    if (m->p_name > 0) {
        /* the DS's: 173 DS pixels long, 16 DS rows above the foot; the name
         * 13 in from the bar's end, the level before the steps */
        int w = 346, y = ch - 32 - HOF_BAR + m->jy[1];
        int off = (w + lean) * (256 - m->p_name) / 256 + m->jx[1], xl = cw - w + off;

        hm_hof_bar(c, y, 0, xl, xl + lean, cw + (off > 0 ? off : 0), tcol);
        ui_text(c, xl + lean + 18, y + 4, m->name, R(0xFFFFFFu), (s32)R(0xA4A4ACu), UI_FONT_LARGE, 2);
        ui_text(c, cw + off - 52 - ui_text_w(m->level, UI_FONT_LARGE) * 2, y + 4, m->level, R(0xFFFFFFu), (s32)R(0xA4A4ACu),
                UI_FONT_LARGE, 2);
    }
}

/*
 * The champion, the DS's two bands across the window: 25 DS rows each (a
 * grey row, two white, a grey; 17 of black body; grey, two white, grey),
 * the body's ends teal in four steps of 8 (0,90,90; 0,65,65; 0,41,41;
 * 0,8,8).  The words in the middle of the upper one; in the lower one the
 * name at the left, the ID in the middle, the time at the right, as the
 * DS spreads them.  The bands open from their middle row.
 */
#define HOF_BAND 50

static void hm_hof_band(EidosUiCtx *c, int y, int p)
{
    static const u32 k_teal[4] = { 0x005A5Au, 0x004141u, 0x002929u, 0x000808u };
    int cw = c->canvas->w, h = HOF_BAND * p / 256, y0 = y + (HOF_BAND - h) / 2, k;

    if (h < 8) {
        ui_fill(c, 0, y + HOF_BAND / 2 - 1, cw, 2, R(0xF6F6F6u), 255);
        return;
    }
    ui_fill(c, 0, y0, cw, h, R(0x000000u), 255);
    for (k = 0; k < 4 && h > 16; k++) {
        ui_fill(c, k * 16, y0 + 8, 16, h - 16, R(k_teal[k]), 255);
        ui_fill(c, cw - (k + 1) * 16, y0 + 8, 16, h - 16, R(k_teal[k]), 255);
    }
    ui_fill(c, 0, y0, cw, 2, R(0x8B8B8Bu), 255);
    ui_fill(c, 0, y0 + 2, cw, 4, R(0xF6F6F6u), 255);
    ui_fill(c, 0, y0 + 6, cw, 2, R(0x8B8B8Bu), 255);
    ui_fill(c, 0, y0 + h - 8, cw, 2, R(0x8B8B8Bu), 255);
    ui_fill(c, 0, y0 + h - 6, cw, 4, R(0xF6F6F6u), 255);
    ui_fill(c, 0, y0 + h - 2, cw, 2, R(0x8B8B8Bu), 255);
}

static void harmonia_hof_champion(EidosUiCtx *c, UiHofChampion *m, int measure)
{
    int cw = c->canvas->w, ch = c->canvas->h, y1 = 14, y2 = ch - 14 - HOF_BAND, ty = (HOF_BAND - 30) / 2;

    m->top = y1 + HOF_BAND + 6;
    m->foot = HOF_BAND + 14 + 6;
    if (measure || m->p_bands <= 0) {
        return;
    }
    hm_hof_band(c, y1, m->p_bands);
    hm_hof_band(c, y2, m->p_bands);
    if (m->p_bands < 256) {
        return;
    }
    if (m->show_title) {
        ui_text(c, (cw - ui_text_w(m->title, UI_FONT_LARGE) * 2) / 2, y1 + ty, m->title, R(0xFFFFFFu), (s32)R(0xA4A4ACu),
                UI_FONT_LARGE, 2);
    }
    if (m->show_info) {
        ui_text(c, cw * 8 / 100, y2 + ty, m->name, R(0xFFFFFFu), (s32)R(0xA4A4ACu), UI_FONT_LARGE, 2);
        ui_text(c, (cw - ui_text_w(m->id, UI_FONT_LARGE) * 2) / 2, y2 + ty, m->id, R(0xFFFFFFu), (s32)R(0xA4A4ACu),
                UI_FONT_LARGE, 2);
        ui_text(c, cw * 92 / 100 - ui_text_w(m->time, UI_FONT_LARGE) * 2, y2 + ty, m->time, R(0xFFFFFFu), (s32)R(0xA4A4ACu),
                UI_FONT_LARGE, 2);
    }
}

/* For the pages drawn whole (pages/bw_parts.h). */
void harmonia_oct(EidosUiCtx *c, int x, int y, int w, int h, int cut, int in, u32 top, u32 bot, int a)
{
    oct(c, x, y, w, h, cut, in, top, bot, a);
}

void harmonia_point_box(EidosUiCtx *c, int x, int y, int w, int h, int p, int in, u32 top, u32 bot, int a)
{
    point_box(c, x, y, w, h, p, in, top, bot, a);
}

const UiThemeOps ui_theme_harmonia = {
    .id = "harmonia",
    .name = "Harmonia",
    .dressup_layout = harmonia_dressup_layout,
    .dressup_backdrop = harmonia_dressup_backdrop,
    .dressup_part = harmonia_dressup_part,
    .dressup_tile = harmonia_dressup_tile,
    .dressup_info = harmonia_dressup_info,
    .dressup_done = harmonia_dressup_done,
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
    .cmd_button = harmonia_button,
    .bar = rx_bar,
    .hints = rx_hints,
    .party_row = harmonia_party_row,
    .title_menu_backdrop = harmonia_title_menu_backdrop,
    .title_version_flag_low = 1,        /* the logo is at the top's middle */
    .app_frame = harmonia_app_frame,
    .options_arrangement = 1,
    .summary_card_right = 1,
    .bag_pocket_page = 1,
    .dex_screen = rx_dex_screen,
    .dex_device = harmonia_dex_device,
    .cgear_sheet = harmonia_cgear_sheet,
    .cgear_row_rect = harmonia_cgear_row_rect,
    .cgear_row = harmonia_cgear_row,
    .starter_stage = harmonia_starter_stage,
    .starter_caption = harmonia_starter_caption,
    .starter_ask = harmonia_starter_ask,
    .starter_answer_rect = harmonia_starter_answer_rect,
    .starter_answer = harmonia_starter_answer,
    .dex_counts = rx_dex_stats,
    .mp_part = harmonia_mp_part,
    .bag_detail_frame = harmonia_bag_detail_frame,
    .bag_row = harmonia_bag_row,
    .bag_pocket = harmonia_bag_pocket,
    .bag_backdrop = harmonia_bag_backdrop,
    .bag_layout = harmonia_bag_layout,
    .party_menu_entry = harmonia_party_menu_entry,
    .party_prompt = harmonia_party_prompt,
    .party_detail = harmonia_party_detail,
    .party_plate = harmonia_party_plate,
    .party_backdrop = harmonia_party_backdrop,
    .party_layout = harmonia_party_layout,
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
    .hof_mon = harmonia_hof_mon,
    .hof_champion = harmonia_hof_champion,
    .taglog = harmonia_taglog,
    .online = harmonia_online,
    .pages = &harmonia_pages,
    .strip = rx_strip,
    .clock_tab = rx_clock_tab,
    .plate = rx_plate,
    .plate_status = rx_plate_status,
    .field_menu_layout = harmonia_field_menu_layout,
    .field_menu_button = harmonia_field_menu_button,
    .title_menu_layout = harmonia_title_menu_layout,
    .battle_layout = harmonia_battle_layout,
    .battle_backdrop = harmonia_battle_backdrop,
    .battle_box = harmonia_battle_box,
    .battle_command = harmonia_battle_command,
    .battle_move = harmonia_battle_move,
    .battle_move_info = harmonia_battle_move_info,
    .battle_balls = rx_battle_balls,
    .battle_button = harmonia_battle_button,
    .battle_rotation = UI_ROT_TABS,
    .battle_gimmick = UI_GIM_BETWEEN,
    .battle_ability = rx_battle_ability,
    .battle_ability_flash = rx_battle_ability_flash,
};
