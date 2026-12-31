/*
 * engine/ui/pc_box.c -- the PC boxes' program in the one-screen layout
 * (engine/ui/pc_box.h).
 *
 * The game's box application (overlay 170, BOX2) is a screen of its own on
 * the DS's two screens: it loads its graphics, runs a state machine of a
 * hundred states that each read the touch screen and the keys, and changes
 * the save through a handful of functions.  The one-screen layout draws its
 * own interface (engine/ui/recipe_pc.c), so here the state machine and the
 * graphics do not run at all.  This program takes their place on the proc
 * the field starts (the proc's functions are patched,
 * stubs/ov/patch_ov170_box2_main.c): it keeps the box the player looks at,
 * takes the interface's requests one at a time on the game's thread, and
 * applies each with the game's own functions in the order BOX2 does.
 *
 *   rules       BOX2_MAIN_HandleMonPickup, its result codes (pcbox_check_move)
 *   a move      BOX2_MAIN_UpdateBoxSlots and the six functions it calls, the
 *               Shaymin form (BOX2_MAIN_ResetShayminFormInBox,
 *               BOX2_MAIN_MovePartyMonToListedBox)
 *   a release   BOX2_SEQ_StateConfirmRelease (its checks), BOX2_MAIN_ClearSlot
 *   marks       BOX2_SEQ (the marking panel's write: parameter 11)
 *   items       BOX2_SEQ_StateMoveItemScroll (two Pokemon trade items),
 *               BOX2_SEQ_StateUseItem (an item into the bag),
 *               BOX2_SEQ_StatePmVoiceMenuB..D (an item from the bag), and
 *               BOX2_MAIN_SyncItemForm after each (Arceus, Genesect,
 *               Giratina)
 *   summary     BOX2_MAIN_PushPartyScene / PushPartySceneB (overlay 131)
 *   bag         BOX2_MAIN_PushBagScene / PopSubArgs (overlay 70, mode 2)
 *   name        BOX2_MAIN_PushNameScene / PopNameScene (overlay 194)
 *   wallpaper   BOX2_SEQ_StateFadeBox (BOX_SAVEDATA_SetWallpaper), the
 *               lists BOX2_SEQ_StateMoveMenuC offers
 *   tuck in     BOX2_SEQ_StateMenuItems' checks, BOX2_SEQ_SaveMenuPosAndExit
 *   leaving     BoxParam.result as the two exit buttons set it, Chatot's
 *               voice (BOX2_MAIN_ClearPerapVoiceIfNoChatot),
 *               BOX2_MAIN_Exit
 *
 * The mod events the box screen fires keep their meaning: box.deposit,
 * box.withdraw and mon.release are fired here with the same payloads
 * (sdk/mod_event_mon.c), a refusal leaves the Pokemon where it was, and the
 * party's own swap stays inside a box move (the box update's scope is
 * pushed around a move, as BOX2_MAIN_UpdateBoxSlots runs it), as does the
 * source of an item put back in the bag (BOX2_SEQ_StateUseItem's scope).
 *
 * The program's state is the proc's work (PcBoxWork), allocated as BOX2
 * allocates its BoxTask and shaped like it where the interface's other
 * recipes look: the proc system the summary, the bag and the name entry run
 * on is at +0x04 (engine/ui/party/, recipe_bag.c).
 */

#include <string.h>
#include "game_addr.h"

#include "pc_box.h"
#include "egg_repair.h"


typedef uintptr_t PcbArg;

/* ------------------------------------------------------------------ */
/* The game's functions                                                 */
/* ------------------------------------------------------------------ */

extern void *BOX_SAVEDATA_GetPokemon(void *boxSave, u32 box, u32 slot);
extern int   BOX_SAVEDATA_SetPokemon(void *boxSave, u32 box, u32 slot, const void *mon);
extern void  BOX_SAVEDATA_ClearPokemon(void *boxSave, u32 box, u32 slot);
extern void  BOX_SAVEDATA_SwapPokemon(void *boxSave, u32 box1, u32 slot1, u32 box2, u32 slot2);
extern int   BOX_SAVEDATA_AddPokemonToBox(void *boxSave, u32 box, const void *mon);
extern int   BOX_SAVEDATA_CountPokemonInBox(void *boxSave, u32 box);
extern u32   BOX_SAVEDATA_GetCurrentBox(void *boxSave);
extern void  BOX_SAVEDATA_SetCurrentBox(void *boxSave, u32 box);
extern u8    BOX_SAVEDATA_GetUsableBoxCount(void *boxSave);
extern u8    BOX_SAVEDATA_UnlockBoxes(void *boxSave);
extern u8    BOX_SAVEDATA_GetWallpaper(void *boxSave, u32 box);
extern void  BOX_SAVEDATA_SetWallpaper(void *boxSave, u32 box, u8 wallpaper);
extern void  BOX_SAVEDATA_GetBoxName(void *boxSave, u32 box, void *strbuf);
extern void  BOX_SAVEDATA_SetBoxName(void *boxSave, u32 box, const void *strbuf);
extern void *BOX_SAVEDATA_GetHeader(void *boxSave);
extern int   BOX_SAVEDATA_CheckFlags(void *boxSave, u32 bits);
extern u32   POKEPARTY_GetCount(void *party);
extern void *POKEPARTY_GetMember(void *party, u32 pos);
extern u32   POKEPARTY_RemoveMember(void *party, s32 pos);
extern void  POKEPARTY_SetMember(void *party, u32 pos, const void *member);
extern u32   POKEPARTY_Add(void *party, const void *member);
extern u32   POKEPARTY_SwapMembers(void *party, u32 pos1, u32 pos2, u32 heap);
extern u32   POKE_TOOL_GetBoxValue(void *boxMon, u32 paramId, PcbArg arg);
extern void  POKE_TOOL_SetBoxValue(void *boxMon, u32 paramId, PcbArg value);
extern u32   POKE_TOOL_GetPartyValue(void *partyMon, u32 paramId, PcbArg arg);
extern void *POKE_TOOL_CastToBoxParam(void *partyMon);
extern void *POKE_TOOL_GetBoxParam(void *partyMon);
extern void *POKE_TOOL_CreateFromBoxParam(void *boxMon, u16 heapId);
extern u32   POKE_TOOL_ChangeForm(void *partyMon, u32 form);
extern int   POKE_TOOL_ChangeBoxForm(void *boxMon, int form);
extern void  POKE_TOOL_RecalcParam(void *partyMon);
extern u32   POKE_TOOL_DecodePartyParam(void *partyMon);
extern u32   POKE_TOOL_EncodePartyParam(void *partyMon, u32 didDecode);
extern unsigned int POKE_TOOL_GetPlateTypeForwarder(unsigned int item);
extern u32   POKE_TOOL_GetBoxParamIndex(u32 item);
extern void *ZUKAN_SAVE_GetFromGameData(void *gameData);
extern void  ZUKAN_SAVE_RegisterSeen(void *zukan, void *mon);
extern u32   FILE_UTIL_IsMailItem(u16 itemId);
extern u32   MYITEM_SAVEDATA_AddItem(void *bag, u16 itemId, u16 quantity, u16 heapId);
extern u32   MYITEM_SAVEDATA_RemoveItem(void *bag, u16 itemId, u16 quantity, u16 heapId);
extern void *BAG_PARAM_Create(const void *gameData, u8 *itemCheck, int mode, int heapId);
extern void *NAMEIN_SETUP_CreateArgs(unsigned short heapId, int kind, short species, short traits, int maxLen,
                                     void *initialName, void *pokedex);
