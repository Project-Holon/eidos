/*
 * patches: src/game/ov167/btlv_core.c BTLV_CORE_StartYesNoMenu
 *
 * symbols:
 *   BTLV_SCD_OpenChoiceScreen  0x0689B700  thumb  ov169
 *
 * The battle's two answers, kept for the one-screen interface
 * (sdk/battle_yesno.c).  The game frees them as soon as the choice screen
 * has drawn them, and the interface reads them while the choice is open.
 * Black's is in stubs/ov/patch_ov093_btlv_core.c, together with a mod's
 * question, which this game does not have yet.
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
