/*
 * games/bw2/start.h -- a start of Black 2 or White 2: which game, its data and
 * the player's folder.
 */
#ifndef EIDOS_BW2_START_H
#define EIDOS_BW2_START_H

#include <stddef.h>

#include "setup.h"

/* The program's arguments before anything else reads the settings or the
 * saves: the launcher's (engine/boot/launcher.c), and the profile of the game
 * they mean.  `test`: a run with a saves folder of its own (--save-dir).  0:
 * this module ends with *status (the other pair's game was asked for:
 * engine/boot/pairs.c). */
int bw2_start_args(int argc, char **argv, int test, int *status);

/* The data folder for this run in `data_dir`: the one named (--data-root,
 * BW_DATA_ROOT), else the one made from the player's ROM.  With none there
 * and `window` set, the setup window asks for the ROM and makes it.  0: this
 * module ends with *status. */
int bw2_start_data(BwSetupRequest *req, int window, char *data_dir, size_t n, int *status);

/* A run the player has a game to choose in (no launcher, no test). */
int bw2_start_standalone(void);

/* Each frame, at its safe point: the VERSION flag's work (a ROM read, another
 * game), and a run that begins at the title menu. */
void bw2_start_frame(unsigned long long frame);

/* boot.c: the run starts again, as after the console's reset. */
void boot_run_restart(void);

#endif
