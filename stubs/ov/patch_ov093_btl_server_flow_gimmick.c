/*
 * patches: src/game/ov093/btl_server_flow.c BTL_SERVER_FLOW_ProcPreTurnMoveCheck BTL_SERVER_FLOW_QueryForcedMoveEvent BTL_SERVER_FLOW_CalcMovePower BTL_SERVER_FLOW_CalcTypeMatchMultiplier BTL_SERVER_FLOW_PushPokeCmd59 BTL_SERVER_FLOW_PushMoveExecCmd BTL_SERVER_FLOW_RollFlinch BTL_SERVER_FLOW_QueryForceSwitchBlockedEvent
 *
 * The battle gimmicks' step (docs/battle-gimmicks.md, sdk/battle_gimmick.h).
 *
 * ProcPreTurnMoveCheck runs once a turn, when the turn's first move is about
 * to be used: switches and items are done, no move has been used.  The game
 * gives each move chosen this turn its handlers there for one event, which
 * Focus Punch uses to tighten its focus.  Before that, the gimmick step
 * takes every move action of the turn whose word carries a gimmick kind, in
 * speed order, and runs it:
 *
 *   Mega Evolution: the mods are asked first (battle.gimmick: refused, the
 *   trainer keeps it; a changed value is the form taken).  The Pokemon takes
 *   the Mega form its mega.txt line gives (the form change command 0x39,
 *   "X transformed!"), and the form's first ability (the set-ability command
 *   0x1F, the handlers swapped as for Skill Swap).  Each trainer does it
 *   once a battle.
 *
 *   Z-Move: the move chosen makes a Z-Move (a z_moves.txt line for the
 *   Pokemon's held item and the move).  The step notes it for the Pokemon,
 *   and when the move's turn comes the game asks whether another move runs
 *   in its place (QueryForcedMoveEvent, the question Metronome and Sleep
 *   Talk answer): the Z-Move does, with the PP of the move chosen.  Its
 *   power is the line's, or the later games' table from the chosen move's
 *   power (CalcMovePower).  Each trainer does it once a battle.  A status
 *   move with its type's Z-Crystal runs as itself, and before it the user
 *   gets the move's Z-Power effect (sdk/battle_gimmick.h BW_Z_*: a stat
 *   rise, lowered stats reset, a full heal, a critical-hit boost) through
 *   the game's own records.
 *
 *   Dynamax: the Pokemon's max HP and HP grow by its Dynamax level (150%
 *   and 5% a level, the record's spare word; eidos's own command, sub-op 4,
 *   for the clients' copies) for three turns
 *   (stubs/ov/patch_ov093_btl_pokeparam_gimmick.c counts them), and each move
 *   it uses becomes the Max Move of its type, or the guard for a status
 *   move (max_moves.txt), through the same question as a Z-Move, with the
 *   later games' power from the move chosen.  Each trainer does it once a
 *   battle.
 *
 *   Terastallization: the Pokemon takes its Tera type as its only type (the
 *   game's set-types command 0x14), for the rest of the battle.  Its old
 *   types still give the same-type bonus, and a move of the Tera type that
 *   was one of them gives twice the power in place of 1.5 times
 *   (CalcTypeMatchMultiplier).  Each trainer does it once a battle.
 *
 * Dynamax's immunities that the flow itself decides (the later games' rules):
 * a Dynamaxed Pokemon does not flinch (RollFlinch), and nothing forces it
 * out (QueryForceSwitchBlockedEvent, the question Suction Cups and Ingrain
 * answer: Dragon Tail and Circle Throw still do their damage, a Red Card is
 * still used up).  A Dynamax's start ends the Pokemon's Choice item lock,
 * Encore and Torment.  The moves it stops are in
 * patch_ov093_btl_server_flow_moves.c (ProcNoEffectChecks), Disable, Encore
 * and Torment in patch_ov093_btl_server_flow_ability.c (CheckSickImmunity).
 *
 * Every change is a server command, so the clients' copies of the battle and
 * a recording replay it.  With no gimmick chosen the function is the game's.
 *
 * symbols:
 *   BTL_SERVER_FLOW_BeginHandExScope   0x021CC8D8  thumb  ov093
 *   BTL_SERVER_FLOW_EndHandExScope     0x021CC95C  thumb  ov093
 *   BTL_SERVER_FLOW_AllocCmdRecord     0x021C88A4  thumb  ov093
 *   BTL_POKEPARAM_IsTransformed        0x021D6D54  thumb  ov093
 *   BTL_POKEPARAM_HasSick              0x021D62C4  thumb  ov093
 *   BTL_POKEPARAM_TestContFlag         0x021D5BDC  thumb  ov093
 *   BTL_POKEPARAM_HasType              0x021D5814  thumb  ov093
 *   BTL_POKEPARAM_TestTurnFlag         0x021D5BB0  thumb  ov093
 *   BTL_POKEPARAM_SetTurnFlag          0x021D5FC0  thumb  ov093
 *   BTL_SERVER_FLOW_RollFlinchChance   0x021C76F4  thumb  ov093
 *   BTL_SERVER_FLOW_NotifyFlinchEvent  0x021C7780  thumb  ov093
 *   BTL_SICK_ShowIngrainRoots          0x0689C7A4  thumb  ov095
 *   BTL_EVENT_AddFactor                0x021D6F0C  thumb  ov093
 *   BTL_EVENT_RemoveFactor             0x021D7040  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeViewPos     0x021C8010  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeParam       0x021C7CF4  thumb  ov093
 *   BTL_SERVER_FLOW_GetRule            0x021C815C  thumb  ov093
 *   BTL_POKEPARAM_IsHpFull             0x021D5B48  thumb  ov093
 *   HAND_WAZA_FollowMeRedirectTarget   0x021E0BE8  thumb  ov093
 *   gFollowMeHandlers                  0x021F2D78  data   ov093  a4
 *   gHandPosHealingWishHandlers        0x0689D6A8  data   ov095  a4
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct BtlServerFlow;
struct BtlPokeParam;

/* btl_server_types.h: one entry of the action order (0x10 bytes) */
typedef struct {
    struct BtlPokeParam *pokeParam;
    u32 action;                 /* union BtlAction */
    u32 orderKey;
    u8 clientId;
    u8 done;
    u8 flag;
    u8 pad;
} BtlServerEntry;

_Static_assert(sizeof(void *) != 4 || sizeof(BtlServerEntry) == 0x10, "BtlServerEntry");

/* btl_server_flow_types.h: the fields of BtlServerFlow this function uses
 * (the DS layout: both builds have 4-byte pointers, docs/lp64.md) */
#define FLOW_NUM_ACT_ORDER(flow)    (*((u8 *)(flow) + 0x782))
#define FLOW_ACT_ORDER(flow)        ((BtlServerEntry *)((u8 *)(flow) + 0x7E0))
#define FLOW_CMD_LOCK(flow)         ((u32 *)((u8 *)(flow) + 0x1D74))

/* hand_common_types.h: a message the flow shows */
typedef struct BtlStrParam {
    u16 strId;
    u16 typeAndCount;
    u32 args[8];
} BtlStrParam;

/* hand_tokusei_types.h BtlFormChangeCmd (command 0x39) */
typedef struct {
    u32 header;
    u8 pokeId;
    u8 form;
    u8 pad06[2];
    BtlStrParam strParam;
} FormChangeCmd;

