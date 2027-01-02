/*
 * sdk/mod_rule/state.c -- reading and changing the game from a rule.
 */

#include "rule.h"
#include "../battle_code.h"
#include "../battle_more.h"
#include "../mod_state.h"

extern s32  bw_arm7_rtc_get_hour_offset(void) __attribute__((weak));
extern void bw_arm7_rtc_set_hour_offset(s32 hours) __attribute__((weak));
extern s32  bw_trainer_player_back_get(void) __attribute__((weak));
extern void bw_trainer_player_back_set(s32 g) __attribute__((weak));
extern s32  bw_trainer_player_front_get(void) __attribute__((weak));
extern void bw_trainer_player_front_set(s32 g) __attribute__((weak));
extern s32  bw_state_repel_get(void) __attribute__((weak));
extern int  bw_state_repel_set(u32 steps) __attribute__((weak));

/*
 * A problem the port had while the rule ran.  It is reported once per
 * rule: the rule cannot fail while it runs, so the port says what it
 * could not do and the rule stops.
 */
void rule_runtime_problem(BwRuleVm *vm, const char *what)
{
    if (vm->rule->runtime_reported) {
        return;
    }
    vm->rule->runtime_reported = 1;
    rule_report(vm->rule->label, vm->rule->name, 0, "%s", what);
}

/* ------------------------------------------------------------------ */
/* The state calls                                                     */
/* ------------------------------------------------------------------ */

/* battler, battle_attacker and battle_defender answer this much more than the
 * battle id: no party position. */
#define BATTLER_BASE 256

/* The mon a subscript names: a mon reference, a party position, or a
 * Pokemon of the running battle event (BATTLER_BASE). */
int rule_state_mon(const BwRuleValue *v, BwMonRef *out)
{
    const BwModState *st = bw_mod_state_table();

    if (st == NULL) {
        return -1;
    }
    if (v->type == BW_RULE_T_MON) {
        *out = v->mon;
        return 0;
    }
    if (v->i >= BATTLER_BASE) {
        return bw_bc_mon((u32)(v->i - BATTLER_BASE), out);
    }
    if (st->party_ref == NULL) {
        return -1;
    }
    if (st->party_ref((u32)(v->i < 0 ? 0 : v->i), out) != 0) {
        return -1;
    }
    return 0;
}

/* A mon's field, through the call that matches where the mon is. */
static int mon_get(BwMonRef mon, u32 field, u32 *out)
{
    const BwModState *st = bw_mod_state_table();

    if (st == NULL || out == NULL) {
        return -1;
    }
    switch (mon.place) {
    case BW_MON_PARTY:
        if (st->party_get != NULL) {
            return st->party_get(mon, field, out);
        }
        break;
    case BW_MON_BOX:
        if (st->box_get != NULL) {
            return st->box_get(mon, field, out);
        }
        break;
    case BW_MON_BATTLE:
        if (st->battle_get != NULL) {
            return st->battle_get(mon, field, out);
        }
        break;
    default:
        break;
    }
    return -1;
}

/* A mon's field, written. */
static int mon_set(BwMonRef mon, u32 field, u32 value)
{
    const BwModState *st = bw_mod_state_table();

    if (st == NULL) {
        return -1;
    }
    switch (mon.place) {
    case BW_MON_PARTY:
        if (st->party_set != NULL) {
            return st->party_set(mon, field, value);
        }
        break;
    case BW_MON_BOX:
        if (st->box_set != NULL) {
            return st->box_set(mon, field, value);
        }
        break;
    case BW_MON_BATTLE:
        if (st->battle_set != NULL) {
            return st->battle_set(mon, field, value);
        }
        break;
    default:
        break;
    }
    return -1;
}

/*
 * The species' own data.  The field ids are POKE_PERSONAL_GetParam's own
 * (src/game/arm9/poke_personal.c), the ones the port's state layer
 * passes straight through: 0 base hp, 1 base attack, 2 base defence,
 * 3 base speed, 4 base special attack, 5 base special defence, 6 type 1,
 * 7 type 2.
 */
#define BW_RULE_PERSONAL_HP    0u
#define BW_RULE_PERSONAL_ATK   1u
#define BW_RULE_PERSONAL_DEF   2u
#define BW_RULE_PERSONAL_SPD   3u
#define BW_RULE_PERSONAL_SPATK 4u
#define BW_RULE_PERSONAL_SPDEF 5u
#define BW_RULE_PERSONAL_TYPE1 6u
#define BW_RULE_PERSONAL_TYPE2 7u

/* Whether a battle is running: the port has a battle record for the
 * player's side only while a battle runs. */
