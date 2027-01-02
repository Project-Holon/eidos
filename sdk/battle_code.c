/*
 * sdk/battle_code.c -- a mod's own battle code (docs/battle-code.md).
 *
 * A move, an ability or a held item whose handler table line has a `code`
 * part (`300 = code entry turn_end`, sdk/battle_handlers.c) gets one row
 * per battle event it names in its factor's table, joined after the rows of
 * any other base on the line.  Every such row calls bc_run, which fires
 * battle.code to the mod whose line it is.  A field or side effect a mod
 * adds with battle_field_add is a factor of its own, whose rows do the same.
 *
 * While the mod's handler runs, the battle_* services read and change the
 * values of the running event (the game's event variable stack, through the
 * game's own TryGetVar, OverwriteVar and MultiplyVar, so a value keeps the
 * bounds and the set-once rule the event gave it) and queue effects as the
 * game's own handlers do: one HANDEX record each, committed in call order,
 * which the flow shows with the game's own text and animation.
 *
 * The overlay functions this file calls by name, for the overlay link
 * (tools/ovlink.py):
 *
 * symbols:
 *   BTL_CALC_MakeDefaultSickCont         0x021D7D18  thumb  ov093
 *   BTL_CALC_MakeSickContTurns           0x021D7D78  thumb  ov093
 *   BTL_EVENT_AddFactor                  0x021D6F0C  thumb  ov093
 *   BTL_EVENT_FindFactor                 0x021D732C  thumb  ov093
 *   BTL_EVENT_FindNextFactor             0x021D7360  thumb  ov093
 *   BTL_EVENT_GetFactorKey               0x021D70A8  thumb  ov093
 *   BTL_EVENT_MultiplyVar                0x021D7704  thumb  ov093
 *   BTL_EVENT_OverwriteVar               0x021D76BC  thumb  ov093
 *   BTL_EVENT_RemoveFactor               0x021D7040  thumb  ov093
 *   BTL_EVENT_TryGetVar                  0x021D778C  thumb  ov093
 *   BTL_SERVER_FLOW_AllocCmdRecord       0x021C88A4  thumb  ov093
 *   BTL_SERVER_FLOW_AppendMsgRecordArg   0x021C8860  thumb  ov093
 *   BTL_SERVER_FLOW_CommitCmdRecord      0x021C88C8  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeParam         0x021C7CF4  thumb  ov093
 *   BTL_SERVER_FLOW_InitMsgRecord        0x021C8838  thumb  ov093
 *   BTL_SERVER_FLOW_PushCmdRecord        0x021C88B4  thumb  ov093
 */
#include <stddef.h>
#include <string.h>

#include "battle_code.h"
#include "battle_weather.h"
#include "battle_handlers.h"
#include "battle_terrain.h"
#include "terrain_table.h"
#include "game_numbers.h"
#include "mod_api.h"
#include "mod_loader.h"

/* The game's functions are weak, so that a link without the game (a test)
 * still succeeds (as sdk/mod_event_battle.c's). */
#if defined(__GNUC__) || defined(__clang__)
#define BW_PORT_WEAK __attribute__((weak))
#else
#define BW_PORT_WEAK
#endif

/* ------------------------------------------------------------------ */
/* The game's own types and functions                                  */
/* ------------------------------------------------------------------ */

struct BtlEventFactor;
struct BtlServerFlow;
struct BtlPokeParam;

/* btl_event_types.h: one row of a factor's handler table */
typedef void (*BcHandler)(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work);
typedef struct {
    int eventId;
    BcHandler handler;
} BcRow;

/* hand_common_types.h: a message the flow shows */
typedef struct {
    u16 strId;
    u8  strType;
    u8  argCount;
    u32 args[GAME_MESSAGE_ARGS];
} BcStrParam;

/* btl_pokeparam_types.h: the whole union, every member: its shape decides
 * how WebAssembly passes and returns it, and the game's definition and this
 * one must agree (the same copy as stubs/ov/patch_ov093_hand_waza.c's) */
union SickCont {
    u32 raw;
    struct { u32 kind : 3; u32 paramLow : 6; u32 paramHigh : 6; u32 flags : 17; } byPart;
    struct { u32 kind : 3; u32 index : 6; u32 value : 16; u32 flagsWide : 7; } byValue;
    struct { u32 kind : 3; u32 skip : 12; u32 value : 16; u32 extra : 1; } wideParam;
    struct { u32 kind : 3; u32 skip : 22; u32 flag : 1; u32 extra : 6; } flagMid;
    struct { u32 kind : 3; u32 skip : 28; u32 flag : 1; } flagHigh;
    struct { u32 kind : 3; u32 index : 6; u32 extra : 23; } indexOnly;
};