/* hand_waza_types.h: command 0x1F, set a Pokemon's ability */
typedef struct {
    u32 header;
    u16 abilityId;
    u8 pokeId;
    u8 pad07;
    u32 pad08;
    BtlStrParam message;
} SetAbilityCmd;

#define BTL_ACTION_FIGHT            1
#define BTL_VALUE_SPEED             12
#define BTL_VALUE_ABILITY           16
#define BTL_VALUE_FORM              19
#define CMD_FORM_CHANGE             0x39
#define CMD_SET_ABILITY             0x1F
#define BTL_STR_TYPE_WITH_POKE_NAME 2
#define MSG_TRANSFORMED             0xDE    /* "X transformed!" */
#define PERSONAL_ABILITY1           26
#define PRE_TURN_LINE               1425    /* (the game's source line, for its lock's log) */

#define GIMMICK_MEGA                1       /* sdk/battle_gimmick.h BW_GIMMICK_MEGA */
#define GIMMICK_Z                   2       /* BW_GIMMICK_Z */
#define GIMMICK_DYNAMAX             3       /* BW_GIMMICK_DYNAMAX */
#define GIMMICK_TERA                4       /* BW_GIMMICK_TERA */
#define CMD_CHANGE_TYPE             0x14
#define PERSONAL_TYPE1              6

/* hand_tokusei_types.h: command 0x14, set a Pokemon's types */
typedef struct {
    u32 header;
    u16 typePair;
    u8 pokeId;
    u8 showMessage;
} ChangeTypeCmd;
#define POKE_PARAM_SPARE_WORD       0x72    /* sdk/battle_gimmick.h BW_GIMMICK_SPARE_WORD */
#define DYNAMAX_TURNS               3
#define BTL_VALUE_HP                13
#define BTL_VALUE_MAX_HP            14
#define POKETYPE_FIGHTING           1
#define POKETYPE_POISON             3
#define BPP_MAX_HP(pp)              (*(u16 *)((u8 *)(pp) + 0x0E))
#define BPP_HP(pp)                  (*(u16 *)((u8 *)(pp) + 0x10))
#define WAZA_PARAM_TYPE             0
#define WAZA_PARAM_DAMAGE_TYPE      2       /* 0 a status move */

/* btl_server_flow.c: what a forced move query answers */
struct O_p11 {
    u16 h;                      /* the move that runs in place, 0 none */
    u8 b;                       /* its target position */
};

/* btl_server_types.h: the move being used (its head) */
struct BtlMoveParam {
    u16 moveId;
    u16 origMoveId;
    u16 typePair;
    u8 type;
    u8 pad07;
    u32 damageType;
};

extern u32 BTL_SERVER_FLOW_BeginHandExScope(void *scope, int callerLine);
extern void BTL_SERVER_FLOW_EndHandExScope(u32 *scope, u32 saved, int callerLine);
extern void *BTL_SERVER_FLOW_AllocCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId);
extern void BTL_SERVER_FLOW_InitMsgRecord(BtlStrParam *record, int kind, int stringId);
extern int BTL_SERVER_FLOW_PushMsgRecord(struct BtlServerFlow *flow, const BtlStrParam *msg);
extern void BTL_SERVER_FLOW_AppendMsgRecordArg(BtlStrParam *message, u32 arg);
extern void BTL_SERVER_FLOW_CommitCmdRecord(struct BtlServerFlow *flow, void *record);
extern void BTL_SERVER_FLOW_NotifyMoveEvent(struct BtlServerFlow *flow, struct BtlPokeParam *pp, u16 moveId);
extern int HAND_WAZA_AddMoveHandler(struct BtlPokeParam *pp, u16 moveId, u32 subPriority);
extern void HAND_WAZA_RemoveMoveHandlerUnlessKept(struct BtlPokeParam *pp, u16 moveId);
extern int BTL_POKEPARAM_GetValue(struct BtlPokeParam *pp, int which);
extern u8 BTL_POKEPARAM_GetPokeId(struct BtlPokeParam *pp);
extern u16 BTL_POKEPARAM_GetSpecies(struct BtlPokeParam *pp);
extern u16 BTL_POKEPARAM_GetItem(struct BtlPokeParam *pp);
extern u8 BTL_POKEPARAM_GetMoveCount(struct BtlPokeParam *pp);
extern u16 BTL_POKEPARAM_GetMoveId(struct BtlPokeParam *pp, int slot);
extern int BTL_POKEPARAM_IsFainted(struct BtlPokeParam *pp);
extern int BTL_POKEPARAM_IsTransformed(struct BtlPokeParam *pp);
extern u32 POKE_TOOL_GetPersonalParam(u16 species, u16 form, u32 field);
extern u32 WAZA_TOOL_GetParam(u32 moveId, u32 param);
extern u8 BTL_MAIN_PokeIdToClientId(u32 pokeId);
extern u16 WAZA_TOOL_GetPower(u16 moveId);
extern void BTL_EVENT_PushVarFrame(int line);
extern void BTL_EVENT_PopVarFrame(int line);
extern void BTL_EVENT_SetVarReadOnly(int key, __UINTPTR_TYPE__ value);
extern void BTL_EVENT_SetVar(int key, __UINTPTR_TYPE__ value);
extern void BTL_EVENT_SetVarOnce(int key, __UINTPTR_TYPE__ value);
extern void BTL_EVENT_SetVarRanged(int key, __UINTPTR_TYPE__ value, u32 lo, u32 hi);
extern __INTPTR_TYPE__ BTL_EVENT_GetVar(int key);
extern void BTL_EVENT_DispatchEventChecked(struct BtlServerFlow *flow, int eventId);
extern u32 BTL_CALC_MulRatio(u32 value, u32 ratio);

/* sdk/battle_gimmick.c */
extern u32 bw_gimmick_word_kind(u32 word);
extern int bw_gimmick_mega_form(u32 species, u32 form, u32 item, const u16 *moves, u32 count);
extern int bw_gimmick_used(u32 clientId, u32 kind);
extern void bw_gimmick_mark_used(u32 clientId, u32 kind);
extern u32 bw_gimmick_z_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging, u32 *power);
extern u32 bw_gimmick_z_power(u32 basePower);
extern void bw_gimmick_z_set(int pokeId, u32 zmove, u32 power);
extern int bw_gimmick_z_take(int pokeId, u32 *zmove);
extern u32 bw_gimmick_z_power_of(int pokeId, u32 move);
extern void bw_gimmick_z_turn(void);
extern int bw_gimmick_dynamaxed(int pokeId);
extern void bw_gimmick_dyn_set(int pokeId, const void *poke, u32 baseMax, u32 mult, int server);
extern void bw_gimmick_dyn_turns_set(int pokeId, u32 turns);
extern u32 bw_gimmick_max_for(u32 species, u32 form, int gmax, u32 type, int damaging);
extern u32 bw_gimmick_max_power(u32 basePower, int low);
extern void bw_gimmick_swap_active(int pokeId, u32 move, u32 power);
extern void bw_gimmick_class_set(u32 move, u32 cls);
extern int bw_gimmick_z_own(u32 zmove);
extern void bw_gimmick_flow_set(void *flow);
extern void bw_gimmick_swap_quiet_set(int pokeId, u32 move);
extern int bw_gimmick_swap_quiet(int pokeId, u32 move, int done);
extern void BTL_SERVER_CMD_Push(void *queue, u32 id, ...);
extern u8 BTL_MAIN_GetTrainerSlotOfPoke(void *main, void *side, u32 pokeId);
#define FLOW_MAIN(flow)             (*(void **)((u8 *)(flow) + 0x004))
#define FLOW_POKE_CON(flow)         (*(void **)((u8 *)(flow) + 0x008))
extern u32 bw_gimmick_tera_type(u32 species, u32 form, u32 firstType);
extern void bw_gimmick_tera_set(int pokeId, const void *poke, u32 type, u32 orig1, u32 orig2);
extern int bw_gimmick_tera(int pokeId, const void *poke, u32 *type, u32 *orig1, u32 *orig2);
extern int BTL_POKEPARAM_HasType(struct BtlPokeParam *pp, int type);
extern void BTL_POKEPARAM_GetTypes(struct BtlPokeParam *pp, u8 *type1, u8 *type2);
extern int BTL_TYPEPAIR_MakeSingle(int type);
struct PokemonParam;
extern struct PokemonParam *BTL_POKEPARAM_GetMon(struct BtlPokeParam *pp);
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, __UINTPTR_TYPE__ arg);
extern int bw_gimmick_mon_tera(u32 spare);
extern u32 bw_gimmick_dynamax_mult(u32 spare);
extern int bw_gimmick_mon_gmax(u32 spare);
extern u32 bw_gimmick_gmax_form(u32 species, u32 form);
extern void bw_gimmick_gmax_set(int pokeId, int baseForm);
extern int bw_gimmick_gmax_base(int pokeId);

