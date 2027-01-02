/*
 * sdk/evolutions.c -- evolutions a mod adds (evolutions.h).
 *
 * The game keeps seven rows for a species (a/0/1/9), each with one method, and
 * asks SHINKA_CHECK_CheckEvolution which of them holds: after a battle, for an
 * item, after a trade, and for the party list's words beside each Pokemon.
 * Here the mods' lines are tried first, then the game's rows as the game does.
 * A line can have several conditions, can hold for one form alone and can name
 * the form of the target.  The form waits here until the species changes
 * (POKE_TOOL_ChangeSpecies, which the scene calls on a copy for its picture and
 * then on the Pokemon itself).
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "evolutions.h"
#include "battle_handlers.h"
#include "mod_table.h"
#include "mon_deeds.h"
#include "long_name.h"
#include "mod_state.h"
#include "type_icons.h"
#include "vfs.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

#define ANY_FORM   0xFFFFu
#define LIST_MOST  25u                  /* every nature */

enum { BY_LEVEL, BY_TRADE, BY_ITEM, BY_ANY };
enum { C_HAPPINESS = 1, C_KNOWS = 2, C_KNOWS_TYPE = 4, C_HOLD = 8, C_DAY = 16, C_NIGHT = 32, C_HOUR = 64, C_MALE = 128,
       C_FEMALE = 256, C_RAIN = 512, C_PARTY = 1024, C_PARTY_TYPE = 2048, C_NATURE = 4096, C_ZONE = 8192, C_CHANCE = 16384, C_STEPS = 1 << 15,
       C_USED = 1 << 16, C_CRITS = 1 << 17, C_TAKEN = 1 << 18, C_RECOIL = 1 << 19, C_KO = 1 << 20, C_BAG = 1 << 21,
       C_PAY = 1 << 22, C_MOON = 1 << 23, C_COOP = 1 << 24, C_PARTNER = 1 << 25, C_UPSIDE = 1 << 26, C_SPIN = 1 << 27 };
#define C_DEEDS (C_STEPS | C_USED | C_CRITS | C_RECOIL | C_KO)

typedef struct Line {
    u16 species, form, target, target_form;
    u16 trigger, what;                  /* the level, the item, or the species it is traded for; 0 any */
    u32 conds;
    u16 happiness, knows, hold, party;
    u8  knows_type, party_type, hour_from, hour_to, chance, natures, zones;
    u16 nature[LIST_MOST], zone[LIST_MOST];
    u32 steps;
    u16 crits, taken, recoil;
    struct { u16 what, times; } used, ko, bag;
    s8  spin;                           /* 1 right, -1 left, 0 either way */
} Line;

static Line *g_line;
static u32  g_n, g_cap;

/* ------------------------------------------------------------------ */
/* The lines                                                           */
/* ------------------------------------------------------------------ */

void bw_evolutions_clear(void)
{
    g_n = 0;
}

static int refuse(char *why, int size, const char *text, const char *word)
{
    if (why != NULL && size > 0) {
        snprintf(why, (size_t)size, text, word);
    }
    return -1;
}

/* `s` from its start to `end`, whole: a number up to `most`. */
static int number(const char *s, const char *end, u32 most, u32 *v)
{
    char *e;
    unsigned long n;

    if (s >= end || !isdigit((unsigned char)*s)) {
        return -1;
    }
    n = strtoul(s, &e, 10);
    if (e != end || n > most) {
        return -1;
    }
    *v = (u32)n;
    return 0;
}

/* `<species>[.<form>]` */
static int mon(const char *s, const char *end, u16 *species, u16 *form)
{
    const char *dot = memchr(s, '.', (size_t)(end - s));
    u32 a, b;

    if (number(s, dot != NULL ? dot : end, 2047u, &a) != 0 || a == 0u || (dot != NULL && number(dot + 1, end, 255u, &b) != 0)) {
        return -1;
    }
    *species = (u16)a;
    *form = dot != NULL ? (u16)b : *form;
    return 0;
}

