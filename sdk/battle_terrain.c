/*
 * sdk/battle_terrain.c -- the terrains, and the states of the field a
 * handler line's `while` names (battle_terrain.h).
 *
 * The terrain is one field factor with an owner no game factor has, made of
 * the game's own event machinery as Gravity's and Safeguard's are.  Every
 * change of it (a start, an end, one that takes another's place) fires one
 * battle event of eidos's own, BW_BC_TERRAIN, to every factor.
 *
 * The overlay functions this file calls by name, for the overlay link
 * (tools/ovlink.py):
 *
 * symbols:
 *   BTL_CALC_DivideMaxHpMin1             0x021D7B74  thumb  ov093
 *   BTL_CALC_HasDefaultSickCont          0x021D7D6C  thumb  ov093
 *   BTL_EVENT_AddFactor                  0x021D6F0C  thumb  ov093
 *   BTL_EVENT_DispatchEventChecked       0x021D70F0  thumb  ov093
 *   BTL_EVENT_FindFactor                 0x021D732C  thumb  ov093
 *   BTL_EVENT_GetFactorKey               0x021D70A8  thumb  ov093
 *   BTL_EVENT_GetFactorWork              0x021D70B4  thumb  ov093
 *   BTL_EVENT_GetVar                     0x021D775C  thumb  ov093
 *   BTL_EVENT_MultiplyVar                0x021D7704  thumb  ov093
 *   BTL_EVENT_OverwriteVar               0x021D76BC  thumb  ov093
 *   BTL_EVENT_PopVarFrame                0x021D7540  thumb  ov093
 *   BTL_EVENT_PushVarFrame               0x021D74F8  thumb  ov093
 *   BTL_EVENT_RemoveFactor               0x021D7040  thumb  ov093
 *   BTL_EVENT_SetFactorWork              0x021D70DC  thumb  ov093
 *   BTL_EVENT_SetVarReadOnly             0x021D75EC  thumb  ov093
 *   BTL_FIELD_GetCountdownCount          0x021EF894  thumb  ov093
 *   BTL_FIELD_GetCountdownValue          0x021EF884  thumb  ov093
 *   BTL_FIELD_IsStaticSlotInUse          0x021EF948  thumb  ov093
 *   BTL_MAIN_IsPokeSamePair              0x021B9A24  thumb  ov093
 *   BTL_POKEPARAM_HasType                0x021D5814  thumb  ov093
 *   BTL_POKEPARAM_IsFainted              0x021D5B68  thumb  ov093
 *   BTL_POKEPARAM_IsHpFull               0x021D5B48  thumb  ov093
 *   BTL_SERVER_CMD_WriteCommand          0x021CCC0C  thumb  ov093
 *   BTL_SERVER_FLOW_AllocCmdRecord       0x021C88A4  thumb  ov093
 *   BTL_SERVER_FLOW_AppendMsgRecordArg   0x021C8860  thumb  ov093
 *   BTL_SERVER_FLOW_CalcMovePriority     0x021BC8EC  thumb  ov093
 *   BTL_SERVER_FLOW_CommitCmdRecord      0x021C88C8  thumb  ov093
 *   BTL_SERVER_FLOW_GetEffectiveWeather  0x021C2AB0  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeParam         0x021C7CF4  thumb  ov093
 *   BTL_SERVER_FLOW_InitMsgRecord        0x021C8838  thumb  ov093
 *   BTL_SERVER_FLOW_IsPokeFloatingById   0x021C8234  thumb  ov093
 *   BTL_SERVER_FLOW_PushCmdRecord        0x021C88B4  thumb  ov093
 */
#include <stdio.h>

#include "battle_terrain.h"
#include "battle_code.h"
#include "battle_gimmick.h"
#include "battle_handlers.h"
#include "battle_more.h"
#include "game_numbers.h"
#include "battle_weather.h"
#include "mod_api.h"
#include "terrain_table.h"

/* The game's functions are weak, so that a link without the game (a test)
 * still succeeds (as sdk/battle_code.c's). */
#if defined(__GNUC__) || defined(__clang__)
#define BW_PORT_WEAK __attribute__((weak))
#else
#define BW_PORT_WEAK
#endif

struct BtlEventFactor;
struct BtlServerFlow;
struct BtlPokeParam;

/* btl_event_types.h: one row of a factor's handler table */
typedef struct {
    int eventId;
    void (*handler)(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work);
} BtRow;

/* hand_common_types.h: a message the flow shows, and the records with one */
typedef struct {
    u16 strId;
    u16 typeAndCount;       /* strType, argCount, argFlag */
    u32 args[GAME_MESSAGE_ARGS];
} BtStrParam;
typedef struct { u32 header; BtStrParam message; } BtMessage;
typedef struct { u32 header; u16 amount; u8 pokeId; u8 pad07; BtStrParam message; } BtRecoverHp;
typedef struct { u32 header; u16 amount; u8 pokeId; u8 flags; u32 pad08; BtStrParam message; } BtDamage;

#define BTL_EVENT_TYPE_FIELD  3
#define FIELD_PRIORITY        3

#define HANDEX_KIND_ABILITY_WINDOW_IN  2
#define HANDEX_KIND_ABILITY_WINDOW_OUT 3
#define HANDEX_KIND_MESSAGE    4
#define HANDEX_KIND_RECOVER_HP 5
#define HANDEX_KIND_DAMAGE     7
#define BTL_STRTYPE_STD        1        /* one line of bank 15 */
#define BTL_STRTYPE_SET        2        /* a set of three in bank 14 */
#define BTL_STR_HP_RESTORED    387      /* bank 14: "<Pokemon>'s HP was restored." */

