/*
 * patches: src/game/ov162/startmenu.c STARTMENU_TitleDemoMain STARTMENU_ClearGraphics STARTMENU_MenuMain STARTMENU_MenuExit STARTMENU_BuildRowList
 * keeps declarations
 *
 * With one screen the title's 3D scene goes on behind the title menu.  The
 * game frees it before the menu; here the menu makes its own of the same
 * parts (STARTMENU_Demo3d*), at the part of the camera's way the title
 * repeats, and draws it each frame.  The game's memory has no room for it
 * beside the menu (950 KB free, the title's heap has 1152), so its heap
 * stands in the port's own memory while the menu is open.
 *
 * The menu's pictures on the main screen are not shown with one screen
 * (engine/ui/title/menu.c draws the menu), so their two memory banks hold
 * the scene's textures instead, and what the game writes there goes nowhere,
 * as on the DS.
 *
 * The row of the Wi-Fi settings opens the port's settings instead
 * (games/bw2/settings_proc.c), as in Black, and MIC TEST is left out: there
 * is no microphone.  With two screens nothing changes there.
 *
 * Several saves (sdk/save_slots.h), as in Black: left and right on CONTINUE
 * show the next one, and NEW GAME takes a free slot.
 *
 * START leads from the title into that menu without a black picture, and B
 * back (games/bw2/ui/sets/title/title.c counts the way, the stages are
 * there).  The title keeps its close-up with the cry.  In place of the fade
 * after it the menu's scene takes over the camera and the models as they
 * stood, and the camera goes back to the whole view, which is the title's
 * and the menu's alike.  So on the way back the camera stays, and the title
 * begins at the first frame of that view.
 *
 * symbols:
 *   BG_SYS_ClearGraphicsMemory  0x02046BE0  thumb
 *   BG_SYS_SetVramBanks  0x02046C40  thumb
 *   TCBL_Main  0x0203A7F4  thumb
 *   CLACT_DrawSystem  0x0204B794  thumb
 *   G3D_SYSTEM_Init  0x02048D28  thumb
 *   G3D_SYSTEM_Exit  0x02048F44  thumb
 *   GFL_HEAP_RegisterBlockHeap  0x0203A178  thumb
 *   GFL_HEAP_DeleteChecked  0x0203A1D0  thumb
 *   GFL_HEAP_GetTotalFreeSizeChecked  0x0203A2A8  thumb
 *   ICA_ANIME_GetFrame  0x02015CCC  thumb
 *   ICA_ANIME_SetFrame  0x02015CAC  thumb
 *   G3D_SYSTEM_GetObjectAnimeFrame  0x020499CC  thumb
 *   G3D_SYSTEM_SetObjectAnimeFrame  0x020499E4  thumb
 *   G3D_UTIL_GetUnitObjIdx  0x0204A5A8  thumb
 *   G3D_UTIL_GetObject  0x0204A5C0  thumb
 *   SND_STRM_Update  0x0200703C  thumb
 *   SND_STRM_Play  0x02007054  thumb
 *   SND_STRM_Stop  0x02007090  thumb
 *   SND_STRM_IsPlaying  0x020070A4  thumb
 *   SND_STRM_FadeStop  0x020070C0  thumb
 *   FADE_Start  0x0204E060  thumb
 *   FADE_IsActive  0x0204E0E0  thumb
 *   PM_VOICE_IsSlotActive  0x02006C40  thumb
 *   MISC_GetKeyNotice  0x0200CA74  thumb  arm9
 *   gTitleDemoAnimCounts  0x021A1480  data
 *   d_x21BD60C  0x021A16C8  data
 *   d_x21DF538  0x021BE328  data
 *   d_x2213C4C  0x021FCF84  data
 *   d_x209DEF0  0x0208FE08  data  arm9
 *   d_x21D77AC  0x021BD2CC  data
 *   d_x2184904  0x0217D6E4  data
 *   d_x21BD66C  0x021A172C  data
 *   d_x21BDA00  0x021A1AE0  data
 *   gMbCommProcData  0x021A42B8  data
 *   gTitleDemoProcData  0x021A1614  data
 *   gUnovaLinkProcData  0x021C8B64  data
 *   gStartMenuStateTable  0x021A16F8  data
 *   PROCSYS_FreeProcWork  0x0203AB10  thumb  arm9
 *   PROCSYS_ReplaceGlobal  0x0203A954  thumb  arm9
 *   GAME_BEACON_RegisterClearCallback  0x0202D6A8  thumb  arm9
 *   GFL_HEAP_Alloc  0x0203A1FC  thumb  arm9
 *   MI_CpuFill8  0x020787A8  arm  arm9
 *   KEY_GetTrg  0x0203DEFC  thumb  arm9
 *   KEY_INFO_GetFromSave  0x020104A4  thumb  arm9
 *   GFL_USE_PlaySeDefaultVolume  0x02006254  thumb  arm9
 *   PRINTSYS_QUE_Main  0x02021A3C  thumb  arm9
 *   PRINTSYS_QUE_IsFinished  0x02021C0C  thumb  arm9
 *   PRINTSYS_QUE_IsExistTarget  0x02021C1C  thumb  arm9
 *   BMP_WIN_GetBmp  0x020484F4  thumb  arm9
 *   BMP_WIN_TransferChars  0x02048244  thumb  arm9
 *   BMP_WIN_ClearScreen  0x020484B4  thumb  arm9
 *   MISC_GetSlotState  0x0200CA50  thumb  arm9
 *   SAVE_CONTROL_HasFlashSave  0x02007468  thumb  arm9
 *   PRINTSYS_PrintQueColor  0x02021C7C  thumb  arm9
 *   BG_SYS_MarkTileDirty  0x02045B7C  thumb  arm9
 *   BG_SYS_ChangeScroll  0x02045E1C  thumb  arm9
 *   BMP_WIN_Create  0x020480C0  thumb  arm9
 *   BMP_WIN_MakeScreen  0x0204826C  thumb  arm9
 *   STRBUF_Create  0x02048530  thumb  arm9
 *   STRBUF_Delete  0x02048564  thumb  arm9
 *   STRBUF_SetStringN  0x02048658  thumb  arm9
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct DispVram;
struct TcblSystem;

/* ica_anime_shared_types.h, as far as it is used here: all frames are in memory (ICA_ANIME_CreateFull) */
typedef struct IcaAnime {
    u32 head[4];
    int frame;              /* 0x10 */
    int bufTopFrame;        /* 0x14 */
    int bufFrameNum;        /* 0x18 */
    int (*trans)[3];        /* 0x1C */
    int (*rot)[3];          /* 0x20: degrees */
} IcaAnime;

