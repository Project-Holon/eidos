/*
 * patches: src/game/ov093/btl_client.c BTL_CLIENT_FindCommandStepFn
 *
 * A test switch: the player's side chosen by the trainer AI
 * (EIDOS_DEBUG_AUTO_PLAYER=1, docs/test-switches.md), so a battle plays
 * itself from start to end (a recording, an AI against an AI).
 *
 * BTL_CLIENT_FindCommandStepFn gives the step function a client runs for a
 * server command, by the client's kind (0 the player, 1 a trainer's AI, 2 a
 * recording).  The player's and the AI's functions are the same for every
 * command that shows something (they do nothing for a client with no view);
 * they differ for the commands that ask for a choice: the player's opens
 * the menus, the AI's chooses.  With the switch on, the player's client
 * takes the AI's function where the two differ, and keeps its own
 * everywhere else, so the battle is shown as always.
 *
 * A turn's action is chosen here and now (BTL_CLIENT_StepAutoChooseActions,
 * run to its end).  When the AI chose a move in a single battle, the menus
 * still open (the player's own function) and the interface picks that move
 * in them (engine/ui/recipe_battle.c reads bw_ui_battle_auto_move), so the
 * choice is seen being made.  Any other choice (a switch, an item) is left
 * to the AI's own function.
 *
 * The AI's functions need the client's script machine (TR_AI_Create, which
 * a trainer's client makes when it is created); the player's client gets
 * one here at its first choice, with the opponent's AI flags.
 * BTL_CLIENT_Delete frees it with the client.
 *
 * Battle gimmicks (docs/battle-gimmicks.md, sdk/battle_gimmick.h): the turn's
 * choice step is given wrapped, and when it ends (its action words are
 * about to be sent) each move action gets the gimmick its Pokemon uses: the
 * player's from the move screen (or the test switch EIDOS_DEBUG_GIMMICK), a
 * trainer's at the first chance, of the kinds its member's trainer_mons.txt
 * line allows (a member with no `gimmicks` key uses none).  A remote client's words are its
 * own.  With no gimmick the words are as the step left them.
 *
 * symbols:
 *   gBtlClientCommandTable            0x021EFFEC  data   ov093  a4
 *   BTL_CLIENT_StepAutoChooseActions  0x021D0770  thumb  ov093
 *   BTL_MAIN_GetTrainerAiFlags        0x021B9FBC  thumb  ov093
 *   BTL_MAIN_GetServerFlow            0x021BA820  thumb  ov093
 *   TR_AI_Create                      0x02187F00  thumb  ov096
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct BtlMain;
struct BtlServerFlow;
typedef struct BtlClient BtlClient;
typedef int (*BtlClientStepFn)(BtlClient *client, int *state);

/* btl_client.c's own record of a command */
typedef struct {
    u8 id;
    u8 flag;
    u16 pad;
    BtlClientStepFn callbacks[3];
} BtlCommandEntry;

extern const BtlCommandEntry gBtlClientCommandTable[15];

extern int BTL_CLIENT_StepAutoChooseActions(BtlClient *client, u32 *state);
extern int BTL_MAIN_GetTrainerAiFlags(struct BtlMain *main, int slot);
extern struct BtlServerFlow *BTL_MAIN_GetServerFlow(struct BtlMain *main);
extern void *TR_AI_Create(struct BtlMain *battleMain, struct BtlServerFlow *serverFlow, void *sideTable,
                          u32 scriptMask, u16 heapId);

/* sdk/ui_text.c */
extern int bw_ui_battle_auto(void);
extern void bw_ui_battle_auto_set(int move);

