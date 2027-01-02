/*
 * patches: src/game/ov094/btlv_effect.c BTLV_EFFECT_Main
 * keeps declarations
 *
 * A battle's tick: its update, then its 3D.  With a frame rate set the 3D is
 * drawn between this tick and the next instead, once for each picture of the
 * display (sdk/field_time.c), and the steps the update has made are shown on
 * their way.  Without one both run here, in the game's order (its two reads
 * of the 3D status register, which nothing uses, are left out).
 *
 * The battle's rules run after the update in the same tick, and what they do
 * to a sprite is for the next update: a Pokemon about to be sent out is added
 * there, and the next update hides it before it is ever drawn.  So a picture
 * between two ticks shows the sprites the last update left in sight, and no
 * others.
 *
 * symbols:
 *   BTLV_CAMERA_UpdateMove  0x021F6ED4  thumb  ov094
 *   BTLV_CLACT_Draw  0x02201AF0  thumb  ov094
 *   BTLV_EFFECT_UpdateIntroInput  0x021F903C  thumb  ov094
 *   BTLV_EFFVM_Main  0x021F9478  thumb  ov094
 *   BTLV_FIELD_Draw  0x021F6DD4  thumb  ov094
 *   BTLV_FIELD_UpdateAnims  0x021F6D5C  thumb  ov094
 *   BTLV_GAUGE_FlashTaskMain  0x02206EB4  thumb  ov094
 *   BTLV_MCSS_Draw  0x021FEE9C  thumb  ov094
 *   BTLV_MCSS_Update  0x021FEBAC  thumb  ov094
 *   BTLV_STAGE_DrawLayers  0x021F69B0  thumb  ov094
 *   BTLV_STAGE_UpdateLayerAnims  0x021F6934  thumb  ov094
 *   G3D_CAMERA_Reset  0x02048AD0  arm
 *   G3D_SYSTEM_ApplyLookAt  0x020479D8  arm
 *   G3D_SYSTEM_DrawEnd  0x02047970  arm
 *   G3D_SYSTEM_DrawStart  0x02047964  arm
 *   PARTICLE_CountSystems  0x02051504  arm
 *   TCB_Main  0x02030D28  arm
 *   gBtlvEff     0x0220AF20  data   a4
 */

typedef unsigned int u32;

struct G3dCamera;
struct BtlvCamera { void *owner; struct G3dCamera *camera; };           /* src/game/ov094/btlv_camera_shared_types.h, its start */
typedef struct EidosBattleGame {        /* sdk/field_time.h */
    int (*here)(void *battle);
    void (*view)(void);
    void (*draw)(void);
} EidosBattleGame;

extern char *gBtlvEff;          /* BtlvEffectWork (src/game/ov094/btlv_effect_shared_types.h) */
enum { OWNER = 0x000, EFFVM = 0x188, MCSS = 0x190, STAGE = 0x194, FIELD = 0x198, CAMERA = 0x19C, CLACT = 0x1A0, GAUGE = 0x1A4, VMACTIVE = 0x1E8 };
#define WORK(type, at) (*(type **)(gBtlvEff + (at)))
enum { G3DCAMERA_EYE = 0x20, PLACE = 9 };        /* its eye, the way up and its target (src/game/arm9/g3d_camera.c) */

int BTLV_EFFVM_Main(void *vm);
void BTLV_EFFECT_UpdateIntroInput(void);
void TCB_Main(void *system);
void BTLV_MCSS_Update(void *mcss);
void BTLV_STAGE_UpdateLayerAnims(void *stage);
void BTLV_FIELD_UpdateAnims(void *field);
void BTLV_CAMERA_UpdateMove(void *camera);
void BTLV_GAUGE_FlashTaskMain(void *gauge);
void BTLV_CLACT_Draw(void *clact);
void G3D_CAMERA_Reset(struct G3dCamera *camera);
void G3D_SYSTEM_DrawStart(void);
void G3D_SYSTEM_ApplyLookAt(void);
void BTLV_STAGE_DrawLayers(void *stage);
void BTLV_FIELD_Draw(void *field);
void BTLV_MCSS_Draw(void *mcss);
int PARTICLE_CountSystems(void);
void G3D_SYSTEM_DrawEnd(void);

extern void eidos_battle_update_begin(void *battle, const EidosBattleGame *game);       /* sdk/field_time.c */
extern int eidos_battle_update_end(void *battle);
extern void eidos_field_particles(void);
extern int bw_preview_ticks(void);                 /* sdk/preview.h */
extern int bw_preview_ticked(void);
extern int bw_preview_new(void);
extern void bw_preview_drawn(int ticks);
extern void bw_snd_render(short *out, u32 n);                           /* the sound driver, sdk/snd.h */
int PARTICLE_DrawAllSystems(void);
int PARTICLE_UpdateAllSystems(void);
void NNS_GfdDoVramTransfer(void);
void GFL_USE_RunMainTasks(void);
void GFL_USE_UpdateSound(void);

static int shown[PLACE];        /* what the view was last made from */

/* The sprites (McssSys, McssWork: src/game/arm9/mcss.c) the last update left
 * in sight. */
enum { MCSS_SYSTEM = 0x04, SYS_COUNT = 0x10, SYS_WORKS = 0x14, WORK_FLAGS = 0x140, VANISH = 0x800, LOADED = 0x2000, SPRITES_MAX = 32 };
static char *in_sight[SPRITES_MAX];     /* by their place in the system; 0: not drawn */