static int state_in_battle(void)
{
    const BwModState *st = bw_mod_state_table();
    BwMonRef ref;
    u32 slot;

    if (st == NULL || st->battle_ref == NULL) {
        return 0;
    }
    for (slot = 0; slot < 6u; slot++) {
        if (st->battle_ref(0u, slot, &ref) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The species data ids the rules name (POKE_PERSONAL_GetParam). */
static const struct {
    const char *name;
    u32         id;
} k_species_fields[] = {
    { "catch_rate", 8u },
    { "gender_ratio", 20u },
    { "growth", 23u },
    { "egg_group1", 24u },
    { "egg_group2", 25u },
    { "species_stage", 36u },
    { "base_hp", 0u }, { "base_atk", 1u }, { "base_def", 2u }, { "base_speed", 3u }, { "base_spatk", 4u },
    { "base_spdef", 5u }, { "species_color", 33u }, { "species_height", 37u }, { "species_weight", 38u },
    { "species_ability1", 26u }, { "species_ability2", 27u }, { "species_ability_h", 28u }
};

/* species_base[s]: the first stage of the line (the state call). */

/* The item and move data ids the rules name (FILE_UTIL_GetItemParam,
 * WAZA_TOOL_GetParam). */
#define BW_RULE_ITEM_POCKET   5u
#define BW_RULE_MOVE_TYPE     0u
#define BW_RULE_MOVE_CLASS    2u
#define BW_RULE_MOVE_POWER    3u
#define BW_RULE_MOVE_ACCURACY 4u
#define BW_RULE_MOVE_PRIORITY 6u

/* A party member's field, by position. */
static int party_field(const BwModState *st, u32 slot, u32 field, u32 *out)
{
    BwMonRef ref;

    if (st->party_ref == NULL || st->party_get == NULL ||
        st->party_ref(slot, &ref) != 0) {
        return -1;
    }
    return st->party_get(ref, field, out);
}

/* Whether the player has a Pokemon of this species, in the party or a
 * box.  An egg does not count. */
static int state_owned(const BwModState *st, u32 species)
{
    u32 n, i, box, slot, v, egg;
    BwMonRef ref;

    if (st->party_count != NULL) {
        n = st->party_count();
        for (i = 0; i < n; i++) {
            if (party_field(st, i, BW_MON_FIELD_SPECIES, &v) == 0 && v == species &&
                party_field(st, i, BW_MON_FIELD_IS_EGG, &egg) == 0 && egg == 0u) {
                return 1;
            }
        }
    }
    if (st->box_count == NULL || st->box_ref == NULL || st->box_get == NULL) {
        return 0;
    }
    n = st->box_count();
    for (box = 0; box < n; box++) {
        for (slot = 0; slot < 30u; slot++) {
            if (st->box_ref(box, slot, &ref) != 0) {
                continue;
            }
            if (st->box_get(ref, BW_MON_FIELD_SPECIES, &v) == 0 && v == species &&
                st->box_get(ref, BW_MON_FIELD_IS_EGG, &egg) == 0 && egg == 0u) {
                return 1;
            }
        }
    }
    return 0;
}

/*
 * The state fields interface version 4 added.  Returns 1 when `f` is one
 * of them (the answer is in *out and the result in *rc), 0 otherwise.
 */
static int state_read_v4(const BwModState *st, const BwRuleStateField *f,
                         const BwRuleValue *sub, s32 *out, int *rc)
{
    u32 i, v = 0;

    *rc = 0;
    for (i = 0; i < (u32)(sizeof(k_species_fields) / sizeof(k_species_fields[0])); i++) {
        if (strcmp(f->name, k_species_fields[i].name) == 0) {
            if (st->species_value == NULL || sub == NULL ||
                st->species_value((u16)sub->i, k_species_fields[i].id, &v) != 0) {
                *rc = -1;
                return 1;
            }
            *out = (s32)v;
            return 1;
        }
    }
    if (strcmp(f->name, "area") == 0 || strcmp(f->name, "area_of") == 0) {
        s32 a;
        u32 zone;

        if (st->area_of == NULL) {
            *rc = -1;
            return 1;
        }
        if (strcmp(f->name, "area") == 0) {
            if (st->zone == NULL) {
                *rc = -1;
                return 1;
            }
            zone = st->zone();
        } else {
            if (sub == NULL) {
                *rc = -1;
                return 1;
            }
            zone = (u32)sub->i;
        }
        a = st->area_of((u16)zone);
        if (a < 0) {
            *rc = -1;
            return 1;
        }
        *out = a;
        return 1;
    }
    if (strcmp(f->name, "species_base") == 0) {
        s32 b;

        if (st->species_base == NULL || sub == NULL ||
            (b = st->species_base((u16)sub->i)) < 0) {
            *rc = -1;
            return 1;
        }
        *out = b;
        return 1;
    }
    if (strcmp(f->name, "battle_trainer") == 0 ||
        strcmp(f->name, "battle_trainer2") == 0) {
        s32 id = st->battle_trainer != NULL
                     ? st->battle_trainer(f->name[14] == '2' ? 1u : 0u) : -1;

        *out = id < 0 ? 0 : id;
        return 1;
    }
    if (strcmp(f->name, "wild_battle") == 0) {
        *out = (st->battle_wild != NULL && st->battle_wild() == 1) ? 1 : 0;
        return 1;
    }
    if (strcmp(f->name, "play_seconds") == 0) {
        *out = st->play_seconds != NULL ? (s32)(st->play_seconds() & 0x7FFFFFFFu) : 0;
        return 1;
    }
    if (strcmp(f->name, "owned") == 0) {
        if (sub == NULL) {
            *rc = -1;
            return 1;
        }
        *out = state_owned(st, (u32)sub->i);
        return 1;
    }
    if (strcmp(f->name, "party_max_level") == 0 ||
        strcmp(f->name, "party_alive") == 0 ||
        strcmp(f->name, "party_has_type") == 0) {
        u32 n = st->party_count != NULL ? st->party_count() : 0u;
        s32 best = 0;

        for (i = 0; i < n; i++) {
            u32 egg = 0, x = 0, t1 = 0, t2 = 0;

            if (party_field(st, i, BW_MON_FIELD_IS_EGG, &egg) != 0 || egg != 0u) {
                continue;
            }
            if (strcmp(f->name, "party_max_level") == 0) {
                if (party_field(st, i, BW_MON_FIELD_LEVEL, &x) == 0 && (s32)x > best) {
                    best = (s32)x;
                }
            } else if (strcmp(f->name, "party_alive") == 0) {
                if (party_field(st, i, BW_MON_FIELD_HP, &x) == 0 && x > 0u) {
                    best++;
                }
            } else if (sub != NULL &&
                       party_field(st, i, BW_MON_FIELD_TYPE1, &t1) == 0 &&
                       party_field(st, i, BW_MON_FIELD_TYPE2, &t2) == 0 &&
                       (t1 == (u32)sub->i || t2 == (u32)sub->i)) {
                best = 1;
            }
        }
        *out = best;
        return 1;
    }
    if (strcmp(f->name, "item_pocket") == 0) {
        if (st->item_value == NULL || sub == NULL || sub->i < 0 ||
            st->item_value((u16)sub->i, BW_RULE_ITEM_POCKET, &v) != 0) {
            *rc = -1;
            return 1;
        }
        *out = (s32)v;
        return 1;
    }
    if (strcmp(f->name, "move_type") == 0 || strcmp(f->name, "move_power") == 0 ||
        strcmp(f->name, "move_class") == 0 || strcmp(f->name, "move_accuracy") == 0 ||
        strcmp(f->name, "move_priority") == 0) {
        u32 id = strcmp(f->name, "move_type") == 0 ? BW_RULE_MOVE_TYPE :
                 strcmp(f->name, "move_power") == 0 ? BW_RULE_MOVE_POWER :
                 strcmp(f->name, "move_class") == 0 ? BW_RULE_MOVE_CLASS :
                 strcmp(f->name, "move_accuracy") == 0 ? BW_RULE_MOVE_ACCURACY :
                                                         BW_RULE_MOVE_PRIORITY;

        if (st->move_value == NULL || sub == NULL || sub->i < 0 ||
            st->move_value((u16)sub->i, id, &v) != 0) {
            *rc = -1;
            return 1;
        }
        *out = id == BW_RULE_MOVE_PRIORITY ? (s32)(s8)(u8)v : (s32)v;
        return 1;
    }
    if (strcmp(f->name, "place") == 0 || strcmp(f->name, "side") == 0) {
        BwMonRef mon;

        if (sub == NULL || rule_state_mon(sub, &mon) != 0) {
            *rc = -1;
            return 1;
        }
        *out = strcmp(f->name, "place") == 0 ? (s32)mon.place : (s32)mon.side;
        return 1;
    }
    return 0;
}

/*
 * Read a state field.  Returns 0, or -1 when the port cannot answer the
 * field; the caller reads 0 then, because a loaded rule cannot fail.
 */
/* battle_value, battle_ratio and battle_work: battle code's (sdk/battle_code.c). */
static int is_battle_code_field(const BwRuleStateField *f)
{
    return strcmp(f->name, "battle_value") == 0 || strcmp(f->name, "battle_ratio") == 0 ||
           strcmp(f->name, "battle_work") == 0;
}

/* battle_terrain, battle_weather, their `_turns` and battle_grounded, in a
 * battle.code rule: 1 when `f` is one of them, with its answer in *rc. */
static int battle_field_read(const BwRuleStateField *f, const BwRuleValue *sub, s32 *out, int *rc)
{
    int terrain = strncmp(f->name, "battle_terrain", 14) == 0;
    s32 now = 0, turns = 0;

    if (strcmp(f->name, "battle_grounded") == 0) {
        *rc = sub != NULL && sub->i >= 0 ? bw_bc_grounded((u32)sub->i, out) : -1;
        return 1;
    }
    if (!terrain && strcmp(f->name, "battle_weather") != 0 && strcmp(f->name, "battle_weather_turns") != 0) {
        return 0;
    }
    *rc = terrain ? bw_bc_terrain_get(&now, &turns) : bw_bc_weather_get(&now, &turns);
    *out = f->name[14] == '\0' ? now : turns;
    return 1;
}

/* Version 9's fields that name no Pokemon's own number: 1 when `f` is one of
 * them, with its answer in *rc. */
static int state_read_v9(const BwRuleStateField *f, const BwRuleValue *sub, s32 *out, int *rc)
{
    static const struct { const char *name; u32 effect; } k_hazards[] = {
        { "spikes", 6u }, { "toxic_spikes", 7u }, { "stealth_rock", 8u }, { "reflect", 0u }, { "light_screen", 1u },
        { "safeguard", 2u }, { "mist", 3u }, { "tailwind", 4u }, { "lucky_chant", 5u }
    };
    enum { K_SIDES = sizeof k_hazards / sizeof k_hazards[0] };
    BwMonRef mon;
    s32 v = -1;
    u32 i;

    if (strcmp(f->name, "battler") == 0 || strcmp(f->name, "battle_attacker") == 0
        || strcmp(f->name, "battle_defender") == 0) {
        if (f->name[6] == 'r') {
            v = sub != NULL ? sub->i : -1;
        } else if (bw_bc_var(f->name[7] == 'a' ? BW_BVAR_ATTACKER : BW_BVAR_DEFENDER, &v) != 0) {
            v = -1;
        }
        *rc = v >= 0 && bw_bc_mon((u32)v, &mon) == 0 ? 0 : -1;
        *out = *rc == 0 ? v + BATTLER_BASE : 0;
        return 1;
    }
    if (strcmp(f->name, "battle_turn") == 0) {
        v = state_in_battle() ? bw_mod_battle_turn() : -1;
    } else if (strcmp(f->name, "fainted") == 0) {
        v = sub != NULL && sub->i >= 0 ? bw_state_fainted((u32)sub->i) : -1;
    } else {
        for (i = 0; i < K_SIDES && strcmp(f->name, k_hazards[i].name) != 0; i++) {
        }
        if (i == K_SIDES) {
            return 0;
        }
        v = sub != NULL && sub->i >= 0 ? bw_state_side_layers((u32)sub->i, k_hazards[i].effect) : -1;
    }
    *rc = v >= 0 ? 0 : -1;
    *out = v >= 0 ? v : 0;
    return 1;
}

/* The player's own things and the clock: 1 when `f` is one of them, with its answer in *rc. */
static int state_read_own(const BwModState *st, const BwRuleStateField *f, const BwRuleValue *sub,
                          const BwRuleValue *second, s32 *out, int *rc)
{
    const u32 want = sub != NULL ? (u32)sub->i : 0u;
    BwMonRef mon;
    u32 i, k, n, v, w;

    *rc = 0;
    if (strcmp(f->name, "hour") == 0) {
        *out = bw_state_clock(0u);
    } else if (strcmp(f->name, "weekday") == 0) {
        *out = bw_state_clock(1u);
    } else if (strcmp(f->name, "season") == 0) {
        *out = bw_state_clock(2u);
    } else if (strcmp(f->name, "night") == 0) {
        *out = bw_state_clock(3u);
    } else if (strcmp(f->name, "time_offset") == 0) {
        *out = bw_arm7_rtc_get_hour_offset != NULL ? bw_arm7_rtc_get_hour_offset() : 0;
    } else if (strcmp(f->name, "player_back_sprite") == 0) {
        *out = bw_trainer_player_back_get != NULL ? bw_trainer_player_back_get() : -1;
    } else if (strcmp(f->name, "player_front_sprite") == 0) {
        *out = bw_trainer_player_front_get != NULL ? bw_trainer_player_front_get() : -1;
    } else if (strcmp(f->name, "repel_steps") == 0) {
        s32 v = bw_state_repel_get != NULL ? bw_state_repel_get() : -1;

        *rc = v >= 0 ? 0 : -1;
        *out = v >= 0 ? v : 0;
    } else if (strcmp(f->name, "dex_seen") == 0) {
        *out = bw_state_dex_seen(want);
    } else if (strcmp(f->name, "item_kinds") == 0) {
        *out = bw_state_item_kinds();
    } else if (strcmp(f->name, "party_types") == 0 || strcmp(f->name, "party_moves") == 0
               || strcmp(f->name, "party_species") == 0) {
        n = st->party_count != NULL ? st->party_count() : 0u;
        for (i = 0; i < n; i++) {
            if (party_field(st, i, BW_MON_FIELD_IS_EGG, &v) != 0 || v != 0u) {
                continue;
            }
            if (f->name[6] == 's') {
                *out += party_field(st, i, BW_MON_FIELD_SPECIES, &v) == 0 && v == want;
            } else if (f->name[6] == 't') {
                *out += party_field(st, i, BW_MON_FIELD_TYPE1, &v) == 0 && party_field(st, i, BW_MON_FIELD_TYPE2, &w) == 0
                        && (v == want || w == want);
            } else {
                for (k = 0; k < 4u && !(party_field(st, i, BW_MON_FIELD_MOVE1 + k, &v) == 0 && v == want); k++) {
                }
                *out += k < 4u;
            }
        }
    } else if (strcmp(f->name, "knows") == 0 || strcmp(f->name, "learns") == 0) {
        if (sub == NULL || second == NULL || second->i <= 0 || rule_state_mon(sub, &mon) != 0) {
            *rc = -1;
            return 1;
        }
        if (f->name[0] == 'k') {
            for (k = 0; k < 4u && !(mon_get(mon, BW_MON_FIELD_MOVE1 + k, &v) == 0 && v == (u32)second->i); k++) {
            }
            *out = k < 4u;
        } else {
            s32 how;

            if (st->species_learns == NULL || mon_get(mon, BW_MON_FIELD_SPECIES, &v) != 0
                || mon_get(mon, BW_MON_FIELD_FORM, &w) != 0
                || (how = st->species_learns((u16)v, (u16)w, (u16)second->i, 0)) < 0) {
                *rc = -1;
                return 1;
            }
            *out = how;
        }
    } else {
        return 0;
    }
    return 1;
}

int rule_state_read(const BwRuleStateField *f, const BwRuleValue *sub,
                      const BwRuleValue *second, s32 *out)
{
    const BwModState *st = bw_mod_state_table();
    BwMonRef mon;
    u32 value = 0;
    int answer;

    *out = 0;
    if (battle_field_read(f, sub, out, &answer) || state_read_v9(f, sub, out, &answer)) {
        return answer;
    }
    if (is_battle_code_field(f)) {
        /* (battle code: the running event's value, or its factor's number) */
        if (sub == NULL || sub->i < 0) {
            return -1;
        }
        return f->name[7] == 'w' ? bw_bc_work((u32)sub->i, out) : bw_bc_var((u32)sub->i, out);
    }
    if (bw_bm_formula_get(f->name, sub != NULL ? sub->i : 0, out, &answer)) {
        return answer;
    }
    if (bw_bm_ask(f->name, sub != NULL ? sub->i : 0, out, &answer)) {
        return answer;
    }
    if (st == NULL) {
        return -1;
    }
    if (state_read_own(st, f, sub, second, out, &answer)) {
        return answer;
    }

    if (strcmp(f->name, "money") == 0) {
        if (st->money == NULL) {
            return -1;
        }
        *out = (s32)st->money();
        return 0;
    }
    if (strcmp(f->name, "national_dex") == 0) {
        s32 on;

        if (st->national_dex == NULL || (on = st->national_dex()) < 0) {
            return -1;
        }
        *out = on;
        return 0;
    }
    if (strcmp(f->name, "badges") == 0) {
        if (st->badge_count == NULL) {
            return -1;
        }
        *out = (s32)st->badge_count();
        return 0;
    }
    if (strcmp(f->name, "zone") == 0) {
        if (st->zone == NULL) {
            return -1;
        }
        *out = (s32)st->zone();
        return 0;
    }
    if (strcmp(f->name, "player_x") == 0 || strcmp(f->name, "player_z") == 0) {
        s16 x = 0, y = 0, z = 0;

        if (st->player_pos == NULL || st->player_pos(&x, &y, &z) != 0) {
            return -1;
        }
        *out = f->name[7] == 'x' ? (s32)x : (s32)z;
        return 0;
    }
    if (strcmp(f->name, "party_count") == 0) {
        if (st->party_count == NULL) {
            return -1;
        }
        *out = (s32)st->party_count();
        return 0;
    }
    if (strcmp(f->name, "battle_style") == 0) {
        if (st->battle_style == NULL) {
            return -1;
        }
        *out = (s32)st->battle_style();
        return 0;
    }
    if (strcmp(f->name, "in_battle") == 0) {
        *out = state_in_battle();
        return 0;
    }
    {
        int rc;

        if (state_read_v4(st, f, sub, out, &rc)) {
            return rc;
        }
    }
    if (strcmp(f->name, "badge") == 0) {
        if (st->badge_has == NULL || sub == NULL) {
            return -1;
        }
        value = st->badge_has((u32)sub->i);
        *out = value > 0 ? 1 : 0;
        return 0;
    }
    if (strcmp(f->name, "caught") == 0) {
        if (st->dex_caught == NULL || sub == NULL) {
            return -1;
        }
        value = st->dex_caught((u16)sub->i);
        *out = value > 0 ? 1 : 0;
        return 0;
    }
    if (strcmp(f->name, "species_type1") == 0 ||
        strcmp(f->name, "species_type2") == 0 ||
        strcmp(f->name, "species_bst") == 0) {
        u32 field;
        u32 i;

        if (st->species_value == NULL || sub == NULL) {
            return -1;
        }
        if (strcmp(f->name, "species_type1") == 0) {
            field = BW_RULE_PERSONAL_TYPE1;
        } else if (strcmp(f->name, "species_type2") == 0) {
            field = BW_RULE_PERSONAL_TYPE2;
        } else {
            /* The base stat total is the sum of the six base stats. */
            u32 sum = 0;

            for (i = BW_RULE_PERSONAL_HP; i <= BW_RULE_PERSONAL_SPDEF; i++) {
                u32 part = 0;

                if (st->species_value((u16)sub->i, i, &part) != 0) {
                    return -1;
                }
                sum += part;
            }
            *out = (s32)sum;
            return 0;
        }
        if (st->species_value((u16)sub->i, field, &value) != 0) {
            return -1;
        }
        *out = (s32)value;
        return 0;
    }
    if (strcmp(f->name, "work") == 0) {
        u16 w;

        if (st->work_get == NULL || sub == NULL || sub->i < 0 || sub->i > 0xFFFF ||
            st->work_get((u16)sub->i, &w) != 0) {
            return -1;
        }
        *out = (s32)w;
        return 0;
    }
    if (strcmp(f->name, "item_count") == 0) {
        s32 count;

        if (st->item_count == NULL || sub == NULL || sub->i <= 0 ||
            sub->i > 0xFFFF) {
            return -1;
        }
        count = st->item_count((u16)sub->i);
        if (count < 0) {
            return -1;
        }
        *out = count;
        return 0;
    }

    /* The fields that name one Pokemon. */
    if (sub == NULL) {
        return -1;
    }
    if (rule_state_mon(sub, &mon) != 0) {
        return -1;
    }
    if (strcmp(f->name, "shiny") == 0) {
        u32 personality = 0;
        u32 species = 0;

        if (st->species_shiny == NULL) {
            return -1;
        }
        if (mon_get(mon, BW_RULE_MON_PERSONALITY, &personality) != 0) {
            return -1;
        }
        if (mon_get(mon, BW_MON_FIELD_SPECIES, &species) != 0) {
            return -1;
        }
        value = st->species_shiny(personality, (u16)species);
        *out = value > 0 ? 1 : 0;
        return 0;
    }
    if (strcmp(f->name, "tera_type") == 0 || strcmp(f->name, "dynamax_level") == 0 ||
        strcmp(f->name, "gigantamax") == 0) {
        u32 spare = 0;

        if (mon.place == BW_MON_BATTLE || mon_get(mon, BW_GIMMICK_SPARE_WORD, &spare) != 0) {
            return -1;
        }
        *out = f->name[0] == 't' ? bw_gimmick_mon_tera(spare)
               : f->name[0] == 'd' ? (s32)bw_gimmick_mon_dynamax(spare) : bw_gimmick_mon_gmax(spare);
        return 0;
    }
    if (f->mon_field == 0) {
        return -1;
    }
    if (f->mon_field > 0xFFu && mon.place != BW_MON_BATTLE) {
        return -1;              /* (the battle's own numbers: the record has none) */
    }
    if (mon.place == BW_MON_BOX && f->mon_field >= BW_MON_FIELD_ATK && f->mon_field <= BW_MON_FIELD_SPDEF) {
        return -1;              /* (a box keeps no stats) */
    }
    if (mon_get(mon, f->mon_field, &value) != 0) {
        return -1;
    }
    *out = (s32)value;
    if (f->mon_field >= BW_MON_FIELD_STAGE_ATK && f->mon_field <= BW_MON_FIELD_STAGE_EVASION) {
        *out -= 6;              /* -6 to 6 */
    }
    return 0;
}

/* The fields of a party or box Pokemon a rule may write, and their highest
 * value.  In a battle the battle's own actions do it. */
static int mon_field_write(const BwRuleStateField *f, const BwRuleValue *sub, s32 value)
{
    const BwModState *st = bw_mod_state_table();
    BwMonRef mon;
    s32 most;
    int recalc = 0;

    switch (f->mon_field) {
    case BW_MON_FIELD_NATURE:     most = 24; recalc = 1; break;
    case BW_MON_FIELD_FORM:       most = 255; recalc = 1; break;
    case BW_MON_FIELD_BALL:       most = 255; break;
    case BW_MON_FIELD_FRIENDSHIP: most = 255; break;
    case BW_MON_FIELD_PP1:
    case BW_MON_FIELD_PP2:
    case BW_MON_FIELD_PP3:
    case BW_MON_FIELD_PP4:        most = 255; break;
    case BW_MON_FIELD_IV_HP:
    case BW_MON_FIELD_IV_ATK:
    case BW_MON_FIELD_IV_DEF:
    case BW_MON_FIELD_IV_SPEED:
    case BW_MON_FIELD_IV_SPATK:
    case BW_MON_FIELD_IV_SPDEF:   most = 31; recalc = 1; break;
    case BW_MON_FIELD_EV_HP:
    case BW_MON_FIELD_EV_ATK:
    case BW_MON_FIELD_EV_DEF:
    case BW_MON_FIELD_EV_SPEED:
    case BW_MON_FIELD_EV_SPATK:
    case BW_MON_FIELD_EV_SPDEF:   most = 252; recalc = 1; break;
    case BW_MON_FIELD_EXP:        most = 0xFFFFFF; recalc = 1; break;
    default:                      most = 0xFFFF; break;
    }
    if (sub == NULL
        || value < ((f->mon_field == BW_MON_FIELD_ABILITY || f->mon_field == BW_MON_FIELD_BALL) ? 1 : 0)
        || value > most
        || rule_state_mon(sub, &mon) != 0 || mon.place == BW_MON_BATTLE || mon_set(mon, f->mon_field, (u32)value) != 0) {
        return -1;
    }
    if (f->mon_field >= BW_MON_FIELD_MOVE1 && f->mon_field <= BW_MON_FIELD_MOVE4) {
        u32 slot = f->mon_field - BW_MON_FIELD_MOVE1;
        u32 max_pp = 0;

        if (value != 0) {
            (void)mon_get(mon, BW_MON_FIELD_MAX_PP1 + slot, &max_pp);
        }
        (void)mon_set(mon, BW_MON_FIELD_PP1 + slot, max_pp);
    }
    if (recalc && mon.place == BW_MON_PARTY && st->mon_recalc != NULL) {
        (void)st->mon_recalc(mon);
    }
    return 0;
}

/* Write a state field.  Returns 0, or -1 when the port cannot write it. */
int rule_state_write(const BwRuleStateField *f, const BwRuleValue *sub,
                       s32 value)
{
    const BwModState *st = bw_mod_state_table();
    BwMonRef mon;

    if (strcmp(f->name, "time_offset") == 0) {
        if (value < -23 || value > 23 || bw_arm7_rtc_set_hour_offset == NULL) {
            return -1;
        }
        bw_arm7_rtc_set_hour_offset(value);
        return 0;
    }
    if (strcmp(f->name, "player_back_sprite") == 0) {
        if (value < -1 || value > 65535 || bw_trainer_player_back_set == NULL) {
            return -1;
        }
        bw_trainer_player_back_set(value);
        return 0;
    }
    if (strcmp(f->name, "player_front_sprite") == 0) {
        if (value < -1 || value > 65535 || bw_trainer_player_front_set == NULL) {
            return -1;
        }
        bw_trainer_player_front_set(value);
        return 0;
    }
    if (strcmp(f->name, "repel_steps") == 0) {
        if (value < 0 || value > 255 || bw_state_repel_set == NULL) {
            return -1;
        }
        return bw_state_repel_set((u32)value);
    }
    {
        int rc;

        if (bw_bm_formula_set(f->name, sub != NULL ? sub->i : 0, value, &rc)) {
            return rc;
        }
    }
    if (is_battle_code_field(f)) {
        if (sub == NULL || sub->i < 0) {
            return -1;
        }
        switch (f->name[7]) {
        case 'w': return bw_bc_work_set((u32)sub->i, value);
        case 'r': return value < 0 ? -1 : bw_bc_var_mul((u32)sub->i, (u32)value);
        default:  return bw_bc_var_set((u32)sub->i, value);
        }
    }
    if (st == NULL) {
        return -1;
    }
    if (strcmp(f->name, "money") == 0) {
        if (st->money_set == NULL) {
            return -1;
        }
        return st->money_set((u32)value);
    }
    if (strcmp(f->name, "national_dex") == 0) {
        /* (only on: the game has no call that turns the mode off) */
        if (st->national_dex_set == NULL || value != 1) {
            return -1;
        }
        return st->national_dex_set();
    }
    if (strcmp(f->name, "work") == 0) {
        if (st->work_set == NULL || sub == NULL || sub->i < 0 || sub->i > 0xFFFF) {
            return -1;
        }
        return st->work_set((u16)sub->i, (u16)value);
    }
    if (f->mon_field == BW_MON_FIELD_ITEM || f->mon_field == BW_MON_FIELD_FRIENDSHIP
        || f->mon_field == BW_MON_FIELD_ABILITY || f->mon_field == BW_MON_FIELD_NATURE
        || f->mon_field == BW_MON_FIELD_FORM || f->mon_field == BW_MON_FIELD_BALL
        || f->mon_field == BW_MON_FIELD_EXP
        || (f->mon_field >= BW_MON_FIELD_MOVE1 && f->mon_field <= BW_MON_FIELD_PP4)
        || (f->mon_field >= BW_MON_FIELD_IV_HP && f->mon_field <= BW_MON_FIELD_IV_SPDEF)
        || (f->mon_field >= BW_MON_FIELD_EV_HP && f->mon_field <= BW_MON_FIELD_EV_SPDEF)) {
        return mon_field_write(f, sub, value);
    }
    if (strcmp(f->name, "hp") == 0) {
        if (sub == NULL) {
            return -1;
        }
        if (rule_state_mon(sub, &mon) != 0) {
            return -1;
        }
        return mon_set(mon, BW_MON_FIELD_HP, (u32)value);
    }
    if (strcmp(f->name, "tera_type") == 0 || strcmp(f->name, "dynamax_level") == 0 ||
        strcmp(f->name, "gigantamax") == 0) {
        u32 spare = 0;

        if (sub == NULL || rule_state_mon(sub, &mon) != 0 || mon.place == BW_MON_BATTLE ||
            mon_get(mon, BW_GIMMICK_SPARE_WORD, &spare) != 0) {
            return -1;
        }
        if (f->name[0] == 't') {
            if (value < -1 || value > 30) {
                return -1;
            }
            /* (-1: none set, the species' own) */
            spare = value < 0 ? (spare & ~(31u << 8)) : bw_gimmick_spare_set_tera(spare, (u32)value);
        } else if (f->name[0] == 'd') {
            if (value < 0 || value > 10) {
                return -1;
            }
            spare = bw_gimmick_spare_set_dynamax(spare, (u32)value);
        } else {
            if (value != 0 && value != 1) {
                return -1;
            }
            spare = bw_gimmick_spare_set_gmax(spare, value);
        }
        return mon_set(mon, BW_GIMMICK_SPARE_WORD, spare);
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* The values                                                         */
/* ------------------------------------------------------------------ */

/* Read a payload field. */
void rule_event_read(const BwRuleEvent *event, u16 index, BwEvent *payload,
                       BwRuleValue *out)
{
    const BwRuleField *f = &event->fields[index];
    const u8 *base = (const u8 *)payload;
    u32 raw = 0;

    out->type = BW_RULE_T_INT;
    out->i = 0;
    out->text = NULL;
    out->mon.handle = 0;
    out->mon.place = (u8)BW_MON_PARTY;
    out->mon.side = 0;
    out->mon.box = 0;
    out->mon.slot = 0;

    if (f->kind == BW_RULE_FK_MON) {
        memcpy(&out->mon, base + f->offset, sizeof(BwMonRef));
        out->type = BW_RULE_T_MON;
        return;
    }
    switch (f->size) {
    case 1: {
        u8 v;

        memcpy(&v, base + f->offset, 1u);
        raw = (u32)v;
        break;
    }
    case 2: {
        u16 v;

        memcpy(&v, base + f->offset, 2u);
        raw = (u32)v;
        break;
    }
    default: {
        u32 v;

        memcpy(&v, base + f->offset, 4u);
        raw = v;
        break;
    }
    }
    if ((f->flags & BW_RULE_FF_SIGNED) != 0) {
        if (f->size == 1) {
            out->i = (s32)(s8)(u8)raw;
        } else if (f->size == 2) {
            out->i = (s32)(s16)(u16)raw;
        } else {
            out->i = as_s32(raw);
        }
    } else {
        out->i = as_s32(raw);
    }
}

/* Write a payload field.  Only a field marked *mod may be written. */
int rule_event_write(const BwRuleEvent *event, u16 index, BwEvent *payload,
                       s32 value)
{
    const BwRuleField *f = &event->fields[index];
    u8 *base = (u8 *)payload;

    if ((f->flags & BW_RULE_FF_MOD) == 0) {
        return -1;
    }
    if (f->kind == BW_RULE_FK_MON) {
        return -1;
    }
    switch (f->size) {
    case 1: {
        u8 v = (u8)value;

        memcpy(base + f->offset, &v, 1u);
        break;
    }
    case 2: {
        u16 v = (u16)value;

        memcpy(base + f->offset, &v, 2u);
        break;
    }
    default: {
        u32 v = (u32)value;

        memcpy(base + f->offset, &v, 4u);
        break;
    }
    }
    return 0;
}
