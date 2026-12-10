/*
 * patches: src/game/ov170/box2_main.c BOX2_MAIN_Init BOX2_MAIN_Main BOX2_MAIN_Exit
 *
 * The PC boxes' proc (overlay 170) in the one-screen layout (#78).  The
 * game's box application is a two-screen DS screen: in the one-screen
 * layout its proc runs the port's own box program instead
 * (engine/ui/pc_box.c), which keeps the game's data and rules and is drawn
 * by the one-screen interface (engine/ui/recipe_pc.c).  The layout in use
 * when the box opens decides: in the DS layouts the three functions do what
 * the game's do, word for word.
 *
 * symbols:
 *   GFL_HEAP_CreateChildHeap 0x0203064C arm
 *   MI_CpuFill8 0x02082BCC arm
 *   PROCSYS_AllocProcWork 0x0203159C arm
 *   BOX_SAVEDATA_GetCurrentBox 0x02007698 thumb
 *   BOX_SAVEDATA_GetUsableBoxCount 0x020076A4 thumb
 *   BOX_SAVEDATA_CountPokemonInBox 0x020078C4 thumb
 *   BOX_SAVEDATA_UnlockBoxes 0x020076B4 thumb
 *   PROCSYS_Create 0x02031324 arm
 *   PROCSYS_Main  0x02031330  arm  arm9
 *   BOX2_SEQ_UpdatePrintQueue  0x021E1E34  thumb  ov170
 *   GFL_HEAP_DeleteChecked  0x020306F0  arm
 *   PROCSYS_Delete  0x0203133C  arm  arm9
 *   PROCSYS_FreeProcWork  0x020315D4  arm  arm9
 *   BOX_SAVEDATA_SetCurrentBox  0x0200780C  thumb  arm9
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Proc;
struct ProcSys;

/* BoxParam (src/game/ov170/box2_param_types.h), as far as this reads it */
typedef struct BoxParam {
    void *gameData;
    void *boxSave;
} BoxParam;

/* BoxTask (src/game/ov170/box2_types.h) */
typedef struct BoxTask {
    BoxParam *params;
    void *procSys;
    int subState;
    void *subArgs;
    unsigned short subResult;
    unsigned char pad_12;
    unsigned char menuMode;
    unsigned char curBox;
    unsigned char boxLimit;
    unsigned char cursorSlot;
    unsigned char heldSlot;
    unsigned char handMode;
    unsigned char prevBox;
    unsigned char phase;
    unsigned char barOpenFlag;
    unsigned char listState : 4;
    unsigned char exitFlag : 4;
    unsigned char listCursorId;
    unsigned char barFlag;
    unsigned char slot6Mode;
    unsigned char slot7Mode;
    unsigned char slot8Mode;
    unsigned char pad_22[0x2];
    int pickedSlot;
    int state;
    struct BoxWork *work;
} BoxTask;

typedef enum { B0 = 0, B8 = 8, B16 = 16 } Bound;

void GFL_HEAP_CreateChildHeap(u32 parentHeapId, u32 newHeapId, u32 size);
void *PROCSYS_AllocProcWork(struct Proc *proc, u32 size, u32 heapId);
u32 BOX_SAVEDATA_GetCurrentBox(void *gameData);
u8 BOX_SAVEDATA_GetUsableBoxCount(void *gameData);
int BOX_SAVEDATA_CountPokemonInBox(void *gameData, u32 box);
u8 BOX_SAVEDATA_UnlockBoxes(void *gameData);
void *PROCSYS_Create(int heapId);
unsigned int PROCSYS_Main(struct ProcSys *sys);
int BOX2_SEQ_UpdatePrintQueue(BoxTask *task, int *state);
void GFL_HEAP_DeleteChecked(u32 heapId);
void PROCSYS_Delete(struct ProcSys *sys);
void PROCSYS_FreeProcWork(struct Proc *proc);
void BOX_SAVEDATA_SetCurrentBox(void *gameData, u32 box);
void MI_CpuFill8(void *dest, u8 value, u32 size);

/* the one-screen layout's box program (sdk/ui_box.c, engine/ui/pc_box.c) */
extern int bw_ui_box_takes_over(void);
extern int bw_ui_box_init(void *proc, void *param);
extern int bw_ui_box_owns(const void *work);
extern int bw_ui_box_main(void *work);
extern int bw_ui_box_exit(void *proc, void *work);

int BOX2_MAIN_Init(void *manager, int unused, void **context)
{
    u8 *p;
    u16 max;
    u16 i;

    if (bw_ui_box_takes_over()) {
        return bw_ui_box_init(manager, context);
    }
    GFL_HEAP_CreateChildHeap(1, 75, 0x10000);
    p = PROCSYS_AllocProcWork(manager, sizeof(BoxTask), 75);
    MI_CpuFill8((void *)p, 0, sizeof(BoxTask));
    *(void ***)&((BoxTask *)p)->params = context;
    ((BoxTask *)p)->curBox = BOX_SAVEDATA_GetCurrentBox(context[1]);
    ((BoxTask *)p)->boxLimit = BOX_SAVEDATA_GetUsableBoxCount(((BoxTask *)p)->params->boxSave);
    ((BoxTask *)p)->heldSlot = 255;
    ((BoxTask *)p)->state = 11;
    if (((BoxTask *)p)->boxLimit != 24) {
        if (((BoxTask *)p)->boxLimit == 8) max = B8;
        else if (((BoxTask *)p)->boxLimit == 16) max = B16;
        for (i = 0; i < max; i++) {
            if (BOX_SAVEDATA_CountPokemonInBox(((BoxTask *)p)->params->boxSave, i) == 0) break;
        }
        if (i == max) ((BoxTask *)p)->boxLimit = BOX_SAVEDATA_UnlockBoxes(((BoxTask *)p)->params->boxSave);
    }
    ((BoxTask *)p)->slot7Mode = 0;
    ((BoxTask *)p)->slot6Mode = 0;
    ((BoxTask *)p)->slot8Mode = 1;
    ((BoxTask *)p)->procSys = PROCSYS_Create(75);
    return 1;
}

int BOX2_MAIN_Main(int a, int *b, int c, BoxTask *d)
{
    if (bw_ui_box_owns(d)) {
        return bw_ui_box_main(d);
    }
    d->subState = PROCSYS_Main((void *)d->procSys);
    if (BOX2_SEQ_UpdatePrintQueue((BoxTask *)d, b) == 0)
        return 1;
    return 0;
}

int BOX2_MAIN_Exit(struct Proc *a, int b, int c, BoxTask *d)
{
    if (bw_ui_box_owns(d)) {
        return bw_ui_box_exit(a, d);
    }
    BOX_SAVEDATA_SetCurrentBox(d->params->boxSave, d->curBox);
    PROCSYS_Delete((struct ProcSys *)d->procSys);
    PROCSYS_FreeProcWork(a);
    GFL_HEAP_DeleteChecked(0x4b);
    return 1;
}