/* startmenu_types.h: the menu's work, as far as it is used here */
typedef struct StartMenuWork StartMenuWork;
struct StartMenuWork;

typedef struct TitleDemo3d {
    void *renderer;         /* 0x00 */
    u16 modelId;            /* 0x04 */
    u16 pad06;
    void *lightSet;         /* 0x08 */
    struct IcaAnime *anime; /* 0x0C */
    u32 *camera;            /* 0x10: mode, top, bottom, left, right, near, ... (g3d_camera.c) */
} TitleDemo3d;

typedef struct TitleDemoWork {
    u16 state;              /* 0x00 */
    u16 heapId;             /* 0x02 */
    u32 result;             /* 0x04: 0 button pressed, 1 timed out, 2 and 3 key codes */
    u32 capture[3];         /* 0x08 */
    u32 logo[11];           /* 0x14 */
    TitleDemo3d demo3d;     /* 0x40 */
    u32 sprites[14];        /* 0x54 */
    u32 frameCount;         /* 0x8C */
    u32 voice;              /* 0x90 */
    u32 phase;              /* 0x94 */
    u32 vblankCount;        /* 0x98 */
} TitleDemoWork;

#define SCENE_HEAP  0x16        /* the title's own, free by now */
#define SCENE_BYTES 0x120000
#define SCENE_FROM  7300        /* STARTMENU_TitleDemoUpdateTimer's way round */
#define SCENE_TO    7780
#define VIEW_FROM   30          /* the title's camera has come to its place, which is the menu's too */
#define STATE_SETUP 0
#define STATE_CLOSE 1           /* STARTMENU_StateWaitStart: the menu's parts go */
#define STATE_DONE  13
#define STATE_WAIT_PRINT 4
#define STATE_SELECT 5

typedef struct Banks {
    u32 mainBg, mainBgExt, subBg, subBgExt, mainObj, mainObjExt, subObj, subObjExt, tex, texPltt, mainMap, subMap;
} Banks;

void BG_SYS_ClearGraphicsMemory(u32 keepBanks);
void BG_SYS_SetVramBanks(const struct DispVram *banks);
void TCBL_Main(struct TcblSystem *system);
void CLACT_DrawSystem(void);
void G3D_SYSTEM_Init(u32 texMode, u32 texSize, u32 plttMode, u32 plttSize, u16 bufSize, int heap, void (*setUp)(void));
void G3D_SYSTEM_Exit(void);
void GFL_HEAP_RegisterBlockHeap(void *block, u32 size, u32 heap);
void GFL_HEAP_DeleteChecked(u32 heap);
u32 GFL_HEAP_GetTotalFreeSizeChecked(u32 heap);
u32 ICA_ANIME_GetFrame(struct IcaAnime *anime);
void STARTMENU_Demo3dInit(TitleDemo3d *demo3d, u32 heap);
void STARTMENU_Demo3dStep(TitleDemo3d *demo3d, int unused);
void STARTMENU_Demo3dUpdate(TitleDemo3d *demo3d, int unused);
void STARTMENU_Demo3dDelete(TitleDemo3d *demo3d);
void STARTMENU_Demo3dSetFrame(TitleDemo3d *demo3d, int frame);
void ICA_ANIME_SetFrame(struct IcaAnime *anime, int frame);
int G3D_SYSTEM_GetObjectAnimeFrame(void *object, u32 anime, int *frame);
int G3D_SYSTEM_SetObjectAnimeFrame(void *object, u16 anime, const int *frame);
u16 G3D_UTIL_GetUnitObjIdx(void *util, u16 unit);
void *G3D_UTIL_GetObject(void *util, u16 object);
extern const int gTitleDemoAnimCounts[];