extern void  NAMEIN_SETUP_FreeArgs(void *args);
extern void *MISC_GetBlock(void *save);
extern void *GAME_DATA_GetSaveControl(void *gameData);
extern void *GAME_DATA_GetPerapVoiceSave(void *gameData);
extern void  PERAPVOICE_ClearIfNoChatot(void *voice, void *party);
extern u32   DREAM_WORLD_SAVE_TestBit(const u8 *bits, int n);
extern void *STRBUF_Create(u32 capacity, u16 heapId);
extern void  STRBUF_Delete(void *str);
extern void  PROCSYS_Push(void *sys, u32 overlayId, const void *data, void *procWork);
extern void *PROCSYS_Create(int heapId);
extern unsigned int PROCSYS_Main(void *sys);
extern void  PROCSYS_Delete(void *sys);
extern void *PROCSYS_AllocProcWork(void *proc, u32 size, u32 heapId);
extern void  PROCSYS_FreeProcWork(void *proc);
extern void  GFL_HEAP_CreateChildHeap(u32 parentHeapId, u32 newHeapId, u32 size);
extern void  GFL_HEAP_DeleteChecked(u32 heapId);
extern void *GFL_HEAP_Alloc(u16 heapId, u32 size, int clear, const char *file, u16 line);
extern u32   GFL_HEAP_Free(void *mem);
extern void  WIPE_SYS_Start(void *divisionMode, u32 mainPattern, u32 subPattern, u16 color, u32 frames, u32 wait,
                            u32 heapId);
extern u32   WIPE_SYS_EndCheck(void);
#include "core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

/* the one-screen layout is on (engine/ui/core/) */
extern int eidos_ui_enabled(void);

/* the mod events (sdk/mod_event_mon.c, sdk/mod_event.c) */
extern int  bw_mod_event_box_deposit(void *party, u32 party_pos, u32 box, u32 slot);
extern int  bw_mod_event_box_withdraw(void *box_save, u32 box, u32 slot);
extern int  bw_mod_event_box_release(void *box_save, void *party, u32 box, u32 slot);
extern void bw_mod_event_push(unsigned int region, unsigned int addr);
extern void bw_mod_event_pop(void);

/* BOX2's heaps: its task's (75), and the work heap its moves make Pokemon in (76) */
#define HEAP_TASK       75
#define HEAP_WORK       76
#define HEAP_WORK_LOW   0x804C          /* the same heap, from its end */

/* The sub screens' programs: overlay and ProcData (Black addresses; the
 * port maps the DS's addresses one to one) */
#define OVL_SUMMARY     131             /* gPokeStatusProcData */
#define PD_SUMMARY      GA_OV131_PROC_SUMMARY
#define OVL_BAG         70              /* gItemMenuProcData */
#define PD_BAG          GA_OV070_PROC_BAG
#define OVL_NAME        194             /* gNameInProcData */
#define PD_NAME         GA_OV194_PROC_NAME

/* the box overlay's functions whose scope the mod events read */
#define OVL_BOX         170u
#define ADDR_UPDATE_BOX_SLOTS   GA_OV170_UPDATE_SLOTS     /* BOX2_MAIN_UpdateBoxSlots */
#define ADDR_STATE_USE_ITEM     GA_OV170_STATE_USE_ITEM     /* BOX2_SEQ_StateUseItem */

/* Pokemon parameters (POKE_TOOL_GetBoxValue) */
#define P_SPECIES       0x05
#define P_ITEM          0x06
#define P_MARKS         0x0B
#define P_EGG           0x4C
#define P_FORM          0x6F
#define P_HP            0xA0
#define P_EXISTS        0xA9

#define SPECIES_GIRATINA 487
#define SPECIES_ARCEUS   493
#define SPECIES_SHAYMIN  492
#define SPECIES_GENESECT 649
#define ITEM_GRISEOUS_ORB 112

/* BoxParam (src/game/ov170/box2_param_types.h) */
typedef struct PcBoxParam {
    void *gameData;                 /* 0x00 */
    void *boxSave;                  /* 0x04 */
    void *party;                    /* 0x08: the Battle Box's party in mode 4 */
    void *myItem;                   /* 0x0C */
    u8 *myStatus;                   /* 0x10 */
    int linkMode;                   /* 0x14: the Battle Box is locked */
    void *config;                   /* 0x18 */
    u32 natDex;                     /* 0x1C */
    u8 *pickerBuffer;               /* 0x20: the Game Sync's sleepy Pokemon */
    int mode;                       /* 0x24 */
    u16 result;                     /* 0x28 */
    u8 pickedBox;                   /* 0x2A */
    u8 pickedSlot;                  /* 0x2B */
} PcBoxParam;

/* PStatusProcParam (src/game/ov131/p_status_types.h) */
typedef struct PcbStatusParam {
    void *ppd;                      /* 0x00 */
    void *callerData;               /* 0x04 */
    void *config;                   /* 0x08 */
    u8 ppt;                         /* 0x0C: 1 the party, 2 a box's 30 slots */
    u8 mode;                        /* 0x0D */
    u8 max;                         /* 0x0E */
    u8 pos;                         /* 0x0F: shown first, and where it ended */
    u8 page;                        /* 0x10 */
    u8 retMovePos;                  /* 0x11 */
    u8 retSel;                      /* 0x12 */
    u8 pad_13;
    u16 newMove;                    /* 0x14 */
    u8 pad_16[2];
    u32 isNationalDex;              /* 0x18 */
    u8 pad_1C[4];
    int canUseButtons;              /* 0x20 */
    int forceExit;                  /* 0x24 */
} PcbStatusParam;

