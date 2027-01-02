/*
 * patches: src/game/ov021/field_encount.c FIELD_ENCOUNT_InitWildPokemon FIELD_ENCOUNT_StartScriptedWild
 *
 * Two things a mod's forms need of a wild Pokemon.
 *
 * InitWildPokemon makes the Pokemon in form 0, which settles its ability,
 * and sets the form afterwards.  A form whose stats record a mod adds now
 * gets the ability of that record (sdk/mon_form.c, bw_mon_form_ability).
 * The game's own forms keep what the game gives them: a wild Basculin of the
 * second form has the first form's ability, as on the DS.
 *
 * StartScriptedWild (the script command WildBattle) reads the form from bits
 * 9 to 13 of the flags, 0 to 31.  The game gives those bits no meaning and
 * its scripts leave them at 0.  The highest flags word is then 0x3FFF: from
 * 0x4000 on a script's number names a variable.
 *
 * The rest of both is the game's.
 *
 * symbols:
 *   BTL_SETUP_Create                  0x02013090  thumb
 *   POKE_PERSONAL_Create              0x0201ADE4  thumb
 *   POKE_TOOL_SetupPartyParamEx       0x02017588  thumb
 *   POKE_TOOL_SetPartyValue           0x02017E40  thumb
 *   POKE_TOOL_SetAbility              0x02018A00  thumb
 *   POKE_TOOL_RecalcParam             0x020185C4  thumb
 *   POKE_PERSONAL_Delete              0x0201AE14  thumb
 *   MYSTATUS_GetSex                   0x02008550  thumb
 *   MYSTATUS_GetName                  0x020084F4  thumb
 *   BTL_SETUP_SetStatusFlag           0x02013144  thumb
 *   EVENT_BATTLE_CreateScriptedBattle 0x0216E7C8  thumb  ov010
 *   FIELDMAP_GetFieldPlayer           0x02188CB4  thumb  ov021
 *   FIELDMAP_GetWeather               0x02188C6C  thumb  ov021
 *   WEATHER_GetWeatherId              0x021A1BF4  thumb  ov021
 *   MI_CpuFill8                       0x02082BCC  arm
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef __UINTPTR_TYPE__ uptr;

struct BattleSetupParam;
struct BoxPokemon;
struct EffectEncount;
struct EncountSave;
struct FieldMap;
struct FieldPlayer;
struct GameData;
struct GameEvent;
struct GameSystem;
struct MyStatus;
struct PersonalData;
struct PokemonParam;
struct WeatherSys;
typedef struct EncountData EncountData;

/* One generated wild Pokemon (0x14 bytes). */
typedef struct EncountMon {
    u16 species;        /* 0x00 */
    u16 heldItem;       /* 0x02 0 rolls the species items, above 0x272 none */
    u8 level;           /* 0x04 */
    u8 form;            /* 0x05 */
    u8 shinyMode;       /* 0x06 2 never shiny */
    u8 hiddenAbility;   /* 0x07 */
    u8 reserved08[8];
    u8 forcedGender;    /* 0x10 0 any, 1 male, 2 female */
    u8 reserved11[3];
} EncountMon;


