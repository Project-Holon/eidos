/*
 * patches: src/game/ov095/hand_side.c HAND_SIDE_InitTable
 *
 * The game's table of the effects on the two sides, emptied as a battle
 * begins.  eidos hears where it is: a mod's code can swap the sides with
 * the turns that are left (`do battle sides_swap`, sdk/battle_more.c).
 *
 * symbols:
 *   gHandSideEffectSlots 0x0689E7E0 data a4
 *   MI_CpuFill8          0x02082BCC arm
 */

typedef unsigned char u8;
typedef unsigned int u32;

struct BtlEventFactor;

/* ov095/hand_field_types.h */
typedef struct { struct BtlEventFactor *factor; u32 cont, turnsElapsed, layers; } BtlSideEffectSlot;
typedef struct { BtlSideEffectSlot effects[14]; } BtlSideEffectRow;

extern BtlSideEffectRow gHandSideEffectSlots[2];
extern void MI_CpuFill8(void *dest, u8 value, u32 size);
extern void bw_bm_sides(void *table);   /* sdk/battle_more.c */

void HAND_SIDE_InitTable(void)
{
    MI_CpuFill8(gHandSideEffectSlots, 0, sizeof(gHandSideEffectSlots));
    bw_bm_sides(gHandSideEffectSlots);
}