#define BAGPARAM_ITEM   0x38        /* BagParam.itemId (src/game/arm9/bag_param_types.h) */
#define NAMEIN_DONE     0x1C        /* BoxNameArgs.done: 0 a name was entered */
#define NAMEIN_TEXT     0x20        /* BoxNameArgs.text */

enum { SUB_NONE, SUB_SUMMARY, SUB_BAG, SUB_NAME };

/* The proc's work.  params and procSys stand where BoxTask has them. */
typedef struct PcBoxWork {
    PcBoxParam *params;             /* 0x00 */
    void *procSys;                  /* 0x04 */
    int sub;                        /* the sub screen up: SUB_* */
    void *subArgs;
    void *subText;                  /* the name entry's text */
    int subSlot, subBox;            /* the Pokemon or box it is for */
    int leave;                      /* finish once the screen is dark */
    int phase;                      /* PH_* */
    int pend, pendSlot, pendBox;    /* the sub screen to open once the screen is dark */
} PcBoxWork;

/* The screen's fades, as BOX2 does them (BOX2_SEQ_StartWipeWhite when it
 * opens and when a sub screen is back, BOX2_SEQ_StartWipeBlack before a sub
 * screen and before it closes) */
enum { PH_START, PH_FADE_IN, PH_IDLE, PH_FADE_OUT_SUB, PH_SUB, PH_FADE_OUT_LEAVE };

static void fade(int in)
{
    {
        WIPE_SYS_Start(0, in ? 1u : 0u, in ? 1u : 0u, 0, 6, 1, HEAP_WORK);
    }
}

static int fade_done(void)
{
    return WIPE_SYS_EndCheck() == 1;
}

static PcBoxWork *volatile g_w;
static int g_cur_box;
static int g_box_limit;
static int g_summary_pos = -1;
static u32 g_subs_done;
static u32 g_session;

/* The interface's request, taken by the game's thread */
typedef struct PcbReq {
    volatile u32 posted;
    volatile u32 done;
    volatile int code;
    int kind, a, b, c, d;
} PcbReq;

static PcbReq g_req;

static const char k_file[] = "engine/ui/pc_box.c";

/* ------------------------------------------------------------------ */
/* Reading the data                                                     */
/* ------------------------------------------------------------------ */

static PcBoxParam *params(void)
{
    PcBoxWork *w = g_w;

    return w != NULL ? w->params : NULL;
}

int pcbox_owns(const void *work)
{
    return work != NULL && work == (const void *)g_w;
}

int pcbox_party_count(void)
{
    PcBoxParam *p = params();

    if (p == NULL || p->party == NULL) {
        return 0;
    }
    return (int)POKEPARTY_GetCount(p->party);
}

void *pcbox_party_mon(int slot)
{
    PcBoxParam *p = params();
    int i = slot - PCB_SLOT_PARTY0;

    if (p == NULL || i < 0 || i >= pcbox_party_count()) {
        return NULL;
    }
    return POKEPARTY_GetMember(p->party, (u32)i);
}

/* A place's box data (BOX2_MAIN_GetMonAt), NULL when there is no record. */
static void *mon_at(int slot, int box)
{
    PcBoxParam *p = params();

    if (p == NULL || slot < 0 || slot >= PCB_SLOT_COUNT) {
        return NULL;
    }
    if (slot >= PCB_SLOT_PARTY0) {
        void *pp = pcbox_party_mon(slot);

        return pp != NULL ? POKE_TOOL_CastToBoxParam(pp) : NULL;
    }
    if (box < 0 || box >= PCB_BOXES_MAX) {
        return NULL;
    }
    return BOX_SAVEDATA_GetPokemon(p->boxSave, (u32)box, (u32)slot);
}

/* A value of a place's Pokemon (BOX2_MAIN_GetPartyValueAt): the party
 * reads its full data, a box its box data. */
static u32 value_at(int slot, int box, u32 param)
{
    if (slot >= PCB_SLOT_PARTY0) {
        void *pp = pcbox_party_mon(slot);

        return pp != NULL ? POKE_TOOL_GetPartyValue(pp, param, 0) : 0;
    }
    {
        void *m = mon_at(slot, box);

        return m != NULL ? POKE_TOOL_GetBoxValue(m, param, 0) : 0;
    }
}

/* A Bad Egg of the binding move fault has species 0, which the game takes for
 * an empty slot.  Here it is shown, it stays where it is
 * (pcbox_check_move), and RESTORE makes it a Pokemon again. */
int pcbox_egg(int slot, int box)
{
    return bw_zero_egg_read(mon_at(slot, box), NULL);
}

void *pcbox_mon(int slot, int box)
{
    void *m = mon_at(slot, box);

    return m != NULL && (POKE_TOOL_GetBoxValue(m, P_EXISTS, 0) != 0 || pcbox_egg(slot, box)) ? m : NULL;
}

u32 pcbox_mon_value(int slot, int box, u32 param)
{
    void *m = pcbox_mon(slot, box);

    return m != NULL ? POKE_TOOL_GetBoxValue(m, param, 0) : 0;
}

static int exists(int slot, int box)
{
    return pcbox_mon(slot, box) != NULL;
}

int pcbox_box_count(int box)
{
    PcBoxParam *p = params();

    if (p == NULL || box < 0 || box >= PCB_BOXES_MAX) {
        return 0;
    }
    return BOX_SAVEDATA_CountPokemonInBox(p->boxSave, (u32)box);
}

int pcbox_wallpaper(int box)
{
    PcBoxParam *p = params();

    return p != NULL ? BOX_SAVEDATA_GetWallpaper(p->boxSave, (u32)box) : 0;
}

/* The wallpapers BOX2_SEQ_StateMoveMenuC offers: the sixteen of the four
 * scenery groups, the first four special ones when the save's flag 1 is
 * set, the next four when flag 2 is set too. */
int pcbox_wallpaper_count(void)
{
    PcBoxParam *p = params();
    int n = 16;

    if (p == NULL) {
        return n;
    }
    if (BOX_SAVEDATA_CheckFlags(p->boxSave, 1) == 1) {
        n += 4;
        if (BOX_SAVEDATA_CheckFlags(p->boxSave, 2) == 1) {
            n += 4;
        }
    }
    return n;
}

/* The box names follow the save's header: a count word, then 24 names of
 * 20 code units (BoxSaveHeader). */
