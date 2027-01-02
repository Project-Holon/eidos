/*
 * sdk/battle_more.c -- more that a mod's battle code can ask and do
 * (battle_more.h).
 *
 * The actions are the game's own battle commands (BTL_SERVER_FLOW_ExecCmd...),
 * queued as sdk/battle_code.c queues its ones, so they keep the game's checks,
 * texts and animations.
 *
 * The overlay functions this file calls by name, for the overlay link
 * (tools/ovlink.py):
 *
 * symbols:
 *   BTL_EVENT_SetFactorSkipCheck  0x021D7320  thumb  ov093
 *   BTL_FIELD_GetCountdownValue  0x021EF884  thumb  ov093
 *   BTL_ID_IsAbilityIgnoredByMoldBreaker  0x0689C9B0  thumb  ov095
 *   BTL_POKEPARAM_GetConsumedItem  0x021D6740  thumb  ov093
 *   BTL_SERVER_FLOW_TrySetDoubleMoney  0x021C8408  thumb  ov093
 *   BTL_CALC_MakeSickContTurns           0x021D7D78  thumb  ov093
 *   BTL_CALC_Random                      0x021D78AC  thumb  ov093
 *   BTL_EVENT_FindFactor                 0x021D732C  thumb  ov093
 *   BTL_EVENT_FindNextFactor             0x021D7360  thumb  ov093
 *   BTL_EVENT_GetFactorKey               0x021D70A8  thumb  ov093
 *   BTL_EVENT_OverwriteVar               0x021D76BC  thumb  ov093
 *   BTL_EVENT_TryGetVar                  0x021D778C  thumb  ov093
 *   BTL_FIELD_IsStaticSlotInUse          0x021EF948  thumb  ov093
 *   BTL_POKEPARAM_GetValue               0x021D59B4  thumb  ov093
 *   BTL_POKEPARAM_GetMajorStatusIndex    0x021D62A8  thumb  ov093
 *   BTL_POKEPARAM_TestTurnFlag           0x021D5BB0  thumb  ov093
 *   BTL_ACTION_GetFightMove              0x021D8340  thumb  ov093
 *   BTL_SERVER_FLOW_GetActionWordByPokeId  0x021C804C  thumb  ov093
 *   BTL_POKEPARAM_ClearSubstitute        0x021D6D70  thumb  ov093
 *   BTL_POKEPARAM_GetMoveId              0x021D54C0  thumb  ov093
 *   BTL_POKEPARAM_HasSubstitute          0x021D6D7C  thumb  ov093
 *   BTL_POKEPARAM_SetSubstituteHp        0x021D6D5C  thumb  ov093
 *   BTL_SERVER_CMD_Push                  0x021CD4B0  thumb  ov093
 *   BTL_SERVER_CMD_WriteCommand          0x021CCC0C  thumb  ov093
 *   BTL_SERVER_FLOW_AllocCmdRecord       0x021C88A4  thumb  ov093
 *   BTL_SERVER_FLOW_AppendMsgRecordArg   0x021C8860  thumb  ov093
 *   BTL_SERVER_FLOW_CalcMovePriority     0x021BC8EC  thumb  ov093
 *   BTL_SERVER_FLOW_CommitCmdRecord      0x021C88C8  thumb  ov093
 *   BTL_SERVER_FLOW_GetFrontPosOfPoke    0x021C7D00  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeParam         0x021C7CF4  thumb  ov093
 *   BTL_SERVER_FLOW_InitMsgRecord        0x021C8838  thumb  ov093
 *   BTL_SERVER_FLOW_PushCmdRecord        0x021C88B4  thumb  ov093
 *   BTL_SERVER_FLOW_ResortActionOrder    0x021BC0E8  thumb  ov093
 */
#include <string.h>

#include "battle_code.h"
#include "battle_gimmick.h"
#include "battle_handlers.h"
#include "battle_more.h"
#include "game_numbers.h"
#include "mod_api.h"
#include "mod_rule.h"
#include "mod_state.h"
#include "mon_deeds.h"
#include "battle_weather.h"
#include "move_kinds.h"

#if defined(__GNUC__) || defined(__clang__)
#define BW_PORT_WEAK __attribute__((weak))
#else
#define BW_PORT_WEAK
#endif

struct BtlServerFlow;
struct BtlPokeParam;

/* hand_common_types.h: a message the flow shows, none when it is all zero */
typedef struct {
    u16 strId;
    u8  strType;
    u8  argCount;
    u32 args[GAME_MESSAGE_ARGS];
} Text;

/* btl_pokeparam_types.h: the whole union (sdk/battle_code.c says why) */
union SickCont {
    u32 raw;
    struct { u32 kind : 3; u32 paramLow : 6; u32 paramHigh : 6; u32 flags : 17; } byPart;
    struct { u32 kind : 3; u32 index : 6; u32 value : 16; u32 flagsWide : 7; } byValue;
    struct { u32 kind : 3; u32 skip : 12; u32 value : 16; u32 extra : 1; } wideParam;
    struct { u32 kind : 3; u32 skip : 22; u32 flag : 1; u32 extra : 6; } flagMid;
    struct { u32 kind : 3; u32 skip : 28; u32 flag : 1; } flagHigh;
    struct { u32 kind : 3; u32 index : 6; u32 extra : 23; } indexOnly;
};

/* btl_server_flow.c: the commands' records */
typedef struct { u32 header; u8 poke, form, pad[2]; Text text; } FormCmd;
typedef struct { u32 header; u16 ability; u8 poke, always; u8 pad[4]; Text text; } AbilityCmd;
typedef struct { u32 header; u8 count, poke[1]; } ResetStagesCmd;
typedef struct { u32 header; u8 poke, stage[7]; } SetStagesCmd;
typedef struct { u32 header; u8 amount, poke, slot, flags; Text text; } PpCmd;
typedef struct { u32 header; u16 value[5]; u8 poke, which; Text text; } SetStatsCmd;
typedef struct { u32 header; s32 flag; u8 poke; } ContFlagCmd;
typedef struct { u32 header; u8 poke, pad; u16 item; } ItemEffectCmd;
typedef struct { u32 header; u8 poke, pad[3]; Text text[3]; } SwapItemsCmd;
typedef struct { u32 header; u8 poke, pad; u16 hp; Text text; } ReviveCmd;
typedef struct { u32 header; u8 poke, pad[3]; Text text; } PokeTextCmd;
typedef struct { u32 header; Text text, leaving; u8 poke, early; } SwitchOutCmd;
typedef struct { u32 header; u32 effect; union SickCont cont; u8 side, pad[3]; Text text; } SideAddCmd;
typedef struct { u32 header; u8 mask[3], side; } SideEndCmd;
typedef struct { u32 header; u32 effect; union SickCont cont; u8 showText, pad[3]; Text text; } RoomAddCmd;
typedef struct { u32 header; s32 effect; } RoomEndCmd;
typedef struct { u32 header; u16 amount; u8 poke, flags; u16 effStr; u8 effA, effB; Text text; } DamageCmd;
typedef struct { u32 header; u8 attacker, target; u16 move; } UseMoveCmd;

enum { CMD_ACTIVATE_ITEM = 0, CMD_DAMAGE = 7, CMD_RESTORE_PP = 9, CMD_TAKE_PP = 10, CMD_SET_STAGES = 15, CMD_RESET_STAGES = 16, CMD_SET_STATS = 17, CMD_CONT_SET = 23, CMD_CONT_CLEAR = 24,
       CMD_SIDE_ADD = 25, CMD_SIDE_END = 26, CMD_ROOM_ADD = 27, CMD_ROOM_END = 28, CMD_ABILITY = 31, CMD_ITEM_EFFECT = 34,
       CMD_SWAP_ITEMS = 36, CMD_USE_MOVE = 39, CMD_SWITCH_OUT = 41, CMD_REVIVE = 44, CMD_ACT_NEXT = 47, CMD_ACT_LAST = 49,
       CMD_FORM = 57 };

#define STRTYPE_STD  1
#define FACTOR_ABILITY 4
#define TURN_ACTED   1u
#define VALUE_HP     0xD                /* BTL_POKEPARAM_GetValue */
#define VALUE_MAX_HP 0xE
#define SIDE_EFFECTS 14
#define ROOM_TRICK   1
#define ROOM_GRAVITY 2
#define ROOM_WONDER  6
#define ROOM_MAGIC   7
#define NOT_OUT      6                  /* BTL_SERVER_FLOW_GetFrontPosOfPoke: not on the field */
#define PRIORITY_0   7                  /* CalcMovePriority's zero */
#define EVENT_MOVE_PRIORITY 0x11
#define EVENT_CALC_SPEED    0x13
#define EVENT_BEFORE_MOVE   0x22
#define EVENT_NO_EFFECT     0x2B        /* whether a target is reached at all: each of them, before the hit */
#define EVENT_SICK_DAMAGE   0x6B
#define EVENT_WEATHER_DAMAGE 0x7F
#define VAR_FAIL_REASON 0x22
#define VAR_NO_EFFECT   0x40
#define FAIL_REASON     0x1A            /* "But it failed!" */
#define FAIL_REASON_QUIET 0x7E          /* (none of the game's: nothing is said) */
#define CONT_FLAG_DIVING 4              /* nothing but what reaches a diving Pokemon hits it */
#define FLAG_CONTACT 0u                 /* WAZA_TOOL_GetFlag */
#define FLAG_PUNCH   7u
#define FLAG_SOUND   8u
#define FLAG_HEAL    12u

