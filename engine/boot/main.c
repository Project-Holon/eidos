/*
 * engine/boot/main.c -- the program: its arguments, then the run.
 */

#include "serve.h"
#include "boot.h"
#include "check_mod.h"
#include "vfs_borrow.h"
#include "vita_step.h"

u64         g_boot_shots[BOOT_MAX_SHOTS];
int         g_boot_shot_count;
const char *g_boot_shot_dir = ".";
/* --mod FOLDER: run with that one mod only (the player's mod list is not
 * read); --mod-log FILE: everything the port writes to stderr, the mod
 * loader's reports and the mods' own log lines with it, goes to FILE.
 * Both are for a mod tool's "run in eidos" (kenon). */
const char *g_boot_only_mod;
static const char *g_mod_log;
/* --g3d-trace N: the 3D command trace of frame N (hw3d.c g3d_hw_trace). */
u64         g_boot_trace_frame;
int         g_boot_trace_on;

/*
 * --press NAME@FRAME[:HOLD] and --input FILE: timed input as the text
 * script sdk/input.h reads ("<frame> press <buttons> [<hold>]"), so a run
 * can walk past the title screen with no window and repeat exactly.
 */
char g_boot_input_script[262144];   /* --input and --press, joined */

static int add_input_text(const char *line)
{
    size_t have = strlen(g_boot_input_script);
    size_t add = strlen(line);

    if (have + add + 2 > sizeof(g_boot_input_script)) {
        return -1;
    }
    memcpy(g_boot_input_script + have, line, add);
    g_boot_input_script[have + add] = '\n';
    g_boot_input_script[have + add + 1] = '\0';
    return 0;
}

/* "START@4800" or "A+B@5000:10": press the buttons at that frame, held for
 * HOLD frames (default 4). */
static int parse_press(const char *arg)
{
    char buttons[64];
    char line[128];
    const char *at = strchr(arg, '@');
    unsigned long frame, hold = 4;
    char *end = NULL;

    if (at == NULL || (size_t)(at - arg) >= sizeof(buttons) || at == arg) {
        return -1;
    }
    memcpy(buttons, arg, (size_t)(at - arg));
    buttons[at - arg] = '\0';
    frame = strtoul(at + 1, &end, 10);
    if (end == at + 1) {
        return -1;
    }
    if (*end == ':') {
        const char *h = end + 1;
        hold = strtoul(h, &end, 10);
        if (end == h) {
            return -1;
        }
    }
    if (*end != '\0') {
        return -1;
    }
    snprintf(line, sizeof(line), "%lu press %s %lu", frame, buttons, hold);
    return add_input_text(line);
}

static int read_input_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    char line[512];

    if (fp == NULL) {
        return -1;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (add_input_text(line) != 0) {
            fclose(fp);
            return -1;
        }
    }
    fclose(fp);
    return 0;
}

/* "N[,N...]": the frames --screenshot names.  0 on success. */
static int parse_shots(const char *list)
{
    const char *p = list;

    while (*p != '\0') {
        char *end = NULL;
        unsigned long long n = strtoull(p, &end, 10);

        if (end == p || g_boot_shot_count >= BOOT_MAX_SHOTS) {
            return -1;
        }
        g_boot_shots[g_boot_shot_count++] = (u64)n;
        p = end;
        if (*p == ',') {
            p++;
        } else if (*p != '\0') {
            return -1;
        }
    }
    return g_boot_shot_count > 0 ? 0 : -1;
}

static void usage(void)
{
    fprintf(stderr, "usage: eidos_boot [--data-root PATH] [--frames N] [--window] "
                    "[--watchdog SECONDS] [--screenshot N[,N...]] "
                    "[--screenshot-dir DIR] [--g3d-trace N] [--keep-going] [--press BUTTONS@FRAME[:HOLD]] "
                    "[--input SCRIPT] [--fullscreen|--borderless|--windowed] "
                    "[--resolution N|auto] [--pixel-scale N|auto] "
                    "[--layout vertical|horizontal|one] [--two-screens] [--swap-screens] "
                    "[--gap N] [--volume N] [--speech on|off] [--mod FOLDER] [--mod-log FILE] [--standalone]\n"
                    "       eidos_boot --check-mod PATH [--json] [--data-root PATH]...\n");
    fputs(bw_setup_usage(), stderr);
}

