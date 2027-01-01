/*
 * engine/boot/profile.c -- the player's folders, the two game profiles, and changing
 * or adding a game (docs/distribution.md).
 */

#include "boot.h"
#include "family.h"
#include "battle_shade.h"

/*
 * A standalone game: one no launcher manages.  It is every start that is
 * not given a profile folder (--profile-dir, which the eidos launcher
 * always passes), and a start with --standalone, for another front end
 * that keeps a profile folder of its own.  A standalone game offers what
 * the launcher otherwise does: its own mod manager on the title menu
 * (sdk/mod_menu.h) and, when it plays from the two game profiles, the
 * other version of the game.
 *
 * The two game profiles (install/profiles.h): a standalone game with no
 * folder of its own plays Black from <user folder>/profiles/Black and
 * White from <user folder>/profiles/White, the launcher's own two.  A run
 * that names its places itself (--profile-dir, BW_SAVE_DIR,
 * EIDOS_SETTINGS) keeps them.
 */
int g_boot_profile_given;         /* --profile-dir */
int g_boot_standalone_flag;       /* --standalone */
int g_boot_import_only;           /* --import-old-saves */
const char *g_boot_tidy_only;     /* --tidy-saves <folder> */
const char *g_boot_test_saves;    /* --test-saves <folder>                  */
unsigned g_boot_preview_move;     /* --preview-move <id>                    */
unsigned g_boot_preview_a = 25;   /* --preview-species <attacker> <defender> */
unsigned g_boot_preview_b = 504;  /* (Pikachu on Patrat when not given)     */
int g_boot_standalone;
int g_boot_profiles;              /* the run plays from the two game profiles */
int g_boot_profile_game;          /* BW_GAME_*: the profile in use; 0 none yet */
static int g_old_game;              /* BW_GAME_*: what the install played before this start */

/* The run plays `game` from its profile: the folders are made, a plain
 * start's old saves are copied in once, and the save folder, the mods
 * folder and the settings file are the profile's from here on. */
/* The reference files kenon reads, beside the program, copied to the user
 * folder when they differ there, so kenon finds the ones of the eidos that
 * ran last at a fixed place: handler_params.json (the battle handler keys
 * this eidos takes, docs/battle-handlers.md) and features.json (the first
 * eidos version that reads each table, key and archive a mod may use,
 * docs/modding.md). */
void boot_share_reference(const char *name)
{
    enum { CAP = 256 * 1024 };
    char exe[1024], user[1024], from[1200], to[1200];
    char *a, *b;                    /* (on the heap: the 32-bit image has little room, cmake/check_image.cmake) */
    long na, nb;
    FILE *f;

    if (bw_os_exe_dir(exe, sizeof exe) != 0 || boot_user_dir(user, sizeof user) != 0
        || snprintf(from, sizeof from, "%s/%s", exe, name) >= (int)sizeof from
        || snprintf(to, sizeof to, "%s/%s", user, name) >= (int)sizeof to) {
        return;
    }
    if ((f = fopen(from, "rb")) == NULL) {
        return;                     /* (a build tree: no reference beside it) */
    }
    if ((a = (char *)malloc(2 * CAP)) == NULL) {
        fclose(f);
        return;
    }
    b = a + CAP;
    na = (long)fread(a, 1, CAP, f);
    fclose(f);
    nb = -1;
    if ((f = fopen(to, "rb")) != NULL) {
        nb = (long)fread(b, 1, CAP, f);
        fclose(f);
    }
    if (na > 0 && na < (long)CAP && !(na == nb && memcmp(a, b, (size_t)na) == 0)
        && bw_plat_mkdirs(user) == 0 && bw_save_write_atomic(to, a, (u32)na) == 0) {
        fprintf(stderr, "eidos: this version's %s is in %s\n", name, to);
    }
    free(a);
}

