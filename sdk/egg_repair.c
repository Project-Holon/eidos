/*
 * sdk/egg_repair.c -- the Pokemon behind the Bad Eggs of 0.2.8 and 0.2.9
 * (egg_repair.h).
 *
 * The fault (fixed in 19ba700): a Pokemon trapped by a binding move lost
 * its battle data's pointer to its party record, and the battle's end
 * wrote the party slot from address 0.  What stood there was 220 zero
 * bytes, taken as a Pokemon record:
 *
 *   - its checksum (0) did not match, so the game set the Bad Egg flag;
 *   - unmasked with the checksum 0, every field read as the mask stream
 *     itself (s = s * 0x41C64E6D + 0x6073 from 0, the state's top
 *     halfword): species 0, an egg bit that is set, effort values 51, 252,
 *     44, 239, 94, 252, and so on;
 *   - BTL_POKEPARAM_WriteBackToParam then wrote the fainted Pokemon's own
 *     Exp, HP, status, moves, PP, PP Ups, form and held item into it and
 *     masked it again with a checksum that holds.
 *
 *   - a Pokemon that stayed in the battle after the trap and shared in a
 *     win had that foe's effort values added to the stream's, each up to
 *     255 (BTL_SERVER_FLOW_AddDefeatEffortValues).
 *
 * So the egg is certain to recognise (personality 0, species 0, the fields
 * nothing writes equal to that stream, and no effort value under it), and it
 * still holds the real
 * Exp, moves, PP, PP Ups, form and item.  The species, the personality
 * value, the individual and effort values, the name and the trainer memo
 * are gone.  The friendship byte is not the Pokemon's: the field counts an
 * egg's steps down in it.
 *
 * The species is worked out from what the save still says:
 *
 *   1. the species is caught in the Pokedex (every Pokemon the player
 *      owned is);
 *   2. the Exp is within the species' Exp table;
 *   3. the species can know every move the egg holds: a level-up move of
 *      its own or of an earlier stage, at or below the level its Exp
 *      gives, a TM or HM, a tutor's move, or an egg move;
 *   4. a species that evolves by reaching a level is taken to have evolved:
 *      at that level or above it, it is out when the species it evolves
 *      into fits too (not when the egg holds an Everstone, which stops it).
 *      Evolutions by stone, trade, friendship and the like say nothing.
 *
 * When exactly one species is left, the egg becomes that Pokemon, made as
 * the game makes a gift (SCRCMD_PROC_CreateMonFromSpec): the player is its
 * trainer, it was met where the player stands, its nature, ability and
 * individual values are new, and its effort values are 0.  The gender and
 * the shininess follow the Pokedex when it has seen only one of the two.
 * With no species or several, the egg is left as it is: its moves and Exp
 * are the only evidence there is.  Several is common for a Pokemon that
 * evolved another way than by level (its earlier stages are caught too, and
 * know the same moves): the player picks one of them from the egg's own menu
 * (bw_egg_repair_fits, bw_egg_repair_as).
 */

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "egg_repair.h"
#include "mod_api.h"
#include "mod_state.h"

#define RECORD_BODY   8u        /* the record's block area: 0x40 halfwords */
#define BOX_RECORD    0x88u
#define PARTY_RECORD  0xDCu

/* the block area's halfwords (personality 0: the blocks stand in the order A, B, C, D) */
#define W_SPECIES   0u
#define W_ITEM      1u
#define W_EXP       4u
#define W_EV        8u          /* 8..10 effort values */
#define W_CONTEST   11u         /* 11..13 contest values */
#define W_MOVE      16u
#define W_PP        20u
#define W_PP_UP     22u
#define W_IV        24u         /* 24, 25: individual values in the low 30 bits */
#define W_FORM      28u         /* low byte: bit 0 fateful, 1 female, 2 no gender, 3..7 form */

static u32 le16(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8);
}

