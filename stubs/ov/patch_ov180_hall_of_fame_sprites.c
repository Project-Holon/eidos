/*
 * patches: src/game/ov180/hall_of_fame_sprites.c HALL_OF_FAME_CreateTrainerSceneObjects HALL_OF_FAME_SpawnSparkles HALL_OF_FAME_SetPlateEnabled
 *
 * The Hall of Fame's champion scene while the one-screen interface shows
 * it (sdk/ui_hof.c, bw_ui_hof_own); otherwise the three functions are the
 * game's own, line for line.
 *
 * The scene's sprites live on two surfaces (gHallOfFameRendererSetup):
 * surface 0, the main engine's (the lower screen: the trainer where it
 * stands, the two bands, the sparkles), at (0, 0), 256 x 192; surface 1,
 * the sub engine's (the upper screen the trainer falls through), at
 * (0, 512).  The one-screen interface lays the scene out on a stage wider
 * than the DS screen (bw_ui_hof_stage: its corner in the lower screen's
 * coordinates and its size), so:
 *
 *   HALL_OF_FAME_CreateTrainerSceneObjects gives surface 0 the stage's
 *   size (the game's own culling then keeps what is on the stage) and
 *   makes the trainer at its place on the stage: a sprite's position is
 *   its surface's own, so the DS place (88, 104 once it has landed) less
 *   the stage's corner.  A sprite's OAM position is then its place on the
 *   stage (OAM x up to 447, past the DS screen's 255: the interface reads
 *   the OAM, engine/g2d g2d_hw_objs_at_dsmem).
 *
 *   HALL_OF_FAME_SpawnSparkles scatters the sparkles over the stage, not
 *   over the DS screen's 256 x 216 (192 rows of the lower screen and the
 *   foot of the upper one).
 *
 *   HALL_OF_FAME_SetPlateEnabled keeps the text of the two bands off: the
 *   style draws its own bands (the band actors: the scene patch).
 *
 * symbols:
 *   CLACT_CreateRenderer 0x0204B034 arm
 *   CLACT_SetRendererCulling 0x0204B0F4 arm
 *   CLACT_SetUnitRenderer 0x0204B258 arm
 *   ARC_TOOL_CreateHandle 0x020490F4 arm
 *   ARC_TOOL_DeleteHandle 0x02049238 arm
 *   CLACT_RegisterCharacter 0x0204A6C8 arm
 *   CLACT_RegisterPalette 0x0204ABF0 arm
 *   CLACT_RegisterCellAnim 0x0204AF28 arm
 *   MYSTATUS_GetSex 0x02008550 thumb
 *   POKEGRA_OpenTrainerHandle 0x0202DA04 thumb
 *   POKEGRA_RegisterTrainerCgr 0x0202DA48 thumb
 *   POKEGRA_RegisterTrainerPalette 0x0202DA18 thumb
 *   POKEGRA_RegisterTrainerCellAnim 0x0202DA6C thumb
 *   BMP_OAM_SetEnabled 0x02025774 thumb
 *   GFL_USE_GetRandom  0x020056EC  thumb
 *   HALL_OF_FAME_CreateActorFromTemplate 0x021B75A4 thumb ov180
 *   HALL_OF_FAME_SetActorVisible 0x021B746C thumb ov180
 *   HALL_OF_FAME_IsActorAnimActive  0x021B74B4  thumb ov180
 *   HALL_OF_FAME_DeleteActor  0x021B75E8  thumb ov180
 *   HALL_OF_FAME_PlayActorAnim  0x021B7488  thumb ov180
 *   gHallOfFameRendererSetup 0x021B82B4 data a4
 *   gHallOfFameRingTopTemplate 0x021B8204 data a4
 *   gHallOfFameRingBottomTemplate 0x021B81EC data a4
 *   gHallOfFameTrainerTopTemplate 0x021B824C data a4
 *   gHallOfFameTrainerBottomTemplate 0x021B8264 data a4
 *   gHallOfFameSparkleTemplateA  0x021B821C  data  a4
 *   gHallOfFameSparkleTemplateB  0x021B8234  data  ov180
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;
typedef int s32;

#define HOF_HEAP_ID 141
#define HOF_ACTOR_COUNT 33
#define HOF_ACTOR_TRAINER_TOP 5
#define HOF_ACTOR_TRAINER_BOTTOM 6
#define HOF_ACTOR_RING_TOP 7
#define HOF_ACTOR_RING_BOTTOM 8
#define HOF_ACTOR_SPARKLE_FIRST 9

/* hall_of_fame_types.h (the offsets are the DS ones; pointers are four
 * bytes in every build that runs the overlays) */
typedef struct HofArgs {
    void *party;                    /* 0x00 */
    void *myStatus;                 /* 0x04 */
    void *playTime;                 /* 0x08 */
} HofArgs;

typedef struct HofTextPlate {
    void *oam;                      /* 0x00 */
    void *bmp;                      /* 0x04 */
} HofTextPlate;

