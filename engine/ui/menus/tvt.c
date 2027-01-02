/*
 * engine/ui/menus/tvt.c -- the story's Xtransceiver calls.
 */

#include "menus.h"

extern void g2d_hw_hide_main_bgs(u32 mask) MN_WEAK;

/* ------------------------------------------------------------------ */
/* Xtransceiver story calls                                            */
/* ------------------------------------------------------------------ */

/*
 * The Xtransceiver's story calls (overlay 174, ov174/local_tvt_sys.c,
 * opened by SCRCMD_PROC_CallValueScreen; mock-ups "xtransceiver_2" and
 * "xtransceiver_4"): over the world, each caller's video feed is a card at
 * the top right, two or four of them in a grid, cut from the game's own
 * upper screen (each caller fills a half or a quarter of it); the one who
 * speaks has the blue edge and the signal marks, and the game's words are
 * a white speech box beside the grid with its tail at the speaker.  The
 * game's text window is left out of the upper screen so the feeds are
 * clean.  A click is A, a right click B; the keys stay the game's.
 *
 * LocalTvtSys (ov174/local_tvt_sys_shared_types.h): charaCount 0x08 (2 or
 * 4), activeChara 0x2C (0 when no one speaks), window 0x5C (a BmpWin),
 * charaIndex 0x88 (the one speaking).
 */
#define TVT_OVERLAY 174

static int tvt_match(void)
{
    const u8 *w = (const u8 *)app_work(TVT_OVERLAY);
    int n;

    if (w == NULL) {
        return 0;
    }
    n = (int)rd32(w, 0x08);
    return n == 2 || n == 4;
}

static void tvt_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Next" };
    static const u32 keys[] = { BW_KEY_A };
    const u8 *w = (const u8 *)app_work(TVT_OVERLAY), *win;
    int cw = c->canvas->w, ch = c->canvas->h, n, cols, fw, fh, gx, gy, i, spk = -1;
    int sx = 0, sy = 0;
    EidosUiRect all;

    in_view(view);
    if (w == NULL) {
        return;
    }
    n = (int)rd32(w, 0x08);
    win = (const u8 *)rdp(w, 0x5C);
    if (win != NULL && g2d_hw_hide_main_bgs != NULL && win[2] < 4) {
        g2d_hw_hide_main_bgs(1u << win[2]);     /* the game's text window */
    }
    if (w[0x88] < n) {
        spk = w[0x88];                  /* the one speaking (charaIndex) */
    }
    cols = 2;
    fw = cw / 5 < 120 ? cw / 5 : 120;
    fh = n == 4 ? fw * 96 / 128 : fw * 192 / 128;
    gx = cw - 6 - cols * fw - 4;
    gy = 6;
    for (i = 0; i < n; i++) {
        int x = gx + (i % cols) * (fw + 4), y = gy + (i / cols) * (fh + 4);
        int srcx = (i % cols) * 128, srcy = n == 4 ? (i / cols) * 96 : 0, srch = n == 4 ? 96 : 192;
        int lit = i == spk, dx, dy;

        ui_panel(c, x - 3, y - 3, fw + 6, fh + 6, UI_CUT_TL | UI_CUT_BR, 6, IN_MBODY, lit ? IN_HL : IN_MEDGE, 245);
        if (in->screen_rgba[0] != NULL) {
            for (dy = 0; dy < fh; dy++) {
                for (dx = 0; dx < fw; dx++) {
                    const u8 *p = eidos_ui_screen(in, 0)
                                  + ((size_t)(srcy + dy * srch / fh) * 256 + (size_t)(srcx + dx * 128 / fw)) * 4;
                    u32 col = (u32)p[0] << 16 | (u32)p[1] << 8 | p[2];

                    if ((dy & 1) != 0) {
                        col = (col >> 1 & 0x7F7F7Fu) + (col >> 2 & 0x3F3F3Fu) + (col >> 3 & 0x1F1F1Fu);
                    }
                    ui_fill(c, x + dx, y + dy, 1, 1, col, 255);
                }
            }
        }
        if (lit) {
            int k;

            for (k = 0; k < 3; k++) {
                ui_fill(c, x + fw - 14 + k * 4, y + 8 - 2 * k, 3, 3 + 2 * k, IN_HL, 255);
            }
            sx = x;
            sy = y + fh / 2;
        }
    }
    /* the game's words beside the grid, the tail at the speaker */
    if (win != NULL) {
        int bh = ui_textbox_h(win), bw = gx - 14 < 260 ? gx - 14 : 260, bx = gx - 10 - bw, by;

        if (bh > 0 && bw > 80) {
            by = spk >= 0 ? sy - bh / 2 : gy;
            if (by < 6) by = 6;
            if (spk >= 0) {
                int t, ty = sy < by + 8 ? by + 8 : sy > by + bh - 8 ? by + bh - 8 : sy;

                for (t = 0; t < 10; t++) {
                    ui_fill(c, bx + bw - 2 + t, ty - (6 - t * 6 / 10), 1, 2 * (6 - t * 6 / 10) + 1, 0xFFFFFFu, 255);
                }
                (void)sx;
            }
            ui_textbox_draw(c, UI_TEXTBOX_NARRATION, bx, by, bw, win, -1, -1);
        }
    }
    all.x = 0; all.y = 0; all.w = cw; all.h = ch - ui_bar_h(c);
    if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 1, keys);
}

static void tvt_reset(void)
{
}

const EidosUiRecipe menu_recipe_tvt = {
    "xtransceiver_story", tvt_match, tvt_run, tvt_reset, 0
};

/* ------------------------------------------------------------------ */
/* The ending: the Hall of Fame, the staff roll, The End              */
/* ------------------------------------------------------------------ */

/*
 * The game clear (ov010 event_gameclear.c) runs the Hall of Fame (overlay
 * 180), the staff roll (181), the save screen (205) and The End (182);
 * mock-ups "hall_of_fame" and "credits".
 *
 *   Hall of Fame  each Pokemon: the game's type effect as one field the
 *                 window's height (the two screens' cameras made one,
 *                 sdk/ui_hof.c and the ov180 patch), the Pokemon at its
 *                 left, the style's plates for the game's two ("The Hall
 *                 of Fame!" top left, the name and level bottom right)
 *                 coming and going at the game's steps with its shake.
 *                 The champion: the game's lower screen as the world
 *                 (the Poke Ball, the trainer, the walking party), its two
 *                 bands the style's across the whole window.
 *   staff roll    the text of the game's two screens as one column in the
 *                 middle of the window, the upper screen's 3D scene the
 *                 window's world behind it.
 *   the save      its text window as the style's box on the plain ground.
 *   The End       its picture on its ground, which is the window's.
 *
 * The keys and the touch are the game's (A and B speed up or skip as the
 * game allows); a click is A.
 */