int bw_zero_egg_read(const u8 *record, BwZeroEgg *out)
{
    u32 pid, flags, check, s, key = 0, sum = 0, i;
    u16 w[0x40], zero[0x40];

    if (record == NULL) {
        return 0;
    }
    pid = le16(record) | (le16(record + 2) << 16);
    flags = le16(record + 4);
    check = le16(record + 6);
    if (pid != 0u) {
        return 0;
    }
    s = check;
    for (i = 0; i < 0x40u; i++) {
        w[i] = (u16)le16(record + RECORD_BODY + i * 2u);
        if ((flags & 2u) == 0u) {
            s = s * 0x41C64E6Du + 0x6073u;
            w[i] ^= (u16)(s >> 16);
        }
        sum += w[i];
        key = key * 0x41C64E6Du + 0x6073u;
        zero[i] = (u16)(key >> 16);
    }
    if ((sum & 0xFFFFu) != check || w[W_SPECIES] != 0u) {
        return 0;               /* an empty slot, or a record of another kind */
    }
    /* the effort values: a win after the trap adds to them, nothing takes
     * from them */
    for (i = W_EV; i < W_CONTEST; i++) {
        if ((w[i] & 0xFFu) < (zero[i] & 0xFFu) || (w[i] >> 8) < (zero[i] >> 8)) {
            return 0;
        }
    }
    /* the fields nothing writes, in the battle or after it: the contest
     * values and the individual values */
    for (i = W_CONTEST; i < W_CONTEST + 3u; i++) {
        if (w[i] != zero[i]) {
            return 0;
        }
    }
    if (w[W_IV] != zero[W_IV] || ((w[W_IV + 1u] ^ zero[W_IV + 1u]) & 0x3FFFu) != 0u) {
        return 0;
    }
    if (w[W_MOVE] == 0u || w[W_MOVE] == zero[W_MOVE]) {
        return 0;               /* no battle wrote a Pokemon into it */
    }
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
        out->item = w[W_ITEM];
        out->exp = (u32)w[W_EXP] | ((u32)w[W_EXP + 1u] << 16);
        for (i = 0; i < 4u; i++) {
            out->moves[i] = w[W_MOVE + i];
            out->pp[i] = (u8)(w[W_PP + i / 2u] >> (8u * (i & 1u)));
            out->pp_ups[i] = (u8)(w[W_PP_UP + i / 2u] >> (8u * (i & 1u)));
        }
        out->form = (u8)((w[W_FORM] & 0xFFu) >> 3);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The game's own functions (weak: a link without the game succeeds)   */
/* ------------------------------------------------------------------ */

struct GameData;
struct Party;
struct PokemonParam;
struct BoxPokemon;
struct MyStatus;
struct ZukanSave;

#define GAME_WEAK __attribute__((weak))

extern const BwModState bw_mod_state GAME_WEAK;
extern void *bw_mod_state_game_data(void) GAME_WEAK;

extern void *GAME_DATA_GetMyParty(const struct GameData *gd) GAME_WEAK;
extern void *GAME_DATA_GetBoxManager(const struct GameData *gd) GAME_WEAK;
extern struct MyStatus *GAME_DATA_GetMyStatus(struct GameData *gd) GAME_WEAK;
extern u32 ZONEDATA_GetPlaceNameId(u32 id) GAME_WEAK;
extern u32 MYSTATUS_GetId(const struct MyStatus *mystatus) GAME_WEAK;
extern u32 POKEPARTY_GetCount(const struct Party *party) GAME_WEAK;
extern struct PokemonParam *POKEPARTY_GetMember(struct Party *party, u32 pos) GAME_WEAK;
extern struct BoxPokemon *BOX_SAVEDATA_GetPokemon(struct GameData *gameData, u32 box, u32 slot) GAME_WEAK;
extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) GAME_WEAK;
extern u32 ZUKAN_SAVE_IsCaught(struct ZukanSave *pZukan, u16 species) GAME_WEAK;
extern u32 ZUKAN_SAVE_HasSeenGenderForm(struct ZukanSave *pZukan, u16 species, u32 gender, u32 shiny, u32 form)
    GAME_WEAK;
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, u32 arg) GAME_WEAK;
extern void POKE_TOOL_SetPartyValue(struct PokemonParam *pp, u32 paramId, u32 value) GAME_WEAK;
extern u32 POKE_TOOL_GetStatusCondition(struct PokemonParam *pp) GAME_WEAK;
extern void POKE_TOOL_SetStatusCondition(struct PokemonParam *pp, u32 statusCondition) GAME_WEAK;
extern void POKE_TOOL_SetMoveSlot(struct PokemonParam *pp, u16 move, u32 slot) GAME_WEAK;
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp) GAME_WEAK;
extern u32 POKE_TOOL_CalcLevelFromExp(u16 species, u16 form, u32 exp) GAME_WEAK;
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level) GAME_WEAK;
extern u32 POKE_TOOL_CreatePersonalRnd(u32 otId, int species, u16 form, int ratioMode, int shinyWanted, int mode)
    GAME_WEAK;
