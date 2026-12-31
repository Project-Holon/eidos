/*
 * patches: src/game/ov021/fldeff_splash.c FLDEFF_SPLASH_AddModel FLDEFF_SPLASH_UpdateModelObj FLDEFF_SPLASH_DrawModelObj
 * keeps declarations
 *
 * The splash round the feet of a person at the sea's edge.  The Pokemon that follows the player is drawn further back
 * than its cell and can be wider than a person (sdk/follow.c): its splash is where it is drawn, is there while that
 * place is water, and goes closely round its
 * feet, two side by side for long ones.  One that flies has none.  For all others these are the
 * game's functions.
 *
 * symbols:
 *   FIELD_EFFECT_GetResource  0x021ABEA0  thumb  ov021
 *   FIELD_EFFECT_AddObject  0x021ABFA8  thumb  ov021
 *   FIELD_EFFECT_DeleteObject  0x021AC154  thumb  ov021
 *   FIELD_EFFECT_GetFieldMapData  0x021ABE18  thumb  ov021
 *   FIELD_EFFECT_SetObjectPos  0x021AC1CC  thumb  ov021
 *   FIELD_EFFECT_GetObjectPos  0x021AC1B8  thumb  ov021
 *   FIELD_G3DOBJ_GetObjectTrans  0x021C6658  thumb  ov021
 *   FIELD_G3DOBJ_GetObjectRedrawFlag  0x021C6844  thumb  ov021
 *   FIELD_G3DOBJ_LoopAnimeFrame  0x021C66EC  thumb  ov021
 *   FIELD_G3DOBJ_SetObjectRedrawFlag  0x021C6828  thumb  ov021
 *   FIELD_G3DOBJ_DrawObject  0x021C67F4  thumb  ov021
 *   FLDMMDL_CheckCheckInfo  0x0216E1C4  thumb  ov010
 *   FLDMMDL_CheckMoveBitSplash  0x0216DBE8  thumb  ov010
 *   FLDMMDL_GetPos  0x0216D88C  thumb  ov010
 *   gSplashModelObjFuncs     0x021DAA18  data  ov021
 */

typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;
struct FieldG3dObjCtrl;

typedef struct VecFx32 { int x, y, z; } VecFx32;
typedef struct G3dObjectStatus { VecFx32 trans, scale; } G3dObjectStatus;       /* its first members */

/* src/game/ov021/fldeff_splash.c's */
typedef struct SplashModelRes {
    struct FieldEffectSys *sys;
    u16 resIdx;
    u16 objIdx;
} SplashModelRes;

typedef struct SplashModelParam {
    SplashModelRes *res;
    struct Mmdl *mmdl;
} SplashModelParam;

typedef struct SplashModelWork {
    SplashModelParam param;
    u32 checkInfo[2];
    u16 objIdx;
} SplashModelWork;

enum { SPLASH_RESOURCE = 0x11, SPLASH_FORWARD = 0x8000, SPLASH_PARTS = 8 };

extern char gSplashModelObjFuncs[];
extern void *FIELD_EFFECT_GetResource(struct FieldEffectSys *sys, u32 id);
extern struct FieldEffectObj *FIELD_EFFECT_AddObject(struct FieldEffectSys *sys, const void *funcs, const VecFx32 *pos, u32 mode, void *param, u32 priority);
extern void FIELD_EFFECT_DeleteObject(struct FieldEffectObj *obj);
extern struct FieldG3dObjCtrl *FIELD_EFFECT_GetFieldMapData(struct FieldEffectSys *sys);
extern void FIELD_EFFECT_SetObjectPos(struct FieldEffectObj *obj, const VecFx32 *pos);
extern void FIELD_EFFECT_GetObjectPos(struct FieldEffectObj *obj, VecFx32 *pos);
extern G3dObjectStatus *FIELD_G3DOBJ_GetObjectTrans(struct FieldG3dObjCtrl *ctrl, int objIdx);
extern int FIELD_G3DOBJ_GetObjectRedrawFlag(struct FieldG3dObjCtrl *ctrl, int objIdx);
extern int FIELD_G3DOBJ_LoopAnimeFrame(struct FieldG3dObjCtrl *ctrl, int objIdx, int speed);
extern void FIELD_G3DOBJ_SetObjectRedrawFlag(struct FieldG3dObjCtrl *ctrl, int objIdx, int flag);
extern void FIELD_G3DOBJ_DrawObject(struct FieldG3dObjCtrl *ctrl, int objIdx);
extern int FLDMMDL_CheckCheckInfo(struct Mmdl *mmdl, void *check);
extern int FLDMMDL_CheckMoveBitSplash(struct Mmdl *mmdl);
extern void FLDMMDL_GetPos(struct Mmdl *mmdl, VecFx32 *pos);

