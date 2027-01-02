/*
 * host/switch/mod_folder.h -- the names below a mods folder, in ASCII.
 *
 * The Switch does not list a folder whose name has a letter outside ASCII.
 * The catalog names a mod's folder after the mod, so "Pokemon Versao Preta"
 * with its accents was downloaded and then never found.
 */
#ifndef HOST_SWITCH_MOD_FOLDER_H
#define HOST_SWITCH_MOD_FOLDER_H

#include <string.h>

/* Each letter outside ASCII after "/mods/" in the UTF-8 `path` becomes
 * one '_', in place.  The rest of the path, and any other path, stays. */
static inline void switch_ascii_mod_path(char *path)
{
    char *from = strstr(path, "/mods/"), *to = from;

    if (from == NULL) {
        return;
    }
    for (; *from != '\0'; from++) {
        const unsigned char c = (unsigned char)*from;

        if (c < 0x80) {
            *to++ = *from;
        } else if (c >= 0xC0) {
            *to++ = '_';                /* the letter's first byte; the others go */
        }
    }
    *to = '\0';
}

#endif
