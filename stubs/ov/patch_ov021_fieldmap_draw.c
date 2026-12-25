/*
 * patches: src/game/ov021/fieldmap.c FIELDMAP_Draw3dNormal FIELDMAP_DrawStart FIELDMAP_DrawEnd
 * keeps declarations
 *
 * The field's 3D draw.  The port says what each part of it is and gives the
 * camera (sdk/field_sun.c), for the shadows of the sun and the moon.  The
 * same things are drawn in the same order as by the game's function, and
 * with the shadows off the calls do nothing.
 *
 * The game draws one half of a picture in each of the two ticks of the
 * field's update.  With a frame rate set (sdk/field_time.c) the halves leave
 * it to the pictures made between the ticks, which draw both.
 *
 * symbols:
 *   FIELD_G3D_MAPPER_Draw  0x0218CC64  thumb  ov021
 *   FIELD_MSGBG_DrawTalkSys  0x0219047C  thumb  ov021
 *   FIELDSKILL_MAPEFF_Apply  0x021C7FB4  thumb  ov021
 *   MIi_CpuCopyFast  0x02082B0C  arm
 *   NNS_G3dGlbFlush  0x0206A854  arm
 *   NNS_G3dGeFlushBuffer  0x0206DB80  arm
 *   FIELD_EFFECT_Draw  0x021ABE0C  thumb  ov021
 *   FIELD_G3DOBJ_DrawAll  0x021C64E0  thumb  ov021
 *   BILLBOARD_ACT_Draw  0x02050790  arm
 *   UNION_EFF_Draw  0x0217F928  thumb  ov019
 *   FIELD_SUBPROC_MGR_RunDraw  0x021BB954  thumb  ov021
 *   WEATHER_Draw  0x021A1B38  thumb  ov021
 *   FLD_EXP_OBJ_Draw  0x021BE4F8  thumb  ov021
 *   FLD3D_CI_DrawEffect  0x021C1C4C  thumb  ov021
 *   G3D_SYSTEM_DrawStart  0x02047964  arm
 *   G3D_SYSTEM_ApplyLookAt  0x020479D8  arm
 *   G3D_SYSTEM_DrawEnd  0x02047970  arm
 *   sDrawStartFuncs  0x021D35D8  data
 *   sDrawEndFuncs  0x021D35B4  data
 *   FLDMMDL_SysSearchUseMmdl  0x0216DD1C  thumb  ov010
 *   FLDMMDL_GetObjCodeParam  0x0216E3C4  thumb  ov010
 *   FLDMMDL_CallDrawGetProc  0x0216D7A8  thumb  ov010
 *   BILLBOARD_CalcImageFrameRange  0x0204F344  arm
 *   G3D_SYSTEM_GetTexDataAddr  0x020473D8  arm
 *   g_DefaultProjectionMtx  0x02148B54  data
 *   SCREENTEX_CameraState  0x02148BCC  data
 *
 * The game's own records
 * ----------------------
 *
 * FieldMap (src/game/ov021/fieldmap_types.h) by the offsets of the members
 * read here (they are 32-bit words on the DS and in the 32-bit program).
 */

typedef unsigned int u32;
typedef int fx32;
typedef struct MtxFx44 { fx32 m[4][4]; } MtxFx44;
typedef struct G3dGlobalState { unsigned char otherState[0x7C]; u32 flag; } G3dGlobalState;

struct FieldMap;
struct Mmdl;

