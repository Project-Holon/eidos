/*
 * games/bw2/mods.h -- the mods' part of the start and of the frame.
 */

#ifndef BW2_MODS_H
#define BW2_MODS_H

/* The player's list and the mods on it, before the game runs: at the start and after every reset. */
void bw2_mods_start(void);

/* Once a frame: the archive members a mod changed while the game runs. */
void bw2_mods_frame(void);

#endif