int pcbox_box_name(int box, u16 *out, int cap)
{
    PcBoxParam *p = params();
    const u8 *h;
    int i;

    if (cap > 0) {
        out[0] = 0xFFFF;
    }
    if (p == NULL || box < 0 || box >= PCB_BOXES_MAX) {
        return 0;
    }
    h = (const u8 *)BOX_SAVEDATA_GetHeader(p->boxSave);
    if (h == NULL) {
        return 0;
    }
    for (i = 0; i < 20 && i < cap - 1; i++) {
        u16 u = (u16)(h[4 + box * 40 + 2 * i] | (h[5 + box * 40 + 2 * i] << 8));

        out[i] = u;
        if (u == 0xFFFF || u == 0) {
            break;
        }
    }
    if (i < cap) {
        out[i] = 0xFFFF;
    }
    return i > 0;
}

int pcbox_current_box(void)
{
    return g_cur_box;
}

void pcbox_set_current_box(int box)
{
    if (box >= 0 && box < g_box_limit) {
        g_cur_box = box;
    }
}

int pcbox_sleepy(int slot, int box)
{
    PcBoxParam *p = params();

    return p != NULL && p->pickerBuffer != NULL &&
           DREAM_WORLD_SAVE_TestBit(p->pickerBuffer, (int)value_at(slot, box, P_SPECIES)) == 1;
}

void pcbox_view(PcBoxView *v)
{
    PcBoxWork *w = g_w;

    memset(v, 0, sizeof(*v));
    v->summary_pos = -1;
    if (w == NULL || w->params == NULL) {
        return;
    }
    v->active = 1;
    v->sub = w->sub != SUB_NONE;
    v->mode = w->params->mode;
    v->box_limit = g_box_limit;
    v->locked = w->params->mode == PCB_MODE_BATTLE_BOX && w->params->linkMode == 1;
    v->busy = g_req.posted != g_req.done;
    v->done_seq = g_req.done;
    v->done_code = g_req.code;
    v->done_kind = g_req.kind;
    v->summary_pos = g_summary_pos;
    v->subs_done = g_subs_done;
    v->session = g_session;
    v->game_data = w->params->gameData;
    v->box_save = w->params->boxSave;
    v->party = w->params->party;
}

/* ------------------------------------------------------------------ */
/* The rules                                                            */
/* ------------------------------------------------------------------ */

/* Another party member able to battle: not an egg, HP left
 * (BOX2_MAIN_HasOtherTradable). */
static int other_fighter(int skip)
{
    int i, n = pcbox_party_count();

    for (i = 0; i < n; i++) {
        if (i != skip) {
            void *m = pcbox_party_mon(PCB_SLOT_PARTY0 + i);

            if (m != NULL && POKE_TOOL_GetPartyValue(m, P_EGG, 0) == 0 && POKE_TOOL_GetPartyValue(m, P_HP, 0) != 0) {
                return 1;
            }
        }
    }
    return 0;
}

static int is_mail(u32 item)
{
    return FILE_UTIL_IsMailItem((u16)item) == 1;
}

/*
 * BOX2_MAIN_HandleMonPickup for a Pokemon at (from, from_box) going to
 * (to, to_box), or, with to < 0, into box to_box's first free slot (BOX2's
 * "listed box").  The game's order of checks, its codes.
 */
int pcbox_check_move(int from, int from_box, int to, int to_box)
{
    PcBoxParam *p = params();
    u32 m;
    int mode4;

    if (p == NULL || !exists(from, from_box)) {
        return PCB_NO_EMPTY;
    }
    if ((from < PCB_SLOT_PARTY0 || to < PCB_SLOT_PARTY0) &&
        (pcbox_egg(from, from_box) || (to >= 0 && pcbox_egg(to, to_box)))) {
        return PCB_NO_EGG_BATTLE_BOX;   /* Eggs cannot be selected!: only within the party */
    }
    mode4 = p->mode == PCB_MODE_BATTLE_BOX;
    if (to < 0) {
        if (to_box < 0 || to_box >= g_box_limit || pcbox_box_count(to_box) == 30) {
            return PCB_NO_BOX_FULL;
        }
        if (from >= PCB_SLOT_PARTY0) {
            if (!other_fighter(from - PCB_SLOT_PARTY0)) {
                return PCB_NO_LAST;
            }
            if (is_mail(value_at(from, from_box, P_ITEM))) {
                return PCB_NO_MAIL;
            }
        }
        m = 0;
    } else {
        m = value_at(to, to_box, P_EXISTS);
    }
    if (mode4) {
        if (p->linkMode == 1) {
            return PCB_NO_LOCKED;
        }
        if (from < PCB_SLOT_PARTY0 && to >= PCB_SLOT_PARTY0 && value_at(from, from_box, P_EGG) != 0) {
            return PCB_NO_EGG_BATTLE_BOX;
        }
        if (from >= PCB_SLOT_PARTY0 && to >= 0 && to < PCB_SLOT_PARTY0 && m != 0 &&
            value_at(to, to_box, P_EGG) != 0) {
            return PCB_NO_EGG_BATTLE_BOX;
        }
    }
    if (from >= PCB_SLOT_PARTY0) {
        if (!other_fighter(from - PCB_SLOT_PARTY0)) {
            if (m == 0) {
                if (to < PCB_SLOT_PARTY0 && !mode4) {
                    return PCB_NO_LAST;
                }
            } else if (to < PCB_SLOT_PARTY0 && value_at(to, to_box, P_EGG) != 0 && !mode4) {
                return PCB_NO_LAST;
            }
        }
        if (to >= 0 && to < PCB_SLOT_PARTY0 && is_mail(value_at(from, from_box, P_ITEM))) {
            return PCB_NO_MAIL;
        }
    } else if (to >= PCB_SLOT_PARTY0 && m != 0) {
        if (is_mail(value_at(to, to_box, P_ITEM))) {
            return PCB_NO_MAIL;
        }
        if (value_at(from, from_box, P_EGG) != 0 && !other_fighter(to - PCB_SLOT_PARTY0) && !mode4) {
            return PCB_NO_LAST;
        }
    }
    if (to >= PCB_SLOT_PARTY0 && from < PCB_SLOT_PARTY0 && m == 0 &&
        pcbox_party_count() >= 6) {
        return PCB_NO_PARTY_FULL;
    }
    return PCB_OK;
}

/* BOX2_SEQ_StateConfirmRelease's checks */
int pcbox_check_release(int slot, int box)
{
    PcBoxParam *p = params();

    if (p == NULL || !exists(slot, box)) {
        return PCB_NO_EMPTY;
    }
    if (slot >= PCB_SLOT_PARTY0) {
        if (!other_fighter(slot - PCB_SLOT_PARTY0)) {
            return PCB_NO_LAST;
        }
        if (is_mail(value_at(slot, box, P_ITEM))) {
            return PCB_NO_MAIL;
        }
    }
    if (value_at(slot, box, P_EGG) != 0) {
        return PCB_NO_EGG;
    }
    return PCB_OK;
}