extern union SickCont BTL_CALC_MakeSickContTurns(u32 turns) BW_PORT_WEAK;
extern u32 BTL_CALC_Random(u32 range) BW_PORT_WEAK;
extern struct BtlEventFactor *BTL_EVENT_FindFactor(int factorType, int ownerId) BW_PORT_WEAK;
extern struct BtlEventFactor *BTL_EVENT_FindNextFactor(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern u16 BTL_EVENT_GetFactorKey(struct BtlEventFactor *factor) BW_PORT_WEAK;
extern int BTL_EVENT_OverwriteVar(int key, __UINTPTR_TYPE__ value) BW_PORT_WEAK;
extern int BTL_EVENT_TryGetVar(int key, int *out) BW_PORT_WEAK;
extern int BTL_FIELD_IsStaticSlotInUse(int slot) BW_PORT_WEAK;
extern int BTL_FIELD_GetCountdownValue(void) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_TrySetDoubleMoney(struct BtlServerFlow *flow, int pokeId) BW_PORT_WEAK;
extern u16 BTL_POKEPARAM_GetConsumedItem(struct BtlPokeParam *poke) BW_PORT_WEAK;
typedef int (*IgnoreCheck)(struct BtlEventFactor *by, void *flow, int type, int event, u16 key, u8 owner);
extern void BTL_EVENT_SetFactorSkipCheck(struct BtlEventFactor *factor, IgnoreCheck check) BW_PORT_WEAK;
extern int BTL_ID_IsAbilityIgnoredByMoldBreaker(unsigned abilityId) BW_PORT_WEAK;
extern int BTL_POKEPARAM_GetValue(struct BtlPokeParam *poke, int value) BW_PORT_WEAK;
extern int BTL_POKEPARAM_GetMajorStatusIndex(struct BtlPokeParam *poke) BW_PORT_WEAK;
extern int BTL_POKEPARAM_TestTurnFlag(struct BtlPokeParam *poke, u32 flag) BW_PORT_WEAK;
extern void *BTL_SERVER_FLOW_AllocCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_AppendMsgRecordArg(void *message, u32 arg) BW_PORT_WEAK;
extern int BTL_SERVER_FLOW_CalcMovePriority(struct BtlServerFlow *flow, u32 moveId, struct BtlPokeParam *poke) BW_PORT_WEAK;
extern int BTL_SERVER_FLOW_GetFrontPosOfPoke(struct BtlServerFlow *flow, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_CommitCmdRecord(struct BtlServerFlow *flow, void *record) BW_PORT_WEAK;
extern struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_InitMsgRecord(void *record, int kind, int stringId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_PushCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId) BW_PORT_WEAK;
extern void BTL_SERVER_FLOW_ResortActionOrder(struct BtlServerFlow *flow, void *entries, u32 count) BW_PORT_WEAK;
extern int BTL_SERVER_FLOW_GetActionWordByPokeId(struct BtlServerFlow *flow, u8 pokeId, u32 *action) BW_PORT_WEAK;
extern u32 BTL_ACTION_GetFightMove(const void *action) BW_PORT_WEAK;
extern void BTL_POKEPARAM_SetSubstituteHp(struct BtlPokeParam *poke, u16 hp) BW_PORT_WEAK;
extern void BTL_POKEPARAM_ClearSubstitute(struct BtlPokeParam *poke) BW_PORT_WEAK;
extern u32 BTL_POKEPARAM_HasSubstitute(struct BtlPokeParam *poke) BW_PORT_WEAK;
extern u16 BTL_POKEPARAM_GetMoveId(struct BtlPokeParam *poke, int slot) BW_PORT_WEAK;
extern void ov093_BTL_SERVER_CMD_Push(void *queue, u32 id, ...) BW_PORT_WEAK;
extern void BTL_SERVER_CMD_WriteCommand(void *queue, u32 id, int layout, int *args) BW_PORT_WEAK;
#define FLOW_CMD_QUEUE(flow) (*(void **)((u8 *)(flow) + 0x00C))
extern u32 WAZA_TOOL_GetFlag(u32 move, u32 flag) BW_PORT_WEAK;

/* sdk/mod_event_battle.c */
extern void bw_mod_battle_payload(void *flow, void *poke, u32 battle_id, u32 point, u32 kind, u32 id, BwBattleCode *out);

/* ------------------------------------------------------------------ */
/* What is remembered                                                  */
/* ------------------------------------------------------------------ */

static struct { s32 move, target, missed; } g_last[24];         /* its last move, whom that reached, the turn (+ 1) it missed */
static struct { s32 move, turn; } g_picked[24];                 /* the move picked for this turn (seen at EVENT_MOVE_PRIORITY before CalcPokeSpeed) */
static u32 g_crit_ratio = 8192u;                                /* Gen 5 default: 2.0x (6144 = 1.5x) */
static u32 g_para_percent = 25u;                                /* Gen 5 default: 25% speed (50 = 50%) */
static u32 g_status_phys[6] = { 4096u, 4096u, 4096u, 4096u, 2048u, 4096u }; /* [4]=Burn 50% */
static u32 g_status_spec[6] = { 4096u, 4096u, 4096u, 4096u, 4096u, 4096u }; /* e.g. [3]=2048 for Frostbite */
static u32 g_status_chip[6] = { 0u, 0u, 0u, 0u, 8u, 8u };       /* [4]=Burn 1/8, [5]=Poison 1/8 */
static s32 g_custom_chip_turn = -1;

u32 bw_bm_crit_ratio(void) { return g_crit_ratio; }

u32 bw_bm_status_damage_ratio(int status, int category)
{
    if (status < 1 || status > 5) {
        return 4096u;
    }
    if (category == 1) {
        return g_status_phys[status];
    }
    if (category == 2) {
        return g_status_spec[status];
    }
    return 4096u;
}

void bw_bm_formula_reset(void)
{
    u32 i;

    g_crit_ratio = 8192u;
    g_para_percent = 25u;
    for (i = 0; i < 6u; i++) {
        g_status_phys[i] = i == 4u ? 2048u : 4096u;
        g_status_spec[i] = 4096u;
        g_status_chip[i] = (i == 4u || i == 5u) ? 8u : 0u;
    }
    g_custom_chip_turn = -1;
}

int bw_bm_formula_get(const char *name, s32 sub, s32 *out, int *rc)
{
    if (strcmp(name, "battle_crit_ratio") == 0)   { *out = (s32)g_crit_ratio;   *rc = 0; return 1; }
    if (strcmp(name, "battle_para_percent") == 0) { *out = (s32)g_para_percent; *rc = 0; return 1; }
    if (strcmp(name, "battle_status_phys_ratio") == 0) {
        *rc = sub >= 1 && sub <= 5 ? (*out = (s32)g_status_phys[sub], 0) : -1;
        return 1;
    }
    if (strcmp(name, "battle_status_spec_ratio") == 0) {
        *rc = sub >= 1 && sub <= 5 ? (*out = (s32)g_status_spec[sub], 0) : -1;
        return 1;
    }
    if (strcmp(name, "battle_status_chip_divisor") == 0) {
        *rc = sub >= 1 && sub <= 5 ? (*out = (s32)g_status_chip[sub], 0) : -1;
        return 1;
    }
    return 0;
}

int bw_bm_formula_set(const char *name, s32 sub, s32 value, int *rc)
{
    if (strcmp(name, "battle_crit_ratio") == 0) {
        *rc = value >= 1 && value <= 65535 ? (g_crit_ratio = (u32)value, 0) : -1;
        return 1;
    }
    if (strcmp(name, "battle_para_percent") == 0) {
        *rc = value >= 1 && value <= 100 ? (g_para_percent = (u32)value, 0) : -1;
        return 1;
    }
    if (strcmp(name, "battle_status_phys_ratio") == 0) {
        *rc = sub >= 1 && sub <= 5 && value >= 1 && value <= 65535 ? (g_status_phys[sub] = (u32)value, 0) : -1;
        return 1;
    }
    if (strcmp(name, "battle_status_spec_ratio") == 0) {
        *rc = sub >= 1 && sub <= 5 && value >= 1 && value <= 65535 ? (g_status_spec[sub] = (u32)value, 0) : -1;
        return 1;
    }
    if (strcmp(name, "battle_status_chip_divisor") == 0) {
        *rc = sub >= 1 && sub <= 5 && value >= 0 && value <= 64 ? (g_status_chip[sub] = (u32)value, 0) : -1;
        return 1;
    }
    return 0;
}
static struct { s16 weather; u8 reach, set; } g_weather_for[24];
static u8 g_terrain_turns[24];
static struct { u16 move, cls; } g_class;
static u32 g_failed_ball;       /* the first Ball that did not hold a Pokemon, over 0xFFFF: it was taken */
static struct { s32 rose, fell, hp; } g_seen[24];       /* the turns (+ 1) its stats last rose and fell, its HP before a hit */

static int var(int key, int *out)
{
    return BTL_EVENT_TryGetVar != NULL && BTL_EVENT_TryGetVar(key, out);
}

static struct BtlPokeParam *poke_of(s32 id)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)bw_bc_flow(NULL);

    return flow != NULL && id >= 0 && id < 24 && BTL_SERVER_FLOW_GetPokeParam != NULL
               ? BTL_SERVER_FLOW_GetPokeParam(flow, (int)id) : NULL;
}

