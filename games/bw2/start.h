/*
 * games/bw2/start.h -- where a start of this program finds the game's data
 * and the player's saves.
 */
#ifndef EIDOS_BW2_START_H
#define EIDOS_BW2_START_H

#include <stddef.h>

#include "setup.h"

/* The data folder for this run in `data_dir`: the one named (--data-root,
 * BW_DATA_ROOT), else the one made from the player's ROM.  With none there
 * and `window` set, the setup window asks for the ROM and makes it.  0: the
 * program ends with *status. */
int bw2_start_data(BwSetupRequest *req, int window, char *data_dir, size_t n, int *status);

/* The player's own folder for this game (`saves`: its saves/), made if it is
 * not there: <user folder>/profiles/Black 2.  `profile`: the folder a
 * launcher names instead, or NULL.  -1: it cannot be made. */
int bw2_start_profile(const char *profile, char *saves, size_t n);

#endif
