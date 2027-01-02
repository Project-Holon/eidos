/*
 * sdk/save_lock.h -- a save that holds Pokemon or moves the game does not know.
 *
 * A Pokemon of a mod that is off ends the game on its error screen the moment
 * its picture or data is asked for, and a move does the same.  Such a save is
 * shown with the reason and asks before it opens.
 *
 * The lock needs proof.  A Pokemon counts only when its record reads whole (its
 * checksum), its species or a move is past the game's own last one, and the
 * game's data as the mods make it has no record for that number.  A save that
 * cannot be read, an archive that cannot be opened, a number with a record:
 * no lock.  A save of the plain game cannot be locked at all.
 */
#ifndef BW_SAVE_LOCK_H
#define BW_SAVE_LOCK_H

#include <stddef.h>

#include "types.h"

typedef struct BwSaveLock {
    u32 mons, moves;            /* how many Pokemon: of an unknown species, with an unknown move */
    u32 species, move;          /* the first number of each, 0 none */
    u32 named;                  /* the first few's names (of the first kind when there are both), in UTF-8 */
    char name[3][32];
} BwSaveLock;

/* Whether the game's data has the species or the move; what the lock asks. */
typedef int (*BwSaveKnows)(u32 number);

/* The image's unknown Pokemon and moves: 1 when there is one.  NULL for the
 * game's own data. */
int bw_save_lock_of(const u8 *image, size_t size, BwSaveKnows species, BwSaveKnows move, BwSaveLock *out);

/* The save the title offers: 1 when it is locked and the player has not
 * opened it anyway.  bw_save_lock_open: he has, for this run. */
int  bw_save_locked(BwSaveLock *out);
void bw_save_lock_open(void);

/* The title's question over Continue, line `i`: 0 what it is, 1 the reason,
 * 2 and 3 what A and B do.  bw_save_lock_units gives it as the game's text,
 * at most `room` units with the end, each line of it at most `wide`. */
#define BW_SAVE_LOCK_LINES 4
const char *bw_save_lock_line(int i);
u32 bw_save_lock_units(int i, unsigned short *out, u32 room, u32 wide);

/* The question was asked for, not the game's own about a new game: 1 until it is taken down. */
int  bw_save_lock_asking(void);
void bw_save_lock_ask(int on);
int  bw_save_lock_wanted(void);     /* Continue was chosen: 1 when the question comes first */

/* A mod's folder adds Pokemon or moves of its own: the saves it was played with
 * need it. */
int bw_mod_adds_mons(const char *root);

/* A move the game's data has a record of (Metronome's pick). */
int bw_move_there(u32 move);

#endif
