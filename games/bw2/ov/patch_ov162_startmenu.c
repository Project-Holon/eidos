/*
 * patches: src/game/ov162/startmenu.c STARTMENU_ClearGraphics STARTMENU_MenuMain STARTMENU_MenuExit STARTMENU_BuildRowList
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
 * is no microphone.  With two screens nothing changes.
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
 *   MISC_GetSlotState  0x0200CA50  thumb  arm9
 *   SAVE_CONTROL_HasFlashSave  0x02007468  thumb  arm9
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct DispVram;
struct TcblSystem;
struct IcaAnime;

/* startmenu_types.h: the menu's work, as far as it is used here */
typedef struct StartMenuWork StartMenuWork;
struct StartMenuWork;

typedef struct TitleDemo3d {
    void *renderer;         /* 0x00 */
    u16 modelId;            /* 0x04 */
    u16 pad06;
    void *lightSet;         /* 0x08 */
    struct IcaAnime *anime; /* 0x0C */
    u32 *camera;            /* 0x10: mode, top, bottom, left, right, ... (g3d_camera.c) */
} TitleDemo3d;

#define SCENE_HEAP  0x16        /* the title's own, free by now */
#define SCENE_BYTES 0x120000
#define SCENE_FROM  7300        /* STARTMENU_TitleDemoUpdateTimer's way round */
#define SCENE_TO    7780
#define STATE_SETUP 0
#define STATE_DONE  13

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

extern char d_x21DF538[], d_x2213C4C[], d_x209DEF0[], d_x21D77AC[], d_x2184904[], d_x21BD66C[], d_x21BDA00[];
extern char gMbCommProcData[], gTitleDemoProcData[];
extern const struct ProcData gUnovaLinkProcData;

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
extern void bw2_title_scene_shift(int *x, int *y);

static TitleDemo3d sScene;
static int sSceneEdge[4];       /* the frustum as the title has it */
static int sSceneBanks;         /* the banks are laid out for it */
static int sSceneOn;
static u32 sSceneVblank;

static u32 vblanks(void)
{
    return *(volatile u32 *)0x02FFFC3C;
}

/* The picture stands SHIFT dots beside the middle, of a screen 360 dots high: the frustum's window moves, the
 * camera does not.  Each frame, the style can change on the menu. */
static void scene_frame(void)
{
    int *edge = (int *)&sScene.camera[1], half = sSceneEdge[0], x = 0, y = 0, dx, dy;

    bw2_title_scene_shift(&x, &y);
    dx = -x * half / 180;
    dy = y * half / 180;
    edge[0] = sSceneEdge[0] + dy;
    edge[1] = sSceneEdge[1] + dy;
    edge[2] = sSceneEdge[2] + dx;
    edge[3] = sSceneEdge[3] + dx;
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
    for (i = 0; i < 4; i++) {
        sSceneEdge[i] = (int)sScene.camera[1 + i];
    }
    STARTMENU_Demo3dSetFrame(&sScene, SCENE_FROM);
    sSceneVblank = vblanks();
    sSceneOn = 1;
    bw2_title_scene_room("scene's heap, the scene made", GFL_HEAP_GetTotalFreeSizeChecked(SCENE_HEAP));
}

/* One step for each VBlank, as STARTMENU_TitleDemoUpdateParts */
static void scene_step(void)
{
    u32 now = vblanks();
    int steps = (int)(now - sSceneVblank);

    sSceneVblank = now;
    do {
        if (ICA_ANIME_GetFrame(sScene.anime) == SCENE_TO << 12) {
            STARTMENU_Demo3dSetFrame(&sScene, SCENE_FROM);
        }
        STARTMENU_Demo3dStep(&sScene, 0);
    } while (--steps > 0);
    scene_frame();
    STARTMENU_Demo3dUpdate(&sScene, 0);
    bw2_title_scene_live(1);
}

static void scene_end(void)
{
    bw2_title_scene_live(0);
    STARTMENU_Demo3dDelete(&sScene);
    G3D_SYSTEM_Exit();
    GFL_HEAP_DeleteChecked(SCENE_HEAP);
    bw2_title_scene_block(0);
    sSceneOn = 0;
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

int STARTMENU_MenuMain(int unusedArg0, int unusedArg1, int unusedArg2, StartMenuWork *work)
{
    int *state = (int *)((char *)work + 0x190);
    const int was = *state;

    (void)unusedArg0; (void)unusedArg1; (void)unusedArg2;
    *state = gStartMenuStateTable[was](work);
    if (was == STATE_SETUP && sSceneBanks) {
        scene_begin();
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

    if (SAVE_CONTROL_HasFlashSave(*(void **)((char *)work + 0x00)) == 1) {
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
    if (!bw2_title_scene_wanted()) {
        rows[i++] = ROW_MIC;
    }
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
