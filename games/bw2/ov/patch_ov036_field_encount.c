/*
 * patches: src/game/ov036/field_encount.c FIELD_ENCOUNT_ApplyLeadAbility FIELD_ENCOUNT_InitWildPokemon FIELD_ENCOUNT_PickSlotByWeight
 *
 * A wild Pokemon and the mods.  Black's are stubs/ov/patch_ov021_field_encount.c
 * and patch_ov021_field_encount_ability.c.
 *
 * - The lead Pokemon's ability outside battle: a mod's ability that works like
 *   a game's one (sdk/battle_handlers.h, eidos/tables/ability_handlers.txt)
 *   has its effect too, one of several bases each base's, in line order.
 * - The item an encounter names may be one a mod adds.
 * - The roll that picks the place of an encounter table goes through
 *   sdk/mod_event_v6.c, which keeps it for the mods' encounter.slot event;
 *   Black's roll is a function of its own that the event sees by itself.
 *
 * The rest is the game's.  Black's two other changes are not needed: this game
 * gives a wild Pokemon the ability of its form (POKE_TOOL_ChangeForm), its
 * shiny mode 1 makes a shiny one, and WildBattle has an argument for the form.
 *
 * symbols:
 *   GAME_DATA_GetMyItem  0x02017354  thumb  arm9
 *   GFL_USE_GetRandom  0x02005748  thumb  arm9
 *   GFL_USE_GetRandomBelow  0x02005784  thumb  arm9
 *   GPOWER_ApplyLuckyShiny  0x020138F8  thumb  arm9
 *   MYITEM_SAVEDATA_HasItem  0x02008474  thumb  arm9
 *   MYSTATUS_GetName  0x02008B94  thumb  arm9
 *   MYSTATUS_GetSex  0x02008BF0  thumb  arm9
 *   POKE_PERSONAL_Create  0x02020274  thumb  arm9
 *   POKE_PERSONAL_Delete  0x020202A4  thumb  arm9
 *   POKE_TOOL_ChangeForm  0x0201C864  thumb  arm9
 *   POKE_TOOL_IsShinyOtIdPersonality  0x0201CDD8  thumb  arm9
 *   POKE_TOOL_RecalcParam  0x0201D5F4  thumb  arm9
 *   POKE_TOOL_SetAbility  0x0201DA94  thumb  arm9
 *   POKE_TOOL_SetDefaultMoves  0x0201CFD8  thumb  arm9
 *   POKE_TOOL_SetPartyValue  0x0201CD1C  thumb  arm9
 *   POKE_TOOL_SetupPartyParamEx  0x0201C464  thumb  arm9
 *   FIELD_ENCOUNT_CreatePersonality  0x021A1508  thumb  ov036
 *   FIELD_ENCOUNT_RollHeldItem  0x021A1484  thumb  ov036
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

struct PersonalData;
struct PokemonParam;

/* One generated wild Pokemon (ov036/field_encount_types.h, 0x14 bytes). */
typedef struct EncountMon {
    u16 species;
    u16 heldItem;       /* 0 rolls the species' items, past the last one none */
    u8 level;
    u8 form;
    u8 shinyMode;
    u8 hiddenAbility;
    u8 reserved08[8];
    u8 forcedGender;
    u8 reserved11[3];
} EncountMon;

/* What an encounter reads, filled from the lead Pokemon (0x2C bytes). */
typedef struct FieldEncountParam {
    void *gameData;                   /* 0x00 */
    void *encountSave;
    int encountType;                  /* 0x08, 1 the dark grass */
    int triggerMode;
    u32 slotTableKind;
    u8 slotCount;
    u8 monCount;
    u16 leadSpecies;
    u16 leadItem;
    u8 leadIsEgg;
    u8 leadAbility;                   /* 0x1B */
    u8 leadGender;
    u8 leadNature;                    /* 0x1D */
    u8 leadLevel;
    u8 reserved1F;
    u32 ownerId;                      /* 0x20 */
    void *myStatus;                   /* 0x24 */
    u32 swarmEnabled : 1;             /* 0x28 */
    u32 isFishing : 1;
    u32 repelActive : 1;
    u32 ignoreRepel : 1;
    u32 unusedFlag : 1;
    u32 isDoubleBattle : 1;
    u32 rateUp : 1;
    u32 rateDown : 1;
    u32 fishingRateUp : 1;
    u32 compoundEyes : 1;
    u32 syncNature : 1;
    u32 cuteCharm : 1;
    u32 magnetPull : 1;
    u32 staticElectric : 1;
    u32 highLevelBias : 1;
    u32 intimidate : 1;
} FieldEncountParam;

