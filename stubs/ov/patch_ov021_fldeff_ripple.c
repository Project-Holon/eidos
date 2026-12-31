/*
 * patches: src/game/ov021/fldeff_ripple.c FLDEFF_RIPPLE_Start
 * keeps declarations
 *
 * The ring of a step in a puddle.  One of the Pokemon behind the player is moved from its cell to where the Pokemon is
 * drawn (patch_ov010_fldmmdl_move.c starts them).
 *
 * symbols:
 *   FIELD_EFFECT_GetResource  0x021ABEA0  thumb  ov021
 *   FIELD_EFFECT_AddObject  0x021ABFA8  thumb  ov021
 *   FLDMMDL_MOVE_GridToVectorPos  0x02164280  thumb  ov010
 *   sRippleFuncs     0x021DA9F0  data  a4
 */

typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;

typedef struct VecFx32 { int x, y, z; } VecFx32;

/* src/game/ov021/fldeff_ripple.c's */
typedef struct RippleStartParam {
    void *work;
    VecFx32 pos;
} RippleStartParam;

enum { RIPPLE_RESOURCE = 7, RIPPLE_PARTS = 8 };

extern char sRippleFuncs[];
extern void *FIELD_EFFECT_GetResource(struct FieldEffectSys *sys, u32 id);
extern struct FieldEffectObj *FIELD_EFFECT_AddObject(struct FieldEffectSys *sys, const void *funcs, const VecFx32 *pos, u32 mode, void *param, u32 priority);
extern void FLDMMDL_MOVE_GridToVectorPos(int gridX, int gridZ, VecFx32 *pos);
extern const int *eidos_follow_shifted(void);    /* sdk/follow.c */

void FLDEFF_RIPPLE_Start(struct FieldEffectSys *fieldEffect, int gridX, int gridZ, int height)
{
    const int *shift = eidos_follow_shifted();
    RippleStartParam param;

    FLDMMDL_MOVE_GridToVectorPos(gridX, gridZ, &param.pos);
    param.pos.x += shift[0];
    param.pos.y = height - 0x8000 + shift[1];
    param.pos.z += shift[2] - 0x5000;
    param.work = FIELD_EFFECT_GetResource(fieldEffect, RIPPLE_RESOURCE);
    FIELD_EFFECT_AddObject(fieldEffect, sRippleFuncs, 0, 0, &param, 0);
}
