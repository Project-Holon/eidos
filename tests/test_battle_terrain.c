/*
 * tests/test_battle_terrain.c -- the terrains and the conditions of a
 * handler line (sdk/battle_terrain.h), run through the port's own dispatch
 * and ability handlers (stubs/ov/patch_ov093_btl_event.c and
 * patch_ov093_hand_tokusei.c, built here as they are) over a small double of
 * the game's event list (battle_event_fake.c):
 *
 *   stat_ratio with each of the seven stats, in numbers;
 *   `while` on one base, on two parts of one line, with a weather that
 *   Cloud Nine switches off, with Trick Room;
 *   start_terrain on entry, on gaining the ability, twice, over another
 *   terrain; a terrain that runs out;
 *   the background a terrain's line names, as the server's command of each
 *   start, change and end;
 *   the terrain's event, once a change, and its limit when a handler starts
 *   a terrain from it.
 */
#include "mod_api.h"        /* (first: the patch names some of its numbers with #define) */
#include "../stubs/ov/patch_ov093_hand_tokusei.c"

#include <stdio.h>
#include <string.h>

#include "port_test.h"
#include "battle_handlers.h"
#include "battle_terrain.h"

/* battle_event_fake.c */
extern void fake_event_reset(void);
extern int fake_event_factors(void);
extern void fake_event_ratio(int key, int value);
extern void fake_event_skip_check(struct BtlEventFactor *factor,
                                  int (*check)(struct BtlEventFactor *, void *, int, int, u16, u8));
extern void BTL_EVENT_PushVarFrame(int line);
extern void BTL_EVENT_PopVarFrame(int line);
extern void BTL_EVENT_SetVar(int key, __UINTPTR_TYPE__ value);
extern void BTL_EVENT_SetVarReadOnly(int key, __UINTPTR_TYPE__ value);
extern void BTL_EVENT_DispatchEventChecked(struct BtlServerFlow *context, int eventId);
extern void BTL_EVENT_RemoveFactor(struct BtlEventFactor *factor);

/* ---- the server flow, as much of it as the handlers ask for --------- */

struct BtlPokeParam {
    int id, ability;
    int floating;
};

static struct BtlPokeParam g_poke[6];
static int g_weather, g_weather_left, g_trick_room, g_gravity;

#define COMMANDS 256
static int g_cmd[COMMANDS];             /* the kinds of the commands committed or pushed */
static int g_cmds;
static union { u32 words[64]; void *align; } g_record;

static void put_cmd(int kind)
{
    if (g_cmds < COMMANDS) {
        g_cmd[g_cmds++] = kind;
    }
}

static int count_cmd(int kind)
{
    int i, n = 0;

    for (i = 0; i < g_cmds; i++) {
        n += g_cmd[i] == kind;
    }
    return n;
}

/* eidos's own command (sub-op 6: the view's background), in place of the game's writer */
static int g_pictures[32][3], g_n_pictures;     /* the picture, the movement, the commands before it */

void BTL_SERVER_CMD_WriteCommand(void *queue, u32 id, int layout, int *args)
{
    (void)queue;
    if (id == 0x60 && layout == 0x54 && args[0] == 6 && g_n_pictures < 32) {
        g_pictures[g_n_pictures][0] = args[2];
        g_pictures[g_n_pictures][1] = args[3];
        g_pictures[g_n_pictures++][2] = g_cmds;
    }
}

static int g_record_kind;

void *BTL_SERVER_FLOW_AllocCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId)
{
    (void)flow;
    (void)pokeId;
    memset(&g_record, 0, sizeof g_record);
    g_record_kind = kind;
    return &g_record;
}

void BTL_SERVER_FLOW_CommitCmdRecord(struct BtlServerFlow *flow, void *record)
{
    (void)flow;
    (void)record;
    put_cmd(g_record_kind);
}

void BTL_SERVER_FLOW_PushCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId)
{
    (void)flow;
    (void)pokeId;
    put_cmd(kind);
}

