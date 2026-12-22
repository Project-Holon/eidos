/*
 * patches: src/game/ov093/hand_item.c HAND_ITEM_ChoiceBand_BoostAttack HAND_ITEM_ChoiceSpecs_BoostSpAttack HAND_ITEM_ChoiceScarf_BoostSpeed HAND_ITEM_Choice_LockMove
 *
 * A Choice item does nothing for a Dynamaxed holder (docs/battle-gimmicks.md,
 * the later games' rule): no 1.5 times boost, and the move it uses does not
 * lock it.  (The lock it had ends when the Dynamax starts:
 * patch_ov093_btl_server_flow_gimmick.c.)  With no Dynamaxed holder each is
 * the game's own handler.
 *
 * symbols:
 *   BTL_EVENT_GetVar                         0x021D775C  thumb  ov093
 *   BTL_EVENT_MultiplyVar                    0x021D7704  thumb  ov093
 *   BTL_SERVER_FLOW_AllocCmdRecord           0x021C88A4  thumb  ov093
 *   BTL_SERVER_FLOW_CommitCmdRecord          0x021C88C8  thumb  ov093
 *   BTL_SICKCONT_MakeKind1Value              0x021E89D4  thumb  ov093
 *   WAZA_TOOL_GetDamageType                  0x0201C1E8  thumb
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;

struct BtlEventFactor;

/* hand_common_types.h: a message the flow shows */
typedef struct BtlStrParam {
    u16 strId;
    u16 typeAndCount;
    u32 args[8];
} BtlStrParam;

/* btl_sickcont.h: a condition's packed length and value (one word) */
/* btl_pokeparam_types.h: the whole union, every member: its shape decides how WebAssembly passes and returns
 * it (one member: a plain i32; the game's: through a hidden pointer), and the two must agree */
union SickCont {
    u32 raw;
    struct { u32 kind : 3; u32 paramLow : 6; u32 paramHigh : 6; u32 flags : 17; } byPart;
    struct { u32 kind : 3; u32 index : 6; u32 value : 16; u32 flagsWide : 7; } byValue;
    struct { u32 kind : 3; u32 skip : 12; u32 value : 16; u32 extra : 1; } wideParam;
    struct { u32 kind : 3; u32 skip : 22; u32 flag : 1; u32 extra : 6; } flagMid;
    struct { u32 kind : 3; u32 skip : 28; u32 flag : 1; } flagHigh;
    struct { u32 kind : 3; u32 index : 6; u32 extra : 23; } indexOnly;
};

/* hand_item_types.h HandExAddSickFull (command 12): add a condition */
typedef struct {
    u32 header;
    u32 sickKind;
    union SickCont sickCont;
    u8 pad0C;
    u8 flagD;
    u8 pad0E;
    u8 pokeId;
    u8 mode;
    u8 pad11[3];
    BtlStrParam message;
} AddSickCmd;

#define BTL_EVAR_POKE_ID            0x02
#define BTL_EVAR_ATTACKER_ID        0x03
#define BTL_EVAR_MOVE_ID            0x12
#define BTL_EVAR_RATIO              0x35
#define BTL_RATIO_1_5               6144
#define HANDEX_KIND_ADD_SICK        12
#define BTL_SICK_CHOICE_LOCK        0x1b
#define BTL_MOVE_STRUGGLE           0xa5
#define DAMAGE_TYPE_PHYSICAL        1
#define DAMAGE_TYPE_SPECIAL         2

extern __INTPTR_TYPE__ BTL_EVENT_GetVar(int key);
extern void BTL_EVENT_MultiplyVar(int key, s32 multiplier);
extern void *BTL_SERVER_FLOW_AllocCmdRecord(void *flow, int kind, int pokeId);
extern void BTL_SERVER_FLOW_CommitCmdRecord(void *flow, void *record);
extern union SickCont BTL_SICKCONT_MakeKind1Value(u32 value);
extern u32 WAZA_TOOL_GetDamageType(u16 moveId);

/* sdk/battle_gimmick.c */
extern int bw_gimmick_dynamaxed(int pokeId);

/* Choice Band: 1.5 times power for physical moves. */
void HAND_ITEM_ChoiceBand_BoostAttack(struct BtlEventFactor *factor, void *flow, int pokeId)
{
    (void)factor;
    (void)flow;
    if (pokeId == BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID) && !bw_gimmick_dynamaxed(pokeId)) {
        if (WAZA_TOOL_GetDamageType((u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID)) == DAMAGE_TYPE_PHYSICAL)
            BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, BTL_RATIO_1_5);
    }
}

/* Choice Specs: 1.5 times power for special moves. */
void HAND_ITEM_ChoiceSpecs_BoostSpAttack(struct BtlEventFactor *factor, void *flow, int pokeId)
{
    (void)factor;
    (void)flow;
    if (pokeId == BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID) && !bw_gimmick_dynamaxed(pokeId)) {
        if (WAZA_TOOL_GetDamageType((u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID)) == DAMAGE_TYPE_SPECIAL)
            BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, BTL_RATIO_1_5);
    }
}

/* Choice Scarf: 1.5 times speed. */
void HAND_ITEM_ChoiceScarf_BoostSpeed(struct BtlEventFactor *factor, void *flow, int pokeId)
{
    (void)factor;
    (void)flow;
    if (pokeId == BTL_EVENT_GetVar(BTL_EVAR_POKE_ID) && !bw_gimmick_dynamaxed(pokeId))
        BTL_EVENT_MultiplyVar(BTL_EVAR_RATIO, BTL_RATIO_1_5);
}

/* Choice items: lock the holder into the move it just used (anything but
 * Struggle). */
void HAND_ITEM_Choice_LockMove(struct BtlEventFactor *factor, void *flow, int pokeId)
{
    u16 moveId;
    AddSickCmd *cmd;

    (void)factor;
    if (pokeId == BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID) && !bw_gimmick_dynamaxed(pokeId)) {
        moveId = (u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID);
        if (moveId != BTL_MOVE_STRUGGLE) {
            cmd = (AddSickCmd *)BTL_SERVER_FLOW_AllocCmdRecord(flow, HANDEX_KIND_ADD_SICK, pokeId);
            cmd->pokeId = (u8)pokeId;
            cmd->sickKind = BTL_SICK_CHOICE_LOCK;
            cmd->sickCont = BTL_SICKCONT_MakeKind1Value((unsigned int)moveId);
            cmd->mode = 2;
            BTL_SERVER_FLOW_CommitCmdRecord(flow, cmd);
        }
    }
}
