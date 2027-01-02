/*
 * tests/test_ui_pc.c -- the PC boxes' program of the one-screen layout
 * (engine/ui/pc_box.c, #78).
 *
 * The program keeps the game's rules and changes the save through the
 * game's functions.  This test includes it with stand-ins for those
 * functions (a box save of 24 boxes, a party, a bag, the mod events'
 * entry points) and checks, request by request as the interface sends them:
 *
 *   - the move rules, code by code (BOX2_MAIN_HandleMonPickup's: a full
 *     box, Mail, the last Pokemon able to battle, an Egg into the Battle
 *     Box, the locked Battle Box);
 *   - the moves themselves: a deposit, a withdrawal, box to box, into a
 *     box of its own, party to party, the Shaymin form, the mod events and
 *     a mod's refusal;
 *   - a release (an Egg, the last Pokemon, Mail, a refusal) and the marks;
 *   - items: two Pokemon trading items, Mail staying, a full bag, Arceus's
 *     form following its plate;
 *   - a Bad Egg of the binding move fault (species 0, #84): shown, kept
 *     where it is, and made the Pokemon the player names;
 *   - leaving (BoxParam.result, the current box, Tuck in's pick).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The heap's stand-ins carry names of their own: tools/gamespell.py reads
 * this folder as the port's code, and a port definition of a game heap
 * function's own name would keep the port's copy of it (stubs/reimpl_*)
 * from taking that name in the game's build. */
#define GFL_HEAP_CreateChildHeap pc_test_heap_create_child
#define GFL_HEAP_DeleteChecked pc_test_heap_delete
#define GFL_HEAP_Alloc pc_test_heap_alloc
#define GFL_HEAP_Free pc_test_heap_free

#include "pc_box.c"
#include "port_test.h"

/* engine/ui/core/hooked.h: no mod here, so the function itself.  (Its macros take a call: a definition below has its name
 * in parentheses.) */
void *bw_mod_slot_or(unsigned int region, unsigned int addr, void *fn) { (void)region; (void)addr; return fn; }

/* ------------------------------------------------------------------ */
/* Stand-ins for the game's data and functions                         */
/* ------------------------------------------------------------------ */

typedef struct FakeMon {
    u32 species, egg, item, hp, form, marks;
    u8 pad[0x40];
} FakeMon;

static FakeMon g_box[24][30];
static FakeMon g_party[6];
static int g_party_n;
static u8 g_wall[24];
static int g_bag_full, g_bag_adds, g_bag_removes;
static int g_ev_deposit, g_ev_withdraw, g_ev_release, g_refuse;
static u32 g_cur = 0;
static u8 g_header[4 + 24 * 40];
static u8 g_work[sizeof(PcBoxWork) + 64];

void *BOX_SAVEDATA_GetPokemon(void *bs, u32 box, u32 slot) { (void)bs; return &g_box[box][slot]; }
int BOX_SAVEDATA_SetPokemon(void *bs, u32 box, u32 slot, const void *m) { (void)bs; g_box[box][slot] = *(const FakeMon *)m; return 1; }
void BOX_SAVEDATA_ClearPokemon(void *bs, u32 box, u32 slot) { (void)bs; memset(&g_box[box][slot], 0, sizeof(FakeMon)); }
void BOX_SAVEDATA_SwapPokemon(void *bs, u32 b1, u32 s1, u32 b2, u32 s2)
{
    FakeMon t = g_box[b1][s1];

    (void)bs;
    g_box[b1][s1] = g_box[b2][s2];
    g_box[b2][s2] = t;
}
int BOX_SAVEDATA_AddPokemonToBox(void *bs, u32 box, const void *m)
{
    int i;

    (void)bs;
    for (i = 0; i < 30; i++) {
        if (g_box[box][i].species == 0) {
            g_box[box][i] = *(const FakeMon *)m;
            return 1;
        }
    }
    return 0;
}
int BOX_SAVEDATA_CountPokemonInBox(void *bs, u32 box)
{
    int i, n = 0;

    (void)bs;
    for (i = 0; i < 30; i++) {
        n += g_box[box][i].species != 0;
    }
    return n;
}
u32 BOX_SAVEDATA_GetCurrentBox(void *bs) { (void)bs; return g_cur; }
void BOX_SAVEDATA_SetCurrentBox(void *bs, u32 box) { (void)bs; g_cur = box; }
u8 BOX_SAVEDATA_GetUsableBoxCount(void *bs) { (void)bs; return 24; }
u8 BOX_SAVEDATA_UnlockBoxes(void *bs) { (void)bs; return 24; }
u8 BOX_SAVEDATA_GetWallpaper(void *bs, u32 box) { (void)bs; return g_wall[box]; }
void BOX_SAVEDATA_SetWallpaper(void *bs, u32 box, u8 w) { (void)bs; g_wall[box] = w; }
void *BOX_SAVEDATA_GetHeader(void *bs) { (void)bs; return g_header; }
int BOX_SAVEDATA_CheckFlags(void *bs, u32 bits) { (void)bs; (void)bits; return 0; }