/* hand_common_types.h: event variables */
#define BTL_EVAR_POKE_ID        0x02
#define BTL_EVAR_ATTACKER_ID    0x03
#define BTL_EVAR_DEFENDER_ID    0x04
#define BTL_EVAR_MOVE_ID        0x12
#define BTL_EVAR_MOVE_TYPE      0x16
#define BTL_EVAR_SICK_ID        0x1D
#define BTL_EVAR_POWER_RATIO    0x31
#define BTL_EVAR_RATIO          0x35
#define BTL_EVAR_MESSAGE        0x3F
#define BTL_EVAR_NO_EFFECT_FLAG 0x40
#define BTL_EVAR_PREVENT_FLAG   0x41

/* the turn check's first pass of a phase is for the field, not a Pokemon
 * (BTL_SERVER_FLOW_ProcTurnCheckPhase) */
#define BTL_TURN_CHECK_FIELD    0x1F
#define BTL_EVENT_WEATHER_CHECK 0x7A    /* BTL_SERVER_FLOW_GetEffectiveWeather asks whether it counts */

#define BTL_SICK_SLEEP          2
#define BTL_SICK_CONFUSION      6
#define BTL_SICK_YAWN           0x0E
#define BTL_RATIO_HALF          0x800
#define POKETYPE_GRASS          11
#define POKETYPE_ELECTRIC       12
#define POKETYPE_PSYCHIC        13
#define POKETYPE_DRAGON         15
#define BTL_MOVE_EARTHQUAKE     89
#define BTL_MOVE_MAGNITUDE      222
#define BTL_MOVE_BULLDOZE       523
#define BTL_PRIORITY_ZERO       7       /* CalcMovePriority's zero: the record's priority plus 7 */
#define WEATHER_FOREVER         0xFF

/* btl_field_types.h: the field's static slots (BTL_FLDEFF_*) */
#define FLDEFF_TRICK_ROOM       1
#define FLDEFF_GRAVITY          2

typedef __INTPTR_TYPE__ sptr;           /* (types.h: an address-sized integer off the DS) */

extern struct BtlEventFactor *BTL_EVENT_AddFactor(int factorType, u32 key, int priority, u32 subPriority,
                                                  u8 ownerId, const BtRow *handlers, u16 handlerCount) BW_PORT_WEAK;