/* Numbers with commas between: how many, -1 for none or too many. */
static int list(const char *s, const char *end, u32 most, u16 *out)
{
    int n = 0;

    while (s < end) {
        const char *c = memchr(s, ',', (size_t)(end - s));
        u32 v;

        if (n == (int)LIST_MOST || number(s, c != NULL ? c : end, most, &v) != 0) {
            return -1;
        }
        out[n++] = (u16)v;
        s = c != NULL ? c + 1 : end;
    }
    return n > 0 ? n : -1;
}

static int type_of(const char *s, const char *end, u8 *out)
{
    u32 v;
    int t;

    if (number(s, end, 29u, &v) == 0) {
        *out = (u8)v;
        return 0;
    }
    /* (the game's types by their names too, as the other tables) */
    if (bw_bh_key_word(BW_BH_KEY_TYPE, s, (size_t)(end - s), &t) != 0) {
        return -1;
    }
    *out = (u8)t;
    return 0;
}

/* `<number>[:<times>]`: 0, or -1. */
static int times(const char *s, const char *end, u32 most, u16 *what, u16 *n)
{
    const char *colon = memchr(s, ':', (size_t)(end - s));
    u32 a = 0, b = 1;

    if (number(s, colon != NULL ? colon : end, most, &a) != 0 || a == 0u
        || (colon != NULL && (number(colon + 1, end, 9999u, &b) != 0 || b == 0u))) {
        return -1;
    }
    *what = (u16)a;
    *n = (u16)b;
    return 0;
}