u32 POKEPARTY_GetCount(void *party) { (void)party; return (u32)g_party_n; }
void *POKEPARTY_GetMember(void *party, u32 pos) { (void)party; return &g_party[pos]; }
u32 POKEPARTY_RemoveMember(void *party, s32 pos)
{
    (void)party;
    memmove(&g_party[pos], &g_party[pos + 1], (size_t)(g_party_n - pos - 1) * sizeof(FakeMon));
    g_party_n--;
    memset(&g_party[g_party_n], 0, sizeof(FakeMon));
    return 1;
}
void POKEPARTY_SetMember(void *party, u32 pos, const void *m) { (void)party; g_party[pos] = *(const FakeMon *)m; }
u32 (POKEPARTY_Add)(void *party, const void *m) { (void)party; g_party[g_party_n++] = *(const FakeMon *)m; return 1; }
u32 (POKEPARTY_SwapMembers)(void *party, u32 a, u32 b, u32 heap)
{
    FakeMon t = g_party[a];

    (void)party;
    (void)heap;
    g_party[a] = g_party[b];
    g_party[b] = t;
    return 1;
}

static u32 value(const FakeMon *m, u32 p)
{
    switch (p) {
    case 0x05: return m->species;
    case 0x06: return m->item;
    case 0x0B: return m->marks;
    case 0x4C: return m->egg;
    case 0x6F: return m->form;
    case 0xA0: return m->hp;
    case 0xA9: return m->species != 0;
    default:   return 0;
    }
}
u32 POKE_TOOL_GetBoxValue(void *m, u32 p, PcbArg a) { (void)a; return value(m, p); }
u32 (POKE_TOOL_GetPartyValue)(void *m, u32 p, PcbArg a) { (void)a; return value(m, p); }
void POKE_TOOL_SetBoxValue(void *mv, u32 p, PcbArg v)
{
    FakeMon *m = mv;

    if (p == 0x06) {
        m->item = (u32)v;
    } else if (p == 0x0B) {
        m->marks = (u32)v;
    }
}
void *POKE_TOOL_CastToBoxParam(void *m) { return m; }
void *POKE_TOOL_GetBoxParam(void *m) { return m; }
void *POKE_TOOL_CreateFromBoxParam(void *m, u16 heap)
{
    FakeMon *c = malloc(sizeof(FakeMon));

    (void)heap;
    *c = *(FakeMon *)m;
    return c;
}
u32 (POKE_TOOL_ChangeForm)(void *m, u32 form) { ((FakeMon *)m)->form = form; return 1; }
int POKE_TOOL_ChangeBoxForm(void *m, int form) { ((FakeMon *)m)->form = (u32)form; return 1; }
void POKE_TOOL_RecalcParam(void *m) { (void)m; }
u32 POKE_TOOL_DecodePartyParam(void *m) { (void)m; return 0; }
u32 POKE_TOOL_EncodePartyParam(void *m, u32 d) { (void)m; (void)d; return 0; }
unsigned int POKE_TOOL_GetPlateTypeForwarder(unsigned int item) { return item == 298 ? 9 : 0; }
void *ZUKAN_SAVE_GetFromGameData(void *gd) { return gd; }
void (ZUKAN_SAVE_RegisterSeen)(void *z, void *m) { (void)z; (void)m; }
u32 FILE_UTIL_IsMailItem(u16 item) { return item >= 137 && item <= 148; }
u32 (MYITEM_SAVEDATA_AddItem)(void *bag, u16 item, u16 n, u16 heap)
{
    (void)bag; (void)item; (void)n; (void)heap;
    if (g_bag_full) {
        return 0;
    }
    g_bag_adds++;
    return 1;
}
u32 MYITEM_SAVEDATA_RemoveItem(void *bag, u16 item, u16 n, u16 heap)
{
    (void)bag; (void)item; (void)n; (void)heap;
    g_bag_removes++;
    return 1;
}
void *PROCSYS_AllocProcWork(void *proc, u32 size, u32 heap) { (void)proc; (void)heap; (void)size; return g_work; }
void PROCSYS_FreeProcWork(void *proc) { (void)proc; }
void *PROCSYS_Create(int heap) { (void)heap; return g_header; }
unsigned int PROCSYS_Main(void *sys) { (void)sys; return 0; }
void PROCSYS_Delete(void *sys) { (void)sys; }
void pc_test_heap_create_child(u32 p, u32 n, u32 s) { (void)p; (void)n; (void)s; }
void pc_test_heap_delete(u32 h) { (void)h; }
u32 pc_test_heap_free(void *m) { free(m); return 0; }
void *pc_test_heap_alloc(u16 heap, u32 size, int clear, const char *f, u16 l)
{
    (void)heap; (void)clear; (void)f; (void)l;
    return calloc(1, size);
}
void PROCSYS_Push(void *sys, u32 ovl, const void *data, void *work) { (void)sys; (void)ovl; (void)data; (void)work; }
void *BAG_PARAM_Create(const void *gd, u8 *chk, int mode, int heap) { (void)gd; (void)chk; (void)mode; (void)heap; return calloc(1, 0x40); }
void *NAMEIN_SETUP_CreateArgs(unsigned short heap, int kind, short sp, short tr, int len, void *name, void *dex)
{
    (void)heap; (void)kind; (void)sp; (void)tr; (void)len; (void)name; (void)dex;
    return calloc(1, 0x40);
}
void NAMEIN_SETUP_FreeArgs(void *a) { free(a); }
void *MISC_GetBlock(void *save) { return save; }
void *GAME_DATA_GetSaveControl(void *gd) { return gd; }
void *GAME_DATA_GetPerapVoiceSave(void *gd) { return gd; }
void PERAPVOICE_ClearIfNoChatot(void *v, void *party) { (void)v; (void)party; }
u32 DREAM_WORLD_SAVE_TestBit(const u8 *bits, int n) { (void)bits; return n == 25; }
void *STRBUF_Create(u32 cap, u16 heap) { (void)heap; return calloc(1, cap * 2 + 16); }
void STRBUF_Delete(void *s) { free(s); }
void BOX_SAVEDATA_GetBoxName(void *bs, u32 box, void *s) { (void)bs; (void)box; (void)s; }
void BOX_SAVEDATA_SetBoxName(void *bs, u32 box, const void *s) { (void)bs; (void)box; (void)s; }
void WIPE_SYS_Start(void *d, u32 m, u32 s, u16 c, u32 f, u32 w, u32 h) { (void)d; (void)m; (void)s; (void)c; (void)f; (void)w; (void)h; }
u32 WIPE_SYS_EndCheck(void) { return 1; }
u32 POKE_TOOL_GetBoxParamIndex(u32 item) { (void)item; return 0; }
void bw_mod_event_push(unsigned int region, unsigned int addr) { (void)region; (void)addr; }
void bw_mod_event_pop(void) { }
/* sdk/egg_repair.c: such an egg is a record of species 0 with the Egg flag;
 * Snivy's line fits it */
