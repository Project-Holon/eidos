/*
 * games/bw2/addrs.h -- the game's own words this folder's files read, and
 * which of the two games runs.
 *
 * The program is built with English Black 2's layout.  White 2 and the other
 * languages hold the same program at other places; their images are laid out as
 * Black 2's when they are read (sdk/langmap.c), so these addresses hold for all.
 */
#ifndef BW2_ADDRS_H
#define BW2_ADDRS_H

#define DS_GAME_SYSTEM   0x021410F4u    /* _GameSystemGlobal */
#define DS_SIN_COS       0x020946BCu    /* FX_SinCosTable_ */
#define DS_CHECK_INDEX   0x02182440u    /* _SealedCheckPassIndex */
#define DS_CHECK_ANSWERS 0x02182444u    /* _SealedCheckCallbacks */

/* The cartridge played is White 2's (sdk/langmap.c, src/game/version.h). */
extern int g_pm_version;
#define BW2_WHITE2 (g_pm_version == 2)

#endif