void BTL_SERVER_FLOW_InitMsgRecord(BtlStrParam *record, int kind, int stringId)
{
    (void)kind;
    record->strId = (u16)stringId;
}

void BTL_SERVER_FLOW_AppendMsgRecordArg(BtlStrParam *message, u32 arg) { (void)message; (void)arg; }

struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, int pokeId)
{
    (void)flow;
    return &g_poke[pokeId];
}

int BTL_SERVER_FLOW_IsPokeFloatingById(struct BtlServerFlow *flow, int pokeId)
{
    (void)flow;
    return g_poke[pokeId].floating;
}

int BTL_FIELD_GetCountdownValue(void) { return g_weather; }
int BTL_FIELD_GetCountdownCount(void) { return g_weather_left; }
int BTL_FIELD_IsStaticSlotInUse(int slot) { return slot == 1 ? g_trick_room : slot == 2 ? g_gravity : 0; }

/* the game's: the weather, unless a handler of event 0x7A says it does not count */
int BTL_SERVER_FLOW_GetEffectiveWeather(struct BtlServerFlow *flow)
{
    int off;

    BTL_EVENT_PushVarFrame(0);
    BTL_EVENT_SetVar(0x41, 0);
    BTL_EVENT_DispatchEventChecked(flow, 0x7A);
    off = (int)BTL_EVENT_GetVar(0x41);
    BTL_EVENT_PopVarFrame(0);
    return off ? 0 : g_weather;
}

int BTL_POKEPARAM_GetValue(struct BtlPokeParam *pp, int which)
{
    return which == BPP_VALUE_ABILITY || which == BPP_VALUE_CURRENT_ABILITY ? pp->ability : 0;
}
int BTL_POKEPARAM_GetPokeId(struct BtlPokeParam *pp) { return pp->id; }
int BTL_POKEPARAM_IsHpFull(struct BtlPokeParam *pp) { (void)pp; return 0; }
int BTL_POKEPARAM_IsFainted(struct BtlPokeParam *pp) { (void)pp; return 0; }
int BTL_CALC_HasDefaultSickCont(int kind) { return kind >= 1 && kind <= 5; }
u32 HAND_TOKUSEI_GetPokeSpeed(struct BtlPokeParam *pp) { return 100u - (u32)pp->id; }
int HAND_TOKUSEI_UnpackAbilityPriority(u32 *packedInfo) { (void)packedInfo; return 5; }

/* what the other handlers of the patch call: not reached here */
u32 BTL_CALC_DivideMaxHp(struct BtlPokeParam *pp, u32 d) { (void)pp; return 160u / d; }
u32 BTL_CALC_DivideMaxHpMin1(struct BtlPokeParam *pp, u32 d) { (void)pp; return 160u / d; }
int BTL_SERVER_FLOW_GetPokeViewPos(struct BtlServerFlow *f, int p) { (void)f; (void)p; return 6; }
u8 BTL_SERVER_FLOW_CollectAlivePokeIds(struct BtlServerFlow *f, int c, u8 *o) { (void)f; (void)c; (void)o; return 0; }
int BTL_SERVER_FLOW_GetFrontPosOfPoke(struct BtlServerFlow *f, int p) { (void)f; (void)p; return 0; }
int BTL_SERVER_FLOW_CheckShowdownThunk(struct BtlServerFlow *f) { (void)f; return 0; }
int BTL_SERVER_FLOW_CalcMovePriority(struct BtlServerFlow *f, u32 m, struct BtlPokeParam *p) { (void)f; (void)m; (void)p; return 7; }
int BTL_MAIN_IsPokeSamePair(u8 a, u8 b) { return (a & 1) == (b & 1); }
u32 WAZA_TOOL_GetFlag(u16 m, u32 b) { (void)m; (void)b; return 0; }
u32 WAZA_TOOL_GetType(u16 m) { (void)m; return 0; }
int WAZA_TOOL_GetDamageType(u16 m) { (void)m; return 1; }
int BTL_ID_IsAbilityIgnoredByMoldBreaker(unsigned a) { return a == 26; }
u16 BTL_POKEPARAM_GetItem(struct BtlPokeParam *p) { (void)p; return 0; }
int BTL_POKEPARAM_HasType(struct BtlPokeParam *p, int t) { (void)p; (void)t; return 0; }
u16 BTL_POKEPARAM_GetTypePair(struct BtlPokeParam *p) { (void)p; return 0; }
u16 BTL_POKEPARAM_GetSpecies(struct BtlPokeParam *p) { (void)p; return 1; }
u16 BTL_TYPEPAIR_MakeSingle(int t) { return (u16)t; }
int ITEM_IsBerry(u32 i) { (void)i; return 0; }
int FILE_UTIL_IsMailItem(u32 i) { (void)i; return 0; }
int HAND_COMMON_IsHeldItemBoundToOwnSpecies(struct BtlServerFlow *f, int p) { (void)f; (void)p; return 0; }
int HAND_COMMON_IsItemBoundToSpecies(u16 s, u32 i) { (void)s; (void)i; return 0; }