int bw_zero_egg_read(const u8 *record, BwZeroEgg *out)
{
    const FakeMon *m = (const FakeMon *)(const void *)record;

    (void)out;
    return m != NULL && m->species == 0 && m->egg != 0;
}
int bw_egg_repair_fits(const void *record, u16 *species, int cap)
{
    int i;

    for (i = 0; i < 3 && i < cap; i++) {
        species[i] = (u16)(497 - i);
    }
    return bw_zero_egg_read(record, NULL) ? 3 : 0;
}
static int g_as_party;
int bw_egg_repair_as(void *record, int party, u16 species)
{
    FakeMon *m = record;

    if (!bw_zero_egg_read(record, NULL) || species < 495 || species > 497) {
        return 0;
    }
    g_as_party = party;
    m->species = species;
    m->egg = 0;
    return 1;
}
static int g_one_screen = 1;
int eidos_ui_enabled(void) { return g_one_screen; }

int bw_mod_event_box_deposit(void *party, u32 pos, u32 box, u32 slot)
{
    (void)party; (void)pos; (void)box; (void)slot;
    g_ev_deposit++;
    return g_refuse;
}
int bw_mod_event_box_withdraw(void *bs, u32 box, u32 slot)
{
    (void)bs; (void)box; (void)slot;
    g_ev_withdraw++;
    return g_refuse;
}
int bw_mod_event_box_release(void *bs, void *party, u32 box, u32 slot)
{
    (void)bs; (void)party; (void)box; (void)slot;
    g_ev_release++;
    return g_refuse;
}

