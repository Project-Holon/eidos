/*
 * games/bw2/ui/sets/menus/ending_own.c -- the end of the story where this
 * game has its own: the page after the Hall of Fame on which a Key is won and
 * the staff roll.  The rest is engine/ui/menus/ending.c.
 *
 * The Key's page (ov332 "KEY_SYSTEM", the program of the Unova Link,
 * started with UNOVA_LINK_MODE_GAME_CLEAR).
 *
 * The game's own moving picture: the Key falls and opens the lock of a plate
 * on a ground of thin lines.  It is the main engine's screen, the other one
 * holds the ground alone.  Here it is drawn at a whole number of canvas
 * pixels a DS pixel over the window's height, the ground's first and last
 * columns (plain lines) go on to the window's edges, as its last rows do under
 * it in an upright window, and the words are in the style's box.  The rows of the game's own text window are the other screen's
 * ground.
 *
 * The staff roll (ov266 staff_roll.c).  Its text runs up through both screens
 * as Black's does, but where Black has a 3D scene this game fades pictures in
 * behind it, on the upper or the lower screen.  The whole roll is one column
 * in the window's middle, a canvas pixel a pixel: the upper screen, the eight
 * rows of text behind the DS's hinge, the lower screen.  Before it (the logo)
 * and after it (the two pages of the copyright) there is one picture on the
 * upper screen, which stands in the window's middle.  So does the last picture
 * of the roll, with the last names running up over it at their own places.
 */

#include "menus/menus.h"
#include "textbox.h"
#include "addrs.h"

extern u16 bw_io_read16(u32 addr) MN_WEAK;
extern int g2d_hw_main_graphics_dsmem(const u8 *rgba3d, u8 *out) MN_WEAK;
extern int g2d_hw_sub_graphics_dsmem(u8 *out) MN_WEAK;
extern int g2d_hw_main_bgs_dsmem(int sx, int sy, u8 *out) MN_WEAK;
extern void g2d_hw_hide_main_bgs(u32 mask) MN_WEAK;

/* KeySystemWork (ov332/key_system.h), KeySystemMessageWindow (key_system_util.c) */
#define KEY_PARAM      0x0Cu
#define KEY_MESSAGE    0x10u
#define KEY_MSG_WINDOW 0x14u

#define KEY_PLATE_W    176      /* the plate with room at its sides: a narrow window shows that much */
#define KEY_WINDOW_ROW 144      /* the text window's frame begins (row 18 of the tiles) */

/* StaffRoll (ov266/staff_roll.c) */
#define ROLL_STATE     0x250u   /* 1 a wipe, 3 the logo, 4 the roll, 5 the copyright */
#define ROLL_PICTURE   0x25Cu   /* StaffRollPicture: its state first, 0 when there is none */
#define ROLL_PIC_LAST  0x26Cu   /* StaffRollPicture.isLast */

#define ROLL_BG_TEXT   0x02u    /* main engine: BG1 */
#define ROLL_BG_PIC    0x11u    /* BG0 and the sprites */

#define ROLL_TOP 200            /* rows of the upper screen's text, 192 of them shown */

/* The ground the roll's text stands on: black in Black 2, white in White 2. */
#define ROLL_GROUND (BW2_WHITE2 ? UI_RAW(0xFFFFFFu) : UI_RAW(0x000000u))

int ending_own(int ov)
{
    const void *w, *param;

    if (ov == 266) {
        return app_work(266) != NULL;
    }
    if (ov != 332 || (w = app_work(332)) == NULL) {
        return 0;
    }
    param = rdp(w, KEY_PARAM);
    return param != NULL && rd32(param, 0) == 0u;       /* UNOVA_LINK_MODE_GAME_CLEAR: not the title menu's page */
}

int unova_picture(EidosUiCtx *c, EidosUiView *view);

/* The program's own picture, as large as it goes; 0: it cannot be had. */
int unova_picture(EidosUiCtx *c, EidosUiView *view)
{
    static u8 *buf;
    const int cw = c->canvas->w, ch = c->canvas->h, fit = cw / KEY_PLATE_W < ch / 180 ? cw / KEY_PLATE_W : ch / 180, s = fit < 1 ? 1 : fit;
    const int left = (cw - 256 * s) / 2, box_w = cw - 16 < 300 ? cw - 16 : 300;
    const void *w = app_work(332), *msg = w != NULL ? rdp(w, KEY_MESSAGE) : NULL, *win = msg != NULL ? rdp(msg, KEY_MSG_WINDOW) : NULL;
    int x, y, bh;

    view->hide_2d = 1;
    view->own_fade = 1;
    ui_fill(c, 0, 0, cw, ch, 0x000000u, 255);
    if (g2d_hw_main_graphics_dsmem == NULL || g2d_hw_sub_graphics_dsmem == NULL || bw_io_read16 == NULL
        || (buf == NULL && (buf = (u8 *)malloc((size_t)2 * 256 * 192 * 4)) == NULL)
        || g2d_hw_main_graphics_dsmem(NULL, buf) != 0 || g2d_hw_sub_graphics_dsmem(buf + 256 * 192 * 4) != 0) {
        return 0;
    }
    for (y = 0; y * s < ch; y++) {
        const int sub = y >= KEY_WINDOW_ROW;
        const u32 mb = bw_io_read16(sub ? 0x0400106Cu : 0x0400006Cu);
        const u8 *row = buf + (size_t)(sub ? 192 + KEY_WINDOW_ROW + (y - KEY_WINDOW_ROW) % (192 - KEY_WINDOW_ROW) : y) * 256 * 4;

        if (left > 0) {
            ui_fill(c, 0, y * s, left, s, ending_lit(row, mb), 255);
            ui_fill(c, left + 256 * s, y * s, cw - left - 256 * s, s, ending_lit(row + 255 * 4, mb), 255);
        }
        for (x = 0; x < 256; x++) {
            ui_fill(c, left + x * s, y * s, s, s, ending_lit(row + x * 4, mb), 255);
        }
    }
    if (win != NULL && ui_bmpwin_bmp(win) != NULL && (bh = ui_textbox_h(win)) > 0) {
        ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, (cw - box_w) / 2, ch - ui_bar_h(c) - 6 - bh, box_w, win, -1, -1);
    }
    return 1;
}

