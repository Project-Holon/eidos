/*
 * engine/ui/menus/demo3d.c -- the 3D demos.
 */

#include "menus.h"

/* ------------------------------------------------------------------ */
/* The 3D demos                                                        */
/* ------------------------------------------------------------------ */

/*
 * The 3D demo player (overlay 203, ov203/demo3d.c: the Nimbasa City Ferris
 * wheel, the Royal Unova and the others the scripts start through
 * EVENT_FIELD_PROCLINK_CreateCommExitEvent).  The scene is the game's 3D on
 * its upper screen; the lower one holds nothing to read.  It fills the
 * window as the field does; before, no recipe knew it and the two DS
 * screens showed (#24).
 *
 * N's Castle rises and the dragons leave it over both screens: the 3D is on
 * one screen a frame, and this layout shows one view of its own every frame
 * (stubs/ov/patch_ov203_demo3d_engine.c).  Those scenes' only 2D is a black
 * cover that keeps the upper screen dark until its part begins: left out.
 */
extern void bw_ui_demo3d_mark(void) __attribute__((weak));         /* sdk/ui_demo3d.c */
extern int  bw_ui_demo3d_double(void) __attribute__((weak));

static int demo3d_match(void)
{
    void *gs = ui_game_system(), *cur;

    if (gs == NULL || (cur = ui_procsys_top(rdp(gs, GAMESYS_PROCSYS))) == NULL || rd32(cur, 0x08) < 2u) {
        return 0;
    }
    return (int)rd32(cur, 0x04) == 203;
}

/* What another game shows over a scene, of the lower screen
 * (games/bw2/ui/sets/menus/cruise.c). */
void demo3d_own(EidosUiCtx *c)
{
    (void)c;
}

static void demo3d_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    (void)in;
    if (bw_ui_demo3d_mark != NULL) {
        bw_ui_demo3d_mark();
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;
    if (bw_ui_demo3d_double != NULL && bw_ui_demo3d_double()) {
        view->follow_3d = 1;
        view->hide_2d = 1;
    }
    demo3d_own(c);
}

const EidosUiRecipe menu_recipe_demo3d = {
    "demo3d", demo3d_match, demo3d_run, NULL, 0
};
