/*
 * host/switch/mod_folder.h -- a mod's folder, named in ASCII.
 *
 * The Switch does not list a folder whose name has a letter outside ASCII.
 * The catalog names a mod's folder after the mod, so "Pokemon Versao Preta"
 * with its accents was downloaded and then never found.
 */
#ifndef HOST_SWITCH_MOD_FOLDER_H
#define HOST_SWITCH_MOD_FOLDER_H

#include <string.h>

/* Each letter outside ASCII in the folder's name after "/mods/" in the UTF-8
 * `path` becomes one '_', in place.  The names inside that folder stay (the
 * Switch opens them as they are), and so does any other path. */
static inline void switch_ascii_mod_path(char *path)
{
    char *from = strstr(path, "/mods/"), *to;

    if (from == NULL) {
        return;
    }
    for (from += strlen("/mods/"), to = from; *from != '\0' && *from != '/'; from++) {
        const unsigned char c = (unsigned char)*from;

        if (c < 0x80) {
            *to++ = *from;
        } else if (c >= 0xC0) {
            *to++ = '_';                /* the letter's first byte; the others go */
        }
    }
    memmove(to, from, strlen(from) + 1);
}

#endif