typedef struct HofActorTemplate {
    s16 x;                          /* 0x00 */
    s16 y;                          /* 0x02 */
    u32 depth;                      /* 0x04 */
    int charIndex;                  /* 0x08 */
    int paletteIndex;               /* 0x0C */
    int cellAnimIndex;              /* 0x10 */
    u16 animSeq;                    /* 0x14 */
    u16 surface;                    /* 0x16 (aletheia's `priority`: the renderer's surface the actor is on) */
} HofActorTemplate;

/* clact.c SurfaceInit */
typedef struct HofSurfaceInit {
    s16 x, y, w, h;
    u32 type;
    u32 extraFuncSel;
} HofSurfaceInit;

typedef struct HofRendererSetup {
    HofSurfaceInit surface[2];
} HofRendererSetup;

typedef struct HofWork {
    HofArgs *args;                  /* 0x0000 */
    u8 pad0004[0x9044 - 0x0004];
    void *clactUnit;                /* 0x9044 */
    void *actors[HOF_ACTOR_COUNT];  /* 0x9048 */
    int charIds[6];                 /* 0x90CC */
    int paletteIds[7];              /* 0x90E4 */
    int cellAnimIds[6];             /* 0x9100 */
    void *renderer;                 /* 0x9118 */
    void *oamSys;                   /* 0x911C */
    HofTextPlate plates[4];         /* 0x9120 */
} HofWork;

extern void *CLACT_CreateRenderer(const void *inits, u32 count, u32 heapId);
extern void CLACT_SetRendererCulling(void *renderer, int enable);
extern void CLACT_SetUnitRenderer(void *unit, void *renderer);
extern void *ARC_TOOL_CreateHandle(u32 archiveId, unsigned int heapId);
extern void ARC_TOOL_DeleteHandle(void *handle);
extern s32 CLACT_RegisterCharacter(void *archive, u32 fileIdx, u32 compressed, u32 vramMode, u16 heapId);
extern s32 CLACT_RegisterPalette(void *archive, u32 fileIdx, u32 vramMode, u32 vramOffset, u16 heapId);
extern s32 CLACT_RegisterCellAnim(void *archive, u32 cellFileIdx, u32 animFileIdx, u32 heapId);
extern u32 MYSTATUS_GetSex(const void *myStatus);
extern void *POKEGRA_OpenTrainerHandle(u32 heapId);
extern s32 POKEGRA_RegisterTrainerCgr(void *handle, u32 trType, u32 drawType, u32 heapId);
extern s32 POKEGRA_RegisterTrainerPalette(void *handle, u32 trType, u32 drawType, u32 palOffset, u16 heapId);
extern s32 POKEGRA_RegisterTrainerCellAnim(u32 unusedArg, u32 mapping, u32 drawType, u16 heapId);
extern void BMP_OAM_SetEnabled(void *bmpOam, u32 enabled);
extern u32 GFL_USE_GetRandom(u32 range);

extern void *HALL_OF_FAME_CreateActorFromTemplate(HofWork *work, const HofActorTemplate *tmpl);
extern void HALL_OF_FAME_SetActorVisible(HofWork *work, int actor, int visible);
extern int HALL_OF_FAME_IsActorAnimActive(HofWork *work, int actor);
extern void HALL_OF_FAME_DeleteActor(HofWork *work, int actor);
extern void HALL_OF_FAME_PlayActorAnim(HofWork *work, int actor, int seq);
extern void HALL_OF_FAME_LoadUiResources(HofWork *work);
extern void HALL_OF_FAME_CreateTrainerPlates(HofWork *work);

extern const HofRendererSetup gHallOfFameRendererSetup;
extern const HofActorTemplate gHallOfFameRingTopTemplate, gHallOfFameRingBottomTemplate;
extern const HofActorTemplate gHallOfFameTrainerTopTemplate, gHallOfFameTrainerBottomTemplate;
extern const HofActorTemplate gHallOfFameSparkleTemplateA, gHallOfFameSparkleTemplateB;

extern int bw_ui_hof_own(void);
extern void bw_ui_hof_stage(s32 *x0, s32 *y0, s32 *w, s32 *h);

/* The stage in force for the scene's sprites: set when its renderer is
 * made (the surface keeps that rectangle until the scene ends). */
static int g_staged;
static s32 g_x0, g_y0, g_w, g_h;

