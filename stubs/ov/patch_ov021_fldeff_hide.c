/*
 * patches: src/game/ov021/fldeff_hide.c FLDEFF_HIDE_Draw
 *
 * What a hidden person hides under (leaves, snow, sand) opens in the draw of
 * the effect: the game's function moves its animation on and notes its end.
 * The field can be drawn more than once for each of its updates
 * (sdk/field_time.c), so the animation goes on in the first of those draws
 * alone.  The others draw what that one left.
 *
 * symbols:
 *   FIELD_EFFECT_GetObjectPos  0x021AC1B8  thumb  ov021
 *   FIELD_G3DOBJ_SetAnimeFrame  0x021C6744  thumb  ov021
 *   FIELD_G3DOBJ_IncAnimeFrame  0x021C6694  thumb  ov021
 *   FIELD_G3DOBJ_GetAnimeFrame  0x021C67A8  thumb  ov021
 *   FIELD_G3DOBJ_SetObjectTrans  0x021C6664  thumb  ov021
 *   FIELD_G3DOBJ_DrawObject  0x021C67F4  thumb  ov021
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct VecFx32 {
    int x, y, z;
} VecFx32;

/* HideWork of src/game/ov021/fldeff_hide.c, up to the members read here. */
typedef struct HideWork {
    void *res;
    void *g3dObjSys;
    void *mmdl;
    u32 kind;
    u8 mmdlInfo[8];
    u16 objId;                  /* 0x18 */
    u16 endRequested;
    u16 finished;               /* 0x1C */
    u16 pad1E;
    int animeFrame;             /* 0x20 */
} HideWork;

#define HIDE_ANIME_STEP 0x1000

extern void FIELD_EFFECT_GetObjectPos(void *effect, VecFx32 *pos);
extern void FIELD_G3DOBJ_SetAnimeFrame(void *ctrl, int objIdx, int animeIdx, int frame);
extern int  FIELD_G3DOBJ_IncAnimeFrame(void *ctrl, int objIdx, int speed);
extern int  FIELD_G3DOBJ_GetAnimeFrame(void *ctrl, int objIdx, int animeIdx);
extern void FIELD_G3DOBJ_SetObjectTrans(void *ctrl, int objIdx, VecFx32 *pos);
extern void FIELD_G3DOBJ_DrawObject(void *ctrl, int objIdx);
extern int  eidos_field_draw_counts(void);      /* sdk/field_time.c */

void FLDEFF_HIDE_Draw(void *effect, HideWork *work)
{
    VecFx32 pos;

    FIELD_G3DOBJ_SetAnimeFrame(work->g3dObjSys, work->objId, 0, work->animeFrame);
    if (work->endRequested == 1 && work->finished == 0 && eidos_field_draw_counts()) {
        if (FIELD_G3DOBJ_IncAnimeFrame(work->g3dObjSys, work->objId, HIDE_ANIME_STEP) == 0) {
            work->finished = 1;
        }
        work->animeFrame = FIELD_G3DOBJ_GetAnimeFrame(work->g3dObjSys, work->objId, 0);
    }
    FIELD_EFFECT_GetObjectPos(effect, &pos);
    FIELD_G3DOBJ_SetObjectTrans(work->g3dObjSys, work->objId, &pos);
    FIELD_G3DOBJ_DrawObject(work->g3dObjSys, work->objId);
}
