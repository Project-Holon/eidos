/*
 * engine/access/apps.c -- the larger and the rarer screens: the first
 * Pokemon, the PC, the Pokedex, the Trainer Card, the Town Map, the C-Gear,
 * the end of the game and the rest (acc_group_apps in access.h).
 *
 * Each has its reader in an apps_*.c file.  Here are their order, their keys,
 * and the note in the trace about a screen that nobody reads.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acc_binds.h"
#include "apps.h"
#include "offsets.h"
#include "spoken.h"
#include "apps_words.h"
#include "game_mem.h"
#include "game_state.h"
#include "input.h"
#include "ui.h"
#include "ui_lang.h"

#define SC_G  10                /* SDL's scancodes */
#define SC_N  17

#define CGEAR_TILES 7           /* IR, ONLINE, WIRELESS, C-GEAR (its power), SURVEY RADAR, TAG LOG, HELP; and
                                 * CUSTOMIZATION where the menu shows the player's board */
#define CGEAR_POWER 3

static const AccScreen *const k_screens[] = {
    &app_screen_starter, &app_screen_pc, &app_screen_dex, &app_screen_card, &app_screen_townmap,
    &app_screen_cgear_help, &app_screen_hall,
    &app_screen_record, &app_screen_call, &app_screen_typed, &app_screen_trade, &app_screen_words, &app_screen_touch, &app_screen_whiteout, &app_screen_plain,
    NULL
};

/* ------------------------------------------------------------------ */
/* A screen that nobody reads                                          */
/* ------------------------------------------------------------------ */

/* Two seconds of the interface showing a scene with no reader: one line in
 * the trace, for whoever looks for gaps.  The player hears nothing of it. */
static void silent_scene(void)
{
    static char noted[32][32];
    static const char *was;
    static u32 frames;
    static int n;
    const char *scene = eidos_ui_enabled() ? eidos_ui_scene_name() : NULL;
    int i;

    if (scene == NULL || acc_screen_name()[0] != '\0') {
        was = NULL;
        return;
    }
    if (scene != was) {
        was = scene;
        frames = 0;
        return;
    }
    if (++frames != 120u || n >= 32 || getenv("EIDOS_ACCESS_TRACE") == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (strcmp(noted[i], scene) == 0) {
            return;
        }
    }
    snprintf(noted[n++], sizeof noted[0], "%s", scene);
    fprintf(stderr, "access: silent scene %s\n", scene);
}

/* ------------------------------------------------------------------ */
/* The C-Gear's sheet, which only a pointer opens                      */
/* ------------------------------------------------------------------ */

static int g_tile = -1;

static int on_the_walk(void)
{
    const char *name;
    int state;

    return eidos_ui_enabled() && strcmp(eidos_ui_scene_name(), "field") == 0 && cgear_ui_tile(0, &name, &state);
}

static int cgear_key(unsigned mods)
{
    AccLine l;
    const char *name;
    int state, tiles;

    if (!on_the_walk()) {
        const u8 *field = (const u8 *)ui_game_field(), *sub = field != NULL ? (const u8 *)rdp(field, FIELD_SUBSCREEN) : NULL;

        if (sub != NULL && rd32(sub, SUB_MODE) == 1u) {        /* the lower screen of a player without one (ov030) */
            acc_say(ACC_NOW, ui_tr("You have no C-Gear yet."));
            return 1;
        }
        return 0;
    }
    if (mods & ACC_MOD_CTRL) {
        if (g_tile < 0 || !cgear_ui_tile(g_tile, &name, &state)) {
            acc_say(ACC_NOW, ui_tr("G chooses a part of the C-Gear first."));
        } else if (state == 0 && g_tile != CGEAR_POWER) {
            acc_say(ACC_NOW, ui_tr("The C-Gear is off."));  /* the game then takes its power button alone */
        } else {
            acc_say(ACC_NOW, cgear_ui_press(g_tile) ? name : ui_tr("not available"));
        }
        return 1;
    }
    tiles = cgear_ui_tile(CGEAR_TILES, &name, &state) ? CGEAR_TILES + 1 : CGEAR_TILES;
    g_tile = g_tile < 0 ? 0 : (g_tile + ((mods & ACC_MOD_SHIFT) ? tiles - 1 : 1)) % tiles;
    (void)cgear_ui_tile(g_tile, &name, &state);
    acc_line_start(&l);
    acc_part(&l, "%s", name);
    acc_part(&l, "%s", state == -2 ? ui_tr("not available") : state == 1 ? ui_tr("On") : state == 0 ? ui_tr("Off") : "");
    acc_position(&l, g_tile + 1, tiles);
    acc_line_say(&l, ACC_NOW);
    return 1;
}

