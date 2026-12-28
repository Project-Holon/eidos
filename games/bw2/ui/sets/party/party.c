/*
 * games/bw2/ui/sets/party/party.c -- what this game's party list (ov165
 * "POKELIST") has of its own: a held item swapped with another Pokemon's and
 * the DNA Splicers, both of which choose a second Pokemon.
 */

#include "ui.h"
#include "party/party.h"
#include "../../own_text.h"

/* PokelistWork.phase */
#define PHASE_SWAP       3
#define PHASE_SWAP_ITEMS 0x16
#define PHASE_FUSION     0x17

int party_second_pick(int phase)
{
    return phase == PHASE_SWAP || phase == PHASE_SWAP_ITEMS || phase == PHASE_FUSION;
}

void party_second_prompt(int phase, char *out, int cap)
{
    if (phase == PHASE_FUSION) {
        (void)msg_text(OWN_BANK(178), 18, out, cap, 0);         /* Fuse with which Pokemon? */
    } else {
        (void)msg_text(BANK_PARTY, 11, out, cap, 0);
    }
}

/* 21: the Day Care's; 27: the same list for the egg another place asks for */
int party_wants_egg(int mode)
{
    return mode == 21 || mode == 27;
}