/* sdk/battle_gimmick.c */
extern u32 bw_gimmick_word_set(u32 word, u32 kind);
extern int bw_gimmick_mega_form(u32 species, u32 form, u32 item, const u16 *moves, u32 count);
extern u32 bw_gimmick_z_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging, u32 *power);
extern int bw_gimmick_dynamax_on(void);
extern int bw_gimmick_tera_on(void);
extern int bw_gimmick_mon_allows(u32 spare, u32 kind);
struct PokemonParam;
struct BtlPokeParam;
extern struct PokemonParam *BTL_POKEPARAM_GetMon(struct BtlPokeParam *pp);
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, __UINTPTR_TYPE__ arg);
#define POKE_PARAM_SPARE_WORD 0x72      /* sdk/battle_gimmick.h BW_GIMMICK_SPARE_WORD */
extern u32 BTL_MAIN_GetCompetitor(struct BtlMain *main);
extern u32 WAZA_TOOL_GetParam(u32 move, u32 param);
extern int bw_gimmick_sent(u32 clientId, u32 kind);
extern int bw_gimmick_used(u32 clientId, u32 kind);
extern u32 bw_gimmick_debug_player(void);
extern u32 bw_gimmick_ui(int pokeId);
extern void bw_gimmick_ui_clear(void);

struct BtlSide;
struct BtlPokeParam;
extern struct BtlPokeParam *BTL_SIDE_GetClientPokeParam(struct BtlSide *side, u32 clientId, u32 slot);
extern int BTL_POKEPARAM_GetValue(struct BtlPokeParam *pp, int which);
extern u16 BTL_POKEPARAM_GetSpecies(struct BtlPokeParam *pp);
extern u16 BTL_POKEPARAM_GetItem(struct BtlPokeParam *pp);
extern u8 BTL_POKEPARAM_GetMoveCount(struct BtlPokeParam *pp);
extern u16 BTL_POKEPARAM_GetMoveId(struct BtlPokeParam *pp, int slot);
extern int BTL_POKEPARAM_IsTransformed(struct BtlPokeParam *pp);
extern u8 BTL_POKEPARAM_GetPokeId(struct BtlPokeParam *pp);

/* BtlClient (ov093/btl_client_types.h): main 0x000, side 0x004, recorder
 * (the AI's script machine) 0x0F0, actions[3] 0x124 (a word each; a fight
 * action: kind 1 in bits 0 to 3, the move in bits 7 to 22), heapId 0x19A,
 * slotCount 0x1A4 is not read: the rule comes from the action count the
 * AI sent (sendSize 0x0DC, four bytes an action), kind 0x1A7. */
#define CL_MAIN     0x000
#define CL_SIDE     0x004
#define CL_ACTIVE   0x008       /* the Pokemon the client acts for (a rotation's: the one turned in) */
#define CL_ID       0x1A6
#define CL_SENDSIZE 0x0DC
#define CL_AI       0x0F0
#define CL_ACTIONS  0x124
#define CL_HEAP     0x19A
#define CL_KIND     0x1A7

/* The command that asks for a turn.s action (its AI function is
 * BTL_CLIENT_StepAutoChooseActions). */
#define CMD_SELECT_ACTION 3

#define BTL_VALUE_FORM      19
#define WORD_FIGHT          1u
#define WORD_ROTATE         6u
#define GIMMICK_MEGA        1u          /* sdk/battle_gimmick.h BW_GIMMICK_MEGA */
#define GIMMICK_Z           2u          /* BW_GIMMICK_Z */
#define GIMMICK_DYNAMAX     3u          /* BW_GIMMICK_DYNAMAX */
#define GIMMICK_TERA        4u          /* BW_GIMMICK_TERA */

/* The choice step each client runs this turn, which the wrapper calls. */
typedef struct {
    BtlClient *client;
    BtlClientStepFn fn;
} Wrapped;

static Wrapped g_wrapped[8];

/* Whether `pp` can take a Mega form now. */
static int can_mega(struct BtlPokeParam *pp)
{
    u16 moves[4];
    u32 i, count;

    if (pp == 0 || BTL_POKEPARAM_IsTransformed(pp)) {
        return 0;
    }
    count = BTL_POKEPARAM_GetMoveCount(pp);
    if (count > 4) {
        count = 4;
    }
    for (i = 0; i < count; i++) {
        moves[i] = BTL_POKEPARAM_GetMoveId(pp, (int)i);
    }
    return bw_gimmick_mega_form(BTL_POKEPARAM_GetSpecies(pp), (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM),
                                BTL_POKEPARAM_GetItem(pp), moves, count) >= 0;
}

