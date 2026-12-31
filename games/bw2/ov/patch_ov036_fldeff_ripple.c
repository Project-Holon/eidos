/*
 * patches: src/game/ov036/fldeff_ripple.c FLDEFF_RIPPLE_Start FLDEFF_RIPPLE_InitObj
 * keeps declarations
 *
 * The ring of a step in a puddle or the marsh.  The Pokemon behind the player has them where it is drawn, one for each
 * part of its feet, and none when it flies (sdk/follow.c; Black's: stubs/ov/patch_ov010_fldmmdl_move.c).
 *
 * symbols:
 *   FLDMMDL_GetOldGridPos  0x0216725C  thumb  ov012
 *   FLDMMDL_GetPos  0x021672F8  thumb  ov012
 *   FLDMMDL_MOVE_GridToVectorPos  0x0215ECE4  thumb  ov012
 *   FIELD_EFFECT_GetResource  0x021A37AC  thumb  ov036
 *   FIELD_EFFECT_AddObject  0x021A38B8  thumb  ov036
 *   FIELD_EFFECT_GetObjectParam  0x021A3AC8  thumb  ov036
 *   FIELD_EFFECT_SetObjectPos  0x021A3AE8  thumb  ov036
 *   FIELD_EFFECT_DeleteObject  0x021A3A70  thumb  ov036
 *   BILLBOARD_ACT_CreateEntries  0x0204F3C4  thumb
 *   BILLBOARD_ACT_SetEntryCommands  0x0204F6D4  thumb
 *   BILLBOARD_ACT_SetEntryList  0x0204F6EC  thumb
 *   BILLBOARD_ACT_SetEntryEnabled  0x0204F6C8  thumb
 *   sRippleFuncs  0x021D220C  data  ov036
 *   gRippleBoardCommands  0x021D54B0  data  ov036
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;

typedef struct VecFx32 { int x, y, z; } VecFx32;
typedef struct MmdlGridVec { short x, y, z; } MmdlGridVec;

struct BbActSys;
struct BbActCmd;

/* src/game/arm9/billboard_act_types.h's */
typedef struct BbActDesc {
    u16 slot;
    short width, height;
    u8 layer, pad07;
    u32 flags, color;
    VecFx32 pos;
    void (*hook)(struct BbActSys *sys, int entryIndex, void *arg);
    void *hookArg;
} BbActDesc;

typedef struct RippleWork {
    struct FieldEffectSys *fieldEffect;
    struct BbActSys *bbActSys;
    u16 actorId;
} RippleWork;

typedef struct RippleObjWork {
    RippleWork *res;
    u16 entryId;
} RippleObjWork;

extern u8 gRippleBoardCommands[];
extern void *FIELD_EFFECT_GetObjectParam(struct FieldEffectObj *obj);
extern void FIELD_EFFECT_SetObjectPos(struct FieldEffectObj *obj, const VecFx32 *pos);
extern void FIELD_EFFECT_DeleteObject(struct FieldEffectObj *obj);
extern u16 BILLBOARD_ACT_CreateEntries(struct BbActSys *sys, u16 baseSlot, const BbActDesc *descs, u32 count, u32 mode);
extern void BILLBOARD_ACT_SetEntryCommands(struct BbActSys *sys, int entryIndex, struct BbActCmd **cmdLists, u16 listCount);
extern void BILLBOARD_ACT_SetEntryList(struct BbActSys *sys, int entryIndex, u32 listIndex);
extern void BILLBOARD_ACT_SetEntryEnabled(struct BbActSys *sys, int entryIndex, u32 enabled);

/* src/game/ov036/fldeff_ripple.c's */
typedef struct RippleStartParam {
    struct RippleWork *work;
    VecFx32 pos;
} RippleStartParam;

enum { RIPPLE_RESOURCE = 7, RIPPLE_PARTS = 8 };

extern char sRippleFuncs[];
extern void *FIELD_EFFECT_GetResource(struct FieldEffectSys *sys, u32 id);
extern struct FieldEffectObj *FIELD_EFFECT_AddObject(struct FieldEffectSys *sys, const void *funcs, const VecFx32 *pos, u32 mode, void *param, u32 priority);
extern void FLDMMDL_MOVE_GridToVectorPos(int gridX, int gridZ, VecFx32 *pos);
extern void FLDMMDL_GetOldGridPos(struct Mmdl *mmdl, MmdlGridVec *pos);
extern void FLDMMDL_GetPos(struct Mmdl *mmdl, VecFx32 *pos);
extern const int *eidos_follow_shifted(void);
extern void eidos_follow_shift(const int *at);
extern int eidos_follow_feet(const void *mmdl, int (*at)[4], int max);          /* sdk/follow.c */

void FLDEFF_RIPPLE_Start(struct FieldEffectSys *effects, struct Mmdl *actor, u32 big, u32 atInit)
{
    int at[RIPPLE_PARTS][4], n = eidos_follow_feet(actor, at, RIPPLE_PARTS), i;
    RippleStartParam param;
    MmdlGridVec cell;
    VecFx32 pos;

    if (n < 0) {
        n = 1;
        at[0][0] = at[0][1] = at[0][2] = 0;
        at[0][3] = 0x1000;
    }
    FLDMMDL_GetPos(actor, &pos);
    if (atInit) {
        FLDMMDL_GetOldGridPos(actor, &cell);
        FLDMMDL_MOVE_GridToVectorPos(cell.x, cell.z, &pos);
    }
    pos.y -= big ? 0xE000 : 0x8000;
    pos.z -= big ? 0xA000 : 0x5000;
    for (i = 0; i < n; i++) {
        param.work = (RippleWork *)FIELD_EFFECT_GetResource(effects, RIPPLE_RESOURCE);
        param.pos.x = pos.x + at[i][0];
        param.pos.y = pos.y + at[i][1];
        param.pos.z = pos.z + at[i][2];
        eidos_follow_shift(at[i]);
        FIELD_EFFECT_AddObject(effects, sRippleFuncs, 0, 0, &param, 0);         /* (it runs the function below) */
    }
    eidos_follow_shift(0);
}

/* its size too */
void FLDEFF_RIPPLE_InitObj(struct FieldEffectObj *obj, RippleObjWork *work)
{
    const int *shift = eidos_follow_shifted();
    RippleStartParam *param = (RippleStartParam *)FIELD_EFFECT_GetObjectParam(obj);
    struct BbActSys *actSys;
    BbActDesc desc;

    work->res = param->work;
    FIELD_EFFECT_SetObjectPos(obj, &param->pos);
    actSys = work->res->bbActSys;
    desc.slot = work->res->actorId;
    desc.width = (short)shift[3];
    desc.height = (short)shift[3];
    desc.layer = 0x1f;
    desc.pad07 = 0;
    desc.flags = 1;
    desc.color = 1;
    desc.pos = param->pos;
    desc.hook = 0;
    desc.hookArg = work;
    work->entryId = BILLBOARD_ACT_CreateEntries(actSys, 0, &desc, 1, 3);
    if (work->entryId == 0xFFFF) {
        FIELD_EFFECT_DeleteObject(obj);
        return;
    }
    BILLBOARD_ACT_SetEntryCommands(actSys, work->entryId, (struct BbActCmd **)gRippleBoardCommands, 1);
    BILLBOARD_ACT_SetEntryList(actSys, work->entryId, 0);
    BILLBOARD_ACT_SetEntryEnabled(actSys, work->entryId, 1);
}
