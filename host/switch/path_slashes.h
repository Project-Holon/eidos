/*
 * host/switch/path_slashes.h -- one "/" between the parts of a path.
 *
 * The Switch refuses a path with "//" in it.  The search for another game's
 * ROM makes one: it lists EIDOS_ROM_FOLDER, "sdmc:/switch/eidos/", and asks
 * about each file as folder, "/", name (bw_list_dir_utf8, install/fsutil.c),
 * so the Switch answered for none of them.
 */
#ifndef HOST_SWITCH_PATH_SLASHES_H
#define HOST_SWITCH_PATH_SLASHES_H

/* Each run of "/" in `path` becomes one, in place. */
static inline void switch_single_slashes(char *path)
{
    char *from = path, *to = path;

    for (; *from != '\0'; from++) {
        if (*from != '/' || to == path || to[-1] != '/') {
            *to++ = *from;
        }
    }
    *to = '\0';
}

#endif