extern void BTL_EVENT_RemoveFactor(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern struct BtlEventFactor *BTL_EVENT_FindFactor(int factorType, int ownerId) BW_PORT_WEAK;
extern u16 BTL_EVENT_GetFactorKey(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern u32 BTL_EVENT_GetFactorWork(struct BtlEventFactor *factor, int index) BW_PORT_WEAK;
extern void BTL_EVENT_SetFactorWork(struct BtlEventFactor *factor, int index, u32 value) BW_PORT_WEAK;
extern sptr BTL_EVENT_GetVar(int key) BW_PORT_WEAK;
extern int BTL_EVENT_OverwriteVar(int key, __UINTPTR_TYPE__ value) BW_PORT_WEAK;
extern void BTL_EVENT_MultiplyVar(int key, s32 multiplier) BW_PORT_WEAK;
extern void BTL_EVENT_PushVarFrame(int line) BW_PORT_WEAK;
extern void BTL_EVENT_PopVarFrame(int line) BW_PORT_WEAK;
extern void BTL_EVENT_SetVarReadOnly(int key, __UINTPTR_TYPE__ value) BW_PORT_WEAK;
extern void BTL_EVENT_DispatchEventChecked(struct BtlServerFlow *context, int eventId) BW_PORT_WEAK;
extern void BTL_SERVER_CMD_WriteCommand(void *queue, u32 id, int layout, int *args) BW_PORT_WEAK;
extern void *BTL_SERVER_FLOW_AllocCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_CommitCmdRecord(struct BtlServerFlow *flow, void *record) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_PushCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_InitMsgRecord(BtStrParam *record, int kind, int stringId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_AppendMsgRecordArg(BtStrParam *message, u32 arg) BW_PORT_WEAK;
extern struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, int pokeId) BW_PORT_WEAK;
extern int BTL_SERVER_FLOW_IsPokeFloatingById(struct BtlServerFlow *flow, int pokeId) BW_PORT_WEAK;
extern int BTL_SERVER_FLOW_CalcMovePriority(struct BtlServerFlow *flow, u32 moveId,
                                            struct BtlPokeParam *pokeParam) BW_PORT_WEAK;
extern int BTL_SERVER_FLOW_GetEffectiveWeather(struct BtlServerFlow *flow) BW_PORT_WEAK;
extern int BTL_POKEPARAM_HasType(struct BtlPokeParam *pp, int type) BW_PORT_WEAK;
extern int BTL_POKEPARAM_IsFainted(struct BtlPokeParam *pp) BW_PORT_WEAK;
extern int BTL_POKEPARAM_IsHpFull(struct BtlPokeParam *pp) BW_PORT_WEAK;
extern int BTL_CALC_HasDefaultSickCont(int kind) BW_PORT_WEAK;
extern u16 BTL_CALC_DivideMaxHpMin1(struct BtlPokeParam *pp, u32 divisor) BW_PORT_WEAK;
extern int BTL_MAIN_IsPokeSamePair(int pokeA, int pokeB) BW_PORT_WEAK;
extern int BTL_FIELD_GetCountdownValue(void) BW_PORT_WEAK;
extern int BTL_FIELD_GetCountdownCount(void) BW_PORT_WEAK;
extern int BTL_FIELD_IsStaticSlotInUse(int slot) BW_PORT_WEAK;

/* ------------------------------------------------------------------ */
/* The terrain's factor                                                */
/* ------------------------------------------------------------------ */

/* Its owner: the game's field factors have owner 0, and no game factor has
 * this one (patch_ov093_hand_waza.c lists eidos's others). */
#define OWNER_TERRAIN        0x40

#define TERRAIN_TURNS        5
#define TURNS_FOREVER        0xFFFFu   /* (a mod's terrain with turns=0) */
#define TERRAIN_POWER_RATIO  0x1800     /* 1.5 for the terrain's type (Generation VII; 1.3 for VIII) */
#define GRASSY_HEAL_HP       16         /* 1/16 of the HP at each turn end */

/* the factor's work slots (BtlEventFactor.work) */
#define WORK_BLOCKED  0                 /* a status was just blocked: the notice is owed */
#define WORK_TURNS    1                 /* the turns left */
#define WORK_KIND     2                 /* BW_TERRAIN_* */
#define WORK_RATIO    3                 /* Misty: Dragon damage; the others: their type's power, in 4096ths */
#define WORK_HP       4                 /* Grassy: the heal's divisor */
#define WORK_PICTURE  5                 /* the background the view holds: its first file + 1, 0 none */

/* Each kind's lines (bank 15: start, end; bank 14, a set of three: the
 * notice and the one that names no move; 0 none) and the type it
 * strengthens (Misty: weakens). */
static const struct {
    u16 start, end, notice, notice_plain;
    u8  type;
} k_terrains[BW_TERRAIN_PSYCHIC + 1] = {
    { 0, 0, 0, 0, 0 },
    { BW_BH_LINE_MISTY_START, BW_BH_LINE_MISTY_END, BW_BH_LINE_MISTY_BLOCK, 0, POKETYPE_DRAGON },
    { BW_BH_LINE_GRASSY_START, BW_BH_LINE_GRASSY_END, 0, 0, POKETYPE_GRASS },
    { BW_BH_LINE_ELECTRIC_START, BW_BH_LINE_ELECTRIC_END, BW_BH_LINE_ELECTRIC_BLOCK, BW_BH_LINE_ELECTRIC_BLOCK_PLAIN,
      POKETYPE_ELECTRIC },
    { BW_BH_LINE_PSYCHIC_START, BW_BH_LINE_PSYCHIC_END, BW_BH_LINE_PSYCHIC_BLOCK, BW_BH_LINE_PSYCHIC_BLOCK_PLAIN,
      POKETYPE_PSYCHIC },
};

/* sdk/battle_held_bg.c and sdk/battle_view.c, in a program with the one-screen battle's view */
extern int bw_held_bg_ready(int file) BW_PORT_WEAK;
extern int bw_held_bg_set(int file, int scroll_x, int scroll_y) BW_PORT_WEAK;
extern int bw_held_bg_file(void) BW_PORT_WEAK;
extern int bw_battle_view_active(void) BW_PORT_WEAK;

int bw_bt_picture_ready(int file)
{
    return bw_held_bg_ready != NULL && bw_held_bg_ready(file);
}

void bw_bt_picture_show(int file, int scroll_x, int scroll_y)
{
    if (bw_held_bg_set != NULL) {
        (void)bw_held_bg_set(file, scroll_x, scroll_y);
    }
}

int bw_bt_picture(void)
{
    return bw_held_bg_file != NULL ? bw_held_bg_file() : -1;
}

int bw_bt_real_map(void)
{
    return bw_battle_view_active != NULL && bw_battle_view_active();
}

static struct BtlEventFactor *terrain_factor(void)
{
    return BTL_EVENT_FindFactor != NULL ? BTL_EVENT_FindFactor(BTL_EVENT_TYPE_FIELD, OWNER_TERRAIN) : NULL;
}

int bw_bt_kind(void)
{
    struct BtlEventFactor *f = terrain_factor();

    return f != NULL ? (int)BTL_EVENT_GetFactorWork(f, WORK_KIND) : BW_TERRAIN_NONE;
}

int bw_bt_turns(void)
{
    struct BtlEventFactor *f = terrain_factor();

    return f != NULL && BTL_EVENT_GetFactorWork(f, WORK_TURNS) != TURNS_FOREVER ? (int)BTL_EVENT_GetFactorWork(f, WORK_TURNS) : 0;
}

int bw_bt_grounded(void *flow, int pokeId)
{
    return BTL_SERVER_FLOW_IsPokeFloatingById != NULL
        && BTL_SERVER_FLOW_IsPokeFloatingById((struct BtlServerFlow *)flow, pokeId) == 0;
}

/* ------------------------------------------------------------------ */
/* The lines                                                           */
/* ------------------------------------------------------------------ */

/* The line to show for `line`, 0 for none: the language may have none, and
 * a line that names the terrain's move needs a move to name (`move` 0: an
 * ability or battle code started it, and no mod's move is this terrain);
 * `plain` is the one that names none. */
static u32 line_to_show(int kind, u32 line, u32 plain, u32 move)
{
    /* (a mod's own line of battle_text.txt) */
    u32 bank = kind == BTL_STRTYPE_STD ? BW_BH_LINE_BANK_STD : BW_BH_LINE_BANK_SET;

    if (bw_bh_line_ok(bank, line) && (move != 0 || !bw_bh_line_names_move(bank, line))) {
        return line;
    }
    return move == 0 && plain != 0 && bw_bh_line_ok(bank, plain) ? plain : 0;
}

/* One of the terrain's lines, with the Pokemon (0 in a bank 15 line, which
 * names none) and the move as its arguments.  With no line the record goes
 * in empty (the allocator zeroes it, and an empty message shows nothing):
 * the move still did something, so the flow does not say "But it failed!"
 * (BTL_SERVER_FLOW_DispatchUncategorizedMoveEvent counts the records). */
static void show_line(struct BtlServerFlow *flow, int pokeId, int kind, u32 line, u32 plain, u32 move)
{
    BtMessage *msg = (BtMessage *)BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_KIND_MESSAGE, pokeId);

    if (msg == NULL) {
        return;
    }
    if ((line = line_to_show(kind, line, plain, move)) != 0) {
        BTL_SERVER_FLOW_InitMsgRecord(&msg->message, kind, (int)line);
        BTL_SERVER_FLOW_AppendMsgRecordArg(&msg->message, kind == BTL_STRTYPE_STD ? 0u : (u32)pokeId);
        BTL_SERVER_FLOW_AppendMsgRecordArg(&msg->message, move);
    }
    BTL_SERVER_FLOW_CommitCmdRecord(flow, msg);
}

/* A line of a mod's terrain (battle_text.txt, or one by its number), about the Pokemon and the move; -1 none. */
static void show_own(struct BtlServerFlow *flow, int pokeId, int line, u32 move)
{
    BtMessage *msg = (BtMessage *)BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_KIND_MESSAGE, pokeId);

    if (msg == NULL) {
        return;
    }
    if (line >= 0) {
        BTL_SERVER_FLOW_InitMsgRecord(&msg->message, BTL_STRTYPE_STD, line);
        BTL_SERVER_FLOW_AppendMsgRecordArg(&msg->message, (u32)pokeId);
        BTL_SERVER_FLOW_AppendMsgRecordArg(&msg->message, move);
    }
    BTL_SERVER_FLOW_CommitCmdRecord(flow, msg);
}

