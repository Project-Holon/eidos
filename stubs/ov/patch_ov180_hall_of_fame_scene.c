/*
 * patches: src/game/ov180/hall_of_fame_scene.c HALL_OF_FAME_DrawParticles HALL_OF_FAME_SetActorVisible HALL_OF_FAME_StateTrainerScene
 *
 * The Hall of Fame while the one-screen interface shows it (sdk/ui_hof.c,
 * bw_ui_hof_own); otherwise the three functions are the game's own.
 *
 * HALL_OF_FAME_DrawParticles.  A Pokemon's type effect runs over both DS
 * screens: HALL_OF_FAME_SetParticleCamera gives one screen an orthographic
 * window y -4..4 and the other y 6..14, both x -5.33..5.33, and the double
 * 3D display draws one of them a frame.  The one-screen interface shows
 * the effect through one camera, the same every frame, whose window it
 * gives (bw_ui_hof_view: as wide as the effect, cut to the window's shape
 * from the lower screen's foot up); the one-screen world widens the DS
 * frame's 4:3 to the window.
 *
 * HALL_OF_FAME_SetActorVisible.  The champion's two bands (the actors
 * HOF_ACTOR_RING_TOP and _BOTTOM) stay hidden: the style draws its own.
 * Their animation still runs (the scene waits for its end).
 *
 * HALL_OF_FAME_StateTrainerScene.  The champion scene's waits, in frames
 * (the game's on the DS, then the one-screen interface's):
 *   after the bands' words, before the party's parade     300   90
 *   before the first Pokemon glides in                    256   30
 *   a Pokemon standing                                    128  240
 *   between a Pokemon leaving and the next gliding in     128   48
 * After its 128 frames the game also lets the Pokemon stand until its
 * animation has ended (about 390 frames more) and stops the animation for
 * the glide out; the one-screen interface's Pokemon leaves when its 240
 * frames are over, its animation still playing (the interface draws it).
 * The rest is the game's, line for line (a wait ends when its counter has
 * reached the number, not only when it equals it: the two are the same
 * counting up from 0, and a change of layout during a wait cannot step
 * over the end).
 *
 * symbols:
 *   G3D_SYSTEM_DrawStart 0x02047964 arm
 *   G3D_SYSTEM_ApplyLookAt 0x020479D8 arm
 *   G3D_SYSTEM_DrawEnd 0x02047970 arm
 *   DOUBLE3DDISP_GetMode 0x0204EA38 arm
 *   PARTICLE_Main 0x02050BE8 arm
 *   DOUBLE3DDISP_SetDrawDone 0x0204EA4C arm
 *   PARTICLE_ReleaseCamera 0x02051758 arm
 *   PARTICLE_InitCamera 0x02051648 arm
 *   CLACT_SetActorDrawEnable  0x0204B3DC  arm
 *   WIPE_SYS_EndCheck 0x020221A4 thumb
 *   GFL_USE_IsBgmFading 0x02005E50 thumb
 *   GFL_USE_CancelChangeAndStopBgm 0x02005D28 thumb
 *   GFL_USE_PlaySeDefaultVolume 0x020061E4 thumb
 *   GFL_USE_FadeOutBgm 0x02005E30 thumb
 *   MCSS_ResetAnmStopFlag 0x02015E4C thumb
 *   KEY_GetTrg 0x020362DC arm
 *   TOUCHPANEL_GetTrg 0x02035C60 arm
 *   HALL_OF_FAME_BeginCountdown 0x021B7268 thumb ov180
 *   HALL_OF_FAME_BeginFadeOut 0x021B723C thumb ov180
 *   HALL_OF_FAME_MoveActorRelative 0x021B7438 thumb ov180
 *   HALL_OF_FAME_PlayActorAnim 0x021B7488 thumb ov180
 *   HALL_OF_FAME_IsActorAnimActive 0x021B74B4 thumb ov180
 *   HALL_OF_FAME_SetPlateEnabled 0x021B7C60 thumb ov180
 *   HALL_OF_FAME_SpawnSparkles 0x021B7F38 thumb ov180
 *   HALL_OF_FAME_AddMonSprite 0x021B692C thumb ov180
 *   HALL_OF_FAME_MoveMonSpriteX 0x021B699C thumb ov180
 *   HALL_OF_FAME_StartMonAnimCallback 0x021B69F8 thumb ov180
 *   HALL_OF_FAME_DeleteMonSprite 0x021B6984 thumb ov180
 */

typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;

#define HOF_ACTOR_COUNT 33
#define HOF_ACTOR_TRAINER_TOP 5
#define HOF_ACTOR_TRAINER_BOTTOM 6
#define HOF_ACTOR_RING_TOP 7
#define HOF_ACTOR_RING_BOTTOM 8

/* hall_of_fame_types.h: HallOfFameWork (the offsets are the DS ones;
 * pointers are four bytes in every build that runs the overlays) */
typedef struct HofWork {
    void *args;                     /* 0x0000 */
    void *vblankTask;               /* 0x0004 */
    int renderMode;                 /* 0x0008 */
    void *waveArcSet;               /* 0x000C */
    void *g3dUtil;                  /* 0x0010 */
    u8 reserved14[4];               /* 0x0014 */
    void *mcss;                     /* 0x0018 */
    void *monSprite;                /* 0x001C */
    void *camera;                   /* 0x0020 */
    int monAnimDone;                /* 0x0024 */
    void *monParticle;              /* 0x0028 */
    void *backdropParticle;         /* 0x002C */
    u8 particleWork[2 * 0x4800];    /* 0x0030 */
    void *fontMain;                 /* 0x9030 */
    void *fontSub;                  /* 0x9034 */
    void *msgData;                  /* 0x9038 */
    void *wordSet;                  /* 0x903C */
    void *strBuf;                   /* 0x9040 */
    void *clactUnit;                /* 0x9044 */
    void *actors[HOF_ACTOR_COUNT];  /* 0x9048 */
    u8 pad90CC[0x915D - 0x90CC];
    u8 monIndex;                    /* 0x915D */
    u8 monCount;                    /* 0x915E */
    u8 pad915F[0x9188 - 0x915F];
    int counter;                    /* 0x9188 */
    int state;                      /* 0x918C */
    int step;                       /* 0x9190 */
    int nextState;                  /* 0x9194 */
    int exiting;                    /* 0x9198 */
} HofWork;

_Static_assert(__builtin_offsetof(HofWork, actors) == 0x9048, "HofWork.actors");
_Static_assert(__builtin_offsetof(HofWork, monIndex) == 0x915D, "HofWork.monIndex");
_Static_assert(__builtin_offsetof(HofWork, counter) == 0x9188, "HofWork.counter");
_Static_assert(__builtin_offsetof(HofWork, exiting) == 0x9198, "HofWork.exiting");

/* particle_types.h ParticleCameraParams as HALL_OF_FAME_SetParticleCamera
 * fills it: projection 2 (orthographic), then the window's top, bottom,
 * left and right (fx32) */
typedef struct HofFieldCamera {
    int projType, top, bottom, left, right, nearZ, farZ, projScale;
} HofFieldCamera;

