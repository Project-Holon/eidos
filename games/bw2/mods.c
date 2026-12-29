/*
 * games/bw2/mods.c -- the mods of Black 2 and White 2: the player's list, each
 * mod's manifest, and the files a mod lays over the game's (sdk/vfs.c).
 *
 * This is the loader's part that needs no address of the game.  What runs on
 * the game's own functions is not in this program yet: a mod's rules, its
 * tables, its code and its hooks.  A mod that has them is loaded for its
 * files and its settings, and the log says which parts of it do not run
 * (docs/bw2.md).  sdk/mod_loader.c, with those parts, takes this file's place.
 */

#include "bw_limits.h"
#include "mod_event.h"
#include "mod_loader.h"
#include "mod_manifest.h"
#include "mod_menu.h"
#include "mod_rule.h"
#include "mod_slot.h"
#include "mod_strings.h"
#include "mod_table.h"
#include "mod_v6.h"
#include "mods.h"
#include "plat_dir.h"
#include "vfs.h"

#include <stddef.h>
#include <stdio.h>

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

static void say_not_run(const BwModManifest *m, const char *label)
{
    if (m->rule_count != 0u) {
        fprintf(stderr, "eidos: mod %s: its %u rule(s) do not run in this game yet\n", label, (unsigned)m->rule_count);
    }
    if (m->table_count != 0u) {
        fprintf(stderr, "eidos: mod %s: its %u table(s) are not read in this game yet\n", label,
                (unsigned)m->table_count);
    }
    if (m->code != NULL && m->code[0] != '\0') {
        fprintf(stderr, "eidos: mod %s: its code (%s) does not run in this game yet\n", label, m->code);
    }
    if (m->ui_text != NULL && m->ui_text[0] != '\0') {
        fprintf(stderr, "eidos: mod %s: its interface words (%s) are not read in this game yet\n", label, m->ui_text);
    }
}

/* A table at the root of a mod that has files of its own for this game is not
 * read (sdk/vfs.h, bw_mod_table_path): said, so that nobody looks for it. */
static int table_entry(void *user, const char *name)
{
    const char *root = *(const char *const *)user;
    char path[1200];
    FILE *f;

    if (bw_mod_table_path(path, sizeof path, root, name) != 0) {
        return 0;
    }
    if ((f = fopen(path, "rb")) != NULL) {
        fclose(f);
        return 0;
    }
    fprintf(stderr, "eidos: mod %s: eidos/tables/%s is for Black and White, " BW_MOD_GAMES_BW2 " has none\n", root, name);
    return 0;
}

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
    {
        char dir[1200];

        if (snprintf(dir, sizeof dir, "%s/eidos/tables", root) < (int)sizeof dir) {
            (void)bw_plat_list_dir(dir, table_entry, &root);
        }
    }
    say_not_run(m, label);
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
void bw2_mods_start(void)
{
    u32 i, count;

    bw_mod_loader_stop_all();
    bw_mod_menu_start();
    (void)bw_limits_apply();
    bw2_items_reset();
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