/* One word after the target: 0, or -1. */
static int word(Line *l, const char *s, const char *end, int *triggers)
{
    const char *eq = memchr(s, '=', (size_t)(end - s));
    const size_t n = (size_t)((eq != NULL ? eq : end) - s);
    const char *v = eq != NULL ? eq + 1 : end;
    u32 x = 0;
    int k;

#define IS(name) (n == sizeof(name) - 1u && memcmp(s, name, n) == 0)
    if (IS("level") || IS("trade") || IS("item")) {
        (*triggers)++;
        l->trigger = IS("level") ? BY_LEVEL : IS("trade") ? BY_TRADE : BY_ITEM;
        if (eq == NULL) {
            return l->trigger == BY_ITEM ? -1 : 0;
        }
        k = number(v, end, l->trigger == BY_LEVEL ? 100u : l->trigger == BY_TRADE ? 2047u : 0xFFFEu, &x);
        l->what = (u16)x;
        return k == 0 && x != 0u ? 0 : -1;
    }
    if (eq == NULL) {
        const u32 c = IS("day") ? C_DAY : IS("night") ? C_NIGHT : IS("male") ? C_MALE : IS("female") ? C_FEMALE : IS("rain") ? C_RAIN
                      : IS("coop") ? C_COOP : IS("partner") ? C_PARTNER : IS("upside_down") ? C_UPSIDE : IS("spin") ? C_SPIN : 0;

        l->conds |= c;
        return c != 0u ? 0 : -1;
    }
    if (IS("happiness")) {
        l->conds |= C_HAPPINESS;
        k = number(v, end, 255u, &x);
        l->happiness = (u16)x;
        return k;
    }
    if (IS("knows")) {
        l->conds |= C_KNOWS;
        k = number(v, end, 0xFFFEu, &x);
        l->knows = (u16)x;
        return k == 0 && x != 0u ? 0 : -1;
    }
    if (IS("hold")) {
        l->conds |= C_HOLD;
        k = number(v, end, 0xFFFEu, &x);
        l->hold = (u16)x;
        return k == 0 && x != 0u ? 0 : -1;
    }
    if (IS("party")) {
        l->conds |= C_PARTY;
        k = number(v, end, 2047u, &x);
        l->party = (u16)x;
        return k == 0 && x != 0u ? 0 : -1;
    }
    if (IS("chance")) {
        l->conds |= C_CHANCE;
        k = number(v, end, 100u, &x);
        l->chance = (u8)x;
        return k;
    }
    if (IS("steps")) {
        l->conds |= C_STEPS;
        return number(v, end, 9999999u, &l->steps);
    }
    if (IS("crits") || IS("damage_taken") || IS("recoil")) {
        l->conds |= IS("crits") ? C_CRITS : IS("recoil") ? C_RECOIL : C_TAKEN;
        k = number(v, end, 9999u, &x);
        *(IS("crits") ? &l->crits : IS("recoil") ? &l->recoil : &l->taken) = (u16)x;
        return k;
    }
    if (IS("used")) {
        l->conds |= C_USED;
        return times(v, end, 0xFFFEu, &l->used.what, &l->used.times);
    }
    if (IS("ko")) {
        l->conds |= C_KO;
        return times(v, end, 2047u, &l->ko.what, &l->ko.times);
    }
    if (IS("bag") || IS("pay")) {
        if (l->conds & (C_BAG | C_PAY)) {
            return -1;                  /* (one of the two) */
        }
        l->conds |= IS("bag") ? C_BAG : C_PAY;
        return times(v, end, 0xFFFEu, &l->bag.what, &l->bag.times);
    }
    if (IS("moon")) {
        l->conds |= C_MOON;
        return end - v == 4 && memcmp(v, "full", 4) == 0 ? 0 : -1;
    }
    if (IS("spin")) {
        l->conds |= C_SPIN;
        l->spin = end - v == 5 && memcmp(v, "right", 5) == 0 ? 1 : end - v == 4 && memcmp(v, "left", 4) == 0 ? -1 : 0;
        return l->spin != 0 ? 0 : -1;
    }
    if (IS("knows_type")) {
        l->conds |= C_KNOWS_TYPE;
        return type_of(v, end, &l->knows_type);
    }
    if (IS("party_type")) {
        l->conds |= C_PARTY_TYPE;
        return type_of(v, end, &l->party_type);
    }
    if (IS("hour")) {
        const char *dash = memchr(v, '-', (size_t)(end - v));
        u32 to = 0;

        l->conds |= C_HOUR;
        if (dash == NULL || number(v, dash, 23u, &x) != 0 || number(dash + 1, end, 23u, &to) != 0) {
            return -1;
        }
        l->hour_from = (u8)x;
        l->hour_to = (u8)to;
        return 0;
    }
    if (IS("nature")) {
        l->conds |= C_NATURE;
        k = list(v, end, 24u, l->nature);
        l->natures = (u8)k;
        return k > 0 ? 0 : -1;
    }
    if (IS("zone")) {
        l->conds |= C_ZONE;
        k = list(v, end, 0xFFFEu, l->zone);
        l->zones = (u8)k;
        return k > 0 ? 0 : -1;
    }
#undef IS
    return -1;
}

static const char *word_end(const char *s)
{
    while (*s != '\0' && *s != '#' && !isspace((unsigned char)*s)) {
        s++;
    }
    return s;
}

static const char *skip(const char *s)
{
    while (isspace((unsigned char)*s)) {
        s++;
    }
    return s;
}

