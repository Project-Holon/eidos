/*
 * games/bw2/themes/pictures.h -- the game's own small pictures for the
 * themes, by name.  Each is a row of pictures.inc and is read from the
 * player's data when it is first asked for.
 */
#ifndef BW2_THEME_PICTURES_H
#define BW2_THEME_PICTURES_H

#include "kit.h"

/* NULL: there is no such row, or the player's data has not got it (logged
 * once).  The picture stays where it is until the data changes. */
const UiImage *bw2_picture(const char *name);

#endif /* BW2_THEME_PICTURES_H */
