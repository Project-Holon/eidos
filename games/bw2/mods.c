/*
 * games/bw2/mods.c -- the mods of Black 2 and White 2: the player's list, each
 * mod's manifest, the files a mod lays over the game's (sdk/vfs.c) and its
 * tables (docs/game-tables.md).
 *
 * What is not in this program yet: a mod's rules, its code and its hooks, and
 * the tables that sdk/mod_check.c names.  A mod that has them is not loaded
 * (sdk/mod_check.c, docs/bw2.md).  sdk/mod_loader.c, with those parts, takes
 * this file's place.
 */

#include "balls.h"
#include "battle_gimmick.h"
#include "battle_handlers.h"
#include "bw_limits.h"
#include "item_heal.h"
#include "mod_check.h"
#include "mod_event.h"
#include "mod_loader.h"
#include "mod_manifest.h"
#include "mod_menu.h"
#include "mod_rule.h"
#include "mod_slot.h"
#include "mod_strings.h"
#include "mod_table.h"
#include "mod_v6.h"
#include "move_anims.h"
#include "ow_sprites.h"
#include "shops.h"
#include "trainer_mons.h"
#include "mods.h"
#include "vfs.h"
#include "wild_forms.h"

#include <stddef.h>
#include <stdio.h>

extern void bw_set_mod_root(const char *path);    /* sdk/vfs.c */
extern void bw_text_from_apply(void);           /* sdk/text_from.c */

/* sdk/mod_manifest.c, which takes and gives the record as a void pointer */
extern void *bw_mod_manifest_new(const char *dir_name);
extern void  bw_mod_manifest_delete(void *manifest);
extern int   bw_mod_manifest_parse_dir(void *manifest, const char *root, const char *dir_name);
extern int   bw_mod_manifest_apply(void *manifest);
extern void  bw_mod_manifest_applied_clear(void);
extern void  bw_mod_manifest_set_port_version(const char *version);

#define MODS_MAX 256u

static void *g_manifests[MODS_MAX];
static u32 g_manifest_count;

static void load_one(u32 index)
{
    const char *root = bw_mod_root_at(index), *name = bw_mod_name_at(index), *label;
    BwModManifest *m;

    if (root == NULL) {
        return;
    }
    label = name != NULL && name[0] != '\0' ? name : root;
    if (g_manifest_count >= MODS_MAX) {
        fprintf(stderr, "eidos: mod %s: too many mods\n", label);
        return;
    }
    m = (BwModManifest *)bw_mod_manifest_new(name);
    if (m == NULL) {
        fprintf(stderr, "eidos: mod %s: no room for the manifest\n", label);
        return;
    }
    if (bw_mod_manifest_parse_dir(m, root, name) != 0) {
        fprintf(stderr, "eidos: mod %s: the manifest could not be read\n", label);
    }
    if (bw_mod_manifest_apply(m) != 0) {
        bw_mod_manifest_delete(m);      /* (refused, and said there) */
        return;
    }
    g_manifests[g_manifest_count++] = m;
    bw_mod_strings_bind(m->state, root);
    bw_mod_check_say(root, label);
}

/* mod_loader.h */
int bw_mod_loader_load_all(void)
{
    u32 i, count = bw_mod_count();

    for (i = 0; i < count; i++) {
        load_one(i);
    }
    return 0;                           /* (it counts the mods whose code runs) */
}

void bw_mod_loader_stop_all(void)
{
    while (g_manifest_count != 0u) {
        bw_mod_manifest_delete(g_manifests[--g_manifest_count]);
        g_manifests[g_manifest_count] = NULL;
    }
    bw_mod_manifest_applied_clear();
}

/* No mod's code is loaded, so none is found by its namespace. */
const char *bw_mod_loader_root_of(const char *ns) { (void)ns; return NULL; }

/* mod_event.h, mod_rule.h, mod_table.h: nothing is bound */
void bw_mod_event_reset(void) { }
void bw_mod_event_bind_all(void) { }
void bw_mod_rule_reset(void) { }
void bw_mod_table_reset(void) { }

/* mod_slot.h: no address of this game is offered to a mod, so the manifest
 * layer refuses each override line and says so (sdk/mod_manifest.c). */
int bw_mod_slot_declared(unsigned int region, unsigned int addr) { (void)region; (void)addr; return 0; }
const char *bw_mod_slot_prototype(unsigned int region, unsigned int addr) { (void)region; (void)addr; return NULL; }
void bw_mod_slot_set_switch(const char *owner, unsigned int region, unsigned int addr, const char *name)
{
    (void)owner; (void)region; (void)addr; (void)name;
}
void bw_mod_slot_forget_switches(const char *owner) { (void)owner; }

/* mods.h */
static const char *g_only;

void bw2_mods_only(const char *path)
{
    g_only = path;
}

void bw2_mods_start(void)
{
    u32 i, count;

    bw_mod_loader_stop_all();
    if (g_only != NULL) {
        bw_set_mod_root(g_only);
    } else {
        bw_mod_menu_start();
    }
    bw_ow_sprites_apply();
    (void)bw_limits_apply();
    bw2_items_reset();
    /* the tables, in the order of Black's program (engine/boot/run.c) */
    bw_bh_load();
    bw_gimmick_load();
    bw_text_from_apply();
    bw_trmons_load();
    bw_shops_load();
    bw_move_anims_load();
    bw_item_heal_load();
    bw_balls_load();
    bw_wild_forms_load();
    (void)bw_mod_loader_load_all();
    count = bw_mod_count();
    for (i = 0; i < count; i++) {
        fprintf(stderr, "eidos_bw2: mod in force: %s\n", bw_mod_root_at(i));
    }
}

void bw2_mods_frame(void)
{
    bw_mod_vfs_frame();
}
