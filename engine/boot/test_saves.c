/*
 * engine/boot/test_saves.c -- the folders of a test run and of the style chooser's
 * preview: the player's own are never written.
 */

#include "boot.h"

/* A file copied whole; 0 when done. */
static int boot_copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out;
    char buf[65536];
    size_t n;
    int bad = 0;

    if (in == NULL) {
        return -1;
    }
    if ((out = fopen(to, "wb")) == NULL) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        bad |= fwrite(buf, 1, n, out) != n;
    }
    bad |= ferror(in) != 0;
    fclose(in);
    bad |= fclose(out) != 0;
    return bad ? -1 : 0;
}

/*
 * --preview-move: the run plays from a copy of the profile's save and
 * settings in a folder of its own (the player's saves are never written),
 * continues it from the title, and starts a wild battle of the two species
 * once the field runs (the debug battle, engine/ui/core/); the interface
 * then plays the move's animation over and over (debug_preview).
 */
void boot_preview_setup(void)
{
    const char *saves = getenv("BW_SAVE_DIR"), *settings = getenv("EIDOS_SETTINGS");
    const char *tmp = getenv("TEMP") != NULL ? getenv("TEMP") : getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp";
    char dir[1024], from[1200], to[1200], arg[64];
    int n, found = 0;
    FILE *f;

    if (g_boot_preview_move == 0) {
        return;
    }
    snprintf(dir, sizeof dir, "%s/eidos-preview", tmp);
    snprintf(to, sizeof to, "%s/saves", dir);
    (void)bw_plat_mkdirs(to);
    snprintf(to, sizeof to, "%s/saves/pokeblack.sav", dir);
    for (n = 1; saves != NULL && n <= 64 && !found; n++) {
        if (n == 1) {
            snprintf(from, sizeof from, "%s/pokeblack.sav", saves);
        } else {
            snprintf(from, sizeof from, "%s/slots/save%d.sav", saves, n);
        }
        found = boot_copy_file(from, to) == 0;
    }
    if (!found) {
        fprintf(stderr, "eidos: --preview-move needs a save in the profile: start a game once\n");
        exit(2);
    }
    snprintf(to, sizeof to, "%s/saves", dir);
    boot_setenv("BW_SAVE_DIR", to);
    snprintf(to, sizeof to, "%s/settings.ini", dir);
    if (settings != NULL) {
        (void)boot_copy_file(settings, to);
    }
    boot_setenv("EIDOS_SETTINGS", to);
    eidos_settings_set_path(to);
    snprintf(to, sizeof to, "%s/preview_script.txt", dir);
    if ((f = fopen(to, "wb")) != NULL) {
        /* (the last step waits until the window closes: a script's end
         * ends the run) */
        fputs("mash title_menu START 60\nmash field A 40\nwait field 60\nframes 1000000000\n", f);
        fclose(f);
        boot_setenv("EIDOS_UI_SCRIPT", to);
    }
    snprintf(arg, sizeof arg, "wild %u 50", g_boot_preview_b);
    boot_setenv("EIDOS_DEBUG_BATTLE", arg);
    snprintf(arg, sizeof arg, "%u", g_boot_preview_a);
    boot_setenv("EIDOS_DEBUG_PARTY", arg);
    boot_setenv("EIDOS_DEBUG_PARTY_COUNT", "1");
    boot_setenv("EIDOS_DEBUG_BATTLE_SCENE", "0");     /* (the Battle Scene option on) */
    bw_preview_set(g_boot_preview_move, g_boot_preview_a, g_boot_preview_b);
}

/* The layout kept beside the profile's settings (boot_last_layout_keep): a
 * preview's and a test's runs begin in it, unless the command line names
 * one; a normal start with a window will write it. */
int g_boot_layout_given;          /* --layout or --two-screens was given */
char g_boot_last_layout_read[16]; /* the kept one, for a preview or a test */