/* sdk/follow.c; -1: it is not the Pokemon that follows */
extern int eidos_follow_feet(const void *mmdl, int (*at)[4], int max);
extern int eidos_follow_splash_add(const void *mmdl);
extern int eidos_follow_splash_stays(const void *mmdl);

void FLDEFF_SPLASH_AddModel(struct FieldEffectSys *sys, struct Mmdl *mmdl)
{
    SplashModelParam param;

    if (eidos_follow_splash_add(mmdl) == 0) {
        return;
    }
    param.res = (SplashModelRes *)FIELD_EFFECT_GetResource(sys, SPLASH_RESOURCE);
    param.mmdl = mmdl;
    FIELD_EFFECT_AddObject(sys, gSplashModelObjFuncs, 0, 0, &param, 0);
}

void FLDEFF_SPLASH_UpdateModelObj(struct FieldEffectObj *obj, SplashModelWork *work)
{
    VecFx32 pos;
    int objIdx, stays;
    struct FieldG3dObjCtrl *ctrl;

    if (FLDMMDL_CheckCheckInfo(work->param.mmdl, work->checkInfo) == 0) {
        FIELD_EFFECT_DeleteObject(obj);
        return;
    }
    stays = eidos_follow_splash_stays(work->param.mmdl);
    if (stays == 0 || (stays < 0 && FLDMMDL_CheckMoveBitSplash(work->param.mmdl) == 0)) {
        FIELD_EFFECT_DeleteObject(obj);
        return;
    }
    objIdx = work->objIdx;
    ctrl = FIELD_EFFECT_GetFieldMapData(work->param.res->sys);
    if (FIELD_G3DOBJ_GetObjectRedrawFlag(ctrl, objIdx) == 0) {
        FIELD_G3DOBJ_LoopAnimeFrame(ctrl, objIdx, 0x1000);
        FIELD_G3DOBJ_SetObjectRedrawFlag(ctrl, objIdx, 1);
    }
    FLDMMDL_GetPos(work->param.mmdl, &pos);
    pos.z += SPLASH_FORWARD;
    FIELD_EFFECT_SetObjectPos(obj, &pos);
}

void FLDEFF_SPLASH_DrawModelObj(struct FieldEffectObj *obj, SplashModelWork *work)
{
    const int objIdx = work->objIdx;
    struct FieldG3dObjCtrl *ctrl = FIELD_EFFECT_GetFieldMapData(work->param.res->sys);
    G3dObjectStatus *status = FIELD_G3DOBJ_GetObjectTrans(ctrl, objIdx);
    const VecFx32 scale = status->scale;
    VecFx32 *to = &status->trans;
    VecFx32 pos;
    int at[SPLASH_PARTS][4], n = eidos_follow_feet(work->param.mmdl, at, SPLASH_PARTS), i;

    FIELD_EFFECT_GetObjectPos(obj, &pos);
    if (n < 0) {
        *to = pos;
        FIELD_G3DOBJ_DrawObject(ctrl, objIdx);
        return;
    }
    FLDMMDL_GetPos(work->param.mmdl, &pos);     /* (it has moved since the effect did) */
    pos.z += SPLASH_FORWARD;
    for (i = 0; i < n; i++) {
        to->x = pos.x + at[i][0];
        to->y = pos.y + at[i][1];
        to->z = pos.z + at[i][2];
        status->scale.x = status->scale.y = status->scale.z = at[i][3];
        FIELD_G3DOBJ_DrawObject(ctrl, objIdx);
    }
    status->scale = scale;              /* (all the splashes are one object) */
}