/* hand_common_types.h: the records (HANDEX_KIND_*), as the game lays them out */
typedef struct { u32 header; BcStrParam message; } BcMessage;
typedef struct { u32 header; u16 amount; u8 pokeId; u8 pad07; BcStrParam message; } BcRecoverHp;
typedef struct { u32 header; u16 amount; u8 pokeId; u8 flags; u32 pad08; BcStrParam message; } BcDamage;
typedef struct { u32 header; u16 itemId; u8 pokeId; u8 announce; u32 pad08; BcStrParam message; } BcSetItem;
typedef struct { u32 header; u8 pokeId; u8 counterId; u8 value; } BcSetCounter;
typedef struct {
    u32 header; u32 sickKind; u8 pokeIds[12]; u8 pokeCount; u8 suppressMessage; u8 pad16[2]; BcStrParam message;
} BcCureSick;
typedef struct {
    u32 header; u32 sickKind; u32 sickCont; u8 suppressMessage; u8 fromMove; u8 ignoreImmunity; u8 pokeId;
    u8 useOwnMessage; u8 pad11[3]; BcStrParam message;
} BcAddSick;
typedef struct {
    u32 header; u32 rankKind; u32 serialNumber; s8 volume; u8 fromMove; u8 showMessage; u8 targetCount;
    u8 targets[8]; BcStrParam message;
} BcRankEffect;
/* (the last byte: 1 leaves the game's line out, as patch_ov093_hand_waza.c's Burn Up uses it) */
typedef struct { u32 header; u16 typePair; u8 pokeId; u8 noLine; } BcChangeType;
typedef struct { u32 header; u8 pokeId; u8 percent; } BcFlinch;
typedef struct { u32 flags; u8 weather; u8 turns; } BcWeather;

#define HANDEX_KIND_ABILITY_WINDOW_IN  2
#define HANDEX_KIND_ABILITY_WINDOW_OUT 3
#define HANDEX_KIND_MESSAGE      4
#define HANDEX_KIND_RECOVER_HP   5
#define HANDEX_KIND_DAMAGE       7
#define HANDEX_KIND_CURE_SICK    0x0B
#define HANDEX_KIND_ADD_SICK     0x0C
#define HANDEX_KIND_RANK_EFFECT  0x0E
#define HANDEX_KIND_CHANGE_TYPE  0x14
#define HANDEX_KIND_WEATHER      0x1D
#define HANDEX_KIND_SET_ITEM     0x20
#define HANDEX_KIND_SET_COUNTER  0x26
#define HANDEX_KIND_FLINCH       0x2B

#define BTL_STRTYPE_STD     1
#define BTL_STRTYPE_SET     2
#define BTL_STR_HP_RESTORED 387     /* bank 14: "<Pokemon>'s HP was restored." */
#define BTL_SICK_ALL_MAJOR  0x24    /* a cure's kind: whichever major status */
#define BTL_EVENT_TYPE_SIDE  2
#define BTL_EVENT_TYPE_FIELD 3
#define FIELD_PRIORITY       3      /* as a terrain's */
#define SIDE_PRIORITY        2      /* as Crafty Shield's */
#define WEATHER_FOREVER      0xFF

extern void *BTL_SERVER_FLOW_AllocCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_CommitCmdRecord(struct BtlServerFlow *flow, void *record) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_PushCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_InitMsgRecord(BcStrParam *record, int kind, int stringId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_AppendMsgRecordArg(BcStrParam *message, u32 arg) BW_PORT_WEAK;
extern struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, int pokeId) BW_PORT_WEAK;
extern int BTL_EVENT_TryGetVar(int key, int *out) BW_PORT_WEAK;
extern int BTL_EVENT_OverwriteVar(int key, __UINTPTR_TYPE__ value) BW_PORT_WEAK;
extern void BTL_EVENT_MultiplyVar(int key, s32 multiplier) BW_PORT_WEAK;
extern struct BtlEventFactor *BTL_EVENT_AddFactor(int factorType, u32 key, int priority, u32 subPriority,
                                                  u8 ownerId, const BcRow *handlers, u16 handlerCount) BW_PORT_WEAK;
