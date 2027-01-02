/*
 * install/family.h -- the games eidos plays, for the install: two pairs,
 * Black and White, and Black 2 and White 2.  Each pair has its game codes,
 * names, known good dumps and the folder its data is kept in.
 *
 * A game module (docs/lp64.md) is built for one pair, and what has no game
 * named in it (the data folder of a plain start, its config file) means that
 * pair's: bw_family_here.
 */

#ifndef EIDOS_FAMILY_H
#define EIDOS_FAMILY_H

#include <stddef.h>

#include "install.h"
#include "types.h"

typedef struct BwKnownDump {
    const char *gamecode;
    u32         size;
    const char *sha1;
} BwKnownDump;

typedef struct BwFamily {
    BwGame first;               /* the pair's first game; its second is the next number */
    const char *prefix[2];      /* the first three letters of the game codes */
    const char *title[2];       /* after "Pokemon ": "Black" */
    /* The cartridges it plays, by the last letter of the game code, and in
     * words for the others: "eidos plays the ... for now". */
    const char *regions;
    const char *regions_text;
    const char *home;           /* a folder of its own in the eidos home, "" none */
    const BwKnownDump *dumps;   /* [0]: the first game's reference cartridge */
    int         ndumps;
} BwFamily;

#define BW_FAMILIES 2
extern const BwFamily bw_families[BW_FAMILIES];

/* The pair this module is built for (games/bw2/build.cmake: the second). */
#ifdef EIDOS_BW2
#define bw_family_here (&bw_families[1])
#else
#define bw_family_here (&bw_families[0])
#endif

/* The pair of a game (BW_GAME_UNKNOWN: this module's), and which of the two it is. */
const BwFamily *bw_family_of(int game);
#define bw_game_second(game) (((game) - 1) & 1)
#define bw_game_partner(game) ((BwGame)((((game) - 1) ^ 1) + 1))      /* the pair's other one */

/* Whether this program plays `game`: a program that holds both modules plays
 * the four of them, a test program of one module its own. */
int bw_game_played(int game);

/* What the program asks for, after "Pokemon ": "Black or White". */
const char *bw_games_wanted(void);

#endif /* EIDOS_FAMILY_H */