/* (forbid and move_flag, below) */
#define FORBID_ROWS 4
static struct { struct { u8 kind; u16 move; u32 until; } row[FORBID_ROWS]; s32 line; } g_forbid[24];
#define MOVE_FLAGS 16
static struct { u16 move; u16 set, value, any_status; } g_flags;

void bw_bm_watch(void *flow, int event)
{
    int id, n;

    bw_deeds_battle_event(flow, event);
    if (BTL_FIELD_GetCountdownValue != NULL) {
        const u32 game = (u32)BTL_FIELD_GetCountdownValue();

        if (bw_bw_now(game) < BW_WEATHER_FIRST) {
            bw_bc_state_end(BW_BC_WEATHER);     /* (its turns are over) */
        } else if (event == EVENT_WEATHER_DAMAGE && !bw_bw_hurts(game)) {
            (void)BTL_EVENT_OverwriteVar(BW_BVAR_DAMAGE, 0);
        }
    }
    if (event == BW_BC_ENTRY) {
        if (bw_mod_battle_turn() == 0) {
            g_failed_ball = 0;          /* (a new battle) */
            g_custom_chip_turn = -1;
        }
        if (var(BW_BVAR_POKE, &id) && id >= 0 && id < 24) {
            memset(&g_seen[id], 0, sizeof g_seen[id]);
            memset(&g_forbid[id], 0, sizeof g_forbid[id]);
            memset(&g_last[id], 0, sizeof g_last[id]);
            memset(&g_picked[id], 0, sizeof g_picked[id]);
            g_weather_for[id].set = 0;
            g_terrain_turns[id] = 0;
        }
    } else if (event == EVENT_MOVE_PRIORITY) {
        if (var(BW_BVAR_POKE, &id) && var(BW_BVAR_MOVE, &n) && id >= 0 && id < 24) {
            g_picked[id].move = n;
            g_picked[id].turn = bw_mod_battle_turn() + 1;
        }
    } else if (event == EVENT_CALC_SPEED && g_para_percent != 25u) {
        int para_on = 0, ratio = 0;

        if (var(2, &id) && id >= 0 && id < 24 && var(0x51, &para_on) && para_on != 0
            && var(0x35, &ratio) && BTL_SERVER_FLOW_GetPokeParam != NULL
            && BTL_POKEPARAM_GetMajorStatusIndex != NULL && BTL_EVENT_OverwriteVar != NULL) {
            struct BtlPokeParam *p = BTL_SERVER_FLOW_GetPokeParam((struct BtlServerFlow *)flow, id);

            if (p != NULL && BTL_POKEPARAM_GetMajorStatusIndex(p) == 1) {
                u32 scaled = (u32)(((unsigned long long)(u32)ratio * g_para_percent + 50u) / 100u);

                if (scaled < 410u) {
                    scaled = 410u;
                }
                (void)BTL_EVENT_OverwriteVar(0x51, 0);
                (void)BTL_EVENT_OverwriteVar(0x35, scaled);
            }
        }
    } else if (event == EVENT_SICK_DAMAGE) {
        int sick = 0;

        if (var(2, &id) && id >= 0 && id < 24 && var(0x1D, &sick) && (sick == 4 || sick == 5)
            && g_status_chip[sick] != 8u && BTL_SERVER_FLOW_GetPokeParam != NULL
            && BTL_POKEPARAM_GetValue != NULL && BTL_EVENT_OverwriteVar != NULL) {
            struct BtlPokeParam *p = BTL_SERVER_FLOW_GetPokeParam((struct BtlServerFlow *)flow, id);

            if (p != NULL) {
                u32 dmg = 0u;

                if (g_status_chip[sick] > 0u) {
                    dmg = (u32)BTL_POKEPARAM_GetValue(p, VALUE_MAX_HP) / g_status_chip[sick];
                    if (dmg == 0u) {
                        dmg = 1u;
                    }
                }
                (void)BTL_EVENT_OverwriteVar(0x32, dmg);
            }
        }
    } else if (event == BW_BC_TURN_END && (g_status_chip[1] > 0u || g_status_chip[2] > 0u || g_status_chip[3] > 0u)) {
        const s32 turn = bw_mod_battle_turn();

        if (turn != g_custom_chip_turn && BTL_SERVER_FLOW_GetPokeParam != NULL
            && BTL_SERVER_FLOW_GetFrontPosOfPoke != NULL && BTL_POKEPARAM_GetMajorStatusIndex != NULL
            && BTL_POKEPARAM_GetValue != NULL && BTL_SERVER_FLOW_AllocCmdRecord != NULL
            && BTL_SERVER_FLOW_CommitCmdRecord != NULL) {
            g_custom_chip_turn = turn;
            for (id = 0; id < 24; id++) {
                struct BtlPokeParam *p = BTL_SERVER_FLOW_GetPokeParam((struct BtlServerFlow *)flow, id);
                int st;

                if (p == NULL || BTL_SERVER_FLOW_GetFrontPosOfPoke((struct BtlServerFlow *)flow, id) >= NOT_OUT
                    || BTL_POKEPARAM_GetValue(p, VALUE_HP) <= 0) {
                    continue;
                }
                st = BTL_POKEPARAM_GetMajorStatusIndex(p);
                if (st >= 1 && st <= 3 && g_status_chip[st] > 0u) {
                    u32 dmg = (u32)BTL_POKEPARAM_GetValue(p, VALUE_MAX_HP) / g_status_chip[st];
                    DamageCmd *c = (DamageCmd *)BTL_SERVER_FLOW_AllocCmdRecord((struct BtlServerFlow *)flow, CMD_DAMAGE, id);

                    if (dmg == 0u) {
                        dmg = 1u;
                    }
                    if (c != NULL) {
                        c->poke = (u8)id;
                        c->amount = (u16)dmg;
                        BTL_SERVER_FLOW_CommitCmdRecord((struct BtlServerFlow *)flow, c);
                    }
                }
            }
        }
    } else if (event == EVENT_BEFORE_MOVE) {
        memset(&g_flags, 0, sizeof g_flags);
        memset(&g_class, 0, sizeof g_class);
    } else if (event == BW_BC_LEAVE) {
        if (var(BW_BVAR_POKE, &id) && id >= 0 && id < 24) {
            bw_bc_mon_left((u32)id);
        }
    } else if (event == EVENT_NO_EFFECT) {
        if (var(BW_BVAR_ATTACKER, &id) && var(BW_BVAR_DEFENDER, &n) && id >= 0 && id < 24 && n >= 0 && n < 24) {
            g_last[id].target = n + 1;
        }
    } else if (event == BW_BC_MOVE_USED) {
        if (var(BW_BVAR_ATTACKER, &id) && var(BW_BVAR_MOVE, &n) && id >= 0 && id < 24) {
            g_last[id].move = n;
        }
    } else if (event == BW_BC_STAT_CHANGED) {
        if (var(BW_BVAR_POKE, &id) && var(BW_BVAR_STAGES, &n) && id >= 0 && id < 24 && n != 0) {
            *(n > 0 ? &g_seen[id].rose : &g_seen[id].fell) = bw_mod_battle_turn() + 1;
        }
    } else if (event == BW_BC_DAMAGE_RATIO) {
        /* (the HP before the hit that is being worked out) */
        if (var(BW_BVAR_DEFENDER, &id) && id >= 0 && id < 24 && BTL_SERVER_FLOW_GetPokeParam != NULL
            && BTL_POKEPARAM_GetValue != NULL) {
            struct BtlPokeParam *p = BTL_SERVER_FLOW_GetPokeParam((struct BtlServerFlow *)flow, id);

            g_seen[id].hp = p != NULL ? BTL_POKEPARAM_GetValue(p, VALUE_HP) : 0;
        }
    }
}

