/*
 * engine/boot/pairs.c -- the four games of one program: Black and White are
 * one game module, Black 2 and White 2 the other (host/main.c, "The
 * modules"; install/family.h).
 *
 * The change from one to the other is the host's.  This file is the module's
 * side of it: which game a start is for, handing over to the other module,
 * and what that one was started with.  In a build that is not the wasm32
 * module (a test program of one pair) there is nothing to hand over to.
 */

#include "boot.h"
#include "family.h"
#if defined(__wasm__)
#include "wasm_host.h"
#endif

/* The game the other module left for (BW_GAME_*), 0 for the program's own
 * start.  *menu: straight to the title menu, as the VERSION flag goes. */
int boot_given_game(int *menu)
{
#if defined(__wasm__)
    const int given = bw_host_game_given();
#else
    const int given = 0;
#endif

    if (menu != NULL) {
        *menu = (given & 0x100) != 0;
    }
    return given & 0xFF;
}

/* This module began because the player changed the game (the speech says
 * which one it is now). */
int eidos_boot_came_over(void)
{
    int menu;

    return boot_given_game(&menu) != BW_GAME_UNKNOWN && menu;
}

/* `game` is the other pair's, and the program has it: this module ends (the
 * caller closes what is open and leaves) and that one starts.  0: it is this
 * module's own, or there is no other. */
int boot_hand_over(int game, int menu)
{
    if (game <= BW_GAME_UNKNOWN || game >= BW_GAMES || bw_family_of(game) == bw_family_here) {
        return 0;
    }
#if defined(__wasm__)
    if (bw_host_game_next(game, menu)) {
        fprintf(stderr, "eidos: Pokemon %s comes next\n", bw_setup_game_title((BwGame)game));
        return 1;
    }
#else
    (void)menu;
#endif
    return 0;
}

/* A run that begins at the title menu: the frames until the menu has its
 * screens on are not shown.  They hold no picture (a DS screen that is off
 * is white), and the window still has the one of the game the player came
 * from. */
int boot_menu_coming(void)
{
    static int waiting;

    if (g_boot_run_next == BOOT_RUN_MENU) {
        waiting = 1;
    } else if (waiting && ((io_raw_read(0x04000000u, 4) >> 16) & 3u) != 0u) {   /* DISPCNT: the display mode, 0 is off */
        waiting = 0;
    }
    return waiting;
}

/* The menu's process begins now.  In the game the title screen has faded
 * both screens to black before it, and the menu's own fade goes up from
 * there: without this its first two frames stood at full light. */
void boot_menu_dark(void)
{
    io_raw_write(0x0400006Cu, 2, 0x8010u);      /* MASTER_BRIGHT: down, by 16 */
    io_raw_write(0x0400106Cu, 2, 0x8010u);
}

/* The game a start is for, as far as the arguments and the install say it
 * without a window: --game, the ROM of --rom, else the folder the setup
 * resolves.  BW_GAME_UNKNOWN on a first start of all, which knows it only
 * after the first-run window. */
int boot_game_of_start(int argc, char **argv, int follow_last)
{
    BwSetupRequest pre;
    BwSetupResolved r;
    char code[5], note_env[BW_SETUP_PATH_MAX], found[BW_SETUP_PATH_MAX];
    int i, menu = 0;
    const int given = boot_given_game(&menu);

    if (given != BW_GAME_UNKNOWN && menu) {
        return given;
    }
    memset(&pre, 0, sizeof pre);
    for (i = 1; i < argc; i++) {
        (void)bw_setup_parse_arg(&pre, argc, argv, &i);
    }
    pre.follow_last = follow_last;
    if (pre.data_root == NULL && bw_os_getenv("BW_DATA_ROOT", note_env, sizeof note_env) == NULL
        && boot_built_data(&pre)[0] != '\0') {
        pre.data_root = boot_built_data(&pre);
    }
    if (pre.game != BW_GAME_UNKNOWN) {
        return pre.game;
    }
    if (pre.rom != NULL && bw_rom_peek_code(pre.rom, code) == 0) {
        return bw_setup_game_of_code(code);
    }
    if (bw_setup_resolve(&pre, &r) != 0) {
        return BW_GAME_UNKNOWN;
    }
    if (follow_last && r.state != BW_ROOT_OK && (r.source == BW_SOURCE_CONFIG || r.source == BW_SOURCE_DEFAULT)) {
        /* no word of the game played last, and no data where this pair's
         * would be: the first game whose data is there */
        for (i = BW_GAME_BLACK; i < BW_GAMES; i++) {
            if (bw_game_played(i) && bw_setup_find_game((BwGame)i, found, sizeof found) == 0) {
                return i;
            }
        }
    }
    return bw_setup_game_of(r.extract_dir, NULL);
}
