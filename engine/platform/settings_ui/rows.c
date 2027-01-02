/*
 * engine/platform/settings_ui/rows.c -- the rows of each tab.
 */

#include <stdlib.h>
#include "sui.h"
#include "discord_ipc.h"

#define TAB_NETWORK 5
#define TAB_EXTRAS 6

SuiState g_sui;

/* An option that does nothing in the game this program runs (games/): it has no row. */
extern int eidos_game_lacks_option(int id) __attribute__((weak));

/* One more row.  The list grows as it needs: the Mods section holds a
 * row per mod, per setting and per folder. */
void sui_add_row(int type, int arg, int arg2)
{
    if (type == ROW_OPTION && eidos_game_lacks_option != NULL && eidos_game_lacks_option(arg)) {
        return;
    }
    if (g_sui.nrows >= g_sui.rowcap) {
        int cap = g_sui.rowcap != 0 ? g_sui.rowcap * 2 : 32;
        Row *rows = (Row *)realloc(g_sui.rows, (size_t)cap * sizeof(Row));

        if (rows == NULL) {
            return;                 /* the row is dropped */
        }
        g_sui.rows = rows;
        g_sui.rowcap = cap;
    }
    g_sui.rows[g_sui.nrows].type = type;
    g_sui.rows[g_sui.nrows].arg = arg;
    g_sui.rows[g_sui.nrows].arg2 = arg2;
    g_sui.nrows++;
}

/*
 * A mod's option row, with its `heading` row above it when the option
 * starts a group: its heading is not empty and is not the heading of the
 * option shown above it (`group`, kept by the caller for the list it
 * builds), as the mode screens draw them.
 */
static void add_mod_option_row(u32 mod, u32 option, char *group, size_t n)
{
    const char *head = bw_mod_menu_option_heading(mod, option);

    if (head != NULL && head[0] != '\0' && strcmp(head, group) != 0) {
        sui_add_row(ROW_MOD_HEADING, (int)mod, (int)option);
    }
    snprintf(group, n, "%s", head != NULL ? head : "");
    sui_add_row(ROW_MOD_OPTION, (int)mod, (int)option);
}

/*
 * The Mods section: the port's own panel switch, then the installed mods in
 * load order, each with its switch, its own settings under its name and the
 * clear action; then the folders in the save directory that no installed mod
 * claims.
 */

static void build_mods_rows(void)
{
    u32 count = bw_mod_menu_count();
    u32 i, o;

    /* The run-status panel is the port's own: the mods fill it, and the
     * player hides it from here (docs/mod-services.md, "Run-status panel"). */
    sui_add_row(ROW_PANEL, 0, 0);
    for (i = 0; i < count; i++) {
        char group[64] = "";

        sui_add_row(ROW_MOD_SWITCH, (int)i, 0);
        for (o = 0; o < bw_mod_menu_option_count(i); o++) {
            if (bw_mod_menu_option_tab(i, o) < 0) {
                add_mod_option_row(i, o, group, sizeof group);
            }
        }
        if (bw_mod_menu_namespace_at(i)[0] != '\0') {
            sui_add_row(ROW_MOD_CLEAR, (int)i, 0);
        }
    }
    for (i = 0; i < bw_mod_menu_orphan_count(); i++) {
        sui_add_row(ROW_ORPHAN, (int)i, 0);
    }
    /* The installed mods folder and the reload: a mod dropped into the
     * folder, or a mod whose files changed, is picked up without leaving
     * the game. */
    sui_add_row(ROW_MOD_RELOAD, 0, 0);
    sui_add_row(ROW_MOD_FOLDER, 0, 0);
    sui_add_row(ROW_MOD_REVERT, 0, 0);
    /* The run restart: the mod layer's own restart (sdk/mod_restart.c) is
     * the port's own restart, and the menu offers it beside the mod
     * layer's other rows.  A restart ends the run, so the player is asked
     * first (the menu's own question). */
    sui_add_row(ROW_MOD_RESTART, 0, 0);
}

/* The Network section: the port's own settings for the network service, and
 * the input injection's limit, which is the port's own too: a mod may ask
 * for a press, and the player says how long a press may be (0 is off). */
static void build_net_rows(void)
{
    sui_add_row(ROW_NET_RELAY, 0, 0);
    sui_add_row(ROW_NET_RELAY_PORT, 0, 0);
    sui_add_row(ROW_NET_CONTROL_PORT, 0, 0);
    sui_add_row(ROW_INJECT_MAX, 0, 0);
    if (bw_mod_menu_manager()) {
        /* (the launcher updates its own game) */
        sui_add_row(ROW_OPTION, EIDOS_OPT_UPDATE_CHECK, 0);
    }
    if (bw_discord_available()) {
        sui_add_row(ROW_OPTION, EIDOS_OPT_DISCORD, 0);
    }
    sui_add_row(ROW_NET_DEFAULTS, 0, 0);
}