/* Whether `move` of `pp` makes a Z-Move. */
static int can_z(struct BtlPokeParam *pp, u32 move)
{
    if (pp == 0 || BTL_POKEPARAM_IsTransformed(pp)) {
        return 0;
    }
    return bw_gimmick_z_for(BTL_POKEPARAM_GetSpecies(pp), (u32)BTL_POKEPARAM_GetValue(pp, BTL_VALUE_FORM),
                            BTL_POKEPARAM_GetItem(pp), move, WAZA_TOOL_GetParam(move, 0),
                            WAZA_TOOL_GetParam(move, 2) != 0, 0) != 0;
}

/* Whether `pp` can use gimmick `kind` with `move` now. */
static int can_use(struct BtlPokeParam *pp, u32 kind, u32 move)
{
    switch (kind) {
    case GIMMICK_MEGA:
        return can_mega(pp);
    case GIMMICK_Z:
        return can_z(pp, move);
    case GIMMICK_DYNAMAX:
        return bw_gimmick_dynamax_on() && !BTL_POKEPARAM_IsTransformed(pp);
    case GIMMICK_TERA:
        return bw_gimmick_tera_on() && !BTL_POKEPARAM_IsTransformed(pp);
    default:
        return 0;
    }
}

/* The words are chosen: each move action gets its Pokemon's gimmick. */
static void add_gimmicks(BtlClient *client)
{
    u8 *cl = (u8 *)client;
    u32 kind = cl[CL_KIND], clientId = cl[CL_ID];
    u32 *words = (u32 *)(cl + CL_ACTIONS);
    u32 n = *(u32 *)(cl + CL_SENDSIZE) / 4u, i, chosen = 0;
    int rotated;

    if (kind > 1) {
        return;                         /* a remote client's words are its own */
    }
    if (kind == 1 && BTL_MAIN_GetCompetitor(*(struct BtlMain **)(cl + CL_MAIN)) == 0) {
        return;                         /* a wild Pokemon uses none, as in the later games */
    }
    if (n > 3) {
        n = 3;
    }
    rotated = n > 0 && (words[0] & 15u) == WORD_ROTATE;
    for (i = 0; i < n; i++) {
        struct BtlPokeParam *pp;
        u32 want;

        if ((words[i] & 15u) != WORD_FIGHT) {
            continue;
        }
        pp = rotated ? *(struct BtlPokeParam **)(cl + CL_ACTIVE)
                     : BTL_SIDE_GetClientPokeParam(*(struct BtlSide **)(cl + CL_SIDE), clientId, i);
        if (pp == 0) {
            continue;
        }
        if (kind == 0) {
            want = bw_gimmick_ui(BTL_POKEPARAM_GetPokeId(pp));
            if (want == 0) {
                want = bw_gimmick_debug_player();
            }
            /* (the player's client reads the mark the server's command gave
             * it, so a gimmick a mod refused can be chosen again) */
            if (want == 0 || bw_gimmick_sent(clientId, want) || (chosen & (1u << want)) ||
                !can_use(pp, want, (words[i] >> 7) & 0xFFFFu)) {
                continue;
            }
        } else {
            /* A trainer uses a gimmick at the first chance, of the kinds its
             * member's line allows (eidos/tables/trainer_mons.txt `gimmicks=`,
             * kept in the member's record): Mega Evolution, else Dynamax,
             * else Terastallization, else a Z-Move of the move its AI chose.
             * The AI runs where the server does: it reads the server's
             * record of the kinds used. */
            static const u8 order[] = { GIMMICK_MEGA, GIMMICK_DYNAMAX, GIMMICK_TERA, GIMMICK_Z };
            u32 spare = POKE_TOOL_GetPartyValue(BTL_POKEPARAM_GetMon(pp), POKE_PARAM_SPARE_WORD, 0), k;

            want = 0;
            for (k = 0; k < sizeof order && want == 0; k++) {
                if (bw_gimmick_mon_allows(spare, order[k]) && !bw_gimmick_used(clientId, order[k]) &&
                    !(chosen & (1u << order[k])) && can_use(pp, order[k], (words[i] >> 7) & 0xFFFFu)) {
                    want = order[k];
                }
            }
            if (want == 0) {
                continue;
            }
        }
        words[i] = bw_gimmick_word_set(words[i], want);
        chosen |= 1u << want;       /* (one of a kind a trainer a turn) */
    }
    if (kind == 0) {
        bw_gimmick_ui_clear();
    }
}

