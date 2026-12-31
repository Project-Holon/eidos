/*
 * sdk/mod_hook_names.c -- the pairs of hooks.json in Black 2 and White 2
 * (mod_hook_names.h).
 */
#include "mod_hook_names.h"

#include <stddef.h>

static const struct {
    unsigned int region, addr;
    const char  *name;
    const char  *sig;       /* its result and arguments (mod_slot.h, BwModSlotWords) */
    unsigned int its_region, its_addr;      /* in Black 2's layout, which White 2 has too */
    const char  *why;       /* not NULL: no hook there, for this reason */
} k_names[] = {
#include "mod_hook_names.inc"
};

int bw_mod_hook_place(unsigned int *region, unsigned int *addr, const char **name, const char **why)
{
    unsigned int i;

    *name = NULL;
    *why = NULL;
    for (i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
        if (k_names[i].region == *region && k_names[i].addr == *addr) {
            *name = k_names[i].name;
            *why = k_names[i].why;
            if (*why != NULL) {
                return -1;
            }
            *region = k_names[i].its_region;
            *addr = k_names[i].its_addr;
            return 0;
        }
    }
    *why = "it is not on the list of functions a mod can hook (hooks.json; the address there is Black's, in every game)";
    return -1;
}