_Static_assert(sizeof(EncountMon) == 0x14, "EncountMon");
_Static_assert(sizeof(FieldEncountParam) == 0x2C, "FieldEncountParam");
_Static_assert(__builtin_offsetof(FieldEncountParam, leadAbility) == 0x1B, "FieldEncountParam.leadAbility");

/* poke_tool_param.h */
enum {
    POKE_TOOL_PARAM_HELD_ITEM = 0x06,
    POKE_TOOL_PARAM_NATURE = 0x70,
    POKE_TOOL_PARAM_OT_NAME = 0x8E,
    POKE_TOOL_PARAM_OT_GENDER = 0x9A
};

#define SHINY_CHARM 0x278
#define LIMIT_ITEM_LAST 0       /* sdk/bw_limits.h, BW_PORT_LIMIT_ITEM_LAST */

extern void *GAME_DATA_GetMyItem(void *gameData);
extern u32 GFL_USE_GetRandom(u32 range);
extern u32 GFL_USE_GetRandomBelow(u32 range);
extern u32 GPOWER_ApplyLuckyShiny(u32 rolls);
extern int MYITEM_SAVEDATA_HasItem(void *bag, u32 item, u32 count, u32 heap);
extern u32 MYSTATUS_GetSex(const void *mystatus);
extern const u16 *MYSTATUS_GetName(const void *mystatus);
extern struct PersonalData *POKE_PERSONAL_Create(u32 species, int form, u32 heap);
extern void POKE_PERSONAL_Delete(struct PersonalData *data);
extern u32 POKE_TOOL_ChangeForm(struct PokemonParam *pp, u32 form);
extern int POKE_TOOL_IsShinyOtIdPersonality(u32 otId, u32 personality);
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp);
extern void POKE_TOOL_SetAbility(void *box, u32 species, u32 form);
extern void POKE_TOOL_SetDefaultMoves(struct PokemonParam *pp);
extern void POKE_TOOL_SetPartyValue(struct PokemonParam *pp, u32 paramId, u32 value);
extern void POKE_TOOL_SetupPartyParamEx(struct PokemonParam *pp, u16 species, u16 level, unsigned long long otId, u32 ivs,
                                        unsigned long long personality);
extern u32 FIELD_ENCOUNT_CreatePersonality(const FieldEncountParam *param, struct PersonalData *personal, EncountMon *encMon);
extern void FIELD_ENCOUNT_RollHeldItem(struct PokemonParam *pp, struct PersonalData *personal, int compoundEyes,
                                       int isDarkGrass);

/* sdk/battle_handlers.c, sdk/bw_limits.c, sdk/mod_event_v6.c */
extern int bw_bh_parts(int type, int id);
extern int bw_bh_part_base(int type, int id, int part);
extern int bw_bh_ability_is(int ability, int builtin);
extern u32 bw_limit_get(u32 limit);
extern u32 bw_mod_encounter_roll(u32 roll);

#define BW_BH_ABILITY 4
#define BW_BH_NAMED_FIRST 0x10000       /* eidos's own bases: no game id */

/* The game's lead effects of one of its abilities. */
static void apply_lead_ability(FieldEncountParam *param, u32 ability, u16 weather)
{
    switch (ability) {
    case 0x23:      /* Illuminate */
    case 0x47:      /* Arena Trap */
    case 0x63:      /* No Guard */
        param->rateUp = 1;
        return;
    case 0x01:      /* Stench */
    case 0x49:      /* White Smoke */
    case 0x5F:      /* Quick Feet */
        param->rateDown = 1;
        return;
    case 0x08:      /* Sand Veil */
        if (weather == 3 || weather == 0xC) {
            param->rateDown = 1;
        }
        return;
    case 0x51:      /* Snow Cloak */
        if (weather == 1 || weather == 4 || weather == 5) {
            param->rateDown = 1;
        }
        return;
    case 0x3C:      /* Sticky Hold */
    case 0x15:      /* Suction Cups */
        if (param->isFishing) {
            param->fishingRateUp = 1;
        }
        return;
    case 0x0E:      /* Compoundeyes */
        param->compoundEyes = 1;
        return;
    }
    if (ability == 0x38 && GFL_USE_GetRandom(100) < 67) {      /* Cute Charm */
        param->cuteCharm = 1;
        return;
    }
    if (GFL_USE_GetRandom(100) < 50) {
        return;
    }
    switch (ability) {
    case 0x2A:      /* Magnet Pull */
        param->magnetPull = 1;
        return;
    case 0x09:      /* Static */
        param->staticElectric = 1;
        return;
    case 0x2E:      /* Pressure */
    case 0x37:      /* Hustle */
    case 0x48:      /* Vital Spirit */
        param->highLevelBias = 1;
        return;
    case 0x16:      /* Intimidate */
    case 0x33:      /* Keen Eye */
        param->intimidate = 1;
        return;
    case 0x1C:      /* Synchronize */
        param->syncNature = 1;
        return;
    }
}

