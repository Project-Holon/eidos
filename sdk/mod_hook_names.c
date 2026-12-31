/*
 * sdk/mod_hook_names.c -- the pairs of hooks.json in Black 2 and White 2
 * (mod_hook_names.h).
 */
#include "mod_hook_names.h"

#include <stddef.h>

typedef struct HookPlace {
    unsigned int region, addr;
    const char  *why;       /* not NULL: no hook there, for this reason */
} HookPlace;

static const struct {
    unsigned int region, addr;
    const char  *name;
    const char  *sig;       /* its arguments (mod_slot.h, BwModSlotWords): tools/declport.py compares them */
    HookPlace    game[2];   /* Black 2, White 2 */
} k_names[] = {
#include "mod_hook_names.inc"
};

#if defined(EIDOS_BW2_WHITE2)
#define THIS_GAME 1
#else
#define THIS_GAME 0
#endif

int bw_mod_hook_place(unsigned int *region, unsigned int *addr, const char **name, const char **why)
{
    unsigned int i;

    *name = NULL;
    *why = NULL;
    for (i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
        if (k_names[i].region == *region && k_names[i].addr == *addr) {
            const HookPlace *p = &k_names[i].game[THIS_GAME];

            *name = k_names[i].name;
            *why = p->why;
            if (p->why != NULL) {
                return -1;
            }
            *region = p->region;
            *addr = p->addr;
            return 0;
        }
    }
    *why = "it is not on the list of functions a mod can hook (hooks.json; the address there is Black's, in every game)";
    return -1;
}