/* Encounter parameters (0x2C), filled from the lead party Pokemon. */
typedef struct FieldEncountParam {
    struct GameData *gameData;        /* 0x00 */
    struct EncountSave *encountSave;  /* 0x04 */
    int encountType;                  /* 0x08 EncountData rate index, 0xFF scripted */
    int triggerMode;                  /* 0x0C 0 walk, 1 rustling spot, 2 forced, 3 White Forest */
    u32 slotTableKind;                /* 0x10 0 ground, 1 water, 2 fishing, 3 swarm */
    u8 slotCount;                     /* 0x14 */
    u8 monCount;                      /* 0x15 */
    u16 leadSpecies;                  /* 0x16 */
    u16 leadItem;                     /* 0x18 */
    u8 leadIsEgg;                     /* 0x1A */
    u8 leadAbility;                   /* 0x1B */
    u8 leadGender;                    /* 0x1C */
    u8 leadNature;                    /* 0x1D */
    u8 leadLevel;                     /* 0x1E level of the first Pokemon able to battle */
    u8 reserved1F;
    u32 ownerId;                      /* 0x20 */
    struct MyStatus *myStatus;        /* 0x24 */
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


typedef struct FieldEncount {
    struct FieldMap *fieldMap;            /* 0x00 */
    struct GameSystem *gameSystem;        /* 0x04 */
    struct GameData *gameData;            /* 0x08 */
    EncountData *encountData;             /* 0x0C NULL when the zone has no table */
    struct EffectEncount *effectEncount;  /* 0x10 effect_encount.c work */
} FieldEncount;

_Static_assert(sizeof(EncountMon) == 0x14, "EncountMon");
_Static_assert(sizeof(void *) != 4 || sizeof(FieldEncountParam) == 0x2C, "FieldEncountParam");

/* poke_tool_param.h */
enum {
    POKE_TOOL_PARAM_HELD_ITEM = 0x06,
    POKE_TOOL_PARAM_FORM = 0x6F,
    POKE_TOOL_PARAM_NATURE = 0x70,
    POKE_TOOL_PARAM_OT_NAME = 0x8E,
    POKE_TOOL_PARAM_OT_GENDER = 0x9A
};

#define SCRIPTED_FORM_SHIFT 9           /* the form in WildBattle's flags */
#define LIMIT_ITEM_LAST 0               /* (sdk/bw_limits.h, BW_PORT_LIMIT_ITEM_LAST) */

extern struct PersonalData *POKE_PERSONAL_Create(u32 species, int form, u32 heap);
extern void POKE_PERSONAL_Delete(struct PersonalData *data);
extern void POKE_TOOL_SetupPartyParamEx(struct PokemonParam *pp, u16 species, u16 level, unsigned long long otId, u32 ivs,
                                        unsigned long long personality);
extern void POKE_TOOL_SetPartyValue(struct PokemonParam *pp, u32 paramId, uptr value);
extern void POKE_TOOL_SetAbility(struct BoxPokemon *box, u32 species, u32 form);
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp);
extern u32 MYSTATUS_GetSex(const struct MyStatus *mystatus);
extern const u16 *MYSTATUS_GetName(const struct MyStatus *mystatus);
extern struct BattleSetupParam *BTL_SETUP_Create(u32 heap);
extern void BTL_SETUP_SetStatusFlag(struct BattleSetupParam *param, int flag);
extern struct GameEvent *EVENT_BATTLE_CreateScriptedBattle(struct GameSystem *gameSystem, struct FieldMap *battleSrc,
                                                           struct BattleSetupParam *btlSetup, int returnImmediately,
                                                           int effectId);
extern struct FieldPlayer *FIELDMAP_GetFieldPlayer(struct FieldMap *fieldMap);
extern struct WeatherSys *FIELDMAP_GetWeather(struct FieldMap *fieldMap);
extern u16 WEATHER_GetWeatherId(struct WeatherSys *sys);
extern void MI_CpuFill8(void *dest, u8 data, u32 size);
extern void FIELD_ENCOUNT_SetupParam(FieldEncountParam *param, struct GameData *gameData, int encountType, int triggerMode,
                                     u16 weather);
extern void FIELD_ENCOUNT_RollHeldItem(struct PokemonParam *pp, struct PersonalData *personal, int compoundEyes,
                                       int isDarkGrass);
extern u32 FIELD_ENCOUNT_CreatePersonality(const FieldEncountParam *param, struct PersonalData *personal, EncountMon *encMon);
extern void FIELD_ENCOUNT_SetupWildBattle(FieldEncount *encount, FieldEncountParam *param, struct BattleSetupParam *btlSetup,
                                          u16 heapId, EncountMon *mons);

/* sdk/mon_form.c, sdk/bw_limits.c */
extern void bw_mon_form_ability(void *pp, u32 species, u32 form);
extern u32 bw_limit_get(u32 limit);
extern u32 bw_mon_shiny_personality(u32 ot_id, u32 personality);

#define ENCOUNT_SHINY 3         /* a mod asked for a shiny one (sdk/mod_event_field.c, BW_ENCOUNT_SHINY) */