/* ------------------------------------------------------------------ */
/* The values                                                          */
/* ------------------------------------------------------------------ */

/* Whether the running move makes contact: 1, 0, or -1 when no move runs. */
static s32 running_contact(void)
{
    int move;

    if (!var(BW_BVAR_MOVE, &move) || move <= 0 || WAZA_TOOL_GetFlag == NULL) {
        return -1;
    }
    return WAZA_TOOL_GetFlag((u32)move, FLAG_CONTACT) != 0u;
}

static s32 move_is(const char *kind, s32 move)
{
    static const struct { const char *name; u32 flag, kind; } k[] = {
        { "contact", FLAG_CONTACT, 0 }, { "punch", FLAG_PUNCH, 0 }, { "sound", FLAG_SOUND, 0 },
        { "heals", FLAG_HEAL, BW_MOVE_KIND_HEAL }, { "bite", 0, BW_MOVE_KIND_BITE }, { "pulse", 0, BW_MOVE_KIND_PULSE },
        { "ball", 0, BW_MOVE_KIND_BALL }, { "powder", 0, BW_MOVE_KIND_POWDER }, { "slicing", 0, BW_MOVE_KIND_SLICING },
        { "wind", 0, BW_MOVE_KIND_WIND }, { "dance", 0, BW_MOVE_KIND_DANCE } };
    u32 i;

    for (i = 0; i < sizeof k / sizeof *k && strcmp(k[i].name, kind) != 0; i++) {
    }
    if (i == sizeof k / sizeof *k) {
        return -2;
    }
    if (move <= 0 || move > 0xFFFE) {
        return 0;
    }
    return (k[i].kind != 0u && (bw_move_kinds((u32)move) & k[i].kind) != 0u)
           || (i < 4u && WAZA_TOOL_GetFlag != NULL && WAZA_TOOL_GetFlag((u32)move, k[i].flag) != 0u);
}

static s32 highest_stat(s32 id)
{
    static const u32 k_field[5] = { BW_MON_FIELD_ATK, BW_MON_FIELD_DEF, BW_MON_FIELD_SPATK, BW_MON_FIELD_SPDEF,
                                    BW_MON_FIELD_SPEED };
    const BwModState *st = bw_mod_state_table();
    BwMonRef mon;
    u32 i, v, most = 0;
    s32 best = -1;

    if (st == NULL || st->battle_get == NULL || bw_bc_mon((u32)id, &mon) != 0) {
        return -1;
    }
    for (i = 0; i < 5u; i++) {
        if (st->battle_get(mon, k_field[i], &v) == 0 && v > most) {
            most = v;
            best = (s32)i + 1;          /* (the numbers of `battle stat`) */
        }
    }
    return best;
}

static s32 ability_out(s32 ability)
{
    int id;

    if (BTL_EVENT_FindFactor == NULL || BTL_EVENT_FindNextFactor == NULL || BTL_EVENT_GetFactorKey == NULL) {
        return -1;
    }
    for (id = 0; id < 24; id++) {
        struct BtlEventFactor *f = BTL_EVENT_FindFactor(FACTOR_ABILITY, id);

        for (; f != NULL; f = BTL_EVENT_FindNextFactor(f)) {
            if (BTL_EVENT_GetFactorKey(f) == (u16)ability) {
                return 1;
            }
        }
    }
    return 0;
}

/* The n-th other Pokemon on the field that is on its side: its battle id + 256, -1 for none. */
static s32 ally_of(s32 id, int n)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)bw_bc_flow(NULL);
    int mine, other, pos;

    if (BTL_SERVER_FLOW_GetFrontPosOfPoke == NULL || poke_of(id) == NULL) {
        return -1;
    }
    mine = BTL_SERVER_FLOW_GetFrontPosOfPoke(flow, id);
    for (other = 0; other < 24; other++) {
        if (other != id && poke_of(other) != NULL && (pos = BTL_SERVER_FLOW_GetFrontPosOfPoke(flow, other)) < NOT_OUT
            && (pos & 1) == (mine & 1) && n-- == 0) {
            return other + 256;
        }
    }
    return -1;
}

/* The running move's priority as it counts, with what an ability adds. */
static int running_priority(s32 *out)
{
    int move, who;

    if (!var(BW_BVAR_MOVE, &move) || !var(BW_BVAR_ATTACKER, &who) || poke_of(who) == NULL
        || BTL_SERVER_FLOW_CalcMovePriority == NULL) {
        return -1;
    }
    *out = BTL_SERVER_FLOW_CalcMovePriority((struct BtlServerFlow *)bw_bc_flow(NULL), (u32)move, poke_of(who)) - PRIORITY_0;
    return 0;
}

/* The move a Pokemon picked this turn, 0: it does something else. */
static s32 picked_move(s32 id)
{
    u32 action = 0;

    if (poke_of(id) == NULL || BTL_SERVER_FLOW_GetActionWordByPokeId == NULL || BTL_ACTION_GetFightMove == NULL) {
        return -1;
    }
    if (BTL_SERVER_FLOW_GetActionWordByPokeId((struct BtlServerFlow *)bw_bc_flow(NULL), (u8)id, &action) != 0) {
        return (action & 0xFu) == 1u ? (s32)BTL_ACTION_GetFightMove(&action) : 0;
    }
    /* During BuildActionOrder (before flow->numActOrder is updated), CalcMovePriority (0x11)
     * runs right before CalcPokeSpeed (0x13) for the same battler. */
    if (id >= 0 && id < 24 && g_picked[id].turn == bw_mod_battle_turn() + 1) {
        return g_picked[id].move;
    }
    return 0;
}

void bw_bm_missed(u32 who)
{
    if (who < 24u) {
        g_last[who].missed = bw_mod_battle_turn() + 1;
    }
}

u32 bw_bm_terrain_turns(u32 who)
{
    return who < 24u ? g_terrain_turns[who] : 0u;
}

u32 bw_bm_move_class(u32 move)
{
    return g_class.move != 0u && g_class.move == (u16)move ? g_class.cls : 0u;
}

/* (asked after the game's own question is over: the event's values are those of whoever asked) */
int bw_bm_weather_for(int weather)
{
    int id;

    if (var(BW_BVAR_ATTACKER, &id) && id >= 0 && id < 24 && g_weather_for[id].set) {
        return g_weather_for[id].weather;
    }
    if (((var(BW_BVAR_DEFENDER, &id) && id >= 0 && id < 24 && g_weather_for[id].set && g_weather_for[id].reach)
         || (!var(BW_BVAR_ATTACKER, &id) && var(BW_BVAR_POKE, &id) && id >= 0 && id < 24 && g_weather_for[id].set))) {
        return g_weather_for[id].weather;
    }
    return weather;
}

static void *record(int kind, int poke);
static s32 done(void *rec);

/* hand_field_types.h: one effect of a side */
typedef struct { void *factor; union SickCont cont; u32 elapsed, layers; } SideSlot;
static SideSlot (*g_sides)[SIDE_EFFECTS];

void bw_bm_sides(void *table)
{
    g_sides = (SideSlot (*)[SIDE_EFFECTS])table;
}

/* Every effect of a side with the turns it has left goes to the other one, without a word. */
static s32 sides_swap(void)
{
    struct { u32 layers; s32 turns; } had[2][SIDE_EFFECTS];
    int side, e;
    u32 k;

    if (g_sides == NULL || BTL_CALC_MakeSickContTurns == NULL) {
        return -1;
    }
    for (side = 0; side < 2; side++) {
        for (e = 0; e < SIDE_EFFECTS; e++) {
            const SideSlot *s = &g_sides[side][e];

            had[side][e].layers = s->layers;
            had[side][e].turns = s->cont.byPart.kind == 2u ? (s32)s->cont.byPart.paramLow - (s32)s->elapsed : 0;
        }
    }
    for (side = 0; side < 2; side++) {
        for (e = 0; e < SIDE_EFFECTS; e++) {
            SideEndCmd *r;

            if (had[side][e].layers == 0u || (r = (SideEndCmd *)record(CMD_SIDE_END, bw_bc_owner())) == NULL) {
                continue;
            }
            memset(r->mask, 0, 3);
            r->mask[e / 8] = (u8)(1u << (e % 8));
            r->side = (u8)side;
            (void)done(r);
        }
    }
    for (side = 0; side < 2; side++) {
        for (e = 0; e < SIDE_EFFECTS; e++) {
            for (k = 0; k < had[side][e].layers && k < 3u; k++) {
                SideAddCmd *c = (SideAddCmd *)record(CMD_SIDE_ADD, bw_bc_owner());

                if (c == NULL) {
                    return -1;
                }
                c->effect = (u32)e;
                c->side = (u8)!side;
                if (had[side][e].turns > 0) {
                    c->cont = BTL_CALC_MakeSickContTurns((u32)had[side][e].turns);
                } else {
                    c->cont.raw = 0;
                    c->cont.byPart.kind = 1;
                }
                (void)done(c);
            }
        }
    }
    return 0;
}

