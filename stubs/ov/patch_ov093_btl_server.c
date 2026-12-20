/*
 * patches: src/game/ov093/btl_server.c BTL_SERVER_StepStart
 *
 * A battle in which one side has nobody who can fight ends after its intro.
 *
 * The game asks whether a side is out of Pokemon after each turn, never at
 * the start: its own battles start with a party that can fight.  With a
 * party whose only member is a Bad Egg (sdk/egg_repair.c) the first
 * commands after the intro read the Egg's stats, its species 0 has none,
 * and the game's error screen held the program for good at "Go! Egg!" (#84).
 *
 * The question the end of a turn asks (BTL_SERVER_FLOW_CheckShowdown) is
 * asked here first, once the intro has run (command 1).  When a side has
 * nobody, the battle takes the result that goes with it and its ending, as
 * after a turn: with an Egg alone the player loses and blacks out, and the
 * party's RESTORE can then be used.  The rest is the game's function.
 *
 * symbols:
 *   BTL_SERVER_SendCommand            0x021BB718  thumb  ov093
 *   BTL_SERVER_SendCommandData        0x021BB724  thumb  ov093
 *   BTL_SERVER_SendSkipPacket         0x021BB5FC  thumb  ov093
 *   BTL_SERVER_AreRepliesReady        0x021BB798  thumb  ov093
 *   BTL_SERVER_ClearReplies           0x021BB7D0  thumb  ov093
 *   BTL_SERVER_SetHandler             0x021BABEC  thumb  ov093
 *   BTL_SERVER_GotoSelectCommands     0x021BABF4  thumb  ov093
 *   BTL_SERVER_StepSelectEnding       0x021BB280  thumb  ov093
 *   BTL_SERVER_FLOW_RunBattleStart    0x021BBB60  thumb  ov093
 *   BTL_SERVER_FLOW_CheckShowdown     0x021BC2B0  thumb  ov093
 *   BTL_SERVER_FLOW_GetBattleResult   0x021C84D8  thumb  ov093
 *   BTL_MAIN_GetCompetitor            0x021B86B8  thumb  ov093
 *   BTL_MAIN_SetOutcomeIfUnset        0x021B916C  thumb  ov093
 */

typedef unsigned char u8;
typedef unsigned int u32;

struct BtlMain;
struct BtlServerFlow;
typedef struct BtlServer BtlServer;
typedef int (*BtlServerHandler)(BtlServer *server, int *step);

/* src/game/ov093/btl_server_types.h: BtlServer, what this function reads */
struct BtlServer {
    BtlServerHandler handler;       /* 0x0 */
    int step;                       /* 0x4 */
    u32 pad08;                      /* 0x8 */
    struct BtlMain *main;           /* 0xC */
    u32 pad10[13];                  /* 0x10 */
    struct BtlServerFlow *flow;     /* 0x44 */
    u8 pad48[0xCB0 - 0x48];         /* 0x48 */
    int *sendBuf;                   /* 0xCB0: the size, a word, the data */
};

extern void BTL_SERVER_SendCommand(BtlServer *server, int command);
extern void BTL_SERVER_SendCommandData(BtlServer *server, int command, const void *data, int size);
extern int BTL_SERVER_SendSkipPacket(BtlServer *server, int skipFlags);
extern int BTL_SERVER_AreRepliesReady(BtlServer *server);
extern void BTL_SERVER_ClearReplies(const BtlServer *server);
extern void BTL_SERVER_SetHandler(BtlServer *server, BtlServerHandler handler);
extern void BTL_SERVER_GotoSelectCommands(BtlServer *server);
extern int BTL_SERVER_StepSelectEnding(BtlServer *server, int *step);
extern int BTL_SERVER_FLOW_RunBattleStart(struct BtlServerFlow *flow);
extern int BTL_SERVER_FLOW_CheckShowdown(struct BtlServerFlow *flow);
extern int BTL_SERVER_FLOW_GetBattleResult(struct BtlServerFlow *flow);
extern int BTL_MAIN_GetCompetitor(struct BtlMain *main);
extern void BTL_MAIN_SetOutcomeIfUnset(struct BtlMain *main, u32 outcome);

int BTL_SERVER_StepStart(BtlServer *server, int *step)
{
    switch (*step) {
    case 0:
        BTL_SERVER_SendCommand(server, 1);
        (*step)++;
        /* fall through */
    case 1:
        if (BTL_SERVER_AreRepliesReady(server)) {
            BTL_SERVER_ClearReplies(server);
            if (BTL_MAIN_GetCompetitor(server->main) == 4) {
                BTL_SERVER_SetHandler(server, BTL_SERVER_StepSelectEnding);
            } else if (BTL_SERVER_FLOW_CheckShowdown(server->flow)) {
                /* the port's: nobody to fight with */
                BTL_MAIN_SetOutcomeIfUnset(server->main, (u32)BTL_SERVER_FLOW_GetBattleResult(server->flow));
                BTL_SERVER_SetHandler(server, BTL_SERVER_StepSelectEnding);
            } else {
                BTL_SERVER_SendSkipPacket(server, BTL_SERVER_FLOW_RunBattleStart(server->flow));
                (*step)++;
            }
        }
        break;
    case 2:
        if (BTL_SERVER_AreRepliesReady(server)) {
            BTL_SERVER_ClearReplies(server);
            (*step)++;
        }
        break;
    case 3:
        BTL_SERVER_SendCommandData(server, 8, server->sendBuf + 2, *server->sendBuf);
        (*step)++;
        break;
    case 4:
        if (BTL_SERVER_AreRepliesReady(server)) {
            BTL_SERVER_ClearReplies(server);
            BTL_SERVER_GotoSelectCommands(server);
        }
        break;
    }
    return 0;
}