/* The Pokemon's record's spare word (its Tera type, Dynamax level, Gigantamax). */
static u32 spare_of(struct BtlPokeParam *pp)
{
    return POKE_TOOL_GetPartyValue(BTL_POKEPARAM_GetMon(pp), POKE_PARAM_SPARE_WORD, 0);
}

/* sdk/mod_event_battle.c: battle.gimmick, 1 when a mod refused it */
extern int bw_mod_battle_gimmick(void *flow, void *poke, u32 kind, u32 *value, int ending);

/* eidos's own server command (stubs/ov/patch_ov093_btl_server_cmd_gimmick.c,
 * stubs/ov/patch_ov093_btl_client_gimmick.c): sub-op, Pokemon, two values, in
 * the game's layout 0x54. */
#define FLOW_CMD_QUEUE(flow)        (*(void **)((u8 *)(flow) + 0x00C))
#define GIMMICK_CMD                 0x60
#define GIMMICK_CMD_LAYOUT          0x54
#define GIMMICK_STARTED             1
#define GIMMICK_DYN_START           4
#define GIMMICK_ANIM_ARM            7       /* BW_GIMMICK_ANIM_ARM */
#define GIMMICK_ANIM_PLAY           8       /* BW_GIMMICK_ANIM_PLAY */

extern void BTL_SERVER_CMD_WriteCommand(void *queue, u32 id, int layout, int *args);

static void push_gimmick_cmd(struct BtlServerFlow *flow, u32 sub, u32 pokeId, u32 a, u32 b)
{
    int args[4];

    args[0] = (int)sub;
    args[1] = (int)pokeId;
    args[2] = (int)a;
    args[3] = (int)b;
    BTL_SERVER_CMD_WriteCommand(FLOW_CMD_QUEUE(flow), GIMMICK_CMD, GIMMICK_CMD_LAYOUT, args);
}

/* A gimmick's start animation (docs/battle-gimmicks.md, "The start
 * animation"): what the commands between the two change is shown when the
 * animation says so.  A table without an `anim` sends neither. */
extern u32 bw_gimmick_mega_anim(u32 species, u32 form, u32 item, const u16 *moves, u32 count);
extern u32 bw_gimmick_z_anim_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging);
extern u32 bw_gimmick_max_look(u32 species, u32 form, int gmax, int which);
extern u32 bw_gimmick_tera_anim(u32 species, u32 form);
extern void bw_gimmick_z_anim_set(int pokeId, u32 anim);
extern u32 bw_gimmick_z_anim(int pokeId);
#define LOOK_ANIM                   0       /* BW_GIMMICK_LOOK_ANIM */
#define LOOK_SIZE                   2       /* BW_GIMMICK_LOOK_SIZE */

/* `line`: a message of the gimmick was shown just before and stays. */
static void anim_arm(struct BtlServerFlow *flow, u32 pokeId, u32 anim, int line)
{
    if (anim != 0) {
        push_gimmick_cmd(flow, GIMMICK_ANIM_ARM, pokeId, anim, (u32)line);
    }
}

/* `size`: the size the Pokemon holds from the end of the animation on (4096ths), 0 for no change. */
static void anim_play(struct BtlServerFlow *flow, u32 pokeId, u32 anim, u32 size)
{
    if (anim != 0 || size != 0) {
        push_gimmick_cmd(flow, GIMMICK_ANIM_PLAY, pokeId, anim, size);
    }
}

/* A line that names the Pokemon (sdk/battle_gimmick.h, bw_gimmick_battle_line;
 * the game's own command 0x5B, as its BTL_SERVER_FLOW_PushNoEffectMessage);
 * none for row 0. */
extern void BTL_SERVER_CMD_PushVariable(void *queue, u8 id, ...);
extern u32 bw_gimmick_battle_line(int which);
#define GIMMICK_LINE_MEGA           0       /* BW_GIMMICK_LINE_MEGA */
#define GIMMICK_LINE_Z_POWER        1       /* BW_GIMMICK_LINE_Z_POWER */
#define GIMMICK_LINE_Z_MOVE         2       /* BW_GIMMICK_LINE_Z_MOVE */
#define GIMMICK_LINE_Z_RESET        4       /* BW_GIMMICK_LINE_Z_RESET */

static void push_poke_line(struct BtlServerFlow *flow, u32 row, u32 pokeId)
{
    if (row != 0) {
        BTL_SERVER_CMD_PushVariable(FLOW_CMD_QUEUE(flow), 0x5b, row, pokeId, 0xffff0000);
    }
}

/* The Mega form `pp` can take now, or -1, and its line's start animation. */
static int mega_form_of(struct BtlPokeParam *pp, u32 *anim)
{
    u16 moves[4];
    u32 i, count = BTL_POKEPARAM_GetMoveCount(pp);

    if (count > 4) {
        count = 4;
    }
    for (i = 0; i < count; i++) {
        moves[i] = BTL_POKEPARAM_GetMoveId(pp, (int)i);
    }
    *anim = bw_gimmick_mega_anim(BTL_POKEPARAM_GetSpecies(pp), (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM),
                                 BTL_POKEPARAM_GetItem(pp), moves, count);
    return bw_gimmick_mega_form(BTL_POKEPARAM_GetSpecies(pp), (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM),
                                BTL_POKEPARAM_GetItem(pp), moves, count);
}

