/*
 * sdk/mod_hook_names.h -- a function a mod hooks, in Black 2 and White 2.
 *
 * A mod names a function by its row of hooks.json: the region and the address
 * it has in Black.  In Black and White that is where it is.  Black 2 and
 * White 2 have the function elsewhere, so there the pair is a name, and
 * mod/hook_names.tsv (tools/hooknames.py) says what it stands for.  No pair of
 * Black's list is the address of a listed function of Black 2 or White 2, so
 * the two cannot be taken for each other.
 */
#ifndef BW_PORT_MOD_HOOK_NAMES_H
#define BW_PORT_MOD_HOOK_NAMES_H

#ifdef __cplusplus
extern "C" {
#endif

/* Put the running game's place of the function in *region and *addr.
 * 0, or -1 with why in *why (a sentence's end).  *name is Black's name of the
 * function, NULL when the pair is no row of the list.  Only the builds of
 * Black 2 and White 2 have this function. */
int bw_mod_hook_place(unsigned int *region, unsigned int *addr, const char **name, const char **why);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_MOD_HOOK_NAMES_H */