/* The code typed in the Join box, asked about before joining (metaxy's
 * code lookup): busy while the relay answers; what it said when the code
 * names nothing; the world it names (WORLD view). */
SuiWorldLook g_sui_look;

/* A mod's own tab: its options, buttons and rows of that tab that show
 * now (their `?key=value` holds; a `show` row has a text). */
static void build_modtab_rows(int k)
{
    u32 m, o;
    char group[64] = "";

    if (k < 0 || k >= g_sui_modtab_n) {
        return;
    }
    m = (u32)g_sui_modtab[k].mod;
    for (o = 0; o < bw_mod_menu_option_count(m); o++) {
        if (bw_mod_menu_option_tab(m, o) == g_sui_modtab[k].tab && bw_mod_menu_option_shown(m, o)) {
            add_mod_option_row(m, o, group, sizeof group);
        }
    }
}

/* What a mod tab shows: changes when the mod sets a row's text or an
 * answer changes a condition; the rows are built again then. */
u32 g_sui_modtab_sig;

u32 sui_modtab_sig(void)
{
    u32 m, o, h = 2166136261u;
    int k = g_sui.tab - TAB_MOD_BASE;

    if (g_sui.level != 1 || k < 0 || k >= g_sui_modtab_n) {
        return 0;
    }
    m = (u32)g_sui_modtab[k].mod;
    for (o = 0; o < bw_mod_menu_option_count(m); o++) {
        if (bw_mod_menu_option_tab(m, o) == g_sui_modtab[k].tab && bw_mod_menu_option_shown(m, o)) {
            h = (h ^ (o + 1u)) * 16777619u;
        }
    }
    return h;
}

/* The renderer in use draws the sun's and the moon's shadows (engine/g3d/hw3d.h): no row where it does not. */
extern int g3d_hw_gpu_draws(u32 snap_mask) __attribute__((weak));
#define SNAP_SUN 0x40u          /* hw3d.h's G3D_SNAP_SUN */
#define SNAP_AA  0x200u         /* hw3d.h's G3D_SNAP_AA */

static int sui_shadows_drawn(void)
{
    return g3d_hw_gpu_draws != NULL && g3d_hw_gpu_draws(SNAP_SUN);
}

/* ... and smooths the edges: not the Vita's, and not Native on a phone. */
static int sui_aa_drawn(void)
{
    return g3d_hw_gpu_draws != NULL && g3d_hw_gpu_draws(SNAP_AA);
}