extern u32 bw_state_lead_ability(u32 low);       /* sdk/mod_state.c */

void FIELD_ENCOUNT_ApplyLeadAbility(FieldEncountParam *param, u16 weather)
{
    const u32 lead = bw_state_lead_ability(param->leadAbility);      /* (the work keeps a byte) */
    int k, n = bw_bh_parts(BW_BH_ABILITY, (int)lead);
    int base;

    for (k = 0; k < n; k++) {
        base = bw_bh_part_base(BW_BH_ABILITY, (int)lead, k);
        /* (eidos's own bases have no lead effect; for a game base the test
         * is always so, and says it in the log) */
        if (base > 0 && base < BW_BH_NAMED_FIRST && bw_bh_ability_is((int)lead, base)) {
            apply_lead_ability(param, (u32)base, weather);
        }
    }
}

extern void bw_mon_create_finish(struct PokemonParam *mon);       /* sdk/mod_event_mon.c */

void FIELD_ENCOUNT_InitWildPokemon(struct PokemonParam *pp, const FieldEncountParam *param, EncountMon *encMon)
{
    struct PersonalData *personal = POKE_PERSONAL_Create(encMon->species, encMon->form, 4);
    u32 rolls = 1;
    u32 personality = 0;
    u32 i;

    if (MYITEM_SAVEDATA_HasItem(GAME_DATA_GetMyItem(param->gameData), SHINY_CHARM, 1, 4)) {
        rolls += 2;
    }
    rolls = GPOWER_ApplyLuckyShiny(rolls);
    for (i = 0; i < rolls; i++) {
        personality = FIELD_ENCOUNT_CreatePersonality(param, personal, encMon);
        if (POKE_TOOL_IsShinyOtIdPersonality(param->ownerId, personality)) {
            break;
        }
    }
    POKE_TOOL_SetupPartyParamEx(pp, encMon->species, encMon->level, param->ownerId, 0xFFFFFFFFu, personality);
    POKE_TOOL_ChangeForm(pp, encMon->form);
    POKE_TOOL_SetDefaultMoves(pp);
    if (encMon->hiddenAbility) {
        POKE_TOOL_SetAbility(pp, encMon->species, encMon->form);
    }
    if (encMon->heldItem <= bw_limit_get(LIMIT_ITEM_LAST)) {
        if (encMon->heldItem != 0) {
            POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_HELD_ITEM, encMon->heldItem);
        } else {
            FIELD_ENCOUNT_RollHeldItem(pp, personal, param->compoundEyes, param->encountType == 1);
        }
    }
    POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_OT_GENDER, MYSTATUS_GetSex(param->myStatus));
    POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_OT_NAME, (u32)MYSTATUS_GetName(param->myStatus));
    if (param->syncNature) {
        POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_NATURE, param->leadNature);
    }
    POKE_TOOL_RecalcParam(pp);
    bw_mon_create_finish(pp);       /* (mon.create's ability and nature) */
    POKE_PERSONAL_Delete(personal);
}

int FIELD_ENCOUNT_PickSlotByWeight(const u8 *odds, int count)
{
    u32 sum = 0;
    u32 roll = bw_mod_encounter_roll(GFL_USE_GetRandomBelow(100));
    int i;

    for (i = 0; i < count; i++) {
        sum += odds[i];
        if (roll < sum) {
            return i;
        }
    }
    return count - 1;
}
