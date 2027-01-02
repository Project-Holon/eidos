/*
 * patches: src/game/ov093/hand_waza.c HAND_WAZA_DestinyBondOnFaint
 *
 * Dynamax's immunity to Destiny Bond (docs/battle-gimmicks.md, the later
 * games' rule): a Dynamaxed Pokemon that makes the user of Destiny Bond
 * faint is not taken down with it.  The bond still ends with its user.
 * With no Dynamaxed attacker the function is the game's own.
 *
 * symbols:
 *   BTL_EVENT_GetVar                         0x021D775C  thumb  ov093
 *   BTL_EVENT_MarkFactorDead                 0x021D7090  thumb  ov093
 *   BTL_EVENT_RemoveFactor                   0x021D7040  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeParam             0x021C7CF4  thumb  ov093
 *   BTL_SERVER_FLOW_AllocCmdRecord           0x021C88A4  thumb  ov093
 *   BTL_SERVER_FLOW_CommitCmdRecord          0x021C88C8  thumb  ov093
 *   BTL_SERVER_FLOW_InitMsgRecord            0x021C8838  thumb  ov093
 *   BTL_SERVER_FLOW_AppendMsgRecordArg       0x021C8860  thumb  ov093
 *   BTL_POKEPARAM_IsFainted                  0x021D5B68  thumb  ov093
 *   BTL_MAIN_IsPokeSamePair                  0x021B9A24  thumb  ov093
 *   BTL_ID_IsMetronomeItemIgnoredMove        0x0689C8CC  thumb  ov095
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct BtlEventFactor;
struct BtlServerFlow;
struct BtlPokeParam;

/* hand_common_types.h: a message the flow shows */
typedef struct BtlStrParam {
    u16 strId;
    u16 typeAndCount;
    u32 args[8];
} BtlStrParam;

/* hand_waza_types.h HandWazaKillRecord (command 0x13): a Pokemon faints */
typedef struct {
    u32 header;
    u8 pokeId;
    u8 flag;
    u8 pad06[2];
    BtlStrParam message;
} KillRecord;

#define WAZAVAR_ATTACKER_ID         3
#define WAZAVAR_DEFENDER_ID         4
#define WAZAVAR_MOVE_ID             0x12
#define HANDEX_WAZA_KIND_KILL       0x13
#define MSG_TOOK_ATTACKER_DOWN      0x275   /* "X took its attacker down with it!" */

extern __INTPTR_TYPE__ BTL_EVENT_GetVar(int key);
extern void BTL_EVENT_MarkFactorDead(struct BtlEventFactor *factor);
extern void BTL_EVENT_RemoveFactor(struct BtlEventFactor *factor);
extern struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, u32 pokeId);
extern void *BTL_SERVER_FLOW_AllocCmdRecord(struct BtlServerFlow *flow, int kind, int pokeId);
extern void BTL_SERVER_FLOW_CommitCmdRecord(struct BtlServerFlow *flow, void *record);
extern void BTL_SERVER_FLOW_InitMsgRecord(BtlStrParam *record, int kind, int stringId);
extern void BTL_SERVER_FLOW_AppendMsgRecordArg(BtlStrParam *message, u32 arg);
extern int BTL_POKEPARAM_IsFainted(struct BtlPokeParam *pp);
extern int BTL_MAIN_IsPokeSamePair(unsigned int pokeIdA, unsigned int pokeIdB);
extern int BTL_ID_IsMetronomeItemIgnoredMove(u16 moveId);

/* sdk/battle_gimmick.c */
extern int bw_gimmick_dynamaxed(int pokeId);

/* Destiny Bond: when the user faints from an attack, the attacker faints
 * too, unless it is Dynamaxed. */
void HAND_WAZA_DestinyBondOnFaint(struct BtlEventFactor *factor, struct BtlServerFlow *flow, u32 pokeId)
{
    KillRecord *kill;
    struct BtlPokeParam *attacker;
    u8 attackerId;

    if (pokeId == (u32)BTL_EVENT_GetVar(WAZAVAR_DEFENDER_ID)) {
        if (BTL_POKEPARAM_IsFainted(BTL_SERVER_FLOW_GetPokeParam(flow, pokeId)) != 0) {
            if (BTL_ID_IsMetronomeItemIgnoredMove((u16)BTL_EVENT_GetVar(WAZAVAR_MOVE_ID)) == 0) {
                attackerId = (u8)BTL_EVENT_GetVar(WAZAVAR_ATTACKER_ID);
                attacker = BTL_SERVER_FLOW_GetPokeParam(flow, attackerId);
                if (BTL_MAIN_IsPokeSamePair(pokeId, attackerId) == 0 && BTL_POKEPARAM_IsFainted(attacker) == 0 &&
                    !bw_gimmick_dynamaxed(attackerId)) {
                    BTL_EVENT_MarkFactorDead(factor);
                    kill = BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_WAZA_KIND_KILL, (int)pokeId);
                    kill->pokeId = (u8)pokeId;
                    kill->flag = 1;
                    BTL_SERVER_FLOW_CommitCmdRecord(flow, kill);
                    kill = BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_WAZA_KIND_KILL, (int)pokeId);
                    kill->pokeId = (u8)BTL_EVENT_GetVar(WAZAVAR_ATTACKER_ID);
                    BTL_SERVER_FLOW_InitMsgRecord(&kill->message, 2, MSG_TOOK_ATTACKER_DOWN);
                    BTL_SERVER_FLOW_AppendMsgRecordArg(&kill->message, pokeId);
                    BTL_SERVER_FLOW_CommitCmdRecord(flow, kill);
                }
            }
            BTL_EVENT_RemoveFactor(factor);
        }
    }
}