void SND_STRM_Update(void);
void SND_STRM_Play(u32 pause);
void SND_STRM_Stop(void);
int SND_STRM_IsPlaying(void);
void SND_STRM_FadeStop(int frames);
void FADE_Start(int mode, int from, int to, int wait);
int FADE_IsActive(void);
int PM_VOICE_IsSlotActive(u32 slot);
void STARTMENU_ResetDisplayState(void);
void STARTMENU_SetupDisplayBanks(void);
void STARTMENU_CaptureInit(void *capture, u32 heap);
void STARTMENU_CaptureDelete(void *capture);
void STARTMENU_LogoInit(void *logo, u32 heap);
void STARTMENU_LogoDelete(void *logo);
void STARTMENU_SpritesInit(void *sprites, u32 heap);
void STARTMENU_SpritesDelete(void *sprites);
void STARTMENU_TitleDemoUpdateParts(TitleDemoWork *work);
void STARTMENU_TitleDemoCheckInput(TitleDemoWork *work);
void STARTMENU_TitleDemoUpdateTimer(TitleDemoWork *work);
int STARTMENU_RefreshSaveStatus(StartMenuWork *work);
int MISC_GetKeyNotice(void *unlock);

extern char d_x21BD60C[];
extern int (*gStartMenuStateTable[])(StartMenuWork *work);

struct Proc;
struct ProcData;

void PROCSYS_FreeProcWork(struct Proc *proc);
void PROCSYS_ReplaceGlobal(u32 overlay, const struct ProcData *data, void *arg);
void GAME_BEACON_RegisterClearCallback(void);
void *GFL_HEAP_Alloc(u32 heap, u32 size, u32 clear, const char *file, u32 line);
void MI_CpuFill8(void *to, u8 value, u32 size);
int MISC_GetSlotState(void *save, u32 slot);
int SAVE_CONTROL_HasFlashSave(void *save);
void STARTMENU_ReplaceWithBattleFlagProcNoSave(void);
void STARTMENU_ReplaceWithBattleFlagProcWithSave(void);
void STARTMENU_ChangeToIntroProc(void);

u32 KEY_GetTrg(void);
void *KEY_INFO_GetFromSave(void *save);
void GFL_USE_PlaySeDefaultVolume(u32 se);
void PRINTSYS_QUE_Main(void *que);
int PRINTSYS_QUE_IsFinished(void *que);
int PRINTSYS_QUE_IsExistTarget(void *que, void *bmp);
void *BMP_WIN_GetBmp(void *window);
void BMP_WIN_TransferChars(void *window);
void BMP_WIN_ClearScreen(void *window);
int STARTMENU_BeginFadeIn(StartMenuWork *work, int next);
void STARTMENU_DeleteFrameManager(StartMenuWork *work);
void STARTMENU_DeleteRowWindows(StartMenuWork *work);
void STARTMENU_FreeRowBuffers(StartMenuWork *work);
void STARTMENU_LoadRowBuffers(StartMenuWork *work);
void STARTMENU_CreateRowWindows(StartMenuWork *work);
void STARTMENU_CreateFrameManager(StartMenuWork *work);
void STARTMENU_LayoutRows(StartMenuWork *work);
void STARTMENU_CreateActors(StartMenuWork *work);
void STARTMENU_DeleteActors(StartMenuWork *work);
void STARTMENU_ShowSavedGame(StartMenuWork *work);
void STARTMENU_HideSavedGame(StartMenuWork *work);
void STARTMENU_BuildRowList(StartMenuWork *work);

/* sdk/save_slots.h */
extern int bw_slots_flip(int d);
extern int bw_slots_new_game(void);
extern int bw_slots_take_changed(void);

/* sdk/mod_title.h and mp.h: the MULTIPLAYER row, a game the port starts by itself */
extern int bw_mod_title_settings_on(void);
extern int bw_mod_title_take_autostart(void);
extern int bw_mod_title_join_pending(void);
extern void bw_mod_title_open_multiplayer(void);
extern int bw_mp_take_started(void);
extern int bw_mp_take_started_peek(void);
extern int bw_mp_title_file(void);

int STARTMENU_BeginSelectAnim(StartMenuWork *work, int next);
#define SELECT_CONTINUE 7       /* the state after the anim: the save's own way into the game */
extern void bw_slots_settle(void);

extern char d_x21DF538[], d_x2213C4C[], d_x209DEF0[], d_x21D77AC[], d_x2184904[], d_x21BD66C[], d_x21BDA00[];
extern char gMbCommProcData[], gTitleDemoProcData[];
extern const struct ProcData gUnovaLinkProcData;

/* sdk/save_lock.h: a save with Pokemon or moves of a mod that is off asks before it opens */
extern int bw_save_lock_wanted(void);
extern int bw_save_lock_asking(void);
extern void bw_save_lock_ask(int on);
extern void bw_save_lock_open(void);
extern u32 bw_save_lock_units(int i, unsigned short *out, u32 room, u32 wide);
void *BMP_WIN_Create(int layer, int x, int y, int w, int h, int palette, int dir);
void BMP_WIN_MakeScreen(void *window);
void PRINTSYS_PrintQueColor(void *que, void *bmp, int x, int y, void *text, void *font, int color);
void BG_SYS_MarkTileDirty(u32 layer);
void BG_SYS_ChangeScroll(u32 layer, int op, int value);
void *STRBUF_Create(u32 room, u32 heap);
void STRBUF_SetStringN(void *to, const u16 *from, u32 n);
void STRBUF_Delete(void *text);
void STARTMENU_DrawFrameBox(u8 x, u8 y, u8 w, u8 h, u8 layer);
void STARTMENU_ShowRowActors(StartMenuWork *work, int flag);
void STARTMENU_CloseDescWindow(StartMenuWork *work, int mode);
void STARTMENU_PaintRowPalette(StartMenuWork *work, u32 row, signed char tileY, u8 palette);
signed char STARTMENU_RowTileY(StartMenuWork *work, signed char y);
#define STATE_CONFIRM 8

