/*
 * sdk/learnsets.c -- level-up move lists and evolutions a mod left out.
 *
 * The game reads both by the number of the species or form, into memory it
 * does not clear, and takes them for complete: every species and form of
 * its own has them.  A mod can add a form or a species without one.
 *
 *   The level-up list (a/0/1/8, (move, level) pairs up to FFFF FFFF).  With
 *   none, the search for the end mark never ended and the game stood still
 *   at the level's stat box.  A form without a list now has its species'
 *   list, as the game's own forms without data of their own do, and a
 *   species without one learns nothing.  An empty list, only the end mark,
 *   is a list: that form learns nothing.
 *
 *   Four of the list's five readers have room for 26 pairs with the end mark
 *   (0x68 bytes) and none checks.  The port's have room for 64: the level-up
 *   (POKE_TOOL_LearnLevelUpMove, below), the Move Reminder
 *   (stubs/ov/patch_ov010_waza_oshie.c) and the Day Care
 *   (patch_ov021_sodateya.c).  The fifth, a new Pokemon's moves, has the
 *   game's own buffer of 127.  The first 63 moves count, and a list without
 *   an end mark gets one.
 *
 *   The evolutions (a/0/1/9, seven rows of method, argument, species).  A
 *   species without them took what was in memory for its rows.  It now has
 *   none.
 *
 * Each case has one line in the log.  The game's own lists all have their
 * end mark, and the longest is 100 bytes (Black 2).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "learnsets.h"
#include "port.h"
#include "types.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

struct ArcHandle;
struct EvolutionRow;

extern u32 POKE_PERSONAL_GetFormDataId(u32 species, s32 form) GAME_FN;
extern void ARC_TOOL_ReadHandleMember(struct ArcHandle *arc, u32 memberIdx, void *dst) GAME_FN;

#define LEVELUP_ARCHIVE   "a/0/1/8"
#define EVOLUTION_ARCHIVE "a/0/1/9"
#define PAIRS_MAX         (BW_LEVEL_MOVES_MAX + 1u)     /* with the end mark */
#define EVOLUTION_ROWS    7u
#define EVOLUTION_BYTES   (EVOLUTION_ROWS * 6u)
#define IDS               2048u         /* the species limit's ceiling + 1 */

static u8 g_told[IDS];                  /* 1 the list left out, 2 cut, 4 the evolutions left out */

static int tell(u32 id, u8 what)
{
    if (id >= IDS || (g_told[id] & what) != 0) {
        return 0;
    }
    g_told[id] |= what;
    return 1;
}

/* One member's list into `dst` (at most PAIRS_MAX pairs, always with the end
 * mark): 1, or 0 when the archive has no such list. */
static int read_list(BwArcFile *arc, u32 id, u16 *dst)
{
    long size = bw_arc_member_size(arc, id);
    u16 *all;
    u32 pairs, i;

    if (size < 4 || (all = (u16 *)malloc((size_t)size)) == NULL) {
        return 0;
    }
    if (bw_arc_read_member(arc, id, all, (u32)size) != size) {
        free(all);
        return 0;
    }
    pairs = (u32)size / 4u;
    for (i = 0; i < pairs && !(all[i * 2u] == 0xFFFFu && all[i * 2u + 1u] == 0xFFFFu); i++) {
        if (i == PAIRS_MAX - 1u) {
            if (tell(id, 2)) {
                fprintf(stderr, "learnsets: %s/%u has more than %u moves, the rest is left out\n",
                        LEVELUP_ARCHIVE, (unsigned)id, (unsigned)(PAIRS_MAX - 1u));
            }
            break;
        }
        dst[i * 2u] = all[i * 2u];
        dst[i * 2u + 1u] = all[i * 2u + 1u];
    }
    dst[i * 2u] = 0xFFFFu;
    dst[i * 2u + 1u] = 0xFFFFu;
    free(all);
    return 1;
}

/* The game's loader (arm9 poke_personal.c), which all five readers call:
 * the level's moves, a new Pokemon's moves, the move relearner and the day
 * care. */