/* ------------------------------------------------------------------ */
/* The background                                                      */
/* ------------------------------------------------------------------ */

#define FLOW_CMD_QUEUE(flow) (*(void **)((u8 *)(flow) + 0x00C))

/* A key of the running line's part, or of the terrain's own move line for an
 * ability with none and for battle code; `fallback` when neither has it. */
static int own_key(int key, int index, int kind)
{
    static const int k_bases[BW_TERRAIN_PSYCHIC + 1] = {
        0, BW_BH_MISTY_TERRAIN, BW_BH_GRASSY_TERRAIN, BW_BH_ELECTRIC_TERRAIN, BW_BH_PSYCHIC_TERRAIN
    };
    const BwTerrain *own = bw_tt_get(kind);
    const int move = own == NULL ? bw_bh_terrain_move(kind) : 0;
    int v = BW_BT_NO_KEY;

    if (own != NULL) {
        return key != BW_BH_KEY_BACKGROUND ? own->scroll[index == 2] : own->background >= 0 ? own->background : BW_BT_NO_KEY;
    }
    if (move != 0) {
        (void)bw_bh_move_named(move, k_bases[kind], key, index, &v);
    }
    return v;
}

static int view_key(const char *name, int key, int index, int kind, int fallback)
{
    int v = bw_bh_arg(name, index, BW_BT_NO_KEY);

    v = v == BW_BT_NO_KEY ? own_key(key, index, kind) : v;
    return v != BW_BT_NO_KEY ? v : fallback;
}

int bw_bt_background(int kind, int *scroll_x, int *scroll_y)
{
    const int known = (kind >= BW_TERRAIN_MISTY && kind <= BW_TERRAIN_PSYCHIC) || bw_tt_get(kind) != NULL;
    const int file = known ? own_key(BW_BH_KEY_BACKGROUND, 1, kind) : BW_BT_NO_KEY;
    const int x = known ? own_key(BW_BH_KEY_SCROLL, 1, kind) : BW_BT_NO_KEY;
    const int y = known ? own_key(BW_BH_KEY_SCROLL, 2, kind) : BW_BT_NO_KEY;

    *scroll_x = x != BW_BT_NO_KEY ? x : 0;
    *scroll_y = y != BW_BT_NO_KEY ? y : 0;
    return file != BW_BT_NO_KEY ? file : -1;
}

/* The battle's view holds picture `picture` (its first file + 1, 0 for none)
 * from here on, in the order of the battle's commands: a command of eidos's
 * own to every client (stubs/ov/patch_ov093_btl_client_gimmick.c), which
 * nothing of the battle reads.  `was` is the one held before. */
static void send_picture(struct BtlServerFlow *flow, u32 picture, u32 was, int scroll_x, int scroll_y)
{
    int args[4];

    if (picture == was || BTL_SERVER_CMD_WriteCommand == NULL) {
        return;
    }
    args[0] = BW_GIMMICK_BACKGROUND;
    args[1] = 0;
    args[2] = (int)picture;
    args[3] = (scroll_x & 0xFF) | (scroll_y & 0xFF) << 8;
    BTL_SERVER_CMD_WriteCommand(FLOW_CMD_QUEUE(flow), BW_GIMMICK_CMD, BW_GIMMICK_CMD_LAYOUT, args);
}

/* ------------------------------------------------------------------ */
/* The event                                                           */
/* ------------------------------------------------------------------ */

static int g_event_depth;       /* the events running inside one another */
static int g_event_stop;        /* the limit was met: quiet until the first of them is done */

/* The terrain changed from `was` to `now`: every factor that answers
 * BW_BC_TERRAIN hears it (a mod's code; the game has no such event). */