/* games/bw2/settings_proc.c */
extern const void *bw2_title_settings_proc(int menuOverlay, const void *menuProc);

/* STARTMENU_ROW_* */
enum { ROW_CONTINUE, ROW_NEW_GAME, ROW_GIFT, ROW_COMPETITION, ROW_GAME_SYNC, ROW_WFC, ROW_MIC, ROW_MULTIBOOT,
       ROW_UNOVA_LINK, ROW_NONE };

/* games/bw2/ui/sets/title/title.c */
extern int bw2_title_scene_wanted(void);
extern void bw2_title_scene_live(int on);
extern void *bw2_title_scene_block(u32 bytes);
extern void bw2_title_scene_room(const char *what, u32 bytes);
extern void bw2_title_scene_shift(float *x, float *y);
enum { WAY_NONE, WAY_CLOSE, WAY_KEEP, WAY_SWITCH, WAY_IN, WAY_OUT, WAY_BACK, WAY_HOME };      /* title.c's */
extern int bw2_title_way_wanted(void);
extern int bw2_title_way(void);
extern void bw2_title_way_to(int stage);
extern int bw2_title_way_frame(int steps, int drawn);
extern float bw2_title_way_pull(void);

#define KEY_A     1
#define KEY_B     2
#define KEY_RIGHT 0x10
#define KEY_LEFT  0x20

/* StartMenuWindow */
typedef struct MenuWindow {
    void *window;           /* 0x00 */
    u8 textPending;         /* 0x04 */
    u8 pad05[3];
} MenuWindow;
#define WINDOW_COUNT 20
#define WINDOW_KEY_SYSTEM 16        /* the card's line for the keys, and the three keys after it */

static TitleDemo3d sScene;
static int sSceneEdge[5];       /* the frustum as the title has it, and how near it begins */
static int sSceneBanks;         /* the banks are laid out for it */
static int sSceneOn;
static u32 sSceneVblank;
static int sLeaving;            /* B was pressed: the menu goes, its state stays STATE_SELECT until then */

/* How the scene stood when it was given on, from the title to the menu or back. */
#define MODELS 3
#define ANIMES 8
static int sPoseAt[2][3];       /* the camera's place and turn */
static int sPoseModel[MODELS][ANIMES];

static u32 vblanks(void)
{
    return *(volatile u32 *)0x02FFFC3C;
}

static void *scene_model(const TitleDemo3d *d, int model)
{
    return G3D_UTIL_GetObject(d->renderer, (u16)(G3D_UTIL_GetUnitObjIdx(d->renderer, d->modelId) + model));
}

/* The camera's place and turn on the frame the scene is at: its own numbers, to be read or changed. */
static int *camera_row(const TitleDemo3d *d, int turn)
{
    const IcaAnime *a = d->anime;
    int i = (a->frame >> 12) - a->bufTopFrame;

    i = i < 0 ? 0 : i >= a->bufFrameNum ? a->bufFrameNum - 1 : i;
    return turn ? a->rot[i] : a->trans[i];
}

static void pose_take(const TitleDemo3d *d)
{
    int i, k;

    for (i = 0; i < 3; i++) {
        sPoseAt[0][i] = camera_row(d, 0)[i];
        sPoseAt[1][i] = camera_row(d, 1)[i];
    }
    for (i = 0; i < MODELS; i++) {
        for (k = 0; k < gTitleDemoAnimCounts[i] && k < ANIMES; k++) {
            (void)G3D_SYSTEM_GetObjectAnimeFrame(scene_model(d, i), (u32)k, &sPoseModel[i][k]);
        }
    }
}

/* The models go on where they were, the camera at a frame of its path. */
static void pose_give(const TitleDemo3d *d, int cameraFrame)
{
    int i, k;

    ICA_ANIME_SetFrame(d->anime, cameraFrame << 12);
    for (i = 0; i < MODELS; i++) {
        for (k = 0; k < gTitleDemoAnimCounts[i] && k < ANIMES; k++) {
            (void)G3D_SYSTEM_SetObjectAnimeFrame(scene_model(d, i), (u16)k, &sPoseModel[i][k]);
        }
    }
}

/* The picture stands SHIFT dots beside the middle, of a screen 360 dots high: the frustum's window moves, the
 * camera does not.  Each frame, the style can change on the menu.  While it goes there (between the title and the
 * menu) the window is named on a plane FINER times as far away: a step of it is over two of a large window's
 * pixels otherwise. */
#define FINER 16
static void scene_frame(void)
{
    int *edge = (int *)&sScene.camera[1];
    const int way = bw2_title_way(), n = way == WAY_IN || way == WAY_OUT ? FINER : 1;
    float x = 0.0f, y = 0.0f;
    int dx, dy;

    bw2_title_scene_shift(&x, &y);
    dx = (int)(-x * (float)(sSceneEdge[0] * n) / 180.0f);
    dy = (int)(y * (float)(sSceneEdge[0] * n) / 180.0f);
    edge[0] = sSceneEdge[0] * n + dy;
    edge[1] = sSceneEdge[1] * n + dy;
    edge[2] = sSceneEdge[2] * n + dx;
    edge[3] = sSceneEdge[3] * n + dx;
    edge[4] = sSceneEdge[4] * n;
}