/* A substitute of `hp` in front of a Pokemon, or none (0). */
static s32 substitute(s32 who, struct BtlPokeParam *poke, s32 hp)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)bw_bc_flow(NULL);
    int pos;

    if (flow == NULL || ov093_BTL_SERVER_CMD_Push == NULL || BTL_POKEPARAM_HasSubstitute == NULL || BTL_SERVER_FLOW_GetFrontPosOfPoke == NULL
        || (pos = BTL_SERVER_FLOW_GetFrontPosOfPoke(flow, who)) >= NOT_OUT) {
        return -1;
    }
    if (hp > 0) {
        if (BTL_POKEPARAM_HasSubstitute(poke) != 0u) {
            return -1;
        }
        BTL_POKEPARAM_SetSubstituteHp(poke, (u16)hp);
        ov093_BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), 0x27u, (u32)who, (u32)hp);
        ov093_BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), 0x51u, (u32)pos);
    } else {
        if (BTL_POKEPARAM_HasSubstitute(poke) == 0u) {
            return -1;
        }
        BTL_POKEPARAM_ClearSubstitute(poke);
        ov093_BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), 0x28u, (u32)who);
        ov093_BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), 0x52u, (u32)pos);
    }
    return 0;
}

/* The first Pokemon of the same trainer without HP, as a subscript: 0 for none. */
static s32 fainted_member(s32 id)
{
    s32 k, from = id / 6 * 6;

    for (k = from; k < from + 6; k++) {
        struct BtlPokeParam *p = poke_of(k);

        if (k != id && p != NULL && BTL_POKEPARAM_GetValue != NULL && BTL_POKEPARAM_GetValue(p, VALUE_HP) == 0) {
            return k + 256;
        }
    }
    return 0;
}

/* Marks on a Pokemon that hold while the factor of the code that set them is there. */
enum { MARK_ASLEEP, MARK_LOCK, MARKS };
static struct { struct BtlEventFactor *by; u32 key; } g_mark[MARKS][24];

static int factor_there(struct BtlEventFactor *by, u32 key)
{
    int type;
    int id;

    for (type = FACTOR_ABILITY; type <= 5; type++) {    /* (an ability's or an item's) */
        for (id = 0; id < 24; id++) {
            struct BtlEventFactor *f = BTL_EVENT_FindFactor(type, id);

            for (; f != NULL; f = BTL_EVENT_FindNextFactor(f)) {
                if (f == by) {
                    return (u32)BTL_EVENT_GetFactorKey(f) == key;
                }
            }
        }
    }
    return 0;
}

static int marked(int mark, u32 who)
{
    return who < 24u && g_mark[mark][who].by != NULL && BTL_EVENT_FindFactor != NULL && BTL_EVENT_FindNextFactor != NULL
           && BTL_EVENT_GetFactorKey != NULL && factor_there(g_mark[mark][who].by, g_mark[mark][who].key);
}

static s32 mark_set(int mark, s32 who, s32 on)
{
    struct BtlEventFactor *by = NULL;

    if (who < 0 || who >= 24 || bw_bc_flow(&by) == NULL || by == NULL || BTL_EVENT_GetFactorKey == NULL) {
        return -1;
    }
    g_mark[mark][who].by = on != 0 ? by : NULL;
    g_mark[mark][who].key = (u32)BTL_EVENT_GetFactorKey(by);
    return 0;
}

int bw_bm_asleep(u32 who)
{
    return marked(MARK_ASLEEP, who) && bw_bh_running();
}

int bw_bm_ability_locked(u32 who)
{
    return marked(MARK_LOCK, who);
}

void bw_bm_ball_failed(u32 ball)
{
    g_failed_ball = g_failed_ball == 0u ? ball : g_failed_ball;
}

static s32 room(int slot)
{
    return BTL_FIELD_IsStaticSlotInUse != NULL && bw_bc_flow(NULL) != NULL ? BTL_FIELD_IsStaticSlotInUse(slot) != 0 : -1;
}

int bw_bm_ask(const char *name, s32 sub, s32 *out, int *rc)
{
    const s32 id = sub >= 256 ? sub - 256 : sub;        /* (a battle id, or `battler[id]` and its like) */
    struct BtlPokeParam *poke;
    s32 v = -1;
    u32 a, b, c;

    if (strcmp(name, "battle_priority") == 0) {
        *out = 0;
        *rc = running_priority(out);
        return 1;
    }
    if (strcmp(name, "picked_priority") == 0) {
        const s32 move = picked_move(id);

        *rc = move >= 0 && BTL_SERVER_FLOW_CalcMovePriority != NULL ? 0 : -1;
        *out = move > 0 && *rc == 0
            ? BTL_SERVER_FLOW_CalcMovePriority((struct BtlServerFlow *)bw_bc_flow(NULL), (u32)move, poke_of(id)) - PRIORITY_0 : 0;
        return 1;
    }
    if (strcmp(name, "picked_move") == 0) {
        v = picked_move(id);
    } else if (strcmp(name, "last_move") == 0 || strcmp(name, "last_target") == 0 || strcmp(name, "missed") == 0) {
        v = id < 0 || id >= 24 ? -1 : name[0] == 'm' ? g_last[id].missed == bw_mod_battle_turn() + 1
            : name[5] == 'm' ? g_last[id].move : g_last[id].target > 0 ? g_last[id].target - 1 + 256 : 0;
    } else if (strcmp(name, "fainted_member") == 0) {
        v = fainted_member(id);
    } else if (strcmp(name, "failed_ball") == 0) {
        v = g_failed_ball > 0xFFFFu ? 0 : (s32)g_failed_ball;
    } else if (strncmp(name, "move_", 5) == 0 && (v = move_is(name + 5, sub)) != -2) {
        /* (a kind of move) */
    } else if (strcmp(name, "battle_contact") == 0) {
        v = running_contact();
    } else if (strcmp(name, "battle_trick_room") == 0) {
        v = room(ROOM_TRICK);
    } else if (strcmp(name, "battle_weather_id") == 0) {
        v = BTL_FIELD_GetCountdownValue != NULL ? (s32)bw_bw_now((u32)BTL_FIELD_GetCountdownValue()) : 0;
    } else if (strcmp(name, "battle_gravity") == 0) {
        v = room(ROOM_GRAVITY);
    } else if (strcmp(name, "battle_wonder_room") == 0) {
        v = room(ROOM_WONDER);
    } else if (strcmp(name, "battle_magic_room") == 0) {
        v = room(ROOM_MAGIC);
    } else if (strcmp(name, "chance") == 0) {
        /* the battle's own random numbers: a recorded battle plays the same again */
        v = bw_bc_flow(NULL) != NULL && BTL_CALC_Random != NULL ? (s32)BTL_CALC_Random(100u) < sub : -1;
    } else if (strcmp(name, "ally") == 0 || strcmp(name, "ally2") == 0) {
        v = ally_of(id, name[4] == '2');
    } else if (strcmp(name, "on_field") == 0) {
        v = BTL_SERVER_FLOW_GetFrontPosOfPoke == NULL || bw_bc_flow(NULL) == NULL ? -1
            : poke_of(id) != NULL && BTL_SERVER_FLOW_GetFrontPosOfPoke((struct BtlServerFlow *)bw_bc_flow(NULL), id) < NOT_OUT;
    } else if (strcmp(name, "ability_on_field") == 0) {
        v = ability_out(sub);
    } else if (strcmp(name, "moved") == 0 || strcmp(name, "stats_rose") == 0 || strcmp(name, "stats_fell") == 0
               || strcmp(name, "highest_stat") == 0 || strcmp(name, "hp_before") == 0 || strcmp(name, "dynamaxed") == 0
               || strcmp(name, "terastallized") == 0 || strcmp(name, "eaten") == 0) {
        poke = poke_of(id);
        if (poke == NULL) {
            v = -1;
        } else if (name[0] == 'e') {
            v = BTL_POKEPARAM_GetConsumedItem != NULL ? (s32)BTL_POKEPARAM_GetConsumedItem(poke) : -1;
        } else if (name[0] == 'm') {
            v = BTL_POKEPARAM_TestTurnFlag != NULL ? BTL_POKEPARAM_TestTurnFlag(poke, TURN_ACTED) != 0 : -1;
        } else if (name[0] == 's') {
            v = (name[6] == 'r' ? g_seen[id].rose : g_seen[id].fell) == bw_mod_battle_turn() + 1;
        } else if (name[0] == 'd') {
            v = bw_gimmick_dynamaxed((int)id) != 0;
        } else if (name[0] == 't') {
            v = bw_gimmick_tera((int)id, poke, &a, &b, &c) != 0;
        } else if (name[1] == 'i') {
            v = highest_stat(id);
        } else {
            v = g_seen[id].hp;
        }
    } else {
        return 0;
    }
    *rc = v >= 0 ? 0 : -1;
    *out = v >= 0 ? v : 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The actions                                                         */
/* ------------------------------------------------------------------ */

static void *record(int kind, int poke)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)bw_bc_flow(NULL);

    return flow != NULL && BTL_SERVER_FLOW_AllocCmdRecord != NULL && BTL_SERVER_FLOW_CommitCmdRecord != NULL
               ? BTL_SERVER_FLOW_AllocCmdRecord(flow, kind, poke) : NULL;
}