static void terrain_event(struct BtlServerFlow *flow, int now, int was)
{
    if (g_event_stop) {
        return;
    }
    if (g_event_depth >= BW_BT_EVENT_DEPTH) {
        fprintf(stderr, "eidos: battle: the terrain changed %d times inside its own event; no further event for "
                "this change (docs/battle-code.md, `terrain`)\n", BW_BT_EVENT_DEPTH);
        g_event_stop = 1;
        return;
    }
    g_event_depth++;
    BTL_EVENT_PushVarFrame(0);
    BTL_EVENT_SetVarReadOnly(BW_BVAR_TERRAIN, (__UINTPTR_TYPE__)now);
    BTL_EVENT_SetVarReadOnly(BW_BVAR_TERRAIN_OLD, (__UINTPTR_TYPE__)was);
    BTL_EVENT_DispatchEventChecked(flow, BW_BC_TERRAIN);
    BTL_EVENT_PopVarFrame(0);
    if (--g_event_depth == 0) {
        g_event_stop = 0;
    }
}

/* ------------------------------------------------------------------ */
/* What a terrain does                                                 */
/* ------------------------------------------------------------------ */

/* A mod's terrain counts for this Pokemon. */
static int counts_for(const BwTerrain *own, void *flow, int pokeId)
{
    return own->all || bw_bt_grounded(flow, pokeId);
}

/* 0x65: Misty: a grounded Pokemon gets no major status, no confusion and
 * no Yawn, from any source (its own Rest and rampage included).
 * Electric: a grounded Pokemon cannot fall asleep or get drowsy. */
static void terrain_block_sick(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    u32 *w = (u32 *)work;
    int defenderId = (int)BTL_EVENT_GetVar(BTL_EVAR_DEFENDER_ID);
    int sickId = (int)BTL_EVENT_GetVar(BTL_EVAR_SICK_ID);
    const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);
    int blocked;

    (void)factor;
    (void)ownerId;
    if (own != NULL) {
        if (sickId > 0 && sickId < 31 && (own->block >> sickId & 1u) != 0 && counts_for(own, context, defenderId)) {
            w[WORK_BLOCKED] = (u32)BTL_EVENT_OverwriteVar(BTL_EVAR_PREVENT_FLAG, 1);
        }
        return;
    }
    switch (w[WORK_KIND]) {
    case BW_TERRAIN_MISTY:
        blocked = BTL_CALC_HasDefaultSickCont(sickId) != 0 || sickId == BTL_SICK_CONFUSION || sickId == BTL_SICK_YAWN;
        break;
    case BW_TERRAIN_ELECTRIC:
        blocked = sickId == BTL_SICK_SLEEP || sickId == BTL_SICK_YAWN;
        break;
    default:
        return;
    }
    if (blocked && bw_bt_grounded(context, defenderId)) {
        w[WORK_BLOCKED] = (u32)BTL_EVENT_OverwriteVar(BTL_EVAR_PREVENT_FLAG, 1);
    }
}

/* 0x67: the notice, once, after a status was blocked (Safeguard's). */
static void terrain_notice(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    u32 *w = (u32 *)work;
    const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);

    (void)ownerId;
    if (own != NULL) {
        if (w[WORK_BLOCKED] != 0 && own->blocked >= 0) {
            show_own((struct BtlServerFlow *)context, (int)BTL_EVENT_GetVar(BTL_EVAR_DEFENDER_ID), own->blocked,
                     BTL_EVENT_GetFactorKey(factor));
        }
        w[WORK_BLOCKED] = 0;
        return;
    }
    if (w[WORK_BLOCKED] != 0 && k_terrains[w[WORK_KIND]].notice != 0) {
        show_line((struct BtlServerFlow *)context, (int)BTL_EVENT_GetVar(BTL_EVAR_DEFENDER_ID), BTL_STRTYPE_SET,
                  k_terrains[w[WORK_KIND]].notice, k_terrains[w[WORK_KIND]].notice_plain,
                  BTL_EVENT_GetFactorKey(factor));
    }
    w[WORK_BLOCKED] = 0;
}

/* 0x0E: Rest fails for a grounded Pokemon under Misty and Electric
 * Terrain (Leaf Guard's). */
static void terrain_block_rest(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    u32 *w = (u32 *)work;
    const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);

    (void)factor;
    (void)ownerId;
    if (own != NULL) {
        if ((own->block >> BTL_SICK_SLEEP & 1u) != 0 && counts_for(own, context, (int)BTL_EVENT_GetVar(BTL_EVAR_POKE_ID))) {
            BTL_EVENT_OverwriteVar(BTL_EVAR_PREVENT_FLAG, 1);
        }
        return;
    }
    if ((w[WORK_KIND] == BW_TERRAIN_MISTY || w[WORK_KIND] == BW_TERRAIN_ELECTRIC) &&
        bw_bt_grounded(context, (int)BTL_EVENT_GetVar(BTL_EVAR_POKE_ID))) {
        BTL_EVENT_OverwriteVar(BTL_EVAR_PREVENT_FLAG, 1);
    }
}

/* the moves Grassy Terrain weakens against a grounded target */
static const u16 k_grassy_weakened[] = { BTL_MOVE_EARTHQUAKE, BTL_MOVE_MAGNITUDE, BTL_MOVE_BULLDOZE };

/* 0x47 (the screens' step): Misty: a Dragon move does half damage to a
 * grounded Pokemon; Grassy: Earthquake, Magnitude and Bulldoze (and the
 * moves that work like them) do half damage to one. */
