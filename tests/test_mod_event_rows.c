/*
 * tests/test_mod_event_rows.c -- the port's own event rows for moments the
 * game spreads over many calls: a catch is told once and after it is put
 * away, a move in the two-screen PC names the box the Pokemon is in, a save
 * is told once, a refused script command leaves the script after its
 * operands, and a shiny a mod asks for stays shiny in grass.  The game's
 * functions are small doubles.
 */
#include "../sdk/mod_event_mon.c"

#include "mod_state.h"
#include "port_test.h"

#define PT_EQ(got, want, label) BW_CHECK_EQ(label, got, want)

typedef struct Mon {
    u32 species, level;
} Mon;

static Mon g_box[24][30], g_member[6];
static u32 g_members;
static int g_party;     /* (its address stands for the party) */

u32 POKEPARTY_GetCount(const struct Party *party) { (void)party; return g_members; }
struct PokemonParam *POKEPARTY_GetMember(struct Party *party, u32 pos)
{
    (void)party;
    return pos < 6u ? (struct PokemonParam *)&g_member[pos] : NULL;
}
void *GAME_DATA_GetMyParty(const struct GameData *gameData) { (void)gameData; return &g_party; }
u32 POKE_TOOL_GetPartyValue(struct PokemonParam *mon, u32 paramId, u32 arg)
{
    (void)arg;
    return paramId == BW_PORT_FIELD_SPECIES ? ((Mon *)mon)->species : ((Mon *)mon)->level;
}
u32 POKE_TOOL_GetBoxValue(struct BoxPokemon *box, u32 paramId, u32 arg) { (void)paramId; (void)arg; return ((Mon *)box)->species; }
u32 POKE_TOOL_IsShiny(struct PokemonParam *mon) { (void)mon; return 0; }
struct BoxPokemon *BOX_SAVEDATA_GetPokemon(struct GameData *gameData, u32 box, u32 slot)
{
    (void)gameData;
    return (struct BoxPokemon *)&g_box[box][slot];
}

/* the script's operands: two bytes each */
struct ScriptVm;
struct ScrcmdWork;
static u16 g_result;
u16 *SCRIPT_WORK_ReadWorkPointer(struct ScriptVm *vm, struct ScrcmdWork *w) { (void)w; ((BwPortScriptVm *)vm)->pc += 2; return &g_result; }
u16 SCRIPT_WORK_ReadWorkValue(struct ScriptVm *vm, struct ScrcmdWork *w) { (void)w; ((BwPortScriptVm *)vm)->pc += 2; return 0; }

static struct { int n; BwEventPayload last; } g_seen[128];
static int g_refuse;

static int seen(void *mod_state, BwEvent *p)
{
    const u32 kind = p->kind;

    (void)mod_state;
    g_seen[kind].n++;
    memcpy(&g_seen[kind].last, p, sizeof g_seen[kind].last);
    return g_refuse ? BW_EVENT_REFUSE : BW_EVENT_CONTINUE;
}

static int fire(unsigned region, unsigned addr, BwEventCall *call, s64 ret)
{
    BwEventPayload p;

    memset(&p, 0, sizeof p);
    if (bw_mod_event_enter(region, addr, call, &p)) {
        return 1;
    }
    call->ret = ret;
    bw_mod_event_leave(region, addr, call, &p);
    return 0;
}

static void clear(void) { memset(g_seen, 0, sizeof g_seen); }

static void test_catch(void)
{
    BwPortBattleReturnArgs args;
    BwPortBattleReturnWork work;
    static Mon caught = { 504, 7 };
    BwEventCall call;
    BwEventPayload p;
    u32 seq, i;

    memset(&args, 0, sizeof args);
    memset(&work, 0, sizeof work);
    args.gameData = (void *)&g_party;
    work.caughtMon = (void *)&caught;
    g_members = 2;
    clear();
    for (i = 0, seq = 0; i < 8; i++) {      /* a frame each: two of them wait at the store step for a screen to close */
        memset(&call, 0, sizeof call);
        call.a[1] = (uintptr_t)&seq;
        call.a[2] = (uintptr_t)&args;
        call.a[3] = (uintptr_t)&work;
        (void)bw_mod_event_enter(BW_MOD_REGION_OVL(92), 0x021B9614u, &call, &p);
        if (seq == 3 && i >= 5) {
            g_member[g_members++] = caught;
            seq = 4;
        } else if (seq < 3) {
            seq++;
        }
        bw_mod_event_leave(BW_MOD_REGION_OVL(92), 0x021B9614u, &call, &p);
    }
    PT_EQ(g_seen[BW_EVENT_MON_RECEIVE].n, 1, "a catch is told once");
    PT_EQ(g_seen[BW_EVENT_MON_RECEIVE].last.mon_receive.mon.slot, 2, "... with the place it went to");
    PT_EQ(g_seen[BW_EVENT_MON_RECEIVE].last.mon_receive.species, 504, "... and what it is");
}

