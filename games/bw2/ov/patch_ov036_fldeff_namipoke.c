/*
 * patches: src/game/ov036/fldeff_namipoke.c FLDEFF_NAMIPOKE_DrawGrid FLDEFF_NAMIPOKE_Exit
 *
 * The Pokemon under a player on the water, for the other players of a
 * multiplayer game too (sdk/mod_avatar.c).  The game has one model of it and
 * one of its wake for every such effect, places them when an effect moves and
 * draws them later: with two players on the water both would be drawn where
 * the last one is.  Here an effect places them again before it draws.  And
 * the start and the end of the effect for a figure that is not the player's.
 *
 * symbols:
 *   FLDMMDL_SysGetFieldMap  0x02166FAC  thumb  ov012
 *   FLDMMDL_GetDirDisp  0x02167078  thumb  ov012
 *   FLDMMDL_GetMmdlSys  0x021670FC  thumb  ov012
 *   FLDMMDL_GetPos  0x021672F8  thumb  ov012
 *   FIELDMAP_GetEffect  0x0218050C  thumb  ov036
 *   FIELD_EFFECT_GetFieldMapData  0x021A3724  thumb  ov036
 *   FIELD_EFFECT_DeleteObject  0x021A3A70  thumb  ov036
 *   FLDEFF_NAMIPOKE_Start  0x021A4484  thumb  ov036
 *   FLDEFF_NAMIPOKE_PlaceObjects  0x021A45FC  thumb  ov036
 *   FIELD_G3DOBJ_DrawObject  0x021C02D0  thumb  ov036
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct MmdlSys;
struct FieldMap;
struct FieldEffectSys;
struct FieldEffectObj;
struct FieldG3dObjCtrl;

typedef struct VecFx32 { int x, y, z; } VecFx32;

/* ov036/fldeff_namipoke.c, its first members */
typedef struct NamipokeRes {
    struct FieldEffectSys *fieldEffect;
} NamipokeRes;

typedef struct NamipokeWork {
    u8 pad00[0x18];
    u16 waveObjId;              /* 0x18 */
    u8 pad1A[2];
    NamipokeRes *res;           /* 0x1C */
    u8 pad20[0x34];
    u16 wakeObjId;              /* 0x54 */
} NamipokeWork;

enum { FOLLOW_AND_BOB = 1, UNDER_MAX = 16 };

extern struct FieldMap *FLDMMDL_SysGetFieldMap(struct MmdlSys *sys);
extern u16 FLDMMDL_GetDirDisp(struct Mmdl *mmdl);
extern struct MmdlSys *FLDMMDL_GetMmdlSys(struct Mmdl *mmdl);
extern void FLDMMDL_GetPos(struct Mmdl *mmdl, VecFx32 *pos);
extern struct FieldEffectSys *FIELDMAP_GetEffect(struct FieldMap *fieldMap);
extern struct FieldG3dObjCtrl *FIELD_EFFECT_GetFieldMapData(struct FieldEffectSys *sys);
extern void FIELD_EFFECT_DeleteObject(struct FieldEffectObj *obj);
extern struct FieldEffectObj *FLDEFF_NAMIPOKE_Start(struct FieldEffectSys *sys, u32 facing, const VecFx32 *pos, struct Mmdl *mmdl, u32 followMode);
extern void FLDEFF_NAMIPOKE_PlaceObjects(struct FieldEffectObj *effect, NamipokeWork *work);
extern void FIELD_G3DOBJ_DrawObject(struct FieldG3dObjCtrl *ctrl, int objIdx);

void FLDEFF_NAMIPOKE_DrawGrid(struct FieldEffectObj *effect, NamipokeWork *work)
{
    struct FieldG3dObjCtrl *ctrl = FIELD_EFFECT_GetFieldMapData(work->res->fieldEffect);

    FLDEFF_NAMIPOKE_PlaceObjects(effect, work);
    FIELD_G3DOBJ_DrawObject(ctrl, work->waveObjId);
    FIELD_G3DOBJ_DrawObject(ctrl, work->wakeObjId);
}

/* The effects started here that are still there: a map that goes takes its effects along. */
static struct FieldEffectObj *sUnder[UNDER_MAX];

static struct FieldEffectObj **under_slot(const struct FieldEffectObj *effect)
{
    int i;

    for (i = 0; i < UNDER_MAX; i++) {
        if (sUnder[i] == effect) {
            return &sUnder[i];
        }
    }
    return 0;
}

/* The game's own does nothing. */
void FLDEFF_NAMIPOKE_Exit(struct FieldEffectObj *effect, NamipokeWork *work)
{
    struct FieldEffectObj **slot = under_slot(effect);

    (void)work;
    if (slot != 0) {
        *slot = 0;
    }
}

/* The Pokemon under this figure from now on; NULL: no room for the effect. */
struct FieldEffectObj *FLDEFF_NAMIPOKE_StartUnder(struct Mmdl *mmdl)
{
    struct FieldEffectObj **slot = under_slot(0), *effect;
    VecFx32 pos;

    if (slot == 0) {
        return 0;
    }
    FLDMMDL_GetPos(mmdl, &pos);
    effect = FLDEFF_NAMIPOKE_Start(FIELDMAP_GetEffect(FLDMMDL_SysGetFieldMap(FLDMMDL_GetMmdlSys(mmdl))),
                                   FLDMMDL_GetDirDisp(mmdl), &pos, mmdl, FOLLOW_AND_BOB);
    *slot = effect;
    return effect;
}

/* Before the figure itself goes: the effect reads it. */
void FLDEFF_NAMIPOKE_EndUnder(struct FieldEffectObj *effect)
{
    if (effect != 0 && under_slot(effect) != 0) {
        FIELD_EFFECT_DeleteObject(effect);
    }
}