static void terrain_damage_ratio(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    u32 *w = (u32 *)work;
    const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);
    int hit, i;

    (void)factor;
    (void)ownerId;
    for (i = 0; own != NULL && i < own->n_taken; i++) {
        if (BTL_EVENT_GetVar(BTL_EVAR_MOVE_TYPE) == own->taken[i].type
            && counts_for(own, context, (int)BTL_EVENT_GetVar(BTL_EVAR_DEFENDER_ID))) {
            BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, own->taken[i].ratio);
        }
    }
    switch (w[WORK_KIND]) {
    case BW_TERRAIN_MISTY:
        hit = BTL_EVENT_GetVar(BTL_EVAR_MOVE_TYPE) == k_terrains[BW_TERRAIN_MISTY].type;
        break;
    case BW_TERRAIN_GRASSY:
        hit = bw_bh_move_in((int)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID), k_grassy_weakened,
                            (int)(sizeof k_grassy_weakened / sizeof k_grassy_weakened[0]));
        break;
    default:
        return;
    }
    if (hit && bw_bt_grounded(context, (int)BTL_EVENT_GetVar(BTL_EVAR_DEFENDER_ID))) {
        BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, w[WORK_KIND] == BW_TERRAIN_MISTY ? (s32)w[WORK_RATIO] : BTL_RATIO_HALF);
    }
}

/* 0x38 (Charge's power step): Grassy, Electric and Psychic Terrain give
 * a grounded Pokemon's moves of their type more power (`ratio`). */
static void terrain_power(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    u32 *w = (u32 *)work;
    const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);
    int i;

    (void)factor;
    (void)ownerId;
    for (i = 0; own != NULL && i < own->n_power; i++) {
        if (BTL_EVENT_GetVar(BTL_EVAR_MOVE_TYPE) == own->power[i].type
            && counts_for(own, context, (int)BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID))) {
            BTL_EVENT_MultiplyVar(BTL_EVAR_POWER_RATIO, own->power[i].ratio);
        }
    }
    if (own != NULL) {
        return;
    }
    if (w[WORK_KIND] != BW_TERRAIN_MISTY && BTL_EVENT_GetVar(BTL_EVAR_MOVE_TYPE) == k_terrains[w[WORK_KIND]].type &&
        bw_bt_grounded(context, (int)BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID))) {
        BTL_EVENT_MultiplyVar(BTL_EVAR_POWER_RATIO, (s32)w[WORK_RATIO]);
    }
}

/* 0x2C, the no-effect check (Quick Guard's): Psychic Terrain keeps a
 * grounded Pokemon safe from another side's moves of raised priority, the
 * move record's or an ability's (Prankster). */
static void terrain_block_priority(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)context;
    u32 *w = (u32 *)work;
    int defenderId = (int)BTL_EVENT_GetVar(BTL_EVAR_DEFENDER_ID);
    int attackerId = (int)BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID);
    u16 move = (u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID);
    u32 line, named;
    BtStrParam *message;
    const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);

    (void)ownerId;
    if ((own != NULL ? (own->block & BW_TT_PRIORITY) == 0 : w[WORK_KIND] != BW_TERRAIN_PSYCHIC) || BTL_MAIN_IsPokeSamePair(attackerId, defenderId) != 0 ||
        BTL_SERVER_FLOW_CalcMovePriority(flow, move, BTL_SERVER_FLOW_GetPokeParam(flow, attackerId))
            <= BTL_PRIORITY_ZERO ||
        !(own != NULL ? counts_for(own, context, defenderId) : bw_bt_grounded(context, defenderId))) {
        return;
    }
    named = BTL_EVENT_GetFactorKey(factor);
    if (own != NULL) {
        if (BTL_EVENT_OverwriteVar(BTL_EVAR_NO_EFFECT_FLAG, 1) != 0 && own->blocked >= 0) {
            message = (BtStrParam *)BTL_EVENT_GetVar(BTL_EVAR_MESSAGE);
            BTL_SERVER_FLOW_InitMsgRecord(message, BTL_STRTYPE_STD, own->blocked);
            BTL_SERVER_FLOW_AppendMsgRecordArg(message, (u32)defenderId);
            BTL_SERVER_FLOW_AppendMsgRecordArg(message, move);
        }
        return;
    }
    if (BTL_EVENT_OverwriteVar(BTL_EVAR_NO_EFFECT_FLAG, 1) != 0 &&
        (line = line_to_show(BTL_STRTYPE_SET, k_terrains[BW_TERRAIN_PSYCHIC].notice,
                             k_terrains[BW_TERRAIN_PSYCHIC].notice_plain, named)) != 0) {
        message = (BtStrParam *)BTL_EVENT_GetVar(BTL_EVAR_MESSAGE);
        BTL_SERVER_FLOW_InitMsgRecord(message, BTL_STRTYPE_SET, (int)line);
        BTL_SERVER_FLOW_AppendMsgRecordArg(message, (u32)defenderId);
        BTL_SERVER_FLOW_AppendMsgRecordArg(message, named);
    }
}

/* The terrain goes with its line and the event. */
static void terrain_leave(struct BtlServerFlow *flow, struct BtlEventFactor *factor, int kind)
{
    send_picture(flow, 0, BTL_EVENT_GetFactorWork(factor, WORK_PICTURE), 0, 0);
    if (bw_tt_get(kind) != NULL) {
        show_own(flow, 0, bw_tt_get(kind)->end, 0);
    } else {
        show_line(flow, 0, BTL_STRTYPE_STD, k_terrains[kind].end, 0, BTL_EVENT_GetFactorKey(factor));
    }
    bw_bc_state_end(BW_BC_TERRAIN_UP);
    BTL_EVENT_RemoveFactor(factor);
    terrain_event(flow, BW_TERRAIN_NONE, kind);
}

