/*
 * patches: src/game/ov036/fldeff_ripple.c FLDEFF_RIPPLE_Start
 * keeps declarations
 *
 * The ring of a step in a puddle or the marsh.  The Pokemon behind the player has them where it is drawn, one for each
 * part of its feet, and none when it flies (sdk/follow.c; Black's: stubs/ov/patch_ov010_fldmmdl_move.c).
 */

typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;

typedef struct VecFx32 { int x, y, z; } VecFx32;
typedef struct MmdlGridVec { short x, y, z; } MmdlGridVec;

/* src/game/ov036/fldeff_ripple.c's */
typedef struct RippleStartParam {
    void *work;
    VecFx32 pos;
} RippleStartParam;

enum { RIPPLE_RESOURCE = 7, RIPPLE_PARTS = 8 };

extern char sRippleFuncs[];
extern void *FIELD_EFFECT_GetResource(struct FieldEffectSys *sys, u32 id);
extern struct FieldEffectObj *FIELD_EFFECT_AddObject(struct FieldEffectSys *sys, const void *funcs, const VecFx32 *pos, u32 mode, void *param, u32 priority);
extern void FLDMMDL_MOVE_GridToVectorPos(int gridX, int gridZ, VecFx32 *pos);
extern void FLDMMDL_GetOldGridPos(struct Mmdl *mmdl, MmdlGridVec *pos);
extern void FLDMMDL_GetPos(struct Mmdl *mmdl, VecFx32 *pos);
extern int eidos_follow_feet(const void *mmdl, int (*at)[3], int max);          /* sdk/follow.c */

void FLDEFF_RIPPLE_Start(struct FieldEffectSys *effects, struct Mmdl *actor, u32 big, u32 atInit)
{
    int at[RIPPLE_PARTS][3], n = eidos_follow_feet(actor, at, RIPPLE_PARTS), i;
    RippleStartParam param;
    MmdlGridVec cell;
    VecFx32 pos;

    if (n < 0) {
        n = 1;
        at[0][0] = at[0][1] = at[0][2] = 0;
    }
    FLDMMDL_GetPos(actor, &pos);
    if (atInit) {
        FLDMMDL_GetOldGridPos(actor, &cell);
        FLDMMDL_MOVE_GridToVectorPos(cell.x, cell.z, &pos);
    }
    pos.y -= big ? 0xE000 : 0x8000;
    pos.z -= big ? 0xA000 : 0x5000;
    for (i = 0; i < n; i++) {
        param.work = FIELD_EFFECT_GetResource(effects, RIPPLE_RESOURCE);
        param.pos.x = pos.x + at[i][0];
        param.pos.y = pos.y + at[i][1];
        param.pos.z = pos.z + at[i][2];
        FIELD_EFFECT_AddObject(effects, sRippleFuncs, 0, 0, &param, 0);
    }
}