/* ------------------------------------------------------------------ */
/* The test                                                             */
/* ------------------------------------------------------------------ */

static PcBoxParam g_param;

static FakeMon mon(u32 species, u32 hp)
{
    FakeMon m;

    memset(&m, 0, sizeof(m));
    m.species = species;
    m.hp = hp;
    return m;
}

static void start(int mode, int link)
{
    void *w;
    int i;

    memset(g_box, 0, sizeof(g_box));
    memset(g_party, 0, sizeof(g_party));
    memset(&g_param, 0, sizeof(g_param));
    g_party_n = 0;
    g_param.boxSave = g_box;
    g_param.gameData = g_box;
    g_param.party = g_party;
    g_param.mode = mode;
    g_param.linkMode = link;
    g_param.pickedBox = g_param.pickedSlot = 0x77;
    g_ev_deposit = g_ev_withdraw = g_ev_release = g_refuse = 0;
    g_bag_full = g_bag_adds = g_bag_removes = 0;
    g_cur = 3;
    (void)pcbox_init(NULL, &g_param, &w);
    for (i = 0; i < 3; i++) {
        (void)pcbox_main(w);            /* its fade in */
    }
}

/* One request, as the interface sends it; its answer. */
static int ask(int kind, int a, int b, int c, int d)
{
    PcBoxView v;
    u32 seq = pcbox_request(kind, a, b, c, d);

    if (seq == 0) {
        return -1;
    }
    (void)pcbox_main(g_w);
    pcbox_view(&v);
    return v.done_seq == seq ? v.done_code : -2;
}