/* ---- a few of the game's abilities ---------------------------------- */

static void swift_swim_like(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)f; (void)c; (void)w;
    if (ownerId == BTL_EVENT_GetVar(BTL_EVAR_POKE_ID)) {
        BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, 0x2000);
    }
}

static void cloud_nine(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)f; (void)c; (void)ownerId; (void)w;
    BTL_EVENT_OverwriteVar(0x41, 1);
}

static int g_left;
static void on_leave(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)f; (void)c; (void)ownerId; (void)w;
    g_left++;
}

/* (ids of the game with no key of theirs in the way: 95 Quick Feet's row is
 * the speed one; 144 Regenerator acts as its holder leaves) */
static BtlEventHandler k_speed_rows[] = { { 0x13, swift_swim_like } };
static BtlEventHandler k_cloud_rows[] = { { 0x7A, cloud_nine } };
static BtlEventHandler k_leave_rows[] = { { 0x54, on_leave } };
static BtlEventHandler *speed_rows(u32 *n) { *n = 1; return k_speed_rows; }
static BtlEventHandler *cloud_rows(u32 *n) { *n = 1; return k_cloud_rows; }
static BtlEventHandler *leave_rows(u32 *n) { *n = 1; return k_leave_rows; }

AbilityHandlerEntry gAbilityHandlerRegistry[ABILITY_REGISTRY_COUNT] = {
    { 95, speed_rows }, { 13, cloud_rows }, { 144, leave_rows }
};

/* ---- the battle ----------------------------------------------------- */

static struct BtlServerFlow *const g_flow = (struct BtlServerFlow *)&g_poke;    /* (never looked into) */

static void line(int type, const char *text)
{
    char why[200];

    if (bw_bh_parse_line(type, text, why, sizeof why) != 0) {
        printf("  FAIL refused: %s: %s\n", text, why);
        bw_failures++;
    }
}

static void reset(void)
{
    int i;

    fake_event_reset();
    bw_bh_clear();
    memset(g_poke, 0, sizeof g_poke);
    for (i = 0; i < 6; i++) {
        g_poke[i].id = i;
    }
    g_weather = g_weather_left = g_trick_room = g_gravity = g_cmds = g_left = g_n_pictures = 0;
}

static struct BtlEventFactor *hold(int pokeId, int ability)
{
    g_poke[pokeId].ability = ability;
    return HAND_TOKUSEI_AddAbilityHandlers(&g_poke[pokeId]);
}

#define NO_VAR 0x5F     /* a key no handler reads (1 marks a frame) */

