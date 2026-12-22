/*
 * engine/ui/menus/vs.c -- a link battle's VS screen.
 */

#include "menus.h"

/* ------------------------------------------------------------------ */
/* A link battle's VS screen                                           */
/* ------------------------------------------------------------------ */

/*
 * The VS screen before a link battle (overlay 213, ov213/comm_btl_demo_*.c:
 * the two trainers' names and Poke Balls, the VS emblem) is drawn by the
 * game on its upper screen.  It is the world the window shows, as high as
 * the window, and each of its rows is carried out to the window's sides in
 * the colour it has near the screen's edge (its dark backdrop, the line
 * across the middle), so it fills the window.
 */
#define VS_OVERLAY 213

/* In a link battle the VS screen runs on the battle record event's own
 * proc system (ov008 EVENT_BATTLE_REC_SAVE_ProcMain: its proc work's
 * procsys 0x00), under a proc of no overlay; the Wi-Fi match pushes it as
 * the proc on top. */
static int ds_main_ptr(const void *p)
{
    return bw_ds_game_ptr(p);
}

static int vs_match(void)
{
    void *gs, *cur, *w, *ps, *inner;

    if (app_work(VS_OVERLAY) != NULL) {
        return 1;
    }
    if (!MN_GAME || !bw_overlay_is_loaded(VS_OVERLAY) || (gs = ui_game_system()) == NULL
        || (cur = ui_procsys_top(rdp(gs, GAMESYS_PROCSYS))) == NULL || rd32(cur, 0x04) != 0xFFFFFFFFu) {
        return 0;
    }
    w = rdp(cur, 0x14);
    ps = ds_main_ptr(w) ? rdp(w, 0x00) : NULL;
    inner = ds_main_ptr(ps) ? rdp(ps, 0x08) : NULL;
    return ds_main_ptr(inner) && (int)rd32(inner, 0x04) == VS_OVERLAY && rd32(inner, 0x08) >= 2u;
}

/* A pixel of the screen picture, the 3D's stand-in colour (the GPU draws
 * the 3D after: a bright green) read as the VS screen's own backdrop. */
static u32 vs_px(const u8 *p)
{
    if (p[1] > 140 && p[0] < 140 && p[2] < 140) {
        return 0x000010u;
    }
    return (u32)p[0] << 16 | (u32)p[1] << 8 | p[2];
}

static void vs_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *scr = eidos_ui_screen(in, 0);
    int cw = c->canvas->w, ch = c->canvas->h, dw = ch * 256 / 192, x0 = (cw - dw) / 2, y;

    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;
    if (scr == NULL || x0 <= 0) {
        return;
    }
    /* each row out to the window's sides in the colour it has a few
     * pixels in from the screen's edge (the outermost columns are not its
     * picture): the dark backdrop, the line across the middle */
    for (y = 0; y < ch; y++) {
        const u8 *row = scr + (size_t)(y * 192 / ch) * 256 * 4;

        ui_fill(c, 0, y, x0 + 4, 1, vs_px(row + 8 * 4), 255);
        ui_fill(c, x0 + dw - 4, y, cw - (x0 + dw - 4), 1, vs_px(row + 247 * 4), 255);
    }
}

static void vs_reset(void)
{
}

const EidosUiRecipe menu_recipe_vs = {
    "link_vs", vs_match, vs_run, vs_reset, 0
};
