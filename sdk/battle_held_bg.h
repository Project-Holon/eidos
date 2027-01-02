/*
 * sdk/battle_held_bg.h -- a background the battle view holds behind the
 * Pokemon for as long as a state of the field lasts (a terrain's
 * `background`, docs/battle-handlers.md).
 *
 * The picture is one of a/0/9/5, the archive of the moves' backgrounds
 * (three files each: the map, the tiles, the colours).  It stands in for the
 * battle's scenery, the real map's or the game's own, in both layouts, and
 * takes none of the hardware's layers (engine/g2d/g2d.h G2dHeldBg): the
 * messages, the ability plates and a move's own background work as before.
 * A script that hides the field to show a picture of its own shows it, and
 * the held one is back when the script shows the field again.
 *
 * The view alone: the client of the battle sets it from a server command
 * (stubs/ov/patch_ov093_btl_client_gimmick.c), nothing of the battle reads it.
 */
#ifndef BW_PORT_BATTLE_HELD_BG_H
#define BW_PORT_BATTLE_HELD_BG_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* `scroll` of bw_held_bg_set: the picture's movement, pixels a second to the
 * left (x) and up (y), -120 to 120 each. */
#define BW_HELD_BG_SCROLL_MAX 120

/* Reads the picture whose first file is `file` of a/0/9/5 in, to be held
 * next: 0 when it cannot be, with the reason on stderr. */
int  bw_held_bg_ready(int file);

/* Holds the picture whose first file is `file` of a/0/9/5; -1: none.  A file
 * that is not there or is no 16-colour picture is said on stderr and the
 * battle's own view stays.  1 when a picture is held now. */
int  bw_held_bg_set(int file, int scroll_x, int scroll_y);

/* The first file of the picture held now, -1 for none. */
int  bw_held_bg_file(void);

/* Whether the battle's scenery is left out now for the held picture: one is
 * held, a battle's effects run and no script hides the field. */
int  bw_held_bg_shown(void);

/* Whether the held picture is one DS screen wide (its map's right half has
 * nothing): a wide view draws it larger, any other goes on past the sides. */
int  bw_held_bg_one_screen(void);

/* The battle's view goes, or the machine is reset: nothing is held. */
void bw_held_bg_clear(void);

#ifdef __cplusplus
}
#endif

#endif