extern void POKE_TOOL_SetupPartyParamEx(struct PokemonParam *pp, u16 species, u16 level, u64 otId, u32 ivs,
                                        u64 personality) GAME_WEAK;
extern u32 POKE_TOOL_CheckSpeciesTutorCompat(u16 species, u16 form, s32 tutorIndex) GAME_WEAK;
extern void SAVE_EVENT_Write(void *mon, u32 mode, const struct MyStatus *record, u32 eventId, u16 index) GAME_WEAK;
extern void ARC_TOOL_ReadMember(void *dst, u32 archiveID, u32 memberIdx) GAME_WEAK;
extern u32 GFL_USE_GetRandom(u32 range) GAME_WEAK;
extern u32 GF_STANDARD_Rand(void) GAME_WEAK;

/* the record's fields (src/game/arm9/poke_tool_param.h) */
#define PARAM_ITEM      0x06u
#define PARAM_EXP       0x08u
#define PARAM_PP        0x3Au
#define PARAM_PP_UP     0x3Eu
#define PARAM_FORM      0x6Fu
#define PARAM_HP        0xA0u
#define PARAM_MAX_HP    0xA1u

#define REPAIR_HEAP     3u      /* the heap the state layer's calls use (sdk/mod_state.c) */
#define EVO_ARCHIVE     0x13u   /* a/0/1/9: seven rows of (method, argument, species) per species */
#define EVO_SPECIES     649u
#define EVO_ROWS        7u
#define ITEM_EVERSTONE  229u
#define BOXES           24u
#define BOX_SLOTS       30u

/* The moves the game's tutors teach, by the species data's tutor bit
 * (ov021 SCRCMD_POKEMON_FLD_GetTutorMoveId): the three Pledges, Frenzy
 * Plant, Blast Burn, Hydro Cannon and Draco Meteor. */
static const u16 k_tutor_move[7] = { 0x208, 0x207, 0x206, 0x152, 0x133, 0x134, 0x1B2 };

static u16 g_parent[EVO_SPECIES + 1u];  /* the species that evolves into each */
static int g_parent_read;
static u32 g_zone;                      /* the zone the loaded save was made in */
static int g_stirred;                   /* this load's stir_random is done */

static void read_parents(void)
{
    u16 rows[0x2C / 2];         /* EVO_ROWS rows and a halfword */
    u32 s, r;

    memset(g_parent, 0, sizeof g_parent);
    for (s = 1; s <= EVO_SPECIES; s++) {
        memset(rows, 0, sizeof rows);
        ARC_TOOL_ReadMember(rows, EVO_ARCHIVE, s);
        for (r = 0; r < EVO_ROWS; r++) {
            u16 method = rows[r * 3u], target = rows[r * 3u + 2u];

            if (method != 0u && target != 0u && target <= EVO_SPECIES && g_parent[target] == 0u) {
                g_parent[target] = (u16)s;
            }
        }
    }
    g_parent_read = 1;
}

/* Whether a species at a level can know a move: by its own data or an
 * earlier stage's. */
