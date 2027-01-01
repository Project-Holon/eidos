/*
 * patches: src/game/ov168/btlv_gauge.c BTLV_GAUGE_SetStatusIcon
 *
 * The status condition a battle gauge shows, known to the one-screen
 * interface, as stubs/ov/patch_ov094_btlv_gauge.c has it for Black.  This
 * game's gauge has a mode of its own for Pokestar Studios, where it keeps the
 * icon's animation in the slot and shows none: the interface is told of no
 * condition there.
 *
 * symbols:
 *   CLACT_SetActorDrawEnable  0x0204C124  thumb  arm9
 *   CLACT_SetActorAnimSeq  0x0204C488  thumb  arm9
 *   sGaugeStatusAnimTable  0x021F3DD4  data
 */

typedef unsigned int u32;

struct ClactActor;

typedef struct BtlvGaugeStatusAnimTable {
    u32 anim[7];
} BtlvGaugeStatusAnimTable;

/* BtlvGaugeWork, BtlvGaugeSlot (ov168/btlv_gauge_types.h) */
enum { SLOTS = 0x40, SLOT_SIZE = 0x84, SLOT_STATUS_ACTOR = 0x14, SLOT_STATUS = 0x7C, WORK_FLAGS = 0x460 };

extern BtlvGaugeStatusAnimTable sGaugeStatusAnimTable;
extern void bw_ui_gauge_status(int slot, int status);
void CLACT_SetActorDrawEnable(struct ClactActor *actor, u32 value);
void CLACT_SetActorAnimSeq(struct ClactActor *actor, unsigned short value);

void BTLV_GAUGE_SetStatusIcon(void *work, int status, int slotIdx)
{
    BtlvGaugeStatusAnimTable statusAnim = sGaugeStatusAnimTable;
    char *slot = (char *)work + SLOTS + slotIdx * SLOT_SIZE;
    struct ClactActor *actor = *(struct ClactActor **)(slot + SLOT_STATUS_ACTOR);

    if (((*(u32 *)((char *)work + WORK_FLAGS) >> 24) & 3u) == 2u) {     /* studioMode 2: a film plays */
        *(int *)(slot + SLOT_STATUS) = (int)statusAnim.anim[status];
        return;
    }
    bw_ui_gauge_status(slotIdx, status);
    if (actor == 0) {
        return;
    }
    if (status == 0) {
        CLACT_SetActorDrawEnable(actor, 0);
        CLACT_SetActorAnimSeq(actor, 0);
    } else {
        CLACT_SetActorDrawEnable(actor, 1);
        CLACT_SetActorAnimSeq(actor, (unsigned short)statusAnim.anim[status]);
    }
}