static void run_mega(struct BtlServerFlow *flow, BtlServerEntry *e)
{
    struct BtlPokeParam *pp = e->pokeParam;
    u8 pokeId = BTL_POKEPARAM_GetPokeId(pp);
    u16 species = BTL_POKEPARAM_GetSpecies(pp);
    u32 ability, value, line, anim;
    int form = mega_form_of(pp, &anim);
    FormChangeCmd *fc;
    BtlStrParam words;

    if (form < 0 || bw_gimmick_used(e->clientId, GIMMICK_MEGA) || BTL_POKEPARAM_IsTransformed(pp)) {
        return;
    }
    value = (u32)form;
    if (bw_mod_battle_gimmick(flow, pp, GIMMICK_MEGA, &value, 0)) {
        return;                         /* refused: the trainer keeps it */
    }
    form = (int)(value & 0xFFu);
    anim_arm(flow, pokeId, anim, 0);
    fc = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_FORM_CHANGE, pokeId);
    fc->pokeId = pokeId;
    fc->form = (u8)form;
    line = bw_gimmick_battle_line(GIMMICK_LINE_MEGA);
    BTL_SERVER_FLOW_InitMsgRecord(&words, BTL_STR_TYPE_WITH_POKE_NAME, line != 0 ? line : MSG_TRANSFORMED);
    BTL_SERVER_FLOW_AppendMsgRecordArg(&words, pokeId);
    if (line != 0) {
        BTL_SERVER_FLOW_AppendMsgRecordArg(&words, pokeId);     /* (its species' name) */
    }
    if (anim == 0) {
        fc->strParam = words;           /* (with an animation the line comes after it) */
    }
    BTL_SERVER_FLOW_CommitCmdRecord(flow, fc);
    if ((int)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM) != form) {
        if (anim != 0) {
            push_gimmick_cmd(flow, GIMMICK_ANIM_PLAY, pokeId, 0, 0);    /* nothing plays */
        }
        return;                         /* the form change did not happen (mon.form refused it) */
    }
    if (anim != 0) {
        anim_play(flow, pokeId, anim, 0);
        BTL_SERVER_FLOW_PushMsgRecord(flow, &words);
    }
    bw_gimmick_mark_used(e->clientId, GIMMICK_MEGA);
    push_gimmick_cmd(flow, GIMMICK_STARTED, pokeId, GIMMICK_MEGA, 0);
    ability = POKE_TOOL_GetPersonalParam(species, (u16)form, PERSONAL_ABILITY1);
    if (ability != 0 && ability != (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_ABILITY)) {
        SetAbilityCmd *sa = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_SET_ABILITY, pokeId);

        sa->pokeId = pokeId;
        sa->abilityId = (u16)ability;
        BTL_SERVER_FLOW_CommitCmdRecord(flow, sa);
    }
}

static void run_z(struct BtlServerFlow *flow, BtlServerEntry *e)
{
    struct BtlPokeParam *pp = e->pokeParam;
    u8 pokeId = BTL_POKEPARAM_GetPokeId(pp);
    u32 move = (e->action >> 7) & 0xFFFFu, power, zmove, value;

    if (bw_gimmick_used(e->clientId, GIMMICK_Z) || BTL_POKEPARAM_IsTransformed(pp)) {
        return;
    }
    zmove = bw_gimmick_z_for(BTL_POKEPARAM_GetSpecies(pp), (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM),
                             BTL_POKEPARAM_GetItem(pp), move, WAZA_TOOL_GetParam(move, WAZA_PARAM_TYPE),
                             WAZA_TOOL_GetParam(move, WAZA_PARAM_DAMAGE_TYPE) != 0, &power);
    if (zmove == 0) {
        return;
    }
    value = zmove;
    if (bw_mod_battle_gimmick(flow, pp, GIMMICK_Z, &value, 0) || value == 0) {
        return;                         /* refused: the trainer keeps it */
    }
    if (power == 0) {
        power = bw_gimmick_z_power(WAZA_TOOL_GetPower(move));
    }
    bw_gimmick_z_set(pokeId, value, power);
    bw_gimmick_z_anim_set(pokeId, bw_gimmick_z_anim_for(BTL_POKEPARAM_GetSpecies(pp),
                                                        (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM),
                                                        BTL_POKEPARAM_GetItem(pp), move,
                                                        WAZA_TOOL_GetParam(move, WAZA_PARAM_TYPE),
                                                        WAZA_TOOL_GetParam(move, WAZA_PARAM_DAMAGE_TYPE) != 0));
}

/* hand_common_types.h HandExCureSick (command 11): cure a condition of the
 * listed Pokemon */
typedef struct {
    u32 header;
    u32 sickKind;
    u8 pokeIds[12];
    u8 pokeCount;
    u8 suppressMessage;
    u8 pad16[2];
    BtlStrParam message;
} CureSickCmd;

#define CMD_CURE_SICK               11
#define BTL_SICK_TORMENT            0x0C
#define BTL_SICK_ENCORE             0x17
#define BTL_SICK_CHOICE_LOCK        0x1B

extern int BTL_POKEPARAM_HasSick(struct BtlPokeParam *pp, int sick);

/* A condition of the Pokemon ends with no line (the game's own record, as
 * a Choice item's lock ends when its holder leaves). */
static void end_sick(struct BtlServerFlow *flow, struct BtlPokeParam *pp, u8 pokeId, u32 sick)
{
    CureSickCmd *c;

    if (!BTL_POKEPARAM_HasSick(pp, (int)sick)) {
        return;
    }
    c = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_CURE_SICK, pokeId);
    c->sickKind = sick;
    c->pokeIds[0] = pokeId;
    c->pokeCount = 1;
    c->suppressMessage = 1;
    BTL_SERVER_FLOW_CommitCmdRecord(flow, c);
}

static void run_dynamax(struct BtlServerFlow *flow, BtlServerEntry *e)
{
    struct BtlPokeParam *pp = e->pokeParam;
    u8 pokeId = BTL_POKEPARAM_GetPokeId(pp);
    u32 value = 0, base, hp, max, scaled, mult = bw_gimmick_dynamax_mult(spare_of(pp)), gform;
    int form = BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM);
    u16 species = BTL_POKEPARAM_GetSpecies(pp);
    u32 anim, size;

    if (bw_gimmick_used(e->clientId, GIMMICK_DYNAMAX) || BTL_POKEPARAM_IsTransformed(pp) ||
        bw_gimmick_dynamaxed(pokeId)) {
        return;
    }
    if (bw_mod_battle_gimmick(flow, pp, GIMMICK_DYNAMAX, &value, 0)) {
        return;                         /* refused: the trainer keeps it */
    }
    bw_gimmick_mark_used(e->clientId, GIMMICK_DYNAMAX);
    base = (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_MAX_HP);
    hp = (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_HP);
    max = base * mult / 4096u;
    scaled = hp * mult / 4096u;
    if (hp != 0 && scaled == 0) {
        scaled = 1;
    }
    BPP_MAX_HP(pp) = (u16)max;
    BPP_HP(pp) = (u16)scaled;
    bw_gimmick_dyn_set(pokeId, pp, base, mult, 1);
    bw_gimmick_dyn_turns_set(pokeId, DYNAMAX_TURNS);
    gform = bw_gimmick_mon_gmax(spare_of(pp)) ? bw_gimmick_gmax_form(species, (u32)form) : 0;
    anim = bw_gimmick_max_look(species, (u32)form, gform != 0, LOOK_ANIM);
    size = bw_gimmick_max_look(species, (u32)form, gform != 0, LOOK_SIZE);
    push_gimmick_cmd(flow, GIMMICK_STARTED, pokeId, GIMMICK_DYNAMAX, 0);
    anim_arm(flow, pokeId, anim, 0);
    /* (the ratio, not the max HP: a client that worked the ratio out of the
     * rounded max HP got another one, 6328 for 6348, and a max HP one point
     * off the server's after its next reload) */
    push_gimmick_cmd(flow, GIMMICK_DYN_START, pokeId, mult, scaled);
    /* a Dynamaxed Pokemon picks any of its moves: its Choice item does not
     * hold it, and an Encore or a Torment on it ends */
    end_sick(flow, pp, pokeId, BTL_SICK_CHOICE_LOCK);
    end_sick(flow, pp, pokeId, BTL_SICK_ENCORE);
    end_sick(flow, pp, pokeId, BTL_SICK_TORMENT);
    if (gform != 0 && (int)gform != form) {
        /* Gigantamax: its form (back when the Dynamax ends) and its G-Max Moves */
        FormChangeCmd *fc = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_FORM_CHANGE, pokeId);

        fc->pokeId = pokeId;
        fc->form = (u8)gform;
        BTL_SERVER_FLOW_CommitCmdRecord(flow, fc);
        if (BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM) == (int)gform) {
            bw_gimmick_gmax_set(pokeId, form);
        }
    }
    anim_play(flow, pokeId, anim, size);
}

