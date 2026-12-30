/*
 * patches: src/game/ov012/event_shortcut_menu.c EVENT_SHORTCUT_MENU_ProcEventMain
 * keeps declarations
 *
 * The X menu's OPTIONS opens the port's settings screen while the window
 * shows one screen (games/bw2/settings_proc.c), as in Black
 * (stubs/ov/patch_ov010_event_shortcut_menu.c); with two screens the game's
 * own.  The records and three steps of the function are this game's, so it
 * has a file of its own; state 11 is where the screens start.
 *
 * symbols:
 *   GAME_EVENT_CallEvent  0x02016D68  thumb
 *   GAMESYSTEM_CallProc  0x02016A98  thumb
 *   GAMESYSTEM_GetProcStatus  0x02016AD4  thumb
 *   GAMESYSTEM_GetFieldMap  0x02016AF0  thumb
 *   GFL_HEAP_Free  0x0203A24C  thumb
 *   EVENT_FIELDMAP_CONTROL_StartFadeOut  0x021B870C  thumb  ov036
 *   EVENT_FIELDMAP_CONTROL_StartFadeIn  0x021B878C  thumb  ov036
 *   FIELD_STATUS_CreateFieldCloseEvent  0x020193A4  thumb
 *   FIELD_STATUS_CreateFieldOpenEvent  0x02019494  thumb
 *   FIELDMAP_SetBgMode  0x021805E0  thumb  ov036
 *   FIELDMAP_ResetBgAffineShowMsg  0x021805F0  thumb  ov036
 *   sShortcutProcs  0x0216CB98  data
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct GameSystem;
struct GameEvent;
struct FieldMap;
struct GameData;
struct ShortcutProcTask;

typedef struct ShortcutHooks {
    void *onResume, *onSuspend, *onExit, *arg, *link;
} ShortcutHooks;

typedef struct ShortcutLink {
    struct GameSystem *gameSystem;  /* 0x00 */
    struct FieldMap *fieldMap;      /* 0x04 */
    struct GameEvent *event;        /* 0x08 */
    u32 linkMode;                   /* 0x0C */
    u32 procIndex;                  /* 0x10 */
    int procArg;                    /* 0x14 */
    void *hook[4];                  /* 0x18 */
    u32 result;                     /* 0x28 */
} ShortcutLink;

typedef struct ShortcutProc {
    u32 overlayId;                                  /* 0x00 */
    void *procTemplate;                             /* 0x04 */
    void *(*init)(struct ShortcutProcTask *task, int procArg, u32 prevProc, void *prevWork); /* 0x08 */
    u32 (*finish)(struct ShortcutProcTask *task, void *work);  /* 0x0C */
    void (*start)(struct ShortcutProcTask *task, int procArg); /* 0x10 */
    void (*exit)(void *work);                       /* 0x14 */
} ShortcutProc;

typedef struct ShortcutProcTask {
    u16 id;                         /* 0x00 */
    u8 pad02[2];
    u32 proc;                       /* 0x04 */
    u32 prevProc;                   /* 0x08 */
    u32 nextProc;                   /* 0x0C */
    u32 procResult;                 /* 0x10 */
    struct GameEvent *event;        /* 0x14 */
    ShortcutLink *link;             /* 0x18 */
    void *procWork;                 /* 0x1C */
    ShortcutHooks hooks;            /* 0x20 */
} ShortcutProcTask;

#define OPTIONS_OVERLAY 140u    /* the game's Options screen (ov140) */

void GAME_EVENT_CallEvent(struct GameEvent *event, struct GameEvent *child);
void GAMESYSTEM_CallProc(struct GameSystem *gameSystem, u32 overlayId, void *procTemplate, void *work);
u32 GAMESYSTEM_GetProcStatus(struct GameSystem *gameSystem);
struct FieldMap *GAMESYSTEM_GetFieldMap(struct GameSystem *gameSystem);
void GFL_HEAP_Free(void *block);
struct GameEvent *EVENT_FIELDMAP_CONTROL_StartFadeOut(struct GameSystem *gameSystem, struct FieldMap *fieldMap, int a, int b);
struct GameEvent *EVENT_FIELDMAP_CONTROL_StartFadeIn(struct GameSystem *gameSystem, struct FieldMap *fieldMap, int a, int b, int c,
                                                     int d, int e);
struct GameEvent *FIELD_STATUS_CreateFieldCloseEvent(struct GameSystem *gameSystem, struct FieldMap *fieldMap);
struct GameEvent *FIELD_STATUS_CreateFieldOpenEvent(struct GameSystem *gameSystem);
void FIELDMAP_SetBgMode(void);
void FIELDMAP_ResetBgAffineShowMsg(struct FieldMap *fieldMap);
int EVENT_SHORTCUT_MENU_CallResumeHook(ShortcutHooks *hooks);
int EVENT_SHORTCUT_MENU_CallSuspendHook(ShortcutHooks *hooks);
int EVENT_SHORTCUT_MENU_CallExitHook(ShortcutHooks *hooks);
void EVENT_SHORTCUT_MENU_ConvResult(u32 procResult, u32 *result);
void EVENT_SHORTCUT_MENU_ClearFreeSpaceFilter(ShortcutProcTask *task);