/* Rows of a DS picture, a canvas pixel a pixel, under its engine's MASTER_BRIGHT. */
static void roll_rows(EidosUiCtx *c, const u8 *px, int from, int n, int x, int y, u32 mb)
{
    const u32 mode = mb >> 14 & 3u, by = (mb & 31u) > 16u ? 16u : mb & 31u;

    ui_blit_screen(c, x, y, px, 0, from, 256, n, 1, 0);
    if ((mode == 1u || mode == 2u) && by > 0u) {
        ui_fill(c, x, y, 256, n, mode == 1u ? UI_RAW(0xFFFFFFu) : UI_RAW(0x000000u), (int)(by * 255u / 16u));
    }
}

/* Rows of the text alone: what differs from its ground, the colour of the screen's last corner (no text comes there). */
static void roll_text(EidosUiCtx *c, const u8 *px, int from, int n, int x, int y, u32 mb)
{
    const u8 *ground = px + (size_t)(192 * 256 - 1) * 4;
    int dx, dy;

    for (dy = 0; dy < n; dy++) {
        const u8 *p = px + (size_t)(from + dy) * 256 * 4;

        for (dx = 0; dx < 256 && y + dy >= 0 && y + dy < c->canvas->h; dx++, p += 4) {
            if (memcmp(p, ground, 3) != 0) {
                ui_fill(c, x + dx, y + dy, 1, 1, ending_lit(p, mb), 255);
            }
        }
    }
}

/* The roll's last picture in the window's middle, the names over it where the column has them (`y`: its top). */
static void roll_last(EidosUiCtx *c, u8 *buf, int x, int y, u32 up)
{
    g2d_hw_hide_main_bgs(ROLL_BG_TEXT);
    if (g2d_hw_main_graphics_dsmem(NULL, buf) == 0) {
        roll_rows(c, buf, 0, 192, x, (c->canvas->h - 192) / 2, up);
    }
    g2d_hw_hide_main_bgs(ROLL_BG_PIC);
    if (g2d_hw_main_graphics_dsmem(NULL, buf) == 0) {
        roll_text(c, buf, 0, 192, x, y, up);
    }
    if (g2d_hw_main_bgs_dsmem(0, ROLL_TOP - 192, buf) == 0) {
        roll_text(c, buf, 192 - (ROLL_TOP - 192), ROLL_TOP - 192, x, y + 192, up);
    }
    g2d_hw_hide_main_bgs(0);
}

static void roll_run(EidosUiCtx *c, EidosUiView *view)
{
    static u8 *buf;
    static const u8 *seen;
    static int column;          /* the layout, kept through a wipe */
    const int cw = c->canvas->w, ch = c->canvas->h, x = (cw - 256) / 2;
    const u8 *w = (const u8 *)app_work(266);
    const u32 state = rd32(w, ROLL_STATE), up = bw_io_read16 != NULL ? bw_io_read16(0x0400006Cu) : 0u;
    /* 16 rows short in a window of 360: every picture leaves those free at its top and its foot */
    const int y = (ch - ROLL_TOP - 192) / 2;

    view->zoom = 1.0f;
    view->hide_2d = 1;
    view->own_fade = 1;
    ui_fill(c, 0, 0, cw, ch, ROLL_GROUND, 255);
    if (w != seen) {
        seen = w;
        column = 0;
    }
    if (state >= 3u && state <= 5u) {
        column = state == 4u;
    }
    if (g2d_hw_main_graphics_dsmem == NULL || g2d_hw_sub_graphics_dsmem == NULL || g2d_hw_main_bgs_dsmem == NULL || bw_io_read16 == NULL
        || (buf == NULL && (buf = (u8 *)malloc((size_t)256 * 192 * 4)) == NULL) || g2d_hw_main_graphics_dsmem(NULL, buf) != 0) {
        return;
    }
    if (!column) {
        ui_fill(c, 0, 0, cw, ch, ending_lit(buf, up), 255);
        roll_rows(c, buf, 0, 192, x, (ch - 192) / 2, up);
        return;
    }
    if (w[ROLL_PICTURE] != 0u && rd32(w, ROLL_PIC_LAST) == 1u && g2d_hw_hide_main_bgs != NULL) {
        roll_last(c, buf, x, y, up);
        return;
    }
    roll_rows(c, buf, 0, 192, x, y, up);
    if (g2d_hw_main_bgs_dsmem(0, ROLL_TOP - 192, buf) == 0) {
        roll_rows(c, buf, 192 - (ROLL_TOP - 192), ROLL_TOP - 192, x, y + 192, up);
    }
    if (g2d_hw_sub_graphics_dsmem(buf) == 0) {
        roll_rows(c, buf, 0, 192, x, y + ROLL_TOP, bw_io_read16(0x0400106Cu));
    }
}

void ending_own_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    (void)in;
    if (app_work(266) != NULL) {
        roll_run(c, view);
    } else {
        (void)unova_picture(c, view);
    }
}
