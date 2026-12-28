/*
 * patches: src/game/ov168/btlv_input.c BTLV_INPUT_StartScreenTransition BTLV_INPUT_InitButtonState
 *
 * A rotation battle's rotate buttons in the one-screen layout, as
 * stubs/ov/patch_ov094_btlv_input.c has them for Black: they go round, so
 * that one button reaches all three Pokemon, and the player's Pokemon turn
 * (ui/sets/battle/sprites.c) instead of the camera.  The DS layouts keep the
 * game's own: from the front either way, then only back, with the swing.
 *
 * symbols:
 *   GFL_HEAP_Alloc  0x0203A1FC  thumb  arm9
 *   TCB_AddTask  0x0203A614  thumb  arm9
 *   PALANM_RequestFadeOverwrite  0x020270F0  thumb  arm9
 *   BTL_POKEPARAM_GetMoveCount  0x021BAC48  thumb  ov167
 *   BTL_POKEPARAM_GetMovePP  0x021BAD28  thumb  ov167
 *   BTL_POKEPARAM_IsFainted  0x021BB368  thumb  ov167
 *   BTLV_EFFECT_StartEffect  0x021DF2C8  thumb  ov168
 *   BTLV_EFFECT_ResetIntroState  0x021E04B0  thumb  ov168
 *   BTLV_INPUT_ScreenResetTask  0x021ECDCC  thumb  ov168
 *   BTLV_INPUT_TaskEndClearBusyBit  0x021ECE94  thumb  ov168
 *   BTLV_INPUT_DrawWazaButtons  0x021ED81C  thumb  ov168
 *   BTLV_INPUT_CreateBackActor  0x021EEAFC  thumb  ov168
 *   BTLV_INPUT_RegisterTask  0x021EF3C0  thumb  ov168
 *   d_x220A38C  0x021F35D6  data
 *   d_x220A386  0x021F35DC  data
 *   d_x220A3E4  0x021F3658  data
 *   d_x220AEB0  0x021F41C8  data
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* BtlvInput, as far as the two functions read it (ov168/btlv_input_shared_types.h) */
typedef struct BtlvInput {
    void *taskMgr;              /* 0x000 */
    u8 pad_004[0x64 - 0x04];
    void *palAnm;               /* 0x064 */
    u32 flags;                  /* 0x068: bit 0 busy, bits 19-20 whose moves show (0 the front one's, 1 Rotate right's, 2 Rotate left's) */
    u8 pad_06c[0x220 - 0x6C];
    int struggle;               /* 0x220: 1 no usable move */
    u8 pad_224[0x2C4 - 0x224];
    u16 heap;                   /* 0x2C4 */
    u8 pad_2c6[0x2DE - 0x2C6];
    u8 enabled[8];              /* 0x2DE: the screen's buttons that take a press */
    u8 pad_2e6[0x330 - 0x2E6];
    void *pokeParam[3];         /* 0x330 */
    int moveFlags[3][4];        /* 0x33C */
} BtlvInput;

typedef char btlv_input_heap_at_0x2c4[sizeof(void *) != 4 || __builtin_offsetof(BtlvInput, heap) == 0x2C4 ? 1 : -1];
typedef char btlv_input_pokeparam_at_0x330[sizeof(void *) != 4 || __builtin_offsetof(BtlvInput, pokeParam) == 0x330 ? 1 : -1];
typedef char btlv_input_moveflags_at_0x33c[sizeof(void *) != 4 || __builtin_offsetof(BtlvInput, moveFlags) == 0x33C ? 1 : -1];

typedef struct MoveButtons {
    u16 move[4];
    u8 pp[4], pp_max[4];
    u8 pad10[8];
} MoveButtons;

struct TcbTask;
struct TcbSystem;
typedef void (*TcbFunc)(struct TcbTask *task, void *work);

extern int bw_rotation_preview_on(void);     /* sdk/ui_text.c */
extern const u8 d_x220A38C[][2];             /* whose moves show next: [now][Rotate left, Rotate right] */
extern const u8 d_x220A386[][2];             /* which of the two buttons take a press then */
extern const int d_x220A3E4[][2];            /* the camera's swing (an effect script) */
extern const char d_x220AEB0[];              /* the file's name, for the heap */

