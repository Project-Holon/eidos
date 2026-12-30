/*
 * patches: src/game/ov167/btlv_core.c BTLV_CORE_StartYesNoMenu
 *
 * symbols:
 *   BTLV_SCD_OpenChoiceScreen  0x0689B700  thumb  ov169
 *   BTLV_INPUT_GetScreen  0x021EB7BC  thumb  ov168
 *   BTLV_INPUT_IsInputBlocked  0x021EB798  thumb  ov168
 *
 * The battle's two answers, kept for the one-screen interface
 * (sdk/battle_yesno.c).  The game frees them as soon as the choice screen
 * has drawn them, and the interface reads them while the choice is open.
 * And whether a mod's question may open that choice now
 * (BTLV_CORE_CanAskModQuestion, which patch_ov167_btlv_scu_message.c asks).
 * Black's is stubs/ov/patch_ov093_btlv_core.c.
 */

typedef unsigned short u16;
typedef unsigned int u32;

struct BtlvCore;
struct BtlvMessage;
struct BtlvAuxView;
struct Strbuf;

typedef struct BtlvYesNoWork {
    struct Strbuf *yesText;
    struct Strbuf *noText;
    u32 mode;
} BtlvYesNoWork;

extern void *BTLV_CORE_GetTaskWork(struct BtlvCore *core, int size);
extern struct Strbuf *STRBUF_Create(u32 capacity, u32 heapId);
extern void BTLV_CORE_BuildMessage(struct BtlvMessage *msg, struct Strbuf *buf);
extern void BTLV_SCD_OpenChoiceScreen(struct BtlvAuxView *view, BtlvYesNoWork *value);
extern u32 GFL_HEAP_Free(void *block);

extern int bw_battle_yesno_on(void);
extern void *bw_battle_yesno_keep(int which, const void *record);

/* BtlvCore (ov167/btlv_core_types.h): auxView 0x1C4, heapId 0x1C8. */
void BTLV_CORE_StartYesNoMenu(struct BtlvCore *core, struct BtlvMessage *yesMsg, struct BtlvMessage *noMsg, u32 mode)
{
    BtlvYesNoWork *work = BTLV_CORE_GetTaskWork(core, 12);
    const u32 heap = (*(const u16 *)((const char *)core + 0x1C8) & 0x7FFFu) | 0x8000u;
    struct Strbuf *yes, *no;

    work->yesText = yes = STRBUF_Create(0x20, heap);
    work->noText = no = STRBUF_Create(0x20, heap);
    work->mode = mode;
    BTLV_CORE_BuildMessage(yesMsg, yes);
    BTLV_CORE_BuildMessage(noMsg, no);
    BTLV_SCD_OpenChoiceScreen(*(struct BtlvAuxView **)((char *)core + 0x1C4), work);
    if (bw_battle_yesno_on()) {
        work->yesText = bw_battle_yesno_keep(0, yes);
        work->noText = bw_battle_yesno_keep(1, no);
    }
    GFL_HEAP_Free(yes);
    GFL_HEAP_Free(no);
}

extern int BTLV_INPUT_GetScreen(void *input);
extern int BTLV_INPUT_IsInputBlocked(void *input);

/* The game asks its own questions only where its touch screen holds no menu,
 * so a mod's waits for that too: the input module is there, no screen of it is
 * open (0) and it is not in the middle of a change.  BtlvAuxView
 * (ov169/btlv_scd_types.h): input 0xBC. */
int BTLV_CORE_CanAskModQuestion(struct BtlvCore *core)
{
    const char *aux = core != 0 ? *(const char *const *)((const char *)core + 0x1C4) : 0;
    void *input = aux != 0 ? *(void *const *)(aux + 0xBC) : 0;

    return input != 0 && BTLV_INPUT_GetScreen(input) == 0 && BTLV_INPUT_IsInputBlocked(input) == 0;
}