void boot_profile_use(int game)
{
    char user[1024], dir[BW_PROFILE_PATH_MAX], path[BW_PROFILE_PATH_MAX + 32];
    char old_saves[1100], old_mods[1100], old_settings[BW_SETUP_PATH_MAX + 32], home[BW_SETUP_PATH_MAX];
    char note[2400];
    BwProfileOld old;
    int rc;

    if (!g_boot_profiles || game == g_boot_profile_game
        || game <= BW_GAME_UNKNOWN || game >= BW_GAMES || bw_family_of(game) != bw_family_here
        || boot_user_dir(user, sizeof user) != 0) {
        return;
    }
    snprintf(old_saves, sizeof old_saves, "%s/saves", user);
    snprintf(old_mods, sizeof old_mods, "%s/mods", user);
    memset(&old, 0, sizeof old);
    old.saves = old_saves;
    old.mods = old_mods;
    if (bw_setup_home(home, sizeof home) == 0) {
        snprintf(old_settings, sizeof old_settings, "%s/settings.ini", home);
        old.settings = old_settings;
    }
    {
        /* a phone's and a console's one profile folder of before (host/main.c, boot_vita_args) */
        const char *one = getenv("EIDOS_OLD_PROFILE");

        if (one != NULL && one[0] != '\0') {
            snprintf(old_saves, sizeof old_saves, "%s/saves", one);
            snprintf(old_mods, sizeof old_mods, "%s/mods", one);
            snprintf(old_settings, sizeof old_settings, "%s/settings.ini", one);
            old.settings = old_settings;
        }
    }
    old.game = (BwGame)g_old_game;
    /* (every older eidos was Black's and White's alone: its plain folders hold nothing of the other pair) */
    rc = bw_profile_prepare(user, (BwGame)game, bw_family_here == &bw_families[0] ? &old : NULL, dir, sizeof dir, note,
                            sizeof note);
    if (note[0] != '\0') {
        fprintf(stderr, "eidos: %s\n", note);
    }
    if (rc == BW_PROFILE_FAILED) {
        g_boot_profiles = 0;         /* the old places, for this run */
        return;
    }
    snprintf(path, sizeof path, "%s/saves", dir);
    boot_setenv("BW_SAVE_DIR", path);
    snprintf(path, sizeof path, "%s/mods", dir);
    boot_setenv("EIDOS_MODS_DIR", path);
    snprintf(path, sizeof path, "%s/settings.ini", dir);
    boot_setenv("EIDOS_SETTINGS", path);
    eidos_settings_set_path(path);
    /* One set of settings for the player, whichever game is played: each save
     * of them also writes the other games' profiles, those that are there (a
     * profile made later starts with a copy: install/profiles.c).  The two
     * pairs have interface styles of their own, and the file a line for each
     * (EIDOS_UI_STYLE_KEY). */
    eidos_settings_share_with(NULL);
    for (int other = BW_GAME_BLACK; other < BW_GAMES; other++) {
        if (other != game && bw_game_played(other) && bw_profile_dir(user, (BwGame)other, dir, sizeof dir) == 0
            && bw_path_kind_utf8(dir) == BW_PATH_DIR) {
            snprintf(path, sizeof path, "%s/settings.ini", dir);
            eidos_settings_share_with(path);
        }
    }
    g_boot_profile_game = game;
    boot_crash_folder(1);
}

/* Where a crash's report goes and what its header says (sdk/crash_log.h):
 * the profile's folder, the one settings.ini is in (every way of starting
 * names it: the two profiles, --profile-dir, the launcher's variables),
 * once the settings are known; the user folder before (`settled` 0).  A
 * game kept in its saves folder (BW_SAVE_DIR/settings.ini) reports beside
 * that folder, never inside it.  Called again after each change: a
 * profile switch, the mods loaded. */
void boot_crash_folder(int settled)
{
    char dir[1024], about[2048];
    const char *saves = getenv("BW_SAVE_DIR");
    size_t len, at;
    u32 i, count = bw_mod_count();

    if (!settled) {
        if (boot_user_dir(dir, sizeof dir) != 0) {
            dir[0] = '\0';
        }
    } else {
        snprintf(dir, sizeof dir, "%s", eidos_settings_path());
        for (int up = 0; up < 2; up++) {
            len = strlen(dir);
            while (len > 0 && dir[len - 1] != '/' && dir[len - 1] != '\\') {
                len--;
            }
            while (len > 1 && (dir[len - 1] == '/' || dir[len - 1] == '\\')) {
                len--;
            }
            dir[len] = '\0';
            if (up == 0 && !(saves != NULL && saves[0] != '\0' && strcmp(dir, saves) == 0)) {
                break;
            }
        }
    }
    at = (size_t)snprintf(about, sizeof about, "eidos %s\nmods in force:", bw_mod_eidos_version());
    for (i = 0; i < count && at < sizeof about; i++) {
        const char *name = bw_mod_name_at(i);

        at += (size_t)snprintf(about + at, sizeof about - at, "%s %s", i == 0 ? "" : ",",
                               name != NULL ? name : "?");
    }
    if (count == 0 && at < sizeof about) {
        snprintf(about + at, sizeof about - at, " none");
    }
    bw_plat_crash_folder(dir[0] != '\0' ? dir : NULL, about);
}

