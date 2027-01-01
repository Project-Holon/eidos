/*
 * patches: src/game/ov255/box2_main.c BOX2_MAIN_Init BOX2_MAIN_Main BOX2_MAIN_Exit
 *
 * The PC boxes in the one-screen layout, as stubs/ov/patch_ov170_box2_main.c
 * has them for Black: the port's own box program (engine/ui/pc_box.c) runs in
 * the place of the game's two-screen one.  The layout in use when the box
 * opens decides; with two screens the three functions do what the game's do,
 * word for word.  This game sets its modes with a function of its own.
 *
 * symbols:
 *   GFL_HEAP_CreateChildHeap  0x0203A15C  thumb
 *   MI_CpuFill8  0x020787A8  arm
 *   PROCSYS_AllocProcWork  0x0203AAEC  thumb
 *   PROCSYS_Create  0x0203A970  thumb
 *   PROCSYS_Main  0x0203A978  thumb
 *   GFL_HEAP_DeleteChecked  0x0203A1D0  thumb
 *   PROCSYS_Delete  0x0203A980  thumb
 *   PROCSYS_FreeProcWork  0x0203AB10  thumb
 *   BOX_SAVEDATA_GetCurrentBox  0x0200795C  thumb
 *   BOX_SAVEDATA_GetUsableBoxCount  0x02007968  thumb
 *   BOX_SAVEDATA_CountPokemonInBox  0x02007B90  thumb
 *   BOX_SAVEDATA_UnlockBoxes  0x02007978  thumb
 *   BOX_SAVEDATA_SetCurrentBox  0x02007AD4  thumb
 *   BOX2_MAIN_InitModes  0x021BBFEC  thumb  ov255
 *   BOX2_SEQ_UpdatePrintQueue  0x021C28A8  thumb  ov255
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct Proc;
struct ProcSys;

/* BoxParam (src/game/ov255/box2_param_types.h), as far as this reads it */
typedef struct BoxParam {
    void *gameData;
    void *boxSave;
} BoxParam;

/* BoxTask (src/game/ov255/box2_types.h) */
typedef struct BoxTask {
    BoxParam *params;               /* 0x00 */
    void *procSys;                  /* 0x04 */
    int subState;                   /* 0x08 */
    void *subArgs;                  /* 0x0C */
    u8 pad_10[4];
    u8 curBox;                      /* 0x14 */
    u8 boxLimit;                    /* 0x15 */
    u8 cursorSlot;                  /* 0x16 */
    u8 heldSlot;                    /* 0x17 */
    u8 pad_18[0x10];
    int state;                      /* 0x28 */
    void *work;                     /* 0x2C */
    u8 search[8];                   /* 0x30 */
} BoxTask;

typedef char box_task_is_0x38[sizeof(void *) != 4 || sizeof(BoxTask) == 0x38 ? 1 : -1];

typedef enum { B0 = 0, B8 = 8, B16 = 16 } Bound;

void GFL_HEAP_CreateChildHeap(u32 parentHeapId, u32 newHeapId, u32 size);
void *PROCSYS_AllocProcWork(struct Proc *proc, u32 size, u32 heapId);
u32 BOX_SAVEDATA_GetCurrentBox(void *gameData);
u8 BOX_SAVEDATA_GetUsableBoxCount(void *gameData);
int BOX_SAVEDATA_CountPokemonInBox(void *gameData, u32 box);
u8 BOX_SAVEDATA_UnlockBoxes(void *gameData);
void *PROCSYS_Create(int heapId);
unsigned int PROCSYS_Main(struct ProcSys *sys);
void BOX2_MAIN_InitModes(BoxTask *task);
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
    GFL_HEAP_CreateChildHeap(1,75,0x10000);
    p = PROCSYS_AllocProcWork(manager,sizeof(BoxTask),75);
    MI_CpuFill8((void *)p,0,sizeof(BoxTask));
    *(void ** *)&((BoxTask *)p)->params = context;
    ((BoxTask *)p)->curBox = BOX_SAVEDATA_GetCurrentBox(context[1]);
    ((BoxTask *)p)->boxLimit = BOX_SAVEDATA_GetUsableBoxCount(((BoxTask *)p)->params->boxSave);
    ((BoxTask *)p)->heldSlot = 255;
    ((BoxTask *)p)->state = 11;
    if (((BoxTask *)p)->boxLimit != 24) {
        if (((BoxTask *)p)->boxLimit == 8) max = B8;
        else if (((BoxTask *)p)->boxLimit == 16) max = B16;
        for (i=0;i<max;i++) {
            if (BOX_SAVEDATA_CountPokemonInBox(((BoxTask *)p)->params->boxSave,i) == 0) break;
        }
        if (i == max) ((BoxTask *)p)->boxLimit = BOX_SAVEDATA_UnlockBoxes(((BoxTask *)p)->params->boxSave);
    }
    BOX2_MAIN_InitModes((BoxTask *)p);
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