static void test_rules(void)
{
    printf("rules\n");
    start(PCB_MODE_MOVE, 0);
    g_party[0] = mon(498, 20);
    g_party_n = 1;
    BW_CHECK_EQ("the last able Pokemon stays", pcbox_check_move(30, 0, 5, 3), PCB_NO_LAST);
    BW_CHECK_EQ("... nor into a box of its own", pcbox_check_move(30, 0, -1, 4), PCB_NO_LAST);
    g_party[1] = mon(495, 20);
    g_party[1].item = 137;
    g_party_n = 2;
    BW_CHECK_EQ("Mail stays in the party", pcbox_check_move(31, 0, 5, 3), PCB_NO_MAIL);
    BW_CHECK_EQ("a party swap is fine", pcbox_check_move(31, 0, 30, 0), PCB_OK);
    g_party[1].item = 0;
    BW_CHECK_EQ("the second may go", pcbox_check_move(31, 0, 5, 3), PCB_OK);
    {
        int i;

        for (i = 0; i < 30; i++) {
            g_box[7][i] = mon(10, 5);
        }
    }
    BW_CHECK_EQ("a full box", pcbox_check_move(31, 0, -1, 7), PCB_NO_BOX_FULL);
    g_box[3][0] = mon(25, 10);
    g_box[3][0].egg = 1;
    g_party[1].hp = 0;
    BW_CHECK_EQ("an Egg for the last fighter", pcbox_check_move(30, 0, 0, 3), PCB_NO_LAST);
    BW_CHECK_EQ("nothing there", pcbox_check_move(5, 3, 0, 3), PCB_NO_EMPTY);

    start(PCB_MODE_BATTLE_BOX, 1);
    g_party[0] = mon(498, 20);
    g_party_n = 1;
    g_box[3][0] = mon(25, 10);
    BW_CHECK_EQ("the locked Battle Box", pcbox_check_move(0, 3, 31, 0), PCB_NO_LOCKED);
    start(PCB_MODE_BATTLE_BOX, 0);
    g_party[0] = mon(498, 20);
    g_party_n = 1;
    g_box[3][0] = mon(25, 10);
    g_box[3][0].egg = 1;
    BW_CHECK_EQ("no Egg into the Battle Box", pcbox_check_move(0, 3, 31, 0), PCB_NO_EGG_BATTLE_BOX);
    BW_CHECK_EQ("the Battle Box's last may leave", pcbox_check_move(30, 0, 5, 3), PCB_OK);
}

static void test_moves(void)
{
    printf("moves\n");
    start(PCB_MODE_MOVE, 0);
    g_party[0] = mon(498, 20);
    g_party[1] = mon(495, 20);
    g_party[2] = mon(501, 20);
    g_party_n = 3;
    BW_CHECK_EQ("deposit", ask(PCB_REQ_MOVE, 31, 0, 4, 3), PCB_OK);
    BW_CHECK_EQ("deposit: the box has it", g_box[3][4].species, 495);
    BW_CHECK_EQ("deposit: the party closes up", g_party_n, 2);
    BW_CHECK_EQ("deposit: the party's order", g_party[1].species, 501);
    BW_CHECK_EQ("deposit: its event", g_ev_deposit, 1);
    BW_CHECK_EQ("withdraw", ask(PCB_REQ_MOVE, 4, 3, 35, 0), PCB_OK);
    BW_CHECK_EQ("withdraw: at the party's end", g_party[2].species, 495);
    BW_CHECK_EQ("withdraw: the box slot is empty", g_box[3][4].species, 0);
    BW_CHECK_EQ("withdraw: its event", g_ev_withdraw, 1);
    g_box[3][0] = mon(10, 5);
    BW_CHECK_EQ("box to party slot: a swap", ask(PCB_REQ_MOVE, 0, 3, 30, 0), PCB_OK);
    BW_CHECK_EQ("the swap: party", g_party[0].species, 10);
    BW_CHECK_EQ("the swap: box", g_box[3][0].species, 498);
    BW_CHECK_EQ("box to box across boxes", ask(PCB_REQ_MOVE, 0, 3, 29, 9), PCB_OK);
    BW_CHECK_EQ("across: there", g_box[9][29].species, 498);
    BW_CHECK_EQ("into a box of its own", ask(PCB_REQ_MOVE, 29, 9, -1, 12), PCB_OK);
    BW_CHECK_EQ("its first free slot", g_box[12][0].species, 498);
    BW_CHECK_EQ("party to the party's end", ask(PCB_REQ_MOVE, 30, 0, 35, 0), PCB_OK);
    BW_CHECK_EQ("the first went last", g_party[2].species, 10);
    g_refuse = 1;
    BW_CHECK_EQ("a mod refuses a deposit", ask(PCB_REQ_MOVE, 30, 0, 1, 3), PCB_NO_MOD);
    BW_CHECK_EQ("refused: it stays", g_party_n, 3);
    g_refuse = 0;
    g_party[0] = mon(492, 30);
    g_party[0].form = 1;
    BW_CHECK_EQ("Sky Forme into a box", ask(PCB_REQ_MOVE, 30, 0, 2, 3), PCB_OK);
    BW_CHECK_EQ("Land Forme in the box", g_box[3][2].form, 0);
    BW_CHECK_EQ("tuck in moves nothing",
                (start(PCB_MODE_TUCK_IN, 0), g_party[0] = mon(1, 1), g_party_n = 1, g_box[3][0] = mon(2, 2),
                 ask(PCB_REQ_MOVE, 0, 3, 1, 3)), PCB_NO_LOCKED);
}

