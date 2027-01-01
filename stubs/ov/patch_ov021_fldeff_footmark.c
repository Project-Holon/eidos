/*
 * patches: src/game/ov021/fldeff_footmark.c FLDEFF_FOOTMARK_SetMMdl
 * keeps declarations
 *
 * A footprint on the cell a person leaves.  The Pokemon behind the player leaves none when it flies (sdk/follow.c); the
 * rest is the game's.
 *
 * symbols:
 *   FIELD_EFFECT_GetResource  0x021ABEA0  thumb  ov021
 *   FIELD_EFFECT_AddObject  0x021ABFA8  thumb  ov021
 *   FLDMMDL_GetDirDisp  0x0216D5F8  thumb  ov010
 *   FLDMMDL_GetDirDispOld  0x0216D5FC  thumb  ov010
 *   FLDMMDL_GetPos  0x0216D88C  thumb  ov010
 *   FLDMMDL_GetGridOldX  0x0216D804  thumb  ov010
 *   FLDMMDL_GetGridOldZ  0x0216D81C  thumb  ov010
 *   FLDMMDL_MOVE_GridToVectorPos  0x02164280  thumb  ov010
 *   FLDEFF_FOOTMARK_GetSlotIndex  0x021BBD84  thumb  ov021
 *   gFootmarkTaskHeader     0x021D9AF8  data  a4
 */

typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;

typedef struct VecFx32 { int x, y, z; } VecFx32;

/* src/game/ov021/fldeff_footmark.c's */
typedef struct FootmarkEffectWork {
    void *fieldEffectCtrl;
    void *bbActSys;
    u16 resIdx[26];
    int snowHeightOffset;
} FootmarkEffectWork;

typedef struct FootmarkTaskHead {
    FootmarkEffectWork *effWork;
    u16 resNo, padResNo;
} FootmarkTaskHead;

enum { FOOTMARK_RESOURCE = 5, MARK_WALK = 0, MARK_DEEP_SAND = 4 };

extern int gFootmarkTaskHeader;
extern void *FIELD_EFFECT_GetResource(struct FieldEffectSys *sys, u32 id);
extern struct FieldEffectObj *FIELD_EFFECT_AddObject(struct FieldEffectSys *sys, const void *funcs, const VecFx32 *pos, u32 mode, void *param, u32 priority);
extern int FLDEFF_FOOTMARK_GetSlotIndex(FootmarkEffectWork *effWork, int type, int dir, int oldDir);
extern u16 FLDMMDL_GetDirDisp(struct Mmdl *mmdl);
extern u16 FLDMMDL_GetDirDispOld(struct Mmdl *mmdl);
extern void FLDMMDL_GetPos(struct Mmdl *mmdl, VecFx32 *pos);
extern short FLDMMDL_GetGridOldX(struct Mmdl *mmdl);
extern short FLDMMDL_GetGridOldZ(struct Mmdl *mmdl);
extern void FLDMMDL_MOVE_GridToVectorPos(int gridX, int gridZ, VecFx32 *pos);
extern int eidos_follow_feet(const void *mmdl, int (*at)[4], int max);          /* sdk/follow.c */

void FLDEFF_FOOTMARK_SetMMdl(struct Mmdl *mmdl, struct FieldEffectSys *fieldEffectCtrl, int type)
{
    FootmarkEffectWork *effWork;
    FootmarkTaskHead head;
    VecFx32 pos;
    int resNo, at[1][4];

    if (eidos_follow_feet(mmdl, at, 1) == 0) {
        return;
    }
    effWork = (FootmarkEffectWork *)FIELD_EFFECT_GetResource(fieldEffectCtrl, FOOTMARK_RESOURCE);
    resNo = (u16)FLDEFF_FOOTMARK_GetSlotIndex(effWork, type, FLDMMDL_GetDirDisp(mmdl), FLDMMDL_GetDirDispOld(mmdl));
    FLDMMDL_GetPos(mmdl, &pos);
    FLDMMDL_MOVE_GridToVectorPos(FLDMMDL_GetGridOldX(mmdl), FLDMMDL_GetGridOldZ(mmdl), &pos);
    if ((type == MARK_WALK || type == MARK_DEEP_SAND) && (u16)(resNo - 2) <= 1) {
        pos.z -= 0x2000;
    }
    if (type == MARK_DEEP_SAND) {
        pos.y -= effWork->snowHeightOffset;
    }
    head.effWork = effWork;
    head.resNo = (u16)resNo;
    head.padResNo = 0;
    FIELD_EFFECT_AddObject(fieldEffectCtrl, &gFootmarkTaskHeader, &pos, 0, &head, 0);
}
