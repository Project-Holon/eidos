/*
 * sdk/species_ability.c -- a species' abilities past 255 (species_ability.h).
 *
 * The stats record of a species or form (a/0/1/6) has a byte for each of its
 * three abilities.  A mod's line gives the whole numbers.  The game reads
 * every record through POKE_PERSONAL_LoadData, which knows the species, and
 * every ability out of one through POKE_PERSONAL_GetParam, which has the
 * record alone: so the first writes the numbers into the loaded copy and the
 * second reads them there.  The low bytes go to the record's own three; the
 * high bytes to the 24 bits of the tutor word above the eight tutor moves,
 * and one of the record's three unused bits says they are there.  The file
 * itself stays the game's format, and a record without a line is the file's.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_loader.h"
#include "mod_rule.h"
#include "game_numbers.h"
#include "mod_table.h"
#include "port.h"
#include "species_ability.h"
#include "vfs.h"

#define STATS_ARCHIVE  "a/0/1/6"
#define PARAM_ABILITY1 26u
#define PARAM_TUTORS   43u
#define ROW_FIRST      256u

typedef struct Row {
    u16 species, form;
    u16 ability[3];
    int mod;                            /* its place in the load order */
    void *when;                         /* `if=[...]` (sdk/mod_rule.h), NULL: always */
} Row;

static Row *g_rows;
static u32  g_n, g_cap;
static int  g_mod;                      /* the mod whose file is read */
static char g_ns[64];                   /* and the name its settings go by */

/* ------------------------------------------------------------------ */
/* The lines                                                           */
/* ------------------------------------------------------------------ */

void bw_species_ability_clear(void)
{
    u32 i;

    for (i = 0; i < g_n; i++) {
        bw_rule_condition_free(g_rows[i].when);
    }
    g_n = 0;
}

static int refuse(char *why, int size, const char *text)
{
    if (why != NULL && size > 0) {
        snprintf(why, (size_t)size, "%s", text);
    }
    return -1;
}

static const char *number(const char *s, unsigned long most, unsigned long *v)
{
    char *e;

    while (*s == ' ' || *s == '\t' || *s == ',') {
        s++;
    }
    if (!isdigit((unsigned char)*s)) {
        return NULL;
    }
    *v = strtoul(s, &e, 10);
    return *v <= most ? e : NULL;
}

int bw_species_ability_line(const char *line, char *why, int why_size)
{
    unsigned long species, form = 0, a[3] = { 0, 0, 0 };
    const char *s = line, *end;
    void *when = NULL;
    u32 i;

    while (isspace((unsigned char)*s)) {
        s++;
    }
    if (*s == '\0' || *s == '#') {
        return 1;
    }
    if ((s = number(s, 2047u, &species)) == NULL || species == 0u) {
        return refuse(why, why_size, "the line starts with a species, 1 to 2047");
    }
    if (*s == '.' && (s = number(s + 1, 255u, &form)) == NULL) {
        return refuse(why, why_size, "a form is 0 to 255");
    }
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (*s++ != '=') {
        return refuse(why, why_size, "expected `<species> = <first> <second> <hidden>`");
    }
    for (i = 0; i < 3u; i++) {
        if ((s = number(s, 0xFFFEu, &a[i])) == NULL) {
            return refuse(why, why_size, "expected three abilities, each 0 to 65534");
        }
    }
    while (isspace((unsigned char)*s)) {
        s++;
    }
    if (a[0] == 0u) {
        return refuse(why, why_size, "the first ability cannot be 0");
    }
    if (strncmp(s, "if=[", 4) == 0) {
        int depth = 1;

        s += 4;
        for (end = s; *end != '\0' && (depth += *end == '[' ? 1 : *end == ']' ? -1 : 0) > 0; end++) {
        }
        if (*end == '\0') {
            return refuse(why, why_size, "`if=[` without its `]`");
        }
        when = bw_rule_condition_new(s, (u32)(end - s), g_ns, why, (size_t)(why_size > 0 ? why_size : 0));
        if (when == NULL) {
            return -1;
        }
        for (s = end + 1; isspace((unsigned char)*s); s++) {
        }
    }
    if (*s != '\0' && *s != '#') {
        bw_rule_condition_free(when);
        return refuse(why, why_size, "expected three abilities, then at most one `if=[...]`");
    }
    /* (a mod's line with no condition is the last word of that mod: another one takes its place) */
    for (i = 0; i < g_n && (when != NULL || g_rows[i].when != NULL || g_rows[i].mod != g_mod || g_rows[i].species != species
                            || g_rows[i].form != form); i++) {
    }
    if (i == g_cap) {
        Row *v = (Row *)realloc(g_rows, (g_cap != 0u ? g_cap * 2u : ROW_FIRST) * sizeof *v);

        if (v == NULL) {
            bw_rule_condition_free(when);
            return refuse(why, why_size, "no memory");
        }
        g_rows = v;
        g_cap = g_cap != 0u ? g_cap * 2u : ROW_FIRST;
    }
    g_rows[i].species = (u16)species;
    g_rows[i].form = (u16)form;
    g_rows[i].mod = g_mod;
    g_rows[i].when = when;
    g_rows[i].ability[0] = (u16)a[0];
    g_rows[i].ability[1] = (u16)a[1];
    g_rows[i].ability[2] = (u16)a[2];
    g_n = i == g_n ? g_n + 1u : g_n;
    return 0;
}