/* the ratio an event leaves, with two of its variables (key and value) */
static int ratio_of(int event, int k1, int v1, int k2, int v2)
{
    int r;

    BTL_EVENT_PushVarFrame(0);
    BTL_EVENT_SetVarReadOnly(k1, (__UINTPTR_TYPE__)v1);
    BTL_EVENT_SetVarReadOnly(k2, (__UINTPTR_TYPE__)v2);
    fake_event_ratio(BTL_EVAR_RATIO, 0x1000);
    BTL_EVENT_DispatchEventChecked(g_flow, event);
    r = (int)BTL_EVENT_GetVar(BTL_EVAR_RATIO);
    BTL_EVENT_PopVarFrame(0);
    return r;
}

static int speed(int poke)               { return ratio_of(0x13, BTL_EVAR_POKE_ID, poke, NO_VAR, 0); }
static int attack(int poke, int kind)    { return ratio_of(0x3B, BTL_EVAR_ATTACKER_ID, poke, EVAR_DAMAGE_TYPE, kind); }
static int defense(int poke, int kind)   { return ratio_of(0x3C, BTL_EVAR_DEFENDER_ID, poke, EVAR_DAMAGE_TYPE, kind); }
static int accuracy(int from, int to)    { return ratio_of(0x34, BTL_EVAR_ATTACKER_ID, from, BTL_EVAR_DEFENDER_ID, to); }
static void enter(int poke)              { (void)ratio_of(0x55, BTL_EVAR_POKE_ID, poke, NO_VAR, 0); }
static void gain(int poke)               { (void)ratio_of(0x8A, BTL_EVAR_POKE_ID, poke, NO_VAR, 0); }
static void turn_end(void)               { (void)ratio_of(0x77, BTL_EVAR_POKE_ID, 0x1F, NO_VAR, 0); }

/* ---- listeners of the terrain's event -------------------------------- */

static int g_heard, g_now, g_was;
static void hear(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)f; (void)c; (void)ownerId; (void)w;
    g_heard++;
    g_now = (int)BTL_EVENT_GetVar(BW_BVAR_TERRAIN);
    g_was = (int)BTL_EVENT_GetVar(BW_BVAR_TERRAIN_OLD);
}
static const BtlEventHandler k_hear[] = { { BW_BC_TERRAIN, hear } };

static int g_nest, g_deepest, g_restarts;
static void start_another(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)f; (void)ownerId; (void)w;
    g_restarts++;
    if (++g_nest > g_deepest) {
        g_deepest = g_nest;
    }
    bw_bt_start(c, 0, bw_bt_kind() == BW_TERRAIN_ELECTRIC ? BW_TERRAIN_GRASSY : BW_TERRAIN_ELECTRIC, 0, 0, 0, 0, 0);
    g_nest--;
}
static const BtlEventHandler k_restart[] = { { BW_BC_TERRAIN, start_another } };

static void listen(void)
{
    g_heard = 0;
    BTL_EVENT_AddFactor(3, 1, 3, 0, 0x50, k_hear, 1);
}

/* a Gem as the game writes it: used up at 0x81, its power ratio at 0x38 */
extern void BTL_EVENT_MarkFactorDead(struct BtlEventFactor *factor);
static void gem_used(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)c; (void)ownerId; (void)w;
    BTL_EVENT_MarkFactorDead(f);
}
static void gem_power(struct BtlEventFactor *f, void *c, u8 ownerId, void *w)
{
    (void)f; (void)c; (void)ownerId; (void)w;
    BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, 0x1800);
}
static const BtlEventHandler k_gem[] = { { 0x81, gem_used }, { 0x38, gem_power } };

static void gems(void)
{
    reset();
    BTL_EVENT_AddFactor(BW_BH_ITEM, 548, 3, 0, 0, k_gem, 2);
    (void)ratio_of(0x81, NO_VAR, 0, BTL_EVAR_POKE_ID, 0);
    BW_CHECK_EQ("a gem with no line: 1.5", ratio_of(0x38, NO_VAR, 0, BTL_EVAR_POKE_ID, 0), 0x1800);
    reset();
    line(BW_BH_ITEM, "548 = 548 ratio=2.0");
    bw_bh_check();
    BTL_EVENT_AddFactor(BW_BH_ITEM, 548, 3, 0, 0, k_gem, 2);
    (void)ratio_of(0x81, NO_VAR, 0, BTL_EVAR_POKE_ID, 0);
    BW_CHECK_EQ("a used-up gem keeps its line's ratio", ratio_of(0x38, NO_VAR, 0, BTL_EVAR_POKE_ID, 0), 0x2000);
}

