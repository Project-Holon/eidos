/*
 * games/bw2/difficulty.c -- the stats of a trainer's Pokemon in Easy and Challenge Mode.
 *
 * BTL_SETUP_AdjustPkmLvForChallengeKeys (arm9/btl_setup.c) changes the level of the opponents' Pokemon by the zone's
 * number and nothing else: their stats and their experience stay those of the level in Normal Mode.  So a Pokemon shown
 * at level 60 fights with the stats of level 56, and in Easy Mode the other way round.  This is a mistake of the
 * original games.  Here the experience follows the level and the stats are counted again, as they are for every other
 * Pokemon.  The function serves the field's trainer battles (ov012/event_battle.c) and those of the Black Tower and the
 * White Treehollow (ov012/fld_btl_inst_tool.c).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "types.h"

#define PARAM_SPECIES 0x05u         /* arm9/poke_tool_param.h */
#define PARAM_EXP     0x08u
#define PARAM_FORM    0x6Fu
#define PARAM_LEVEL   0x9Eu
#define PARAM_MAX_HP  0xA1u
#define PARAM_ATTACK  0xA2u

#define SETUP_PARTY      0x24u      /* arm9/btl_setup_types.h */
#define SETUP_LEVEL_DIFF 0x13Cu
#define TOP_LEVEL        100u       /* the experience table's last */

struct Party;
struct PokemonParam;

extern int POKEPARTY_GetCount(const struct Party *party);
extern struct PokemonParam *POKEPARTY_GetMember(struct Party *party, u32 pos);
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 param, uintptr_t arg);
extern void POKE_TOOL_SetPartyValue(struct PokemonParam *pp, u32 param, uintptr_t value);
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level);
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp);

void __real_BTL_SETUP_AdjustPkmLvForChallengeKeys(void *setup, void *gameData, u16 zoneId);
void __wrap_BTL_SETUP_AdjustPkmLvForChallengeKeys(void *setup, void *gameData, u16 zoneId);

/* The level the game has just given it becomes the level of its experience, and its stats are those of that level. */
static void follow_level(struct PokemonParam *pp, int logs)
{
    const u32 species = POKE_TOOL_GetPartyValue(pp, PARAM_SPECIES, 0), form = POKE_TOOL_GetPartyValue(pp, PARAM_FORM, 0);
    const u32 hp = POKE_TOOL_GetPartyValue(pp, PARAM_MAX_HP, 0), attack = POKE_TOOL_GetPartyValue(pp, PARAM_ATTACK, 0);
    u32 level = POKE_TOOL_GetPartyValue(pp, PARAM_LEVEL, 0);

    if (level > TOP_LEVEL) {
        level = TOP_LEVEL;
    }
    POKE_TOOL_SetPartyValue(pp, PARAM_EXP, POKE_TOOL_GetExpForLevel((u16)species, (u16)form, (u16)level));
    POKE_TOOL_RecalcParam(pp);
    if (logs) {
        printf("difficulty: species %u, level %u: HP %u to %u, Attack %u to %u\n", (unsigned)species,
               (unsigned)POKE_TOOL_GetPartyValue(pp, PARAM_LEVEL, 0), (unsigned)hp, (unsigned)POKE_TOOL_GetPartyValue(pp, PARAM_MAX_HP, 0),
               (unsigned)attack, (unsigned)POKE_TOOL_GetPartyValue(pp, PARAM_ATTACK, 0));
    }
}

void __wrap_BTL_SETUP_AdjustPkmLvForChallengeKeys(void *setup, void *gameData, u16 zoneId)
{
    const int logs = getenv("EIDOS_DIFFICULTY_LOG") != NULL;
    int client, i;

    __real_BTL_SETUP_AdjustPkmLvForChallengeKeys(setup, gameData, zoneId);
    if (((const signed char *)setup)[SETUP_LEVEL_DIFF] == 0) {
        return;
    }
    for (client = 1; client < 4; client += 2) {     /* sDifficultyParties: the opponents */
        struct Party *const party = ((struct Party **)((u8 *)setup + SETUP_PARTY))[client];

        for (i = 0; party != NULL && i < POKEPARTY_GetCount(party); i++) {
            follow_level(POKEPARTY_GetMember(party, (u32)i), logs);
        }
    }
}
