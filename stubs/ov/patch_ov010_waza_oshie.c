/*
 * patches: src/game/ov010/waza_oshie.c WAZA_OSHIE_CreateMoveList
 *
 * The moves the Move Reminder offers: those of the Pokemon's level-up list up
 * to its level that it does not know, each once.  The game's buffers hold 26
 * entries; the newer games' lists are longer, so these hold what
 * POKE_PERSONAL_LoadLevelUpMoves gives at most (sdk/learnsets.h).
 *
 * symbols:
 *   GFL_HEAP_Alloc  0x02030734  arm
 *   GFL_HEAP_Free  0x020307B0  arm
 *   POKE_PERSONAL_LoadLevelUpMoves  0x0201ADD0  thumb
 *   POKE_TOOL_GetPartyValue  0x02017E1C  thumb
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define PAIRS 64                /* BW_LEVEL_MOVES_MAX + the end (sdk/learnsets.h) */

typedef struct { u16 move, level; } LevelMove;

void *GFL_HEAP_Alloc(u16 heapId, u32 size, int clear, const char *file, u16 line);
void GFL_HEAP_Free(void *p);
void POKE_PERSONAL_LoadLevelUpMoves(u32 species, int form, void *dst);
u32 POKE_TOOL_GetPartyValue(void *mon, u32 id, __UINTPTR_TYPE__ arg);

u16 *WAZA_OSHIE_CreateMoveList(void *mon, u32 heap)
{
    static LevelMove list[PAIRS];
    const u32 level = POKE_TOOL_GetPartyValue(mon, 0x9E, 0);
    u16 *out = (u16 *)GFL_HEAP_Alloc((u16)heap, PAIRS * 2u, 0, "waza_oshie.c", 0x56);
    u32 i, k, n = 0;

    POKE_PERSONAL_LoadLevelUpMoves(POKE_TOOL_GetPartyValue(mon, 5, 0), (int)POKE_TOOL_GetPartyValue(mon, 0x6F, 0), list);
    for (i = 0; i < PAIRS && !(list[i].move == 0xFFFF && list[i].level == 0xFFFF); i++) {
        int has = list[i].level > level;

        for (k = 0; k < 4u && !has; k++) {
            has = POKE_TOOL_GetPartyValue(mon, 0x36u + k, 0) == list[i].move;
        }
        for (k = 0; k < n && !has; k++) {
            has = out[k] == list[i].move;
        }
        if (!has && n < PAIRS - 1u) {
            out[n++] = list[i].move;
        }
    }
    out[n] = 0xFFFF;
    return out;
}
