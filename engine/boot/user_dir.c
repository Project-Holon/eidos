/*
 * engine/boot/user_dir.c -- the player's folder, for every program of the
 * port (engine/boot/profile.c, games/bw2/start.c).
 */

#include "boot.h"

/* The user folder: where a plain start kept saves/ and mods/, and where
 * profiles/ is.  EIDOS_USER_DIR names another one (tests). */
int boot_user_dir(char *out, size_t n)
{
    const char *env = getenv("EIDOS_USER_DIR");
    char saves[1024];
    size_t len;

    if (env != NULL && env[0] != '\0') {
        return snprintf(out, n, "%s", env) < (int)n ? 0 : -1;
    }
    if (bw_plat_default_save_dir(saves, sizeof saves) != 0) {
        return -1;
    }
    /* (the default save folder is <user folder>/saves) */
    len = strlen(saves);
    while (len > 0 && (saves[len - 1] == '/' || saves[len - 1] == '\\')) {
        len--;
    }
    while (len > 0 && saves[len - 1] != '/' && saves[len - 1] != '\\') {
        len--;
    }
    while (len > 1 && (saves[len - 1] == '/' || saves[len - 1] == '\\')) {
        len--;
    }
    if (len == 0 || len >= n) {
        return -1;
    }
    memcpy(out, saves, len);
    out[len] = '\0';
    return 0;
}
