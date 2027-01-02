/*
 * sdk/save_backup.h -- the save before the one being written is kept.
 *
 * Each time the game saves, the file as it was is copied first, beside it:
 *
 *     saves/pokeblack.sav  ->  saves/backups/pokeblack 2027-01-01 17-45-12.bak
 *
 * The same for a slot (slots/backups/), a multiplayer game (games/backups/),
 * a joined player's save at the host, and the mods' files of the save
 * (mods/<name>/backups/).  A copy, not a rename: the save itself is never
 * missing, whatever happens in between.  Nothing here deletes a file.
 */
#ifndef BW_SAVE_BACKUP_H
#define BW_SAVE_BACKUP_H

#include <stddef.h>

#include "types.h"

/* The game begins to save: the files written from now on are kept under this
 * moment's time, each of them once. */
void bw_save_backup_begin(void);

/* Keep the file at `path` as it is now.  1 a backup was made, 0 there was
 * nothing to keep (no file, an empty one, or this save kept it already), -1 it
 * could not be made: the log says so, and the caller writes all the same. */
int bw_save_backup(const char *path);

/* The same, now, and however often: a file that changes outside the game's own
 * saves (a joined player's save that reaches the host). */
int bw_save_backup_now(const char *path);

/* The newest backup of the save at `path`: 0 with its path in `out`, -1 when there is none. */
int bw_save_backup_newest(const char *path, char *out, size_t size);

#endif
