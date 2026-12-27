/*
 * patches: src/game/ov093/btl_pokeparam.c BTL_POKEPARAM_AdvanceTurn BTL_POKEPARAM_AddExp BTL_POKEPARAM_ReloadFromParam
 *
 * Dynamax on a battle Pokemon's copies (docs/battle-gimmicks.md,
 * sdk/battle_gimmick.h).  A Dynamax scales the copy's max HP and HP by a
 * ratio (bw_gimmick_dyn_set); the party record keeps the Pokemon's own
 * values.  Two places here cross the record:
 *
 *   AddExp (a level gained in battle) reads the new max HP from the record
 *   and writes the HP back: the copy is unscaled before and scaled again
 *   after, with the new max HP.
 *   ReloadFromParam (the client after a level gained) reads max HP and HP
 *   from the record: scaled again after.
 *
 * (WriteBackToParam writes the HP unscaled, stubs/ov/patch_ov093_btl_pokeparam_form.c;
 * the resets end a Dynamax, stubs/ov/patch_ov093_btl_pokeparam_moves.c.)
 *
 * AdvanceTurn runs for each Pokemon on the field at a turn's end, on the
 * server's copies (BTL_SERVER_FLOW_ProcTurnCheck) and the clients' (server
 * command 0x2E).  On the server's copy of a Pokemon in Dynamax it counts
 * the turns, and after the last one the Dynamax ends: the copy is unscaled,
 * the clients' copies are told with eidos's own command (sub-op 5, the max
 * HP and HP), and the mods with battle.gimmick_end.
 *
 * With no Dynamax each function is the game's.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct PokemonParam;
struct BtlPokeParam;

/* btl_pokeparam_types.h: the fields these functions use (pointers are 4
 * bytes on both builds, docs/lp64.md) */
#define BPP_MON(bpp)            (*(struct PokemonParam **)((u8 *)(bpp) + 0x00))
#define BPP_EXP(bpp)            (*(u32 *)((u8 *)(bpp) + 0x08))
#define BPP_SPECIES(bpp)        (*(u16 *)((u8 *)(bpp) + 0x0C))
#define BPP_MAX_HP(bpp)         (*(u16 *)((u8 *)(bpp) + 0x0E))
#define BPP_HP(bpp)             (*(u16 *)((u8 *)(bpp) + 0x10))
#define BPP_LEVEL(bpp)          (*((u8 *)(bpp) + 0x18))
#define BPP_TRANSFORMED(bpp)    ((*((u8 *)(bpp) + 0x1B) >> 5) & 1u)
#define BPP_ATTACK(bpp)         (*(u16 *)((u8 *)(bpp) + 0xEE))
#define BPP_DEFENSE(bpp)        (*(u16 *)((u8 *)(bpp) + 0xF0))
#define BPP_SP_ATTACK(bpp)      (*(u16 *)((u8 *)(bpp) + 0xF2))
#define BPP_SP_DEFENSE(bpp)     (*(u16 *)((u8 *)(bpp) + 0xF4))
#define BPP_SPEED(bpp)          (*(u16 *)((u8 *)(bpp) + 0xF6))
#define BPP_FORM(bpp)           (*((u8 *)(bpp) + 0x141))
#define BPP_TURNS_ON_FIELD(bpp) (*(u16 *)((u8 *)(bpp) + 0x146))
#define BPP_TURN_FLAGS(bpp)     ((u8 *)(bpp) + 0x153)

/* btl_pokeparam_types.h */
struct BtlLevelUpResult {
    u8 level;
    u8 reserved;
    u16 maxHpGain;
    u16 attackGain;
    u16 defenseGain;
    u16 spAttackGain;
    u16 spDefenseGain;
    u16 speedGain;
};

#define POKE_PARAM_EXP          8
#define POKE_PARAM_LEVEL        0x9E
#define POKE_PARAM_HP           0xA0
#define POKE_PARAM_MAX_HP       0xA1
#define POKE_PARAM_ATTACK       0xA2
#define POKE_PARAM_DEFENSE      0xA3
#define POKE_PARAM_SPEED        0xA4
#define POKE_PARAM_SP_ATTACK    0xA5
#define POKE_PARAM_SP_DEFENSE   0xA6