/* The billboards of the people, as src/game/arm9/billboard_types.h and billboard_act.c have them. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef struct Image {
    void *handle; u16 texWidth, texHeight; u8 cellWidth, cellHeight, cellColumns, cellRows;
    u32 vramAddr, plttAddr, texFmt, sizeS, sizeT, texKey, plttKey;
} Image;
typedef struct Elem {
    u16 imageIndex : 14, facingMode : 2;
    u16 reserved02;
    fx32 pos[3];
    u16 cell;
    short scaleX, scaleY;
    u16 rotZ;
    u16 alpha : 5, polyId : 4, visible : 1, flipS : 1, flipT : 1, light : 4;
    u16 reserved1a;
} Elem;
typedef struct Board { u16 heapId, reserved02; Image *images; Elem *elems; u16 imageCount, elemCount; } Board;
typedef struct Cmd { u16 frame : 14, flipX : 1, flipY : 1; u16 arg; } Cmd;
typedef struct Slot { u16 boardId, pad02; void *payload; } Slot;
typedef struct Entry {
    u32 elemId;
    u16 slotIndex, pad06;
    Cmd **cmdLists;
    u16 listCount, listIndex, cursor, waitFrames, loopCount, pad16;
    u32 enabled;
    u16 lastCommand, pad1E;
    void *hook, *hookArg;
} Entry;
typedef struct Act {
    u16 heapId, pad02;
    Board *board;
    void *uploadFn;
    Slot *slots;
    u16 slotCount, pad12;
    void *slotPool;
    Entry *entries;
    u16 entryCount, pad1E;
} Act;
typedef struct ObjCodeParam { u16 code; u8 drawType, drawProcNo; } ObjCodeParam;
#define ELEM_FREE 0x3FFF
#define CMD_CONTROL 0x3FFC              /* the frames from here on are commands */
#define CMD_LOOP 0x3FFD                 /* ... and the only one a list goes on after */
#define DRAW_BILLBOARD 1

extern int FLDMMDL_SysSearchUseMmdl(const void *sys, struct Mmdl **out, u32 *iter);
extern ObjCodeParam *FLDMMDL_GetObjCodeParam(struct Mmdl *mmdl);
extern int FLDMMDL_CallDrawGetProc(struct Mmdl *mmdl, u32 kind);
extern void BILLBOARD_CalcImageFrameRange(void *board, u32 image, int frame, int *offset, int *size, u8 cells);
extern void *G3D_SYSTEM_GetTexDataAddr(void *res);

enum {
    FM_WEATHER = 0x020, FM_MSGBG = 0x028, FM_EXPOBJ = 0x034, FM_MMDLSYS = 0x038, FM_MAPPER = 0x048, FM_EFFECT = 0x094, FM_UNIONEFF = 0x098,
    FM_MAPEFF = 0x0A0, FM_CAMERA = 0x0A4, FM_LIGHT = 0x0A8, FM_BBD_MMDL = 0x0B0, FM_BBD_EFFECT = 0x0B4,
    FM_BBD_GROUND = 0x0B8, FM_MAPFUNC = 0x0BC, FM_PROJ_OFFSET = 0x104, FM_FLD3DCI = 0x124, FM_DRAWMODE = 0x12C, FM_G3DOBJ = 0x130
};
#define FM(at) (*(void **)((char *)fieldMap + (at)))

extern MtxFx44 g_DefaultProjectionMtx;
extern G3dGlobalState SCREENTEX_CameraState;

extern void FIELD_MSGBG_DrawTalkSys(void *msgBg);
extern void FIELD_G3D_MAPPER_Draw(void *mapper, void *camera, int pass);
extern void FIELDSKILL_MAPEFF_Apply(void *mapEff);
extern void MIi_CpuCopyFast(const void *src, void *dst, u32 size);
extern void NNS_G3dGlbFlush(void);
extern void NNS_G3dGeFlushBuffer(void);
extern void FIELD_EFFECT_Draw(void *effect);
extern void FIELD_G3DOBJ_DrawAll(void *ctrl);
extern void BILLBOARD_ACT_Draw(void *act, void *camera, void *light);
extern void UNION_EFF_Draw(void *unionEff);
extern void FIELD_SUBPROC_MGR_RunDraw(void *mgr);
extern void WEATHER_Draw(void *weather);
extern void FLD_EXP_OBJ_Draw(void *expObj);
extern void FLD3D_CI_DrawEffect(void *ci);

/* sdk/field_sun.c; the tags are G3D_TAG_* (engine/g3d/g3d.h) */
extern void eidos_sun_begin(void *fieldMap);
extern void eidos_sun_camera(void);
extern void eidos_sun_tag(u32 tag);
extern int eidos_sun_sides(void);
extern void eidos_sun_side(u32 nth, u32 flip, const u8 *texels, u32 fmt, int s, int t, u32 w, u32 h);
enum { TAG_NONE = 0, TAG_MAP = 1, TAG_OBJECT = 2, TAG_BOARD = 3, TAG_GROUND = 4, TAG_EFFECT = 5 };

extern void G3D_SYSTEM_DrawStart(void);
extern void G3D_SYSTEM_ApplyLookAt(void);
extern void G3D_SYSTEM_DrawEnd(void);
typedef void (*DrawFunc)(struct FieldMap *fieldMap);
extern DrawFunc sDrawStartFuncs[];
extern DrawFunc sDrawEndFuncs[];