/* An item leaving (take) or reaching a Pokemon: the box screen's refusals
 * (message bank 10: 31 an Egg, 22 and 43 Mail, 54 the locked Battle Box) */
int pcbox_check_item(int slot, int box, int take)
{
    PcBoxParam *p = params();

    if (p == NULL || !exists(slot, box)) {
        return PCB_NO_EMPTY;
    }
    if (p->mode == PCB_MODE_BATTLE_BOX && p->linkMode == 1) {
        return PCB_NO_LOCKED_ITEMS;
    }
    if (value_at(slot, box, P_EGG) != 0) {
        return PCB_NO_EGG;
    }
    if (take && value_at(slot, box, P_ITEM) == 0) {
        return PCB_NO_ITEM;
    }
    if (is_mail(value_at(slot, box, P_ITEM))) {
        return take ? PCB_NO_MAIL_TAKE : PCB_NO_MAIL;
    }
    return PCB_OK;
}

/* ------------------------------------------------------------------ */
/* The changes (the game's thread)                                      */
/* ------------------------------------------------------------------ */

static void register_seen_box(void *boxMon)
{
    PcBoxParam *p = params();
    void *r;

    r = POKE_TOOL_CreateFromBoxParam(boxMon, HEAP_WORK);
    ZUKAN_SAVE_RegisterSeen(ZUKAN_SAVE_GetFromGameData(p->gameData), r);
    GFL_HEAP_Free(r);
}

/* BOX2_MAIN_ChangeFormAndRegister */
static void change_form(void *boxMon, int form)
{
    POKE_TOOL_ChangeBoxForm(boxMon, form);
    register_seen_box(boxMon);
}

/* BOX2_MAIN_RecalcPartyParam */
static void recalc_party(int slot)
{
    void *h = pcbox_party_mon(slot);
    u32 v;

    if (slot < PCB_SLOT_PARTY0 || h == NULL) {
        return;
    }
    v = POKE_TOOL_DecodePartyParam(h);
    POKE_TOOL_RecalcParam(h);
    POKE_TOOL_EncodePartyParam(h, v);
}

/* BOX2_MAIN_SyncItemForm: the forms that follow the held item; 1 when it changed */
static int sync_item_form(void *mon)
{
    u16 species = (u16)POKE_TOOL_GetBoxValue(mon, P_SPECIES, 0);
    u16 item = (u16)POKE_TOOL_GetBoxValue(mon, P_ITEM, 0);
    u16 form = (u16)POKE_TOOL_GetBoxValue(mon, P_FORM, 0);

    if (species == SPECIES_ARCEUS) {
        u32 want = POKE_TOOL_GetPlateTypeForwarder(item);

        if (form != want) {
            change_form(mon, (int)want);
            return 1;
        }
    } else if (species == SPECIES_GENESECT) {
        u16 want = (u16)POKE_TOOL_GetBoxParamIndex(item);

        if (form != want) {
            change_form(mon, want);
            return 1;
        }
    } else if (species == SPECIES_GIRATINA) {
        if (form == 0 && item == ITEM_GRISEOUS_ORB) {
            change_form(mon, 1);
            return 1;
        }
        if (form != 0 && item != ITEM_GRISEOUS_ORB) {
            change_form(mon, 0);
            return 1;
        }
    }
    return 0;
}

static void set_item(int slot, int box, u32 item)
{
    void *m = mon_at(slot, box);

    if (m == NULL) {
        return;
    }
    POKE_TOOL_SetBoxValue(m, P_ITEM, item);
    if (sync_item_form(m) == 1) {
        recalc_party(slot);
    }
}

/* BOX2_MAIN_ResetShayminFormInBox: a Shaymin that went from the party into
 * a box takes its Land Forme again (one end a box slot, the other the party) */
static void reset_shaymin(int a, int b, int box)
{
    void *m;

    if ((a < PCB_SLOT_PARTY0 && b < PCB_SLOT_PARTY0) || (a >= PCB_SLOT_PARTY0 && b >= PCB_SLOT_PARTY0)) {
        return;
    }
    if (a >= PCB_SLOT_PARTY0) {
        a = b;
    }
    if (value_at(a, box, P_SPECIES) != SPECIES_SHAYMIN || value_at(a, box, P_FORM) == 0) {
        return;
    }
    m = mon_at(a, box);
    if (m != NULL) {
        change_form(m, 0);
        recalc_party(a);
    }
}

/* BOX2_MAIN_SwapBoxAndPartyMon: the box slot and the party slot trade */
static void swap_box_party(int slot, int box, int party_slot)
{
    PcBoxParam *p = params();
    void *m = POKE_TOOL_CreateFromBoxParam(mon_at(slot, box), HEAP_WORK_LOW);
    int pos = party_slot - PCB_SLOT_PARTY0;

    BOX_SAVEDATA_SetPokemon(p->boxSave, (u32)box, (u32)slot,
                            POKE_TOOL_GetBoxParam(POKEPARTY_GetMember(p->party, (u32)pos)));
    POKEPARTY_SetMember(p->party, (u32)pos, m);
    GFL_HEAP_Free(m);
}

/*
 * A move: what BOX2_MAIN_UpdateBoxSlots does for its move (from the place
 * the Pokemon was lifted to the place it is put), with the mod events
 * before it.  Returns PCB_OK, or why nothing moved.
 */