/* Before the settings are read: which game this start will play, as far
 * as the arguments and the install say it without a window (--game, the
 * ROM of --rom, else the folder the setup resolves), and its profile.  A
 * first start of all knows it only after the first-run window. */
void boot_profile_first(int argc, char **argv)
{
    BwSetupConfig c;
    char plain[BW_SETUP_PATH_MAX];

    g_boot_profiles = g_boot_standalone && !g_boot_profile_given
                 && (getenv("BW_SAVE_DIR") == NULL || getenv("BW_SAVE_DIR")[0] == '\0')
                 && (getenv("EIDOS_SETTINGS") == NULL || getenv("EIDOS_SETTINGS")[0] == '\0');
    if (!g_boot_profiles) {
        return;
    }
    /* what a plain start of an older eidos played, and so whose saves the
     * old plain folder holds: the folder of the first config line, else
     * the default one */
    if (bw_setup_config_load(&c) == 0 && c.data_root[0] != '\0') {
        g_old_game = bw_setup_game_of(c.data_root, NULL);
    } else if (bw_setup_default_extract(plain, sizeof plain) == 0) {
        g_old_game = bw_setup_game_of(plain, NULL);
    }
    boot_profile_use(boot_game_of_start(argc, argv, 1));    /* (a standalone game plays the game played last) */
}

/* ------------------------------------------------------------------ */
/* The other games                                                     */
/* ------------------------------------------------------------------ */

static int g_game_now;              /* BW_GAME_*: what the run plays */
static int g_game_state[BW_GAMES];  /* eidos_boot_game_state's answers */
static int g_game_next;             /* the game a switch goes to */

/* What the run plays and which other games can be had, read from the
 * install once at the start and after each change (the answer costs file
 * reads: a screen asks it every frame). */
void boot_game_note(int game)
{
    char dir[BW_SETUP_PATH_MAX];
    int g;

    g_game_now = game;
    for (g = BW_GAME_BLACK; g < BW_GAMES; g++) {
        g_game_state[g] = !g_boot_profiles || game == BW_GAME_UNKNOWN || !bw_game_played(g) ? BOOT_GAME_NONE
                          : g == game ? BOOT_GAME_NOW
                          : bw_setup_find_game((BwGame)g, dir, sizeof dir) == 0 ? BOOT_GAME_THERE : BOOT_GAME_MISSING;
    }
}

/* The game this run plays: BW_GAME_* (install.h). */
int eidos_boot_game(void)
{
    return g_game_now;
}

/* A game (BW_GAME_*): not offered (a run with a profile folder of its own:
 * the launcher's), its data is in the install, it is not (its ROM has to be
 * added first), or it is the one played. */
int eidos_boot_game_state(int game)
{
    return game > BW_GAME_UNKNOWN && game < BW_GAMES ? g_game_state[game] : BOOT_GAME_NONE;
}

/* Go to another game now, without leaving the program: 0 asked (the frame
 * loop carries it out before the next frame), -1 when its data is not
 * there. */
int eidos_boot_game_switch(int game)
{
    if (eidos_boot_game_state(game) != BOOT_GAME_THERE) {
        return -1;
    }
    g_game_next = game;
    g_boot_game_switch_pending = 1;
    return 0;
}

/*
 * The switch, at the frame loop's safe point.  The other game's profile
 * first (its saves, mods and settings: with no profile the switch is not
 * made, so one game never plays on the other's save), then the save chip's
 * last writes to the old file, the data root, and everything that was read
 * from the old one and kept: the ARM9 image and with it the cartridge's
 * layout (sdk/langmap.h), the overlay files, the file layer's archives
 * (bw_set_data_root).  Then the port's own restart, to the title menu.
 *
 * A game of the other pair is the program's other module (pairs.c): this
 * one ends as at any run's end, and that one starts at its title menu.
 */