#define GIMMICK_DYNAMAX         3       /* sdk/battle_gimmick.h BW_GIMMICK_DYNAMAX */
#define GIMMICK_CMD             0x60    /* BW_GIMMICK_CMD */
#define GIMMICK_CMD_LAYOUT      0x54
#define GIMMICK_DYN_END         5
#define GIMMICK_ANIM_ARM        7       /* BW_GIMMICK_ANIM_ARM */
#define GIMMICK_ANIM_PLAY       8       /* BW_GIMMICK_ANIM_PLAY */
#define LOOK_ANIM_END           1       /* BW_GIMMICK_LOOK_ANIM_END */
#define LOOK_SIZE               2       /* BW_GIMMICK_LOOK_SIZE */
#define OWN_SIZE                4096
#define FLOW_CMD_QUEUE(flow)    (*(void **)((u8 *)(flow) + 0x00C))

extern void MI_CpuFill8(void *dest, u8 value, u32 size);
extern void MI_CpuClear8(void *dest, u32 size);
extern void BTL_POKEPARAM_AdvanceHitTurn(struct BtlPokeParam *bpp);
extern u8 BTL_POKEPARAM_GetPokeId(struct BtlPokeParam *bpp);
extern void BTL_POKEPARAM_ReloadFromMon(struct BtlPokeParam *pp, struct PokemonParam *mon, u32 withHp, u32 withAbility);
extern void BTL_POKEPARAM_SyncMovesFromMon(struct BtlPokeParam *pp);
extern int BTL_POKEPARAM_LoadMoves(struct BtlPokeParam *pp, struct PokemonParam *mon, int reset);
extern void BTL_POKEPARAM_SaveMovesToMon(struct BtlPokeParam *pp);
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, __UINTPTR_TYPE__ arg);
extern void POKE_TOOL_SetPartyValue(struct PokemonParam *pp, u32 paramId, __UINTPTR_TYPE__ value);
extern u32 POKE_TOOL_DecodePartyParam(struct PokemonParam *pp);
extern u32 POKE_TOOL_EncodePartyParam(struct PokemonParam *pp, u32 didDecode);
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp);
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level);
extern void BTL_SERVER_CMD_WriteCommand(void *queue, u32 id, int layout, int *args);

/* sdk/battle_gimmick.c */
extern int bw_gimmick_dyn(int pokeId, const void *poke, u32 *baseMax, u32 *mult, int *server);
extern void bw_gimmick_dyn_set(int pokeId, const void *poke, u32 baseMax, u32 mult, int server);
extern void bw_gimmick_dyn_clear(int pokeId, const void *poke);
extern int bw_gimmick_dyn_tick(int pokeId);
extern void *bw_gimmick_flow(void);
extern int bw_gimmick_gmax_base(int pokeId);
extern u32 bw_gimmick_max_look(u32 species, u32 form, int gmax, int which);
extern u16 BTL_POKEPARAM_GetSpecies(struct BtlPokeParam *poke);
extern int BTL_POKEPARAM_GetValue(struct BtlPokeParam *poke, u32 valueId);
#define BTL_VALUE_FORM          0x13
extern void bw_gimmick_gmax_set(int pokeId, int baseForm);
extern void BTL_POKEPARAM_ChangeForm(struct BtlPokeParam *poke, u32 form);
extern void BTL_SERVER_CMD_Push(void *queue, u32 id, ...);

#define CMD_FORM_CHANGED        0x4F    /* the server's form change command (BTL_SERVER_FLOW_ProcHandExChangeForm) */
/* sdk/mod_event_battle.c */
extern int bw_mod_battle_gimmick(void *flow, void *poke, u32 kind, u32 *value, int ending);

/* eidos's command for the clients (sdk/battle_gimmick.h BW_GIMMICK_CMD). */
static void push_gimmick_cmd(void *flow, int sub, int pokeId, int a, int b)
{
    int args[4];

    args[0] = sub;
    args[1] = pokeId;
    args[2] = a;
    args[3] = b;
    BTL_SERVER_CMD_WriteCommand(FLOW_CMD_QUEUE(flow), GIMMICK_CMD, GIMMICK_CMD_LAYOUT, args);
}

/* The copy's HP as the Pokemon's own (the max HP before the Dynamax). */
static u32 own_hp(struct BtlPokeParam *pp, u32 base)
{
    u32 hp = BPP_HP(pp), max = BPP_MAX_HP(pp);

    if (max == 0 || hp == 0) {
        return 0;
    }
    return (hp * base + max - 1) / max;
}