static void test_release(void)
{
    printf("release\n");
    start(PCB_MODE_MOVE, 0);
    g_party[0] = mon(498, 20);
    g_party_n = 1;
    g_box[3][0] = mon(25, 10);
    g_box[3][1] = mon(25, 10);
    g_box[3][1].egg = 1;
    BW_CHECK_EQ("not the last fighter", pcbox_check_release(30, 0), PCB_NO_LAST);
    BW_CHECK_EQ("not an Egg", ask(PCB_REQ_RELEASE, 1, 3, 0, 0), PCB_NO_EGG);
    g_refuse = 1;
    BW_CHECK_EQ("a mod keeps it", ask(PCB_REQ_RELEASE, 0, 3, 0, 0), PCB_NO_MOD);
    BW_CHECK_EQ("kept", g_box[3][0].species, 25);
    g_refuse = 0;
    BW_CHECK_EQ("released", ask(PCB_REQ_RELEASE, 0, 3, 0, 0), PCB_OK);
    BW_CHECK_EQ("gone", g_box[3][0].species, 0);
    BW_CHECK_EQ("its event", g_ev_release, 2);
    BW_CHECK_EQ("marks", ask(PCB_REQ_MARK, 30, 0, 0x45, 0), PCB_OK);
    BW_CHECK_EQ("six marks kept", g_party[0].marks, 0x05);
}

static void test_items(void)
{
    printf("items\n");
    start(PCB_MODE_ITEMS, 0);
    g_party[0] = mon(493, 50);
    g_party[0].item = 298;
    g_party[0].form = 9;
    g_party[1] = mon(498, 20);
    g_party[2] = mon(495, 20);
    g_party[2].item = 137;
    g_party_n = 3;
    BW_CHECK_EQ("plate to Tepig", ask(PCB_REQ_ITEM_MOVE, 30, 0, 31, 0), PCB_OK);
    BW_CHECK_EQ("Tepig holds it", g_party[1].item, 298);
    BW_CHECK_EQ("Arceus holds none", g_party[0].item, 0);
    BW_CHECK_EQ("Arceus back to Normal", g_party[0].form, 0);
    BW_CHECK_EQ("Mail does not move", ask(PCB_REQ_ITEM_MOVE, 32, 0, 30, 0), PCB_NO_MAIL_TAKE);
    BW_CHECK_EQ("nor into Mail", ask(PCB_REQ_ITEM_MOVE, 31, 0, 32, 0), PCB_NO_MAIL);
    g_bag_full = 1;
    BW_CHECK_EQ("a full bag", ask(PCB_REQ_ITEM_TAKE, 31, 0, 0, 0), PCB_NO_BAG_FULL);
    BW_CHECK_EQ("still held", g_party[1].item, 298);
    g_bag_full = 0;
    BW_CHECK_EQ("into the bag", ask(PCB_REQ_ITEM_TAKE, 31, 0, 0, 0), PCB_OK);
    BW_CHECK_EQ("taken", g_party[1].item, 0);
    BW_CHECK_EQ("the bag has it", g_bag_adds, 1);
    BW_CHECK_EQ("nothing to take", pcbox_check_item(31, 0, 1), PCB_NO_ITEM);
}

