/*
 * engine/ui/field/dark.c -- a dark or busy field, and the whiteout.
 */

#include "field.h"

extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));

/* ------------------------------------------------------------------ */
/* Apps that use the lower screen alone                                */
/* ------------------------------------------------------------------ */

/*
 * lower-only, the last recipe of all: no other recipe knows the scene, the
 * game has blanked the upper screen and draws on the lower one (the
 * C-Gear's Wireless and IR apps, the Xtransceiver's, their prompts).  The
 * lower screen fills the window instead of standing small beside a black
 * one: the largest whole scale that fits, centred, the pointer as the
 * stylus, a right click B.  It takes the scene after three such frames, so
 * a fade that darkens the upper screen first does not flicker to it.
 */
static int dark_screen(const u8 *s)
{
    int x, y;

    for (y = 4; y < 192; y += 9) {
        for (x = 3; x < 256; x += 7) {
            const u8 *p = s + ((size_t)y * 256 + (size_t)x) * 4;

            if (p[0] > 12 || p[1] > 12 || p[2] > 12) {
                return 0;
            }
        }
    }
    return 1;
}

static int busy_screen(const u8 *s)
{
    int x, y, n = 0;
    u32 first = 0;

    for (y = 4; y < 192; y += 9) {
        for (x = 3; x < 256; x += 7) {
            const u8 *p = s + ((size_t)y * 256 + (size_t)x) * 4;
            u32 v = (u32)p[0] << 16 | (u32)p[1] << 8 | p[2];

            if (n++ == 0) {
                first = v;
            } else if (v != first) {
                return 1;
            }
        }
    }
    return 0;
}

static int g_lower_frames;

int eidos_ui_battle_running(void) __attribute__((weak));    /* engine/ui/battle/ (the tests link recipes alone) */

static int lower_only_match(void)
{
    const EidosUiFrame *in = eidos_ui_frame_in();

    /* (a battle's upper screen is its 3D, which the screen's picture holds
     * as one placeholder colour: dark, though not blanked.  In the frames
     * between two battle menus this took the window and the held view kept
     * the game's lower screen for the rest of the gap, #75) */
    if (in == NULL || (eidos_ui_battle_running != NULL && eidos_ui_battle_running()) || in->screen_rgba[0] == NULL
        || in->screen_rgba[1] == NULL
        || !dark_screen(eidos_ui_screen(in, 0)) || !busy_screen(eidos_ui_screen(in, 1))) {
        g_lower_frames = 0;
        return 0;
    }
    if (++g_lower_frames < 3) {
        return 0;
    }
    field_logf_scene("lower-only");
    return 1;
}

static void lower_only_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    int cw = c->canvas->w, ch = c->canvas->h;
    float k = (float)ch / 192.0f;
    int sw = (int)(256.0f * k + 0.5f);
    int px = (cw - sw) / 2, mx, my;

    /* the game's lower screen is the world screen: the window's height,
     * centred, nothing of the 3D beside it */
    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 1;
    view->ds_only = 1;
    view->lower_only = 1;
    if (eidos_ui_held() && eidos_ui_mouse_pos(&mx, &my) && mx >= px && mx < px + sw
        && my >= 0 && my < ch) {
        eidos_ui_tap((int)((float)(mx - px) / k), (int)((float)my / k), 2);
    }
    if (field_right_click(in)) {
        eidos_ui_press(BW_KEY_B, 4);
    }
}

static void lower_only_reset(void)
{
    g_lower_frames = 0;
}

static const EidosUiRecipe recipe_lower_only = {
    "lower-only", lower_only_match, lower_only_run, lower_only_reset, 0
};

/*
 * The whiteout's message ("... scurried to a Pokemon Center ..."): the
 * game's whiteout event (ov010 SCRCMD_NETWORK_WhiteOutEventMain) writes it
 * on its upper screen over black while no field map runs, the lower screen
 * black.  It is that one screen at the window's height, centred, black
 * beside it, as the DS shows it; before, no recipe took it and the two DS
 * screens showed side by side.  The nurse's (or the mother's) heal that
 * follows runs in the field, under the field's own recipe.
 */

extern int ov010_SCRCMD_NETWORK_WhiteOutEventMain(void *event, u32 *seq, void *work) WEAK;

static int whiteout_match(void)
{
    const u8 *gs, *ev;
    int i;

    if (ui_game_system() == NULL
        || GAMESYSTEM_GetEvent == NULL || ov010_SCRCMD_NETWORK_WhiteOutEventMain == NULL) {
        return 0;
    }
    gs = ui_game_system();
    if (gs == NULL || rdp(gs, 0x20) != NULL) {
        return 0;                   /* a field map runs: the field's recipes */
    }
    ev = (const u8 *)GAMESYSTEM_GetEvent((void *)gs);
    for (i = 0; i < 6 && ev != NULL; i++) {
        if (*(void *const *)(ev + sizeof(void *)) == (void *)ov010_SCRCMD_NETWORK_WhiteOutEventMain) {
            field_logf_scene("whiteout");
            return 1;
        }
        ev = *(const u8 *const *)ev;
    }
    return 0;
}

static void whiteout_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    float s, ox, oy;

    (void)in;
    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;         /* the upper screen holds the message */
    view->ds_only = 1;
    /* the game's wireless signal icon (GFL_NET's, top right of its screen
     * while the radio is on): on the field the bar covers it; here the
     * screen is black around the words, so its corner is black too */
    field_world_place(c, &s, &ox, &oy);
    ui_fill(c, (int)(ox + 236.0f * s), (int)oy, (int)(20.0f * s) + 1, (int)(20.0f * s) + 1, 0x000000u, 255);
    {
        /* the message goes on at A; a click or a tap anywhere is A (a phone
         * has no A key here, and the screen took no touch: a loss left the
         * player on this screen for good) */
        static const char *const hints[] = { "A", "Next" };
        static const u32 keys[] = { BW_KEY_A };
        EidosUiRect all;

        all.x = 0;
        all.y = 0;
        all.w = c->canvas->w;
        all.h = c->canvas->h - ui_bar_h(c);
        if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        ui_hints(c, c->canvas->h - ui_bar_h(c), c->canvas->w, hints, 1, keys);
    }
}

static const EidosUiRecipe recipe_whiteout = {
    "whiteout", whiteout_match, whiteout_run, NULL, 0
};

const EidosUiRecipe *const ui_recipes_lower[] = { &recipe_whiteout, &recipe_lower_only };
const u32 ui_recipes_lower_count = 2;