static int do_move(int from, int from_box, int to, int to_box)
{
    PcBoxParam *p = params();
    int code = pcbox_check_move(from, from_box, to, to_box);
    int n;

    if (code != PCB_OK) {
        return code;
    }
    /* the events: a party Pokemon into a box (into a box of its own: the
     * free slot it will take), a box Pokemon into the party */
    if (from >= PCB_SLOT_PARTY0 && to < PCB_SLOT_PARTY0) {
        int slot = to;

        for (n = 0; slot < 0 && n < 30; n++) {
            if (!exists(n, to_box)) {
                slot = n;
            }
        }
        if (bw_mod_event_box_deposit(p->party, (u32)(from - PCB_SLOT_PARTY0), (u32)to_box, (u32)slot)) {
            return PCB_NO_MOD;
        }
    }
    if (from < PCB_SLOT_PARTY0 && to >= PCB_SLOT_PARTY0 &&
        bw_mod_event_box_withdraw(p->boxSave, (u32)from_box, (u32)from)) {
        return PCB_NO_MOD;
    }
    {
        bw_mod_event_push(OVL_BOX, ADDR_UPDATE_BOX_SLOTS);
    }
    n = pcbox_party_count();
    if (to < 0) {
        /* into a box of its own: its first free slot */
        if (from < PCB_SLOT_PARTY0) {
            BOX_SAVEDATA_AddPokemonToBox(p->boxSave, (u32)to_box, mon_at(from, from_box));
            BOX_SAVEDATA_ClearPokemon(p->boxSave, (u32)from_box, (u32)from);
        } else {
            void *m = pcbox_party_mon(from);

            if (POKE_TOOL_GetPartyValue(m, P_SPECIES, 0) == SPECIES_SHAYMIN) {
                POKE_TOOL_ChangeForm(m, 0);
                recalc_party(from);
                ZUKAN_SAVE_RegisterSeen(ZUKAN_SAVE_GetFromGameData(p->gameData), m);
            }
            BOX_SAVEDATA_AddPokemonToBox(p->boxSave, (u32)to_box, POKE_TOOL_GetBoxParam(m));
            POKEPARTY_RemoveMember(p->party, from - PCB_SLOT_PARTY0);
        }
    } else if (from < PCB_SLOT_PARTY0) {
        if (to < PCB_SLOT_PARTY0) {
            BOX_SAVEDATA_SwapPokemon(p->boxSave, (u32)from_box, (u32)from, (u32)to_box, (u32)to);
        } else if (to - PCB_SLOT_PARTY0 < n) {
            swap_box_party(from, from_box, to);
            reset_shaymin(to, from, from_box);
        } else {
            void *m = POKE_TOOL_CreateFromBoxParam(mon_at(from, from_box), HEAP_WORK_LOW);

            POKEPARTY_Add(p->party, m);
            BOX_SAVEDATA_ClearPokemon(p->boxSave, (u32)from_box, (u32)from);
            GFL_HEAP_Free(m);
            reset_shaymin(to, from, from_box);
        }
    } else if (to < PCB_SLOT_PARTY0) {
        if (value_at(to, to_box, P_EXISTS) != 0) {
            swap_box_party(to, to_box, from);
        } else {
            BOX_SAVEDATA_SetPokemon(p->boxSave, (u32)to_box, (u32)to,
                                    POKE_TOOL_GetBoxParam(pcbox_party_mon(from)));
            POKEPARTY_RemoveMember(p->party, from - PCB_SLOT_PARTY0);
        }
        reset_shaymin(to, from, to_box);
    } else if (to - PCB_SLOT_PARTY0 < n) {
        POKEPARTY_SwapMembers(p->party, (u32)(from - PCB_SLOT_PARTY0), (u32)(to - PCB_SLOT_PARTY0), HEAP_WORK);
    } else {
        /* BOX2_MAIN_ShiftMemberToEnd */
        u32 i = (u32)(from - PCB_SLOT_PARTY0);

        while (i < POKEPARTY_GetCount(p->party) - 1) {
            POKEPARTY_SwapMembers(p->party, i, i + 1, HEAP_WORK);
            i++;
        }
    }
    {
        bw_mod_event_pop();
    }
    return PCB_OK;
}

static int do_release(int slot, int box)
{
    PcBoxParam *p = params();
    int code = pcbox_check_release(slot, box);

    if (code != PCB_OK) {
        return code;
    }
    if (bw_mod_event_box_release(p->boxSave, p->party, (u32)box, (u32)slot)) {
        return PCB_NO_MOD;
    }
    /* BOX2_MAIN_ClearSlot */
    if (slot < PCB_SLOT_PARTY0) {
        BOX_SAVEDATA_ClearPokemon(p->boxSave, (u32)box, (u32)slot);
    } else {
        POKEPARTY_RemoveMember(p->party, slot - PCB_SLOT_PARTY0);
    }
    return PCB_OK;
}

/* Two Pokemon trade their items (BOX2_SEQ_StateMoveItemScroll) */
static int do_item_move(int from, int from_box, int to, int to_box)
{
    u32 carried, other;
    int code;

    if ((code = pcbox_check_item(from, from_box, 1)) != PCB_OK) {
        return code;
    }
    if (from == to && (from >= PCB_SLOT_PARTY0 || from_box == to_box)) {
        return PCB_OK;
    }
    if ((code = pcbox_check_item(to, to_box, 0)) != PCB_OK) {
        return code == PCB_NO_MAIL_TAKE ? PCB_NO_MAIL : code;
    }
    carried = value_at(from, from_box, P_ITEM);
    other = value_at(to, to_box, P_ITEM);
    set_item(to, to_box, carried);
    set_item(from, from_box, other);
    return PCB_OK;
}

/* An item into the bag (BOX2_SEQ_StateUseItem) */
static int do_item_take(int slot, int box)
{
    PcBoxParam *p = params();
    u32 item;
    int code = pcbox_check_item(slot, box, 1);

    if (code != PCB_OK) {
        return code;
    }
    item = value_at(slot, box, P_ITEM);
    {
        bw_mod_event_push(OVL_BOX, ADDR_STATE_USE_ITEM);
    }
    code = MYITEM_SAVEDATA_AddItem(p->myItem, (u16)item, 1, HEAP_WORK) == 1 ? PCB_OK : PCB_NO_BAG_FULL;
    {
        bw_mod_event_pop();
    }
    if (code == PCB_OK) {
        set_item(slot, box, 0);
    }
    return code;
}

/* A Bad Egg of the binding move fault: the species that fit it, and the one
 * the player names (sdk/egg_repair.h) */
static u16 g_egg_fit[649];
static int g_egg_fits;

int pcbox_egg_fits(const u16 **species)
{
    *species = g_egg_fit;
    return g_egg_fits;
}

static int do_egg_fits(int slot, int box)
{
    g_egg_fits = pcbox_egg(slot, box) ? bw_egg_repair_fits(pcbox_mon(slot, box), g_egg_fit, 649) : 0;
    return g_egg_fits > 0 ? PCB_OK : PCB_NO_EGG;
}

static int do_egg_as(int slot, int box, int species)
{
    int party = slot >= PCB_SLOT_PARTY0;
    void *m = party ? pcbox_party_mon(slot) : pcbox_mon(slot, box);

    return m != NULL && bw_egg_repair_as(m, party, (u16)species) ? PCB_OK : PCB_NO_EGG;
}

