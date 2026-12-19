/*
 * sdk/stat_repair.c -- the party's stats worked out again when a save loads.
 *
 * WHY.  From 0.1.0 to 0.2.9 the start-up did not load the nature table
 * (sdk/game_globals.c, #88), so every stat the game worked out came out as
 * with a neutral nature, and a party record stores its stats.  A save made
 * by those versions holds a party whose Attack, Defense, Speed, Sp. Atk and
 * Sp. Def lack the nature.  The game would put each right at that Pokemon's
 * next battle (BTL_POKEPARAM_WriteBackToParam ends with
 * POKE_TOOL_RecalcParam) or level, and the summary and the first battle
 * would show the old numbers until then.
 *
 * WHAT.  When a save loads, each Pokemon of the party goes through
 * POKE_TOOL_RecalcParam, the function the game itself calls after a battle,
 * at a level-up, for a vitamin and when a Pokemon leaves a Box.  For a
 * record whose stats are already right the function writes back what it
 * read: the level from the Exp., the stats from the species, the individual
 * and effort values, the level and the nature, and the HP kept (a nature
 * does not change the maximum HP, so the difference the function adds to
 * the HP is 0, and a fainted Pokemon stays fainted).  A Box record stores no
 * stats: the game works them out when the Pokemon leaves the Box.  A Bad
 * Egg is not touched (see the loop).
 *
 * NOT A CHANGE OF THE GAME.  On the DS a party record's stats are the
 * function's result at every point a save can be made, because every path
 * that changes one of its inputs calls it (the callers of
 * POKE_TOOL_RecalcParam and POKE_TOOL_CalcParam in src/game).  So this
 * changes only records that the fault above left wrong.
 */
#include <stdio.h>

#include "stat_repair.h"
#include "egg_repair.h"

struct GameData;
struct Party;
struct PokemonParam;

#define GAME_WEAK __attribute__((weak))

extern void *GAME_DATA_GetMyParty(const struct GameData *gd) GAME_WEAK;
extern u32 POKEPARTY_GetCount(const struct Party *party) GAME_WEAK;
extern struct PokemonParam *POKEPARTY_GetMember(struct Party *party, u32 pos) GAME_WEAK;
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, u32 arg) GAME_WEAK;
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp) GAME_WEAK;

/* the record's fields (src/game/arm9/poke_tool_param.h) */
#define PARAM_CHECKSUM_FAILED 0x03u
#define PARAM_SPECIES   0x05u
#define PARAM_NATURE    0x70u
#define PARAM_LEVEL     0x9Eu
#define PARAM_HP        0xA0u
#define PARAM_STATS     0xA1u   /* max HP, Attack, Defense, Speed, Sp. Atk, Sp. Def */
#define N_STATS         6u

int bw_stat_repair_save_loaded(void *game_data)
{
    struct GameData *gd = (struct GameData *)game_data;
    struct Party *party;
    u32 n, i, k;
    int changed = 0;

    if (gd == NULL || GAME_DATA_GetMyParty == NULL || POKEPARTY_GetCount == NULL || POKEPARTY_GetMember == NULL
        || POKE_TOOL_GetPartyValue == NULL || POKE_TOOL_RecalcParam == NULL) {
        return 0;
    }
    party = (struct Party *)GAME_DATA_GetMyParty(gd);
    n = party != NULL ? POKEPARTY_GetCount(party) : 0u;
    for (i = 0; i < n && i < 6u; i++) {
        struct PokemonParam *pp = POKEPARTY_GetMember(party, i);
        u32 was[N_STATS + 2u], now[N_STATS + 2u];
        int differs = 0;

        if (pp == NULL) {
            continue;
        }
        /* A Bad Egg stays as it is, byte for byte.  POKE_TOOL_RecalcParam ends with
         * POKE_TOOL_EncodePartyParam, which takes a new checksum from whatever the record unmasks to and
         * masks it again with that: a record whose checksum does not hold would be changed for good, and
         * the egg of the binding move fault (sdk/egg_repair.c: its checksum holds, its species is 0) would
         * get the stats of the Egg's own species data in place of the HP the repair reads.  That egg is
         * told first, by its bytes alone; the others by the game's own flag, which any read of the record
         * sets (POKE_TOOL_DecodeBoxBlock). */
        if (bw_zero_egg_read((const u8 *)pp, NULL) || POKE_TOOL_GetPartyValue(pp, PARAM_CHECKSUM_FAILED, 0) != 0u) {
            fprintf(stderr, "eidos: party slot %u: a Bad Egg, its stats are left as they are\n", (unsigned)(i + 1u));
            continue;
        }
        if (POKE_TOOL_GetPartyValue(pp, PARAM_SPECIES, 0) == 0u) {
            continue;       /* (an empty record) */
        }
        for (k = 0; k < N_STATS; k++) {
            was[k] = POKE_TOOL_GetPartyValue(pp, PARAM_STATS + k, 0);
        }
        was[N_STATS] = POKE_TOOL_GetPartyValue(pp, PARAM_HP, 0);
        was[N_STATS + 1u] = POKE_TOOL_GetPartyValue(pp, PARAM_LEVEL, 0);
        POKE_TOOL_RecalcParam(pp);
        for (k = 0; k < N_STATS; k++) {
            now[k] = POKE_TOOL_GetPartyValue(pp, PARAM_STATS + k, 0);
        }
        now[N_STATS] = POKE_TOOL_GetPartyValue(pp, PARAM_HP, 0);
        now[N_STATS + 1u] = POKE_TOOL_GetPartyValue(pp, PARAM_LEVEL, 0);
        for (k = 0; k < N_STATS + 2u; k++) {
            differs |= was[k] != now[k];
        }
        if (differs) {
            changed++;
            fprintf(stderr, "eidos: party slot %u (species %u, nature %u): stats worked out again: level %u to %u, "
                    "HP %u/%u to %u/%u, Attack %u to %u, Defense %u to %u, Speed %u to %u, Sp. Atk %u to %u, "
                    "Sp. Def %u to %u\n",
                    (unsigned)(i + 1u), (unsigned)POKE_TOOL_GetPartyValue(pp, PARAM_SPECIES, 0),
                    (unsigned)POKE_TOOL_GetPartyValue(pp, PARAM_NATURE, 0), (unsigned)was[7], (unsigned)now[7],
                    (unsigned)was[6], (unsigned)was[0], (unsigned)now[6], (unsigned)now[0], (unsigned)was[1],
                    (unsigned)now[1], (unsigned)was[2], (unsigned)now[2], (unsigned)was[3], (unsigned)now[3],
                    (unsigned)was[4], (unsigned)now[4], (unsigned)was[5], (unsigned)now[5]);
        }
    }
    return changed;
}