int bw_evolution_line(const char *line, char *why, int why_size)
{
    const char *s = skip(line), *e;
    int triggers = 0, stop = 0;
    char bad[64];
    Line l;

    memset(&l, 0, sizeof l);
    l.form = ANY_FORM;
    if (*s == '\0' || *s == '#') {
        return 1;
    }
    for (e = s; isdigit((unsigned char)*e) || *e == '.'; e++) {
    }
    if (mon(s, e, &l.species, &l.form) != 0) {
        return refuse(why, why_size, "the line starts with a species, 1 to 2047, or <species>.<form>%s", "");
    }
    s = skip(e);
    if (*s != '=') {
        return refuse(why, why_size, "expected `<species> = <target> <trigger> [conditions]`%s", "");
    }
    s = skip(s + 1);
    e = word_end(s);
    if (e - s == 4 && strncmp(s, "none", 4) == 0) {
        l.trigger = BY_ANY;             /* (a trigger after it narrows it to that one) */
        stop = 1;
    } else if (mon(s, e, &l.target, &l.target_form) != 0) {
        return refuse(why, why_size, "the target is a species, 1 to 2047, <species>.<form> or none%s", "");
    }
    for (s = skip(e); *s != '\0' && *s != '#'; s = skip(e)) {
        e = word_end(s);
        if (word(&l, s, e, &triggers) != 0) {
            snprintf(bad, sizeof bad, "%.*s", (int)(e - s), s);
            return refuse(why, why_size, "`%s` is no condition, or its value is out of range", bad);
        }
    }
    if (stop ? triggers > 1 : triggers != 1) {
        return refuse(why, why_size, "expected one of level, trade and item=<id>%s", "");
    }
    if (g_n == g_cap) {
        const u32 cap = g_cap != 0u ? g_cap * 2u : 64u;
        Line *v = (Line *)realloc(g_line, cap * sizeof *v);

        if (v == NULL) {
            return refuse(why, why_size, "no memory%s", "");
        }
        g_line = v;
        g_cap = cap;
    }
    g_line[g_n++] = l;
    return 0;
}