void boot_game_switch_now(void)
{
    char dir[BW_SETUP_PATH_MAX], ex[BW_SETUP_PATH_MAX], data[BW_SETUP_PATH_MAX];
    const int other = g_game_next;

    if (!g_boot_profiles || bw_setup_find_game((BwGame)other, dir, sizeof dir) != 0) {
        fprintf(stderr, "eidos: no game data of Pokemon %s: the game stays as it is\n",
                bw_setup_game_title((BwGame)other));
        boot_game_note(g_game_now);
        return;
    }
    if (bw_mp_state() != BW_MP_OFF && bw_mp_state() != BW_MP_ENDED) {
        bw_mp_leave();                  /* (the others are told before the profile and the module go) */
    }
    if (boot_hand_over(other, 1)) {
        (void)bw_arm7_backup_flush();
        (void)bw_arm7_nvram_flush();
        (void)eidos_settings_commit();
        bw_setup_split(dir, ex, sizeof ex, data, sizeof data);
        (void)bw_setup_set_current(ex);
        eidos_shade_stop();
        boot_finish(0, "the player goes to another game");
    }
    /* what the old profile's files still wait for: the save chip's and the
     * firmware chip's last writes, to the old folder */
    (void)bw_arm7_backup_flush();
    (void)bw_arm7_nvram_flush();
    boot_profile_use(other);
    if (g_boot_profile_game != other) {
        fprintf(stderr, "eidos: no profile for Pokemon %s: the game stays as it is\n",
                bw_setup_game_title((BwGame)other));
        return;
    }
    /* what is kept of the old save folder, beside the two chips' files
     * (which the restart reads again from the folder in force): the
     * console's settings file and the marks on the slot files.  Your games
     * (sdk/save_games.c) and the mod list follow the folder by themselves. */
    bw_firmware_reload();
    bw_slots_folder_changed();
    (void)eidos_settings_commit();      /* the settings in force go with the player */
    /* The mods in force are the old profile's: the list is emptied (or put
     * back to what the environment names, the port's own list), so that the
     * start-up of the new run reads the other profile's record and mods
     * folder and nothing of this one's (sdk/mod_menu.c, model_build). */
    {
        const char *roots = getenv("BW_MOD_ROOT");

        if (g_boot_only_mod == NULL && roots != NULL && roots[0] != '\0') {
            bw_set_mod_root(roots);
        } else {
            bw_clear_mods();
        }
    }
    bw_setup_split(dir, ex, sizeof ex, data, sizeof data);
    (void)bw_setup_set_current(ex);
    bw_set_data_root(data);
    bw_arm9_forget();
    bw_ovl_forget_files();
    eidos_ui_data_changed();            /* the interface's own text, fonts, icons and logo */
    bw_arm7_backup_set_path(NULL);      /* the chip reads the other profile's save */
    boot_game_note(other);
    fprintf(stderr, "eidos: Pokemon %s from %s; saves in %s; standalone\n",
            bw_setup_game_title((BwGame)other), ex, bw_save_dir());
    g_boot_run_next = BOOT_RUN_MENU;
    g_boot_run_quick = 1;               /* (no logos: as between the pairs) */
    boot_run_restart();
}

/*
 * Another game's ROM, added while the game runs.  The player's file
 * comes from the platform's own dialog (install/picker.h), which blocks
 * until it closes: it is opened here, on the frame loop's thread at its
 * safe point, as the first-run window opens it from its own loop.  The
 * check and the extraction run on a worker (the port's own thread, a fiber
 * in the wasm32 build), and the screen reads how far they are.  When the
 * data is made the game goes to that version.
 */
enum {
    BOOT_ADD_NONE = 0,
    BOOT_ADD_CHOOSING,      /* the file dialog is asked for, or open */
    BOOT_ADD_CHECKING,      /* the ROM is read and compared with the known dumps */
    BOOT_ADD_WRITING,       /* the game data is written */
    BOOT_ADD_FAILED,        /* g_add.msg says why */
    BOOT_ADD_DONE           /* made: the switch follows */
};

