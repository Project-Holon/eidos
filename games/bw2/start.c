/*
 * games/bw2/start.c -- a player's start: the data from their ROM, and the
 * folder of their saves and settings (engine/boot/main.c and profile.c are
 * Black's).  The reading of the ROM is install/, the window that asks for it
 * engine/platform/wizard.c; nothing of either is this game's but the table
 * games/bw2/family.c.
 */

#include "boot.h"

#include "family.h"
#include "profiles.h"
#include "start.h"

/* The one of the pair this program plays. */
static BwGame this_game(void)
{
    return bw_family.plays[1] ? BW_GAME_WHITE : BW_GAME_BLACK;
}

int bw2_start_data(BwSetupRequest *req, int window, char *data_dir, size_t n, int *status)
{
    char extract[BW_SETUP_PATH_MAX], data[BW_SETUP_PATH_MAX], code[5];

    req->game = this_game();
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
    if (bw_setup_game_of(extract, code) != BW_GAME_UNKNOWN && strchr(bw_family.regions, code[3]) == NULL) {
        fprintf(stderr, "eidos: %s holds another language's Pokemon %s (game code %s). eidos plays the %s for now.\n",
                extract, bw_family.wanted, code, bw_family.regions_text);
        *status = 1;
        return 0;
    }
    if (req->rom != NULL && !window) {
        *status = 0;                    /* --no-window --rom: the data was asked for, not the game */
        return 0;
    }
    return 1;
}

int bw2_start_profile(const char *profile, char *saves, size_t n)
{
    char user[1024], dir[BW_PROFILE_PATH_MAX], note[1200];

    if (profile != NULL) {
        snprintf(dir, sizeof dir, "%s", profile);
    } else if (boot_user_dir(user, sizeof user) != 0
               || bw_profile_prepare(user, this_game(), NULL, dir, sizeof dir, note, sizeof note) == BW_PROFILE_FAILED) {
        return -1;
    }
    if (snprintf(saves, n, "%s/saves", dir) >= (int)n || bw_plat_mkdirs(saves) != 0) {
        return -1;
    }
    /* the settings beside the saves, not among them (window.c) */
    if (snprintf(note, sizeof note, "%s/settings.ini", dir) < (int)sizeof note) {
        boot_setenv("EIDOS_SETTINGS", note);
    }
    bw_plat_crash_folder(dir, "");
    return 0;
}