static char **sprites(int *count)
{
    char *system = *(char **)(WORK(char, MCSS) + MCSS_SYSTEM);
    int n = *(int *)(system + SYS_COUNT);

    *count = n < SPRITES_MAX ? n : SPRITES_MAX;
    return *(char ***)(system + SYS_WORKS);
}

static void sight_take(void)
{
    int i, count;
    char **work = sprites(&count);

    for (i = 0; i < count; i++) {
        in_sight[i] = work[i] != 0 && (*(u32 *)(work[i] + WORK_FLAGS) & (VANISH | LOADED)) == LOADED ? work[i] : 0;
    }
}

/* The game's own draw, with the sprites as the last update left them. */
static void sprites_draw(void)
{
    u32 was[SPRITES_MAX];
    int i, count;
    char **work = sprites(&count);

    for (i = 0; i < count; i++) {
        if (work[i] != 0) {
            u32 *flags = (u32 *)(work[i] + WORK_FLAGS);

            was[i] = *flags & VANISH;
            *flags = (*flags & ~(u32)VANISH) | (in_sight[i] == work[i] ? 0 : VANISH);
        }
    }
    BTLV_MCSS_Draw(WORK(void, MCSS));
    for (i = 0; i < count; i++) {
        if (work[i] != 0) {
            u32 *flags = (u32 *)(work[i] + WORK_FLAGS);

            *flags = (*flags & ~(u32)VANISH) | was[i];
        }
    }
}

static const int *place(void)
{
    return (const int *)((char *)WORK(struct BtlvCamera, CAMERA)->camera + G3DCAMERA_EYE);
}

static int here(void *battle)
{
    return battle != 0 && battle == (void *)gBtlvEff;
}

/* The camera's view, made again when its place is another one. */
static void view(void)
{
    const int *at = place();
    int i, other = 0;

    for (i = 0; i < PLACE; i++) {
        other |= at[i] != shown[i];
        shown[i] = at[i];
    }
    if (other) {
        G3D_CAMERA_Reset(WORK(struct BtlvCamera, CAMERA)->camera);
    }
}

static void draw(void)
{
    G3D_SYSTEM_DrawStart();
    G3D_SYSTEM_ApplyLookAt();
    BTLV_STAGE_DrawLayers(WORK(void, STAGE));
    BTLV_FIELD_Draw(WORK(void, FIELD));
    sprites_draw();
    if (PARTICLE_CountSystems() != 0) {
        eidos_field_particles();        /* (PARTICLE_Main: a picture between two ticks does not move them) */
    }
    G3D_SYSTEM_DrawEnd();
}

static const EidosBattleGame s_game = { here, view, draw };

static void update(void)
{
    const int *at;
    int i;

    *(int *)(gBtlvEff + VMACTIVE) = BTLV_EFFVM_Main(WORK(void, EFFVM));
    BTLV_EFFECT_UpdateIntroInput();
    TCB_Main(WORK(void, OWNER));
    BTLV_MCSS_Update(WORK(void, MCSS));
    BTLV_STAGE_UpdateLayerAnims(WORK(void, STAGE));
    BTLV_FIELD_UpdateAnims(WORK(void, FIELD));
    BTLV_CAMERA_UpdateMove(WORK(void, CAMERA));
    BTLV_GAUGE_FlashTaskMain(WORK(void, GAUGE));
    BTLV_CLACT_Draw(WORK(void, CLACT));
    at = place();
    for (i = 0; i < PLACE; i++) {
        shown[i] = at[i];
    }
    sight_take();
}

/*
 * --preview-serve (sdk/preview.h): as many ticks as it asks for, none while
 * it is paused, then one picture.  The particles move at a tick's start here
 * (PARTICLE_Main draws them and then moves them, which comes to the same), so
 * that a picture drawn again shows them where they were.  Between two ticks
 * of one frame come the tasks a frame's end runs: the textures and the
 * palettes an animation has loaded go to video memory there.
 */
static void preview(int ticks)
{
    int i;

    if (bw_preview_new()) {
        for (i = 0; i < PLACE; i++) {
            shown[i] = place()[i];
        }
        sight_take();
    }
    for (i = 0; i < ticks; i++) {
        if (i > 0) {
            NNS_GfdDoVramTransfer();
            GFL_USE_RunMainTasks();
            GFL_USE_UpdateSound();
            bw_snd_render(0, 548);              /* (a tick's share at BW_AUDIO_RATE: a wait for a sound ends where it would) */
        }
        PARTICLE_UpdateAllSystems();
        update();
        if (!bw_preview_ticked()) {
            i++;
            break;
        }
    }
    G3D_SYSTEM_DrawStart();
    G3D_SYSTEM_ApplyLookAt();
    BTLV_STAGE_DrawLayers(WORK(void, STAGE));
    BTLV_FIELD_Draw(WORK(void, FIELD));
    sprites_draw();
    PARTICLE_DrawAllSystems();
    G3D_SYSTEM_DrawEnd();
    bw_preview_drawn(i);
}

void BTLV_EFFECT_Main(void)
{
    if (gBtlvEff == 0) {
        return;
    }
    if (bw_preview_ticks() >= 0) {
        preview(bw_preview_ticks());
        return;
    }
    eidos_battle_update_begin(gBtlvEff, &s_game);
    update();
    if (!eidos_battle_update_end(gBtlvEff)) {
        draw();
    }
}