extern ShortcutProc sShortcutProcs[];

/* games/bw2/settings_proc.c */
extern int bw_ingame_settings_on(void);
extern void bw_ingame_settings_begin(void);
extern const void *eidos_opt_proc_table(void);

int EVENT_SHORTCUT_MENU_ProcEventMain(struct GameEvent *event, int *seq, void *workPtr)
{
    ShortcutProcTask *task = workPtr;
    void *procWork;

    switch (*seq) {
    case 0:
        *seq = 1;
        break;
    case 1:
        if (task->procResult == 4) {
            if (sShortcutProcs[task->proc].start == 0)
                *seq = 6;
            else
                *seq = 3;
        } else {
            *seq = 2;
        }
        break;
    case 2:
        return 1;
    case 3:
        if (EVENT_SHORTCUT_MENU_CallSuspendHook(&task->hooks) == 0)
            break;
        sShortcutProcs[task->proc].start(task, task->link->procArg);
        *seq = 4;
        break;
    case 4:
        EVENT_SHORTCUT_MENU_ConvResult(task->procResult, &task->link->result);
        *seq = 5;
        break;
    case 5:
        if (task->procResult == 0) {
            if (EVENT_SHORTCUT_MENU_CallResumeHook(&task->hooks) == 0)
                break;
            *seq = 1;
        } else {
            *seq = 1;
        }
        break;
    case 6:
        GAME_EVENT_CallEvent(event, EVENT_FIELDMAP_CONTROL_StartFadeOut(task->link->gameSystem, task->link->fieldMap, 0, 0));
        *seq = 7;
        break;
    case 7:
        if (EVENT_SHORTCUT_MENU_CallSuspendHook(&task->hooks) == 0)
            break;
        GAME_EVENT_CallEvent(event, FIELD_STATUS_CreateFieldCloseEvent(task->link->gameSystem, task->link->fieldMap));
        *seq = 11;
        break;
    case 8:
        EVENT_SHORTCUT_MENU_CallExitHook(&task->hooks);
        GAME_EVENT_CallEvent(event, FIELD_STATUS_CreateFieldOpenEvent(task->link->gameSystem));
        *seq = 9;
        break;
    case 9:
        task->link->fieldMap = GAMESYSTEM_GetFieldMap(task->link->gameSystem);
        FIELDMAP_SetBgMode();
        FIELDMAP_ResetBgAffineShowMsg(task->link->fieldMap);
        *seq = 10;
        break;
    case 10:
        if (EVENT_SHORTCUT_MENU_CallResumeHook(&task->hooks) == 0)
            break;
        GAME_EVENT_CallEvent(event, EVENT_FIELDMAP_CONTROL_StartFadeIn(task->link->gameSystem, task->link->fieldMap, 0, 0, 0, 0, 0));
        *seq = 1;
        break;
    case 11:
        procWork = sShortcutProcs[task->proc].init(task, task->link->procArg, task->prevProc, task->procWork);
        if (task->procWork != 0) {
            sShortcutProcs[task->prevProc].exit(task->procWork);
            task->procWork = 0;
        }
        task->procWork = procWork;
        if (sShortcutProcs[task->proc].procTemplate == 0)
            break;
        if (sShortcutProcs[task->proc].overlayId == OPTIONS_OVERLAY && bw_ingame_settings_on()) {
            /* no overlay, the same argument (its answer is read from it at state 13) */
            bw_ingame_settings_begin();
            GAMESYSTEM_CallProc(task->link->gameSystem, (u32)-1, (void *)eidos_opt_proc_table(), procWork);
        } else {
            GAMESYSTEM_CallProc(task->link->gameSystem, sShortcutProcs[task->proc].overlayId, sShortcutProcs[task->proc].procTemplate, procWork);
        }
        *seq = 12;
        break;
    case 12:
        if (GAMESYSTEM_GetProcStatus(task->link->gameSystem) != 0)
            break;
        *seq = 13;
        break;
    case 13:
        task->procResult = sShortcutProcs[task->proc].finish(task, task->procWork);
        EVENT_SHORTCUT_MENU_ConvResult(task->procResult, &task->link->result);
        if (task->procResult == 4) {
            task->prevProc = task->proc;
            task->proc = task->nextProc;
            *seq = 11;
        } else {
            EVENT_SHORTCUT_MENU_ClearFreeSpaceFilter(task);
            if (task->procWork != 0) {
                GFL_HEAP_Free(task->procWork);
                task->procWork = 0;
            }
            *seq = 8;
        }
        break;
    }
    return 0;
}
