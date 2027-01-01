/*
 * engine/boot/check_mod.c -- `--check-mod PATH`: a mod looked at for the four
 * games, without starting one (sdk/mod_check.h, docs/mod-interface.md).
 *
 *     --check-mod PATH        the mod's folder, or its .bw file
 *     --json                  the result as JSON instead of text
 *     --data-root DIR         a game's data to compare with, once a game
 *
 * The result goes to the standard output.  0 when nothing is wrong, 1 when
 * something is, 2 for a wrong command line.  The data of a game that is not
 * named is looked for where eidos installs it (install/setup.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check_mod.h"
#include "setup.h"          /* before plat_dir.h: both name the kinds of a path */
#include "mod_bw.h"
#include "mod_check.h"
#include "plat_crash.h"
#include "plat_dir.h"
#include "port.h"
#include "vfs.h"
#include "vfs_borrow.h"

static char g_data[4][BW_SETUP_PATH_MAX];       /* the four games' NitroFS folders, "" for none */

/* A folder with a game's data in it, when none is known for that game yet. */
static int take_data(const char *path)
{
    char extract[BW_SETUP_PATH_MAX], data[BW_SETUP_PATH_MAX], file[BW_SETUP_PATH_MAX + 16], code[5] = "";
    FILE *f;
    int bit, i;

    bw_setup_split(path, extract, sizeof extract, data, sizeof data);
    if (snprintf(file, sizeof file, "%s/header.bin", extract) >= (int)sizeof file || (f = fopen(file, "rb")) == NULL) {
        return -1;
    }
    if (fseek(f, 0x0CL, SEEK_SET) != 0 || fread(code, 1, 4, f) != 4) {
        code[0] = '\0';
    }
    fclose(f);
    bit = code[0] != '\0' ? bw_mod_games_of(code, 4) : 0;
    if (bit == 0 || bw_plat_path_kind(data) != BW_PATH_DIR) {
        return -1;
    }
    for (i = 0; i < 4; i++) {
        if (bit == 1 << i && g_data[i][0] == '\0') {
            snprintf(g_data[i], sizeof g_data[i], "%s", data);
        }
    }
    return 0;
}

/* The folder of one game, for a mod that takes files from it. */
static int data_of(int bit, char *out, size_t size)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (bit == 1 << i && g_data[i][0] != '\0') {
            return (size_t)snprintf(out, size, "%s", g_data[i]) < size ? 0 : -1;
        }
    }
    return -1;
}

static int home_entry(void *ctx, const char *name)
{
    char path[BW_SETUP_PATH_MAX];

    if (strncmp(name, "extract", 7) == 0
        && snprintf(path, sizeof path, "%s/%s", (const char *)ctx, name) < (int)sizeof path) {
        (void)take_data(path);
    }
    return 0;
}

/* What this PC has installed: Black's and White's data is in the eidos home,
 * Black 2's and White 2's in its folder bw2. */
static void find_data(void)
{
    char home[BW_SETUP_PATH_MAX], second[BW_SETUP_PATH_MAX];

    if (bw_setup_shared_home(home, sizeof home) != 0) {
        return;
    }
    (void)bw_plat_list_dir(home, home_entry, home);
    if (snprintf(second, sizeof second, "%s/bw2", home) < (int)sizeof second) {
        (void)bw_plat_list_dir(second, home_entry, second);
    }
}

static int is_package(const char *path)
{
    const size_t n = strlen(path);

    return n > 3 && path[n - 3] == '.' && (path[n - 2] == 'b' || path[n - 2] == 'B') && (path[n - 1] == 'w' || path[n - 1] == 'W')
           && bw_plat_path_kind(path) == BW_PATH_FILE;
}

int boot_check_mod(int argc, char **argv, int *status)
{
    const char *path = NULL, *data[4];
    char root[1100], err[256] = "";
    int json = 0, asked = 0, package, i;
    BwModCheckAll all;

    for (i = 1; i < argc; i++) {
        asked |= strcmp(argv[i], "--check-mod") == 0;
    }
    if (!asked) {
        return 0;
    }
#ifdef _WIN32
    if (_fileno(stdout) < 0) {          /* (a release has no console of its own: the terminal's) */
        bw_plat_console_open();
        (void)freopen("CONOUT$", "w", stdout);
    }
#endif
    for (i = 1; i < argc; i++) {
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;

        if (strcmp(argv[i], "--json") == 0) {
            json = 1;
        } else if (strcmp(argv[i], "--check-mod") == 0 && v != NULL && path == NULL) {
            path = v;
            i++;
        } else if (strcmp(argv[i], "--data-root") == 0 && v != NULL) {
            if (take_data(v) != 0) {
                fprintf(stderr, "eidos: %s holds no game this eidos knows\n", v);
                *status = 2;
                return 1;
            }
            i++;
        } else {
            path = NULL;
            break;
        }
    }
    if (path == NULL) {
        fprintf(stderr, "usage: --check-mod PATH [--json] [--data-root DIR]...\n");
        *status = 2;
        return 1;
    }
    find_data();
    bw_borrow_set_find(data_of);
    for (i = 0; i < 4; i++) {
        data[i] = g_data[i][0] != '\0' ? g_data[i] : NULL;
    }
    snprintf(root, sizeof root, "%s", path);
    package = is_package(path);
    if (package) {
        /* a folder of its own beside the unpacked mods, gone at the end */
        char cache[1024];

        if (bw_mod_bw_cache_path(path, cache, sizeof cache) != 0) {
            snprintf(err, sizeof err, "There is no folder to unpack it in.");
        }
        snprintf(root, sizeof root, "%s.check", cache);
        if (err[0] == '\0' && bw_mod_bw_unpack(path, root, err, sizeof err) != 0 && err[0] == '\0') {
            snprintf(err, sizeof err, "It could not be unpacked.");
        }
    }
    *status = bw_mod_check_all(&all, err[0] == '\0' ? root : "", data);
    if (err[0] != '\0') {
        for (i = 0; i < 4; i++) {
            snprintf(all.of[i].reason, sizeof all.of[i].reason, "%s", err);
        }
    }
    (json ? bw_mod_check_json : bw_mod_check_text)(&all, path, stdout);
    fflush(stdout);
    bw_mod_check_all_free(&all);
    if (package && err[0] == '\0') {
        (void)bw_plat_remove_tree(root);
    }
    return 1;
}