static void run_tera(struct BtlServerFlow *flow, BtlServerEntry *e)
{
    struct BtlPokeParam *pp = e->pokeParam;
    u8 pokeId = BTL_POKEPARAM_GetPokeId(pp), t1, t2;
    u16 species = BTL_POKEPARAM_GetSpecies(pp);
    u32 form = (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM), value;
    ChangeTypeCmd *ct;

    if (bw_gimmick_used(e->clientId, GIMMICK_TERA) || BTL_POKEPARAM_IsTransformed(pp) ||
        bw_gimmick_tera(pokeId, pp, 0, 0, 0)) {
        return;
    }
    value = bw_gimmick_mon_tera(spare_of(pp)) >= 0
                ? (u32)bw_gimmick_mon_tera(spare_of(pp))
                : bw_gimmick_tera_type(species, form, POKE_TOOL_GetPersonalParam(species, (u16)form, PERSONAL_TYPE1));
    if (bw_mod_battle_gimmick(flow, pp, GIMMICK_TERA, &value, 0)) {
        return;                         /* refused: the trainer keeps it */
    }
    bw_gimmick_mark_used(e->clientId, GIMMICK_TERA);
    BTL_POKEPARAM_GetTypes(pp, &t1, &t2);
    bw_gimmick_tera_set(pokeId, pp, value, t1, t2);
    anim_arm(flow, pokeId, bw_gimmick_tera_anim(species, form), 0);
    /* (the clients note the types before the command changes them) */
    push_gimmick_cmd(flow, GIMMICK_STARTED, pokeId, GIMMICK_TERA, value);
    anim_play(flow, pokeId, bw_gimmick_tera_anim(species, form), 0);
    ct = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_CHANGE_TYPE, pokeId);
    ct->typePair = (u16)BTL_TYPEPAIR_MakeSingle((int)value);
    ct->pokeId = pokeId;
    BTL_SERVER_FLOW_CommitCmdRecord(flow, ct);
}

/* The turn's move actions with a gimmick, fastest first (a tie keeps the
 * action order), each run once. */
static void gimmick_step(struct BtlServerFlow *flow)
{
    BtlServerEntry *order = FLOW_ACT_ORDER(flow);
    u32 n = FLOW_NUM_ACT_ORDER(flow), i, j, count = 0;
    u8 pick[8];
    int speed[8];

    bw_gimmick_z_turn();
    bw_gimmick_flow_set(flow);
    for (i = 0; i < n && count < 8; i++) {
        if ((order[i].action & 15u) == BTL_ACTION_FIGHT && bw_gimmick_word_kind(order[i].action) != 0 &&
            !BTL_POKEPARAM_IsFainted(order[i].pokeParam)) {
            int s = BTL_POKEPARAM_GetValue(order[i].pokeParam, BTL_VALUE_SPEED);

            for (j = count; j > 0 && speed[j - 1] < s; j--) {
                pick[j] = pick[j - 1];
                speed[j] = speed[j - 1];
            }
            pick[j] = (u8)i;
            speed[j] = s;
            count++;
        }
    }
    for (i = 0; i < count; i++) {
        BtlServerEntry *e = &order[pick[i]];

        switch (bw_gimmick_word_kind(e->action)) {
        case GIMMICK_MEGA:
            run_mega(flow, e);
            break;
        case GIMMICK_Z:
            run_z(flow, e);
            break;
        case GIMMICK_DYNAMAX:
            run_dynamax(flow, e);
            break;
        case GIMMICK_TERA:
            run_tera(flow, e);
            break;
        default:
            break;
        }
    }
}

void BTL_SERVER_FLOW_ProcPreTurnMoveCheck(struct BtlServerFlow *flow)
{
    u32 lk = BTL_SERVER_FLOW_BeginHandExScope(FLOW_CMD_LOCK(flow), PRE_TURN_LINE);
    BtlServerEntry *order = FLOW_ACT_ORDER(flow);
    u32 i;

    gimmick_step(flow);
    for (i = 0; i < FLOW_NUM_ACT_ORDER(flow); i++) {
        BtlServerEntry *e = &order[i];
        u16 id = (e->action & 15u) == BTL_ACTION_FIGHT ? (u16)((e->action >> 7) & 0xFFFFu) : 0;

        if (id != 0) {
            struct BtlPokeParam *a = e->pokeParam;

            if (HAND_WAZA_AddMoveHandler(a, id, (u32)BTL_POKEPARAM_GetValue(a, BTL_VALUE_SPEED))) {
                BTL_SERVER_FLOW_NotifyMoveEvent(flow, a, id);
                HAND_WAZA_RemoveMoveHandlerUnlessKept(a, id);
            }
        }
    }
    BTL_SERVER_FLOW_EndHandExScope(FLOW_CMD_LOCK(flow), lk, PRE_TURN_LINE);
}

/* hand_common_types.h: the game's records a Z-Power effect uses */
typedef struct {
    u32 header;
    u32 rankKind;
    u32 serialNumber;
    signed char volume;
    u8 fromMove;
    u8 showMessage;
    u8 targetCount;
    u8 targets[8];
    BtlStrParam message;
} RankCmd;                              /* 14: stat stages change */

typedef struct {
    u32 header;
    u8 pokeId;
} RestoreRanksCmd;                      /* 0x12: lowered stat stages go back to normal (White Herb) */

typedef struct {
    u32 header;
    int contFlag;
    u8 pokeId;
} SetContFlagCmd;                       /* 0x17: a lasting flag (Focus Energy) */

typedef struct {
    u32 header;
    BtlStrParam message;
} MessageCmd;                           /* 4: a line */

typedef struct {
    u32 header;
    u16 amount;
    u8 pokeId;
    u8 pad07;
    BtlStrParam message;
} RecoverHpCmd;                         /* 5: HP restored, then a line */

#define CMD_MESSAGE                 4
#define CMD_RECOVER_HP              5
#define CMD_RANK_EFFECT             14
#define CMD_RESTORE_RANKS           0x12
#define CMD_SET_CONT_FLAG           0x17
#define BTL_CONT_FLAG_CRITICAL_UP   9
#define MSG_GETTING_PUMPED          0x411   /* "X is getting pumped!" */
#define MSG_HP_RESTORED             0x183   /* "X's HP was restored." */
#define POKETYPE_GHOST              7
#define Z_POWER_LINE                11330   /* (a line number for the lock's log) */

extern int BTL_POKEPARAM_TestContFlag(struct BtlPokeParam *pp, int flag);
extern int bw_gimmick_z_effect(u32 move, u32 *stat, u32 *stages);