static s32 done(void *rec)
{
    BTL_SERVER_FLOW_CommitCmdRecord((struct BtlServerFlow *)bw_bc_flow(NULL), rec);
    return 0;
}

static s32 set_stages(s32 to, const u8 stage[7])
{
    SetStagesCmd *c = (SetStagesCmd *)record(CMD_SET_STAGES, (int)to);

    if (c == NULL) {
        return -1;
    }
    c->poke = (u8)to;
    memcpy(c->stage, stage, 7);
    return done(c);
}

/* A side's effect with the game's own line for it, on `turns` turns (0: until something ends it). */
static s32 side_add(s32 side, s32 effect, s32 turns)
{
    SideAddCmd *c;

    if (side < 0 || side > 1 || effect < 0 || effect >= SIDE_EFFECTS || turns < 0 || turns > 15
        || BTL_CALC_MakeSickContTurns == NULL || (c = (SideAddCmd *)record(CMD_SIDE_ADD, bw_bc_owner())) == NULL) {
        return -1;
    }
    c->effect = (u32)effect;
    c->side = (u8)side;
    if (turns != 0) {
        c->cont = BTL_CALC_MakeSickContTurns((u32)turns);
    } else {
        c->cont.raw = 0;
        c->cont.byPart.kind = 1;        /* BTL_SICKCONT_MakeKind1Empty: no end of its own */
    }
    if (effect <= 9) {                  /* (Reflect's four lines, then Light Screen's ..., Wide Guard's) */
        BTL_SERVER_FLOW_InitMsgRecord(&c->text, STRTYPE_STD, 0x7C + 4 * (int)effect);
        BTL_SERVER_FLOW_AppendMsgRecordArg(&c->text, (u32)side);
    }
    return done(c);
}

/*
 * ignore: the running code switches others off, by the game's own means (the
 * skip check of BtlEventFactor: Mold Breaker, Klutz, Infiltrator, Unnerve).
 * A factor has one check, so its rows are kept here.  They go with the
 * factor: a move's with the move, an ability's or an item's when it is lost.
 */
enum { IGN_BREAKABLE, IGN_ABILITIES, IGN_ITEMS, IGN_SIDE, IGN_MOVES, IGN_KINDS, IGN_MINE = 10 };
#define IGN_TYPE_MOVE 0
enum { IGN_TYPE_SIDE = 1, IGN_TYPE_ABILITY = 4, IGN_TYPE_ITEM = 5 };     /* BtlEventFactor.factorType */
#define IGN_ROWS 24
#define IGN_ALL  (-1)

static struct { struct BtlEventFactor *by; u32 key; s8 kind; s16 id, whose; u8 me, mine; } g_ignore[IGN_ROWS];

static int ignore_check(struct BtlEventFactor *by, void *flow, int type, int event, u16 key, u8 owner)
{
    u32 i;
    int who;

    (void)flow;
    (void)event;
    for (i = 0; i < IGN_ROWS; i++) {
        const int kind = g_ignore[i].kind;

        if (g_ignore[i].by != by || (g_ignore[i].id != IGN_ALL && g_ignore[i].id != (s16)key)) {
            continue;
        }
        if ((kind == IGN_SIDE || g_ignore[i].mine) && !(var(BW_BVAR_POKE, &who) && who == g_ignore[i].me)
            && !(var(BW_BVAR_ATTACKER, &who) && who == g_ignore[i].me) && !(var(BW_BVAR_DEFENDER, &who) && who == g_ignore[i].me)) {
            continue;                   /* (what happens to or by the code's own Pokemon alone) */
        }
        if (g_ignore[i].whose != IGN_ALL ? g_ignore[i].whose != owner : kind != IGN_SIDE && owner == g_ignore[i].me) {
            continue;                   /* (everybody's: but its own) */
        }
        if (type == IGN_TYPE_ABILITY && bw_bm_ability_locked(owner)) {
            continue;
        }
        if (type == IGN_TYPE_ITEM ? kind == IGN_ITEMS
            : type == IGN_TYPE_SIDE ? kind == IGN_SIDE
            : type == IGN_TYPE_MOVE ? kind == IGN_MOVES
            : type == IGN_TYPE_ABILITY && (kind == IGN_ABILITIES || (kind == IGN_BREAKABLE && BTL_ID_IsAbilityIgnoredByMoldBreaker != NULL
                                                                     && BTL_ID_IsAbilityIgnoredByMoldBreaker(key)))) {
            return 1;
        }
    }
    return 0;
}

static s32 ignore_add(s32 kind, s32 id, s32 whose)
{
    struct BtlEventFactor *by = NULL;
    u32 i, at = IGN_ROWS;
    const int mine = kind >= IGN_MINE;

    kind -= mine ? IGN_MINE : 0;

    if (kind < 0 || kind >= IGN_KINDS || bw_bc_flow(&by) == NULL || by == NULL || BTL_EVENT_SetFactorSkipCheck == NULL
        || BTL_EVENT_GetFactorKey == NULL) {
        return -1;
    }
    for (i = 0; i < IGN_ROWS; i++) {
        if (g_ignore[i].by == by && (g_ignore[i].key != (u32)BTL_EVENT_GetFactorKey(by) || g_ignore[i].me != (u8)bw_bc_owner())) {
            g_ignore[i].by = NULL;      /* (the factor was another code's, which is over) */
        }
        if (g_ignore[i].by == by && g_ignore[i].kind == kind && g_ignore[i].mine == mine && g_ignore[i].id == id && g_ignore[i].whose == whose) {
            at = i;
            break;
        }
        if (at == IGN_ROWS && g_ignore[i].by == NULL) {
            at = i;
        }
    }
    if (at == IGN_ROWS) {
        return -1;
    }
    g_ignore[at].by = by;
    g_ignore[at].key = (u32)BTL_EVENT_GetFactorKey(by);
    g_ignore[at].kind = (s8)kind;
    g_ignore[at].mine = (u8)mine;
    g_ignore[at].id = (s16)id;
    g_ignore[at].whose = (s16)(whose >= 256 ? whose - 256 : whose);
    g_ignore[at].me = (u8)bw_bc_owner();
    BTL_EVENT_SetFactorSkipCheck(by, ignore_check);
    return 0;
}

static s32 ignore_end(struct BtlEventFactor *by)
{
    u32 i;

    for (i = 0; i < IGN_ROWS; i++) {
        if (g_ignore[i].by == by) {
            g_ignore[i].by = NULL;
        }
    }
    return 0;
}

/* forbid: what a Pokemon may not pick (stubs/ov/patch_ov093_btl_client_moves.c asks at the move menu, for the AI too).
 * It goes when the Pokemon leaves the field. */
enum { FORBID_NONE, FORBID_STATUS, FORBID_ALL_BUT, FORBID_MOVE, FORBID_NEXT, FORBID_KINDS };

static s32 forbid(s32 who, s32 kind, s32 move)
{
    u32 i;

    if (who < 0 || who >= 24 || kind < 0 || kind >= FORBID_KINDS || move < 0 || move > 0xFFFF) {
        return -1;
    }
    if (kind == FORBID_NONE) {
        memset(&g_forbid[who], 0, sizeof g_forbid[who]);
        return 0;
    }
    for (i = 0; i < FORBID_ROWS; i++) {
        if (g_forbid[who].row[i].kind == FORBID_NONE || g_forbid[who].row[i].kind == kind
            || (g_forbid[who].row[i].kind == FORBID_NEXT && (u32)bw_mod_battle_turn() > g_forbid[who].row[i].until)) {
            g_forbid[who].row[i].kind = (u8)kind;
            g_forbid[who].row[i].move = (u16)move;
            g_forbid[who].row[i].until = (u32)bw_mod_battle_turn() + 1u;
            return 0;
        }
    }
    return -1;
}

