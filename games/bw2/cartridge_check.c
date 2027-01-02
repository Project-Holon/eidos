/*
 * games/bw2/cartridge_check.c -- the answer of a genuine cartridge.
 *
 * Black 2 asks its protection library whether the cartridge is genuine at
 * the start of the game (arm9/gamesystem.c), after a battle
 * (ov012/event_battle.c), at a map change (ov035/event_mapchange.c) and when
 * the party screen closes (ov165/pokelist.c).  Four of the library's
 * functions are in overlay 337, one in overlay 165.  Each looks at the
 * cartridge, the console and its own code, and then calls one of two
 * functions of the game: the one for a genuine cartridge or the one for a
 * changed copy.  The port has no cartridge to look at (the player's own game
 * was read from the ROM file before), so the five answer here as a genuine
 * cartridge does, as stubs/ov/ov230_sealed_calls.c does for Black.  The
 * game's code that asks and that reads the answer is unchanged.
 *
 * Before a call the game folds the function's first 37 words into one and
 * goes on only when that is 0x9F75A8D6, the value of every entry of the
 * library.  So the functions here begin with 37 words that fold to the same
 * value: two jumps over them, and words that are never run
 * (cartridge_check.h).  Overlay 165's function is in ov/ov165_sealed_init.c,
 * where that overlay's own code finds it, and it asks here.
 *
 * EIDOS_BW2_CARTRIDGE_CHECK=changed gives the other answer, for the test
 * that shows the game's reaction.  docs/bw2.md, "The cartridge check".
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "addrs.h"
#include "cartridge_check.h"

typedef unsigned int u32;
typedef void *(*Answer)(void *arg0, void *arg1);

/* The library's own words in overlay 337: which of the two functions is the
 * one for a genuine cartridge, and the two. */
#define PASS_INDEX (*(volatile u32 *)DS_CHECK_INDEX)
#define ANSWERS ((Answer *)DS_CHECK_ANSWERS)

/* 1: genuine.  Said once in the log. */
static int genuine(void)
{
    static int answer = -1;

    if (answer < 0) {
        const char *v = getenv("EIDOS_BW2_CARTRIDGE_CHECK");

        answer = v == NULL || strcmp(v, "changed") != 0;
        fprintf(stderr, "eidos_bw2: the game's cartridge check is answered here: %s\n",
                answer ? "genuine" : "changed (test)");
    }
    return answer;
}

void *bw2_check_overlay337(void *arg0, void *arg1);
void *bw2_check_overlay165(Answer done, void *arg0, void *arg1);

__attribute__((used)) void *bw2_check_overlay337(void *arg0, void *arg1)
{
    return ANSWERS[genuine() ? (PASS_INDEX & 1u) : (PASS_INDEX & 1u) ^ 1u](arg0, arg1);
}

extern void *DSPROT_CallCrash(void *arg0, void *arg1);

__attribute__((used)) void *bw2_check_overlay165(Answer done, void *arg0, void *arg1)
{
    if (!genuine()) {
        return DSPROT_CallCrash(NULL, NULL);
    }
    return done != NULL ? done(arg0, arg1) : NULL;
}

#ifdef BW_CODE_WORDS
/* The 37 words the game adds up where a function's own cannot be read: the
 * last one is turned right by one bit, and is the whole sum. */
const unsigned int *bw2_code_words(void);

const unsigned int *bw2_code_words(void)
{
    static const unsigned int words[37] = { [36] = 0x3EEB51ADu };

    return words;
}
#endif

void *SEALED_CHECK_RunFirst(void *arg0, void *arg1);
void *SEALED_CHECK_RunSecond(void *arg0, void *arg1);
void *SEALED_CHECK_RunThird(void *arg0, void *arg1);
void *SEALED_CHECK_RunFourth(void *arg0, void *arg1);

FOLDED_ENTRY void *SEALED_CHECK_RunFirst(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337, arg0, arg1);
}

FOLDED_ENTRY void *SEALED_CHECK_RunSecond(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337, arg0, arg1);
}

FOLDED_ENTRY void *SEALED_CHECK_RunThird(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337, arg0, arg1);
}

FOLDED_ENTRY void *SEALED_CHECK_RunFourth(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337, arg0, arg1);
}