static int do_mark(int slot, int box, int marks)
{
    void *m = pcbox_mon(slot, box);

    if (m == NULL) {
        return PCB_NO_EMPTY;
    }
    POKE_TOOL_SetBoxValue(m, P_MARKS, (PcbArg)(marks & 0x3F));
    return PCB_OK;
}

/* ------------------------------------------------------------------ */
/* The sub screens                                                      */
/* ------------------------------------------------------------------ */

/* BOX2_MAIN_PushPartyScene */
static int push_summary(PcBoxWork *w, int slot, int box)
{
    PcbStatusParam *r;

    if (!exists(slot, box)) {
        return PCB_NO_EMPTY;
    }
    r = GFL_HEAP_Alloc(HEAP_TASK, sizeof(*r), 0, k_file, 0x10);
    memset(r, 0, sizeof(*r));               /* canUseButtons and forceExit: 0 */
    if (slot < PCB_SLOT_PARTY0) {
        r->ppd = BOX_SAVEDATA_GetPokemon(w->params->boxSave, (u32)box, 0);
        r->ppt = 2;
        r->max = 30;
        r->pos = (u8)slot;
    } else {
        r->ppd = w->params->party;
        r->ppt = 1;
        r->max = (u8)POKEPARTY_GetCount(w->params->party);
        r->pos = (u8)(slot - PCB_SLOT_PARTY0);
    }
    r->page = 0;
    r->config = w->params->gameData;
    r->callerData = w->params->config;
    r->isNationalDex = w->params->natDex;
    r->mode = w->params->linkMode == 1 ? 6 : 0;
    PROCSYS_Push(w->procSys, OVL_SUMMARY, (const void *)(uintptr_t)PD_SUMMARY, r);
    w->subArgs = r;
    w->subSlot = slot;
    w->subBox = box;
    w->sub = SUB_SUMMARY;
    g_summary_pos = -1;
    return PCB_OK;
}

/* BOX2_MAIN_PushBagScene: the bag in its give-an-item mode */
static int push_bag(PcBoxWork *w, int slot, int box)
{
    int code = pcbox_check_item(slot, box, 0);

    if (code != PCB_OK) {
        return code;
    }
    w->subArgs = BAG_PARAM_Create(w->params->gameData, NULL, 2, HEAP_TASK);
    PROCSYS_Push(w->procSys, OVL_BAG, (const void *)(uintptr_t)PD_BAG, w->subArgs);
    w->subSlot = slot;
    w->subBox = box;
    w->sub = SUB_BAG;
    return PCB_OK;
}

/* BOX2_MAIN_PushNameScene */
static int push_name(PcBoxWork *w, int box)
{
    void *misc = MISC_GetBlock(GAME_DATA_GetSaveControl(w->params->gameData));

    w->subText = STRBUF_Create(20, HEAP_TASK);
    BOX_SAVEDATA_GetBoxName(w->params->boxSave, (u32)box, w->subText);
    w->subArgs = NAMEIN_SETUP_CreateArgs(HEAP_TASK, 2, 0, 0, 8, w->subText, misc);
    PROCSYS_Push(w->procSys, OVL_NAME, (const void *)(uintptr_t)PD_NAME, w->subArgs);
    w->subBox = box;
    w->sub = SUB_NAME;
    return PCB_OK;
}

/* A sub screen ended: what BOX2 does when it is back */
static void sub_done(PcBoxWork *w)
{
    switch (w->sub) {
    case SUB_SUMMARY: {
        PcbStatusParam *r = w->subArgs;

        /* BOX2_MAIN_PushPartySceneB: the cursor follows the Pokemon the
         * summary was left on */
        g_summary_pos = w->subSlot < PCB_SLOT_PARTY0 ? r->pos : r->pos + PCB_SLOT_PARTY0;
        GFL_HEAP_Free(r);
        break;
    }
    case SUB_BAG: {
        u32 item = *(u32 *)((u8 *)w->subArgs + BAGPARAM_ITEM) & 0xFFFF;

        /* BOX2_MAIN_PopSubArgs, then BOX2_SEQ_StatePmVoiceMenuB: an item
         * picked (not Mail) is given and leaves the bag */
        GFL_HEAP_Free(w->subArgs);
        if (item != 0 && !is_mail(item) && exists(w->subSlot, w->subBox)) {
            set_item(w->subSlot, w->subBox, item);
            MYITEM_SAVEDATA_RemoveItem(w->params->myItem, (u16)item, 1, HEAP_WORK_LOW);
        }
        break;
    }
    case SUB_NAME: {
        u8 *args = w->subArgs;

        /* BOX2_MAIN_PopNameScene */
        if (*(u32 *)(args + NAMEIN_DONE) == 0) {
            BOX_SAVEDATA_SetBoxName(w->params->boxSave, (u32)w->subBox, *(void **)(args + NAMEIN_TEXT));
        }
        NAMEIN_SETUP_FreeArgs(args);
        STRBUF_Delete(w->subText);
        w->subText = NULL;
        break;
    }
    default:
        break;
    }
    w->subArgs = NULL;
    w->sub = SUB_NONE;
    g_subs_done++;
}

/* ------------------------------------------------------------------ */
/* Requests                                                             */
/* ------------------------------------------------------------------ */

u32 pcbox_request(int kind, int a, int b, int c, int d)
{
    if (g_w == NULL || g_req.posted != g_req.done) {
        return 0;
    }
    g_req.kind = kind;
    g_req.a = a;
    g_req.b = b;
    g_req.c = c;
    g_req.d = d;
    g_req.posted = g_req.done + 1;
    return g_req.posted;
}