void *GFL_HEAP_Alloc(u32 heapId, u32 size, int clear, const char *site, u16 tag);
struct TcbTask *TCB_AddTask(struct TcbSystem *sys, TcbFunc func, void *work, u32 priority);
int PALANM_RequestFadeOverwrite(void *p, u16 mask, u16 col, short step, u8 b, u8 c, u16 d, void *ctx);
int BTL_POKEPARAM_GetMoveCount(void *pp);
u16 BTL_POKEPARAM_GetMovePP(void *pp, int idx, u8 *pp_now, u8 *pp_max);
int BTL_POKEPARAM_IsFainted(void *pp);
void BTLV_EFFECT_StartEffect(u32 scriptId);
void BTLV_EFFECT_ResetIntroState(int state);
void BTLV_INPUT_ScreenResetTask(struct TcbTask *task, void *arg);
void BTLV_INPUT_TaskEndClearBusyBit(void *task);
void BTLV_INPUT_DrawWazaButtons(BtlvInput *input, const MoveButtons *q);
void BTLV_INPUT_CreateBackActor(BtlvInput *input);
void BTLV_INPUT_RegisterTask(BtlvInput *input, void *taskFunc, void (*taskEnd)(void *));

static u32 shown_of(const BtlvInput *input)
{
    return (input->flags >> 19) & 3u;
}

/* A rotate button pressed (screen 5 Rotate left, 6 Rotate right): the next Pokemon's moves. */
void BTLV_INPUT_StartScreenTransition(BtlvInput *input, int screen)
{
    static const u8 k_ring[3][2] = { { 2, 1 }, { 0, 2 }, { 1, 0 } };
    void **task = GFL_HEAP_Alloc((input->heap & 0x7FFFu) | 0x8000u, 0x24, 1, d_x220AEB0, 0x10E0);
    const u32 now = shown_of(input);
    const int round = bw_rotation_preview_on() && now < 3u;
    const u32 next = round ? k_ring[now][screen - 5] : d_x220A38C[now][screen - 5];

    input->flags = (input->flags & ~(3u << 19)) | ((next & 3u) << 19) | 1u;
    task[0] = input;
    BTLV_INPUT_RegisterTask(input, TCB_AddTask((struct TcbSystem *)input->taskMgr, BTLV_INPUT_ScreenResetTask, task, 1),
                            BTLV_INPUT_TaskEndClearBusyBit);
    BTLV_EFFECT_ResetIntroState(2);
    if (!round) {
        BTLV_EFFECT_StartEffect((u32)d_x220A3E4[now][screen - 5]);
    }
}

/* The move buttons are dimmed when no move can be chosen. */
static void dim_moves(BtlvInput *input, u8 level)
{
    PALANM_RequestFadeOverwrite(input->palAnm, 2, 0x3E00, 0, level, level, 0, input->taskMgr);
    PALANM_RequestFadeOverwrite(input->palAnm, 8, 0x700, 0, level, level, 0, input->taskMgr);
}

/* The move screen's buttons for the Pokemon whose moves show. */
void BTLV_INPUT_InitButtonState(BtlvInput *input)
{
    const u32 now = shown_of(input);
    void *poke = input->pokeParam[now];
    const int fainted = BTL_POKEPARAM_IsFainted(poke);
    MoveButtons q = { { 0 }, { 0 }, { 0 }, { 0 } };
    int i;

    for (i = 0; i < BTL_POKEPARAM_GetMoveCount(poke); i++) {
        q.move[i] = BTL_POKEPARAM_GetMovePP(poke, i, &q.pp[i], &q.pp_max[i]);
    }
    BTLV_INPUT_DrawWazaButtons(input, &q);
    for (i = 0; i < 2; i++) {
        input->enabled[5 + i] = d_x220A386[now][i];
    }
    if (bw_rotation_preview_on() && (input->enabled[5] || input->enabled[6])) {
        input->enabled[5] = input->enabled[6] = 1;
    }
    input->struggle = !fainted;
    for (i = 0; i < 4; i++) {
        if (input->moveFlags[now][i] == 1) {
            input->struggle = 0;
        }
        if (fainted) {
            input->enabled[i] = 0;
        }
    }
    if (input->struggle) {
        input->enabled[0] = 1;
        BTLV_INPUT_CreateBackActor(input);
    }
    dim_moves(input, fainted || input->struggle ? 8 : 0);
}