void sui_build_rows(void)
{
    int i;

    g_sui.nrows = 0;
    if (g_sui.level == 0 || g_sui.tab == TAB_MODS) {
        /* the mods' tabs follow their switches, their order and a reload
         * at once (the Mods section is where those change) */
        sui_modtabs_build();
    }
    if (g_sui.level == 0) {
        for (i = 0; i < sui_strip_count(); i++) {
            sui_add_row(ROW_SECTION, strip_tab(i), 0);
        }
        return;
    }
    if (g_sui.tab >= TAB_MOD_BASE) {
        build_modtab_rows(g_sui.tab - TAB_MOD_BASE);
        return;
    }
    switch (g_sui.tab) {
    case 0:
        sui_add_row(ROW_OPTION, EIDOS_OPT_DISPLAY_MODE, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_DISPLAY_PIXEL_SCALE, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_DISPLAY_RESOLUTION, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_OUTLINES, 0);
        if (sui_shadows_drawn()) {
            sui_add_row(ROW_OPTION, EIDOS_OPT_SHADOWS, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_SHADOW_INTENSITY, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_LIGHT_COLOUR, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_GLOW, 0);
        }
        if (sui_aa_drawn()) {
            sui_add_row(ROW_OPTION, EIDOS_OPT_AA, 0);
        }
        if (eidos_settings_get(EIDOS_OPT_LAYOUT_ARRANGEMENT) == EIDOS_LAYOUT_ONE) {     /* (it is that layout's own) */
            sui_add_row(ROW_OPTION, EIDOS_OPT_FPS, 0);
        }
        sui_add_row(ROW_OPTION, EIDOS_OPT_GPU_2D, 0);
        if (getenv("EIDOS_SWITCH2") == NULL) {     /* (Switch 2 has no choice: platform.c) */
            sui_add_row(ROW_OPTION, EIDOS_OPT_RENDERER, 0);
        }
        sui_add_row(ROW_OPTION, EIDOS_OPT_FRAME_RATE, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_VSYNC, 0);
        break;
    case 1:
        sui_add_row(ROW_OPTION, EIDOS_OPT_LAYOUT_ARRANGEMENT, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_LAYOUT_SWAP, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_LAYOUT_GAP, 0);
        if (eidos_settings_get(EIDOS_OPT_LAYOUT_ARRANGEMENT) == EIDOS_LAYOUT_ONE) {
            sui_add_row(ROW_OPTION, EIDOS_OPT_UI_THEME, 0);
        }
        break;
    case 2:
        sui_add_row(ROW_OPTION, EIDOS_OPT_PAD_ICONS, 0);
        for (i = 0; i < eidos_settings_button_count(); i++) {
            if (eidos_settings_button(i)->mask != EIDOS_PAD_SPEECH) {
                sui_add_row(ROW_BIND, i, 0);
            }
        }
        /* (fast forward's control is the last of them: its three settings under it) */
        sui_add_row(ROW_OPTION, EIDOS_OPT_FAST_MODE, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_FAST_SPEED, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_FAST_SOUND, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_TOUCH_BARS, 0);
        break;
    case 3:
        sui_add_row(ROW_OPTION, EIDOS_OPT_SOUND_VOLUME, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_MUSIC_VOLUME, 0);
        if (ACC_ASK(acc_on)) {
            sui_add_row(ROW_OPTION, EIDOS_OPT_CUE_VOLUME, 0);
        }
        sui_add_row(ROW_OPTION, EIDOS_OPT_MENU_VOLUME, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_CRY_VOLUME, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_MOVE_VOLUME, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_MUTE_UNFOCUSED, 0);
        break;
    case TAB_ACCESS:
        sui_add_row(ROW_OPTION, EIDOS_OPT_SPEECH, 0);
        if (!ACC_ASK(acc_on)) {
            return;                 /* nothing to restore */
        }
        sui_add_row(ROW_OPTION, EIDOS_OPT_FOOTSTEPS, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_WALK_SOUNDS, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_PROGRESS, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_NAV_GUIDANCE, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_NAV_DETAIL, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_NAV_DIRECTIONS, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_NAV_HIDE_UNREACHABLE, 0);
        for (i = 0; i < eidos_settings_button_count(); i++) {
            if (eidos_settings_button(i)->mask == EIDOS_PAD_SPEECH) {
                sui_add_row(ROW_BIND, i, 0);
            }
        }
        break;
    case TAB_GAME:
        for (i = EIDOS_OPT_GAME_TEXT_SPEED; i <= EIDOS_OPT_GAME_BUTTON_MODE; i++) {
            sui_add_row(ROW_OPTION, i, 0);
        }
        break;
    case TAB_EXTRAS:
        sui_add_row(ROW_OPTION, EIDOS_OPT_EXTRAS_INSTANT_TEXT, 0);
        sui_add_row(ROW_OPTION, EIDOS_OPT_TRANSITIONS, 0);
        if (eidos_settings_get(EIDOS_OPT_LAYOUT_ARRANGEMENT) == EIDOS_LAYOUT_ONE) {
            /* the battle backdrop is the one-screen layout's own */
            sui_add_row(ROW_OPTION, EIDOS_OPT_BATTLE_BACKDROP, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_BATTLE_PLATFORMS, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_MOVE_COLOURS, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_EFFECT_COLOURS, 0);
            sui_add_row(ROW_OPTION, EIDOS_OPT_EXTRAS_EV_IV, 0);
            if (eidos_settings_get(EIDOS_OPT_BATTLE_BACKDROP) == 0) {
                /* the weather's fog is the real-map backdrop's own */
                sui_add_row(ROW_OPTION, EIDOS_OPT_WEATHER_HAZE, 0);
            }
        }
        break;
    case TAB_MODS:
        build_mods_rows();
        return;
    case TAB_NETWORK:
        build_net_rows();
        return;
    case TAB_SESSION:
        sui_build_session_rows();
        return;
    default:
        break;
    }
    sui_add_row(ROW_DEFAULTS, 0, 0);
}

void sui_build_rows_keep_cursor(void)
{
    int type = -1;
    int arg = 0, arg2 = 0;
    int i;

    if (g_sui.nrows > 0 && g_sui.cursor >= 0 && g_sui.cursor < g_sui.nrows) {
        type = g_sui.rows[g_sui.cursor].type;
        arg = g_sui.rows[g_sui.cursor].arg;
        arg2 = g_sui.rows[g_sui.cursor].arg2;
    }
    sui_build_rows();
    if (type < 0) {
        return;
    }
    /* the same row (a mod's options share its index: the option too), or
     * else the first of its kind */
    for (i = 0; i < g_sui.nrows; i++) {
        if (g_sui.rows[i].type == type && g_sui.rows[i].arg == arg && g_sui.rows[i].arg2 == arg2) {
            g_sui.cursor = i;
            sui_clamp_scroll();
            return;
        }
    }
    for (i = 0; i < g_sui.nrows; i++) {
        if (g_sui.rows[i].type == type && g_sui.rows[i].arg == arg) {
            g_sui.cursor = i;
            return;
        }
    }
    if (g_sui.cursor >= g_sui.nrows) {
        g_sui.cursor = g_sui.nrows > 0 ? g_sui.nrows - 1 : 0;
    }
    sui_clamp_scroll();
}