int bw_bm_forbids(u32 who, u32 move, int damaging, s32 *line, u32 *named)
{
    u32 i;

    for (i = 0; who < 24u && i < FORBID_ROWS; i++) {
        const u32 kind = g_forbid[who].row[i].kind, m = g_forbid[who].row[i].move;

        if ((kind == FORBID_STATUS && !damaging) || (kind == FORBID_ALL_BUT && m != move) || (kind == FORBID_MOVE && m == move)
            || (kind == FORBID_NEXT && m == move && (u32)bw_mod_battle_turn() <= g_forbid[who].row[i].until)) {
            *line = g_forbid[who].line;
            *named = kind == FORBID_ALL_BUT ? m : move;
            return (int)kind;
        }
    }
    return 0;
}

/* move_flag: the move that runs acts as if a flag of its record were another (WAZA_TOOL_GetFlag: 0 contact, 3 Protect
 * stops it, 13 it hits through a Substitute ...), until the next move begins. */

static s32 move_flag(s32 flag, s32 value)
{
    int move;

    if (flag < 0 || flag >= MOVE_FLAGS || !var(BW_BVAR_MOVE, &move) || move <= 0) {
        return -1;
    }
    if (g_flags.move != (u16)move) {
        g_flags.set = g_flags.value = 0u;
        g_flags.move = (u16)move;
    }
    g_flags.set |= (u16)(1u << flag);
    g_flags.value = (u16)((g_flags.value & ~(1u << flag)) | (value != 0 ? 1u << flag : 0u));
    return 0;
}

int bw_bm_move_flag(u32 move, u32 flag, u32 *value)
{
    if (g_flags.set == 0u || move != g_flags.move || flag >= MOVE_FLAGS || (g_flags.set >> flag & 1u) == 0u) {
        return 0;
    }
    *value = g_flags.value >> flag & 1u;
    return 1;
}

/* matchup, matchup_all: how a move meets the type the `affinity` event is about, or the whole Pokemon
 * (BTL_SERVER_FLOW_CalcTypeEffectiveness, stubs/ov/patch_ov093_btl_server_flow_moves.c, takes it after the event). */
static struct { int one, all; s32 one_is, all_is; } g_matchup;

int bw_bm_matchup(int all, s32 *doublings)
{
    int *const set = all ? &g_matchup.all : &g_matchup.one;
    const int was = *set;

    *doublings = all ? g_matchup.all_is : g_matchup.one_is;
    *set = 0;
    return was;
}

int bw_bm_status_any(void)
{
    return g_flags.any_status != 0u;
}

static const struct { const char *name; u8 values; } k_verbs[] = {
    { "switch_out", 1 },        /* 0 */
    { "form", 2 },              /* 1 */
    { "ability", 2 },           /* 2 */
    { "stages_reset", 1 },      /* 3 */
    { "stages_copy", 2 },       /* 4 */
    { "stages_swap", 2 },       /* 5 */
    { "pp", 3 },                /* 6 */
    { "use_item", 1 },          /* 7 */
    { "item_effect", 2 },       /* 8 */
    { "swap_items", 2 },        /* 9 */
    { "revive", 2 },            /* 10 */
    { "act_next", 1 },          /* 11 */
    { "act_last", 1 },          /* 12 */
    { "side_add", 3 },          /* 13 */
    { "side_end", 2 },          /* 14 */
    { "room_add", 2 },          /* 15 */
    { "room_end", 1 },          /* 16 */
    { "use_move", 3 },          /* 17 */
    { "fail", 0 },              /* 18 */
    { "ignore", 3 },            /* 19 */
    { "ignore_end", 0 },        /* 20 */
    { "weather_end", 0 },       /* 21 */
    { "forbid", 3 },            /* 22 */
    { "forbid_line", 2 },       /* 23 */
    { "move_flag", 2 },         /* 24 */
    { "matchup", 1 },           /* 25 */
    { "matchup_all", 1 },       /* 26 */
    { "status_any", 1 },        /* 27 */
    { "prize", 0 },             /* 28 */
    { "stat_set", 3 },          /* 29 */
    { "asleep", 2 },            /* 30 */
    { "ability_lock", 2 },      /* 31 */
    { "ball_taken", 0 },        /* 32 */
    { "hide", 2 },              /* 33 */
    { "fail_quiet", 0 },        /* 34 */
    { "substitute", 2 },        /* 35 */
    { "pp_move", 3 },           /* 36 */
    { "weather_for", 3 },       /* 37 */
    { "terrain_turns", 2 },     /* 38 */
    { "cure_party", 1 },        /* 39 */
    { "bad_poison", 1 },        /* 40 */
    { "sides_swap", 0 },        /* 41 */
    { "move_class", 1 },        /* 42 */
    { "resort_order", 0 },      /* 43 */
};

int bw_bm_verb_by_name(const char *name, u32 *values)
{
    u32 i;

    for (i = 0; i < sizeof k_verbs / sizeof *k_verbs; i++) {
        if (strcmp(k_verbs[i].name, name) == 0) {
            *values = k_verbs[i].values;
            return (int)i;
        }
    }
    return -1;
}