/* The scene drawn: with the camera on its way from where the title left it. */
static void scene_draw(void)
{
    const float k = bw2_title_way_pull();
    int own[2][3], i, t;

    if (k >= 1.0f) {
        STARTMENU_Demo3dUpdate(&sScene, 0);
        return;
    }
    for (t = 0; t < 2; t++) {
        int *row = camera_row(&sScene, t);

        for (i = 0; i < 3; i++) {
            own[t][i] = row[i];
            row[i] = sPoseAt[t][i] + (int)((float)(own[t][i] - sPoseAt[t][i]) * k);
        }
    }
    STARTMENU_Demo3dUpdate(&sScene, 0);
    for (t = 0; t < 2; t++) {
        for (i = 0; i < 3; i++) {
            camera_row(&sScene, t)[i] = own[t][i];
        }
    }
}

static void scene_begin(void)
{
    int i;
    void *block = bw2_title_scene_block(SCENE_BYTES);

    if (block == 0) {
        return;                         /* (said there: the menu stands on black) */
    }
    GFL_HEAP_RegisterBlockHeap(block, SCENE_BYTES, SCENE_HEAP);
    G3D_SYSTEM_Init(0, 2, 0, 2, 0x1000, SCENE_HEAP, 0);
    *(volatile u32 *)0x04000000 |= 8;   /* the main screen's BG0 is the 3D */
    STARTMENU_Demo3dInit(&sScene, SCENE_HEAP);
    for (i = 0; i < 5; i++) {
        sSceneEdge[i] = (int)sScene.camera[1 + i];
    }
    if (bw2_title_way() == WAY_SWITCH) {
        pose_give(&sScene, SCENE_FROM);
    } else {
        STARTMENU_Demo3dSetFrame(&sScene, SCENE_FROM);
    }
    sSceneVblank = vblanks();
    sSceneOn = 1;
    bw2_title_scene_room("scene's heap, the scene made", GFL_HEAP_GetTotalFreeSizeChecked(SCENE_HEAP));
}

/* One step for each VBlank, as STARTMENU_TitleDemoUpdateParts */
static void scene_step(void)
{
    u32 now = vblanks();
    int steps = (int)(now - sSceneVblank);

    (void)bw2_title_way_frame(steps, bw2_title_way() == WAY_SWITCH);

    sSceneVblank = now;
    do {
        if (ICA_ANIME_GetFrame(sScene.anime) == SCENE_TO << 12) {
            ICA_ANIME_SetFrame(sScene.anime, SCENE_FROM << 12);         /* (the models have a round of their own) */
        }
        STARTMENU_Demo3dStep(&sScene, 0);
    } while (--steps > 0);
    scene_frame();
    scene_draw();
    bw2_title_scene_live(1);
}

static void scene_end(void)
{
    bw2_title_scene_live(0);
    if (bw2_title_way() == WAY_BACK) {
        pose_take(&sScene);
    } else {
        bw2_title_way_to(WAY_NONE);
    }
    STARTMENU_Demo3dDelete(&sScene);
    G3D_SYSTEM_Exit();
    GFL_HEAP_DeleteChecked(SCENE_HEAP);
    bw2_title_scene_block(0);
    sSceneOn = 0;
}

/* The title.  As in the game, but for the ways to the menu and back. */
int STARTMENU_TitleDemoMain(int unusedArg0, int unusedArg1, int unusedArg2, TitleDemoWork *work)
{
    const u32 before = work->vblankCount;
    int drawn = 0;

    (void)unusedArg0; (void)unusedArg1; (void)unusedArg2;
    SND_STRM_Update();
    switch (work->state) {
    case 0:
        if (bw2_title_way() != WAY_BACK) {
            bw2_title_way_to(WAY_NONE);         /* (a soft reset) */
        }
        STARTMENU_ResetDisplayState();
        STARTMENU_SetupDisplayBanks();
        work->state = 1;
        break;
    case 1:
        STARTMENU_CaptureInit(work->capture, work->heapId);
        STARTMENU_LogoInit(work->logo, work->heapId);
        STARTMENU_Demo3dInit(&work->demo3d, work->heapId);
        STARTMENU_SpritesInit(work->sprites, work->heapId);
        FADE_Start(3, 0x10, 0, 2);
        work->frameCount = 0;
        if (bw2_title_way() == WAY_BACK) {
            pose_give(&work->demo3d, VIEW_FROM);
            work->frameCount = VIEW_FROM;
        }
        work->state = 2;
        SND_STRM_Play(0);
        work->vblankCount = vblanks();
        break;
    case 2:
        if (FADE_IsActive() == 0) {
            work->state = 3;
        }
        STARTMENU_TitleDemoUpdateParts(work);
        drawn = 1;
        break;
    case 3:
        STARTMENU_TitleDemoUpdateParts(work);
        STARTMENU_TitleDemoCheckInput(work);
        STARTMENU_TitleDemoUpdateTimer(work);
        drawn = 1;
        if (work->state == 4 && bw2_title_way_wanted()) {
            bw2_title_way_to(WAY_CLOSE);
        }
        break;
    case 4:
        if (PM_VOICE_IsSlotActive(work->voice) == 0) {
            work->state = 5;
        }
        STARTMENU_TitleDemoUpdateParts(work);
        break;
    case 5:
        if (bw2_title_way() == WAY_CLOSE && work->result == 0) {
            bw2_title_way_to(WAY_KEEP);         /* the picture stays */
        } else {
            FADE_Start(3, 0, 0x10, 2);
        }
        work->state = 6;
        STARTMENU_TitleDemoUpdateParts(work);
        SND_STRM_FadeStop(0x10);
        break;
    case 6:
        if (FADE_IsActive() == 0 && SND_STRM_IsPlaying() == 0) {
            SND_STRM_Stop();
            work->state = 7;
        }
        STARTMENU_TitleDemoUpdateParts(work);
        break;
    case 7:
        if (bw2_title_way() == WAY_KEEP) {
            pose_take(&work->demo3d);
            bw2_title_way_to(WAY_SWITCH);
        }
        STARTMENU_SpritesDelete(work->sprites);
        STARTMENU_Demo3dDelete(&work->demo3d);
        STARTMENU_LogoDelete(work->logo);
        STARTMENU_CaptureDelete(work->capture);
        return 1;
    case 8:
        return 1;
    }
    (void)bw2_title_way_frame((int)(work->vblankCount - before), drawn);
    if (bw2_title_way() == WAY_HOME && work->state == 3) {
        bw2_title_way_to(WAY_NONE);
    }
    return 0;
}