static void z_rank(struct BtlServerFlow *flow, u8 pokeId, u32 stat, u32 stages)
{
    RankCmd *r = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_RANK_EFFECT, pokeId);

    r->rankKind = stat;
    r->volume = (signed char)stages;
    r->showMessage = 1;
    r->targetCount = 1;
    r->targets[0] = pokeId;
    r->fromMove = 0;                    /* (0: the game's own "X's Attack rose!" line is shown) */
    BTL_SERVER_FLOW_CommitCmdRecord(flow, r);
}

static void z_heal(struct BtlServerFlow *flow, struct BtlPokeParam *poke, u8 pokeId)
{
    int max = BTL_POKEPARAM_GetValue(poke, BTL_VALUE_MAX_HP), hp = BTL_POKEPARAM_GetValue(poke, BTL_VALUE_HP);
    RecoverHpCmd *h;

    if (hp >= max) {
        return;
    }
    h = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_RECOVER_HP, pokeId);
    h->pokeId = pokeId;
    h->amount = (u16)(max - hp);
    BTL_SERVER_FLOW_InitMsgRecord(&h->message, BTL_STR_TYPE_WITH_POKE_NAME, MSG_HP_RESTORED);
    BTL_SERVER_FLOW_AppendMsgRecordArg(&h->message, pokeId);
    BTL_SERVER_FLOW_CommitCmdRecord(flow, h);
}

/* btl_event.h: a handler of an event factor (an event's number and its function) */
struct BtlEventFactor;
typedef struct {
    int eventId;
    void (*handler)(struct BtlEventFactor *factor, void *context, u8 ownerId, void *work);
} BtlEventHandler;

#define BTL_EVENT_TYPE_WAZA         0
#define BTL_EVENT_TYPE_POS_EFFECT   1
#define BTL_EVAR_POKE_ID            2
#define BTL_RULE_DOUBLE             1
#define BTL_RULE_TRIPLE             2
#define MOVE_FOLLOW_ME              266
#define MSG_CENTER_OF_ATTENTION     0x29e   /* "X became the center of attention!" */
#define Z_NEXT_KEY                  0x60    /* the position effect's key (the game's own are 0 to 4) */

extern struct BtlEventFactor *BTL_EVENT_AddFactor(int factorType, u32 key, int priority, u32 subPriority, u8 ownerId,
                                                  const BtlEventHandler *handlers, u16 handlerCount);
extern void BTL_EVENT_RemoveFactor(struct BtlEventFactor *factor);
extern u8 BTL_SERVER_FLOW_GetPokeViewPos(struct BtlServerFlow *flow, int pokeId);
extern int BTL_SERVER_FLOW_GetRule(struct BtlServerFlow *flow);
extern int BTL_POKEPARAM_IsHpFull(struct BtlPokeParam *pp);
extern struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, int pokeId);
/* (the game's own prototype, so the 64-bit build sees one signature: never called from here, only compared
 * with the table's entry) */
extern void HAND_WAZA_FollowMeRedirectTarget(struct BtlEventFactor *factor, struct BtlServerFlow *flow, int pokeId);
/* hand_waza.c, Follow Me: the move's check, its line, the redirection of a foe's move, the removal at the turn's end */
extern const BtlEventHandler gFollowMeHandlers[4];
/* ov095 hand_pos.c, Healing Wish's place: a Pokemon comes in, and comes in after a faint */
extern const BtlEventHandler gHandPosHealingWishHandlers[2];

/* BW_Z_HEAL_NEXT's place: the Pokemon that comes into it gets its HP back in full (its status stays, where
 * Healing Wish cures it too), and the place is free again. */
static void z_next_on_enter(struct BtlEventFactor *factor, void *context, u8 position, void *work)
{
    struct BtlServerFlow *flow = (struct BtlServerFlow *)context;
    u8 id = (u8)BTL_EVENT_GetVar(BTL_EVAR_POKE_ID);

    (void)work;
    if (position == BTL_SERVER_FLOW_GetPokeViewPos(flow, id)) {
        struct BtlPokeParam *in = BTL_SERVER_FLOW_GetPokeParam(flow, id);

        if (!BTL_POKEPARAM_IsHpFull(in)) {
            z_heal(flow, in, id);
        }
        BTL_EVENT_RemoveFactor(factor);
    }
}

/* The Z-Power effect of the status move `move` on its user, before the
 * move itself runs (sdk/battle_gimmick.h BW_Z_*).  The lines are the
 * game's own for each change. */
static void z_power_effect(struct BtlServerFlow *flow, struct BtlPokeParam *poke, u32 move)
{
    u8 pokeId = BTL_POKEPARAM_GetPokeId(poke);
    u32 stat, stages, s, lk;
    int effect = bw_gimmick_z_effect(move, &stat, &stages);

    if (effect == 8) {                  /* BW_Z_CURSE */
        effect = BTL_POKEPARAM_HasType(poke, POKETYPE_GHOST) ? 5 : 1;
        stat = 1;
        stages = 1;
    }
    lk = BTL_SERVER_FLOW_BeginHandExScope(FLOW_CMD_LOCK(flow), Z_POWER_LINE);
    switch (effect) {
    case 1:                             /* BW_Z_BOOST */
        z_rank(flow, pokeId, stat, stages);
        break;
    case 2:                             /* BW_Z_ALL */
        for (s = 1; s <= 5u; s++) {
            z_rank(flow, pokeId, s, 1);
        }
        break;
    case 3:                             /* BW_Z_CRIT */
        if (!BTL_POKEPARAM_TestContFlag(poke, BTL_CONT_FLAG_CRITICAL_UP)) {
            SetContFlagCmd *f = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_SET_CONT_FLAG, pokeId);
            MessageCmd *m;

            f->pokeId = pokeId;
            f->contFlag = BTL_CONT_FLAG_CRITICAL_UP;
            BTL_SERVER_FLOW_CommitCmdRecord(flow, f);
            m = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_MESSAGE, pokeId);
            BTL_SERVER_FLOW_InitMsgRecord(&m->message, BTL_STR_TYPE_WITH_POKE_NAME, MSG_GETTING_PUMPED);
            BTL_SERVER_FLOW_AppendMsgRecordArg(&m->message, pokeId);
            BTL_SERVER_FLOW_CommitCmdRecord(flow, m);
        }
        break;
    case 4: {                           /* BW_Z_RESET */
        RestoreRanksCmd *r = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_RESTORE_RANKS, pokeId);

        r->pokeId = pokeId;
        BTL_SERVER_FLOW_CommitCmdRecord(flow, r);
        push_poke_line(flow, bw_gimmick_battle_line(GIMMICK_LINE_Z_RESET), pokeId);
        break;
    }
    case 5:                             /* BW_Z_HEAL */
        z_heal(flow, poke, pokeId);
        break;
    case 6: {                           /* BW_Z_HEAL_NEXT */
        /* a place effect as Healing Wish's, on the game's two events for a Pokemon coming in (taken from its
         * table), with this file's handler: it waits at the user's place for the next Pokemon */
        static BtlEventHandler next[2];

        next[0].eventId = gHandPosHealingWishHandlers[0].eventId;
        next[0].handler = z_next_on_enter;
        next[1].eventId = gHandPosHealingWishHandlers[1].eventId;
        next[1].handler = z_next_on_enter;
        (void)BTL_EVENT_AddFactor(BTL_EVENT_TYPE_POS_EFFECT, Z_NEXT_KEY, 1, 0, BTL_SERVER_FLOW_GetPokeViewPos(flow, pokeId),
                                  next, 2);
        break;
    }
    case 7: {                           /* BW_Z_CENTER */
        /* Follow Me's hold on the foes' moves for this turn: the last two handlers of the move's own table (the
         * redirection, and the removal at the turn's end), under Follow Me's key.  Only where Follow Me works
         * (a double or triple battle), and only while the table is laid out as read (its third entry is the
         * redirection). */
        int rule = BTL_SERVER_FLOW_GetRule(flow);

        if ((rule == BTL_RULE_DOUBLE || rule == BTL_RULE_TRIPLE)
            && (void (*)(struct BtlEventFactor *, struct BtlServerFlow *, int))gFollowMeHandlers[2].handler
               == HAND_WAZA_FollowMeRedirectTarget
            && BTL_EVENT_AddFactor(BTL_EVENT_TYPE_WAZA, MOVE_FOLLOW_ME, 0, (u32)BTL_POKEPARAM_GetValue(poke, BTL_VALUE_SPEED),
                                   pokeId, &gFollowMeHandlers[2], 2) != 0) {
            MessageCmd *m = BTL_SERVER_FLOW_AllocCmdRecord(flow, CMD_MESSAGE, pokeId);

            BTL_SERVER_FLOW_InitMsgRecord(&m->message, BTL_STR_TYPE_WITH_POKE_NAME, MSG_CENTER_OF_ATTENTION);
            BTL_SERVER_FLOW_AppendMsgRecordArg(&m->message, pokeId);
            BTL_SERVER_FLOW_CommitCmdRecord(flow, m);
        }
        break;
    }
    }
    BTL_SERVER_FLOW_EndHandExScope(FLOW_CMD_LOCK(flow), lk, Z_POWER_LINE);
}

