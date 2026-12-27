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
 * value: two jumps over them, and words that are never run.
 *
 * EIDOS_BW2_CARTRIDGE_CHECK=changed gives the other answer, for the test
 * that shows the game's reaction.  docs/bw2.md, "The cartridge check".
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int u32;
typedef void *(*Answer)(void *arg0, void *arg1);

/* The library's own words in overlay 337: which of the two functions is the
 * one for a genuine cartridge, and the two. */
#define PASS_INDEX (*(volatile u32 *)0x02182440u)
#define ANSWERS ((Answer *)0x02182444u)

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

#if defined(__i386__) && defined(__GNUC__)
/*
 * The 37 words.  Word n is turned right by 37 - n bits and all are folded
 * with exclusive or.
 *   word 0      jmp +126, to word 32
 *   word 1      cancels word 0 (word 0 turned right by one bit)
 *   word 32     jmp +18, behind word 36
 *   word 36     the rest of the sum
 */
#define FOLDED_WORDS(target)                             \
    __asm__(".long 0x00007EEB, 0x80003F75\n\t"           \
            ".fill 30, 4, 0\n\t"                         \
            ".long 0x000012EB, 0, 0, 0\n\t"              \
            ".long 0x8EEB5083\n\t"                       \
            "jmp _" #target)
#define ENTRY __attribute__((naked, aligned(16)))

void *SEALED_CHECK_RunFirst(void *arg0, void *arg1);
void *SEALED_CHECK_RunSecond(void *arg0, void *arg1);
void *SEALED_CHECK_RunThird(void *arg0, void *arg1);
void *SEALED_CHECK_RunFourth(void *arg0, void *arg1);
void *DSPROT_CallRunChecks(Answer done, void *arg0, void *arg1);

ENTRY void *SEALED_CHECK_RunFirst(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337);
}

ENTRY void *SEALED_CHECK_RunSecond(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337);
}

ENTRY void *SEALED_CHECK_RunThird(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337);
}

ENTRY void *SEALED_CHECK_RunFourth(void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay337);
}

ENTRY void *DSPROT_CallRunChecks(Answer done, void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay165);
}
#else
#error "the entry words of this processor are not written yet"
#endif