static void test_bad_egg(void)
{
    const u16 *fit;

    printf("a Bad Egg of the binding move fault\n");
    start(PCB_MODE_MOVE, 0);
    g_party[0] = mon(495, 20);
    g_party[1] = mon(0, 20);
    g_party[1].egg = 1;
    g_party[2] = mon(498, 20);
    g_party_n = 3;
    g_box[3][0] = mon(150, 70);
    memset(&g_box[3][1], 0, sizeof(FakeMon));
    g_box[3][1].egg = 1;
    memset(&g_box[3][2], 0, sizeof(FakeMon));
    BW_CHECK_EQ("shown in the Box", pcbox_mon(1, 3) != NULL, 1);
    BW_CHECK_EQ("an empty slot is empty", pcbox_mon(2, 3) == NULL, 1);
    BW_CHECK_EQ("a Pokemon onto the party's", ask(PCB_REQ_MOVE, 0, 3, 31, 0), PCB_NO_EGG_BATTLE_BOX);
    BW_CHECK_EQ("... the party is whole", g_party_n, 3);
    BW_CHECK_EQ("... its last member too", g_party[2].species, 498);
    BW_CHECK_EQ("... and the Pokemon stays", g_box[3][0].species, 150);
    BW_CHECK_EQ("the party's into a Box", ask(PCB_REQ_MOVE, 31, 0, 2, 3), PCB_NO_EGG_BATTLE_BOX);
    BW_CHECK_EQ("the Box's into the party", ask(PCB_REQ_MOVE, 1, 3, 35, 0), PCB_NO_EGG_BATTLE_BOX);
    BW_CHECK_EQ("a party Pokemon onto the Box's", ask(PCB_REQ_MOVE, 32, 0, 1, 3), PCB_NO_EGG_BATTLE_BOX);
    BW_CHECK_EQ("within the party it moves", pcbox_check_move(31, 0, 32, 0), PCB_OK);
    BW_CHECK_EQ("not released", ask(PCB_REQ_RELEASE, 1, 3, 0, 0), PCB_NO_EGG);
    BW_CHECK_EQ("a Pokemon has no such list", ask(PCB_REQ_EGG_FITS, 0, 3, 0, 0), PCB_NO_EGG);
    BW_CHECK_EQ("its species", ask(PCB_REQ_EGG_FITS, 1, 3, 0, 0), PCB_OK);
    BW_CHECK_EQ("... three", pcbox_egg_fits(&fit), 3);
    BW_CHECK_EQ("... the first", fit[0], 497);
    BW_CHECK_EQ("a species that does not fit", ask(PCB_REQ_EGG_AS, 1, 3, 25, 0), PCB_NO_EGG);
    BW_CHECK_EQ("the one named", ask(PCB_REQ_EGG_AS, 1, 3, 496, 0), PCB_OK);
    BW_CHECK_EQ("... is in the Box", g_box[3][1].species, 496);
    BW_CHECK_EQ("... as a Box record", g_as_party, 0);
    BW_CHECK_EQ("the party's", ask(PCB_REQ_EGG_AS, 31, 0, 495, 0), PCB_OK);
    BW_CHECK_EQ("... as a party record", g_as_party, 1);
}

static void test_leave(void)
{
    PcBoxView v;

    printf("leave\n");
    start(PCB_MODE_MOVE, 0);
    pcbox_set_current_box(5);
    BW_CHECK_EQ("leave", ask(PCB_REQ_LEAVE, 1, 0, 0, 0), PCB_OK);
    BW_CHECK_EQ("its result", g_param.result, 1);
    BW_CHECK_EQ("done once dark", pcbox_main(g_w), 1);
    (void)pcbox_exit(NULL, g_work);
    BW_CHECK_EQ("the box it was on", g_cur, 5);
    pcbox_view(&v);
    BW_CHECK_EQ("no program after", v.active, 0);
    start(PCB_MODE_TUCK_IN, 0);
    BW_CHECK_EQ("tuck in: nothing picked", ask(PCB_REQ_LEAVE, 0, 0, 0, 0), PCB_OK);
    BW_CHECK_EQ("tuck in: no box", g_param.pickedBox, 0xFF);
    (void)pcbox_exit(NULL, g_work);
    start(PCB_MODE_MOVE, 0);
    g_param.result = 7;
    g_one_screen = 0;
    BW_CHECK_EQ("the layout changed: closing", pcbox_main(g_w), 0);
    BW_CHECK_EQ("... as B does", g_param.result, 0);
    BW_CHECK_EQ("... once dark", pcbox_main(g_w), 1);
    g_one_screen = 1;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_rules();
    test_moves();
    test_release();
    test_items();
    test_bad_egg();
    test_leave();
    BW_REPORT("test_ui_pc");
}
