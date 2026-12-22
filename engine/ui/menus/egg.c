/*
 * engine/ui/menus/egg.c -- an Egg hatching.
 */

#include "menus.h"

extern void g2d_hw_hide_main_bgs(u32 mask) MN_WEAK;

/* ------------------------------------------------------------------ */
/* Egg hatching                                                        */
/* ------------------------------------------------------------------ */

/*
 * An Egg hatching (overlay 215, ov215/egg_demo_*.c; mock-up "egg_hatch"):
 * the game's own scene (the Egg, its cracks, the flash, the Pokemon) is
 * the world the window shows, its words are the white box at the bottom, and its yes/no is
 * a white list at the box's right end.  The game's windows are left out of
 * its screen.  The keys are the game's; a click on YES or NO moves the
 * game's cursor there with its keys and presses A, a click elsewhere is A.
 *
 * EggDemoWork (ov215/egg_demo_types.h): window 0x58 (the words, a BmpWin
 * on BG1), bmpMenu 0x78 (the yes/no, BmpMenu: cursor 0x2D).
 */
#define EGG_OVERLAY 215

static int egg_match(void)
{
    return app_work(EGG_OVERLAY) != NULL;
}

static void egg_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Next" };
    static const u32 keys[] = { BW_KEY_A };
    const u8 *w = (const u8 *)app_work(EGG_OVERLAY), *win, *menu;
    int cw = c->canvas->w, ch = c->canvas->h, bh = 0, bw, bx, by, i, clicked = 0;
    EidosUiRect all;

    g_menu_frame = in->frame;
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 0;
    if (w == NULL) {
        return;
    }
    if (g2d_hw_hide_main_bgs != NULL) {
        g2d_hw_hide_main_bgs(0x2u);         /* the game's windows: BG1 */
    }
    /* the scene: the game's upper screen is the world (its 3D and its
     * backdrop), the windows left out */
    /* the words and the yes/no */
    win = (const u8 *)rdp(w, 0x58);
    menu = (const u8 *)rdp(w, 0x78);
    bw = cw - 16 < 300 ? cw - 16 : 300;
    bx = (cw - bw) / 2;
    if (win != NULL && (bh = ui_textbox_h(win)) > 0) {
        by = ch - ui_bar_h(c) - 6 - bh;
        ui_textbox_draw(c, UI_TEXTBOX_NARRATION, bx, by, bw, win, -1, -1);
        if (menu != NULL && rd32(w, 0x20) == 1) {
            int cur = menu[0x2D] & 1, lw = 70, lh = 4 + 2 * 18 + 4, lx = bx + bw - lw, ly = by - 3 - lh;

            ui_panel(c, lx, ly, lw, lh, UI_CUT_TL | UI_CUT_BR, 6, 0xFFFFFFu, 0x9698A0u, 255);
            for (i = 0; i < 2; i++) {
                EidosUiRect r;
                const char *lab = ui_game_text(2, 69, 30u + (u32)i);
                int st, lit;

                r.x = lx + 3; r.y = ly + 4 + i * 18; r.w = lw - 6; r.h = 18;
                st = eidos_ui_hit(r);
                lit = (st & EIDOS_UI_HOVER) || (eidos_ui_keys_lit() && i == cur);
                if (lit) {
                    ui_panel(c, r.x, r.y - 1, r.w, 18, UI_CUT_TL | UI_CUT_BR, 5, 0xBFE2EAu, IN_HL, 255);
                    ui_fill(c, r.x + 3, r.y + 2, 3, 12, IN_HL, 255);
                }
                ui_text(c, r.x + 10, r.y - (lit ? 1 : 0) + ui_text_y(18, UI_FONT_LARGE),
                        lab[0] != '\0' ? lab : (i == 0 ? ui_tr("YES") : ui_tr("NO")), 0x42424Au, 0xADADB5u, UI_FONT_LARGE, 1);
                if (st & EIDOS_UI_CLICK) {
                    clicked = 1;
                    if (i == cur) {
                        eidos_ui_press(BW_KEY_A, 2);
                    } else {
                        eidos_ui_press(i == 0 ? BW_KEY_UP : BW_KEY_DOWN, 2);
                        menu_pend_press(BW_KEY_A, 6);
                    }
                }
            }
        }
    }
    menu_pend_pump();
    all.x = 0; all.y = 0; all.w = cw; all.h = ch - ui_bar_h(c);
    if (!clicked && (eidos_ui_hit(all) & EIDOS_UI_CLICK)) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 1, keys);
}

static void egg_reset(void)
{
}

const EidosUiRecipe menu_recipe_egg = {
    "egg_hatch", egg_match, egg_run, egg_reset, 0
};