/* Unscale the copy (its own max HP and HP); answers whether it was in Dynamax. */
static int unscale(struct BtlPokeParam *pp, u32 *mult, int *server)
{
    u32 base;

    if (!bw_gimmick_dyn(BTL_POKEPARAM_GetPokeId(pp), pp, &base, mult, server)) {
        return 0;
    }
    BPP_HP(pp) = (u16)own_hp(pp, base);
    BPP_MAX_HP(pp) = (u16)base;
    return 1;
}

/* Scale the copy again by `mult` from its own max HP and HP. */
static void rescale(struct BtlPokeParam *pp, u32 mult, int server)
{
    u32 base = BPP_MAX_HP(pp), hp = BPP_HP(pp), scaled = hp * mult / 4096u;

    if (hp != 0 && scaled == 0) {
        scaled = 1;
    }
    BPP_MAX_HP(pp) = (u16)(base * mult / 4096u);
    BPP_HP(pp) = (u16)scaled;
    bw_gimmick_dyn_set(BTL_POKEPARAM_GetPokeId(pp), pp, base, mult, server);
}

void BTL_POKEPARAM_AdvanceTurn(struct BtlPokeParam *bpp)
{
    u32 mult, base;
    int server = 0;

    MI_CpuFill8(BPP_TURN_FLAGS(bpp), 0, 2);
    if (BPP_TURNS_ON_FIELD(bpp) < 9999) {
        BPP_TURNS_ON_FIELD(bpp) += 1;
    }
    BTL_POKEPARAM_AdvanceHitTurn(bpp);
    if (bw_gimmick_dyn(BTL_POKEPARAM_GetPokeId(bpp), bpp, &base, &mult, &server) && server &&
        bw_gimmick_dyn_tick(BTL_POKEPARAM_GetPokeId(bpp))) {
        void *flow = bw_gimmick_flow();
        u32 value = 0;

        unscale(bpp, &mult, &server);
        bw_gimmick_dyn_clear(BTL_POKEPARAM_GetPokeId(bpp), bpp);
        if (flow != 0) {
            int id = BTL_POKEPARAM_GetPokeId(bpp), gbase = bw_gimmick_gmax_base(id);
            u32 own = gbase >= 0 ? (u32)gbase : (u32)BTL_POKEPARAM_GetValue(bpp, BTL_VALUE_FORM);
            u32 species = BTL_POKEPARAM_GetSpecies(bpp);
            u32 anim = bw_gimmick_max_look(species, own, gbase >= 0, LOOK_ANIM_END);
            u32 size = bw_gimmick_max_look(species, own, gbase >= 0, LOOK_SIZE);

            if (anim != 0) {
                push_gimmick_cmd(flow, GIMMICK_ANIM_ARM, id, (int)anim, 0);
            }
            push_gimmick_cmd(flow, GIMMICK_DYN_END, id, BPP_MAX_HP(bpp), BPP_HP(bpp));
            if (bw_gimmick_gmax_base(BTL_POKEPARAM_GetPokeId(bpp)) >= 0) {
                /* Gigantamax: back to its form (the game's form change command 0x4F for the clients) */
                u32 form = (u32)bw_gimmick_gmax_base(BTL_POKEPARAM_GetPokeId(bpp));

                BTL_POKEPARAM_ChangeForm(bpp, form);
                BTL_SERVER_CMD_Push(FLOW_CMD_QUEUE(flow), CMD_FORM_CHANGED, BTL_POKEPARAM_GetPokeId(bpp), form);
                bw_gimmick_gmax_set(BTL_POKEPARAM_GetPokeId(bpp), -1);
            }
            if (anim != 0 || size != 0) {
                push_gimmick_cmd(flow, GIMMICK_ANIM_PLAY, id, (int)anim, size != 0 ? OWN_SIZE : 0);
            }
            (void)bw_mod_battle_gimmick(flow, bpp, GIMMICK_DYNAMAX, &value, 1);
        }
    }
}

/* The game's AddExp (btl_pokeparam.c): up to *remaining exp, stopping at the
 * next level; 1 and the result when a level was gained. */
