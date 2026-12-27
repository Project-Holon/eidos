/*
 * patches: src/game/ov094/btlv_mcss.c BTLV_MCSS_CalcSlotScale
 *
 * The size a Pokemon is shown at in battle: the game's scale of its place
 * (single, double, triple, rotation, or the flat view's), times the size a
 * Dynamax holds (a mod's max_moves.txt `size`, sdk/battle_gimmick.h
 * bw_gimmick_size).  An effect script scales a Pokemon by another value
 * (MCSS_SetShadowScale, 4096 at rest), so a move that puts it back to 4096
 * puts it back to the held size.  With no size held the scale is the game's.
 *
 * The client that runs the gimmick (patch_ov093_btl_client_gimmick.c) sets the
 * size and has the sprite take it.
 *
 * symbols:
 *   BTL_MAIN_GetSlotFromViewPos    0x021B8ED8  thumb  ov093
 *   BTL_SIDE_GetPokeAtPos          0x021B98AC  thumb  ov093
 *   BTL_POKEPARAM_GetPokeId        0x021D5440  thumb  ov093
 *   gBtlvMcssSlotScaleSingle       0x02209FC8  data   ov094
 *   gBtlvMcssSlotScaleDouble       0x02209FD0  data   ov094
 *   gBtlvMcssSlotScaleRotation     0x0220A008  data   ov094
 *   gBtlvMcssSlotScaleTrainer      0x0220A020  data   ov094
 *   gBtlvMcssSlotScaleTriple       0x0220A038  data   ov094
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef long long s64;

struct BtlMain;
struct BtlSide;
struct BtlPokeParam;
struct McssWork;

/* src/game/ov094/btlv_mcss_shared_types.h: the members used here at the DS's
 * offsets (pointers are four bytes in every build that runs the overlays) */
typedef struct BtlvMcssVec { int x, y, z; } BtlvMcssVec;
typedef struct BtlvMcssSprite { struct McssWork *mcss; u32 rest[22]; } BtlvMcssSprite;
typedef struct BtlvMcssWork {
    void *taskOwner;
    void *mcss;
    BtlvMcssSprite sprites[14];
    struct { unsigned int triple : 1, rotation : 1, rotating : 1, reserved3 : 29; } flags;
} BtlvMcssWork;
_Static_assert(sizeof(BtlvMcssSprite) == 0x5C && __builtin_offsetof(BtlvMcssWork, flags) == 0x510, "the DS's layout");

#define FX32_MUL(a, b)      ((int)(((s64)(a) * (b) + 0x800) >> 12))
#define OWN_SIZE            4096
#define POKE_PLACES         8       /* view places 8 to 13 are the trainers' */

extern const int gBtlvMcssSlotScaleSingle[];
extern const int gBtlvMcssSlotScaleDouble[];
extern const int gBtlvMcssSlotScaleRotation[];
extern const int gBtlvMcssSlotScaleTrainer[];
extern const int gBtlvMcssSlotScaleTriple[];

extern u8 BTL_MAIN_GetSlotFromViewPos(struct BtlMain *main, u8 slot);
extern struct BtlPokeParam *BTL_SIDE_GetPokeAtPos(struct BtlSide *side, u8 slot);
extern u8 BTL_POKEPARAM_GetPokeId(struct BtlPokeParam *poke);

/* sdk/battle_gimmick.c */
extern u32 bw_gimmick_size(int pokeId, const void *poke);
extern int bw_gimmick_size_battle(void **main, void **side);

static int held_size(int pos)
{
    void *main, *side;
    struct BtlPokeParam *pp;

    if (pos < 0 || pos >= POKE_PLACES || !bw_gimmick_size_battle(&main, &side)) {
        return OWN_SIZE;
    }
    pp = BTL_SIDE_GetPokeAtPos(side, BTL_MAIN_GetSlotFromViewPos(main, (u8)pos));
    return pp != 0 ? (int)bw_gimmick_size(BTL_POKEPARAM_GetPokeId(pp), pp) : OWN_SIZE;
}

/* The game's scale of a place. */
static int slot_scale(BtlvMcssWork *work, int pos, int mode)
{
    if (mode != 0) {
        return pos < POKE_PLACES && (pos & 1) == 0 ? 0x20000 : 0x10000;
    }
    switch (pos) {
    case 0:
    case 1:
        return gBtlvMcssSlotScaleSingle[pos];
    case 2:
    case 3:
    case 4:
    case 5:
        if (work->flags.rotation) {
            return gBtlvMcssSlotScaleRotation[pos - 2];
        }
        return work->flags.triple ? gBtlvMcssSlotScaleTriple[pos - 2] : gBtlvMcssSlotScaleDouble[pos - 2];
    case 6:
    case 7:
        return work->flags.rotation ? gBtlvMcssSlotScaleRotation[pos - 2] : gBtlvMcssSlotScaleTriple[pos - 2];
    case 8:
    case 9:
    case 10:
    case 11:
    case 12:
    case 13:
        return gBtlvMcssSlotScaleTrainer[pos - 8];
    }
    return (int)(__UINTPTR_TYPE__)work;     /* (the game's own: no such place) */
}

int BTLV_MCSS_CalcSlotScale(BtlvMcssWork *work, int pos, int mode)
{
    int scale = slot_scale(work, pos, mode), size = held_size(pos);

    return size == OWN_SIZE ? scale : FX32_MUL(scale, size);
}