static int run_request(PcBoxWork *w)
{
    PcBoxParam *p = w->params;
    int a = g_req.a, b = g_req.b, c = g_req.c, d = g_req.d;

    switch (g_req.kind) {
    case PCB_REQ_MOVE:
        if (p->mode == PCB_MODE_TUCK_IN) {
            return PCB_NO_LOCKED;
        }
        return do_move(a, b, c, d);
    case PCB_REQ_MARK:
        return do_mark(a, b, c);
    case PCB_REQ_RELEASE:
        if (p->mode == PCB_MODE_BATTLE_BOX || p->mode == PCB_MODE_TUCK_IN) {
            return PCB_NO_LOCKED;
        }
        return do_release(a, b);
    case PCB_REQ_EGG_FITS:
        return do_egg_fits(a, b);
    case PCB_REQ_EGG_AS:
        return do_egg_as(a, b, c);
    case PCB_REQ_ITEM_MOVE:
        return do_item_move(a, b, c, d);
    case PCB_REQ_ITEM_TAKE:
        return do_item_take(a, b);
    case PCB_REQ_ITEM_GIVE:
    case PCB_REQ_SUMMARY:
    case PCB_REQ_NAME: {
        /* the sub screen opens once the screen has faded out */
        int code = g_req.kind == PCB_REQ_ITEM_GIVE ? pcbox_check_item(a, b, 0)
                 : g_req.kind == PCB_REQ_SUMMARY ? (exists(a, b) ? PCB_OK : PCB_NO_EMPTY) : PCB_OK;

        if (code != PCB_OK) {
            return code;
        }
        w->pend = g_req.kind;
        w->pendSlot = a;
        w->pendBox = b;
        fade(0);
        w->phase = PH_FADE_OUT_SUB;
        return PCB_OK;
    }
    case PCB_REQ_WALLPAPER:
        if (a < 0 || a >= g_box_limit || b < 0 || b >= pcbox_wallpaper_count()) {
            return PCB_NO_EMPTY;
        }
        BOX_SAVEDATA_SetWallpaper(p->boxSave, (u32)a, (u8)b);
        return PCB_OK;
    case PCB_REQ_TUCK_IN:
        /* BOX2_SEQ_StateMenuItems' checks, BOX2_SEQ_SaveMenuPosAndExit */
        if (!exists(a, b) || a >= PCB_SLOT_PARTY0) {
            return PCB_NO_EMPTY;
        }
        if (value_at(a, b, P_EGG) != 0) {
            return PCB_NO_EGG_BATTLE_BOX;
        }
        if (!pcbox_sleepy(a, b)) {
            return PCB_NO_NOT_SLEEPY;
        }
        p->pickedBox = (u8)b;
        p->pickedSlot = (u8)a;
        g_cur_box = b;
        w->leave = 1;
        return PCB_OK;
    case PCB_REQ_LEAVE:
        p->result = (u16)a;
        if (p->mode == PCB_MODE_TUCK_IN) {
            p->pickedBox = 0xFF;
            p->pickedSlot = 0xFF;
        }
        w->leave = 1;
        return PCB_OK;
    default:
        return PCB_OK;
    }
}

/* ------------------------------------------------------------------ */
/* The proc                                                             */
/* ------------------------------------------------------------------ */

/* BOX2_MAIN_Init: the box shown first, the boxes in use (opening more when
 * every one in use has a Pokemon), the proc system of the sub screens */
int pcbox_init(void *proc, void *param, void **work_out)
{
    PcBoxWork *w;
    PcBoxParam *p = param;
    int i, max = 0;

    GFL_HEAP_CreateChildHeap(1, HEAP_TASK, 0x10000);
    w = PROCSYS_AllocProcWork(proc, sizeof(*w), HEAP_TASK);
    memset(w, 0, sizeof(*w));
    w->params = p;
    g_cur_box = (int)BOX_SAVEDATA_GetCurrentBox(p->boxSave);
    g_box_limit = BOX_SAVEDATA_GetUsableBoxCount(p->boxSave);
    if (g_box_limit != 24) {
        if (g_box_limit == 8) {
            max = 8;
        } else if (g_box_limit == 16) {
            max = 16;
        }
        for (i = 0; i < max; i++) {
            if (BOX_SAVEDATA_CountPokemonInBox(p->boxSave, (u32)i) == 0) {
                break;
            }
        }
        if (max != 0 && i == max) {
            g_box_limit = BOX_SAVEDATA_UnlockBoxes(p->boxSave);
        }
    }
    if (g_cur_box >= g_box_limit) {
        g_cur_box = 0;
    }
    w->procSys = PROCSYS_Create(HEAP_TASK);
    GFL_HEAP_CreateChildHeap(1, HEAP_WORK, 0x10000);
    g_req.posted = g_req.done = 0;
    g_summary_pos = -1;
    g_session++;
    g_w = w;
    *work_out = w;
    return 1;
}

/* One frame on the game's thread: a sub screen runs, or a request is taken;
 * returns 1 when the program is done. */
int pcbox_main(void *work)
{
    PcBoxWork *w = work;

    switch (w->phase) {
    case PH_START:
        fade(1);
        w->phase = PH_FADE_IN;
        return 0;
    case PH_FADE_IN:
        if (fade_done()) {
            w->phase = PH_IDLE;
        }
        return 0;
    case PH_FADE_OUT_SUB:
        if (fade_done()) {
            int code = w->pend == PCB_REQ_ITEM_GIVE ? push_bag(w, w->pendSlot, w->pendBox)
                     : w->pend == PCB_REQ_SUMMARY ? push_summary(w, w->pendSlot, w->pendBox)
                     : push_name(w, w->pendBox);

            if (code != PCB_OK) {
                fade(1);
                w->phase = PH_FADE_IN;
            } else {
                w->phase = PH_SUB;
            }
        }
        return 0;
    case PH_SUB:
        if (PROCSYS_Main(w->procSys) != 1) {
            sub_done(w);
            fade(1);
            w->phase = PH_FADE_IN;
        }
        return 0;
    case PH_FADE_OUT_LEAVE:
        return fade_done();
    default:
        break;
    }
    if (g_req.posted != g_req.done) {
        g_req.code = run_request(w);
        g_req.done = g_req.posted;
    } else if (!eidos_ui_enabled()) {
        /* the player left the one-screen layout: nothing draws this box
         * any more, so it closes as B does (BoxParam.result 0, Tuck in
         * picks nothing); the DS layouts' own box opens next time */
        w->params->result = 0;
        if (w->params->mode == PCB_MODE_TUCK_IN) {
            w->params->pickedBox = 0xFF;
            w->params->pickedSlot = 0xFF;
        }
        w->leave = 1;
    }
    if (w->leave) {
        fade(0);
        w->phase = PH_FADE_OUT_LEAVE;
    }
    return 0;
}

/* BOX2_MAIN_Exit (and Chatot's voice, as each way out of BOX2 clears it) */
int pcbox_exit(void *proc, void *work)
{
    PcBoxWork *w = work;
    PcBoxParam *p = w->params;

    if (p->mode != PCB_MODE_BATTLE_BOX && p->mode != PCB_MODE_TUCK_IN) {
        PERAPVOICE_ClearIfNoChatot(GAME_DATA_GetPerapVoiceSave(p->gameData), p->party);
    }
    BOX_SAVEDATA_SetCurrentBox(p->boxSave, (u32)g_cur_box);
    PROCSYS_Delete(w->procSys);
    g_w = NULL;
    PROCSYS_FreeProcWork(proc);
    GFL_HEAP_DeleteChecked(HEAP_WORK);
    GFL_HEAP_DeleteChecked(HEAP_TASK);
    return 1;
}