void boot_last_layout_find(int argc, char **argv)
{
    const char *set = eidos_settings_path();
    const char *end = NULL, *c;
    char path[1100];
    int i, window = argc < 2;
    FILE *f;

    for (c = set != NULL ? set : ""; *c != '\0'; c++) {
        if (*c == '/' || *c == '\\') {
            end = c + 1;
        }
    }
    if (end == NULL || (size_t)(end - set) + 20u > sizeof path) {
        return;
    }
    snprintf(path, sizeof path, "%.*slast_layout.txt", (int)(end - set), set);
    for (i = 1; i < argc; i++) {
        g_boot_layout_given |= strcmp(argv[i], "--layout") == 0 || strcmp(argv[i], "--two-screens") == 0;
        window |= strcmp(argv[i], "--window") == 0 || strcmp(argv[i], "--standalone") == 0;
    }
    if (g_boot_preview_move == 0 && g_boot_test_saves == NULL) {
        if (window) {
            snprintf(g_boot_last_layout, sizeof g_boot_last_layout, "%s", path);
        }
        return;
    }
    f = bw_fopen_utf8(path, "rb");
    if (f != NULL) {
        char got[16] = "";

        if (fscanf(f, "%15s", got) == 1 && (strcmp(got, "one") == 0 || strcmp(got, "vertical") == 0 || strcmp(got, "horizontal") == 0)) {
            snprintf(g_boot_last_layout_read, sizeof g_boot_last_layout_read, "%s", got);
        }
        fclose(f);
    }
}

/*
 * --test-saves <folder>: kenon's test runs of a mod.  The saves, their
 * per-mod files and the settings live in <folder>, never in the profile.
 * The first run (no <folder>/saves yet) copies the profile's save in, the
 * one --preview-move would take, with its per-mod files and the profile's
 * settings; with no save in the profile the run starts a new game.  Later
 * runs continue the folder's own save, so one playthrough lasts across a
 * mod's edits.  Everything else is a normal start.
 */

typedef struct TestModCopy {
    const char *from_saves, *to_saves, *name;
} TestModCopy;

/* One mod's per-save file of the copied save, as the folder's pokeblack. */
static int boot_test_mod_file(void *ctx, const char *ns, int kind)
{
    const TestModCopy *t = (const TestModCopy *)ctx;
    char from[1200], to[1200];

    if (kind != BW_PATH_DIR || ns[0] == '.' || snprintf(from, sizeof from, "%s/mods/%s/%s.bin", t->from_saves, ns, t->name) >= (int)sizeof from
        || snprintf(to, sizeof to, "%s/mods/%s", t->to_saves, ns) >= (int)sizeof to) {
        return 0;
    }
    if (bw_path_kind_utf8(from) != BW_PATH_FILE) {
        return 0;
    }
    (void)bw_mkdirs_utf8(to);
    snprintf(to, sizeof to, "%s/mods/%s/pokeblack.bin", t->to_saves, ns);
    (void)boot_copy_file(from, to);
    return 0;
}

void boot_test_saves_setup(void)
{
    const char *saves = getenv("BW_SAVE_DIR"), *settings = getenv("EIDOS_SETTINGS");
    char to_saves[1024], from[1200], to[1200], name[32];
    int n;

    if (g_boot_test_saves == NULL) {
        return;
    }
    if (g_boot_preview_move != 0) {
        fprintf(stderr, "eidos: --test-saves and --preview-move cannot run together\n");
        exit(2);
    }
    if (snprintf(to_saves, sizeof to_saves, "%s/saves", g_boot_test_saves) >= (int)sizeof to_saves) {
        fprintf(stderr, "eidos: --test-saves: the folder's path is too long\n");
        exit(2);
    }
    if (bw_path_kind_utf8(to_saves) != BW_PATH_DIR) {
        /* the first run: the profile's save, its per-mod files, the settings */
        if (bw_mkdirs_utf8(to_saves) != 0) {
            fprintf(stderr, "eidos: --test-saves: cannot make %s\n", to_saves);
            exit(2);
        }
        snprintf(to, sizeof to, "%s/pokeblack.sav", to_saves);
        for (n = 1; saves != NULL && n <= 64; n++) {
            if (n == 1) {
                snprintf(from, sizeof from, "%s/pokeblack.sav", saves);
                snprintf(name, sizeof name, "pokeblack");
            } else {
                snprintf(from, sizeof from, "%s/slots/save%d.sav", saves, n);
                snprintf(name, sizeof name, "slots-save%d", n);
            }
            if (boot_copy_file(from, to) == 0) {
                TestModCopy t;

                t.from_saves = saves;
                t.to_saves = to_saves;
                t.name = name;
                snprintf(from, sizeof from, "%s/mods", saves);
                (void)bw_list_dir_utf8(from, boot_test_mod_file, &t);
                break;
            }
        }
        snprintf(to, sizeof to, "%s/settings.ini", g_boot_test_saves);
        if (settings != NULL) {
            (void)boot_copy_file(settings, to);
        }
    }
    boot_setenv("BW_SAVE_DIR", to_saves);
    snprintf(to, sizeof to, "%s/settings.ini", g_boot_test_saves);
    boot_setenv("EIDOS_SETTINGS", to);
    eidos_settings_set_path(to);
}