void STARTMENU_ClearGraphics(void)
{
    Banks banks = *(const Banks *)d_x21BD60C;

    BG_SYS_ClearGraphicsMemory(0);
    sSceneOn = 0;               /* (a soft reset leaves the menu without its end) */
    bw2_title_scene_live(0);
    sSceneBanks = bw2_title_scene_wanted();
    if (sSceneBanks) {
        banks.mainBg = 0;
        banks.mainObj = 0;
        banks.tex = 3;          /* A and B */
        banks.texPltt = 0x10;   /* E, as the title has it */
    }
    BG_SYS_SetVramBanks((const struct DispVram *)&banks);
}

static int sRowsAgain;          /* the rows were built again: they come back without the menu's fade */

/* The menu's rows again: another save is shown.  The card under them too: the player's sprite is the girl's or the
 * boy's, and one save has keys another has not. */
static int rows_again(StartMenuWork *work)
{
    u32 i;

    for (i = WINDOW_KEY_SYSTEM; i < WINDOW_COUNT; i++) {
        BMP_WIN_ClearScreen(((MenuWindow *)((char *)work + 0x9C) + i)->window);
    }
    STARTMENU_DeleteFrameManager(work);
    STARTMENU_DeleteRowWindows(work);
    STARTMENU_FreeRowBuffers(work);
    STARTMENU_BuildRowList(work);
    STARTMENU_LoadRowBuffers(work);
    STARTMENU_CreateRowWindows(work);
    STARTMENU_DeleteActors(work);
    STARTMENU_CreateActors(work);
    STARTMENU_CreateFrameManager(work);
    STARTMENU_LayoutRows(work);
    if (SAVE_CONTROL_HasFlashSave(*(void **)((char *)work + 0x00)) == 1) {
        STARTMENU_ShowSavedGame(work);
    } else {
        STARTMENU_HideSavedGame(work);
    }
    sRowsAgain = 1;
    return STATE_WAIT_PRINT;
}

/* STARTMENU_StateWaitPrint without its fade */
static int rows_print(StartMenuWork *work)
{
    void *que = *(void **)((char *)work + 0x84);
    u32 i;

    PRINTSYS_QUE_Main(que);
    for (i = 0; i < WINDOW_COUNT; i++) {
        MenuWindow *w = (MenuWindow *)((char *)work + 0x9C) + i;

        if (w->textPending != 0 && PRINTSYS_QUE_IsExistTarget(que, BMP_WIN_GetBmp(w->window)) == 0) {
            BMP_WIN_TransferChars(w->window);
            w->textPending = 0;
        }
    }
    if (PRINTSYS_QUE_IsFinished(que) != 1) {
        return STATE_WAIT_PRINT;
    }
    if (!sRowsAgain && (STARTMENU_RefreshSaveStatus(work) == 1 || MISC_GetKeyNotice(*(void **)((char *)work + 0x08)) == 1)) {
        bw2_title_way_to(WAY_NONE);             /* the game has something to say first: its own way */
        return gStartMenuStateTable[STATE_WAIT_PRINT](work);
    }
    sRowsAgain = 0;
    return STATE_SELECT;
}

/* The menu goes into the game by itself, as A on CONTINUE does, or on NEW GAME when there is no save.  The save the
 * game holds now decides, not the rows: they were built before it was loaded. */
static int start_by_itself(StartMenuWork *work)
{
    GFL_USE_PlaySeDefaultVolume(0x54c);
    if (SAVE_CONTROL_HasFlashSave(*(void **)((char *)work + 0x00)) == 1) {
        *((u8 *)work + 0x17A) = ROW_CONTINUE;
        return STARTMENU_BeginSelectAnim(work, SELECT_CONTINUE);
    }
    *((u8 *)work + 0x17A) = ROW_NEW_GAME;
    return STARTMENU_BeginFadeIn(work, 1);
}

/* The game's page of text with A and B (STARTMENU_StateConfirmPrompt, STARTMENU_OpenConfirmWindow) with our words: A
 * goes on as on CONTINUE, B back to the rows. */
