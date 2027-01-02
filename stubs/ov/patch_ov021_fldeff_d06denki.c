/*
 * patches: src/game/ov021/fldeff_d06denki.c FLDEFF_D06DENKI_SparkDraw
 *
 * The spark of the electric floating rocks moves its animation on in its
 * draw and ends with it.  As with patch_ov021_fldeff_hide.c: that is done by
 * the first of the draws an update of the field has, the others draw what it
 * left.  The effect goes away in the next update, so its last picture stands
 * until then.
 *
 * symbols:
 *   FIELD_EFFECT_GetObjectPos  0x021AC1B8  thumb  ov021
 *   G3D_SYSTEM_SetObjectAnimeFrame  0x0204784C  arm
 *   G3D_SYSTEM_IncObjectAnimeFrame  0x020478B8  arm
 *   G3D_SYSTEM_GetObjectAnimeFrame  0x02047828  arm
 *   G3D_SYSTEM_DrawObjectCulling  0x02047AC8  arm
 *   MTX_Identity33_  0x0207ADC4  arm
 *   sD06DenkiSparkDrawStatus  0x021DABCC  data
 */

typedef unsigned short u16;
typedef unsigned int u32;

typedef struct VecFx32 {
    int x, y, z;
} VecFx32;

typedef struct G3dObjectStatus {
    VecFx32 trans;
    VecFx32 scale;
    int rotate[9];
} G3dObjectStatus;

/* D06DenkiRes and D06DenkiSparkWork of src/game/ov021/fldeff_d06denki.c. */
typedef struct D06DenkiRes {
    void *fieldEffect;
    void *model[4];
    void *anime[5];
    void *sparkAnime;
    void *sparkRender;
    void *sparkObject;           /* 0x30 */
} D06DenkiRes;

typedef struct D06DenkiSparkWork {
    D06DenkiRes *res;
    int animeFrame;
    u32 state;
} D06DenkiSparkWork;

#define SPARK_PLAYING 0
#define SPARK_FINISHED 1
#define SPARK_ANIME_STEP 0x1000

extern G3dObjectStatus sD06DenkiSparkDrawStatus;
extern void FIELD_EFFECT_GetObjectPos(void *effect, VecFx32 *pos);
extern void G3D_SYSTEM_SetObjectAnimeFrame(void *object, u16 animeIdx, int *frame);
extern int  G3D_SYSTEM_IncObjectAnimeFrame(void *object, u16 animeIdx, int step);
extern int  G3D_SYSTEM_GetObjectAnimeFrame(void *object, u16 animeIdx, int *frame);
extern void G3D_SYSTEM_DrawObjectCulling(void *object, G3dObjectStatus *status);
extern void MTX_Identity33_(int *m);
extern int  eidos_field_draw_counts(void);      /* sdk/field_time.c */

void FLDEFF_D06DENKI_SparkDraw(void *effect, D06DenkiSparkWork *work)
{
    const int counts = eidos_field_draw_counts();
    G3dObjectStatus status;
    void *object;

    if (counts && work->state != SPARK_PLAYING) {
        return;
    }
    status = sD06DenkiSparkDrawStatus;
    object = work->res->sparkObject;
    G3D_SYSTEM_SetObjectAnimeFrame(object, 0, &work->animeFrame);
    if (counts) {
        if (G3D_SYSTEM_IncObjectAnimeFrame(object, 0, SPARK_ANIME_STEP) == 0) {
            work->state = SPARK_FINISHED;
        }
        if (G3D_SYSTEM_GetObjectAnimeFrame(object, 0, &work->animeFrame) == 0) {
            work->state = SPARK_FINISHED;
        }
    }
    MTX_Identity33_(status.rotate);
    FIELD_EFFECT_GetObjectPos(effect, &status.trans);
    G3D_SYSTEM_DrawObjectCulling(object, &status);
}
