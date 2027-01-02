/*
 * patches: src/game/ov093/hand_tokusei.c HAND_TOKUSEI_SheerForce_BoostPower HAND_TOKUSEI_SheerForce_BlockAddedEffect HAND_TOKUSEI_SheerForce_BlockAttackerSideEffect HAND_TOKUSEI_SheerForce_FlagNoAddedEffect
 *
 * Sheer Force does nothing for a Dynamaxed owner (docs/battle-gimmicks.md,
 * the later games' rule): its moves get no 1.3 times power and keep their
 * added effects.  With no Dynamaxed owner each is the game's own handler.
 *
 * symbols:
 *   BTL_EVENT_GetVar                         0x021D775C  thumb  ov093
 *   BTL_EVENT_MultiplyVar                    0x021D7704  thumb  ov093
 *   BTL_EVENT_OverwriteVar                   0x021D76BC  thumb  ov093
 *   HAND_TOKUSEI_SheerForce_IsBoostedMove    0x021DBFD4  thumb  ov093
 */

typedef unsigned short u16;
typedef int s32;

struct BtlEventFactor;
struct BtlServerFlow;

#define BTL_EVAR_ATTACKER_ID            0x03
#define BTL_EVAR_MOVE_ID                0x12
#define BTL_EVAR_POWER_RATIO            0x31
#define BTL_EVAR_FORCE_GROUNDED_FLAG    0x41    /* (here: the added effect is prevented) */
#define BTL_EVAR_ADDED_EFFECT_OFF_FLAG  0x48
#define BTL_RATIO_1_3                   0x14CD

extern __INTPTR_TYPE__ BTL_EVENT_GetVar(int key);
extern void BTL_EVENT_MultiplyVar(int key, s32 multiplier);
extern int BTL_EVENT_OverwriteVar(int key, __UINTPTR_TYPE__ value);
extern int HAND_TOKUSEI_SheerForce_IsBoostedMove(u16 moveId);

/* sdk/battle_gimmick.c */
extern int bw_gimmick_dynamaxed(int pokeId);

/* Whether Sheer Force works for its owner as the attacker now. */
static int sheer_force_on(int ownerId)
{
    return ownerId == BTL_EVENT_GetVar(BTL_EVAR_ATTACKER_ID) && !bw_gimmick_dynamaxed(ownerId);
}

/* Sheer Force: 1.3 times power for a move with an added effect. */
void HAND_TOKUSEI_SheerForce_BoostPower(struct BtlEventFactor *factor, struct BtlServerFlow *flow, int ownerId)
{
    (void)factor;
    (void)flow;
    if (sheer_force_on(ownerId) && HAND_TOKUSEI_SheerForce_IsBoostedMove((u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID)))
        BTL_EVENT_MultiplyVar(BTL_EVAR_POWER_RATIO, BTL_RATIO_1_3);
}

/* Sheer Force: the added effect of such a move does not happen. */
void HAND_TOKUSEI_SheerForce_BlockAddedEffect(struct BtlEventFactor *factor, struct BtlServerFlow *flow, int ownerId)
{
    (void)factor;
    (void)flow;
    if (sheer_force_on(ownerId) && HAND_TOKUSEI_SheerForce_IsBoostedMove((u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID)))
        BTL_EVENT_OverwriteVar(BTL_EVAR_FORCE_GROUNDED_FLAG, 1);
}

/* Sheer Force: the side effect that would follow the attack of the owner
 * is prevented. */
void HAND_TOKUSEI_SheerForce_BlockAttackerSideEffect(struct BtlEventFactor *factor, struct BtlServerFlow *flow,
                                                     int ownerId)
{
    (void)factor;
    (void)flow;
    if (sheer_force_on(ownerId))
        BTL_EVENT_OverwriteVar(BTL_EVAR_FORCE_GROUNDED_FLAG, 1);
}

/* Sheer Force: marks such a move as having no added effect. */
void HAND_TOKUSEI_SheerForce_FlagNoAddedEffect(struct BtlEventFactor *factor, struct BtlServerFlow *flow, int ownerId)
{
    (void)factor;
    (void)flow;
    if (sheer_force_on(ownerId) && HAND_TOKUSEI_SheerForce_IsBoostedMove((u16)BTL_EVENT_GetVar(BTL_EVAR_MOVE_ID)))
        BTL_EVENT_OverwriteVar(BTL_EVAR_ADDED_EFFECT_OFF_FLAG, 1);
}