static int lock_state(StartMenuWork *work)
{
    static const int k_y[4] = { 0, 0x18, 0x80, 0x90 };
    char *p = (char *)work;
    MenuWindow *desc = (MenuWindow *)(p + 0x13C);
    void *que = *(void **)(p + 0x84);
    u8 *sub = (u8 *)p + 0x17B;
    const u32 trg = KEY_GetTrg();
    u16 text[400];
    int i;

    if (*sub == 0) {
        desc->window = BMP_WIN_Create(0, 2, 2, 0x1e, 0x14, 5, 1);
        for (i = 0; i < 4; i++) {
            const u32 n = bw_save_lock_units(i, text, 400, 36);
            void *s = STRBUF_Create(n, 0xb);

            STRBUF_SetStringN(s, text, n);
            PRINTSYS_PrintQueColor(que, BMP_WIN_GetBmp(desc->window), 0, k_y[i], s, *(void **)(p + 0x74),
                                   i == 0 ? 0x14c0 : 0x440);
            desc->textPending = 1;
            STRBUF_Delete(s);
        }
        BMP_WIN_MakeScreen(desc->window);
        BG_SYS_MarkTileDirty(0);
        STARTMENU_DrawFrameBox(0x20, 1, 0x20, 0x16, 2);
        BG_SYS_ChangeScroll(1, 0, 0x100);
        BG_SYS_ChangeScroll(1, 3, 0);
        BG_SYS_ChangeScroll(2, 0, 0x100);
        BG_SYS_ChangeScroll(2, 3, 0);
        STARTMENU_ShowRowActors(work, 0);
        *sub = 1;
    } else if (*sub == 1) {
        *sub = PRINTSYS_QUE_IsFinished(que) == 1 ? 2 : 1;
    } else if (trg & (KEY_A | KEY_B)) {
        GFL_USE_PlaySeDefaultVolume((trg & KEY_A) ? 0x54c : 0x551);
        STARTMENU_CloseDescWindow(work, 0);
        STARTMENU_PaintRowPalette(work, ((u8 *)p + 0x170)[*((u8 *)p + 0x179)],
                                  STARTMENU_RowTileY(work, *((signed char *)p + 0x180)), 2);
        *sub = 0;
        bw_save_lock_ask(0);
        if (trg & KEY_A) {
            bw_save_lock_open();
            return STARTMENU_BeginSelectAnim(work, SELECT_CONTINUE);
        }
        return STATE_SELECT;
    }
    PRINTSYS_QUE_Main(que);
    if (desc->textPending != 0 && PRINTSYS_QUE_IsExistTarget(que, BMP_WIN_GetBmp(desc->window)) == 0) {
        BMP_WIN_TransferChars(desc->window);
        desc->textPending = 0;
    }
    return STATE_CONFIRM;
}

/* The saves' and the network's part of STARTMENU_StateSelectRow: the state after it, or -1 when the game's own goes on. */
static int saves_step(StartMenuWork *work)
{
    const u32 trg = KEY_GetTrg();
    const u8 row = *((u8 *)work + 0x170 + *((u8 *)work + 0x179));

    /* the file the next game saves to: a multiplayer game's own while it owns the title, else the player's slot */
    if (bw_mp_title_file()) {
        return rows_again(work);
    }
    if (bw_mod_title_settings_on() && (bw_mod_title_take_autostart() | bw_mp_take_started())) {
        return start_by_itself(work);
    }
    if (bw_mod_title_settings_on() && bw_mod_title_join_pending()) {
        *((u8 *)work + 0x17A) = ROW_MIC;        /* a game to join from the start: the Multiplayer screen joins it */
        return STARTMENU_BeginFadeIn(work, 1);
    }
    if (bw_slots_take_changed()) {
        return rows_again(work);        /* a save came from outside the menu */
    }
    if (!(trg & KEY_A) && (trg & KEY_B) && sSceneOn && bw2_title_way_wanted()) {
        GFL_USE_PlaySeDefaultVolume(0x551);
        *((u8 *)work + 0x17A) = ROW_NONE;
        sLeaving = 1;
        bw2_title_way_to(WAY_OUT);
        return STATE_SELECT;
    }
    if ((trg & KEY_A) && row == ROW_NEW_GAME && !bw_mp_take_started_peek() && bw_slots_new_game()) {
        /* the new game goes to a free slot: without the warning, as the menu's own way when there is no save */
        GFL_USE_PlaySeDefaultVolume(0x54c);
        *((u8 *)work + 0x17A) = ROW_NEW_GAME;
        return STARTMENU_BeginFadeIn(work, 1);
    }
    if ((trg & KEY_A) && row == ROW_CONTINUE && bw_save_lock_wanted()) {
        GFL_USE_PlaySeDefaultVolume(0x54c);
        *((u8 *)work + 0x17A) = ROW_CONTINUE;
        return STARTMENU_BeginSelectAnim(work, STATE_CONFIRM);
    }
    if (!(trg & KEY_A) && (trg & (KEY_LEFT | KEY_RIGHT)) && row == ROW_CONTINUE
        && bw_slots_flip((trg & KEY_RIGHT) ? 1 : -1)) {
        GFL_USE_PlaySeDefaultVolume(0x548);
        return rows_again(work);
    }
    return -1;
}

