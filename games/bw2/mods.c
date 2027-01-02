/*
 * games/bw2/mods.c -- the start of a run's mods in Black 2 and White 2, in the
 * order of Black's program (engine/boot/run.c): the player's list, the files a
 * mod lays over the game's (sdk/vfs.c), its tables (docs/game-tables.md), then
 * its rules (sdk/mod_loader.c).
 *
 * A mod's own code does not run in this program yet: a mod that has some is
 * not loaded (sdk/mod_check.c, docs/bw2.md).
 */

#include "battle_text.h"
#include "battle_weather.h"
#include "terrain_table.h"
#include "balls.h"
#include "battle_gimmick.h"
#include "battle_handlers.h"
#include "bw_limits.h"
#include "found_items.h"
#include "species_ability.h"
#include "evolutions.h"
#include "item_heal.h"
#include "mod_check.h"
#include "mod_frame.h"
#include "mod_loader.h"
#include "mod_menu.h"
#include "mod_table.h"
#include "mod_v6.h"
#include "move_anims.h"
#include "follow.h"
#include "ow_sprites.h"
#include "shops.h"
#include "trainer_mons.h"
#include "mods.h"
#include "vfs.h"
#include "wild_forms.h"

#include <stddef.h>
#include <stdio.h>

#include "avatar.h"

extern void bw_set_mod_root(const char *path);    /* sdk/vfs.c */
extern void bw_text_from_apply(void);           /* sdk/text_from.c */
extern void bw_mod_timer_start(void);           /* sdk/mod_timer.c */

/* mods.h */
const char *g_boot_only_mod;    /* (engine/boot/main.c's name: profile.c asks for it) */

void bw2_mods_start(void)
{
    u32 i, count;

    bw_mod_loader_stop_all();
    bw_mod_timer_start();
    if (g_boot_only_mod != NULL) {
        bw_set_mod_root(g_boot_only_mod);
    } else {
        bw_mod_menu_start();
    }
    bw_ow_sprites_apply();
    (void)avatar_field_register();      /* (after the mods' sprites, before a field opens the archives) */
    (void)bw_limits_apply();
    bw_follow_load();
    bw2_items_reset();
    /* the tables, in the order of Black's program (engine/boot/run.c) */
    /* (first the names its lines can use: battle texts, weathers, terrains) */
    bw_btx_load();
    bw_bw_load();
    bw_tt_load();
    bw_bh_load();
    bw_gimmick_load();
    bw_text_from_apply();
    bw_btx_apply();
    bw_trmons_load();
    bw_shops_load();
    bw_move_anims_load();
    bw_item_heal_load();
    bw_balls_load();
    bw_wild_forms_load();
    bw_found_load();
    bw_species_ability_load();
    bw_evolutions_load();
    (void)bw_mod_loader_load_all();
    count = bw_mod_count();
    for (i = 0; i < count; i++) {
        fprintf(stderr, "eidos_bw2: mod in force: %s\n", bw_mod_root_at(i));
    }
}

void bw2_mods_frame(void)
{
    bw_mod_vfs_frame();
    bw_mod_frame_tick();
}
