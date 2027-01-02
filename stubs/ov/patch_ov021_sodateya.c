/*
 * patches: src/game/ov021/sodateya.c SODATEYA_GrantExp SODATEYA_AddLevelUpMoves SODATEYA_AddSharedMoves
 *
 * The Day Care's three walks of a level-up list, with room for a longer one
 * than the game's 26 entries (sdk/learnsets.h): the moves of the levels a
 * Pokemon gained there, those an Egg begins with, and those both parents know.
 *
 * symbols:
 *   POKE_PERSONAL_LoadLevelUpMoves  0x0201ADD0  thumb
 *   POKE_TOOL_GetExpForLevel  0x02018584  thumb
 *   POKE_TOOL_GetPartyValue  0x02017E1C  thumb
 *   POKE_TOOL_RecalcParam  0x020185C4  thumb
 *   POKE_TOOL_SetPartyValue  0x02017E40  thumb
 *   SODATEYA_AddExpSaturated  0x021C3510  thumb  ov021
 *   SODATEYA_AddMove  0x021C42F4  thumb  ov021
 *   SODATEYA_LearnMove  0x021C360C  thumb  ov021
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define PAIRS 64                /* BW_LEVEL_MOVES_MAX + the end (sdk/learnsets.h) */

struct PokemonParam;
typedef struct { u16 move, level; } LevelMove;
typedef struct DayCareEgg { u32 species, form, level; } DayCareEgg;     /* (its start) */

void POKE_PERSONAL_LoadLevelUpMoves(u32 species, int form, void *dst);
u32 POKE_TOOL_GetExpForLevel(u32 species, u32 form, u32 level);
u32 POKE_TOOL_GetPartyValue(void *mon, u32 id, __UINTPTR_TYPE__ arg);
void POKE_TOOL_SetPartyValue(void *mon, u32 id, __UINTPTR_TYPE__ value);
void POKE_TOOL_RecalcParam(void *mon);
u32 SODATEYA_AddExpSaturated(u32 exp, u32 gain);
void SODATEYA_AddMove(DayCareEgg *egg, u32 move);
void SODATEYA_LearnMove(void *mon, u32 move);

static LevelMove list[PAIRS];

static int is_end(u32 i)
{
    return i >= PAIRS || (list[i].move == 0xFFFF && list[i].level == 0xFFFF);
}

static int knows(void *mon, u32 move)
{
    u32 k;

    for (k = 0; k < 4u; k++) {
        if (POKE_TOOL_GetPartyValue(mon, 0x36u + k, 0) == move) {
            return 1;
        }
    }
    return 0;
}

void SODATEYA_GrantExp(void *mon, u32 gain)
{
    const u32 species = POKE_TOOL_GetPartyValue(mon, 5, 0), form = POKE_TOOL_GetPartyValue(mon, 0x6F, 0);
    const u32 most = POKE_TOOL_GetExpForLevel(species, form, 100), before = POKE_TOOL_GetPartyValue(mon, 0x9E, 0);
    u32 exp = SODATEYA_AddExpSaturated(POKE_TOOL_GetPartyValue(mon, 8, 0), gain), now, i;

    POKE_TOOL_SetPartyValue(mon, 8, exp > most ? most : exp);
    POKE_TOOL_RecalcParam(mon);
    now = POKE_TOOL_GetPartyValue(mon, 0x9E, 0);
    POKE_PERSONAL_LoadLevelUpMoves(species, (int)form, list);
    for (i = 0; !is_end(i) && list[i].level <= now; i++) {
        if (list[i].level > before) {
            SODATEYA_LearnMove(mon, list[i].move);
        }
    }
}

void SODATEYA_AddLevelUpMoves(DayCareEgg *egg)
{
    u32 i;

    POKE_PERSONAL_LoadLevelUpMoves(egg->species, (int)egg->form, list);
    for (i = 0; !is_end(i) && list[i].level <= egg->level; i++) {
        SODATEYA_AddMove(egg, list[i].move);
    }
}

void SODATEYA_AddSharedMoves(struct PokemonParam **parents, DayCareEgg *egg)
{
    u32 i;

    POKE_PERSONAL_LoadLevelUpMoves(egg->species, (int)egg->form, list);
    for (i = 0; !is_end(i); i++) {
        if (knows(parents[0], list[i].move) && knows(parents[1], list[i].move)) {
            SODATEYA_AddMove(egg, list[i].move);
        }
    }
}