extern void G3D_SYSTEM_DrawStart(void);
extern void G3D_SYSTEM_ApplyLookAt(void);
extern void G3D_SYSTEM_DrawEnd(void);
extern int DOUBLE3DDISP_GetMode(void);
extern void PARTICLE_Main(void);
extern void DOUBLE3DDISP_SetDrawDone(void);
extern int PARTICLE_ReleaseCamera(void *sys);
extern void PARTICLE_InitCamera(void *sys, void *params, int angle, void *pos, void *target, void *up, int heapId);
extern void CLACT_SetActorDrawEnable(void *actor, int enable);
extern void HALL_OF_FAME_SetParticleCamera(void *work, void *particle, int mode);
extern u32 WIPE_SYS_EndCheck(void);
extern int GFL_USE_IsBgmFading(void);
extern void GFL_USE_CancelChangeAndStopBgm(void);
extern void GFL_USE_PlaySeDefaultVolume(u32 seqNo);
extern void GFL_USE_FadeOutBgm(u32 frames);
extern void MCSS_ResetAnmStopFlag(void *work);
extern u32 KEY_GetTrg(void);
extern int TOUCHPANEL_GetTrg(void);
extern int HALL_OF_FAME_BeginCountdown(HofWork *work, int frames);
extern int HALL_OF_FAME_BeginFadeOut(HofWork *work, int nextState, int duration);
extern void HALL_OF_FAME_MoveActorRelative(HofWork *work, int actor, int dx, int dy);
extern void HALL_OF_FAME_PlayActorAnim(HofWork *work, int actor, int seq);
extern int HALL_OF_FAME_IsActorAnimActive(HofWork *work, int actor);
extern void HALL_OF_FAME_SetPlateEnabled(HofWork *work, int plate, unsigned enabled);
extern void HALL_OF_FAME_SpawnSparkles(HofWork *work);
extern void HALL_OF_FAME_AddMonSprite(HofWork *work);
extern void HALL_OF_FAME_MoveMonSpriteX(HofWork *work, int step);
extern void HALL_OF_FAME_StartMonAnimCallback(HofWork *work);
extern void HALL_OF_FAME_DeleteMonSprite(HofWork *work);
extern int bw_ui_hof_own(void);
extern void bw_ui_hof_view(s32 *top, s32 *bottom, s32 *left, s32 *right);

void HALL_OF_FAME_SetActorVisible(HofWork *work, int actor, int visible);

static void field_camera(void *particle)
{
    HofFieldCamera cam;

    if (particle == 0) {
        return;
    }
    cam.projType = 2;
    bw_ui_hof_view(&cam.top, &cam.bottom, &cam.left, &cam.right);
    cam.nearZ = 0;
    cam.farZ = 2 << 21;
    cam.projScale = 0;
    PARTICLE_ReleaseCamera(particle);
    PARTICLE_InitCamera(particle, &cam, 0x2000, 0, 0, 0, 141);
}

void HALL_OF_FAME_DrawParticles(HofWork *work)
{
    G3D_SYSTEM_DrawStart();
    G3D_SYSTEM_ApplyLookAt();
    if (bw_ui_hof_own()) {
        field_camera(work->monParticle);
        field_camera(work->backdropParticle);
    } else if (DOUBLE3DDISP_GetMode() == 1) {
        HALL_OF_FAME_SetParticleCamera(work, work->monParticle, 1);
        HALL_OF_FAME_SetParticleCamera(work, work->backdropParticle, 1);
    } else {
        HALL_OF_FAME_SetParticleCamera(work, work->monParticle, 0);
        HALL_OF_FAME_SetParticleCamera(work, work->backdropParticle, 0);
    }
    PARTICLE_Main();
    G3D_SYSTEM_DrawEnd();
    DOUBLE3DDISP_SetDrawDone();
}

void HALL_OF_FAME_SetActorVisible(HofWork *work, int actor, int visible)
{
    void *obj = work->actors[actor];

    if ((actor == HOF_ACTOR_RING_TOP || actor == HOF_ACTOR_RING_BOTTOM) && bw_ui_hof_own()) {
        visible = 0;
    }
    if (obj) {
        CLACT_SetActorDrawEnable(obj, visible);
    }
}