void bw_species_ability_load(void)
{
    u32 m;

    bw_species_ability_clear();
    for (m = bw_mod_count(); m-- > 0u;) {       /* (the later mod's lines are asked first) */
        const char *root = bw_mod_root_at(m);
        char path[1200], line[512], why[160];
        FILE *f;
        int n = 0;

        if (root == NULL || bw_mod_table_path(path, sizeof path, root, "species_abilities.txt") != 0
            || (f = fopen(path, "rb")) == NULL) {
            continue;
        }
        g_mod = (int)m;
        if (bw_mod_loader_ns_of(root, g_ns, sizeof g_ns) != 0) {
            g_ns[0] = '\0';
        }
        while (fgets(line, sizeof line, f) != NULL) {
            n++;
            if (bw_species_ability_line(line, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            }
        }
        fclose(f);
    }
}

/* ------------------------------------------------------------------ */
/* The game's record (arm9 poke_personal.c)                            */
/* ------------------------------------------------------------------ */

typedef struct PersonalData {
    u8  baseHp, baseAttack, baseDefense, baseSpeed, baseSpAttack, baseSpDefense;
    u8  type1, type2;
    u8  catchRate;
    u8  evoStage;
    u16 evHp : 2;
    u16 evAttack : 2;
    u16 evDefense : 2;
    u16 evSpeed : 2;
    u16 evSpAttack : 2;
    u16 evSpDefense : 2;
    u16 staticSprite : 1;
    u16 wide : 1;               /* the game's 3 unused bits: the tutor word holds the abilities' high bytes */
    u16 reserved : 2;
    u16 heldItemCommon, heldItemRare, heldItemDream;
    u8  genderRatio, eggCycles, baseFriendship, growthRate, eggGroup1, eggGroup2;
    u8  ability1, ability2, hiddenAbility;
    u8  escapeRate;
    u16 formStatsIndex, formSpriteIndex;
    u8  formCount;
    u8  color : 6;
    u8  spriteFlip : 1;
    u8  formSpriteShared : 1;
    u16 baseExp, height, weight;
    u32 tmFlags1, tmFlags2, tmFlags3, tmFlags4;
    u32 tutorFlags;
#if defined(EIDOS_BW2)
    u32 tutorShopFlags[4];
#endif
} PersonalData;

typedef char PersonalDataSize[sizeof(PersonalData) == GAME_STATS_BYTES ? 1 : -1];

#if defined(TEST_RECORD)
extern void TEST_RECORD(u32 id, void *dst, u32 size);           /* tests/test_species_ability.c */
#endif

static void put_abilities(PersonalData *d, u32 species, int form)
{
    static int asking;                  /* (a condition that reads a Pokemon comes here again) */
    u32 i;

    d->wide = 0;
    for (i = 0; i < g_n; i++) {
        const Row *r = &g_rows[i];

        if (r->species == species && (int)r->form == form) {
            if (r->when != NULL) {
                int holds;

                if (asking) {
                    continue;
                }
                asking = 1;
                holds = bw_rule_condition_holds(r->when, NULL);
                asking = 0;
                if (!holds) {
                    continue;
                }
            }
            d->wide = 1;
            d->ability1 = (u8)r->ability[0];
            d->ability2 = (u8)r->ability[1];
            d->hiddenAbility = (u8)r->ability[2];
            d->tutorFlags = (d->tutorFlags & 0xFFu) | (u32)(r->ability[0] >> 8) << 8 | (u32)(r->ability[1] >> 8) << 16
                            | (u32)(r->ability[2] >> 8) << 24;
            return;
        }
    }
}

/* The record of a species or a form, all zero where the file has none: a save
 * can hold a Pokemon of a mod that is off, and the game's own reader stops the
 * game at a number past its file. */
static void read_record(u32 id, PersonalData *d)
{
#if defined(TEST_RECORD)
    TEST_RECORD(id, d, sizeof *d);
#else
    BwArcFile arc;

    memset(d, 0, sizeof *d);
    if (bw_arc_open(&arc, STATS_ARCHIVE) == 0) {
        if (bw_arc_read_member(&arc, id, d, sizeof *d) != (long)sizeof *d) {
            memset(d, 0, sizeof *d);
        }
        bw_arc_close(&arc);
    }
#endif
}

u32 POKE_PERSONAL_GetFormDataId(u32 species, s32 form)
{
    PersonalData d;

    if (species == 650u || species == 651u) {   /* (an Egg) */
        return 0;
    }
    if (form == 0) {
        return species;
    }
    read_record(species, &d);
    return d.formStatsIndex == 0u || (s32)d.formCount <= form ? species : (u16)(d.formStatsIndex + form - 1);
}

void POKE_PERSONAL_LoadData(u32 species, int form, void *dst)
{
    read_record(POKE_PERSONAL_GetFormDataId(species, form), (PersonalData *)dst);
    put_abilities((PersonalData *)dst, species, form);
}

static u32 ability_of(const PersonalData *d, u32 which, u32 low)
{
    return d->wide ? low | ((d->tutorFlags >> (8u + 8u * which)) & 0xFFu) << 8 : low;
}

u32 POKE_PERSONAL_GetParam(const struct PersonalData *data, u32 field)
{
    switch (field) {
    case 0: return data->baseHp;
    case 1: return data->baseAttack;
    case 2: return data->baseDefense;
    case 3: return data->baseSpeed;
    case 4: return data->baseSpAttack;
    case 5: return data->baseSpDefense;
    case 6: return data->type1;
    case 7: return data->type2;
    case 8: return data->catchRate;
    case 9: return data->baseExp;
    case 10: return data->evHp;
    case 11: return data->evAttack;
    case 12: return data->evDefense;
    case 13: return data->evSpeed;
    case 14: return data->evSpAttack;
    case 15: return data->evSpDefense;
    case 16: return data->staticSprite;
    case 17: return data->heldItemCommon;
    case 18: return data->heldItemRare;
    case 19: return data->heldItemDream;
    case 20: return data->genderRatio;
    case 21: return data->eggCycles;
    case 22: return data->baseFriendship;
    case 23: return data->growthRate;
    case 24: return data->eggGroup1;
    case 25: return data->eggGroup2;
    case 29: return data->escapeRate;
    case 30: return data->formStatsIndex;
    case 31: return data->formSpriteIndex;
    case 32: return data->formCount;
    case 33: return data->color;
    case 34: return data->spriteFlip;
    case 35: return data->formSpriteShared;
    case 36: return data->evoStage;
    case 37: return data->height;
    case 38: return data->weight;
    case 39: return data->tmFlags1;
    case 40: return data->tmFlags2;
    case 41: return data->tmFlags3;
    case 42: return data->tmFlags4;
    case PARAM_ABILITY1:      return ability_of(data, 0u, data->ability1);
    case PARAM_ABILITY1 + 1u: return ability_of(data, 1u, data->ability2);
    case PARAM_ABILITY1 + 2u: return ability_of(data, 2u, data->hiddenAbility);
    case PARAM_TUTORS:        return data->wide ? data->tutorFlags & 0xFFu : data->tutorFlags;
#if defined(EIDOS_BW2)
    case 44: return data->tutorShopFlags[0];
    case 45: return data->tutorShopFlags[1];
    case 46: return data->tutorShopFlags[2];
    case 47: return data->tutorShopFlags[3];
#endif
    }
    return 0;
}