static int can_know(u16 species, u16 form, u16 move, u8 level)
{
    u16 at = species;
    u32 steps, t;

    for (steps = 0; at != 0u && steps < 4u; steps++) {
        u16 at_form = at == species ? form : 0u;

        if (bw_mod_state.species_learns(at, at_form, move, level) > 0) {
            return 1;           /* a level-up move by this level, a TM or HM, an egg move */
        }
        for (t = 0; t < 7u; t++) {
            if (k_tutor_move[t] == move && POKE_TOOL_CheckSpeciesTutorCompat(at, at_form, (s32)t) != 0u) {
                return 1;
            }
        }
        at = at <= EVO_SPECIES ? g_parent[at] : 0u;
    }
    return 0;
}

static int fits(struct ZukanSave *dex, u16 species, const BwZeroEgg *egg)
{
    u32 level, i;

    if (ZUKAN_SAVE_IsCaught(dex, species) == 0u) {
        return 0;
    }
    if (egg->exp > POKE_TOOL_GetExpForLevel(species, egg->form, 100)) {
        return 0;
    }
    level = POKE_TOOL_CalcLevelFromExp(species, egg->form, egg->exp);
    for (i = 0; i < 4u; i++) {
        if (egg->moves[i] != 0u && !can_know(species, egg->form, egg->moves[i], (u8)level)) {
            return 0;
        }
    }
    return 1;
}

/* Whether a method of the evolution data needs its level and nothing else
 * (SHINKA_CHECK_CheckEvolution): the level, the level with the Attack above,
 * equal to or below the Defense (the three of them: one always holds), by the
 * personality value (two halves), and Ninjask's.  Not the level of one gender
 * (23, 24): the egg does not say which it was. */
static int by_level(u16 method)
{
    return method == 4u || (method >= 9u && method <= 14u);
}

/* Whether the species has evolved by the egg's level into one that fits. */
static int grown_out(u16 species, const BwZeroEgg *egg, const u8 *fit)
{
    u16 rows[0x2C / 2];
    u32 level = POKE_TOOL_CalcLevelFromExp(species, egg->form, egg->exp), r;

    memset(rows, 0, sizeof rows);
    ARC_TOOL_ReadMember(rows, EVO_ARCHIVE, species);
    for (r = 0; r < EVO_ROWS; r++) {
        u16 target = rows[r * 3u + 2u];

        if (by_level(rows[r * 3u]) && rows[r * 3u + 1u] <= level && target != 0u && target <= EVO_SPECIES
            && fit[target]) {
            return 1;
        }
    }
    return 0;
}

/* fit[species] for every species: whether the evidence leaves it.  How many
 * it leaves.  (The species and moves the game itself has: the state layer's
 * learn data ends there, so an egg with a mod's move or species fits none.) */
static u32 fit_all(struct ZukanSave *dex, const BwZeroEgg *egg, u8 fit[EVO_SPECIES + 1u])
{
    u8 all[EVO_SPECIES + 1u];
    u32 s, n = 0;

    all[0] = 0;
    for (s = 1; s <= EVO_SPECIES; s++) {
        all[s] = (u8)fits(dex, (u16)s, egg);
    }
    fit[0] = 0;
    for (s = 1; s <= EVO_SPECIES; s++) {
        fit[s] = (u8)(all[s] && (egg->item == ITEM_EVERSTONE || !grown_out((u16)s, egg, all)));
        n += fit[s];
    }
    return n;
}

/* The one species the evidence leaves, or 0; *count takes how many fit. */
static u16 species_of(struct ZukanSave *dex, const BwZeroEgg *egg, u32 *count, u16 *first_two)
{
    u8 fit[EVO_SPECIES + 1u];
    u32 s, n = 0;
    u16 found = 0;

    (void)fit_all(dex, egg, fit);
    for (s = 1; s <= EVO_SPECIES; s++) {
        if (fit[s]) {
            if (n < 2u) {
                first_two[n] = (u16)s;
            }
            n++;
            found = (u16)s;
        }
    }
    *count = n;
    return n == 1u ? found : 0u;
}

/* What the Pokedex says of one of two states (male or female, plain or
 * shiny): 0 or 1 when it has seen only that one, 2 when it cannot say. */
