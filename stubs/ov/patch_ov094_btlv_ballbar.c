/*
 * patches: src/game/ov094/btlv_effect.c BTLV_EFFECT_CreatePartyBallBar BTLV_EFFECT_DeletePartyBallBar
 *
 * The party ball bars (each side's six balls: a Pokemon's state, or an
 * empty slot) known to the one-screen interface (engine/ui/recipe_battle.c
 * draws its own, #24).  The game draws them as OBJs on its top screen,
 * which the one-screen layout does not show, so a trainer's team size never
 * showed before a battle.
 *
 * Both do what the game's do and also tell the port: the side and its six
 * ball kinds when a bar opens (bw_ui_ballbar), the side when it closes
 * (bw_ui_ballbar_end).
 *
 * A bar deleted while its balls still slide in (#76).  The single trainer
 * intro (ov093 BTLV_SCU_ProcEntrySingleTrainer) deletes the trainer's bar
 * when "You are challenged by ..." ends, without waiting for the bar's task
 * (it waits for the player's own bar, BTLV_EFFECT_IsPartyBallBarActive(0),
 * not for this one).  A message ended within the slide (about 47 frames:
 * fast text and A) leaves the task running on the freed bar: the next frame
 * it reads its balls from freed memory and sets an animation through a
 * pointer the heap wrote there.  On the DS that read lands somewhere
 * harmless; on the PC it stops the game.  The game's own way to end an
 * effect task, BTLV_EFFECT_DeleteTask, now ends it first: the task whose
 * work holds this bar (its callback marks the bar idle, as when the slide
 * ends).
 *
 * symbols:
 *   gBtlvEff     0x0220AF20  data   a4
 *   BTLV_B_GAUGE_CreatePartyBallBar  0x02208DAC  thumb  ov094
 *   BTLV_B_GAUGE_DeletePartyBallBar 0x02209068 thumb ov094
 *   BTLV_EFFECT_DeleteTask 0x021F89BC thumb ov094
 *   TCBL_GetOwnedWork 0x02030EE8 arm
 */

typedef unsigned int u32;

typedef struct BtlvPartyBallBarParam {
    int side;
    int ballKind[6];
} BtlvPartyBallBarParam;

extern void bw_ui_ballbar(int side, const int *kinds);
extern void bw_ui_ballbar_end(int side);

extern char *gBtlvEff;
void *BTLV_B_GAUGE_CreatePartyBallBar(const BtlvPartyBallBarParam *param, u32 heapId);
void BTLV_B_GAUGE_DeletePartyBallBar(void *bar);
void BTLV_EFFECT_DeleteTask(void *task);
void *TCBL_GetOwnedWork(void *task);

/* BtlvEff (ov094/btlv_effect_shared_types.h): the effect tasks at 0x008
 * (taskHandle[32]) and 0x088 (taskCallback[32]), partyBallBar[2] at 0x1A8,
 * heap at 0x1F0. */
void BTLV_EFFECT_CreatePartyBallBar(const BtlvPartyBallBarParam *param)
{
    void *r = BTLV_B_GAUGE_CreatePartyBallBar(param, *(unsigned short *)(gBtlvEff + 0x1F0));

    ((void **)(gBtlvEff + 0x1A8))[param->side] = r;
    bw_ui_ballbar(param->side, param->ballKind);
}

/* BtlvPartyBallBar (ov094/btlv_b_gauge_types.h): active at 0xD8; its task's
 * work (BtlvPartyBallTaskArg) holds the bar at 0x0. */
void BTLV_EFFECT_DeletePartyBallBar(u32 i)
{
    char *bar = ((char **)(gBtlvEff + 0x1A8))[i];
    void **handle = (void **)(gBtlvEff + 0x008);
    char **work;
    int k;

    bw_ui_ballbar_end((int)i);
    if (*(int *)(bar + 0xD8) != 0) {
        for (k = 0; k < 32; k++) {
            if (handle[k] != 0 && (work = TCBL_GetOwnedWork(handle[k])) != 0 && *work == bar) {
                BTLV_EFFECT_DeleteTask(handle[k]);
                break;
            }
        }
    }
    BTLV_B_GAUGE_DeletePartyBallBar(bar);
}