extern void bw_mon_create_finish(struct PokemonParam *mon);       /* sdk/mod_event_mon.c */

void FIELD_ENCOUNT_InitWildPokemon(struct PokemonParam *pp, const FieldEncountParam *param, EncountMon *encMon)
{
    struct PersonalData *personal = POKE_PERSONAL_Create(encMon->species, encMon->form, 4);
    u32 personality = FIELD_ENCOUNT_CreatePersonality(param, personal, encMon);

    if (encMon->shinyMode == ENCOUNT_SHINY) {
        personality = bw_mon_shiny_personality(param->ownerId, personality);
    }
    POKE_TOOL_SetupPartyParamEx(pp, encMon->species, encMon->level, param->ownerId, 0xFFFFFFFF, personality);
    POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_FORM, encMon->form);
    bw_mon_form_ability(pp, encMon->species, encMon->form);      /* (a form a mod adds: its own ability) */
    if (encMon->hiddenAbility)
        POKE_TOOL_SetAbility((struct BoxPokemon *)pp, encMon->species, encMon->form);
    if (encMon->heldItem <= bw_limit_get(LIMIT_ITEM_LAST)) {
        if (encMon->heldItem != 0)
            POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_HELD_ITEM, encMon->heldItem);
        else
            FIELD_ENCOUNT_RollHeldItem(pp, personal, param->compoundEyes, param->encountType == 1);
    }
    POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_OT_GENDER, MYSTATUS_GetSex(param->myStatus));
    POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_OT_NAME, (uptr)MYSTATUS_GetName(param->myStatus));
    if (param->syncNature)
        POKE_TOOL_SetPartyValue(pp, POKE_TOOL_PARAM_NATURE, param->leadNature);
    POKE_TOOL_RecalcParam(pp);
    bw_mon_create_finish(pp);       /* (mon.create's ability and nature) */
    POKE_PERSONAL_Delete(personal);
}

/* Scripted wild battle.  flags: 1 and 0x80 battle status flags, 2 or 0x10
 * shiny mode, 4 no held item, 8 hidden ability, 0x20 or 0x40 gender, 0x100
 * status flag 0x200, 0x3E00 the form. */
struct GameEvent *FIELD_ENCOUNT_StartScriptedWild(FieldEncount *encount, u16 species, u8 level, u32 flags)
{
    EncountMon mons[2];
    FieldEncountParam param;
    struct BattleSetupParam *btlSetup;
    EncountMon *mon;

    FIELDMAP_GetFieldPlayer(encount->fieldMap);
    FIELD_ENCOUNT_SetupParam(&param, encount->gameData, 0xff, 0, WEATHER_GetWeatherId(FIELDMAP_GetWeather(encount->fieldMap)));
    mon = mons;
    MI_CpuFill8(mon, 0, 0x28);
    mons[0].species = species;
    mon->level = level;
    mon->form = (u8)((flags >> SCRIPTED_FORM_SHIFT) & 0x1F);
    if (flags & 4) {
        mon->heldItem = 0xffff;
    }
    if (flags & 2) {
        mon->shinyMode = 1;
    } else if (flags & 0x10) {
        mon->shinyMode = 2;
    } else {
        mon->shinyMode = 0;
    }
    if (flags & 8) {
        mon->hiddenAbility = 1;
    }
    if (flags & 0x20) {
        mon->forcedGender = 1;
    } else if (flags & 0x40) {
        mon->forcedGender = 2;
    }
    btlSetup = BTL_SETUP_Create(4);
    FIELD_ENCOUNT_SetupWildBattle(encount, &param, btlSetup, 4, mons);
    if (flags & 1) {
        BTL_SETUP_SetStatusFlag(btlSetup, 4);
    } else if (flags & 0x80) {
        BTL_SETUP_SetStatusFlag(btlSetup, 0x80);
    }
    if (flags & 0x100) {
        BTL_SETUP_SetStatusFlag(btlSetup, 0x200);
    }
    return EVENT_BATTLE_CreateScriptedBattle(encount->gameSystem, encount->fieldMap, btlSetup, 1, 0);
}