static int gimmick_choice_step(BtlClient *client, int *state)
{
    u32 i;

    for (i = 0; i < 8; i++) {
        if (g_wrapped[i].client == client) {
            int done = g_wrapped[i].fn(client, state);

            if (done) {
                add_gimmicks(client);
            }
            return done;
        }
    }
    return 1;
}

/* The choice step `fn` of `client`, wrapped. */
static BtlClientStepFn wrap_choice(BtlClient *client, BtlClientStepFn fn)
{
    u32 i, slot = 8;

    if (fn == 0) {
        return 0;
    }
    for (i = 0; i < 8; i++) {
        if (g_wrapped[i].client == client) {
            slot = i;
            break;
        }
        if (slot == 8 && g_wrapped[i].client == 0) {
            slot = i;
        }
    }
    if (slot == 8) {
        slot = 0;
    }
    g_wrapped[slot].client = client;
    g_wrapped[slot].fn = fn;
    return gimmick_choice_step;
}

BtlClientStepFn BTL_CLIENT_FindCommandStepFn(BtlClient *client, u32 id, int *outFlag)
{
    u8 *cl = (u8 *)client;
    u32 i;

    for (i = 0; i < 15; i++) {
        const BtlCommandEntry *e = &gBtlClientCommandTable[i];

        if (e->id == id) {
            u32 kind = cl[CL_KIND];

            if (outFlag) {
                *outFlag = e->flag;
            }
            if (kind == 0 && e->callbacks[1] != 0 && e->callbacks[1] != e->callbacks[0] && bw_ui_battle_auto()) {
                void **ai = (void **)(cl + CL_AI);

                if (*ai == 0) {
                    struct BtlMain *main = *(struct BtlMain **)(cl + CL_MAIN);

                    *ai = TR_AI_Create(main, BTL_MAIN_GetServerFlow(main), *(void **)(cl + CL_SIDE),
                                       (u32)BTL_MAIN_GetTrainerAiFlags(main, 1), *(u16 *)(cl + CL_HEAP));
                }
                kind = 1;
                bw_ui_battle_auto_set(0);
                if (e->id == CMD_SELECT_ACTION && bw_ui_battle_auto() != 2) {
                    u32 st = 0, word;
                    int n, done = 0;

                    for (n = 0; n < 100000 && !done; n++) {
                        done = BTL_CLIENT_StepAutoChooseActions(client, &st);
                    }
                    if (done) {
                        word = *(u32 *)(cl + CL_ACTIONS);
                        if ((word & 15u) == 1u && *(u32 *)(cl + CL_SENDSIZE) == 4u) {
                            /* a move, one Pokemon: chosen again in the menus */
                            bw_ui_battle_auto_set((int)((word >> 7) & 0xFFFFu));
                            return wrap_choice(client, e->callbacks[0]);
                        }
                    }
                    /* any other choice: the AI's own function makes it
                     * (again) and sends it */
                }
            }
            if (e->id == CMD_SELECT_ACTION && kind <= 1) {
                return wrap_choice(client, e->callbacks[kind]);
            }
            return e->callbacks[kind];
        }
    }
    return 0;
}
