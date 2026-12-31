/*
 * sdk/party_moves.c -- a mod's field moves in the party list's menu
 * (party_moves.h).
 */
#include "party_moves.h"

#include "mod_api.h"

#define MON_SPECIES 0x05
#define MON_MOVE1   0x36
#define MON_EGG     0x4C
#define FIRST_SLOT  16              /* the menu's id of the first move slot */

extern u32 POKE_TOOL_GetPartyValue(void *pp, u32 paramId, u32 arg) __attribute__((weak));
extern int bw_mod_state_party_slot(const void *mon) __attribute__((weak));
extern int bw_mod_move_known_ask(int slot, int species, int move, int site, int known);

/* The moves and what the list leaves with for each (POKELIST_GetFieldMoveMenuIndex), in the order of the answers. */
static const u16 k_move[BW_PARTY_MOVES] = {
    15, 57, 127, 70, 19,            /* Cut, Surf, Waterfall, Strength, Fly */
    148, 100, 91, 230, 448, 291,    /* Flash, Teleport, Dig, Sweet Scent, Chatter, Dive */
    208, 135,                       /* Milk Drink, Soft-Boiled */
};
#define FIRST_ANSWER 0x0B

static int g_chosen;                /* 1 + the move that was chosen last */

int bw_party_moves(void *mon, u16 *ids, int cap)
{
    int slot, species, i, j, n = 0;

    g_chosen = 0;
    if (mon == NULL || cap <= 0 || POKE_TOOL_GetPartyValue == NULL || bw_mod_state_party_slot == NULL
        || POKE_TOOL_GetPartyValue(mon, MON_EGG, 0) != 0 || (slot = bw_mod_state_party_slot(mon)) < 0) {
        return 0;
    }
    species = (int)POKE_TOOL_GetPartyValue(mon, MON_SPECIES, 0);
    for (i = 0; i < BW_PARTY_MOVES && n < cap; i++) {
        for (j = 0; j < 4 && POKE_TOOL_GetPartyValue(mon, MON_MOVE1 + (u32)j, 0) != k_move[i]; j++) {
        }
        if (j == 4 && bw_mod_move_known_ask(slot, species, k_move[i], BW_MOVE_SITE_PARTY_MENU, 0)) {
            ids[n++] = (u16)(BW_PARTY_MOVE_ID0 + i);
        }
    }
    return n;
}

int bw_party_moves_move(int id)
{
    return id >= BW_PARTY_MOVE_ID0 && id < BW_PARTY_MOVE_ID0 + BW_PARTY_MOVES ? k_move[id - BW_PARTY_MOVE_ID0] : 0;
}

int bw_party_moves_chosen(int id)
{
    g_chosen = bw_party_moves_move(id) != 0 ? 1 + id - BW_PARTY_MOVE_ID0 : 0;
    return g_chosen != 0 ? FIRST_SLOT : id;
}

int bw_party_moves_index(void)
{
    return g_chosen != 0 ? FIRST_ANSWER + g_chosen - 1 : 0;
}
