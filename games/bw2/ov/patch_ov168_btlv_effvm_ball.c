/*
 * patches: src/game/ov168/btlv_effvm.c BTLV_EFFVM_CmdLoadClactAtPoke BTLV_EFFVM_CmdStartClactPosTween BTLV_EFFVM_CmdFadeClactPalette BTLV_EFFVM_CmdReleaseClact BTLV_EFFVM_CmdLoadClactFromPoke
 *
 * The commands of an effect script for a 2D picture tell the port what they
 * did with it (sdk/move_anims.c, bw_anim_clact_command), as
 * stubs/ov/patch_ov094_btlv_effvm.c does for Black.  From that the battle on
 * the real map knows the ball that was thrown, where it comes to lie and the
 * game's own shade under it (sdk/battle_view.c).
 *
 * symbols:
 *   VM_GetU32  0x02015A04  thumb  arm9
 *   ITEM_GetBallIdForItem  0x02026C60  thumb  arm9
 *   NNS_G3dWorldPosToScrPos  0x02067E1C  thumb  arm9
 *   BTLV_EFFECT_GetMcss  0x021E006C  thumb  ov168
 *   BTLV_EFFECT_GetClact  0x021E00C8  thumb  ov168
 *   BTLV_EFFVM_ResolveSlotKey  0x021E4A80  thumb  ov168
 *   BTLV_MCSS_GetSlotPosition  0x021E7154  thumb  ov168
 *   BTLV_CLACT_LoadActorSimple  0x021E98AC  thumb  ov168
 *   BTLV_CLACT_LoadActor  0x021E98D4  thumb  ov168
 *   BTLV_CLACT_ReleaseActor  0x021E9C98  thumb  ov168
 *   BTLV_CLACT_StartPosTween  0x021E9D30  thumb  ov168
 *   BTLV_CLACT_RequestPaletteFade  0x021E9E34  thumb  ov168
 */

typedef unsigned int u32;

typedef struct EffVmWork {              /* BtlvEffVmWork (ov168/btlv_effvm_types.h) */
    unsigned char head[0x0CC];
    int resources[4];
    unsigned char mid[0x23C - 0x0DC];
    int result;
    unsigned char rest[0x248 - 0x240];
    unsigned char params[0x254 - 0x248];
    unsigned short ballItem;
} EffVmWork;

struct ScriptVm;

extern u32 VM_GetU32(struct ScriptVm *vm);
extern int ITEM_GetBallIdForItem(int item);
extern void NNS_G3dWorldPosToScrPos(const int *pos, int *x, int *y);
extern void *BTLV_EFFECT_GetMcss(void);
extern void *BTLV_EFFECT_GetClact(void);
extern int BTLV_EFFVM_ResolveSlotKey(struct ScriptVm *vm, int key);
extern void BTLV_MCSS_GetSlotPosition(void *mcss, int *pos, int slot);
extern int BTLV_CLACT_LoadActorSimple(void *clact, int arc, int file, short x, short y, int scaleX, int scaleY);
extern int BTLV_CLACT_LoadActor(void *clact, u32 arc, int picture, u32 palette, int cells, int anim, short x, short y,
                                u32 scaleX, u32 scaleY);
extern void BTLV_CLACT_ReleaseActor(void *clact, int actor);
extern void BTLV_CLACT_StartPosTween(void *clact, int actor, int mode, short *to, int frames, int waitTicks, int repeats);
extern void BTLV_CLACT_RequestPaletteFade(void *clact, int actor, unsigned char from, unsigned char to, signed char step,
                                          unsigned short color);
extern void bw_anim_clact_command(int cmd, int actor, const unsigned char *args);

/* Black's numbers of the commands, by which bw_anim_clact_command goes. */
enum { LOAD_AT_POKE = 45, POS_TWEEN = 46, FADE_PALETTE = 49, RELEASE = 50, LOAD_FROM_POKE = 69 };

#define ARC_EFFECT_PICTURES 0x5E
#define BALL_PICTURES       0xE7        /* the cells and the animation of all, then a picture and a palette for each ball */