static int add_exp(struct BtlPokeParam *poke, u32 *remaining, struct BtlLevelUpResult *result)
{
    u32 oldExp, newExp, used, nextLevelExp;
    u16 oldMaxHp, oldAttack, oldDefense, oldSpAttack, oldSpDefense, oldSpeed;
    u8 savedState;

    if (BPP_LEVEL(poke) < 100) {
        oldExp = BPP_EXP(poke);
        newExp = oldExp + *remaining;
        nextLevelExp = POKE_TOOL_GetExpForLevel(BPP_SPECIES(poke), BPP_FORM(poke), (u16)(BPP_LEVEL(poke) + 1));
        if (newExp >= nextLevelExp) {
            used = nextLevelExp - oldExp;
            oldMaxHp = BPP_MAX_HP(poke);
            savedState = (u8)POKE_TOOL_DecodePartyParam(BPP_MON(poke));
            oldAttack = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_ATTACK, 0);
            oldDefense = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_DEFENSE, 0);
            oldSpeed = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_SPEED, 0);
            oldSpAttack = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_SP_ATTACK, 0);
            oldSpDefense = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_SP_DEFENSE, 0);
            BPP_EXP(poke) = oldExp + used;
            POKE_TOOL_SetPartyValue(BPP_MON(poke), POKE_PARAM_EXP, BPP_EXP(poke));
            POKE_TOOL_RecalcParam(BPP_MON(poke));
            BPP_MAX_HP(poke) = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_MAX_HP, 0);
            BPP_LEVEL(poke) = (u8)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_LEVEL, 0);
            oldMaxHp = (u16)(BPP_MAX_HP(poke) - oldMaxHp);
            result->attackGain = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_ATTACK, 0);
            result->defenseGain = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_DEFENSE, 0);
            result->spAttackGain = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_SP_ATTACK, 0);
            result->spDefenseGain = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_SP_DEFENSE, 0);
            result->speedGain = (u16)POKE_TOOL_GetPartyValue(BPP_MON(poke), POKE_PARAM_SPEED, 0);
            if (BPP_TRANSFORMED(poke) == 0) {
                BPP_ATTACK(poke) = result->attackGain;
                BPP_DEFENSE(poke) = result->defenseGain;
                BPP_SP_ATTACK(poke) = result->spAttackGain;
                BPP_SP_DEFENSE(poke) = result->spDefenseGain;
                BPP_SPEED(poke) = result->speedGain;
            }
            result->level = BPP_LEVEL(poke);
            result->maxHpGain = oldMaxHp;
            result->attackGain -= oldAttack;
            result->defenseGain -= oldDefense;
            result->spAttackGain -= oldSpAttack;
            result->spDefenseGain -= oldSpDefense;
            result->speedGain -= oldSpeed;
            BPP_HP(poke) += oldMaxHp;
            POKE_TOOL_SetPartyValue(BPP_MON(poke), POKE_PARAM_HP, BPP_HP(poke));
            BTL_POKEPARAM_SaveMovesToMon(poke);
            POKE_TOOL_EncodePartyParam(BPP_MON(poke), savedState);
            *remaining -= used;
            return 1;
        } else {
            BPP_EXP(poke) = newExp;
            POKE_TOOL_SetPartyValue(BPP_MON(poke), POKE_PARAM_EXP, newExp);
        }
    }
    if (result != 0) {
        MI_CpuFill8(result, 0, sizeof(struct BtlLevelUpResult));
    }
    return 0;
}

int BTL_POKEPARAM_AddExp(struct BtlPokeParam *poke, u32 *remaining, struct BtlLevelUpResult *result)
{
    u32 mult = 0;
    int server = 0, dyn, gained;

    dyn = unscale(poke, &mult, &server);
    gained = add_exp(poke, remaining, result);
    if (dyn) {
        rescale(poke, mult, server);
    }
    return gained;
}

void BTL_POKEPARAM_ReloadFromParam(struct BtlPokeParam *poke)
{
    u32 mult = 0;
    int server = 0, dyn = bw_gimmick_dyn(BTL_POKEPARAM_GetPokeId(poke), poke, 0, &mult, &server);

    if (!BPP_TRANSFORMED(poke)) {
        BTL_POKEPARAM_ReloadFromMon(poke, BPP_MON(poke), 1, 0);
        BTL_POKEPARAM_SyncMovesFromMon(poke);
        if (dyn) {
            rescale(poke, mult, server);     /* (the record's values are the Pokemon's own) */
        }
    } else {
        BTL_POKEPARAM_LoadMoves(poke, BPP_MON(poke), 0);
    }
}