int HALL_OF_FAME_StateTrainerScene(HofWork *work)
{
    int own = bw_ui_hof_own();
    int ready;

    if (work->exiting == 1 && WIPE_SYS_EndCheck() == 1 && GFL_USE_IsBgmFading() == 0) {
        GFL_USE_CancelChangeAndStopBgm();
        return 9;
    }
    switch (work->step) {
    case 0:
        ++work->step;
        return HALL_OF_FAME_BeginCountdown(work, 32);
    case 1:
        GFL_USE_PlaySeDefaultVolume(0x79D);
        ++work->step;
        break;
    case 2:
        if (work->counter != 51) {
            HALL_OF_FAME_MoveActorRelative(work, HOF_ACTOR_TRAINER_TOP, 0, 8);
            HALL_OF_FAME_MoveActorRelative(work, HOF_ACTOR_TRAINER_BOTTOM, 0, 8);
            ++work->counter;
        } else {
            GFL_USE_PlaySeDefaultVolume(0x57A);
            ++work->step;
            return HALL_OF_FAME_BeginCountdown(work, 32);
        }
        break;
    case 3:
        HALL_OF_FAME_SetActorVisible(work, HOF_ACTOR_RING_TOP, 1);
        HALL_OF_FAME_SetActorVisible(work, HOF_ACTOR_RING_BOTTOM, 1);
        HALL_OF_FAME_PlayActorAnim(work, HOF_ACTOR_RING_TOP, 2);
        HALL_OF_FAME_PlayActorAnim(work, HOF_ACTOR_RING_BOTTOM, 2);
        ++work->step;
        break;
    case 4:
        if (HALL_OF_FAME_IsActorAnimActive(work, HOF_ACTOR_RING_TOP) == 0) {
            GFL_USE_PlaySeDefaultVolume(0x79E);
            ++work->step;
            return HALL_OF_FAME_BeginCountdown(work, 16);
        }
        break;
    case 5:
        HALL_OF_FAME_SetPlateEnabled(work, 3, 1);
        ++work->step;
        return HALL_OF_FAME_BeginCountdown(work, 32);
    case 6:
        HALL_OF_FAME_SetPlateEnabled(work, 2, 1);
        ++work->step;
        break;
    case 7:
        if (work->counter >= (own ? 90 : 300)) {
            work->counter = 0;
            ++work->step;
        } else
            ++work->counter;
        break;
    case 8:
        ready = 0;
        if (work->monIndex == 0) {
            if (work->counter >= (own ? 30 : 256))
                ready = 1;
        } else {
            if (work->counter >= (own ? 48 : 128))
                ready = 1;
        }
        if (ready == 1) {
            HALL_OF_FAME_AddMonSprite(work);
            work->counter = 0;
            ++work->step;
        } else
            ++work->counter;
        break;
    case 9:
        if (work->counter != 20) {
            HALL_OF_FAME_MoveMonSpriteX(work, -8);
            ++work->counter;
        } else {
            MCSS_ResetAnmStopFlag(work->monSprite);
            work->counter = 0;
            ++work->step;
        }
        break;
    case 10:
        if (work->counter < (own ? 240 : 128))
            ++work->counter;
        else {
            HALL_OF_FAME_StartMonAnimCallback(work);
            work->counter = 0;
            ++work->step;
        }
        break;
    case 11:
        if (work->monAnimDone != 0 || own) {
            if (work->counter != 24) {
                HALL_OF_FAME_MoveMonSpriteX(work, -8);
                ++work->counter;
            } else {
                HALL_OF_FAME_DeleteMonSprite(work);
                work->counter = 0;
                ++work->monIndex;
                if (work->monIndex == work->monCount)
                    work->monIndex = 0;
                work->step = 8;
            }
        }
        break;
    }
    if (work->step >= 6)
        HALL_OF_FAME_SpawnSparkles(work);
    if (work->step >= 8 && work->exiting == 0 && ((KEY_GetTrg() & 3) != 0 || TOUCHPANEL_GetTrg() == 1)) {
        work->exiting = 1;
        GFL_USE_FadeOutBgm(220);
        HALL_OF_FAME_BeginFadeOut(work, 9, 188);
    }
    return 8;
}