static void test_box(void)
{
    BwPortBoxParam params;
    BwPortBoxTask task;
    BwPortBoxWork work;
    BwPortBoxMove move;
    BwEventCall call;
#define MOVE(from, to) (clear(), move.a = (from), move.b = (to), memset(&call, 0, sizeof call), call.a[0] = (uintptr_t)&task, \
                        fire(BW_MOD_REGION_OVL(170), 0x021DD530u, &call, 0))
#define DEP g_seen[BW_EVENT_BOX_DEPOSIT]
#define WIT g_seen[BW_EVENT_BOX_WITHDRAW]

    memset(&params, 0, sizeof params);
    memset(&task, 0, sizeof task);
    memset(&work, 0, sizeof work);
    memset(&move, 0, sizeof move);
    memset(g_box, 0, sizeof g_box);
    params.gameData = params.boxSave = &g_box;
    params.party = &g_party;
    task.params = &params;
    task.work = &work;
    work.seq.entry = &move;
    task.curBox = 5;
    task.heldSlot = 2;
    task.boxLimit = 24;
    g_members = 3;
    g_box[2][7].species = 519;

    (void)MOVE(7, 0x1E + 3);
    PT_EQ(WIT.n, 1, "a box Pokemon to the party's free place: withdraw");
    PT_EQ(DEP.n, 0, "... and no deposit");
    PT_EQ(WIT.last.box_withdraw.box, 2, "... from the box it was picked up in, not the open one");
    PT_EQ(WIT.last.box_withdraw.slot, 7, "... its slot");
    PT_EQ(WIT.last.box_withdraw.mon.handle == (u32)(uintptr_t)&g_box[2][7], 1, "... its record");

    (void)MOVE(7, 0x1E + 1);
    PT_EQ(WIT.n, 1, "onto a party member: withdraw");
    PT_EQ(DEP.n, 1, "... and deposit");
    PT_EQ(DEP.last.box_deposit.mon.slot, 1, "... of that member");
    PT_EQ(DEP.last.box_deposit.box, 2, "... into the box the other one came from");
    PT_EQ(DEP.last.box_deposit.slot, 7, "... at its slot");

    (void)MOVE(0x1E + 2, 9);
    PT_EQ(DEP.n, 1, "a member to an empty slot: deposit");
    PT_EQ(WIT.n, 0, "... and no withdraw");
    PT_EQ(DEP.last.box_deposit.box, 5, "... into the open box");

    g_box[5][9].species = 506;
    (void)MOVE(0x1E + 2, 9);
    PT_EQ(DEP.n, 1, "a member onto a box Pokemon: deposit");
    PT_EQ(WIT.n, 1, "... and withdraw");
    PT_EQ(WIT.last.box_withdraw.box, 5, "... from the open box");

    task.prevBox = 23;
    g_box[1][0].species = 1;
    (void)MOVE(0x1E, 0x24 + 2);
    PT_EQ(DEP.n, 1, "a member onto a box of the list: deposit");
    PT_EQ(DEP.last.box_deposit.box, 1, "... the list runs on after the last box");
    PT_EQ(DEP.last.box_deposit.slot, 1, "... its first empty slot");

    (void)MOVE(7, 9);
    PT_EQ(DEP.n + WIT.n, 0, "box to box: neither");
    (void)MOVE(7, 0x24 + 1);
    PT_EQ(DEP.n + WIT.n, 0, "box to a box of the list: neither");
    (void)MOVE(0x1E, 0x1E + 1);
    PT_EQ(DEP.n + WIT.n, 0, "inside the party: neither");
    g_refuse = 1;
    PT_EQ(MOVE(7, 9), 0, "a mod that refuses deposits does not stop a move between boxes");
    PT_EQ(MOVE(7, 0x1E + 3), 1, "... and a refused withdraw does not happen");
    g_refuse = 0;
}

