/*
 * sdk/mod_loader.h -- the port's loader (docs/mod-implementation.md,
 * section 3).
 *
 * The loader opens a mod's library, checks the versions, calls the mod's
 * start-up with the host table, and installs the mod's overrides.  On the
 * way down it reverts the slots the mod installed, calls the mod's stop and
 * unloads the library.
 *
 * The load point is after the save is chosen and before the game runs; the
 * stop is on exit and when the player disables a mod.
 */

#ifndef BW_PORT_MOD_LOADER_H
#define BW_PORT_MOD_LOADER_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Load every mod that has a `code` key, in load order.  Returns how many
 * were loaded.  A mod the port refuses (a version that does not match, a
 * manifest that cannot be read) is reported and not loaded.
 */
int bw_mod_loader_load_all(void);

/*
 * Stop and unload every loaded mod, the last loaded first: the mod's state
 * is stored, its slots are reverted, its stop is called and its library is
 * unloaded, in that order.
 */
void bw_mod_loader_stop_all(void);

/*
 * Stop and unload one loaded mod, the one at `index` in load order.  This
 * is the path the player takes when they disable a mod.  Returns 0, or -1
 * when there is no such mod.
 */
int bw_mod_loader_stop(u32 index);

/* How many mods are loaded. */
u32 bw_mod_loader_count(void);

/* The port's own version, the one a mod with raw hooks pins. */
const char *bw_mod_loader_port_version(void);

/* A loaded mod's name, in load order, or NULL. */
const char *bw_mod_loader_name_at(u32 index);

/* A loaded mod's state namespace, in load order, or NULL. */
const char *bw_mod_loader_namespace_at(u32 index);

/* The state of the started mod with namespace `ns`, or NULL. */
void *bw_mod_loader_state_of(const char *ns);

/* The folder of the loaded mod with namespace `ns`, or NULL. */
const char *bw_mod_loader_root_of(const char *ns);

/* The namespace and the code slot + 1 (0: no code) of the mod folder at
 * `index` of the mod list (bw_mod_root_at), rules-only mods included: whose
 * battle code a table line is.  -1 when the loader has not read it. */
int bw_mod_loader_owner_at(u32 index, const char **ns, u32 *owner);
/* The name a mod's state and settings go by, read from its folder: for the
 * tables, which are read before the mods are loaded.  0, or -1. */
int bw_mod_loader_ns_of(const char *root, char *out, size_t cap);

/* The functions of the game the loaded mod `name` asked to hook and could not
 * (bw_mod_wasm_hooks_off), "" for none. */
const char *bw_mod_loader_hooks_off(const char *name);

/* The multiplayer compatibility number of the loaded mod at `index`
 * (manifest `multiplayer = <n>`), or 0 when it states none. */
int bw_mod_loader_multiplayer_at(u32 index);

#ifdef __cplusplus
}
#endif
#endif /* BW_PORT_MOD_LOADER_H */