/* A mod's terrain hurts a Pokemon at the turn's end. */
static void hurt_by(const BwTerrain *own, struct BtlServerFlow *flow, int pokeId, struct BtlPokeParam *pp)
{
    BtDamage *d;
    int i;

    for (i = 0; i < own->n_spare; i++) {
        if (BTL_POKEPARAM_HasType != NULL && BTL_POKEPARAM_HasType(pp, own->spare[i])) {
            return;
        }
    }
    if (BTL_POKEPARAM_IsFainted(pp)
        || (d = (BtDamage *)BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_KIND_DAMAGE, pokeId)) == NULL) {
        return;
    }
    d->pokeId = (u8)pokeId;
    d->amount = BTL_CALC_DivideMaxHpMin1(pp, own->hurt);
    if (own->hurts >= 0) {
        BTL_SERVER_FLOW_InitMsgRecord(&d->message, BTL_STRTYPE_STD, own->hurts);
        BTL_SERVER_FLOW_AppendMsgRecordArg(&d->message, (u32)pokeId);
    }
    BTL_SERVER_FLOW_CommitCmdRecord(flow, d);
}

/* 0x77, the turn check: Grassy heals each grounded Pokemon (`hp`: 1/16,
 * the line of a healed Pokemon); the field's pass counts one turn gone,
 * and after the last the end line (the game's field effects end in the
 * turn check's step before). */
static void terrain_turn_end(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)context;
    u32 *w = (u32 *)work;
    int pokeId = (int)BTL_EVENT_GetVar(BTL_EVAR_POKE_ID);

    (void)ownerId;
    if (pokeId != BTL_TURN_CHECK_FIELD) {
        struct BtlPokeParam *pp;
        BtRecoverHp *heal;
        const BwTerrain *own = bw_tt_get((int)w[WORK_KIND]);

        if (own != NULL ? !counts_for(own, flow, pokeId) : w[WORK_KIND] != BW_TERRAIN_GRASSY || !bw_bt_grounded(flow, pokeId)) {
            return;
        }
        pp = BTL_SERVER_FLOW_GetPokeParam(flow, pokeId);
        if (own != NULL && own->hurt != 0) {
            hurt_by(own, flow, pokeId, pp);
        }
        if (own != NULL && own->heal == 0) {
            return;
        }
        if (BTL_POKEPARAM_IsFainted(pp) || BTL_POKEPARAM_IsHpFull(pp)) {
            return;
        }
        if ((heal = (BtRecoverHp *)BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_KIND_RECOVER_HP, pokeId)) != NULL) {
            heal->pokeId = (u8)pokeId;
            heal->amount = BTL_CALC_DivideMaxHpMin1(pp, w[WORK_HP]);
            BTL_SERVER_FLOW_InitMsgRecord(&heal->message, BTL_STRTYPE_SET, BTL_STR_HP_RESTORED);
            BTL_SERVER_FLOW_AppendMsgRecordArg(&heal->message, (u32)pokeId);
            BTL_SERVER_FLOW_CommitCmdRecord(flow, heal);
        }
        return;
    }
    if (w[WORK_TURNS] == TURNS_FOREVER) {
        return;
    }
    if (w[WORK_TURNS] > 0) {
        w[WORK_TURNS]--;
    }
    if (w[WORK_TURNS] == 0) {
        terrain_leave(flow, factor, (int)w[WORK_KIND]);
    }
}

static const BtRow k_terrain_rows[] = {
    { 0x65, terrain_block_sick },
    { 0x67, terrain_notice },
    { 0x0E, terrain_block_rest },
    { 0x47, terrain_damage_ratio },
    { 0x38, terrain_power },
    { 0x2C, terrain_block_priority },
    { 0x77, terrain_turn_end },
};

/* ------------------------------------------------------------------ */
/* A start and an end                                                  */
/* ------------------------------------------------------------------ */

int bw_bt_start(void *context, int pokeId, int kind, u32 turns, u32 ratio, u32 hp, u32 move, int popup)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)context;
    struct BtlEventFactor *f;
    const BwTerrain *own = bw_tt_get(kind);
    u32 picture, held = 0;
    int was;

    if (kind < BW_TERRAIN_MISTY || (kind > BW_TERRAIN_PSYCHIC && own == NULL) || BTL_EVENT_AddFactor == NULL) {
        return 0;
    }
    was = bw_bt_kind();
    if (was == kind) {
        return 0;
    }
    if (turns == 0 && pokeId >= 0) {
        turns = bw_bm_terrain_turns((u32)pokeId);      /* (Terrain Extender) */
    }
    picture = (u32)(view_key("background", BW_BH_KEY_BACKGROUND, 1, kind, -1) + 1);
    if ((f = terrain_factor()) != NULL) {
        held = BTL_EVENT_GetFactorWork(f, WORK_PICTURE);
        bw_bc_state_end(BW_BC_TERRAIN_UP);
        BTL_EVENT_RemoveFactor(f);      /* (the later games' terrains replace each other) */
    }
    if (move == 0 && own == NULL) {
        move = (u32)bw_bh_terrain_move(kind);
    }
    f = BTL_EVENT_AddFactor(BTL_EVENT_TYPE_FIELD, move, FIELD_PRIORITY, 0, OWNER_TERRAIN, k_terrain_rows,
                            (u16)(sizeof k_terrain_rows / sizeof k_terrain_rows[0]));
    if (f == NULL) {                    /* (the game's event list is full) */
        send_picture(flow, 0, held, 0, 0);
        if (was != BW_TERRAIN_NONE) {
            terrain_event(flow, BW_TERRAIN_NONE, was);
        }
        return 0;
    }
    BTL_EVENT_SetFactorWork(f, WORK_TURNS, turns != 0 ? turns : own == NULL ? TERRAIN_TURNS : own->turns != 0 ? own->turns : TURNS_FOREVER);
    BTL_EVENT_SetFactorWork(f, WORK_KIND, (u32)kind);
    BTL_EVENT_SetFactorWork(f, WORK_RATIO, ratio != 0 ? ratio
                            : kind == BW_TERRAIN_MISTY ? BTL_RATIO_HALF : TERRAIN_POWER_RATIO);
    BTL_EVENT_SetFactorWork(f, WORK_HP, hp != 0 ? hp : GRASSY_HEAL_HP);
    BTL_EVENT_SetFactorWork(f, WORK_PICTURE, picture);
    send_picture(flow, picture, held, view_key("scroll", BW_BH_KEY_SCROLL, 1, kind, 0),
                 view_key("scroll", BW_BH_KEY_SCROLL, 2, kind, 0));
    if (popup) {
        BTL_SERVER_FLOW_PushCmdRecord(flow, HANDEX_KIND_ABILITY_WINDOW_IN, pokeId);
    }
    if (own != NULL) {
        show_own(flow, pokeId, own->start, move);
    } else {
        show_line(flow, pokeId, BTL_STRTYPE_STD, k_terrains[kind].start, 0, move);
    }
    if (popup) {
        BTL_SERVER_FLOW_PushCmdRecord(flow, HANDEX_KIND_ABILITY_WINDOW_OUT, pokeId);
    }
    if (own != NULL && own->n_code != 0) {
        (void)bw_bc_state_add(flow, BW_BC_TERRAIN_UP, 0, (u32)kind, own->root, own->code, own->n_code);
    }
    terrain_event(flow, kind, was);
    return 1;
}