static void picture_place(struct ScriptVm *vm, int key, int *x, int *y)
{
    int pos[3];
    const int slot = BTLV_EFFVM_ResolveSlotKey(vm, key);
    const int dx = (int)VM_GetU32(vm), dy = (int)VM_GetU32(vm);

    BTLV_MCSS_GetSlotPosition(BTLV_EFFECT_GetMcss(), pos, slot);
    pos[0] += dx;
    pos[1] += dy;
    NNS_G3dWorldPosToScrPos(pos, x, y);
}

int BTLV_EFFVM_CmdLoadClactAtPoke(struct ScriptVm *vm, EffVmWork *work)
{
    const int slot = (int)VM_GetU32(vm), file = (int)VM_GetU32(vm);
    int x, y, scaleX, scaleY;

    picture_place(vm, (int)VM_GetU32(vm), &x, &y);
    scaleX = (int)VM_GetU32(vm);
    scaleY = (int)VM_GetU32(vm);
    work->resources[slot] = BTLV_CLACT_LoadActorSimple(BTLV_EFFECT_GetClact(), ARC_EFFECT_PICTURES, file, (short)x, (short)y, scaleX, scaleY);
    bw_anim_clact_command(LOAD_AT_POKE, work->resources[slot], 0);
    return work->result;
}

int BTLV_EFFVM_CmdLoadClactFromPoke(struct ScriptVm *vm, EffVmWork *work)
{
    const int slot = (int)VM_GetU32(vm);
    int x, y, scaleX, scaleY, ball;

    picture_place(vm, (int)VM_GetU32(vm), &x, &y);
    scaleX = (int)VM_GetU32(vm);
    scaleY = (int)VM_GetU32(vm);
    ball = ITEM_GetBallIdForItem(work->ballItem);
    if (ball == 0 || ball > 25) {
        ball = 4;                       /* a Poke Ball */
    } else if (ball == 25) {
        ball = 17;                      /* the Dream Ball has another one's picture */
    }
    work->resources[slot] = BTLV_CLACT_LoadActor(BTLV_EFFECT_GetClact(), ARC_EFFECT_PICTURES, BALL_PICTURES + 2 * ball,
                                                 BALL_PICTURES + 1 + 2 * ball, BALL_PICTURES, BALL_PICTURES + 1, (short)x, (short)y,
                                                 (u32)scaleX, (u32)scaleY);
    bw_anim_clact_command(LOAD_FROM_POKE, work->resources[slot], 0);
    return work->result;
}

int BTLV_EFFVM_CmdStartClactPosTween(struct ScriptVm *vm, EffVmWork *work)
{
    short to[2];
    int a[7], i;

    for (i = 0; i < 7; i++) {           /* slot, mode, x, y, frames, wait, repeats */
        a[i] = (int)VM_GetU32(vm);
    }
    to[0] = (short)a[2];
    to[1] = (short)a[3];
    BTLV_CLACT_StartPosTween(BTLV_EFFECT_GetClact(), work->resources[a[0]], a[1], to, a[4], a[5], a[6]);
    bw_anim_clact_command(POS_TWEEN, work->resources[a[0]], (const unsigned char *)a);
    return work->result;
}

int BTLV_EFFVM_CmdFadeClactPalette(struct ScriptVm *vm, EffVmWork *work)
{
    int a[5], i;

    for (i = 0; i < 5; i++) {           /* slot, from, to, step, color */
        a[i] = (int)VM_GetU32(vm);
    }
    BTLV_CLACT_RequestPaletteFade(BTLV_EFFECT_GetClact(), work->resources[a[0]], (unsigned char)a[1], (unsigned char)a[2],
                                  (signed char)a[3], (unsigned short)a[4]);
    bw_anim_clact_command(FADE_PALETTE, work->resources[a[0]], (const unsigned char *)a);
    return work->result;
}

int BTLV_EFFVM_CmdReleaseClact(struct ScriptVm *vm, EffVmWork *work)
{
    const int slot = (int)VM_GetU32(vm), actor = work->resources[slot];

    BTLV_CLACT_ReleaseActor(BTLV_EFFECT_GetClact(), actor);
    bw_anim_clact_command(RELEASE, actor, 0);
    work->resources[slot] = -1;
    return work->result;
}
