/*
 * install/family.h -- the pair of games a program plays, for the install:
 * their game codes, names, known good dumps and the folder the program keeps
 * its data in.  install/family.c has Black and White; the program of another
 * pair links a table of its own in its place (games/bw2/family.c).
 *
 * BW_GAME_BLACK and BW_GAME_WHITE (install.h) mean the pair's first and
 * second game.
 */

#ifndef EIDOS_FAMILY_H
#define EIDOS_FAMILY_H

#include <stddef.h>

#include "types.h"

typedef struct BwKnownDump {
    const char *gamecode;
    u32         size;
    const char *sha1;
} BwKnownDump;

typedef struct BwFamily {
    const char *prefix[2];      /* the first three letters of the game codes */
    const char *title[2];       /* after "Pokemon ": "Black" */
    /* What the program asks for, after "Pokemon ": "Black or White". */
    const char *wanted;
    const char *wanted_codes;   /* "game codes IRB and IRA" */
    int         plays[2];       /* this program plays the first, the second */
    /* The cartridges it plays, by the last letter of the game code, and in
     * words for the others: "eidos plays the ... for now". */
    const char *regions;
    const char *regions_text;
    /* Another pair, refused by name instead of as "a DS game". */
    const char *other_prefix[2];
    const char *other_title[2];
    const char *other_text;     /* the sentence after "This is Pokemon X." */
    const char *home;           /* a folder of its own in the eidos home, "" none */
    const BwKnownDump *dumps;   /* [0]: the first game's reference cartridge */
    int         ndumps;
} BwFamily;

extern const BwFamily bw_family;

#endif /* EIDOS_FAMILY_H */
