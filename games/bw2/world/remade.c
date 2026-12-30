/*
 * games/bw2/world/remade.c -- the remade models (engine/world/bmap_remade.h)
 * of Black 2 and White 2.
 *
 * Most models of Black's Unova are in this game too, a building under the same
 * number and a map block under another.  Black's row then serves here under
 * this game's name (remade_names.inc).  A model that only this game has, or one
 * that needs settings of its own, has its row in k_own, which goes first.
 */

#include <string.h>

#include "bmap_remade.h"

/* engine/world/bmap_remade.c as tools/uibind.py binds it here (ui/sets/backdrop/lines.tsv) */
const BmapRemade *bmap_remade_black(const char *name);

static const BmapRemade k_own[] = {
#include "remade_own.inc"
    { NULL, NULL, NULL }
};

static const struct { const char *name, *black; } k_names[] = {
#include "remade_names.inc"
};

#define ROWS (sizeof k_own / sizeof k_own[0] - 1u + sizeof k_names / sizeof k_names[0])

static BmapRemade g_rows[ROWS + 1u];
static unsigned g_nrows;

static int have(const char *name)
{
    unsigned i;

    for (i = 0; i < g_nrows && strcmp(g_rows[i].name, name) != 0; i++) {
    }
    return i < g_nrows;
}

/* (before main: the game thread and the one that builds maps ahead both ask) */
static void __attribute__((constructor)) rows_make(void)
{
    unsigned i;

    for (i = 0; k_own[i].name != NULL; i++) {
        g_rows[g_nrows++] = k_own[i];
    }
    for (i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
        const BmapRemade *b = bmap_remade_black(k_names[i].black);

        if (b != NULL && !have(k_names[i].name)) {
            g_rows[g_nrows] = *b;
            g_rows[g_nrows++].name = k_names[i].name;
        }
    }
}

const BmapRemade *bmap_remade_at(unsigned i)
{
    return i < g_nrows ? &g_rows[i] : NULL;
}

const BmapRemade *bmap_remade_find(const char *name)
{
    unsigned i;

    for (i = 0; i < g_nrows; i++) {
        if (strcmp(g_rows[i].name, name) == 0) {
            return &g_rows[i];
        }
    }
    return NULL;
}