void bw_evolutions_load(void)
{
    u32 m;

    bw_evolutions_clear();
    bw_long_name_clear();
    for (m = bw_mod_count(); m-- > 0u;) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[1024], why[160];
        FILE *f;
        int n = 0;

        if (root == NULL || bw_mod_table_path(path, sizeof path, root, "evolutions.txt") != 0
            || (f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            n++;
            if (bw_evolution_line(line, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            }
        }
        fclose(f);
    }
}

/* ------------------------------------------------------------------ */
/* Which one holds                                                     */
/* ------------------------------------------------------------------ */

static int in_list(const u16 *l, u32 n, u32 v)
{
    u32 i;

    for (i = 0; i < n && l[i] != v; i++) {
    }
    return i < n;
}

static int done(const Line *l, const BwEvoAsk *a)
{
    const BwDeed *d = a->deed;
    const u32 c = l->conds;
    u32 i;

    if (d == NULL) {
        return 0;
    }
    if (((c & C_STEPS) && d->steps < l->steps) || ((c & C_CRITS) && d->crits < l->crits)
        || ((c & C_RECOIL) && d->recoil < l->recoil)) {
        return 0;
    }
    if (c & C_USED) {
        for (i = 0; i < 4u && !(d->used[i].what == l->used.what && d->used[i].times >= l->used.times); i++) {
        }
        if (i == 4u) {
            return 0;
        }
    }
    if (c & C_KO) {
        for (i = 0; i < 2u && !(d->ko[i].what == l->ko.what && d->ko[i].times >= l->ko.times); i++) {
        }
        if (i == 2u) {
            return 0;
        }
    }
    return 1;
}

static int holds(const Line *l, const BwEvoAsk *a, u32 share)
{
    const u32 c = l->conds;
    u32 i;

    if (l->trigger == BY_ANY ? 0 : l->trigger == BY_LEVEL ? a->mode != 0u || a->level < l->what
        : l->trigger == BY_TRADE ? a->mode != 1u || (l->what != 0u && a->traded != l->what)
                                 : a->mode < 2u || a->item != l->what) {
        return 0;
    }
    if (((c & C_HAPPINESS) && a->happiness < l->happiness) || ((c & C_HOLD) && a->held != l->hold)
        || ((c & C_DAY) && a->night) || ((c & C_NIGHT) && !a->night) || ((c & C_MALE) && a->sex != 0u)
        || ((c & C_FEMALE) && a->sex != 1u) || ((c & C_RAIN) && !a->rain)
        || ((c & C_NATURE) && !in_list(l->nature, l->natures, a->nature))
        || ((c & C_ZONE) && !in_list(l->zone, l->zones, a->zone))) {
        return 0;
    }
    if (((c & C_DEEDS) && !done(l, a)) || ((c & C_TAKEN) && a->missing < l->taken) || ((c & C_MOON) && !a->moon_full)
        || ((c & C_COOP) && !a->coop) || ((c & C_PARTNER) && !a->partner) || ((c & C_UPSIDE) && !a->upside_down)
        || ((c & C_SPIN) && (a->spin == 0 || (l->spin != 0 && a->spin != l->spin)))
        || ((c & (C_BAG | C_PAY)) && (a->bag == NULL || a->bag(l->bag.what) < (s32)l->bag.times))) {
        return 0;
    }
    if ((c & C_HOUR) && !(l->hour_from <= l->hour_to ? a->hour >= l->hour_from && a->hour <= l->hour_to
                                                     : a->hour >= l->hour_from || a->hour <= l->hour_to)) {
        return 0;
    }
    if (c & C_KNOWS) {
        for (i = 0; i < 4u && a->moves[i] != l->knows; i++) {
        }
        if (i == 4u) {
            return 0;
        }
    }
    if (c & C_KNOWS_TYPE) {
        for (i = 0; i < 4u && (a->moves[i] == 0u || a->move_types[i] != l->knows_type); i++) {
        }
        if (i == 4u) {
            return 0;
        }
    }
    if (((c & C_PARTY) && !a->has(a->ctx, 0, l->party)) || ((c & C_PARTY_TYPE) && !a->has(a->ctx, 1, l->party_type))) {
        return 0;
    }
    /* (of the Pokemon's own number, so the party list and the evolution agree) */
    return !(c & C_CHANCE) || share < l->chance;
}

static struct { u32 item, n; } g_pays;

u32 bw_evolution_pays(u32 *item)
{
    *item = g_pays.item;
    return g_pays.n;
}

int bw_evolution_asks_deeds(u32 species, u32 form)
{
    u32 i;

    for (i = 0; i < g_n; i++) {
        if ((g_line[i].conds & C_DEEDS) != 0u
            && (species == 0u || (g_line[i].species == species && (g_line[i].form == ANY_FORM || g_line[i].form == form)))) {
            return 1;
        }
    }
    return 0;
}

int bw_evolution_find(const BwEvoAsk *ask, u32 *species, u32 *form, int *uses_item)
{
    const u32 roll = (ask->personality >> 8) % 100u;
    u32 i;

    for (i = 0; i < g_n; i++) {
        const Line *l = &g_line[i];

        if (l->target != 0u && l->species == ask->species && (l->form == ANY_FORM || l->form == ask->form) && holds(l, ask, roll)) {
            *species = l->target;
            *form = l->target_form;
            *uses_item = (l->conds & C_HOLD) != 0u;
            g_pays.item = l->bag.what;
            g_pays.n = (l->conds & C_PAY) != 0u ? l->bag.times : 0u;
            return 1;
        }
    }
    return 0;
}

int bw_evolution_stopped(const BwEvoAsk *ask)
{
    u32 i;

    for (i = 0; i < g_n; i++) {
        const Line *l = &g_line[i];

        if (l->target == 0u && l->species == ask->species && (l->form == ANY_FORM || l->form == ask->form)
            && holds(l, ask, (ask->personality >> 8) % 100u)) {
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The game's question (arm9 shinka_check.c)                           */
/* ------------------------------------------------------------------ */

typedef __UINTPTR_TYPE__ uptr;
struct PokemonParam;
struct BoxPokemon;
struct Party;
typedef struct Row { u16 method, param, species; } Row;
typedef struct ClockTime { u32 hour, minute, second; } ClockTime;

enum { P_PERSONALITY = 0x00, P_SPECIES = 0x05, P_HELD = 0x06, P_OT = 0x07, P_HAPPINESS = 0x09, P_BEAUTY = 0x14, P_MOVE1 = 0x36,
       P_EGG = 0x4C, P_SEX = 0x6E, P_FORM = 0x6F, P_NATURE = 0x70, P_LEVEL = 0x9E, P_HP = 0xA0, P_MAX_HP = 0xA1, P_ATTACK = 0xA2, P_DEFENSE = 0xA3,
       P_SPECIES_OR_EGG = 0xAB, P_TYPE1 = 0xAE, P_TYPE2 = 0xAF };
#define HOLD_EVERSTONE 0x40u
#define KADABRA        64u
#define KARRABLAST     588u
#define SHELMET        616u
#define METHOD_LEVEL   4u
#define METHOD_HELD    19u              /* the scene takes the held item */
#define WAZA_TYPE      0u

extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 param, uptr arg) GAME_FN;
extern u32 FILE_UTIL_GetItemParam(u16 item, u16 param, u16 heap) GAME_FN;
extern void SHINKA_CHECK_LoadData(u32 species, Row *rows) GAME_FN;
extern u32 SHINKA_CHECK_KnowsMove(struct PokemonParam *pp, u32 move) GAME_FN;
extern u32 TIMEZONE_IsNight(u32 season) GAME_FN;
extern void GF_STANDARD_GetCachedTime(ClockTime *time) GAME_FN;
extern u32 POKEPARTY_HasSpecies(struct Party *party, u32 species) GAME_FN;
extern u32 POKEPARTY_GetCount(struct Party *party) GAME_FN;
extern struct PokemonParam *POKEPARTY_GetMember(struct Party *party, u32 i) GAME_FN;
extern u32 WAZA_TOOL_GetParam(u32 move, u32 param) GAME_FN;
extern u32 POKE_TOOL_DecodePartyParam(struct PokemonParam *pp) GAME_FN;
extern u32 POKE_TOOL_EncodePartyParam(struct PokemonParam *pp, u32 did) GAME_FN;
extern u32 POKE_TOOL_ChangeBoxSpecies(struct BoxPokemon *box, u32 species) GAME_FN;
extern int POKE_TOOL_ChangeBoxForm(struct BoxPokemon *box, int form) GAME_FN;
extern void POKE_TOOL_RecalcParam(struct PokemonParam *pp) GAME_FN;
extern u32 KEY_GetCont(void) GAME_FN;
#define KEY_RIGHT 0x10u
#define KEY_LEFT  0x20u
#define KEY_DOWN  0x80u
#define KEY_L     0x200u
extern u32 bw_mp_player_count(void) __attribute__((weak));              /* sdk/mp.h */
/* engine/platform: 1 when the device has a sensor for it, with what it says */
extern int eidos_platform_gesture(int *upside_down, int *spin) __attribute__((weak));
/* (the game's own lists, the same in Black and in Black 2) */
static const u16 k_magnetic[3] = { 195, 196, 197 };
#define ZONE_MOSS_ROCK 155u
#define ZONE_ICE_ROCK  203u


/* The form the last answer gives its target. */
static struct { u32 personality, ot, species, form, item, pays; int set; } g_wait;

static u32 value(struct PokemonParam *pp, u32 param)
{
    return POKE_TOOL_GetPartyValue(pp, param, 0);
}

static int party_has(void *ctx, int type, u32 what)
{
    struct Party *party = (struct Party *)ctx;
    u32 i;

    if (party == NULL) {
        return 0;
    }
    for (i = 0; i < POKEPARTY_GetCount(party); i++) {
        struct PokemonParam *pp = POKEPARTY_GetMember(party, i);

        if (value(pp, P_EGG) == 0u && (type ? value(pp, P_TYPE1) == what || value(pp, P_TYPE2) == what
                                            : value(pp, P_SPECIES) == what)) {
            return 1;
        }
    }
    return 0;
}

static s32 bag_count(u32 item)
{
    const BwModState *st = bw_mod_state_table();

    return st != NULL && st->item_count != NULL ? st->item_count((u16)item) : 0;
}

/* Turned upside down, or spun.  A device that can tell says so
 * (engine/platform); on any other the player holds L with Down, or L with Right
 * or Left, while the Pokemon would evolve. */
static void bw_evolution_gesture(int *upside_down, int *spin)
{
    const u32 keys = KEY_GetCont != NULL ? KEY_GetCont() : 0u;

    if (eidos_platform_gesture != NULL && eidos_platform_gesture(upside_down, spin)) {
        return;
    }
    *upside_down = (keys & KEY_L) != 0u && (keys & KEY_DOWN) != 0u;
    *spin = (keys & KEY_L) == 0u ? 0 : (keys & KEY_RIGHT) != 0u ? 1 : (keys & KEY_LEFT) != 0u ? -1 : 0;
}

static u32 mods_line(struct Party *party, struct PokemonParam *pp, u32 mode, uptr arg, u32 season, u32 *method, int *stopped)
{
    BwEvoAsk a;
    ClockTime now = { 0, 0, 0 };
    u32 species, form, i;
    int uses;

    if (g_n == 0u) {
        return 0;
    }
    memset(&a, 0, sizeof a);
    a.species = value(pp, P_SPECIES);
    a.form = value(pp, P_FORM);
    a.personality = value(pp, P_PERSONALITY);
    a.mode = mode;
    a.level = value(pp, P_LEVEL);
    a.happiness = value(pp, P_HAPPINESS);
    a.held = value(pp, P_HELD);
    a.nature = value(pp, P_NATURE);
    a.sex = value(pp, P_SEX);
    for (i = 0; i < 4u; i++) {
        a.moves[i] = value(pp, P_MOVE1 + i);
        a.move_types[i] = a.moves[i] != 0u ? WAZA_TOOL_GetParam(a.moves[i], WAZA_TYPE) : 0xFFu;
    }
    a.traded = mode == 1u && arg != 0u ? value((struct PokemonParam *)arg, P_SPECIES) : 0u;
    a.item = mode >= 2u ? (u32)arg : 0u;
    a.zone = mode == 0u ? (u32)arg : bw_state_zone();
    GF_STANDARD_GetCachedTime(&now);
    a.hour = now.hour;
    a.night = TIMEZONE_IsNight(season) != 0u;
    a.rain = bw_state_field_rain();
    a.deed = bw_deed_of(a.personality, value(pp, P_OT));
    a.missing = value(pp, P_MAX_HP) - value(pp, P_HP);
    a.moon_full = bw_state_clock(4u) == 1;
    a.coop = bw_mp_player_count != NULL && bw_mp_player_count() > 1u;
    a.partner = bw_state_battle_partner() != 0u;
    bw_evolution_gesture(&a.upside_down, &a.spin);
    a.bag = bag_count;
    a.has = party_has;
    a.ctx = party;
    if (!bw_evolution_find(&a, &species, &form, &uses)) {
        *stopped = bw_evolution_stopped(&a);
        return 0;
    }
    g_wait.personality = a.personality;
    g_wait.ot = value(pp, P_OT);
    g_wait.species = species;
    g_wait.form = form;
    g_wait.pays = bw_evolution_pays(&g_wait.item);
    g_wait.set = 1;
    *method = uses ? METHOD_HELD : METHOD_LEVEL;
    return species;
}

/* One of the game's rows after a level-up. */
static int level_row(const Row *r, struct Party *party, struct PokemonParam *pp, uptr zone, u32 season, u32 *method)
{
    const u32 level = value(pp, P_LEVEL), high = value(pp, P_PERSONALITY) >> 16, held = value(pp, P_HELD);
    const int happy = value(pp, P_HAPPINESS) >= 220u, up = r->param <= level;

    switch (r->method) {
    case 1: return happy;
    case 2: return happy && TIMEZONE_IsNight(season) == 0u;
    case 3: return happy && TIMEZONE_IsNight(season) == 1u;
    case 4:
    case 14: return up;
    case 9: return up && value(pp, P_ATTACK) > value(pp, P_DEFENSE);
    case 10: return up && value(pp, P_ATTACK) == value(pp, P_DEFENSE);
    case 11: return up && value(pp, P_ATTACK) < value(pp, P_DEFENSE);
    case 12: return up && high % 10u < 5u;
    case 13: return up && high % 10u >= 5u;
    case 15: *method = 15; return 0;
    case 16: return r->param <= value(pp, P_BEAUTY);
    case 19: return held == r->param && TIMEZONE_IsNight(season) == 0u;
    case 20: return held == r->param && TIMEZONE_IsNight(season) == 1u;
    case 21: return SHINKA_CHECK_KnowsMove(pp, r->param) == 1u;
    case 22: return party != NULL && POKEPARTY_HasSpecies(party, r->param) == 1u;
    case 23: return up && value(pp, P_SEX) == 0u;
    case 24: return up && value(pp, P_SEX) == 1u;
    case 25:
    case 28: return in_list(k_magnetic, 3u, (u32)zone);
    case 26: return zone == ZONE_MOSS_ROCK;
    case 27: return zone == ZONE_ICE_ROCK;
    default: return 0;
    }
}

static int trade_row(const Row *r, struct PokemonParam *pp, struct PokemonParam *other, u16 heap)
{
    u32 a, b;

    switch (r->method) {
    case 5: return 1;
    case 6: return value(pp, P_HELD) == r->param;
    case 7:
        if (FILE_UTIL_GetItemParam((u16)value(other, P_HELD), 1, heap) == HOLD_EVERSTONE) {
            return 0;
        }
        a = value(pp, P_SPECIES_OR_EGG);
        b = value(other, P_SPECIES_OR_EGG);
        return (a == KARRABLAST && b == SHELMET) || (b == KARRABLAST && a == SHELMET);
    default: return 0;
    }
}

static int item_row(const Row *r, struct PokemonParam *pp, uptr item)
{
    return item == r->param && (r->method == 8u || (r->method == 17u && value(pp, P_SEX) == 0u)
                                || (r->method == 18u && value(pp, P_SEX) == 1u));
}

u32 SHINKA_CHECK_CheckEvolution(struct Party *party, struct PokemonParam *pp, u32 mode, uptr arg, u8 season, u32 *method,
                                u16 heap)
{
    u32 none, species, target;
    Row rows[8];
    int i, stopped = 0;

    if (value(pp, P_EGG) != 0u) {
        return 0;
    }
    species = value(pp, P_SPECIES);
    if (species != KADABRA && FILE_UTIL_GetItemParam((u16)value(pp, P_HELD), 1, heap) == HOLD_EVERSTONE && mode != 3u) {
        return 0;
    }
    method = method != NULL ? method : &none;
    target = mods_line(party, pp, mode, arg, season, method, &stopped);
    if (target != 0u || stopped) {
        return target;
    }
    SHINKA_CHECK_LoadData(species, rows);
    for (i = 0; i < 7 && mode <= 3u; i++) {
        const Row *r = &rows[i];

        if ((mode == 0u ? level_row(r, party, pp, arg, season, method)
             : mode == 1u ? trade_row(r, pp, (struct PokemonParam *)arg, heap) : item_row(r, pp, arg))
            && r->species != 0u) {
            *method = r->method;
            return r->species;
        }
    }
    return 0;
}

/* arm9 poke_tool.c, with the target's form */
void POKE_TOOL_ChangeSpecies(struct PokemonParam *pp, u32 species)
{
    const u32 did = (u8)POKE_TOOL_DecodePartyParam(pp);
    struct BoxPokemon *box = (struct BoxPokemon *)pp;       /* (the party record begins with the box record) */

    (void)POKE_TOOL_ChangeBoxSpecies(box, species);
    if (g_wait.set && g_wait.species == species && value(pp, P_PERSONALITY) == g_wait.personality
        && value(pp, P_OT) == g_wait.ot) {
        (void)POKE_TOOL_ChangeBoxForm(box, (int)g_wait.form);
        if (g_wait.pays != 0u && bw_state_in_party(pp)) {       /* (the scene asks for a copy first) */
            bw_state_item_take(g_wait.item, g_wait.pays);
            g_wait.pays = 0u;
        }
    }
    POKE_TOOL_RecalcParam(pp);
    (void)POKE_TOOL_EncodePartyParam(pp, did);
}
