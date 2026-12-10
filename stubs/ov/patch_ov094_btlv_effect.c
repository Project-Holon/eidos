/*
 * patches: src/game/ov094/btlv_effect.c BTLV_EFFECT_GaugeInitSlotFromBattlePoke BTLV_EFFECT_StartPokeSpriteTransitionTask
 *
 * The Pokemon a battle gauge shows, known to the one-screen interface
 * (engine/ui/recipe_battle.c draws its own HP plates, #24, #75).
 *
 * BTLV_EFFECT_GaugeInitSlotFromBattlePoke sets a gauge up from a battle
 * Pokemon: its name, level, HP and experience.  The gauge keeps the numbers
 * but not the Pokemon, and a place's Pokemon can change before its gauge
 * does: in a rotation battle the party turns, then the battle view hides the
 * gauges and sets them up again on the Pokemon now in their places
 * (BTLV_CORE_ProcRotation).  A plate that took the name from the place and
 * the HP from the gauge showed the new Pokemon with the old one's HP for
 * that while.  This does what the game's does and also tells the port which
 * Pokemon the gauge shows (bw_ui_gauge_poke), so a plate's name and numbers
 * come from the same Pokemon, as the game's gauge's do.
 *
 * BTLV_EFFECT_StartPokeSpriteTransitionTask turns a side's three Pokemon
 * when a rotation plays (BTLV_CORE_ProcClearSidePosition).  In the one-screen
 * layout the rotate buttons have turned the player's already
 * (sdk/battle_view.c, bw_rotation_preview_take): the turn they show is not
 * played a second time.
 *
 * symbols:
 *   BTLV_GAUGE_InitSlotFromBattlePoke 0x022070C0 thumb ov094
 *   gBtlvEff     0x0220AF20  data   a4
 *   GFL_HEAP_Alloc 0x02030734 arm
 *   TCB_AddTask 0x02030DA8 arm
 *   BTLV_EFFECT_RegisterTask 0x021F896C thumb ov094
 *   BTLV_EFFECT_PokeSpriteTransitionTaskMain 0x021F8F30 thumb ov094
 *   BTLV_EFFECT_ClearTaskMaskM2 0x021F8FB0 thumb ov094
 *   BTLV_EFFECT_GetBitMask 0x021F935C thumb ov094
 *   gBtlvEffectFileName 0x0220AC90 data ov094 a1
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct BtlMain;
struct BtlPokeParam;
struct BtlvGaugeWork;

extern void bw_ui_gauge_poke(int slot, void *poke);

void BTLV_GAUGE_InitSlotFromBattlePoke(struct BtlvGaugeWork *work, struct BtlMain *battleMain,
                                       struct BtlPokeParam *battlePoke, int layout, int slotIdx);

/* BtlvEffectWork: the gauges at +0x1A4, the visual mode (setup.mode) at
 * +0x1BC (ov094/btlv_effect_shared_types.h). */
extern char *gBtlvEff;

void BTLV_EFFECT_GaugeInitSlotFromBattlePoke(struct BtlMain *battleMain, struct BtlPokeParam *battlePoke, u32 slotIdx)
{
    struct BtlvGaugeWork *gauge = *(struct BtlvGaugeWork **)(gBtlvEff + 0x1A4);

    bw_ui_gauge_poke((int)slotIdx, battlePoke);
    switch (*(u32 *)(gBtlvEff + 0x1BC)) {
    case 2:
        BTLV_GAUGE_InitSlotFromBattlePoke(gauge, battleMain, battlePoke, 2, slotIdx);
        break;
    case 3:
        BTLV_GAUGE_InitSlotFromBattlePoke(gauge, battleMain, battlePoke, 3, slotIdx);
        break;
    default:
        BTLV_GAUGE_InitSlotFromBattlePoke(gauge, battleMain, battlePoke, 0, slotIdx);
        break;
    }
}

/* BtlvEffSpriteTransitionTask (btlv_effect.c, 0x10 bytes) */
typedef struct BtlvEffSpriteTransitionTask {
    int step;                       /* 0x00 */
    u8 dir;                         /* 0x04: 0 when entering, 1 otherwise */
    int pos;                        /* 0x08: the side */
    int playSound;                  /* 0x0C */
} BtlvEffSpriteTransitionTask;

struct TcbTask;
struct TcbSystem;
typedef void (*TcbFunc)(struct TcbTask *task, void *work);

extern int bw_rotation_preview_take(int side, int dir);    /* sdk/battle_view.c */
extern const char gBtlvEffectFileName[];
void *GFL_HEAP_Alloc(u32 heapId, u32 size, int clear, const char *site, u16 tag);
struct TcbTask *TCB_AddTask(struct TcbSystem *sys, TcbFunc func, void *work, u32 priority);
void BTLV_EFFECT_RegisterTask(void *task, void (*cb)(void *), int arg);
void BTLV_EFFECT_PokeSpriteTransitionTaskMain(struct TcbTask *task, void *arg);
void BTLV_EFFECT_ClearTaskMaskM2(void *h);
int BTLV_EFFECT_GetBitMask(int pos);

/* BtlvEff: the task system at +0x000; spriteTransitionTaskMask bits 16-17 of the word at +0x1EC; heap +0x1F0. */
void BTLV_EFFECT_StartPokeSpriteTransitionTask(int kind, int pos, int playSound)
{
    BtlvEffSpriteTransitionTask *s;
    u32 *mask = (u32 *)(gBtlvEff + 0x1EC);

    if (kind != 1 && bw_rotation_preview_take(pos, kind == 3 ? 0 : 1)) {
        return;                     /* the player's Pokemon stand turned already */
    }
    s = GFL_HEAP_Alloc((u16)((*(u16 *)(gBtlvEff + 0x1F0) & 0x7FFF) | 0x8000), 0x10, 0, gBtlvEffectFileName, 0x538);
    if (kind != 1) {
        s->step = 0;
        s->dir = (kind == 3) ? 0 : 1;
        s->pos = pos;
        s->playSound = playSound;
        *mask = (*mask & ~(3u << 16)) | ((((*mask >> 16) | (u32)BTLV_EFFECT_GetBitMask(pos)) & 3u) << 16);
        BTLV_EFFECT_RegisterTask(TCB_AddTask(*(struct TcbSystem **)gBtlvEff, BTLV_EFFECT_PokeSpriteTransitionTaskMain, s, 0),
                                 BTLV_EFFECT_ClearTaskMaskM2, 0);
    }
}