void POKE_PERSONAL_LoadLevelUpMoves(u32 species, int form, void *dst)
{
    u32 id = POKE_PERSONAL_GetFormDataId != NULL ? POKE_PERSONAL_GetFormDataId(species, form) : species;
    u16 *list = (u16 *)dst;
    BwArcFile arc;
    int have;

    list[0] = 0xFFFFu;
    list[1] = 0xFFFFu;
    if (bw_arc_open(&arc, LEVELUP_ARCHIVE) != 0) {
        return;
    }
    have = read_list(&arc, id, list);
    if (!have && id != species) {
        have = read_list(&arc, species, list);
        if (tell(id, 1)) {
            fprintf(stderr, "learnsets: no list %s/%u for species %u form %d, %s\n", LEVELUP_ARCHIVE,
                    (unsigned)id, (unsigned)species, form, have ? "the species' own is used" : "it learns nothing");
        }
    } else if (!have && tell(id, 1)) {
        fprintf(stderr, "learnsets: no list %s/%u for species %u, it learns nothing\n", LEVELUP_ARCHIVE,
                (unsigned)id, (unsigned)species);
    }
    bw_arc_close(&arc);
}

/*
 * The next move of the list at the Pokemon's level, `tableIndex` where the
 * search goes on (arm9 poke_tool.c): 0 none, the move, or the move and 0x8000
 * when its four places are full.
 */
struct PokemonParam;
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 id, uintptr_t arg) GAME_FN;
extern u16 POKE_TOOL_AddMove(struct PokemonParam *pp, u16 move) GAME_FN;

u16 POKE_TOOL_LearnLevelUpMove(struct PokemonParam *pp, u32 *tableIndex, u32 heapId)
{
    u16 list[PAIRS_MAX * 2u];
    const u32 level = POKE_TOOL_GetPartyValue(pp, 0x9E, 0);
    u16 result = 0;

    (void)heapId;
    POKE_PERSONAL_LoadLevelUpMoves(POKE_TOOL_GetPartyValue(pp, 5, 0), (int)POKE_TOOL_GetPartyValue(pp, 0x6F, 0), list);
    while (*tableIndex < PAIRS_MAX) {
        const u16 *at = &list[*tableIndex * 2u];

        if (at[0] == 0xFFFFu && at[1] == 0xFFFFu) {
            break;
        }
        ++*tableIndex;
        if (at[1] != level) {
            continue;
        }
        result = POKE_TOOL_AddMove(pp, at[0]);
        if (result == 0xFFFFu) {
            return (u16)(at[0] | 0x8000u);
        }
        if (result != 0xFFFEu) {
            return result;
        }
    }
    return result;
}

/* The game's two readers of the evolutions (arm9 shinka_check.c). */
static int has_evolutions(u32 species)
{
    BwArcFile arc;
    int have = 0;

    if (bw_arc_open(&arc, EVOLUTION_ARCHIVE) == 0) {
        have = bw_arc_member_size(&arc, species) >= (long)EVOLUTION_BYTES;
        bw_arc_close(&arc);
    }
    if (!have && tell(species, 4)) {
        fprintf(stderr, "learnsets: no evolutions %s/%u, species %u does not evolve\n", EVOLUTION_ARCHIVE,
                (unsigned)species, (unsigned)species);
    }
    return have;
}

void SHINKA_CHECK_LoadData(u32 species, struct EvolutionRow *rows)
{
    u8 data[64];
    BwArcFile arc;

    memset(rows, 0, EVOLUTION_BYTES);
    if (!has_evolutions(species) || bw_arc_open(&arc, EVOLUTION_ARCHIVE) != 0) {
        return;
    }
    if (bw_arc_read_member(&arc, species, data, sizeof data) >= (long)EVOLUTION_BYTES) {
        memcpy(rows, data, EVOLUTION_BYTES);
    }
    bw_arc_close(&arc);
}

u32 SHINKA_CHECK_GetRowParam(struct ArcHandle *arc, u32 species, u32 rowIndex, u32 field)
{
    u16 data[32];

    memset(data, 0, sizeof data);
    if (rowIndex >= EVOLUTION_ROWS || field > 2u || ARC_TOOL_ReadHandleMember == NULL || !has_evolutions(species)) {
        return 0;
    }
    ARC_TOOL_ReadHandleMember(arc, species, data);
    return data[rowIndex * 3u + field];
}