static u32 dex_gender(struct ZukanSave *dex, u16 species, u32 form)
{
    u32 male = ZUKAN_SAVE_HasSeenGenderForm(dex, species, 0, 0, form) == 1u ||
               ZUKAN_SAVE_HasSeenGenderForm(dex, species, 0, 1, form) == 1u;
    u32 female = ZUKAN_SAVE_HasSeenGenderForm(dex, species, 1, 0, form) == 1u ||
                 ZUKAN_SAVE_HasSeenGenderForm(dex, species, 1, 1, form) == 1u;

    return male && !female ? 0u : female && !male ? 1u : 2u;
}

static u32 dex_shiny(struct ZukanSave *dex, u16 species, u32 form)
{
    u32 plain = ZUKAN_SAVE_HasSeenGenderForm(dex, species, 0, 0, form) == 1u ||
                ZUKAN_SAVE_HasSeenGenderForm(dex, species, 1, 0, form) == 1u;
    u32 shiny = ZUKAN_SAVE_HasSeenGenderForm(dex, species, 0, 1, form) == 1u ||
                ZUKAN_SAVE_HasSeenGenderForm(dex, species, 1, 1, form) == 1u;

    return shiny && !plain ? 1u : 0u;
}

/* The egg's Pokemon, made in `pp` (a party record) as the game makes a
 * gift, with what the egg kept. */
static void rebuild(struct GameData *gd, struct ZukanSave *dex, struct PokemonParam *pp, u16 species,
                    const BwZeroEgg *egg, u32 hp, u32 status, int full_hp)
{
    struct MyStatus *me = GAME_DATA_GetMyStatus(gd);
    u32 id = MYSTATUS_GetId(me);
    u32 level = POKE_TOOL_CalcLevelFromExp(species, egg->form, egg->exp);
    u32 place = ZONEDATA_GetPlaceNameId(g_zone);
    u32 shiny = dex_shiny(dex, species, egg->form);
    u32 personality = POKE_TOOL_CreatePersonalRnd(id, species, egg->form, (int)dex_gender(dex, species, egg->form),
                                                  (int)GFL_USE_GetRandom(2), shiny ? 1 : 0);
    u32 i, max_hp;

    POKE_TOOL_SetupPartyParamEx(pp, species, (u16)level, id, 0xFFFFFFFFu, personality);
    POKE_TOOL_SetPartyValue(pp, PARAM_FORM, egg->form);
    POKE_TOOL_SetPartyValue(pp, PARAM_ITEM, egg->item);
    SAVE_EVENT_Write(pp, 0, me, place, (u16)REPAIR_HEAP);
    POKE_TOOL_SetPartyValue(pp, PARAM_EXP, egg->exp);
    for (i = 0; i < 4u; i++) {
        POKE_TOOL_SetMoveSlot(pp, egg->moves[i], i);
        POKE_TOOL_SetPartyValue(pp, PARAM_PP_UP + i, egg->pp_ups[i]);
        POKE_TOOL_SetPartyValue(pp, PARAM_PP + i, egg->pp[i]);
    }
    POKE_TOOL_RecalcParam(pp);
    max_hp = POKE_TOOL_GetPartyValue(pp, PARAM_MAX_HP, 0);
    if (full_hp || hp > max_hp) {
        hp = max_hp;
    }
    POKE_TOOL_SetPartyValue(pp, PARAM_HP, hp);
    POKE_TOOL_SetStatusCondition(pp, full_hp || hp == 0u ? 0u : status);
}

static int have_game(void)
{
    return GAME_DATA_GetMyParty != NULL && GAME_DATA_GetBoxManager != NULL && GAME_DATA_GetMyStatus != NULL
           && ZONEDATA_GetPlaceNameId != NULL && MYSTATUS_GetId != NULL && POKEPARTY_GetCount != NULL
           && POKEPARTY_GetMember != NULL && BOX_SAVEDATA_GetPokemon != NULL && ZUKAN_SAVE_GetFromGameData != NULL
           && ZUKAN_SAVE_IsCaught != NULL && ZUKAN_SAVE_HasSeenGenderForm != NULL && POKE_TOOL_GetPartyValue != NULL
           && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_GetStatusCondition != NULL
           && POKE_TOOL_SetStatusCondition != NULL && POKE_TOOL_SetMoveSlot != NULL && POKE_TOOL_RecalcParam != NULL
           && POKE_TOOL_CalcLevelFromExp != NULL && POKE_TOOL_GetExpForLevel != NULL
           && POKE_TOOL_CreatePersonalRnd != NULL && POKE_TOOL_SetupPartyParamEx != NULL
           && POKE_TOOL_CheckSpeciesTutorCompat != NULL && SAVE_EVENT_Write != NULL && ARC_TOOL_ReadMember != NULL
           && GFL_USE_GetRandom != NULL && GF_STANDARD_Rand != NULL && &bw_mod_state != NULL && bw_mod_state.species_learns != NULL
           /* (and the state layer reads the game's species data: it is bound to the loaded game) */
           && bw_mod_state.species_learns(1, 0, 33, 1) >= 0;
}

