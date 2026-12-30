/*
 * patches: src/game/ov168/btlv_effvm.c BTLV_EFFVM_CmdSetPokePosition
 *
 * An effect script's move of a sprite to a fixed point (kind 0) gets the
 * place's slot move (sdk/battle_fixed.c, eidos_bv_fixed_point), as
 * stubs/ov/patch_ov094_btlv_effvm.c has it for Black.  This game's command
 * also sets the sprite's animation first.  With the hook "battle_fixed_points"
 * off, or without the real map, the point stays the game's own.
 *
 * symbols:
 *   VM_GetU32  0x02015A04  thumb  arm9
 *   BTLV_EFFECT_GetPokeSlot  0x021DFEA8  thumb  ov168
 *   BTLV_EFFECT_GetMcss  0x021E006C  thumb  ov168
 *   BTLV_MCSS_StartPositionTween  0x021E7248  thumb  ov168
 *   BTLV_MCSS_SetAnimIndexIfValid  0x021E81BC  thumb  ov168
 *   BTLV_MCSS_SetAnimPendingCallback  0x021E8208  thumb  ov168
 */

typedef unsigned int u32;

typedef struct EffVmWork {              /* BtlvEffVmWork (ov168/btlv_effvm_types.h) */
    unsigned char head[0x23C];
    int result;
} EffVmWork;

struct ScriptVm;

extern u32 VM_GetU32(struct ScriptVm *vm);
extern int BTLV_EFFECT_GetPokeSlot(int pos);
extern void *BTLV_EFFECT_GetMcss(void);
extern int BTLV_MCSS_SetAnimIndexIfValid(void *work, int pos, int index);
extern void BTLV_MCSS_SetAnimPendingCallback(void *work, int pos);
extern void BTLV_MCSS_StartPositionTween(void *work, int pos, int kind, int *target, int frames, int waitFrames,
                                         int repeat);
extern int eidos_bv_fixed_point(int pos, int *xyz);

int BTLV_EFFVM_CmdSetPokePosition(struct ScriptVm *vm, EffVmWork *work)
{
    int target[3];
    int targetPos = BTLV_EFFECT_GetPokeSlot((int)VM_GetU32(vm));
    int kind = (int)VM_GetU32(vm);
    int frames, waitFrames, repeat;

    target[0] = (int)VM_GetU32(vm);
    target[1] = (int)VM_GetU32(vm);
    target[2] = (int)VM_GetU32(vm);
    frames = (int)VM_GetU32(vm);
    waitFrames = (int)VM_GetU32(vm);
    repeat = (int)VM_GetU32(vm);
    if (BTLV_MCSS_SetAnimIndexIfValid(BTLV_EFFECT_GetMcss(), targetPos, 1) == 1) {
        BTLV_MCSS_SetAnimPendingCallback(BTLV_EFFECT_GetMcss(), targetPos);
    }
    if (kind == 0) {
        eidos_bv_fixed_point(targetPos, target);
    }
    BTLV_MCSS_StartPositionTween(BTLV_EFFECT_GetMcss(), targetPos, kind, target, frames, waitFrames, repeat);
    return work->result;
}
