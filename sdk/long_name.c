/*
 * sdk/long_name.c -- species names of more than ten letters (long_name.h).
 */

#include <string.h>

#include "game_numbers.h"
#include "long_name.h"
#include "mod_v6.h"

#define KEPT 64u                        /* (a name is read from the whole text archive) */
#define ROOM 32u
#define END  0xFFFFu

static struct { u16 species, name[ROOM]; } g_kept[KEPT];

void bw_long_name_clear(void)
{
    memset(g_kept, 0, sizeof g_kept);
}

const u16 *bw_long_name(u32 species, const u16 *saved)
{
    u16 *name;
    u32 i;

    if (species == 0u || species > 0xFFFFu) {
        return NULL;
    }
    for (i = 0; i < BW_SAVED_NAME && saved[i] != END; i++) {
    }
    if (i != BW_SAVED_NAME) {
        return NULL;                    /* (a name that fits) */
    }
    name = g_kept[species % KEPT].name;
    if (g_kept[species % KEPT].species != species) {
        for (i = 0; i < ROOM; i++) {
            name[i] = END;
        }
        (void)bw_mod_text_get(2u, GAME_TEXT_SPECIES, species, 0u, name, ROOM - 1u);
        name[ROOM - 1u] = END;
        g_kept[species % KEPT].species = (u16)species;
    }
    return memcmp(name, saved, BW_SAVED_NAME * sizeof *name) == 0 && name[BW_SAVED_NAME] != END ? name : NULL;
}