/*
 * The game's random source, moved on by the clock.  When a save loads it
 * stands at the same place in every game: it is seeded at the start from
 * counters that are equal at each start of the port, and nothing has drawn
 * from it since (two runs on different days made the same Pokemon).  So
 * every rebuilt Pokemon would get one nature and one set of individual
 * values.  Once per load, before the first rebuild.
 */
static void stir_random(void)
{
    u32 n = (u32)time(NULL) & 0xFFFFu, i;

    for (i = 0; i < n; i++) {
        (void)GFL_USE_GetRandom(0);
    }
    /* (and the second generator, which gives the individual values: it
     * was seeded from the first at the start) */
    n = GFL_USE_GetRandom(0x10000);
    for (i = 0; i < n; i++) {
        (void)GF_STANDARD_Rand();
    }
}

/* The egg in `pp` (its party record) or `box` (its Box record) becomes the
 * species, with what it kept. */
static void rebuild_at(struct GameData *gd, struct ZukanSave *dex, struct PokemonParam *pp, struct BoxPokemon *box,
                       u16 species, const BwZeroEgg *egg)
{
    union {
        u32 align;
        u8 bytes[PARTY_RECORD + 0x24u];
    } made;

    if (!g_stirred) {
        g_stirred = 1;
        stir_random();
    }
    if (pp != NULL) {
        rebuild(gd, dex, pp, species, egg, POKE_TOOL_GetPartyValue(pp, PARAM_HP, 0),
                POKE_TOOL_GetStatusCondition(pp), 0);
    } else {
        /* a Box record is a party record's first part: made as a party
         * record, as the game's own gift to a Box is */
        memset(&made, 0, sizeof made);
        rebuild(gd, dex, (struct PokemonParam *)(void *)made.bytes, species, egg, 0, 0, 1);
        memcpy(box, made.bytes, BOX_RECORD);
    }
}

/* One egg: `pp` its party record, or `box` its Box record. */
static int repair_one(struct GameData *gd, struct ZukanSave *dex, struct PokemonParam *pp, struct BoxPokemon *box,
                      const char *where, u32 a, u32 b)
{
    BwZeroEgg egg;
    u16 two[2] = { 0, 0 };
    u32 count = 0;
    u16 species;

    if (!bw_zero_egg_read(pp != NULL ? (const u8 *)pp : (const u8 *)box, &egg)) {
        return -1;
    }
    if (!g_parent_read) {
        read_parents();
    }
    species = species_of(dex, &egg, &count, two);
    fprintf(stderr, "eidos: Bad Egg of the binding move fault in %s %u slot %u: Exp %u, moves %u %u %u %u, %u species fit",
            where, (unsigned)a, (unsigned)b, (unsigned)egg.exp, (unsigned)egg.moves[0], (unsigned)egg.moves[1],
            (unsigned)egg.moves[2], (unsigned)egg.moves[3], (unsigned)count);
    if (species == 0u) {
        if (count >= 2u) {
            fprintf(stderr, " (%u, %u%s)", (unsigned)two[0], (unsigned)two[1], count > 2u ? ", ..." : "");
        }
        fprintf(stderr, ": left as it is\n");
        return 0;
    }
    rebuild_at(gd, dex, pp, box, species, &egg);
    fprintf(stderr, ": it was species %u, rebuilt at level %u\n", (unsigned)species,
            (unsigned)POKE_TOOL_CalcLevelFromExp(species, egg.form, egg.exp));
    return 1;
}

