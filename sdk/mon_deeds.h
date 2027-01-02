/*
 * sdk/mon_deeds.h -- what a Pokemon has done, for the evolutions that ask it
 * (sdk/evolutions.h): steps as the party's first, uses of a move, recoil taken,
 * Pokemon of a species knocked out, critical hits in one battle.
 *
 * Counted only for a Pokemon whose species a mod gives such an evolution, and
 * kept by its personality and trainer id in a file of eidos's own beside the
 * save (saves/mods/eidos.deeds/).  Without the file it starts again at nothing.
 */
#ifndef BW_MON_DEEDS_H
#define BW_MON_DEEDS_H

#include "types.h"

typedef struct BwDeed {
    u32 personality, ot;
    u32 steps;
    u16 recoil;                         /* since it last fainted */
    u16 crits;                          /* in the battle that runs, or the last one; not kept */
    struct { u16 what, times; } used[4], ko[2];
} BwDeed;

/* The record of a Pokemon, NULL when it has none. */
const BwDeed *bw_deed_of(u32 personality, u32 ot);

void bw_deeds_frame(void);              /* each frame of the game: the steps */
void bw_deeds_battle_event(void *flow, int event);      /* each battle event, its values readable */
void bw_deeds_battle_start(void);

void bw_deeds_clear(void);              /* a new game */
void bw_deeds_save_loaded(void);
void bw_deeds_save(void);

/* For the tests: the record, made when it is not there. */
BwDeed *bw_deed_make(u32 personality, u32 ot);

#endif