/*
 * The launcher's arguments (docs/distribution.md), read before anything
 * else reads the settings or the save folder:
 *
 *   --profile-dir DIR   the profile: saves in DIR/saves, mods in DIR/mods,
 *                       settings in DIR/settings.ini
 *   --join CODE         the title menu joins that game at once
 *   eidos://join/CODE   the same, as an invite link hands it over
 *   --console           a console window for the program's messages (a
 *                       release build on Windows opens none)
 *
 * They are the player's own run, so they do not stop the window from
 * opening (a tool's arguments do).  1 when argv[*i] was one of them (*i is
 * moved past its value).
 */
#if defined(__vita__)
#endif

int main(int argc, char **argv)
{
    const char *data_root = NULL;
    int tool_args = 0;
    unsigned long long frames = BOOT_DEFAULT_FRAMES;
    int frames_given = 0;
    int window = 0;
    unsigned long watchdog = 0;
    int i;
    BwSetupRequest setup;
    static char setup_data[BW_SETUP_PATH_MAX];

    memset(&setup, 0, sizeof setup);
    bw_borrow_set_find(bw_setup_find_data);     /* (a mod may take files from another of the player's games) */
#if defined(__vita__)
    argv = boot_vita_args(&argc);
#endif
    if (boot_check_mod(argc, argv, &i)) {
        return i;                   /* --check-mod: no game starts */
    }

    {
        /* The DS address space at its own addresses (docs/boot.md,
         * "Identity mapping"), before anything else maps memory. */
        int status = 0;

        VITA_STEP("DS memory");
        if (bw_ds_identity_prepare(&status)) {
            return status;
        }
    }
    boot_serve_args(argc, argv);    /* (before anything prints: kenon reads this stdout) */
    bw_plat_crash_install();
    VITA_STEP("folders");
    boot_crash_folder(0);           /* (the user folder until the profile is known) */
    bw_plat_sampler_start();
    bw_plat_crash_code_resolver(boot_resolve_code);
#if defined(__vita__)
    if (!boot_vita_kubridge_ok()) {
        return 1;
    }
#endif
    /* the launcher's arguments first: they say where the settings are */
    for (i = 1; i < argc; i++) {
        (void)boot_launcher_arg(argc, argv, &i, 1);
    }
    g_boot_standalone = g_boot_standalone_flag || !g_boot_profile_given;
    bw_mod_menu_set_manager(g_boot_standalone);  /* the title menu offers the game's own mod manager */
    bw_saves_set_offered(g_boot_standalone);     /* and its SAVES window (import, export) */
    if (g_boot_tidy_only != NULL) {
        char note[1200];
        int r = bw_saves_tidy(g_boot_tidy_only, note, sizeof note);

        fprintf(stderr, "eidos: %s\n", r == 0 ? "The saves are in order already." : note);
        return r < 0 ? 1 : 0;
    }
    if (boot_hand_over(boot_game_of_start(argc, argv, g_boot_standalone), 0)) {
        return 0;                   /* the other pair's game: its module starts (pairs.c) */
    }
    VITA_STEP("profile");
    boot_profile_first(argc, argv);
    boot_last_layout_find(argc, argv);      /* (the profile's settings, before a preview's copy of them) */
    boot_serve_setup();
    boot_preview_setup();
    boot_test_saves_setup();
    boot_share_reference("handler_params.json");
    boot_share_reference("features.json");
    if (g_boot_import_only) {
        if (g_boot_profile_game == BW_GAME_UNKNOWN) {
            fprintf(stderr, "eidos: no old saves were copied: the install names no game they are of\n");
        }
        return 0;
    }
    VITA_STEP("settings");
    eidos_settings_load();      /* settings.ini; the flags below override it */
    boot_crash_folder(1);       /* a crash's report: beside settings.ini */
    for (i = 1; i < argc; i++) {
        if (boot_launcher_arg(argc, argv, &i, 0)) {
            continue;           /* read above */
        }
        /* The player's own options (the display, the layout, the game and
         * its data) do not make the run a tool's: its window still opens.
         * --no-window is a tool's word: nothing may open. */
        int sr = eidos_settings_parse_arg(argc, argv, &i);

        if (sr < 0) {
            usage();
            return 2;
        }
        if (sr > 0) {
            continue;
        }
        if (strcmp(argv[i], "--no-window") == 0 || strcmp(argv[i], "--reset-data") == 0
            || strcmp(argv[i], "--move-data") == 0) {
            tool_args = 1;
        }
        /* --data-root, --rom, --game, --move-data, --reset-data (install/setup.h) */
        sr = bw_setup_parse_arg(&setup, argc, argv, &i);
        if (sr < 0) {
            usage();
            return 2;
        }
        if (sr > 0) {
            continue;
        }
        tool_args = 1;
        if (strcmp(argv[i], "--data-root") == 0 && i + 1 < argc) {
            data_root = argv[++i];
        } else if (strcmp(argv[i], "--mod") == 0 && i + 1 < argc) {
            g_boot_only_mod = argv[++i];
        } else if (strcmp(argv[i], "--mod-log") == 0 && i + 1 < argc) {
            g_mod_log = argv[++i];
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            char *end = NULL;
            frames = strtoull(argv[++i], &end, 10);
            frames_given = 1;
            if (end == argv[i] || *end != '\0') {
                usage();
                return 2;
            }
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            if (parse_shots(argv[++i]) != 0) {
                usage();
                return 2;
            }
        } else if (strcmp(argv[i], "--no-hook") == 0 && i + 1 < argc) {
            bw_hook_set(argv[++i], 0);
        } else if (strcmp(argv[i], "--keep-going") == 0) {
            /* A diagnostic run: every stub on the way is reported once and
             * returns instead of stopping the run (sdk/port.h). */
            bw_set_keep_going(1);
        } else if (strcmp(argv[i], "--press") == 0 && i + 1 < argc) {
            if (parse_press(argv[++i]) != 0) {
                usage();
                return 2;
            }
        } else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            if (read_input_file(argv[++i]) != 0) {
                fprintf(stderr, "eidos_boot: cannot read input script %s\n", argv[i]);
                return 2;
            }
        } else if (strcmp(argv[i], "--g3d-trace") == 0 && i + 1 < argc) {
            char *end = NULL;
            g_boot_trace_frame = strtoull(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0') {
                usage();
                return 2;
            }
            g_boot_trace_on = 1;
        } else if (strcmp(argv[i], "--screenshot-dir") == 0 && i + 1 < argc) {
            g_boot_shot_dir = argv[++i];
        } else if (strcmp(argv[i], "--profile") == 0) {
            unsigned long every = 300;

            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
                every = strtoul(argv[++i], NULL, 10);
            }
            eidos_prof_enable((unsigned)every);
        } else if (strcmp(argv[i], "--bench") == 0 && i + 1 < argc) {
            /* --bench FILE[:SKIP]: the frames after the first SKIP (default
             * 300) to FILE and FILE.csv at the run's end (engine/frame/prof.h) */
            char path[512];
            char *colon;
            unsigned long skip = 300;

            snprintf(path, sizeof path, "%s", argv[++i]);
            colon = strrchr(path, ':');
            if (colon != NULL && colon[1] >= '0' && colon[1] <= '9') {
                skip = strtoul(colon + 1, NULL, 10);
                *colon = '\0';
            }
            eidos_bench_start(path, (unsigned)skip);
        } else if (strcmp(argv[i], "--window") == 0) {
            window = 1;
        } else if (strcmp(argv[i], "--watchdog") == 0 && i + 1 < argc) {
            char *end = NULL;
            watchdog = strtoul(argv[++i], &end, 10);
            if (end == argv[i] || *end != '\0' || watchdog > 86400ul) {
                usage();
                return 2;
            }
        } else {
            usage();
            return 2;
        }
    }
    if (g_boot_last_layout_read[0] != '\0' && !g_boot_layout_given) {
        char opt[] = "--layout", *lay[2];
        int k = 0;

        lay[0] = opt;
        lay[1] = g_boot_last_layout_read;
        (void)eidos_settings_parse_arg(2, lay, &k);
    }

    if (g_mod_log != NULL) {
        if (freopen(g_mod_log, "w", stderr) == NULL) {
            fprintf(stdout, "eidos_boot: cannot write the mod log %s\n", g_mod_log);
            return 2;
        }
        setvbuf(stderr, NULL, _IONBF, 0);   /* a tool reads it while the game runs */
    }

    /* Started with no arguments (a double click), or only the launcher's:
     * the player wants to play, so the window opens.  Tests and tools always
     * pass arguments of their own. */
    if (!tool_args) {
        window = 1;
    }
    if (window && !frames_given) {
        frames = ~0ull; /* a window runs until it is closed */
    }
    {
        /* from the other module, with the title menu's VERSION flag: that
         * game, whatever the program was started with, at its title menu */
        int menu = 0;
        const int given = boot_given_game(&menu);

        if (given != BW_GAME_UNKNOWN && menu) {
            memset(&setup, 0, sizeof setup);
            setup.game = (BwGame)given;
            data_root = "";
            g_boot_run_next = BOOT_RUN_MENU;
            g_boot_run_quick = 1;
        }
    }
    if (setup.data_root != NULL) {
        data_root = setup.data_root;
    }
    if (data_root == NULL) {
        data_root = getenv("BW_DATA_ROOT");
    }
    if (data_root == NULL || data_root[0] == '\0') {
        data_root = boot_built_data(&setup);
    }
    /* The data the way every front end finds it (engine/platform/wizard.h):
     * the folder given, else the saved setting or the platform default, and
     * the first-run window that asks for the player's ROM when none of them
     * holds playable data.  A release build compiles in no data root, so a
     * player's first start always comes here. */
    {
        int status = 0;

        setup.data_root = data_root[0] != '\0' ? data_root : NULL;
        /* a hidden run (EIDOS_WINDOW_HIDDEN: a test) never shows the setup
         * window either: it says what is missing, as --no-window does (but
         * for the test of that window itself) */
        setup.no_window = !window || (getenv("EIDOS_WINDOW_HIDDEN") != NULL && getenv("EIDOS_SETUP_KEYS") == NULL);
        setup.follow_last = g_boot_profiles;     /* a standalone game: the game played last */
        VITA_STEP("is the game data there");
        if (!eidos_firstrun(&setup, setup_data, sizeof setup_data, &status)) {
            return status;
        }
        data_root = setup_data;
        if (setup.rom != NULL && !window) {
            /* --no-window --rom: the data was asked for, not the game */
            return 0;
        }
        {
            /* the profile of the game the data holds (known only now on a
             * first start, when the first-run window took the ROM), and
             * one line that says what this start plays and from where */
            char ex[BW_SETUP_PATH_MAX], dd[BW_SETUP_PATH_MAX], code[5];
            int game;

            bw_setup_split(setup_data, ex, sizeof ex, dd, sizeof dd);
            game = bw_setup_game_of(ex, code);
            if (boot_hand_over(game, 0)) {
                return 0;           /* (the first-run window took the other pair's ROM) */
            }
            boot_profile_use(game);
            boot_game_note(game);
            fprintf(stderr, "eidos: Pokemon %s (%s) from %s; saves in %s%s\n",
                    game != BW_GAME_UNKNOWN ? bw_setup_game_title((BwGame)game) : "of an unknown version",
                    code[0] != '\0' ? code : "no header", ex, bw_save_dir(),
                    g_boot_standalone ? "; standalone" : "");
        }
    }
    if (data_root[0] != '\0') {
        bw_set_data_root(data_root);
    }

    VITA_STEP("game");
    return boot_run_game((u64)frames, window, (unsigned)watchdog);
}