/* How many stages a species stands above its line's first. */
static u32 stage_of(u16 species)
{
    u32 n = 0;

    while (species != 0u && species <= EVO_SPECIES && g_parent[species] != 0u && n < 4u) {
        species = g_parent[species];
        n++;
    }
    return n;
}

int bw_egg_repair_fits(const void *record, u16 *species, int cap)
{
    void *gd = bw_mod_state_game_data != NULL ? bw_mod_state_game_data() : NULL;
    struct ZukanSave *dex;
    BwZeroEgg egg;
    u8 fit[EVO_SPECIES + 1u];
    int n, k = 0, stage;
    u32 s;

    if (gd == NULL || !bw_zero_egg_read((const u8 *)record, &egg) || !have_game()) {
        return 0;
    }
    dex = (struct ZukanSave *)ZUKAN_SAVE_GetFromGameData(gd);
    if (dex == NULL) {
        return 0;
    }
    if (!g_parent_read) {
        read_parents();
    }
    n = (int)fit_all(dex, &egg, fit);
    for (stage = 4; stage >= 0; stage--) {
        for (s = 1; s <= EVO_SPECIES && k < cap; s++) {
            if (fit[s] && stage_of((u16)s) == (u32)stage) {
                species[k++] = (u16)s;
            }
        }
    }
    return n;
}

int bw_egg_repair_as(void *record, int party, u16 species)
{
    void *gd = bw_mod_state_game_data != NULL ? bw_mod_state_game_data() : NULL;
    struct ZukanSave *dex;
    BwZeroEgg egg;

    if (gd == NULL || species == 0u || species > EVO_SPECIES || !bw_zero_egg_read((const u8 *)record, &egg)
        || !have_game()) {
        return 0;
    }
    dex = (struct ZukanSave *)ZUKAN_SAVE_GetFromGameData(gd);
    if (!g_parent_read) {
        read_parents();
    }
    if (dex == NULL || !fits(dex, species, &egg)) {
        return 0;
    }
    rebuild_at((struct GameData *)gd, dex, party ? (struct PokemonParam *)record : NULL,
               party ? NULL : (struct BoxPokemon *)record, species, &egg);
    fprintf(stderr, "eidos: Bad Egg of the binding move fault restored as species %u, the player's pick, level %u\n",
            (unsigned)species, (unsigned)POKE_TOOL_CalcLevelFromExp(species, egg.form, egg.exp));
    return 1;
}

int bw_egg_repair_save_loaded(void *game_data, u32 zone, int *rebuilt)
{
    struct GameData *gd = (struct GameData *)game_data;
    struct ZukanSave *dex;
    struct Party *party;
    void *boxes;
    int found = 0, done = 0, r;
    u32 n, i, k;

    if (rebuilt != NULL) {
        *rebuilt = 0;
    }
    if (gd == NULL || !have_game()) {
        return 0;
    }
    dex = (struct ZukanSave *)ZUKAN_SAVE_GetFromGameData(gd);
    party = (struct Party *)GAME_DATA_GetMyParty(gd);
    boxes = GAME_DATA_GetBoxManager(gd);
    if (dex == NULL) {
        return 0;
    }
    g_zone = zone;
    g_stirred = 0;
    n = party != NULL ? POKEPARTY_GetCount(party) : 0u;
    for (i = 0; i < n && i < 6u; i++) {
        r = repair_one(gd, dex, POKEPARTY_GetMember(party, i), NULL, "party", 1, i + 1u);
        found += r >= 0;
        done += r > 0;
    }
    for (i = 0; boxes != NULL && i < BOXES; i++) {
        for (k = 0; k < BOX_SLOTS; k++) {
            r = repair_one(gd, dex, NULL, BOX_SAVEDATA_GetPokemon((struct GameData *)boxes, i, k), "Box", i + 1u,
                           k + 1u);
            found += r >= 0;
            done += r > 0;
        }
    }
    if (rebuilt != NULL) {
        *rebuilt = done;
    }
    return found;
}
