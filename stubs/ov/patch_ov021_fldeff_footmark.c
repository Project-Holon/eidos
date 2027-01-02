/*
 * patches: src/game/ov021/fldeff_footmark.c FLDEFF_FOOTMARK_SetMMdl FLDEFF_FOOTMARK_InitTask FLDEFF_FOOTMARK_InitResource FLDEFF_FOOTMARK_DeleteResource
 * keeps declarations
 *
 * A footprint on the cell a person leaves.  The Pokemon behind the player leaves none when it flies (sdk/follow.c); the
 * rest is the game's.
 *
 * Its picture (_InitTask): the game leaves the place, the hook and the hook's argument of the new one unset, and the
 * pictures' system calls a hook that is not 0.  The stack held 0 there on the DS; in the Vita's build it held a
 * number, and the game ended at the first step in Undella Town's sand.
 *
 * Its marks use the same pictures' system (sdk/follow_prints.c): told when the pictures are there (_InitResource), and
 * before they go (_DeleteResource).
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
 *   FIELD_EFFECT_GetObjectParam  0x021AC1AC  thumb  ov021
 *   FIELD_EFFECT_GetObjectPos    0x021AC1B8  thumb  ov021
 *   FIELD_EFFECT_DeleteObject  0x021AC154  thumb  ov021
 *   BILLBOARD_ACT_CreateEntries  0x02050340  arm
 *   FIELD_EFFECT_GetArcHandle  0x021ABE24  thumb  ov021
 *   G3D_SYSTEM_CreateResourceArcHandle  0x02046E24  arm
 *   FIELD_EFFECT_ApplyPaletteTable  0x021AC1F0  thumb  ov021
 *   BILLBOARD_ACT_CreateSlots  0x020500F0  arm
 *   BILLBOARD_ACT_DeleteSlots  0x02050278  arm
 *   gFootmarkResId     0x021D9B0C  data  a2
 */

typedef unsigned char u8;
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

typedef struct FootmarkTaskWork {
    FootmarkTaskHead head;
    u16 actId, seq, padSeq;
    short alpha;
    int frame;
} FootmarkTaskWork;

struct BbActSys;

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
extern void *FIELD_EFFECT_GetObjectParam(struct FieldEffectObj *obj);
extern void FIELD_EFFECT_GetObjectPos(struct FieldEffectObj *obj, VecFx32 *pos);
extern void FIELD_EFFECT_DeleteObject(struct FieldEffectObj *obj);
extern u16 BILLBOARD_ACT_CreateEntries(struct BbActSys *sys, u16 baseSlot, const BbActDesc *descs, u32 count, u32 mode);
extern int eidos_follow_feet(const void *mmdl, int (*at)[4], int max);          /* sdk/follow.c */

/* ... and BbActRec */
typedef struct BbActRec {
    void *resource;
    u8 format, sizeS, sizeT, paletteId;
    u32 kind;
} BbActRec;

extern u16 gFootmarkResId[26];
extern void *FIELD_EFFECT_GetArcHandle(void *sys);
extern void *G3D_SYSTEM_CreateResourceArcHandle(void *arc, u32 dataId);
extern void FIELD_EFFECT_ApplyPaletteTable(void *sys, void *model);
extern u16 BILLBOARD_ACT_CreateSlots(void *sys, const BbActRec *recs, u32 count);
extern void BILLBOARD_ACT_DeleteSlots(void *sys, u32 first, u32 count);
extern void eidos_prints_ready(void *sys, void *arc, void *effects, const u16 *pictures);       /* sdk/follow_prints.c */
extern void eidos_prints_gone(void);

void FLDEFF_FOOTMARK_InitResource(FootmarkEffectWork *effWork)
{
    void *arc = FIELD_EFFECT_GetArcHandle(effWork->fieldEffectCtrl);
    BbActRec rec;
    int i;

    rec.format = 2;
    rec.sizeS = 0x11;
    rec.sizeT = 0x10;
    rec.paletteId = 0x10;
    rec.kind = 1;
    for (i = 0; i < 26; i++) {
        rec.resource = G3D_SYSTEM_CreateResourceArcHandle(arc, gFootmarkResId[i]);
        FIELD_EFFECT_ApplyPaletteTable(effWork->fieldEffectCtrl, rec.resource);
        effWork->resIdx[i] = BILLBOARD_ACT_CreateSlots(effWork->bbActSys, &rec, 1);
    }
    eidos_prints_ready(effWork->bbActSys, arc, effWork->fieldEffectCtrl, gFootmarkResId);
}

void FLDEFF_FOOTMARK_DeleteResource(FootmarkEffectWork *effWork)
{
    int i;

    eidos_prints_gone();
    for (i = 0; i < 26; i++) {
        BILLBOARD_ACT_DeleteSlots(effWork->bbActSys, effWork->resIdx[i], 1);
    }
}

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

void FLDEFF_FOOTMARK_InitTask(struct FieldEffectObj *task, FootmarkTaskWork *work)
{
    BbActDesc desc;

    work->head = *(FootmarkTaskHead *)FIELD_EFFECT_GetObjectParam(task);
    work->alpha = 0x1f;
    desc.slot = work->head.effWork->resIdx[work->head.resNo];
    desc.width = 0x1000;
    desc.height = 0x1000;
    desc.layer = (u8)work->alpha;
    desc.pad07 = 0;
    desc.flags = 1;
    desc.color = 1;
    FIELD_EFFECT_GetObjectPos(task, &desc.pos);
    desc.hook = 0;
    desc.hookArg = 0;
    work->actId = BILLBOARD_ACT_CreateEntries((struct BbActSys *)work->head.effWork->bbActSys, 0, &desc, 1, 3);
    if (work->actId == 0xFFFF) {
        FIELD_EFFECT_DeleteObject(task);
    }
}
