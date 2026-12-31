/*
 * patches: src/game/ov021/fldeff_ripple.c FLDEFF_RIPPLE_Start FLDEFF_RIPPLE_InitObj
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
 *   gRippleBoardCommands     0x021DE464  data  a4
 *   FIELD_EFFECT_GetObjectParam  0x021AC1AC  thumb  ov021
 *   FIELD_EFFECT_SetObjectPos  0x021AC1CC  thumb  ov021
 *   FIELD_EFFECT_DeleteObject  0x021AC154  thumb  ov021
 *   BILLBOARD_ACT_CreateEntries  0x02050340  arm
 *   BILLBOARD_ACT_SetEntryCommands  0x02050804  arm
 *   BILLBOARD_ACT_SetEntryList  0x0205082C  arm
 *   BILLBOARD_ACT_SetEntryEnabled  0x020507F0  arm
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;

typedef struct VecFx32 { int x, y, z; } VecFx32;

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

/* src/game/ov021/fldeff_ripple.c's */
typedef struct RippleStartParam {
    struct RippleWork *work;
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
    param.work = (RippleWork *)FIELD_EFFECT_GetResource(fieldEffect, RIPPLE_RESOURCE);
    FIELD_EFFECT_AddObject(fieldEffect, sRippleFuncs, 0, 0, &param, 0);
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
