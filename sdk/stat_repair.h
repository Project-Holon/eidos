/*
 * sdk/stat_repair.h -- the party's stats worked out again when a save loads
 * (sdk/stat_repair.c).
 */
#ifndef BW_STAT_REPAIR_H
#define BW_STAT_REPAIR_H

#include "types.h"

/* A save was loaded into `game_data` (save.load): each Pokemon of the party
 * gets its stats from the game's own sum again, in the game's memory.  The
 * save file changes when the player saves, as ever.  The number of Pokemon
 * whose stats changed. */
int bw_stat_repair_save_loaded(void *game_data);

#endif