int STARTMENU_MenuMain(int unusedArg0, int unusedArg1, int unusedArg2, StartMenuWork *work)
{
    int *state = (int *)((char *)work + 0x190);
    const int was = *state;

    (void)unusedArg0; (void)unusedArg1; (void)unusedArg2;
    if (was == STATE_SETUP) {
        sRowsAgain = 0;
        sLeaving = 0;
    }
    if (was == STATE_SELECT && sLeaving) {
        if (bw2_title_way() != WAY_OUT) {       /* all of it is gone */
            sLeaving = 0;
            *state = STATE_CLOSE;
        }
    } else if (was == STATE_WAIT_PRINT && (sRowsAgain || bw2_title_way() != WAY_NONE)) {
        *state = rows_print(work);
    } else if (was == STATE_CONFIRM && bw_save_lock_asking()) {
        *state = lock_state(work);
    } else {
        const int saves = was == STATE_SELECT ? saves_step(work) : -1;

        *state = saves >= 0 ? saves : gStartMenuStateTable[was](work);
    }
    if (was == STATE_SETUP && sSceneBanks) {
        scene_begin();
    }
    if (was == STATE_SETUP && !sSceneOn) {
        bw2_title_way_to(WAY_NONE);
    }
    if (*state == STATE_DONE) {
        if (sSceneOn) {
            scene_end();
        }
        return 1;
    }
    if (sSceneOn) {
        scene_step();
    }
    TCBL_Main(*(struct TcblSystem **)((char *)work + 0x8C));
    CLACT_DrawSystem();
    return 0;
}

void STARTMENU_BuildRowList(StartMenuWork *work)
{
    u8 *rows = (u8 *)work + 0x170;
    void *unlock = *(void **)((char *)work + 0x08);
    u32 i = 0;

    bw_slots_settle();
    if (SAVE_CONTROL_HasFlashSave(*(void **)((char *)work + 0x00)) == 1) {
        *(void **)((char *)work + 0x14) = KEY_INFO_GetFromSave(*(void **)((char *)work + 0x00));
        rows[i++] = ROW_CONTINUE;
    }
    rows[i++] = ROW_NEW_GAME;
    rows[i++] = ROW_GIFT;
    rows[i++] = ROW_UNOVA_LINK;
    if (MISC_GetSlotState(unlock, 1)) {
        rows[i++] = ROW_COMPETITION;
    }
    if (MISC_GetSlotState(unlock, 2)) {
        rows[i++] = ROW_GAME_SYNC;
    }
    rows[i++] = ROW_WFC;
    rows[i++] = ROW_MIC;                /* with one screen MULTIPLAYER stands in its place, as in Black */
    while (i < ROW_NONE) {
        rows[i++] = ROW_NONE;
    }
}

int STARTMENU_MenuExit(struct Proc *procCtx, int unusedArg1, int unusedArg2, StartMenuWork *work)
{
    const u8 row = *((u8 *)work + 0x17A), hasSave = *((u8 *)work + 0x17D);
    u32 *arg;

    (void)unusedArg1; (void)unusedArg2;
    PROCSYS_FreeProcWork(procCtx);
    GFL_HEAP_DeleteChecked(0xb);
    switch (row) {
    case ROW_CONTINUE:
        GAME_BEACON_RegisterClearCallback();
        if (hasSave == 0) {
            STARTMENU_ReplaceWithBattleFlagProcNoSave();
        } else {
            STARTMENU_ReplaceWithBattleFlagProcWithSave();
        }
        break;
    case ROW_NEW_GAME:
        GAME_BEACON_RegisterClearCallback();
        STARTMENU_ChangeToIntroProc();
        break;
    case ROW_GIFT:
        PROCSYS_ReplaceGlobal(197, (const struct ProcData *)d_x21DF538, 0);
        break;
    case ROW_COMPETITION:
        arg = GFL_HEAP_Alloc(1, 0x14, 0, d_x21BDA00, 583);
        MI_CpuFill8(arg, 0, 0x14);
        arg[2] = 0;
        arg[4] = 1;
        PROCSYS_ReplaceGlobal(290, (const struct ProcData *)d_x2213C4C, arg);
        break;
    case ROW_GAME_SYNC:
        PROCSYS_ReplaceGlobal((u32)-1, (const struct ProcData *)d_x209DEF0, 0);
        break;
    case ROW_WFC:
        if (bw2_title_scene_wanted()) {
            PROCSYS_ReplaceGlobal((u32)-1, (const struct ProcData *)bw2_title_settings_proc(162, d_x21BD66C), 0);
        } else {
            PROCSYS_ReplaceGlobal(182, (const struct ProcData *)d_x21D77AC, 0);
        }
        break;
    case ROW_MIC:
        if (bw_mod_title_settings_on()) {
            bw_mod_title_open_multiplayer();
            PROCSYS_ReplaceGlobal((u32)-1, (const struct ProcData *)bw2_title_settings_proc(162, d_x21BD66C), 0);
            break;
        }
        PROCSYS_ReplaceGlobal(253, (const struct ProcData *)d_x2184904, 0);
        break;
    case ROW_MULTIBOOT:
        arg = GFL_HEAP_Alloc(1, 8, 1, d_x21BDA00, 605);
        *(u8 *)arg = 1;
        PROCSYS_ReplaceGlobal(181, (const struct ProcData *)gMbCommProcData, arg);
        break;
    case ROW_UNOVA_LINK:
        PROCSYS_ReplaceGlobal(332, &gUnovaLinkProcData, 0);
        break;
    default:
        PROCSYS_ReplaceGlobal(162, (const struct ProcData *)gTitleDemoProcData, 0);
        break;
    }
    return 1;
}