void HALL_OF_FAME_CreateTrainerSceneObjects(HofWork *work)
{
    HofRendererSetup setup;
    void *handle;
    int trainerGender;

    HALL_OF_FAME_LoadUiResources(work);
    setup = gHallOfFameRendererSetup;
    g_staged = bw_ui_hof_own();
    if (g_staged) {
        bw_ui_hof_stage(&g_x0, &g_y0, &g_w, &g_h);
        setup.surface[0].w = (s16)g_w;
        setup.surface[0].h = (s16)g_h;
    }
    work->renderer = CLACT_CreateRenderer(&setup, 2, HOF_HEAP_ID);
    CLACT_SetRendererCulling(work->renderer, 1);
    CLACT_SetUnitRenderer(work->clactUnit, work->renderer);
    work->actors[HOF_ACTOR_RING_TOP] = HALL_OF_FAME_CreateActorFromTemplate(work, &gHallOfFameRingTopTemplate);
    work->actors[HOF_ACTOR_RING_BOTTOM] = HALL_OF_FAME_CreateActorFromTemplate(work, &gHallOfFameRingBottomTemplate);
    HALL_OF_FAME_SetActorVisible(work, HOF_ACTOR_RING_TOP, 0);
    HALL_OF_FAME_SetActorVisible(work, HOF_ACTOR_RING_BOTTOM, 0);
    handle = ARC_TOOL_CreateHandle(216, 0x808d);
    work->charIds[5] = CLACT_RegisterCharacter(handle, 25, 0, 1, HOF_HEAP_ID);
    work->paletteIds[6] = CLACT_RegisterPalette(handle, 3, 1, 0, HOF_HEAP_ID);
    work->cellAnimIds[5] = CLACT_RegisterCellAnim(handle, 27, 33, HOF_HEAP_ID);
    ARC_TOOL_DeleteHandle(handle);
    trainerGender = 1;
    if (!MYSTATUS_GetSex(work->args->myStatus)) {
        trainerGender = 0;
    }
    handle = POKEGRA_OpenTrainerHandle(0x808d);
    work->charIds[3] = POKEGRA_RegisterTrainerCgr(handle, (u32)trainerGender, 0, HOF_HEAP_ID);
    work->paletteIds[4] = POKEGRA_RegisterTrainerPalette(handle, (u32)trainerGender, 0, 192, HOF_HEAP_ID);
    work->cellAnimIds[3] = POKEGRA_RegisterTrainerCellAnim((u32)trainerGender, 2, 0, HOF_HEAP_ID);
    work->charIds[4] = POKEGRA_RegisterTrainerCgr(handle, (u32)trainerGender, 1, HOF_HEAP_ID);
    work->paletteIds[5] = POKEGRA_RegisterTrainerPalette(handle, (u32)trainerGender, 1, 96, HOF_HEAP_ID);
    work->cellAnimIds[4] = POKEGRA_RegisterTrainerCellAnim((u32)trainerGender, 0, 1, HOF_HEAP_ID);
    ARC_TOOL_DeleteHandle(handle);
    if (g_staged) {
        HofActorTemplate local = gHallOfFameTrainerTopTemplate;     /* (the one on surface 0, the lower screen's) */

        local.x = (s16)(local.x - g_x0);
        local.y = (s16)(local.y - g_y0);
        work->actors[HOF_ACTOR_TRAINER_TOP] = HALL_OF_FAME_CreateActorFromTemplate(work, &local);
    } else {
        work->actors[HOF_ACTOR_TRAINER_TOP] = HALL_OF_FAME_CreateActorFromTemplate(work, &gHallOfFameTrainerTopTemplate);
    }
    work->actors[HOF_ACTOR_TRAINER_BOTTOM] = HALL_OF_FAME_CreateActorFromTemplate(work, &gHallOfFameTrainerBottomTemplate);
    HALL_OF_FAME_CreateTrainerPlates(work);
}

void HALL_OF_FAME_SpawnSparkles(HofWork *work)
{
    s16 x;
    u16 i;
    u16 n;

    for (i = HOF_ACTOR_SPARKLE_FIRST; i < HOF_ACTOR_COUNT; i++) {
        if (work->actors[i] != 0) {
            if (HALL_OF_FAME_IsActorAnimActive(work, i) != 1) {
                HALL_OF_FAME_DeleteActor(work, i);
            }
        }
    }

    n = (u16)GFL_USE_GetRandom(4);
    if (n >= 2) {
        return;
    }

    for (i = HOF_ACTOR_SPARKLE_FIRST; i < HOF_ACTOR_COUNT; i++) {
        if (work->actors[i] == 0) {
            int y;
            HofActorTemplate local;

            if (g_staged) {
                /* over the stage (the game: 256 across; 216 down, the last
                 * 24 of them on the upper screen) */
                local = gHallOfFameSparkleTemplateA;
                local.x = (s16)GFL_USE_GetRandom((u32)g_w);
                local.y = (s16)GFL_USE_GetRandom((u32)g_h);
            } else {
                x = (s16)GFL_USE_GetRandom(0x100);
                y = (s16)GFL_USE_GetRandom(0xd8);

                if (y < 0xc0) {
                    local = gHallOfFameSparkleTemplateA;
                    local.x = x;
                    local.y = (s16)y;
                } else {
                    local = gHallOfFameSparkleTemplateB;
                    local.x = x;
                    local.y = (s16)(y - 0x18);
                }
            }
            work->actors[i] = HALL_OF_FAME_CreateActorFromTemplate(work, &local);
            HALL_OF_FAME_PlayActorAnim(work, i, n + 4);
            return;
        }
    }
}

void HALL_OF_FAME_SetPlateEnabled(HofWork *work, int plate, unsigned enabled)
{
    if (g_staged && (plate == 2 || plate == 3)) {
        enabled = 0;        /* the champion's bands: the style's own text */
    }
    BMP_OAM_SetEnabled(work->plates[plate].oam, enabled);
}