static void test_save(void)
{
    static const s64 ret[] = { 0, 0, 1, 1, 2 };
    BwEventCall call;
    u32 i;

    clear();
    for (i = 0; i < 5; i++) {
        memset(&call, 0, sizeof call);
        (void)fire(BW_MOD_REGION_ARM9, 0x02007168u, &call, ret[i]);
    }
    PT_EQ(g_seen[BW_EVENT_SAVE_DONE].n, 1, "a save is told once");
    PT_EQ(g_seen[BW_EVENT_SAVE_DONE].last.save_done.ok, 1, "... as written");
    clear();
    (void)fire(BW_MOD_REGION_ARM9, 0x02007168u, &call, 3);
    PT_EQ(g_seen[BW_EVENT_SAVE_DONE].n, 1, "a failed one too");
    PT_EQ(g_seen[BW_EVENT_SAVE_DONE].last.save_done.ok, 0, "... as failed");
}

static void test_operands(void)
{
    static u8 code[16];
    static const struct { unsigned region, addr; int words; const char *what; } k[] = {
        { BW_MOD_REGION_OVL(21), 0x021B4D60u, 2, "pc.open" },
        { BW_MOD_REGION_OVL(10), 0x0215BD2Cu, 3, "move.learn" },
        { BW_MOD_REGION_OVL(21), 0x021B654Cu, 2, "trade.ingame" },
    };
    u32 i;

    g_refuse = 1;
    for (i = 0; i < 3; i++) {
        BwPortScriptVm vm;
        BwEventCall call;

        memset(&vm, 0, sizeof vm);
        memset(&call, 0, sizeof call);
        vm.pc = code;
        call.a[0] = (uintptr_t)&vm;
        PT_EQ(fire(k[i].region, k[i].addr, &call, 0), 1, k[i].what);
        PT_EQ((int)(vm.pc - code), 2 * k[i].words, "... refused: the script goes on after its operands");
    }
    g_refuse = 0;
}

static void test_shiny(void)
{
    u32 i, bad = 0, gender = 0, ability = 0, seed = 1;

    for (i = 0; i < 20000; i++) {
        u32 ot, p, s, w;

        ot = seed = seed * 1103515245u + 12345u;
        p = seed = seed * 1103515245u + 12345u;
        p ^= seed >> 13;
        s = bw_mon_shiny_personality(ot, p);
        /* the wild roll's last step (FIELD_ENCOUNT_CreatePersonality) */
        w = ((s & 0xFFFFu) ^ ((ot >> 16) ^ (ot & 0xFFFFu))) & 1u ? s | 0x80000000u : s & 0x7FFFFFFFu;
        bad += ((w >> 16 ^ w ^ ot >> 16 ^ ot) & 0xFFFFu) >= 8u;
        gender += (w & 0xFFu) != (p & 0xFFu);
        ability += ((w ^ p) & 0x10000u) != 0u;
    }
    PT_EQ(bad, 0, "a shiny one stays shiny after the wild roll's last step");
    PT_EQ(gender, 0, "... with the gender of the roll");
    PT_EQ(ability, 0, "... and its ability");
}

int main(void)
{
    static const u32 kind[] = { BW_EVENT_MON_RECEIVE, BW_EVENT_BOX_DEPOSIT, BW_EVENT_BOX_WITHDRAW, BW_EVENT_SAVE_DONE,
                                BW_EVENT_PC_OPEN, BW_EVENT_MOVE_LEARN, BW_EVENT_TRADE_INGAME };
    u32 i;

    bw_mod_event_reset();
    bw_mod_event_bind_all();
    for (i = 0; i < sizeof kind / sizeof kind[0]; i++) {
        (void)bw_mod_event_register(kind[i], seen);
    }
    test_catch();
    test_box();
    test_save();
    test_operands();
    test_shiny();
    BW_REPORT("test_mod_event_rows");
}