s32 bw_bm_do(u32 verb, s32 a, s32 b, s32 c)
{
    struct BtlPokeParam *pa, *pb = NULL;
    u8 sa[7], sb[7];
    void *r;
    int i;

    a = a >= 256 && verb != 13u && verb != 14u && verb != 15u && verb != 16u && verb != 19u ? a - 256 : a;
    if (verb == 13u) {
        return side_add(a, b, c);
    }
    if (verb == 18u) {
        /* the running move fails, or has no effect on the target the event is about */
        return BTL_EVENT_OverwriteVar != NULL && bw_bc_flow(NULL) != NULL
               && ((var(VAR_FAIL_REASON, &i) && BTL_EVENT_OverwriteVar(VAR_FAIL_REASON, FAIL_REASON))
                   || (var(VAR_NO_EFFECT, &i) && BTL_EVENT_OverwriteVar(VAR_NO_EFFECT, 1))) ? 0 : -1;
    }
    if (verb == 30u || verb == 31u) {
        return mark_set(verb == 30u ? MARK_ASLEEP : MARK_LOCK, a, b);
    }
    if (verb == 41u) {
        return sides_swap();
    }
    if (verb == 43u) {
        struct BtlServerFlow *flow = (struct BtlServerFlow *)bw_bc_flow(NULL);
        u8 num, idx;
        u32 next;

        if (flow == NULL || BTL_SERVER_FLOW_ResortActionOrder == NULL) {
            return -1;
        }
        num = *(const u8 *)((const u8 *)flow + 0x782);
        idx = *(const u8 *)((const u8 *)flow + 0x783);
        next = (u32)idx + 1u;
        if (next < num && num <= 6u) {
            BTL_SERVER_FLOW_ResortActionOrder(flow, (u8 *)flow + 0x7E0 + next * 0x10u, (u32)num - next);
        }
        return 0;
    }
    if (verb == 42u) {
        if (a < 0 || a > 2 || !var(BW_BVAR_MOVE, &i) || i <= 0) {
            return -1;
        }
        g_class.move = (u16)i;
        g_class.cls = (u16)a;
        return 0;
    }
    if (verb == 37u || verb == 38u) {
        if (a < 0 || a >= 24 || b < 0 || b > (verb == 37u ? 4 : 15)) {
            return -1;
        }
        if (verb == 38u) {
            g_terrain_turns[a] = (u8)b;
        } else {
            g_weather_for[a].weather = (s16)b;
            g_weather_for[a].reach = c == 1;
            g_weather_for[a].set = c == 0 || c == 1;
        }
        return 0;
    }
    if (verb == 39u) {
        const s32 from = a / 6 * 6;
        s32 k;

        if (poke_of(a) == NULL) {
            return -1;
        }
        for (k = from; k < from + 6; k++) {
            if (poke_of(k) != NULL) {
                (void)bw_bc_cure((u32)k, 0);
            }
        }
        return 0;
    }
    if (verb == 40u) {
        return bw_bc_bad_poison((u32)a);
    }
    if (verb == 32u) {
        g_failed_ball = 0xFFFFu + 1u;   /* (taken: no other counts in this battle) */
        return 0;
    }
    if (verb == 34u) {
        return BTL_EVENT_OverwriteVar != NULL && bw_bc_flow(NULL) != NULL && var(VAR_FAIL_REASON, &i)
               && BTL_EVENT_OverwriteVar(VAR_FAIL_REASON, FAIL_REASON_QUIET) ? 0 : -1;
    }
    if (verb == 22u) {
        return forbid(a, b, c);
    }
    if (verb == 23u) {
        if (a < 0 || a >= 24) {
            return -1;
        }
        g_forbid[a].line = b;
        return 0;
    }
    if (verb == 25u || verb == 26u) {
        if (a < -3 || (a > 3 && a != 99)) {
            return -1;
        }
        *(verb == 25u ? &g_matchup.one : &g_matchup.all) = 1;
        *(verb == 25u ? &g_matchup.one_is : &g_matchup.all_is) = a;
        return 0;
    }
    if (verb == 27u) {
        g_flags.any_status = a != 0;
        return 0;
    }
    if (verb == 28u) {
        void *const flow = bw_bc_flow(NULL);

        if (flow == NULL || BTL_SERVER_FLOW_TrySetDoubleMoney == NULL) {
            return -1;
        }
        BTL_SERVER_FLOW_TrySetDoubleMoney((struct BtlServerFlow *)flow, bw_bc_owner());
        return 0;
    }
    if (verb == 24u) {
        return move_flag(a, b);
    }
    if (verb == 21u) {
        return bw_bc_weather(BW_WEATHER_END, 0);
    }
    if (verb == 19u) {
        return ignore_add(a, b, c);
    }
    if (verb == 20u) {
        struct BtlEventFactor *by = NULL;

        return bw_bc_flow(&by) != NULL && by != NULL ? ignore_end(by) : -1;
    }
    if (verb == 14u) {
        if (a < 0 || a > 1 || b < 0 || b >= SIDE_EFFECTS || (r = record(CMD_SIDE_END, bw_bc_owner())) == NULL) {
            return -1;
        }
        memset(((SideEndCmd *)r)->mask, 0, 3);
        ((SideEndCmd *)r)->mask[b / 8] = (u8)(1u << (b % 8));
        ((SideEndCmd *)r)->side = (u8)a;
        return done(r);
    }
    if (verb == 15u || verb == 16u) {
        if ((a != ROOM_TRICK && a != ROOM_GRAVITY && a != ROOM_WONDER && a != ROOM_MAGIC) || b < 0 || b > 15
            || BTL_CALC_MakeSickContTurns == NULL
            || (r = record(verb == 15u ? CMD_ROOM_ADD : CMD_ROOM_END, bw_bc_owner())) == NULL) {
            return -1;
        }
        if (verb == 15u) {
            ((RoomAddCmd *)r)->effect = (u32)a;
            ((RoomAddCmd *)r)->cont = BTL_CALC_MakeSickContTurns((u32)(b != 0 ? b : 5));
            ((RoomAddCmd *)r)->showText = 1;
        } else {
            ((RoomEndCmd *)r)->effect = a;
        }
        return done(r);
    }
    if ((pa = poke_of(a)) == NULL || BTL_POKEPARAM_GetValue == NULL) {
        return -1;
    }
    switch (verb) {
    case 0: {
        SwitchOutCmd *s = (SwitchOutCmd *)record(CMD_SWITCH_OUT, (int)a);

        if (s == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        return done(s);
    }
    case 1: {
        FormCmd *f;

        if (b < 0 || b > 31 || (f = (FormCmd *)record(CMD_FORM, (int)a)) == NULL) {
            return -1;
        }
        f->poke = (u8)a;
        f->form = (u8)b;
        return done(f);
    }
    case 2: {
        AbilityCmd *s;

        if (b <= 0 || b > 0xFFFE || (s = (AbilityCmd *)record(CMD_ABILITY, (int)a)) == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        s->ability = (u16)b;
        return done(s);
    }
    case 3: {
        ResetStagesCmd *s = (ResetStagesCmd *)record(CMD_RESET_STAGES, (int)a);

        if (s == NULL) {
            return -1;
        }
        s->count = 1;
        s->poke[0] = (u8)a;
        return done(s);
    }
    case 4:
    case 5:
        b = b >= 256 ? b - 256 : b;
        if ((pb = poke_of(b)) == NULL) {
            return -1;
        }
        for (i = 0; i < 7; i++) {
            sa[i] = (u8)BTL_POKEPARAM_GetValue(pa, i + 1);
            sb[i] = (u8)BTL_POKEPARAM_GetValue(pb, i + 1);
        }
        return set_stages(a, sb) != 0 || (verb == 5u && set_stages(b, sa) != 0) ? -1 : 0;
    case 6: {
        PpCmd *s;

        if (b < 1 || b > 4 || c == 0 || c < -99 || c > 99
            || (s = (PpCmd *)record(c > 0 ? CMD_RESTORE_PP : CMD_TAKE_PP, (int)a)) == NULL) {
            return -1;
        }
        s->amount = (u8)(c > 0 ? c : -c);
        s->poke = (u8)a;
        s->slot = (u8)(b - 1);
        return done(s);
    }
    case 7:
        if (BTL_SERVER_FLOW_PushCmdRecord == NULL) {
            return -1;
        }
        BTL_SERVER_FLOW_PushCmdRecord((struct BtlServerFlow *)bw_bc_flow(NULL), CMD_ACTIVATE_ITEM, (int)a);
        return 0;
    case 8: {
        ItemEffectCmd *s;

        if (b <= 0 || b > 0xFFFE || (s = (ItemEffectCmd *)record(CMD_ITEM_EFFECT, (int)a)) == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        s->item = (u16)b;
        return done(s);
    }
    case 9: {
        SwapItemsCmd *s;

        b = b >= 256 ? b - 256 : b;
        if (poke_of(b) == NULL || (s = (SwapItemsCmd *)record(CMD_SWAP_ITEMS, (int)b)) == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        return done(s);
    }
    case 10: {
        ReviveCmd *s;

        if (b <= 0 || b > 0xFFFF || (s = (ReviveCmd *)record(CMD_REVIVE, bw_bc_owner())) == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        s->hp = (u16)b;
        return done(s);
    }
    case 11:
    case 12: {
        PokeTextCmd *s = (PokeTextCmd *)record(verb == 11u ? CMD_ACT_NEXT : CMD_ACT_LAST, bw_bc_owner());

        if (s == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        return done(s);
    }
    case 35:
        return b >= 0 && b <= 0xFFFF ? substitute(a, pa, b) : -1;
    case 36:
        for (i = 0; i < 4 && BTL_POKEPARAM_GetMoveId != NULL; i++) {
            if (b > 0 && BTL_POKEPARAM_GetMoveId(pa, i) == (u16)b) {
                return bw_bm_do(6u, a, i + 1, c);
            }
        }
        return -1;
    case 33: {
        ContFlagCmd *s = (ContFlagCmd *)record(b != 0 ? CMD_CONT_SET : CMD_CONT_CLEAR, (int)a);
        int args[4] = { BW_GIMMICK_HIDE, (int)a, b != 0, 0 };

        /* (its picture too, in the order of the battle's commands) */
        if (BTL_SERVER_CMD_WriteCommand != NULL && bw_bc_flow(NULL) != NULL) {
            BTL_SERVER_CMD_WriteCommand(FLOW_CMD_QUEUE(bw_bc_flow(NULL)), BW_GIMMICK_CMD, BW_GIMMICK_CMD_LAYOUT, args);
        }

        if (s == NULL) {
            return -1;
        }
        s->flag = CONT_FLAG_DIVING;
        s->poke = (u8)a;
        return done(s);
    }
    case 29: {
        SetStatsCmd *s;

        if (b < 1 || b > 5 || c < 1 || c > 0xFFFF || (s = (SetStatsCmd *)record(CMD_SET_STATS, (int)a)) == NULL) {
            return -1;
        }
        s->poke = (u8)a;
        s->which = (u8)(1u << (b - 1));
        s->value[b - 1] = (u16)c;
        return done(s);
    }
    case 17: {
        UseMoveCmd *s;

        c = c >= 256 ? c - 256 : c;
        if (b <= 0 || b > 0xFFFE || poke_of(c) == NULL || (s = (UseMoveCmd *)record(CMD_USE_MOVE, (int)a)) == NULL) {
            return -1;
        }
        s->attacker = (u8)a;
        s->move = (u16)b;
        s->target = (u8)c;
        return done(s);
    }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* The `if` of a handler line                                          */
/* ------------------------------------------------------------------ */

int bw_bm_row_holds(void *flow, struct BtlEventFactor *factor, int type, int id, int row, u32 owner, int event)
{
    BwBattleCode e;
    int root = -1, holds;
    void *expr = bw_bh_if(type, id, row, &root);

    if (expr == NULL) {
        return 1;
    }
    if (bw_bc_enter(flow, factor, type, id, root, owner) != 0) {
        return 0;
    }
    memset(&e, 0, sizeof e);
    bw_mod_battle_payload(flow, BTL_SERVER_FLOW_GetPokeParam != NULL
                              ? (void *)BTL_SERVER_FLOW_GetPokeParam((struct BtlServerFlow *)flow, (int)owner) : NULL,
                          owner, (u32)event, (u32)type, (u32)id, &e);
    holds = bw_rule_condition_holds(expr, &e.h);
    bw_bc_leave();
    return holds;
}