/* The game's question whether another move runs in place of the one chosen
 * (Metronome, Sleep Talk, Assist answer it): a Z-Move noted this turn
 * answers first. */
int BTL_SERVER_FLOW_QueryForcedMoveEvent(struct BtlServerFlow *flow, struct BtlPokeParam *poke, u32 unused,
                                         u32 slot, struct O_p11 *result)
{
    int line = 11327, t;
    u32 zmove;

    bw_gimmick_class_set(0, 0);
    if (bw_gimmick_dynamaxed(BTL_POKEPARAM_GetPokeId(poke))) {
        /* a Pokemon in Dynamax: the Max Move of the move chosen's type, or the guard */
        u32 type = WAZA_TOOL_GetParam(unused, WAZA_PARAM_TYPE);
        int damaging = WAZA_TOOL_GetParam(unused, WAZA_PARAM_DAMAGE_TYPE) != 0;
        int gmax = bw_gimmick_gmax_base(BTL_POKEPARAM_GetPokeId(poke)) >= 0;
        u32 max = bw_gimmick_max_for(BTL_POKEPARAM_GetSpecies(poke), (u32)BTL_POKEPARAM_GetValue(poke, BTL_VALUE_FORM),
                                     gmax, type, damaging);

        if (max != 0) {
            bw_gimmick_class_set(max, damaging ? (u32)WAZA_TOOL_GetParam(unused, WAZA_PARAM_DAMAGE_TYPE) : 0u);
            bw_gimmick_swap_quiet_set(BTL_POKEPARAM_GetPokeId(poke), unused);
            bw_gimmick_swap_active(BTL_POKEPARAM_GetPokeId(poke), max,
                                   damaging ? bw_gimmick_max_power(WAZA_TOOL_GetPower((u16)unused),
                                                                   type == POKETYPE_FIGHTING || type == POKETYPE_POISON)
                                            : 0);
            result->h = (u16)max;
            result->b = (u8)slot;
            return 1;
        }
    }
    if (bw_gimmick_z_take(BTL_POKEPARAM_GetPokeId(poke), &zmove)) {
        /* used once it runs: a Pokemon that cannot move this turn keeps it */
        bw_gimmick_mark_used(BTL_MAIN_PokeIdToClientId(BTL_POKEPARAM_GetPokeId(poke)), GIMMICK_Z);
        push_gimmick_cmd(flow, GIMMICK_STARTED, BTL_POKEPARAM_GetPokeId(poke), GIMMICK_Z, 0);
        push_poke_line(flow, bw_gimmick_battle_line(GIMMICK_LINE_Z_POWER), BTL_POKEPARAM_GetPokeId(poke));
        anim_arm(flow, BTL_POKEPARAM_GetPokeId(poke), bw_gimmick_z_anim(BTL_POKEPARAM_GetPokeId(poke)), 1);
        anim_play(flow, BTL_POKEPARAM_GetPokeId(poke), bw_gimmick_z_anim(BTL_POKEPARAM_GetPokeId(poke)), 0);
        if (zmove != unused) {
            push_poke_line(flow, bw_gimmick_battle_line(GIMMICK_LINE_Z_MOVE), BTL_POKEPARAM_GetPokeId(poke));
            if (!bw_gimmick_z_own(zmove)) {
                bw_gimmick_class_set(zmove, (u32)WAZA_TOOL_GetParam(unused, WAZA_PARAM_DAMAGE_TYPE));
            }
            bw_gimmick_swap_quiet_set(BTL_POKEPARAM_GetPokeId(poke), unused);
            result->h = (u16)zmove;
            result->b = (u8)slot;
            return 1;
        }
        /* a status move: its Z-Power effect, then the move itself (the game's
         * question below: a Z-Sleep Talk still calls a move) */
        z_power_effect(flow, poke, unused);
    }
    BTL_EVENT_PushVarFrame(line);
    BTL_EVENT_SetVarReadOnly(2, BTL_POKEPARAM_GetPokeId(poke));
    BTL_EVENT_SetVarReadOnly(0xE, slot);
    BTL_EVENT_SetVar(0x12, 0);
    BTL_EVENT_SetVar(0xD, 6);
    BTL_EVENT_SetVarOnce(0x41, 0);
    BTL_EVENT_DispatchEventChecked(flow, 0x18);
    result->h = (u16)BTL_EVENT_GetVar(0x12);
    result->b = (u8)BTL_EVENT_GetVar(0xD);
    t = (int)BTL_EVENT_GetVar(0x41);
    BTL_EVENT_PopVarFrame(line + 13);
    return t == 0;
}

/* A move's power: the game's, or a Z-Move's from its line or the base move. */
u16 BTL_SERVER_FLOW_CalcMovePower(struct BtlServerFlow *flow, struct BtlPokeParam *attacker,
                                  struct BtlPokeParam *defender, const struct BtlMoveParam *moveParam)
{
    u32 t = WAZA_TOOL_GetPower(moveParam->moveId), z;
    u16 x;
    u32 y;

