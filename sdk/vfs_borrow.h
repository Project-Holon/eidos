/*
 * sdk/vfs_borrow.h -- files a mod takes from another of the player's games.
 *
 * A mod for Black 2 may use pictures, maps or text Black has, and the other
 * way round.  It ships none of them: its manifest names the games it takes
 * from (`uses = bw`), and a text file, borrowed.txt, says which file stands
 * for which.  eidos reads them from the data made of the player's own ROM.
 * docs/mods.md, "Files of another game", is the description for a mod's maker.
 */

#ifndef BW_PORT_VFS_BORROW_H
#define BW_PORT_VFS_BORROW_H

#include <stddef.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_BORROW_FILE "borrowed.txt"

/* Where the data of a game (one BW_MOD_GAME_* bit) is: its data folder, as
 * bw_set_data_root takes it.  0, or -1 when the player has not added it.  The
 * boot sets it (the install knows the folders, this layer does not); without
 * one only the game that is loaded is there. */
typedef int BwBorrowFindFn(int game, char *out, size_t size);
void bw_borrow_set_find(BwBorrowFindFn *fn);

/* The games a `uses` value names: `bw` and `bw2` for either game of a pair,
 * and the names of a `games` line.  Each pair or game asked for is a group of
 * bits; `out` takes up to `cap` of them.  The groups, or -1 for a word that is
 * no game. */
#define BW_BORROW_USES_MAX 6
int bw_borrow_uses(const char *value, size_t n, int *out, int cap);

/* What the mod in `root` takes from and the player does not have: the bits of
 * the first such group, or 0 when it has all it needs. */
int bw_borrow_missing_at(const char *root);
/* ... when the player plays `game`. */
int bw_borrow_missing_for(const char *root, int game);

/* The mod in `root` takes the whole file `rel` from another game: 0 with its
 * path there, or -1. */
int bw_borrow_whole(const char *root, const char *rel, char *out, size_t size);

/* Each member of the archive `rel` the mod in `root` takes from another game,
 * with its bytes (malloc'd, the callee's from then on).  Stops and returns the
 * first value of `fn` that is not 0; -1 when a file there cannot be read. */
typedef int BwBorrowMemberFn(void *ctx, u32 index, u8 *data, u32 size);
int bw_borrow_members(const char *root, const char *rel, BwBorrowMemberFn *fn, void *ctx);

/* The numbers alone, without reading the other game's files. */
typedef void BwBorrowIndexFn(void *ctx, u32 index);
void bw_borrow_indices(const char *root, const char *rel, BwBorrowIndexFn *fn, void *ctx);

/* borrowed.txt in `folder` of the mod in `root` ("" for the root itself) as
 * `game` reads it, `data` being that game's data folder: `fn` for each line
 * that is wrong (`line` counts from 1), `each` for the archives and files the
 * right ones fill, with the members they give.  The number of right lines. */
typedef void BwBorrowTellFn(void *ctx, u32 line, const char *what);
typedef void BwBorrowReadFn(void *ctx, const char *rel, u32 members);
u32 bw_borrow_check(const char *root, const char *folder, int game, const char *data, BwBorrowTellFn *fn,
                    BwBorrowReadFn *each, void *ctx);

/* Forget what was read (the mod list or the data folder changed). */
void bw_borrow_flush(void);

#ifdef __cplusplus
}
#endif

#endif