int bw_bt_end(void *flow)
{
    struct BtlEventFactor *f = terrain_factor();

    if (f == NULL) {
        return 0;
    }
    terrain_leave((struct BtlServerFlow *)flow, f, (int)BTL_EVENT_GetFactorWork(f, WORK_KIND));
    return 1;
}

/* ------------------------------------------------------------------ */
/* The states of the field                                             */
/* ------------------------------------------------------------------ */

int bw_bt_weather(void *flow)
{
    return BTL_SERVER_FLOW_GetEffectiveWeather != NULL
        ? BTL_SERVER_FLOW_GetEffectiveWeather((struct BtlServerFlow *)flow) : 0;
}

int bw_bt_weather_turns(void *flow)
{
    int left = bw_bt_weather(flow) != 0 && BTL_FIELD_GetCountdownCount != NULL ? BTL_FIELD_GetCountdownCount() : 0;

    return left == WEATHER_FOREVER ? 0 : left;
}

/* The weather for a `while`.  The game finds out whether the weather counts
 * by an event of its own; a handler of that event, and one tested while the
 * answer is worked out, takes the weather that is up, or the question would
 * ask itself. */
static int weather_for_while(void *flow, int event)
{
    static int asking;
    int weather;

    if (event == BTL_EVENT_WEATHER_CHECK || asking) {
        return BTL_FIELD_GetCountdownValue != NULL ? BTL_FIELD_GetCountdownValue() : 0;
    }
    asking = 1;
    weather = bw_bt_weather(flow);
    asking = 0;
    return weather;
}

int bw_bt_holds(void *flow, int cond, int event)
{
    if (cond >= BW_BH_WHILE_WEATHER_OF) {
        const u32 id = (u32)(cond - BW_BH_WHILE_WEATHER_OF);

        return BTL_FIELD_GetCountdownValue != NULL && bw_bw_now((u32)BTL_FIELD_GetCountdownValue()) == id
               && (bw_bw_base(id) == 0u || weather_for_while(flow, event) != 0);
    }
    if (cond >= BW_BH_WHILE_TERRAIN_OF) {
        return bw_bt_kind() == cond - BW_BH_WHILE_TERRAIN_OF;
    }
    switch (cond) {
    case BW_BH_WHILE_MISTY:      return bw_bt_kind() == BW_TERRAIN_MISTY;
    case BW_BH_WHILE_GRASSY:     return bw_bt_kind() == BW_TERRAIN_GRASSY;
    case BW_BH_WHILE_ELECTRIC:   return bw_bt_kind() == BW_TERRAIN_ELECTRIC;
    case BW_BH_WHILE_PSYCHIC:    return bw_bt_kind() == BW_TERRAIN_PSYCHIC;
    case BW_BH_WHILE_TERRAIN:    return bw_bt_kind() != BW_TERRAIN_NONE;
    case BW_BH_WHILE_NO_TERRAIN: return bw_bt_kind() == BW_TERRAIN_NONE;
    case BW_BH_WHILE_SUN:        return weather_for_while(flow, event) == 1;
    case BW_BH_WHILE_RAIN:       return weather_for_while(flow, event) == 2;
    case BW_BH_WHILE_HAIL:       return weather_for_while(flow, event) == 3;
    case BW_BH_WHILE_SAND:       return weather_for_while(flow, event) == 4;
    case BW_BH_WHILE_NO_WEATHER: return weather_for_while(flow, event) == 0;
    case BW_BH_WHILE_TRICK_ROOM:
        return BTL_FIELD_IsStaticSlotInUse != NULL && BTL_FIELD_IsStaticSlotInUse(FLDEFF_TRICK_ROOM) != 0;
    case BW_BH_WHILE_GRAVITY:
        return BTL_FIELD_IsStaticSlotInUse != NULL && BTL_FIELD_IsStaticSlotInUse(FLDEFF_GRAVITY) != 0;
    }
    return 1;
}