    z = bw_gimmick_z_power_of(BTL_POKEPARAM_GetPokeId(attacker), moveParam->moveId);
    if (z != 0) {
        t = z;
    }
    BTL_EVENT_PushVarFrame(12487);
    BTL_EVENT_SetVarReadOnly(3, BTL_POKEPARAM_GetPokeId(attacker));
    BTL_EVENT_SetVarReadOnly(4, BTL_POKEPARAM_GetPokeId(defender));
    BTL_EVENT_SetVarReadOnly(0x12, moveParam->moveId);
    BTL_EVENT_SetVarReadOnly(0x16, moveParam->type);
    BTL_EVENT_SetVarReadOnly(0x1a, moveParam->damageType);
    BTL_EVENT_SetVarOnce(0x30, t);
    BTL_EVENT_DispatchEventChecked(flow, 0x37);
    BTL_EVENT_SetVarRanged(0x31, 0x1000, 0x29, 0x200000);
    BTL_EVENT_DispatchEventChecked(flow, 0x38);
    x = (u16)BTL_EVENT_GetVar(0x30);
    y = (u32)BTL_EVENT_GetVar(0x31);
    BTL_EVENT_PopVarFrame(12500);
    return (u16)BTL_CALC_MulRatio(x, y);
}

/* The same-type bonus (1.5 times, 0x1800): a Pokemon after Terastallization
 * keeps it for its old types too, and a move of its Tera type that was one
 * of them gets twice (0x2000). */
int BTL_SERVER_FLOW_CalcTypeMatchMultiplier(struct BtlServerFlow *flow, struct BtlPokeParam *poke, int moveType)
{
    int f = BTL_POKEPARAM_HasType(poke, moveType);
    u32 v = 0x1000, tera, o1, o2;
    int x, r, twice = 0;

    if (bw_gimmick_tera(BTL_POKEPARAM_GetPokeId(poke), poke, &tera, &o1, &o2)) {
        int old = (u32)moveType == o1 || (u32)moveType == o2;

        f = f || old;
        twice = old && (u32)moveType == tera;
    }
    BTL_EVENT_PushVarFrame(12664);
    BTL_EVENT_SetVarReadOnly(2, BTL_POKEPARAM_GetPokeId(poke));
    BTL_EVENT_SetVarOnce(0x51, (__UINTPTR_TYPE__)f);
    BTL_EVENT_DispatchEventChecked(flow, 0x40);
    x = (int)BTL_EVENT_GetVar(0x51);
    if (x != 0) {
        v = twice ? 0x2000 : 0x1800;
    }
    BTL_EVENT_SetVarReadOnly(0x44, (__UINTPTR_TYPE__)x);
    BTL_EVENT_SetVar(0x35, v);
    BTL_EVENT_DispatchEventChecked(flow, 0x41);
    r = (int)BTL_EVENT_GetVar(0x35);
    BTL_EVENT_PopVarFrame(12681);
    return r;
}

/* "X used <move>!" and the move's own start: the game's, except for the move
 * chosen when a Z-Move or Max Move runs in its place (the game's forced-move
 * path announces and plays the first move, as for Metronome). */
void BTL_SERVER_FLOW_PushPokeCmd59(struct BtlServerFlow *flow, struct BtlPokeParam *poke, int effectId)
{
    if (bw_gimmick_swap_quiet(BTL_POKEPARAM_GetPokeId(poke), (u32)effectId, 0)) {
        return;
    }
    BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), 0x59, BTL_POKEPARAM_GetPokeId(poke), effectId);
}

void BTL_SERVER_FLOW_PushMoveExecCmd(struct BtlServerFlow *flow, struct BtlPokeParam *pokeParam, int moveId,
                                     int selection)
{
    int n;

    if (bw_gimmick_swap_quiet(BTL_POKEPARAM_GetPokeId(pokeParam), (u32)moveId, 1)) {
        return;
    }
    n = BTL_MAIN_GetTrainerSlotOfPoke(FLOW_MAIN(flow), FLOW_POKE_CON(flow), BTL_POKEPARAM_GetPokeId(pokeParam));
    BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), 0x30, n, selection, moveId, 0);
}

/* ------------------------------------------------------------------ */
/* Dynamax's immunities                                                 */
/* ------------------------------------------------------------------ */

#define BTL_TURN_FLAG_FLINCH        4
#define BTL_TURN_FLAG_FLINCH_SURE   5       /* (set for a test: the Pokemon flinches whatever the chance) */
#define BTL_TURN_FLAG_FLINCH_DONE   6
#define BTL_EVENT_FORCE_SWITCH_CHECK 0x8b
#define BTL_EVAR_DEFENDER_ID        4
#define BTL_EVAR_FAIL_FLAG          0x41

extern int BTL_POKEPARAM_TestTurnFlag(struct BtlPokeParam *pp, int flag);
extern void BTL_POKEPARAM_SetTurnFlag(struct BtlPokeParam *pp, int flag);
extern int BTL_SERVER_FLOW_RollFlinchChance(struct BtlServerFlow *flow, struct BtlPokeParam *poke, u32 chance);
extern void BTL_SERVER_FLOW_NotifyFlinchEvent(struct BtlServerFlow *flow, struct BtlPokeParam *poke);
extern void BTL_SICK_ShowIngrainRoots(struct BtlServerFlow *flow, struct BtlPokeParam *target);

/* Whether `target` flinches (a move's chance, or a handler's: King's Rock,
 * Fake Out).  A Dynamaxed Pokemon never does; else the game's function. */
int BTL_SERVER_FLOW_RollFlinch(struct BtlServerFlow *flow, struct BtlPokeParam *target, u32 chance)
{
    if (bw_gimmick_dynamaxed(BTL_POKEPARAM_GetPokeId(target))) {
        return 0;
    }
    if (BTL_POKEPARAM_TestTurnFlag(target, BTL_TURN_FLAG_FLINCH_SURE)) {
        BTL_POKEPARAM_SetTurnFlag(target, BTL_TURN_FLAG_FLINCH_DONE);
        return 1;
    }
    if (BTL_SERVER_FLOW_RollFlinchChance(flow, target, chance)) {
        BTL_POKEPARAM_SetTurnFlag(target, BTL_TURN_FLAG_FLINCH);
        return 1;
    }
    if (chance >= 100) {
        u32 s = BTL_SERVER_FLOW_BeginHandExScope(FLOW_CMD_LOCK(flow), 7085);

        BTL_SERVER_FLOW_NotifyFlinchEvent(flow, target);
        BTL_SERVER_FLOW_EndHandExScope(FLOW_CMD_LOCK(flow), s, 7087);
    }
    return 0;
}

/* Whether something keeps `target` from being forced out (Suction Cups,
 * Ingrain).  Dynamax does, with no line of its own here: Roar and Whirlwind
 * were stopped before with the block line (ProcNoEffectChecks), and Dragon
 * Tail, Circle Throw and a Red Card show none.  Else the game's function. */
int BTL_SERVER_FLOW_QueryForceSwitchBlockedEvent(struct BtlServerFlow *flow, struct BtlPokeParam *user,
                                                 struct BtlPokeParam *target)
{
    int r;

    (void)user;
    if (bw_gimmick_dynamaxed(BTL_POKEPARAM_GetPokeId(target))) {
        return 1;
    }
    BTL_EVENT_PushVarFrame(8877);
    BTL_EVENT_SetVarOnce(BTL_EVAR_FAIL_FLAG, 0);
    BTL_EVENT_SetVarReadOnly(BTL_EVAR_DEFENDER_ID, BTL_POKEPARAM_GetPokeId(target));
    BTL_EVENT_DispatchEventChecked(flow, BTL_EVENT_FORCE_SWITCH_CHECK);
    BTL_SICK_ShowIngrainRoots(flow, target);
    r = (int)BTL_EVENT_GetVar(BTL_EVAR_FAIL_FLAG);
    BTL_EVENT_PopVarFrame(8883);
    return r;
}