/* sdk/field_time.c */
extern int eidos_field_draw_start(void *fieldMap, int normal);
extern int eidos_field_draw_end(void *fieldMap);
extern void eidos_field_draw_leave(void);
extern void eidos_field_particles(void);
extern void eidos_field_drawn(void *fieldMap);

static void shift_projection(const MtxFx44 *saved, fx32 offset)
{
    MtxFx44 proj = *saved;

    proj.m[3][2] += (fx32)(((long long)proj.m[2][2] * offset + 0x800) >> 12);
    MIi_CpuCopyFast(&proj, &g_DefaultProjectionMtx, 0x40);
    SCREENTEX_CameraState.flag &= ~0x50u;
    NNS_G3dGlbFlush();
}

/* How many of a person's animations come in fours, one to a side (up, down, left, right), by how the game draws them
 * (FLDMMDL_GetDrawProcList; src/game/ov021/fldmmdl_draw.c): the list is the animation times four, plus the side. */
static u32 lists_with_sides(u32 drawProc, u32 lists)
{
    switch (drawProc) {
    case 1: case 2: case 3: case 4: case 5: case 10: case 11: case 13: case 14: case 15:
        return lists & ~3u;
    case 9: case 19:                    /* FLDMMDL_DRAW_DrawWalkAnime: from animation 10 on they have one side */
        return lists < 40 ? lists & ~3u : 40;
    default:
        return 0;
    }
}

/* Step n of a list, 0: the list ends before it. */
static const Cmd *step_of(const Cmd *list, u32 n)
{
    u32 i;

    for (i = 0; list != 0 && i < n; i++) {
        if (list[i].frame >= CMD_CONTROL && list[i].frame != CMD_LOOP) {
            return 0;
        }
    }
    return list != 0 && list[n].frame < CMD_CONTROL ? &list[n] : 0;
}

/* Each person's picture from the side, at the step of the walk they are drawn at: the drawn one and this make the body
 * that casts their shadow. */
static void body_sides(struct FieldMap *fieldMap)
{
    /* one drawn from the back, the front, the left, the right, seen from the picture's right */
    static const u8 k_seen[4] = { 3, 2, 0, 1 };
    const Act *act = (const Act *)FM(FM_BBD_MMDL);
    struct Mmdl *mmdl;
    u32 iter = 0;

    if (!eidos_sun_sides() || act == 0 || FM(FM_MMDLSYS) == 0) {
        return;
    }
    while (FLDMMDL_SysSearchUseMmdl(FM(FM_MMDLSYS), &mmdl, &iter)) {
        const ObjCodeParam *param = FLDMMDL_GetObjCodeParam(mmdl);
        const Entry *entry;
        const Elem *elem;
        const Image *image;
        const Cmd *cmd;
        const u8 *texels = 0;
        u32 id, i, nth = 0, s = 0, t = 0;

        if (param->drawType != DRAW_BILLBOARD || (id = (u32)FLDMMDL_CallDrawGetProc(mmdl, 0)) >= act->entryCount) {
            continue;
        }
        entry = &act->entries[id];
        if (entry->elemId >= act->board->elemCount || entry->cmdLists == 0
            || entry->listIndex >= lists_with_sides(param->drawProcNo, entry->listCount)) {
            continue;
        }
        elem = &act->board->elems[entry->elemId];
        if (elem->imageIndex == ELEM_FREE || !elem->visible) {
            continue;
        }
        cmd = step_of(entry->cmdLists[(entry->listIndex & ~3u) | k_seen[entry->listIndex & 3u]],
                      entry->cursor > 0 ? entry->cursor - 1u : 0u);
        if (cmd == 0) {
            continue;
        }
        for (i = 0; i <= entry->elemId; i++) {  /* (as BILLBOARD_Draw goes over them) */
            nth += act->board->elems[i].imageIndex != ELEM_FREE && act->board->elems[i].visible;
        }
        image = &act->board->images[elem->imageIndex];
        if (act->slots[entry->slotIndex].payload != 0) {
            int offset = 0, size;

            BILLBOARD_CalcImageFrameRange(act->board, elem->imageIndex, cmd->frame, &offset, &size, 0);
            texels = (const u8 *)G3D_SYSTEM_GetTexDataAddr(act->slots[entry->slotIndex].payload) + offset;
        } else {
            s = (u32)(cmd->frame % image->cellColumns) * image->cellWidth;
            t = (u32)(cmd->frame / image->cellColumns) * image->cellHeight;
        }
        eidos_sun_side(nth, (u32)(cmd->flipX | cmd->flipY << 1), texels, image->texFmt, (int)s, (int)t, image->cellWidth,
                       image->cellHeight);
    }
}

