/*
 * engine/boot/launcher.c -- the launcher's arguments (docs/distribution.md).
 */

#include "serve.h"
#include "boot.h"

int boot_launcher_arg(int argc, char **argv, int *i, int apply)
{
    const char *a = argv[*i];

    if (strcmp(a, "--standalone") == 0) {
        g_boot_standalone_flag = 1;
        return 1;
    }
    if (strcmp(a, "--tidy-saves") == 0 && *i + 1 < argc) {
        /* for the launcher: that saves folder put in order (sdk/save_tidy.h),
         * one line that says what was done, and no game */
        g_boot_tidy_only = argv[++*i];
        return 1;
    }
    if (boot_serve_arg(argc, argv, i)) {
        return 1;                       /* --preview-serve and its words (serve.c) */
    }
    if (strcmp(a, "--test-saves") == 0 && *i + 1 < argc) {
        /* for kenon: a mod's test runs keep their own saves and settings
         * in this folder (boot_test_saves_setup) */
        g_boot_test_saves = argv[++*i];
        return 1;
    }
    if (strcmp(a, "--preview-move") == 0 && *i + 1 < argc) {
        /* for kenon: a battle that plays this move's animation over and
         * over (sdk/move_anims.h), on a copy of the profile's save */
        g_boot_preview_move = (unsigned)strtoul(argv[++*i], NULL, 10);
        if (g_boot_preview_move == 0) {
            fprintf(stderr, "eidos: --preview-move: '%s' is not a move id\n", argv[*i]);
            exit(2);
        }
        return 1;
    }
    if (strcmp(a, "--preview-species") == 0 && *i + 2 < argc) {
        g_boot_preview_a = (unsigned)strtoul(argv[++*i], NULL, 10);
        g_boot_preview_b = (unsigned)strtoul(argv[++*i], NULL, 10);
        if (g_boot_preview_a == 0 || g_boot_preview_b == 0) {
            fprintf(stderr, "eidos: --preview-species: two species ids, the attacker's and the defender's\n");
            exit(2);
        }
        return 1;
    }
    if (strcmp(a, "--import-old-saves") == 0) {
        /* for the launcher: a plain start's old saves into their game's
         * profile (install/profiles.h), one line that says what was done,
         * and no game */
        g_boot_import_only = 1;
        return 1;
    }
    if (strcmp(a, "--profile-dir") == 0 && *i + 1 < argc) {
        const char *dir = argv[++*i];

        g_boot_profile_given = 1;
        if (apply) {
            char path[1024];

            snprintf(path, sizeof path, "%s/saves", dir);
            (void)bw_plat_mkdirs(path);
            boot_setenv("BW_SAVE_DIR", path);
            snprintf(path, sizeof path, "%s/mods", dir);
            (void)bw_plat_mkdirs(path);
            boot_setenv("EIDOS_MODS_DIR", path);
            snprintf(path, sizeof path, "%s/settings.ini", dir);
            boot_setenv("EIDOS_SETTINGS", path);
        }
        return 1;
    }
    if (strcmp(a, "--join") == 0 && *i + 1 < argc) {
        const char *code = argv[++*i];

        if (apply) {
            bw_mod_title_request_join(code);
        }
        return 1;
    }
    if (strncmp(a, "eidos://join/", 13) == 0) {
        if (apply) {
            bw_mod_title_request_join(a + 13);
        }
        return 1;
    }
    if (strcmp(a, "--console") == 0) {
        if (apply) {
            bw_plat_console_open();
        }
        return 1;
    }
    return 0;
}
