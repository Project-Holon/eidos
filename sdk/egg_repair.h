/*
 * sdk/egg_repair.h -- the Pokemon behind the Bad Eggs of 0.2.8 and 0.2.9
 * (sdk/egg_repair.c).
 */
#ifndef BW_EGG_REPAIR_H
#define BW_EGG_REPAIR_H

#include "types.h"

/* What such an egg still holds of the Pokemon it was: the fields the
 * battle wrote back. */
typedef struct BwZeroEgg {
    u32 exp;
    u16 item;
    u16 moves[4];
    u8 pp[4];
    u8 pp_ups[4];
    u8 form;
} BwZeroEgg;

/* Whether a Pokemon record (its first 0x88 bytes, as the game keeps it:
 * masked) is one of these eggs; `out` (may be NULL) takes what it holds.
 * No game is needed. */
int bw_zero_egg_read(const u8 *record, BwZeroEgg *out);

/* A save was loaded into `game_data` (save.load; `zone` is the zone the
 * save was made in): each such egg of the party and the Boxes whose
 * species the evidence names becomes that Pokemon again, in the game's
 * memory.  The save file changes when the player saves, as ever.  The
 * number of eggs found; `rebuilt` (may be NULL) takes how many of them
 * were rebuilt. */
int bw_egg_repair_save_loaded(void *game_data, u32 zone, int *rebuilt);

/*
 * An egg that several species fit is the player's to name: "Restore" in
 * its menu (the party list, stubs/ov/patch_ov091_*_egg.c, and the
 * one-screen PC Boxes, engine/ui/recipe_pc.c) lists them.  Both calls run
 * on the game's thread.
 */

/* The species that fit the egg in `record` (a party or a Box record), the
 * most evolved first, then in Pokedex order: at most `cap` of them in
 * `species` (may be NULL with cap 0).  How many fit in all; 0 when the
 * record is no such egg or no save is loaded. */
int bw_egg_repair_fits(const void *record, u16 *species, int cap);

/* The egg becomes `species`, in the game's memory: 1, or 0 with the record
 * untouched when it is no such egg or the species does not fit it.
 * `party`: the record is a party record, else a Box record. */
int bw_egg_repair_as(void *record, int party, u16 species);

#endif