void FIELDMAP_Draw3dNormal(struct FieldMap *fieldMap)
{
    const fx32 offset = *(const fx32 *)((char *)fieldMap + FM_PROJ_OFFSET);
    MtxFx44 savedProj;

    eidos_sun_begin(fieldMap);
    if (FM(FM_MSGBG) != 0) {
        FIELD_MSGBG_DrawTalkSys(FM(FM_MSGBG));
    }
    eidos_sun_tag(TAG_MAP);
    FIELD_G3D_MAPPER_Draw(FM(FM_MAPPER), FM(FM_CAMERA), 1);
    eidos_sun_tag(TAG_NONE);
    FIELDSKILL_MAPEFF_Apply(FM(FM_MAPEFF));
    savedProj = g_DefaultProjectionMtx;
    shift_projection(&savedProj, offset);
    NNS_G3dGeFlushBuffer();
    eidos_sun_camera();
    eidos_sun_tag(TAG_EFFECT);
    FIELD_EFFECT_Draw(FM(FM_EFFECT));
    eidos_sun_tag(TAG_OBJECT);
    FIELD_G3DOBJ_DrawAll(FM(FM_G3DOBJ));
    body_sides(fieldMap);
    eidos_sun_tag(TAG_BOARD);
    BILLBOARD_ACT_Draw(FM(FM_BBD_MMDL), FM(FM_CAMERA), FM(FM_LIGHT));
    eidos_sun_tag(TAG_GROUND);
    BILLBOARD_ACT_Draw(FM(FM_BBD_GROUND), FM(FM_CAMERA), FM(FM_LIGHT));
    eidos_sun_tag(TAG_NONE);
    if (FM(FM_UNIONEFF) != 0) {
        UNION_EFF_Draw(FM(FM_UNIONEFF));
    }
    shift_projection(&savedProj, offset / 2);
    NNS_G3dGeFlushBuffer();
    eidos_sun_tag(TAG_EFFECT);
    BILLBOARD_ACT_Draw(FM(FM_BBD_EFFECT), FM(FM_CAMERA), FM(FM_LIGHT));
    eidos_sun_tag(TAG_NONE);
    MIi_CpuCopyFast(&savedProj, &g_DefaultProjectionMtx, 0x40);
    SCREENTEX_CameraState.flag &= ~0x50u;
    NNS_G3dGlbFlush();
    FIELD_SUBPROC_MGR_RunDraw(FM(FM_MAPFUNC));
    WEATHER_Draw(FM(FM_WEATHER));
    FLD_EXP_OBJ_Draw(FM(FM_EXPOBJ));
    eidos_field_particles();
    FLD3D_CI_DrawEffect(FM(FM_FLD3DCI));
    eidos_field_drawn(fieldMap);
}

static int draw_mode(const struct FieldMap *fieldMap)
{
    return *(const int *)((const char *)fieldMap + FM_DRAWMODE);
}

static void draw_start(struct FieldMap *fieldMap, int mode)
{
    G3D_SYSTEM_DrawStart();
    G3D_SYSTEM_ApplyLookAt();
    if (sDrawStartFuncs[mode] != 0) {
        sDrawStartFuncs[mode](fieldMap);
    }
}

void FIELDMAP_DrawStart(struct FieldMap *fieldMap)
{
    const int mode = draw_mode(fieldMap);

    if (!eidos_field_draw_start(fieldMap, mode == 0)) {
        draw_start(fieldMap, mode);
    }
}

void FIELDMAP_DrawEnd(struct FieldMap *fieldMap)
{
    const int mode = draw_mode(fieldMap);

    const int left = eidos_field_draw_end(fieldMap);

    if (left != 0) {
        if (mode == 0 && left == 1) {
            return;
        }
        /* the first half now: both belong to this tick, or the field changed its way of drawing since */
        eidos_field_draw_leave();
        draw_start(fieldMap, 0);
    }
    sDrawEndFuncs[mode](fieldMap);
    G3D_SYSTEM_DrawEnd();
}