static struct {
    volatile int state;
    volatile int done, total;       /* the step's progress */
    volatile int cancel;
    BwThread *thread;
    char rom[BW_SETUP_PATH_MAX];
    char msg[1024];
} g_add;

static int boot_add_progress(void *ctx, u32 done, u32 total, const char *what)
{
    (void)ctx;
    g_add.state = strcmp(what, "hashing") == 0 ? BOOT_ADD_CHECKING : BOOT_ADD_WRITING;
    g_add.total = (int)total;
    g_add.done = (int)done;
#if defined(__wasm__)
    /* the fibers take turns and the install never blocks: the frame gets
     * a turn every frame or so (engine/platform/wizard.c does the same) */
    {
        static unsigned long long last;
        unsigned long long now = bw_clock_ns();

        if (now - last >= 16000000ull) {
            last = now;
            bw_thread_sleep_ns(0);
        }
    }
#endif
    return g_add.cancel;
}

static void boot_add_main(void *arg)
{
    char dir[BW_SETUP_PATH_MAX];
    const int other = g_game_next;
    int rc;

    (void)arg;
    rc = bw_setup_install_game(g_add.rom, (BwGame)other, 0, 1, boot_add_progress, NULL, NULL,
                               dir, sizeof dir, g_add.msg, sizeof g_add.msg);
    if (rc == 0) {
        fprintf(stderr, "eidos: the game data of Pokemon %s is in %s\n",
                bw_setup_game_title((BwGame)other), dir);
    }
    g_add.state = rc == 0 ? BOOT_ADD_DONE : rc == BW_CANCELLED ? BOOT_ADD_NONE : BOOT_ADD_FAILED;
}

/* Ask for a game's ROM: the file dialog opens before the next frame.  0
 * asked, -1 when this run does not offer it or an add is going. */
int eidos_boot_game_add(int game)
{
    if (eidos_boot_game_state(game) != BOOT_GAME_MISSING || (g_add.state != BOOT_ADD_NONE && g_add.state != BOOT_ADD_FAILED)
        || g_add.thread != NULL) {
        return -1;
    }
    g_add.msg[0] = '\0';
    g_add.cancel = 0;
    g_add.done = 0;
    g_add.total = 0;
    g_add.state = BOOT_ADD_CHOOSING;
    g_game_next = game;
    return 0;
}

/* How far the add is (BOOT_ADD_*), `permille` of the step under way and,
 * when it failed, the sentence that says why. */
int eidos_boot_game_add_state(int *permille, const char **text)
{
    int total = g_add.total, done = g_add.done;

    if (permille != NULL) {
        *permille = total > 0 ? (int)((long long)done * 1000 / total) : 0;
    }
    if (text != NULL) {
        *text = g_add.msg;
    }
    return g_add.state;
}

/* Stop the check or the extraction (nothing stays behind), or put a
 * failure's message away. */
void eidos_boot_game_add_cancel(void)
{
    if (g_add.state == BOOT_ADD_CHECKING || g_add.state == BOOT_ADD_WRITING) {
        g_add.cancel = 1;
    } else if (g_add.state == BOOT_ADD_FAILED) {
        g_add.state = BOOT_ADD_NONE;
    }
}

/* A console has no file dialog: the player copies ROMs to one folder (EIDOS_ROM_FOLDER), where the first game's lies
 * already.  The other version's is found there by its game code. */
typedef struct BootRomSearch {
    const char *folder;
    int game;
    int found;
} BootRomSearch;

static int boot_rom_search_file(void *ctx, const char *name, int kind)
{
    BootRomSearch *q = (BootRomSearch *)ctx;
    const size_t len = strlen(name);
    char path[BW_SETUP_PATH_MAX], code[5];

    if (q->found || kind != BW_PATH_FILE || len < 5 || (strcmp(name + len - 4, ".nds") != 0 && strcmp(name + len - 4, ".NDS") != 0)
        || snprintf(path, sizeof path, "%s%s", q->folder, name) >= (int)sizeof path
        || bw_rom_peek_code(path, code) != 0 || (int)bw_setup_game_of_code(code) != q->game) {
        return 0;
    }
    snprintf(g_add.rom, sizeof g_add.rom, "%s", path);
    q->found = 1;
    return 0;
}

