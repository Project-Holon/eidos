/*
 * sdk/vfs_pokegra.h -- the checks on a mod's sprite files, done once when an
 * archive is merged (sdk/vfs_narc.c).  Bytes only, without the game.
 */
#ifndef SDK_VFS_POKEGRA_H
#define SDK_VFS_POKEGRA_H

#include "types.h"

#include "game_numbers.h"

#define BW_POKEGRA_REL "a/0/0/4"
#define BW_POKEGRA_SET 20u      /* the members of one Pokemon */
#define BW_POKEGRA_SETS GAME_SPRITE_SETS    /* the game's own sets */
#define BW_POKEGRA_MOD_SET GAME_FIRST_SLOT  /* the first a mod adds */

/*
 * A cell bank (NCER) whose head ends before its string and extended data
 * offsets, copied with the whole 24-byte head the game reads, the two
 * offsets 0.  NULL when the file is no cell bank or has the whole head.
 * The caller frees the copy.
 */
u8 *bw_ncer_whole_head(const u8 *file, u32 size, u32 *out_size);

/*
 * Whether the animation files of one Pokemon's battle sprites hold together:
 * every offset inside its file, every index inside the file it points into.
 * data/sizes are the set's 20 members, an empty one is not looked at.
 * Returns 0, or -1 with the member (0 to 19) and what is wrong with it.
 */
int bw_pokegra_check(const u8 *const *data, const u32 *sizes, u32 *member, const char **why);

#endif
