/*
 * patches: src/game/ov091/pokelist.c POKELIST_GetFieldMoveMenuIndex
 *
 * What the party list leaves with for a move slot's field move, or for the
 * one a mod lets the Pokemon use and that was chosen (sdk/party_moves.h).
 * The rest is the game's function.
 *
 * symbols:
 *   POKE_TOOL_GetPartyValue  0x02017E1C  thumb
 */

typedef unsigned int u32;
typedef __UINTPTR_TYPE__ PokeToolArg;   /* (arm9 poke_tool_shared_types.h: an address-sized value off the DS) */

struct PokemonParam;

extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, PokeToolArg arg);

/* sdk/party_moves.c */
extern int bw_party_moves_index(void);

int POKELIST_GetFieldMoveMenuIndex(void *mon, int moveSlot)
{
    const int chosen = bw_party_moves_index();

    if (chosen != 0) {
        return chosen;
    }
    switch (POKE_TOOL_GetPartyValue((struct PokemonParam *)mon, (u32)moveSlot + 0x36, 0)) {
    case 0xf:
        return 0xb;
    case 0x13:
        return 0xf;
    case 0x39:
        return 0xc;
    case 0x46:
        return 0xe;
    case 0x7f:
        return 0xd;
    case 0x94:
        return 0x10;
    case 0x64:
        return 0x11;
    case 0x5b:
        return 0x12;
    case 0xe6:
        return 0x13;
    case 0x1c0:
        return 0x14;
    case 0x123:
        return 0x15;
    case 0xd0:
        return 0x16;
    case 0x87:
        return 0x17;
    }
    return 0;
}