/* The add's steps that belong to the frame loop's thread. */
void boot_game_add_step(void)
{
    if (g_add.state == BOOT_ADD_CHOOSING && g_add.thread == NULL) {
        const char *env = getenv("EIDOS_GAME_ADD_ROM");     /* test switch: the file, with no dialog */
        const int other = g_game_next;
        char title[64];
        int rc;

        snprintf(title, sizeof title, "Choose your Pokemon %s ROM", bw_setup_game_title((BwGame)other));
        if (env != NULL && env[0] != '\0') {
            snprintf(g_add.rom, sizeof g_add.rom, "%s", env);
            rc = BW_PICK_OK;
        } else if (getenv("EIDOS_ROM_FOLDER") != NULL) {
            BootRomSearch q;

            q.folder = getenv("EIDOS_ROM_FOLDER");
            q.game = other;
            q.found = 0;
            (void)bw_list_dir_utf8(q.folder, boot_rom_search_file, &q);
            rc = BW_PICK_OK;
            if (!q.found) {
                snprintf(g_add.msg, sizeof g_add.msg, "Not found. Copy the Pokemon %s Version .nds ROM to %s.",
                         bw_setup_game_title((BwGame)other), q.folder);
                g_add.state = BOOT_ADD_FAILED;
                return;
            }
        } else {
            rc = bw_pick_rom(NULL, title, g_add.rom, sizeof g_add.rom);
        }
        if (rc == BW_PICK_OK) {
            g_add.state = BOOT_ADD_CHECKING;
            g_add.thread = bw_thread_start(boot_add_main, NULL);
            if (g_add.thread == NULL) {
                snprintf(g_add.msg, sizeof g_add.msg, "The ROM could not be read: no thread could be started.");
                g_add.state = BOOT_ADD_FAILED;
            }
        } else if (rc == BW_PICK_UNAVAILABLE) {
            snprintf(g_add.msg, sizeof g_add.msg, "%s Start eidos with --rom <file> instead.", g_add.rom);
            g_add.state = BOOT_ADD_FAILED;
        } else {
            g_add.state = BOOT_ADD_NONE;
        }
    }
    if (g_add.thread != NULL && g_add.state != BOOT_ADD_CHECKING && g_add.state != BOOT_ADD_WRITING) {
        bw_thread_join(g_add.thread);
        g_add.thread = NULL;
        if (g_add.state == BOOT_ADD_DONE) {
            g_add.state = BOOT_ADD_NONE;
            boot_game_note(g_game_now);     /* the other game is there now */
            g_boot_game_switch_pending = eidos_boot_game_state(g_game_next) == BOOT_GAME_THERE;
        }
    }
}

/*
 * Test switches (docs/test-switches.md), at the frame loop's safe point:
 *
 *   EIDOS_GAME_SWITCH_AT=FRAME[,FRAME...]   the pair's other game at those
 *                                           frames of the run
 *   EIDOS_GAME_SWITCH_LOOP=FRAMES:G,G,...   every FRAMES frames the game after
 *                                           this one in the list, round and
 *                                           round (1 Black, 2 White, 3 Black 2,
 *                                           4 White 2)
 */
void boot_game_test_step(u64 frame)
{
    static const char *at, *loop;
    static int read;
    const char *g;
    int next = 0;

    if (!read) {
        read = 1;
        at = getenv("EIDOS_GAME_SWITCH_AT");
        loop = getenv("EIDOS_GAME_SWITCH_LOOP");
    }
    if (at != NULL && *at != '\0' && frame >= (u64)strtoull(at, NULL, 10)) {
        at = strchr(at, ',');
        at = at != NULL ? at + 1 : NULL;
        next = bw_game_partner(g_game_now);
    }
    if (loop != NULL && frame >= (u64)strtoull(loop, NULL, 10) && (g = strchr(loop, ':')) != NULL) {
        const char *first = g + 1;

        for (g = first; *g != '\0' && *g - '0' != g_game_now; g++) {
        }
        g = *g != '\0' && g[1] == ',' ? g + 2 : first;
        next = *g - '0';
    }
    if (next != 0) {
        g_game_next = next;
        g_boot_game_switch_pending = 1;
    }
}