extern void BTL_EVENT_RemoveFactor(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern struct BtlEventFactor *BTL_EVENT_FindFactor(int factorType, int ownerId) BW_PORT_WEAK;
extern struct BtlEventFactor *BTL_EVENT_FindNextFactor(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern u16 BTL_EVENT_GetFactorKey(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern union SickCont BTL_CALC_MakeDefaultSickCont(int kind) BW_PORT_WEAK;
extern union SickCont BTL_CALC_MakeSickContTurns(u32 turns) BW_PORT_WEAK;

/* sdk/mod_event_battle.c: battle.code to one mod; a battle Pokemon's reference */
extern int bw_mod_battle_code(void *flow, void *poke, u32 battle_id, u32 point, u32 kind, u32 id, u32 side,
                              u32 owner, const char *ns);
extern void bw_mod_battle_ref(void *flow, void *poke, BwMonRef *out);

/* ------------------------------------------------------------------ */
/* The running handler                                                 */
/* ------------------------------------------------------------------ */

#define MAX_DEPTH  8
#define WORK_SLOTS 4
#define MAX_FIELDS 32
#define MAX_ROWS   24               /* battle_handlers.c's MAX_POINTS */
#define FIELD_OWNER_FIRST 0xC0      /* a mod effect's factor owner: 0xC0 + its slot */

typedef struct {
    struct BtlServerFlow *flow;
    struct BtlEventFactor *factor;
    int type, id, root;
    u8  owner;
} Frame;

static Frame g_frames[MAX_DEPTH];
static int   g_depth;
static int   g_type = -1, g_event;          /* the row the dispatch is about to call */

/* The numbers each running factor keeps (battle_work): one entry per factor. */
typedef struct {
    struct BtlEventFactor *factor;
    s32 value[WORK_SLOTS];
} Work;
static Work g_work[64];

/* The field and side effects mods added. */
typedef struct {
    int used;
    int kind, side, id, root;
    u8  poke;                       /* the Pokemon whose code added it */
    struct BtlEventFactor *factor;
    BcRow rows[MAX_ROWS];
} Field;
static Field g_fields[MAX_FIELDS];

static void bc_run(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work);

void bw_bc_dispatch(int type, int event)
{
    g_type = type;
    g_event = event;
}

static const Frame *top(void)
{
    return g_depth > 0 && g_depth <= MAX_DEPTH ? &g_frames[g_depth - 1] : NULL;
}

void *bw_bc_flow(struct BtlEventFactor **factor)
{
    const Frame *f = top();

    if (factor != NULL) {
        *factor = f != NULL ? f->factor : NULL;
    }
    return f != NULL ? f->flow : NULL;
}

int bw_bc_owner(void)
{
    return top() != NULL ? top()->owner : -1;
}

int bw_bc_enter(void *flow, struct BtlEventFactor *factor, int type, int id, int root, u32 owner)
{
    Frame *f;

    if (g_depth >= MAX_DEPTH) {
        return -1;
    }
    f = &g_frames[g_depth++];
    f->flow = (struct BtlServerFlow *)flow;
    f->factor = factor;
    f->type = type;
    f->id = id;
    f->root = root;
    f->owner = (u8)owner;
    return 0;
}

void bw_bc_leave(void)
{
    g_depth -= g_depth > 0;
}

/* The rows of an id's code part, into out (MAX_ROWS of them): how many. */
int bw_bc_rows(int type, int id, void *out, u32 *count)
{
    const u16 *points;
    int n = bw_bh_code_points(type, id, &points), i;
    BcRow *rows = (BcRow *)out;

    for (i = 0; i < n && i < MAX_ROWS; i++) {
        rows[i].eventId = points[i];
        rows[i].handler = bc_run;
    }
    *count = (u32)(n < MAX_ROWS ? n : MAX_ROWS);
    return n > 0;
}

u32 bw_bc_row_size(void)
{
    return (u32)sizeof(BcRow);
}

/* A factor came onto the field: its numbers start at zero. */
void bw_bc_factor_added(struct BtlEventFactor *factor)
{
    u32 i, free_at = (u32)-1;

    if (factor == NULL) {
        return;
    }
    for (i = 0; i < sizeof g_work / sizeof g_work[0]; i++) {
        if (g_work[i].factor == factor) {
            free_at = i;
            break;
        }
        if (g_work[i].factor == NULL && free_at == (u32)-1) {
            free_at = i;
        }
    }
    if (free_at == (u32)-1) {
        free_at = 0;                /* (a full table: the oldest goes) */
    }
    g_work[free_at].factor = factor;
    memset(g_work[free_at].value, 0, sizeof g_work[free_at].value);
}

static Work *work_of(struct BtlEventFactor *factor)
{
    u32 i;

    for (i = 0; factor != NULL && i < sizeof g_work / sizeof g_work[0]; i++) {
        if (g_work[i].factor == factor) {
            return &g_work[i];
        }
    }
    return NULL;
}

static void bc_run(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    Frame *f;
    int type = g_type, event = g_event, kind, id, root, side = 0;
    u8 poke = ownerId;
    const char *ns;
    u32 owner;

    (void)work;
    if (factor == NULL || g_depth >= MAX_DEPTH || BTL_EVENT_GetFactorKey == NULL) {
        return;
    }
    id = BTL_EVENT_GetFactorKey(factor);
    kind = type;
    if (type == BTL_EVENT_TYPE_FIELD || type == BTL_EVENT_TYPE_SIDE) {
        int k = (int)ownerId - FIELD_OWNER_FIRST;

        if (k < 0 || k >= MAX_FIELDS || !g_fields[k].used) {
            return;
        }
        root = g_fields[k].root;
        side = g_fields[k].side;
        poke = g_fields[k].poke;
        kind = g_fields[k].kind;
    } else {
        root = bw_bh_code_root(type, id);
    }
    if (root < 0 || bw_mod_loader_owner_at((u32)root, &ns, &owner) != 0 || BTL_SERVER_FLOW_GetPokeParam == NULL) {
        return;
    }
    f = &g_frames[g_depth++];
    f->flow = (struct BtlServerFlow *)context;
    f->factor = factor;
    f->type = type;
    f->id = id;
    f->root = root;
    f->owner = poke;
    (void)bw_mod_battle_code(context, BTL_SERVER_FLOW_GetPokeParam(f->flow, poke), poke, (u32)event, (u32)kind,
                             (u32)id, (u32)side, owner, ns);
    g_depth--;
}

int bw_bc_root(void)
{
    const Frame *f = top();

    return f != NULL ? f->root : -1;
}

/* ------------------------------------------------------------------ */
/* The services                                                        */
/* ------------------------------------------------------------------ */

s32 bw_bc_var(u32 key, s32 *out)
{
    int v;

    if (top() == NULL || out == NULL || BTL_EVENT_TryGetVar == NULL || key == 0 || key > 0xFFFF
        || !BTL_EVENT_TryGetVar((int)key, &v)) {
        return -1;
    }
    *out = v;
    return 0;
}

s32 bw_bc_var_set(u32 key, s32 value)
{
    if (top() == NULL || BTL_EVENT_OverwriteVar == NULL || key == 0 || key > 0xFFFF) {
        return -1;
    }
    return BTL_EVENT_OverwriteVar((int)key, (__UINTPTR_TYPE__)(__INTPTR_TYPE__)value) ? 0 : -1;
}

s32 bw_bc_var_mul(u32 key, u32 ratio)
{
    int v;

    if (top() == NULL || BTL_EVENT_MultiplyVar == NULL || BTL_EVENT_TryGetVar == NULL || key == 0
        || key > 0xFFFF || !BTL_EVENT_TryGetVar((int)key, &v)) {
        return -1;
    }
    BTL_EVENT_MultiplyVar((int)key, (s32)ratio);
    return 0;
}

/* A battle id that names a Pokemon of this battle. */
static int poke_ok(const Frame *f, u32 id)
{
    return f != NULL && id < 24 && BTL_SERVER_FLOW_GetPokeParam != NULL
        && BTL_SERVER_FLOW_GetPokeParam(f->flow, (int)id) != NULL;
}

s32 bw_bc_mon(u32 battle_id, BwMonRef *out)
{
    const Frame *f = top();

    if (out == NULL || !poke_ok(f, battle_id)) {
        return -1;
    }
    bw_mod_battle_ref(f->flow, BTL_SERVER_FLOW_GetPokeParam(f->flow, (int)battle_id), out);
    return 0;
}

/* A record of `kind` for the running handler's Pokemon, or NULL. */
static void *record(const Frame **fp, int kind)
{
    const Frame *f = top();

    *fp = f;
    if (f == NULL || BTL_SERVER_FLOW_AllocCmdRecord == NULL || BTL_SERVER_FLOW_CommitCmdRecord == NULL) {
        return NULL;
    }
    return BTL_SERVER_FLOW_AllocCmdRecord(f->flow, kind, f->owner);
}

static void commit(const Frame *f, void *rec)
{
    BTL_SERVER_FLOW_CommitCmdRecord(f->flow, rec);
}

s32 bw_bc_banner(u32 battle_id, u32 show)
{
    const Frame *f = top();

    if (!poke_ok(f, battle_id) || BTL_SERVER_FLOW_PushCmdRecord == NULL) {
        return -1;
    }
    BTL_SERVER_FLOW_PushCmdRecord(f->flow, show ? HANDEX_KIND_ABILITY_WINDOW_IN : HANDEX_KIND_ABILITY_WINDOW_OUT,
                                  (int)battle_id);
    return 0;
}

s32 bw_bc_line(u32 set, u32 line, u32 battle_id)
{
    const Frame *f;
    BcMessage *m;

    if (line > 0xFFFF || BTL_SERVER_FLOW_InitMsgRecord == NULL || BTL_SERVER_FLOW_AppendMsgRecordArg == NULL) {
        return -1;
    }
    if (top() == NULL || !poke_ok(top(), battle_id) || (m = (BcMessage *)record(&f, HANDEX_KIND_MESSAGE)) == NULL) {
        return -1;
    }
    BTL_SERVER_FLOW_InitMsgRecord(&m->message, set ? BTL_STRTYPE_SET : BTL_STRTYPE_STD, (int)line);
    BTL_SERVER_FLOW_AppendMsgRecordArg(&m->message, battle_id);
    commit(f, m);
    return 0;
}

s32 bw_bc_heal(u32 battle_id, u32 amount)
{
    const Frame *f;
    BcRecoverHp *r;

    if (amount == 0 || !poke_ok(top(), battle_id) || BTL_SERVER_FLOW_InitMsgRecord == NULL
        || (r = (BcRecoverHp *)record(&f, HANDEX_KIND_RECOVER_HP)) == NULL) {
        return -1;
    }
    r->pokeId = (u8)battle_id;
    r->amount = (u16)(amount > 0xFFFF ? 0xFFFF : amount);
    BTL_SERVER_FLOW_InitMsgRecord(&r->message, BTL_STRTYPE_SET, BTL_STR_HP_RESTORED);
    BTL_SERVER_FLOW_AppendMsgRecordArg(&r->message, battle_id);
    commit(f, r);
    return 0;
}

s32 bw_bc_damage(u32 battle_id, u32 amount)
{
    const Frame *f;
    BcDamage *d;

    if (amount == 0 || !poke_ok(top(), battle_id) || (d = (BcDamage *)record(&f, HANDEX_KIND_DAMAGE)) == NULL) {
        return -1;
    }
    d->pokeId = (u8)battle_id;
    d->amount = (u16)(amount > 0xFFFF ? 0xFFFF : amount);
    commit(f, d);
    return 0;
}

s32 bw_bc_stat(u32 battle_id, u32 stat, s32 stages)
{
    const Frame *f;
    BcRankEffect *r;

    if (stat < 1 || stat > 7 || stages == 0 || stages < -6 || stages > 6 || !poke_ok(top(), battle_id)
        || (r = (BcRankEffect *)record(&f, HANDEX_KIND_RANK_EFFECT)) == NULL) {
        return -1;
    }
    r->rankKind = stat;
    r->volume = (s8)stages;
    r->showMessage = 1;
    r->targetCount = 1;
    r->targets[0] = (u8)battle_id;
    commit(f, r);
    return 0;
}

s32 bw_bc_status(u32 battle_id, u32 status, u32 turns)
{
    const Frame *f;
    BcAddSick *s;

    if (status == 0 || status >= BTL_SICK_ALL_MAJOR || turns > 63 || !poke_ok(top(), battle_id)
        || BTL_CALC_MakeDefaultSickCont == NULL || BTL_CALC_MakeSickContTurns == NULL
        || (s = (BcAddSick *)record(&f, HANDEX_KIND_ADD_SICK)) == NULL) {
        return -1;
    }
    s->sickKind = status;
    s->sickCont = turns != 0 ? BTL_CALC_MakeSickContTurns(turns).raw : BTL_CALC_MakeDefaultSickCont((int)status).raw;
    s->pokeId = (u8)battle_id;
    commit(f, s);
    return 0;
}

/* Poison that hurts more each turn (Toxic's: BTL_SICKCONT_MakeKind1Index15). */
s32 bw_bc_bad_poison(u32 battle_id)
{
    const Frame *f;
    BcAddSick *s;

    if (!poke_ok(top(), battle_id) || (s = (BcAddSick *)record(&f, HANDEX_KIND_ADD_SICK)) == NULL) {
        return -1;
    }
    s->sickKind = 5;
    s->sickCont = 1u | 15u << 3;
    s->pokeId = (u8)battle_id;
    commit(f, s);
    return 0;
}

s32 bw_bc_cure(u32 battle_id, u32 status)
{
    const Frame *f;
    BcCureSick *c;

    if (status >= BTL_SICK_ALL_MAJOR || !poke_ok(top(), battle_id)
        || (c = (BcCureSick *)record(&f, HANDEX_KIND_CURE_SICK)) == NULL) {
        return -1;
    }
    c->sickKind = status == 0 ? BTL_SICK_ALL_MAJOR : status;
    c->pokeIds[0] = (u8)battle_id;
    c->pokeCount = 1;
    commit(f, c);
    return 0;
}

s32 bw_bc_types(u32 battle_id, u32 type1, u32 type2)
{
    const Frame *f;
    BcChangeType *t;

    if (type1 > 0xFF || type2 > 0xFF || !poke_ok(top(), battle_id)
        || (t = (BcChangeType *)record(&f, HANDEX_KIND_CHANGE_TYPE)) == NULL) {
        return -1;
    }
    t->typePair = (u16)((type1 << 8) | type2);     /* (BTL_TYPEPAIR_Make's packing) */
    t->pokeId = (u8)battle_id;
    commit(f, t);
    return 0;
}

s32 bw_bc_weather(u32 weather, u32 turns)
{
    const Frame *f;
    BcWeather *w;

    if (weather == 0 || (weather > 4 && weather != BW_WEATHER_END && bw_bw_get(weather) == NULL) || turns > 0xFE || (w = (BcWeather *)record(&f, HANDEX_KIND_WEATHER)) == NULL) {
        return -1;
    }
    w->weather = (u8)weather;
    w->turns = (u8)(turns == 0 ? WEATHER_FOREVER : turns);
    commit(f, w);
    return 0;
}

s32 bw_bc_flinch(u32 battle_id, u32 chance)
{
    const Frame *f;
    BcFlinch *r;

    if (chance > 100 || !poke_ok(top(), battle_id) || (r = (BcFlinch *)record(&f, HANDEX_KIND_FLINCH)) == NULL) {
        return -1;
    }
    r->pokeId = (u8)battle_id;
    r->percent = (u8)chance;
    commit(f, r);
    return 0;
}

s32 bw_bc_counter(u32 battle_id, u32 counter, u32 value)
{
    const Frame *f;
    BcSetCounter *c;

    if (counter > 0xFF || value > 0xFF || !poke_ok(top(), battle_id)
        || (c = (BcSetCounter *)record(&f, HANDEX_KIND_SET_COUNTER)) == NULL) {
        return -1;
    }
    c->pokeId = (u8)battle_id;
    c->counterId = (u8)counter;
    c->value = (u8)value;
    commit(f, c);
    return 0;
}

s32 bw_bc_item(u32 battle_id, u32 item)
{
    const Frame *f;
    BcSetItem *s;

    if (item > 0xFFFF || !poke_ok(top(), battle_id) || (s = (BcSetItem *)record(&f, HANDEX_KIND_SET_ITEM)) == NULL) {
        return -1;
    }
    s->pokeId = (u8)battle_id;
    s->itemId = (u16)item;
    commit(f, s);
    return 0;
}

s32 bw_bc_work(u32 slot, s32 *out)
{
    const Frame *f = top();
    Work *w = f != NULL ? work_of(f->factor) : NULL;

    if (w == NULL || out == NULL || slot >= WORK_SLOTS) {
        return -1;
    }
    *out = w->value[slot];
    return 0;
}

s32 bw_bc_work_set(u32 slot, s32 value)
{
    const Frame *f = top();
    Work *w = f != NULL ? work_of(f->factor) : NULL;

    if (w == NULL || slot >= WORK_SLOTS) {
        return -1;
    }
    w->value[slot] = value;
    return 0;
}

/* Whether slot k's effect is still in the game's factor list (a battle's
 * end empties the list); a slot whose effect is gone is free again. */
static int field_alive(int k)
{
    Field *e = &g_fields[k];
    struct BtlEventFactor *fa;

    if (!e->used) {
        return 0;
    }
    for (fa = BTL_EVENT_FindFactor(e->kind != BW_BC_SIDE ? BTL_EVENT_TYPE_FIELD : BTL_EVENT_TYPE_SIDE,
                                   FIELD_OWNER_FIRST + k);
         fa != NULL && fa != e->factor; fa = BTL_EVENT_FindNextFactor(fa)) {
    }
    if (fa != e->factor) {
        e->used = 0;
        return 0;
    }
    return 1;
}

/* The slot of a mod effect still on the field, or -1. */
static int field_find(int kind, int side, int id, int root)
{
    int k;

    for (k = 0; k < MAX_FIELDS; k++) {
        Field *e = &g_fields[k];

        if (e->used && e->kind == kind && e->id == id && e->root == root && (kind == BW_BC_FIELD || e->side == side)
            && field_alive(k)) {
            return k;
        }
    }
    return -1;
}

static s32 effect_add(u32 kind, u32 side, u32 id, int root, int owner, const u16 *points, u32 count)
{
    Field *e;
    int k, type;
    u32 i;

    if (id == 0 || id > 0xFFFF
        || points == NULL || count == 0 || count > MAX_ROWS || BTL_EVENT_AddFactor == NULL
        || BTL_EVENT_FindFactor == NULL || BTL_EVENT_FindNextFactor == NULL) {
        return -1;
    }
    if (field_find((int)kind, (int)side, (int)id, root) >= 0) {
        return -1;                  /* (already up) */
    }
    for (k = 0; k < MAX_FIELDS && field_alive(k); k++) {
    }
    if (k == MAX_FIELDS) {
        return -1;
    }
    e = &g_fields[k];
    for (i = 0; i < count; i++) {
        if (points[i] == 0 || (points[i] > 0xFF && points[i] != BW_BC_TERRAIN)) {
            return -1;
        }
        e->rows[i].eventId = points[i];
        e->rows[i].handler = bc_run;
    }
    type = kind != BW_BC_SIDE ? BTL_EVENT_TYPE_FIELD : BTL_EVENT_TYPE_SIDE;
    e->used = 1;
    e->kind = (int)kind;
    e->side = (int)side;
    e->id = (int)id;
    e->root = root;
    e->poke = owner;
    e->factor = BTL_EVENT_AddFactor(type, id, type == BTL_EVENT_TYPE_FIELD ? FIELD_PRIORITY : SIDE_PRIORITY, 0,
                                    (u8)(FIELD_OWNER_FIRST + k), e->rows, (u16)count);
    if (e->factor == NULL) {
        e->used = 0;
        return -1;
    }
    bw_bc_factor_added(e->factor);
    return 0;
}

s32 bw_bc_field_add(u32 kind, u32 side, u32 id, const u16 *points, u32 count)
{
    const Frame *f = top();

    side = kind == BW_BC_MON && side >= 256u ? side - 256u : side;      /* (`battler[id]` and its like) */
    if (f == NULL || (kind != BW_BC_FIELD && kind != BW_BC_SIDE && kind != BW_BC_MON)
        || (kind == BW_BC_MON ? !poke_ok(f, side) : side > 1)) {
        return -1;
    }
    return effect_add(kind, side, id, f->root, f->owner, points, count);
}

/* A state of the field whose code is a table's line (a weather, sdk/battle_weather.c): one of its kind at a time. */
s32 bw_bc_state_add(void *flow, u32 kind, u32 side, u32 id, int root, const u16 *points, u32 count)
{
    (void)flow;
    bw_bc_state_end(kind);
    return effect_add(kind, side, id, root, 0xFF, points, count);
}

void bw_bc_state_end(u32 kind)
{
    int k;

    for (k = 0; k < MAX_FIELDS; k++) {
        if (g_fields[k].used && g_fields[k].kind == (int)kind && field_alive(k)) {
            BTL_EVENT_RemoveFactor(g_fields[k].factor);
            g_fields[k].used = 0;
        }
    }
}

s32 bw_bc_field_remove(u32 kind, u32 side, u32 id)
{
    const Frame *f = top();
    int k;

    side = kind == BW_BC_MON && side >= 256u ? side - 256u : side;
    if (f == NULL || BTL_EVENT_RemoveFactor == NULL || BTL_EVENT_FindFactor == NULL
        || BTL_EVENT_FindNextFactor == NULL
        || (k = field_find((int)kind, (int)side, (int)id, f->root)) < 0) {
        return -1;
    }
    BTL_EVENT_RemoveFactor(g_fields[k].factor);
    g_fields[k].used = 0;
    return 0;
}

void bw_bc_mon_left(u32 battle_id)
{
    int k;

    for (k = 0; k < MAX_FIELDS; k++) {
        if (g_fields[k].used && g_fields[k].kind == BW_BC_MON && g_fields[k].side == (int)battle_id && field_alive(k)
            && BTL_EVENT_RemoveFactor != NULL) {
            BTL_EVENT_RemoveFactor(g_fields[k].factor);
            g_fields[k].used = 0;
        }
    }
}

/* The states of the field and the terrain (sdk/battle_terrain.c). */

s32 bw_bc_terrain_get(s32 *terrain, s32 *turns)
{
    if (top() == NULL || terrain == NULL || turns == NULL) {
        return -1;
    }
    *terrain = bw_bt_kind();
    *turns = bw_bt_turns();
    return 0;
}

s32 bw_bc_weather_get(s32 *weather, s32 *turns)
{
    const Frame *f = top();

    if (f == NULL || weather == NULL || turns == NULL) {
        return -1;
    }
    *weather = bw_bt_weather(f->flow);
    *turns = bw_bt_weather_turns(f->flow);
    return 0;
}

s32 bw_bc_grounded(u32 battle_id, s32 *out)
{
    const Frame *f = top();

    if (out == NULL || !poke_ok(f, battle_id)) {
        return -1;
    }
    *out = bw_bt_grounded(f->flow, (int)battle_id);
    return 0;
}

s32 bw_bc_terrain_start(u32 terrain, u32 turns, u32 ratio, u32 hp)
{
    const Frame *f = top();

    /* (the bounds of the `turns`, `ratio` and `hp` keys) */
    if (f == NULL || terrain < BW_TERRAIN_MISTY || (terrain > BW_TERRAIN_PSYCHIC && bw_tt_get((int)terrain) == NULL) || turns > 63 || ratio > 4 * 4096
        || hp > 16) {
        return -1;
    }
    return bw_bt_start(f->flow, f->owner, (int)terrain, turns, ratio, hp, 0, 0) ? 0 : -1;
}

s32 bw_bc_terrain_end(void)
{
    const Frame *f = top();

    return f != NULL && bw_bt_end(f->flow) ? 0 : -1;
}

void bw_bc_services(BwModServices *s)
{
    if (s == NULL) {
        return;
    }
    s->battle_var = bw_bc_var;
    s->battle_var_set = bw_bc_var_set;
    s->battle_var_mul = bw_bc_var_mul;
    s->battle_mon = bw_bc_mon;
    s->battle_banner = bw_bc_banner;
    s->battle_line = bw_bc_line;
    s->battle_heal = bw_bc_heal;
    s->battle_damage = bw_bc_damage;
    s->battle_stat = bw_bc_stat;
    s->battle_status = bw_bc_status;
    s->battle_cure = bw_bc_cure;
    s->battle_types = bw_bc_types;
    s->battle_weather_set = bw_bc_weather;
    s->battle_flinch = bw_bc_flinch;
    s->battle_counter = bw_bc_counter;
    s->battle_item = bw_bc_item;
    s->battle_work = bw_bc_work;
    s->battle_work_set = bw_bc_work_set;
    s->battle_field_add = bw_bc_field_add;
    s->battle_field_remove = bw_bc_field_remove;
    s->battle_terrain_get = bw_bc_terrain_get;
    s->battle_weather_get = bw_bc_weather_get;
    s->battle_grounded = bw_bc_grounded;
    s->battle_terrain_start = bw_bc_terrain_start;
    s->battle_terrain_end = bw_bc_terrain_end;
}