int main(void)
{
    int i;

    printf("stat_ratio, each stat\n");
    reset();
    line(BW_BH_ABILITY, "300 = stat_ratio");
    line(BW_BH_ABILITY, "301 = stat_ratio stat=def ratio=1.25");
    line(BW_BH_ABILITY, "302 = stat_ratio stat=spatk ratio=2.0");
    line(BW_BH_ABILITY, "303 = stat_ratio stat=spdef ratio=0.5");
    line(BW_BH_ABILITY, "304 = stat_ratio stat=speed ratio=2.0");
    line(BW_BH_ABILITY, "305 = stat_ratio stat=accuracy ratio=1.3");
    line(BW_BH_ABILITY, "306 = stat_ratio stat=evasion ratio=1.25");
    bw_bh_check();
    for (i = 0; i < 6; i++) {
        hold(i, 300 + i);
    }
    BW_CHECK_EQ("atk: a physical move", attack(0, WAZA_DAMAGE_PHYSICAL), 0x1800);
    BW_CHECK_EQ("atk: not a special one", attack(0, WAZA_DAMAGE_SPECIAL), 0x1000);
    BW_CHECK_EQ("atk: not when it is hit", defense(0, WAZA_DAMAGE_PHYSICAL), 0x1000);
    BW_CHECK_EQ("atk: not its speed", speed(0), 0x1000);
    BW_CHECK_EQ("def: hit by a physical move", defense(1, WAZA_DAMAGE_PHYSICAL), 0x1400);
    BW_CHECK_EQ("def: not a special one", defense(1, WAZA_DAMAGE_SPECIAL), 0x1000);
    BW_CHECK_EQ("spatk: a special move", attack(2, WAZA_DAMAGE_SPECIAL), 0x2000);
    BW_CHECK_EQ("spatk: not a physical one", attack(2, WAZA_DAMAGE_PHYSICAL), 0x1000);
    BW_CHECK_EQ("spdef: hit by a special move", defense(3, WAZA_DAMAGE_SPECIAL), 0x800);
    BW_CHECK_EQ("spdef: not a physical one", defense(3, WAZA_DAMAGE_PHYSICAL), 0x1000);
    BW_CHECK_EQ("speed", speed(4), 0x2000);
    BW_CHECK_EQ("speed: the others keep theirs", speed(3), 0x1000);
    BW_CHECK_EQ("accuracy: its own move", accuracy(5, 0), 5325);
    BW_CHECK_EQ("accuracy: not a move at it", accuracy(0, 5), 0x1000);
    hold(1, 306);
    BW_CHECK_EQ("evasion: a move at it", accuracy(0, 1), 3277);
    BW_CHECK_EQ("evasion: not its own", accuracy(1, 0), 0x1000);

    printf("a condition on one base\n");
    reset();
    line(BW_BH_ABILITY, "300 = stat_ratio stat=speed ratio=2.0 while=electric_terrain");
    line(BW_BH_ABILITY, "301 = 95 while=rain");
    line(BW_BH_ABILITY, "302 = 95");
    bw_bh_check();
    hold(0, 300);
    hold(1, 301);
    hold(2, 302);
    BW_CHECK_EQ("no terrain: nothing", speed(0), 0x1000);
    BW_CHECK_EQ("no condition: as always", speed(2), 0x2000);
    bw_bt_start(g_flow, 3, BW_TERRAIN_ELECTRIC, 0, 0, 0, 0, 0);
    BW_CHECK_EQ("under Electric Terrain", speed(0), 0x2000);
    bw_bt_start(g_flow, 3, BW_TERRAIN_GRASSY, 0, 0, 0, 0, 0);
    BW_CHECK_EQ("another terrain", speed(0), 0x1000);
    bw_bt_start(g_flow, 3, BW_TERRAIN_ELECTRIC, 0, 0, 0, 0, 0);
    bw_bt_end(g_flow);
    BW_CHECK_EQ("the terrain ended", speed(0), 0x1000);
    BW_CHECK_EQ("a game base, no rain", speed(1), 0x1000);
    g_weather = 2;
    BW_CHECK_EQ("in rain", speed(1), 0x2000);
    g_weather = 1;
    BW_CHECK_EQ("in sun", speed(1), 0x1000);
    g_weather = 2;
    hold(4, 13);
    BW_CHECK_EQ("rain under Cloud Nine", speed(1), 0x1000);
    BW_CHECK_EQ("the weather that counts", bw_bt_weather(g_flow), 0);
    BW_CHECK_EQ("asked for by the event that finds it out", bw_bt_holds(g_flow, BW_BH_WHILE_RAIN, 0x7A), 1);
    BW_CHECK_EQ("no weather counts", bw_bt_holds(g_flow, BW_BH_WHILE_NO_WEATHER, 0x13), 1);

    printf("two conditions on one line\n");
    reset();
    line(BW_BH_ABILITY, "300 = stat_ratio stat=speed ratio=2.0 while=electric_terrain"
                        " + stat_ratio stat=speed ratio=1.5 while=grassy_terrain"
                        " + stat_ratio stat=def ratio=1.25 while=trick_room + 95 while=no_terrain");
    bw_bh_check();
    BW_CHECK_EQ("four parts", bw_bh_parts(BW_BH_ABILITY, 300), 4);
    hold(0, 300);
    BW_CHECK_EQ("no terrain: the last part", speed(0), 0x2000);
    bw_bt_start(g_flow, 1, BW_TERRAIN_GRASSY, 0, 0, 0, 0, 0);
    BW_CHECK_EQ("Grassy: the second", speed(0), 0x1800);
    bw_bt_start(g_flow, 1, BW_TERRAIN_ELECTRIC, 0, 0, 0, 0, 0);
    BW_CHECK_EQ("Electric: the first", speed(0), 0x2000);
    bw_bt_start(g_flow, 1, BW_TERRAIN_MISTY, 0, 0, 0, 0, 0);
    BW_CHECK_EQ("Misty: none", speed(0), 0x1000);
    BW_CHECK_EQ("no Trick Room", defense(0, WAZA_DAMAGE_PHYSICAL), 0x1000);
    g_trick_room = 1;
    BW_CHECK_EQ("Trick Room", defense(0, WAZA_DAMAGE_PHYSICAL), 0x1400);
    g_gravity = 1;
    BW_CHECK_EQ("Gravity", bw_bt_holds(g_flow, BW_BH_WHILE_GRAVITY, 0), 1);

    printf("a holder that leaves (Regenerator)\n");
    reset();
    line(BW_BH_ABILITY, "300 = 144 while=grassy_terrain");
    bw_bh_check();
    hold(0, 300);
    (void)ratio_of(0x54, BTL_EVAR_POKE_ID, 0, NO_VAR, 0);
    BW_CHECK_EQ("no terrain: no heal", g_left, 0);
    bw_bt_start(g_flow, 1, BW_TERRAIN_GRASSY, 0, 0, 0, 0, 0);
    (void)ratio_of(0x54, BTL_EVAR_POKE_ID, 0, NO_VAR, 0);
    BW_CHECK_EQ("Grassy Terrain: it heals", g_left, 1);

    printf("Mold Breaker and a line of conditions\n");
    reset();
    line(BW_BH_ABILITY, "300 = stat_ratio stat=speed while=sun + stat_ratio stat=def ratio=2.0 while=rain"
                        " + stat_ratio stat=def ratio=1.5 while=rain");
    line(BW_BH_ABILITY, "301 = stat_ratio stat=atk ratio=2.0 while=rain");
    bw_bh_check();
    g_weather = 2;
    hold(0, 300);
    hold(2, 301);
    BW_CHECK_EQ("both Defense parts in rain", defense(0, WAZA_DAMAGE_PHYSICAL), 0x3000);
    {
        static const BtlEventHandler k_none[] = { { 0x01, hear } };

        fake_event_skip_check(BTL_EVENT_AddFactor(4, 104, 5, 0, 1, k_none, 1), HAND_TOKUSEI_MoldBreaker_SkipCheck);
    }
    BW_CHECK_EQ("Mold Breaker: neither", defense(0, WAZA_DAMAGE_PHYSICAL), 0x1000);
    BW_CHECK_EQ("Mold Breaker: Attack is not a guard", attack(2, WAZA_DAMAGE_PHYSICAL), 0x2000);

    printf("start_terrain\n");
    reset();
    line(BW_BH_ABILITY, "300 = start_terrain");
    line(BW_BH_ABILITY, "301 = start_terrain terrain=grassy turns=8 ratio=1.3 hp=1/8");
    line(BW_BH_ABILITY, "302 = start_terrain terrain=psychic while=trick_room");
    bw_bh_check();
    listen();
    hold(0, 300);
    hold(1, 301);
    hold(2, 300);
    hold(3, 302);
    BW_CHECK_EQ("none yet", bw_bt_kind(), BW_TERRAIN_NONE);
    enter(0);
    BW_CHECK_EQ("on entry: Electric", bw_bt_kind(), BW_TERRAIN_ELECTRIC);
    BW_CHECK_EQ("for five turns", bw_bt_turns(), 5);
    BW_CHECK_EQ("the pop-up, the line, the pop-up's end",
                g_cmds == 3 && g_cmd[0] == 2 && g_cmd[1] == 4 && g_cmd[2] == 3, 1);
    BW_CHECK_EQ("one event", g_heard == 1 && g_now == BW_TERRAIN_ELECTRIC && g_was == BW_TERRAIN_NONE, 1);
    enter(2);
    BW_CHECK_EQ("the same terrain up: no pop-up", g_cmds, 3);
    BW_CHECK_EQ("and no event", g_heard, 1);
    BW_CHECK_EQ("its turns are not renewed", bw_bt_turns(), 5);
    enter(1);
    BW_CHECK_EQ("another one takes its place", bw_bt_kind(), BW_TERRAIN_GRASSY);
    BW_CHECK_EQ("with its own turns", bw_bt_turns(), 8);
    BW_CHECK_EQ("no end line for the first", count_cmd(4), 2);
    BW_CHECK_EQ("one event for the change", g_heard == 2 && g_now == BW_TERRAIN_GRASSY && g_was == BW_TERRAIN_ELECTRIC, 1);
    gain(0);
    BW_CHECK_EQ("on gaining the ability", bw_bt_kind(), BW_TERRAIN_ELECTRIC);
    enter(3);
    BW_CHECK_EQ("no Trick Room: not started", bw_bt_kind(), BW_TERRAIN_ELECTRIC);
    g_trick_room = 1;
    enter(3);
    BW_CHECK_EQ("in Trick Room: started", bw_bt_kind(), BW_TERRAIN_PSYCHIC);
    BW_CHECK_EQ("one factor for them all", fake_event_factors(), 6);

    BW_CHECK_EQ("no `background`: no command for one", g_n_pictures, 0);

    printf("a terrain runs out\n");
    g_heard = 0;
    for (i = 0; i < 4; i++) {
        turn_end();
    }
    BW_CHECK_EQ("after four turns: one left", bw_bt_turns(), 1);
    BW_CHECK_EQ("still up", bw_bt_kind(), BW_TERRAIN_PSYCHIC);
    turn_end();
    BW_CHECK_EQ("after five: gone", bw_bt_kind(), BW_TERRAIN_NONE);
    BW_CHECK_EQ("the event of the end", g_heard == 1 && g_now == BW_TERRAIN_NONE && g_was == BW_TERRAIN_PSYCHIC, 1);
    BW_CHECK_EQ("its factor is gone", fake_event_factors(), 5);
    BW_CHECK_EQ("nothing to end", bw_bt_end(g_flow), 0);
    BW_CHECK_EQ("a kind that is none", bw_bt_start(g_flow, 0, 5, 0, 0, 0, 0, 0), 0);

    printf("a terrain's background\n");
    reset();
    line(BW_BH_MOVE, "600 = electric_terrain background=60 scroll=-3 scroll.2=20");
    line(BW_BH_MOVE, "601 = psychic_terrain");
    line(BW_BH_ABILITY, "300 = start_terrain");
    line(BW_BH_ABILITY, "301 = start_terrain terrain=grassy background=0");
    line(BW_BH_ABILITY, "302 = start_terrain terrain=psychic");
    line(BW_BH_ABILITY, "303 = start_terrain background=none");
    bw_bh_check();
    hold(0, 300);
    hold(1, 301);
    hold(2, 302);
    hold(3, 303);
    enter(0);
    BW_CHECK_EQ("an ability with no key: the move's", g_n_pictures == 1 && g_pictures[0][0] == 61, 1);
    BW_CHECK_EQ("and its movement", g_pictures[0][1], (-3 & 0xFF) | 20 << 8);
    BW_CHECK_EQ("before the pop-up and the line", g_pictures[0][2], 0);
    enter(1);
    BW_CHECK_EQ("its own, file 0", g_n_pictures == 2 && g_pictures[1][0] == 1 && g_pictures[1][1] == 0, 1);
    enter(2);
    BW_CHECK_EQ("a terrain with none: the view's own", g_n_pictures == 3 && g_pictures[2][0] == 0, 1);
    enter(3);
    BW_CHECK_EQ("`none` over the move's: no command", g_n_pictures, 3);
    bw_bt_end(g_flow);
    BW_CHECK_EQ("nothing to take away", g_n_pictures, 3);
    bw_bt_start(g_flow, 0, BW_TERRAIN_ELECTRIC, 1, 0, 0, 0, 0);
    BW_CHECK_EQ("battle code: the move's", g_n_pictures == 4 && g_pictures[3][0] == 61, 1);
    turn_end();
    BW_CHECK_EQ("its last turn: taken away", g_n_pictures == 5 && g_pictures[4][0] == 0, 1);

    printf("the ground\n");
    g_poke[2].floating = 1;
    BW_CHECK_EQ("on the ground", bw_bt_grounded(g_flow, 1), 1);
    BW_CHECK_EQ("in the air", bw_bt_grounded(g_flow, 2), 0);

    printf("handlers that start a terrain from its event\n");
    reset();
    for (i = 0; i < 6; i++) {
        BTL_EVENT_AddFactor(3, (u32)i, 3, 0, (u8)(0x50 + i), k_restart, 1);
    }
    bw_bt_start(g_flow, 0, BW_TERRAIN_ELECTRIC, 0, 0, 0, 0, 0);
    BW_CHECK_EQ("it stops at the limit", g_deepest, BW_BT_EVENT_DEPTH);
    BW_CHECK_EQ("a terrain is up", bw_bt_kind() != BW_TERRAIN_NONE, 1);
    BW_CHECK_EQ("one terrain factor", fake_event_factors(), 7);
    BW_CHECK_EQ("and few starts in all", g_restarts <= BW_BT_EVENT_DEPTH * 6, 1);
    g_deepest = 0;
    bw_bt_end(g_flow);
    BW_CHECK_EQ("the limit starts again", g_deepest, BW_BT_EVENT_DEPTH);

    printf("a factor that is used up\n");
    gems();

    bw_bh_clear();
    BW_REPORT("test_battle_terrain");
}