/* The open menu's entry, or the frame of the board that gets its colour. */
static void cgear_tick(void)
{
    static const char *const k_color[] = { "dark", "IR", "WIRELESS", "ONLINE", "plain" };
    static CgearUiNow was;
    CgearUiNow n;
    AccLine l;

    if (!eidos_ui_enabled()) {
        return;
    }
    cgear_ui_now(&n);
    acc_line_start(&l);
    if (n.kind == CGEAR_UI_MENU && (was.kind != n.kind || was.cur != n.cur)) {
        if (was.kind != n.kind) {
            acc_part(&l, "%s", ui_tr("C-GEAR"));
        }
        acc_part(&l, "%s", n.name);
        acc_part(&l, "%s", n.state);
        acc_position(&l, n.cur + 1, n.n);
    } else if (n.kind == CGEAR_UI_ROWS && (was.kind != n.kind || was.cur != n.cur || was.col != n.col)) {
        const int moved = was.kind != n.kind || was.cur != n.cur;

        if (was.kind != n.kind) {
            acc_part(&l, "%s", ui_tr("CUSTOMIZATION"));
        }
        if (moved) {
            acc_part(&l, "%s", n.name);
        }
        if (n.row > 0) {
            acc_position(&l, n.col + 1, n.row);
        }
    } else if (n.kind == CGEAR_UI_COLORS) {
        const int moved = was.kind != n.kind || was.col != n.col || was.row != n.row;

        if (was.kind != n.kind) {
            acc_part(&l, "%s", ui_tr("CUSTOMIZATION"));
        }
        if (moved || was.color != n.color) {
            acc_part(&l, "%s", ui_tr(k_color[n.color]));
        }
        if (moved) {
            acc_part(&l, ui_trf("row %d column %d"), n.row + 1, n.col + 1);
        }
        if (n.refused && (moved || !was.refused)) {
            acc_part(&l, "%s", n.words);
        }
        if (was.kind == n.kind && was.shape != n.shape) {
            acc_part(&l, "%s", ui_tr("Shape"));
            acc_position(&l, n.shape + 1, 5);
        }
    }
    if (l.n > 0) {
        acc_line_say(&l, ACC_NOW);
    }
    was = n;
    was.name = was.state = was.words = "";      /* (they are the page's) */
}

/* ------------------------------------------------------------------ */
/* The group                                                           */
/* ------------------------------------------------------------------ */

static void apps_tick(void)
{
    static int started;

    if (!started) {
        started = 1;
        app_takers_start();
    }
    acc_drawn_frame();
    app_map_keys();
    app_dowsing_tick();
    app_show_tick();
    cgear_tick();
    silent_scene();
}

static int apps_key(int sc, unsigned mods)
{
    if (app_map_flies()) {
        /* the towns one can fly to, as the list of things on the walk */
        if (sc == SC_L || sc == SC_J) {
            app_map_step(sc == SC_L ? 1 : -1);
            return 1;
        }
        if (sc == SC_K) {
            (void)bw_input_inject(BW_KEY_A, 3);
            return 1;
        }
    }

    if (sc == SC_N && strcmp(acc_screen_name(), "field") == 0) {
        if (!app_board_read()) {
            acc_say(ACC_NOW, ui_tr("No news board here."));
        }
        return 1;
    }
    return sc == SC_G ? cgear_key(mods) : 0;
}

static const char *apps_help(void)
{
    const char *now = acc_screen_name();

    if (strcmp(now, app_screen_pc.name) == 0) {
        return acc_keys(ui_tr("PC: {A} picks up and puts down, {X} the menu, {Y} the summary, {L} and {R} the boxes, "
                              "{SELECT} the box list."));
    }
    if (strcmp(now, app_screen_dex.name) == 0) {
        return acc_keys(ui_tr("Pokedex: {LEFT} and {RIGHT} turn the entry's pages, "
                              "{L} and {R} the season of the area page."));
    }
    if (strcmp(now, app_screen_townmap.name) == 0) {
        return acc_keys(ui_tr("Town Map: {L} and {R} go from place to place."));
    }
    return on_the_walk() ? ui_tr("G: the C-Gear's parts, Shift G back, Control G opens one. N: the news board of a gate.") : NULL;
}

static unsigned apps_at(void)
{
    if (app_map_flies()) {
        return ACC_AT_FLY;
    }
    if (strcmp(acc_screen_name(), "field") != 0) {
        return 0;
    }
    return ACC_AT_FIELD | (on_the_walk() ? ACC_AT_GEAR : 0u);
}

static void apps_off(void)
{
    acc_print_forget();
    acc_touch_forget();
}

const AccGroup acc_group_apps = { "apps", k_screens, apps_tick, apps_key, apps_help, apps_off, apps_at };
