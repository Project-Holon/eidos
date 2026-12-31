/*
 * patches: src/game/ov021/fldeff_splash.c FLDEFF_SPLASH_AddBoard FLDEFF_SPLASH_InitBoardObj
 * keeps declarations
 *
 * The splash of a step in the marsh.  That of the Pokemon behind the player as in patch_ov021_fldeff_splash.c: where it
 * is drawn, one for each part of its feet, none when it flies.
 *
 * symbols:
 *   FIELD_EFFECT_GetObjectParam  0x021AC1AC  thumb  ov021
 *   FIELD_EFFECT_GetResource  0x021ABEA0  thumb  ov021
 *   FIELD_EFFECT_AddObject  0x021ABFA8  thumb  ov021
 *   FIELD_EFFECT_DeleteObject  0x021AC154  thumb  ov021
 *   BILLBOARD_ACT_CreateEntries  0x02050340  arm
 *   BILLBOARD_ACT_SetEntryCommands  0x02050804  arm
 *   BILLBOARD_ACT_SetEntryList  0x0205082C  arm
 *   BILLBOARD_ACT_SetEntryEnabled  0x020507F0  arm
 *   FLDMMDL_GetPos  0x0216D88C  thumb  ov010
 *   gSplashBoardObjFuncs     0x021DAA2C  data  ov021
 *   gSplashBoardCommands     0x021DE478  data  a4
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Mmdl;
struct FieldEffectSys;
struct FieldEffectObj;
struct BbActSys;
struct BbActCmd;

typedef struct VecFx32 { int x, y, z; } VecFx32;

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

/* src/game/ov021/fldeff_splash.c's */
typedef struct SplashBoardRes {
    struct FieldEffectSys *sys;
    struct BbActSys *actSys;
    u16 imageIdx;
} SplashBoardRes;

typedef struct SplashBoardParam {
    SplashBoardRes *res;
    struct Mmdl *mmdl;
} SplashBoardParam;

typedef struct SplashBoardWork {
    SplashBoardParam param;
    u16 entryId;
} SplashBoardWork;

enum { MARSH_RESOURCE = 8, MARSH_PARTS = 8 };

extern char gSplashBoardObjFuncs[];
extern u8 gSplashBoardCommands[];
extern void *FIELD_EFFECT_GetObjectParam(struct FieldEffectObj *obj);
extern void *FIELD_EFFECT_GetResource(struct FieldEffectSys *sys, u32 id);
extern struct FieldEffectObj *FIELD_EFFECT_AddObject(struct FieldEffectSys *sys, const void *funcs, const VecFx32 *pos, u32 mode, void *param, u32 priority);
extern void FIELD_EFFECT_DeleteObject(struct FieldEffectObj *obj);
extern u16 BILLBOARD_ACT_CreateEntries(struct BbActSys *sys, u16 baseSlot, const BbActDesc *descs, u32 count, u32 mode);
extern void BILLBOARD_ACT_SetEntryCommands(struct BbActSys *sys, int entryIndex, struct BbActCmd **cmdLists, u16 listCount);
extern void BILLBOARD_ACT_SetEntryList(struct BbActSys *sys, int entryIndex, u32 listIndex);
extern void BILLBOARD_ACT_SetEntryEnabled(struct BbActSys *sys, int entryIndex, u32 enabled);
extern void FLDMMDL_GetPos(struct Mmdl *mmdl, VecFx32 *pos);

/* sdk/follow.c */
extern int eidos_follow_feet(const void *mmdl, int (*at)[4], int max);
extern void eidos_follow_shift(const int *at);
extern const int *eidos_follow_shifted(void);

void FLDEFF_SPLASH_AddBoard(struct FieldEffectSys *sys, struct Mmdl *mmdl)
{
    SplashBoardParam param;
    int at[MARSH_PARTS][4], n = eidos_follow_feet(mmdl, at, MARSH_PARTS), i;

    param.res = (SplashBoardRes *)FIELD_EFFECT_GetResource(sys, MARSH_RESOURCE);
    param.mmdl = mmdl;
    if (n < 0) {
        FIELD_EFFECT_AddObject(sys, gSplashBoardObjFuncs, 0, 0, &param, 0);
        return;
    }
    for (i = 0; i < n; i++) {
        eidos_follow_shift(at[i]);
        FIELD_EFFECT_AddObject(sys, gSplashBoardObjFuncs, 0, 0, &param, 0);     /* (it runs the function below) */
    }
    eidos_follow_shift(0);
}

void FLDEFF_SPLASH_InitBoardObj(struct FieldEffectObj *obj, SplashBoardWork *work)
{
    const int *shift = eidos_follow_shifted();
    struct BbActSys *actSys;
    BbActDesc desc;
    VecFx32 pos;

    work->param = *(SplashBoardParam *)FIELD_EFFECT_GetObjectParam(obj);
    FLDMMDL_GetPos(work->param.mmdl, &pos);
    actSys = work->param.res->actSys;
    desc.slot = work->param.res->imageIdx;
    desc.width = (short)shift[3];
    desc.height = (short)shift[3];
    desc.layer = 0x1f;
    desc.pad07 = 0;
    desc.flags = 1;
    desc.color = 1;
    desc.pos.x = pos.x + shift[0];
    desc.pos.y = pos.y - 0xE000 + shift[1];
    desc.pos.z = pos.z - 0xA000 + shift[2];
    desc.hook = 0;
    desc.hookArg = work;
    work->entryId = BILLBOARD_ACT_CreateEntries(actSys, 0, &desc, 1, 3);
    if (work->entryId == 0xFFFF) {
        FIELD_EFFECT_DeleteObject(obj);
        return;
    }
    BILLBOARD_ACT_SetEntryCommands(actSys, work->entryId, (struct BbActCmd **)gSplashBoardCommands, 1);
    BILLBOARD_ACT_SetEntryList(actSys, work->entryId, 0);
    BILLBOARD_ACT_SetEntryEnabled(actSys, work->entryId, 1);
}
