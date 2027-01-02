/*
 * games/bw2/start.c -- a player's start: which game, the data from their ROM,
 * and the folder of their saves and settings.  The profiles and the change of
 * the game are Black's own (engine/boot/profile.c and pairs.c), the reading of
 * the ROM is install/, the window that asks for it engine/platform/wizard.c.
 */

#include "../../engine/boot/serve.h"
#include "boot.h"

#include "family.h"
#include "mod_menu.h"
#include "profiles.h"
#include "save_move.h"
#include "start.h"
#include "title_menu.h"

/* engine/boot/run.c's, for profile.c */
BootRunNext g_boot_run_next = BOOT_RUN_TITLE;
int g_boot_restart_pending;
int g_boot_game_switch_pending;
int g_boot_run_quick;

static int g_menu_queued;       /* the title menu took the logos' place */

/* The one of the pair a start with no game named plays. */
static BwGame this_game(void)
{
    return bw_game_played(BW_GAME_BLACK2) ? BW_GAME_BLACK2 : BW_GAME_WHITE2;
}

int bw2_start_standalone(void)
{
    return g_boot_standalone;
}

int bw2_start_args(int argc, char **argv, int test, int *status)
{
    int i;

    *status = 0;
    boot_crash_folder(0);           /* (the user folder until the profile is known) */
    for (i = 1; i < argc; i++) {
        (void)boot_launcher_arg(argc, argv, &i, 1);
    }
    g_boot_standalone = !test && (g_boot_standalone_flag || !g_boot_profile_given);
    if (g_boot_tidy_only != NULL) {
        char note[1200];
        const int r = bw_saves_tidy(g_boot_tidy_only, note, sizeof note);

        fprintf(stderr, "eidos: %s\n", r == 0 ? "The saves are in order already." : note);
        *status = r < 0 ? 1 : 0;
        return 0;
    }
    if (test) {
        return 1;
    }
    if (boot_hand_over(boot_game_of_start(argc, argv, g_boot_standalone), 0)) {
        return 0;
    }
    bw_mod_menu_set_manager(g_boot_standalone);
    boot_profile_first(argc, argv);
    boot_last_layout_find(argc, argv);
    boot_serve_setup();
    boot_preview_setup();
    boot_test_saves_setup();
    boot_share_reference("handler_params.json");
    boot_share_reference("features.json");
    if (g_boot_profile_given) {
        boot_crash_folder(1);
    }
    return 1;
}

int bw2_start_data(BwSetupRequest *req, int window, char *data_dir, size_t n, int *status)
{
    char extract[BW_SETUP_PATH_MAX], data[BW_SETUP_PATH_MAX], code[5];
    int game, menu = 0;
    const int given = boot_given_game(&menu);

    if (given != BW_GAME_UNKNOWN && menu) {
        /* from the other module, with the VERSION flag: that game, whatever
         * the program was started with, at its title menu */
        memset(req, 0, sizeof *req);
        req->game = (BwGame)given;
        g_boot_run_next = BOOT_RUN_MENU;
    } else if (req->game == BW_GAME_UNKNOWN && req->rom == NULL && req->data_root == NULL) {
        if (g_boot_profiles && g_boot_profile_game != 0) {
            req->game = (BwGame)g_boot_profile_game;
        } else if (!g_boot_profiles) {
            req->game = this_game();
        }
    }
    /* (a hidden run is a test: it says what is missing instead of asking,
     * but for the test of that window itself) */
    if (!window || (getenv("EIDOS_WINDOW_HIDDEN") != NULL && getenv("EIDOS_SETUP_KEYS") == NULL)) {
        req->no_window = 1;
    }
    if (!eidos_firstrun(req, data_dir, n, status)) {
        return 0;
    }
    /* a folder named for this run is taken at its word: another language's
     * data would stop the game much later, with no word of why */
    bw_setup_split(data_dir, extract, sizeof extract, data, sizeof data);
    game = bw_setup_game_of(extract, code);
    if (boot_hand_over(game, 0)) {
        *status = 0;
        return 0;                       /* (the first-run window took the other pair's ROM) */
    }
    if (game != BW_GAME_UNKNOWN && strchr(bw_family_here->regions, code[3]) == NULL) {
        fprintf(stderr, "eidos: %s holds another language's Pokemon %s (game code %s). eidos plays the %s for now.\n",
                extract, bw_games_wanted(), code, bw_family_here->regions_text);
        *status = 1;
        return 0;
    }
    if (req->rom != NULL && !window) {
        *status = 0;                    /* --no-window --rom: the data was asked for, not the game */
        return 0;
    }
    boot_profile_use(game);
    boot_game_note(game);
    fprintf(stderr, "eidos: Pokemon %s (%s) from %s; saves in %s%s\n",
            game != BW_GAME_UNKNOWN ? bw_setup_game_title((BwGame)game) : "of an unknown version",
            code[0] != '\0' ? code : "no header", extract, bw_save_dir(), g_boot_standalone ? "; standalone" : "");
    return 1;
}

void bw2_start_frame(u64 frame)
{
    boot_game_test_step(frame);
    boot_game_add_step();
    if (g_boot_game_switch_pending) {
        g_boot_game_switch_pending = 0;
        boot_game_switch_now();
        return;
    }
    if (g_boot_run_next == BOOT_RUN_MENU && !g_menu_queued) {
        g_menu_queued = bw2_title_menu_step();
        if (g_menu_queued) {
            g_boot_run_next = BOOT_RUN_TITLE;
            g_menu_queued = 0;
        }
    }
}
