/*
 * games/bw2/addrs.h -- the game's own words this folder's files read, by the
 * cartridge the program is built for (EIDOS_BW2_VERSION, games/bw2/build.cmake).
 * White 2 has the same functions and data as Black 2, most of them 44 or 64
 * bytes further on.
 */
#ifndef BW2_ADDRS_H
#define BW2_ADDRS_H

#ifdef EIDOS_BW2_WHITE2
#define DS_GAME_SYSTEM   0x02141134u    /* _GameSystemGlobal */
#define DS_SIN_COS       0x020946E8u    /* FX_SinCosTable_ */
#define DS_CHECK_INDEX   0x02182480u    /* _SealedCheckPassIndex */
#define DS_CHECK_ANSWERS 0x02182484u    /* _SealedCheckCallbacks */
#else
#define DS_GAME_SYSTEM   0x021410F4u
#define DS_SIN_COS       0x020946BCu
#define DS_CHECK_INDEX   0x02182440u
#define DS_CHECK_ANSWERS 0x02182444u
#endif

#endif
