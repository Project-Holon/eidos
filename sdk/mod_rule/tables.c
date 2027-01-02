/*
 * sdk/mod_rule/tables.c -- the language's names: the events with their fields, and
 * the state a rule reads.  tools/apigen.py reads this file.
 */

#include "rule.h"

/* session */

/* An event's field count, from its array: never typed by hand. */
#define BW_RULE_FIELDS(a) ((u32)(sizeof(a) / sizeof((a)[0])))

static const BwRuleField g_f_save_begin[] = {
    BW_RULE_FIELD(BwSaveBegin, play_seconds, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwSaveBegin, zone, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_save_done[] = {
    BW_RULE_FIELD(BwSaveDone, play_seconds, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwSaveDone, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwSaveDone, ok, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_save_load[] = {
    BW_RULE_FIELD(BwSaveLoad, play_seconds, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwSaveLoad, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwSaveLoad, state_in_step, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_game_cleared[] = {
    BW_RULE_FIELD(BwGameCleared, play_seconds, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwGameCleared, team_count, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwGameCleared, team, BW_RULE_FK_ARRAY, 0)
};

/* world */

static const BwRuleField g_f_route_change[] = {
    BW_RULE_FIELD(BwRouteChange, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwRouteChange, prev_zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwRouteChange, season, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwRouteChange, how, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_map_warp[] = {
    BW_RULE_FIELD(BwMapWarp, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMapWarp, dest_zone, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMapWarp, dest_x, BW_RULE_FK_INT,
                  BW_RULE_FF_MOD | BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwMapWarp, dest_z, BW_RULE_FK_INT,
                  BW_RULE_FF_MOD | BW_RULE_FF_SIGNED)
};

static const BwRuleField g_f_player_step[] = {
    BW_RULE_FIELD(BwPlayerStep, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwPlayerStep, x, BW_RULE_FK_INT, BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwPlayerStep, y, BW_RULE_FK_INT, BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwPlayerStep, z, BW_RULE_FK_INT, BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwPlayerStep, dir, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwPlayerStep, mode, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_trainer_spotted[] = {
    BW_RULE_FIELD(BwTrainerSpotted, trainer_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTrainerSpotted, partner_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTrainerSpotted, distance, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_npc_talk[] = {
    BW_RULE_FIELD(BwNpcTalk, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwNpcTalk, object_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwNpcTalk, script_id, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_menu_build[] = {
    BW_RULE_FIELD(BwMenuBuild, entries, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_field_move[] = {
    BW_RULE_FIELD(BwFieldMove, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwFieldMove, user, BW_RULE_FK_MON, 0)
};

/* encounters */

static const BwRuleField g_f_encounter_wild[] = {
    BW_RULE_FIELD(BwEncounterWild, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterWild, method, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterWild, slot, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterWild, species, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterWild, level, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterWild, shiny, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterWild, double_, BW_RULE_FK_INT, 0),
    /* The payload document calls the field `double`; the C struct spells
     * it `double_`, because `double` is a keyword.  Both names reach
     * it. */
    { .name = "double", .offset = (u16)offsetof(BwEncounterWild, double_),
      .size = (u8)sizeof(((BwEncounterWild *)0)->double_),
      .kind = BW_RULE_FK_INT, .flags = 0 },
    BW_RULE_FIELD(BwEncounterWild, reroll, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterWild, species2, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterWild, level2, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_encounter_static[] = {
    BW_RULE_FIELD(BwEncounterStatic, zone, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterStatic, species, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterStatic, level, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterStatic, kind, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterStatic, music, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_encounter_trainer[] = {
    BW_RULE_FIELD(BwEncounterTrainer, trainer_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterTrainer, partner_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterTrainer, format, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterTrainer, music, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

/* pokemon */

static const BwRuleField g_f_mon_create[] = {
    BW_RULE_FIELD(BwMonCreate, species, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonCreate, level, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonCreate, shiny, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonCreate, nature, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonCreate, personality, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonCreate, shiny_mode, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonCreate, shiny_odds, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonCreate, ability, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_mon_receive[] = {
    BW_RULE_FIELD(BwMonReceive, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonReceive, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonReceive, to_box, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonReceive, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonReceive, level, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonReceive, shiny, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonReceive, zone, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_nickname[] = {
    BW_RULE_FIELD(BwMonNickname, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonNickname, force, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_mon_evolve[] = {
    BW_RULE_FIELD(BwMonEvolve, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonEvolve, from, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonEvolve, to, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonEvolve, method, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_exp[] = {
    BW_RULE_FIELD(BwMonExp, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonExp, amount, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonExp, exp, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonExp, level, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonExp, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonExp, wild, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_levelup[] = {
    BW_RULE_FIELD(BwMonLevelup, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonLevelup, from, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonLevelup, to, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonLevelup, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonLevelup, item, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_move_learn[] = {
    BW_RULE_FIELD(BwMoveLearn, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMoveLearn, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveLearn, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveLearn, slot, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveLearn, replaced, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_release[] = {
    BW_RULE_FIELD(BwMonRelease, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonRelease, species, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_box_deposit[] = {
    BW_RULE_FIELD(BwBoxDeposit, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBoxDeposit, box, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBoxDeposit, slot, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_box_withdraw[] = {
    BW_RULE_FIELD(BwBoxWithdraw, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBoxWithdraw, box, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBoxWithdraw, slot, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_party_swap[] = {
    BW_RULE_FIELD(BwPartySwap, slot_a, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwPartySwap, slot_b, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_helditem[] = {
    BW_RULE_FIELD(BwMonHelditem, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonHelditem, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonHelditem, previous, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_egg_hatch[] = {
    BW_RULE_FIELD(BwEggHatch, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwEggHatch, species, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_trade_ingame[] = {
    BW_RULE_FIELD(BwTradeIngame, trade_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeIngame, given, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwTradeIngame, received_species, BW_RULE_FK_INT, 0)
};

/* battle */

static const BwRuleField g_f_battle_start[] = {
    BW_RULE_FIELD(BwBattleStart, wild, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleStart, format, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleStart, trainer_id, BW_RULE_FK_ARRAY, 0),
    BW_RULE_FIELD(BwBattleStart, level_adjust, BW_RULE_FK_INT,
                  BW_RULE_FF_MOD | BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwBattleStart, opponent_party, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_action[] = {
    BW_RULE_FIELD(BwBattleAction, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleAction, side, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleAction, action, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleAction, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleAction, switch_to, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_switch[] = {
    BW_RULE_FIELD(BwBattleSwitch, out, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleSwitch, in, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleSwitch, forced, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_escape[] = {
    BW_RULE_FIELD(BwBattleEscape, mon, BW_RULE_FK_MON, 0)
};

static const BwRuleField g_f_battle_move[] = {
    BW_RULE_FIELD(BwBattleMove, user, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleMove, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleMove, target, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleMove, turn, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_damage[] = {
    BW_RULE_FIELD(BwBattleDamage, attacker, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleDamage, target, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleDamage, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleDamage, amount, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleDamage, target_hp, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleDamage, target_max_hp, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleDamage, critical, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleDamage, effectiveness, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_faint[] = {
    BW_RULE_FIELD(BwBattleFaint, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleFaint, side, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleFaint, cause, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleFaint, cause_move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleFaint, cause_damage, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleFaint, turn, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_item[] = {
    BW_RULE_FIELD(BwBattleItem, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleItem, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleItem, ball, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleItem, revive, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_catch_attempt[] = {
    BW_RULE_FIELD(BwCatchAttempt, target, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwCatchAttempt, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchAttempt, level, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchAttempt, shiny, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchAttempt, ball, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchAttempt, rate, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwCatchAttempt, static_, BW_RULE_FK_INT, 0),
    /* `static` is a C keyword, so the struct spells it `static_`; both
     * names reach it. */
    { .name = "static", .offset = (u16)offsetof(BwCatchAttempt, static_),
      .size = (u8)sizeof(((BwCatchAttempt *)0)->static_),
      .kind = BW_RULE_FK_INT, .flags = 0 }
};

static const BwRuleField g_f_catch_result[] = {
    BW_RULE_FIELD(BwCatchResult, target, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwCatchResult, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchResult, ball, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchResult, caught, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwCatchResult, shakes, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_end[] = {
    BW_RULE_FIELD(BwBattleEnd, outcome, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleEnd, wild, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleEnd, trainer_id, BW_RULE_FK_ARRAY, 0),
    BW_RULE_FIELD(BwBattleEnd, turns, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_whiteout[] = {
    BW_RULE_FIELD(BwWhiteout, in_battle, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwWhiteout, money_lost, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_exp[] = {
    BW_RULE_FIELD(BwBattleExp, members, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleExp, wild, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleExp, scale, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleExp, total, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleExp, share, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_battle_ai[] = {
    BW_RULE_FIELD(BwBattleAi, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleAi, target, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleAi, stage, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleAi, switch_to, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleAi, move, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleAi, target_pos, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleAi, item, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleAi, scores, BW_RULE_FK_ARRAY, 0),
    { .name = "score0", .offset = (u16)offsetof(BwBattleAi, scores),
      .size = 4, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD | BW_RULE_FF_SIGNED },
    { .name = "score1", .offset = (u16)(offsetof(BwBattleAi, scores) + 4u),
      .size = 4, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD | BW_RULE_FF_SIGNED },
    { .name = "score2", .offset = (u16)(offsetof(BwBattleAi, scores) + 8u),
      .size = 4, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD | BW_RULE_FF_SIGNED },
    { .name = "score3", .offset = (u16)(offsetof(BwBattleAi, scores) + 12u),
      .size = 4, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD | BW_RULE_FF_SIGNED }
};

static const BwRuleField g_f_battle_ai_replace[] = {
    BW_RULE_FIELD(BwBattleAiReplace, foe, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleAiReplace, count, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleAiReplace, order, BW_RULE_FK_ARRAY, 0),
    { .name = "order0", .offset = (u16)offsetof(BwBattleAiReplace, order),
      .size = 1, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "order1", .offset = (u16)(offsetof(BwBattleAiReplace, order) + 1u),
      .size = 1, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "order2", .offset = (u16)(offsetof(BwBattleAiReplace, order) + 2u),
      .size = 1, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "order3", .offset = (u16)(offsetof(BwBattleAiReplace, order) + 3u),
      .size = 1, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "order4", .offset = (u16)(offsetof(BwBattleAiReplace, order) + 4u),
      .size = 1, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "order5", .offset = (u16)(offsetof(BwBattleAiReplace, order) + 5u),
      .size = 1, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD }
};

static const BwRuleField g_f_battle_ability[] = {
    BW_RULE_FIELD(BwBattleAbility, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleAbility, ability, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleAbility, side, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_stat[] = {
    BW_RULE_FIELD(BwBattleStat, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleStat, stat, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleStat, delta, BW_RULE_FK_INT, BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwBattleStat, side, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_held_item[] = {
    BW_RULE_FIELD(BwBattleHeldItem, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleHeldItem, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleHeldItem, side, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_status[] = {
    BW_RULE_FIELD(BwBattleStatus, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleStatus, source, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleStatus, status, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleStatus, applied, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleStatus, side, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_turn[] = {
    BW_RULE_FIELD(BwBattleTurn, turn, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleTurn, weather, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_trainer_mon[] = {
    BW_RULE_FIELD(BwBattleTrainerMon, trainer_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleTrainerMon, index, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleTrainerMon, level, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, species, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, item, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, move1, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, move2, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, move3, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, move4, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, ability, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleTrainerMon, form, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

/* items, money and healing */

static const BwRuleField g_f_item_add[] = {
    BW_RULE_FIELD(BwItemAdd, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwItemAdd, count, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwItemAdd, pocket, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwItemAdd, source, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_item_use[] = {
    BW_RULE_FIELD(BwItemUse, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwItemUse, target, BW_RULE_FK_MON, 0)
};

static const BwRuleField g_f_shop_buy[] = {
    BW_RULE_FIELD(BwShopBuy, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwShopBuy, price, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_money_change[] = {
    BW_RULE_FIELD(BwMoneyChange, delta, BW_RULE_FK_INT,
                  BW_RULE_FF_MOD | BW_RULE_FF_SIGNED),
    BW_RULE_FIELD(BwMoneyChange, before, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoneyChange, source, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_heal[] = {
    BW_RULE_FIELD(BwHeal, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwHeal, mask, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwHeal, script_id, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_cure[] = {
    BW_RULE_FIELD(BwMonCure, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonCure, status, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonCure, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonCure, item, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_pp[] = {
    BW_RULE_FIELD(BwMonPp, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonPp, slot, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonPp, source, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonPp, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonPp, amount, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_mon_form[] = {
    BW_RULE_FIELD(BwMonForm, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonForm, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonForm, from, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonForm, to, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonForm, source, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_mon_revive[] = {
    BW_RULE_FIELD(BwMonRevive, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwMonRevive, hp, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwMonRevive, max_hp, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonRevive, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonRevive, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonRevive, source, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_heal_hp[] = {
    BW_RULE_FIELD(BwHealHp, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwHealHp, hp, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwHealHp, max_hp, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwHealHp, amount, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwHealHp, source, BW_RULE_FK_INT, 0)
};

/* progress */

static const BwRuleField g_f_badge_get[] = {
    BW_RULE_FIELD(BwBadgeGet, badge, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBadgeGet, count, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_flag_set[] = {
    BW_RULE_FIELD(BwFlagSet, flag, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwFlagSet, value, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_dex_register[] = {
    BW_RULE_FIELD(BwDexRegister, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwDexRegister, caught, BW_RULE_FK_INT, 0)
};

/* Version 6. */
static const BwRuleField g_f_script_done[] = {
    BW_RULE_FIELD(BwScriptDone, ticket, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwScriptDone, script_id, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_move_forget[] = {
    BW_RULE_FIELD(BwMoveForget, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveForget, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveForget, allowed, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_mon_shiny[] = {
    BW_RULE_FIELD(BwMonShiny, ot_id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonShiny, personality, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonShiny, value, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMonShiny, threshold, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_item_usable[] = {
    BW_RULE_FIELD(BwItemUsable, item, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwItemUsable, slot, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwItemUsable, usable, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_season_change[] = {
    BW_RULE_FIELD(BwSeasonChange, clock_season, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwSeasonChange, season, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_encounter_slot[] = {
    BW_RULE_FIELD(BwEncounterSlot, method, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterSlot, roll, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEncounterSlot, slot, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEncounterSlot, slot_count, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_type_effect[] = {
    BW_RULE_FIELD(BwBattleTypeEffect, atk_type, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleTypeEffect, def_type, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleTypeEffect, effect, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

/* The three species by name: species0, species1 and species2. */
static const BwRuleField g_f_starter_choices[] = {
    { .name = "species0", .offset = (u16)offsetof(BwStarterChoices, species),
      .size = 2, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "species1", .offset = (u16)(offsetof(BwStarterChoices, species) + 2u),
      .size = 2, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD },
    { .name = "species2", .offset = (u16)(offsetof(BwStarterChoices, species) + 4u),
      .size = 2, .kind = BW_RULE_FK_INT, .flags = BW_RULE_FF_MOD }
};

static const BwRuleField g_f_egg_species[] = {
    BW_RULE_FIELD(BwEggSpecies, mother, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEggSpecies, father, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwEggSpecies, species, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwEggSpecies, rules, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleField g_f_text_input_done[] = {
    BW_RULE_FIELD(BwTextInputDone, ticket, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTextInputDone, count, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTextInputDone, cancelled, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_world[] = {
    BW_RULE_FIELD(BwWorld, kind, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwWorld, size, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwWorld, ticket, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwWorld, player, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_ap[] = {
    BW_RULE_FIELD(BwAp, kind, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwAp, size, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwAp, ticket, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_web[] = {
    BW_RULE_FIELD(BwWeb, ticket, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwWeb, status, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwWeb, size, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_confirm_done[] = {
    BW_RULE_FIELD(BwConfirmDone, ticket, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwConfirmDone, tag, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwConfirmDone, answer, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_trade_link[] = {
    BW_RULE_FIELD(BwTradeLink, given, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwTradeLink, given_species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeLink, received_species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeLink, received_level, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeLink, received_form, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeLink, partner, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeLink, received_personality, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwTradeLink, received_trainer_id, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_link[] = {
    BW_RULE_FIELD(BwBattleLink, kind, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleLink, partner, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_gimmick[] = {
    BW_RULE_FIELD(BwBattleGimmick, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleGimmick, kind, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleGimmick, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleGimmick, value, BW_RULE_FK_INT, BW_RULE_FF_MOD),
    BW_RULE_FIELD(BwBattleGimmick, side, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_battle_code[] = {
    BW_RULE_FIELD(BwBattleCode, mon, BW_RULE_FK_MON, 0),
    BW_RULE_FIELD(BwBattleCode, point, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleCode, id, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleCode, kind, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleCode, owner, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwBattleCode, side, BW_RULE_FK_INT, 0)
};

static const BwRuleField g_f_move_known[] = {
    BW_RULE_FIELD(BwMoveKnown, slot, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveKnown, site, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveKnown, species, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveKnown, move, BW_RULE_FK_INT, 0),
    BW_RULE_FIELD(BwMoveKnown, known, BW_RULE_FK_INT, BW_RULE_FF_MOD)
};

static const BwRuleEvent g_events[] = {
    { .kind = BW_EVENT_GAME_NEW, .name = "game.new", .refusable = 0,
      .fields = NULL, .field_count = 0 },
    { .kind = BW_EVENT_SAVE_BEGIN, .name = "save.begin", .refusable = 0,
      .fields = g_f_save_begin, .field_count = BW_RULE_FIELDS(g_f_save_begin) },
    { .kind = BW_EVENT_SAVE_DONE, .name = "save.done", .refusable = 0,
      .fields = g_f_save_done, .field_count = BW_RULE_FIELDS(g_f_save_done) },
    { .kind = BW_EVENT_SAVE_LOAD, .name = "save.load", .refusable = 0,
      .fields = g_f_save_load, .field_count = BW_RULE_FIELDS(g_f_save_load) },
    { .kind = BW_EVENT_GAME_CLEARED, .name = "game.cleared", .refusable = 0,
      .fields = g_f_game_cleared, .field_count = BW_RULE_FIELDS(g_f_game_cleared) },

    { .kind = BW_EVENT_ROUTE_CHANGE, .name = "route.change", .refusable = 0,
      .fields = g_f_route_change, .field_count = BW_RULE_FIELDS(g_f_route_change) },
    { .kind = BW_EVENT_MAP_WARP, .name = "map.warp", .refusable = 0,
      .fields = g_f_map_warp, .field_count = BW_RULE_FIELDS(g_f_map_warp) },
    { .kind = BW_EVENT_PLAYER_STEP, .name = "player.step", .refusable = 0,
      .fields = g_f_player_step, .field_count = BW_RULE_FIELDS(g_f_player_step) },
    { .kind = BW_EVENT_TRAINER_SPOTTED, .name = "trainer.spotted",
      .refusable = 1, .fields = g_f_trainer_spotted, .field_count = BW_RULE_FIELDS(g_f_trainer_spotted) },
    { .kind = BW_EVENT_NPC_TALK, .name = "npc.talk", .refusable = 1,
      .fields = g_f_npc_talk, .field_count = BW_RULE_FIELDS(g_f_npc_talk) },
    { .kind = BW_EVENT_MENU_OPEN, .name = "menu.open", .refusable = 1,
      .fields = NULL, .field_count = 0 },
    { .kind = BW_EVENT_MENU_BUILD, .name = "menu.build", .refusable = 0,
      .fields = g_f_menu_build, .field_count = BW_RULE_FIELDS(g_f_menu_build) },
    { .kind = BW_EVENT_FIELD_MOVE, .name = "field.move", .refusable = 1,
      .fields = g_f_field_move, .field_count = BW_RULE_FIELDS(g_f_field_move) },
    { .kind = BW_EVENT_PC_OPEN, .name = "pc.open", .refusable = 1,
      .fields = NULL, .field_count = 0 },

    { .kind = BW_EVENT_ENCOUNTER_WILD, .name = "encounter.wild",
      .refusable = 1, .fields = g_f_encounter_wild, .field_count = BW_RULE_FIELDS(g_f_encounter_wild) },
    { .kind = BW_EVENT_ENCOUNTER_STATIC, .name = "encounter.static",
      .refusable = 0, .fields = g_f_encounter_static, .field_count = BW_RULE_FIELDS(g_f_encounter_static) },
    { .kind = BW_EVENT_ENCOUNTER_TRAINER, .name = "encounter.trainer",
      .refusable = 0, .fields = g_f_encounter_trainer, .field_count = BW_RULE_FIELDS(g_f_encounter_trainer) },

    { .kind = BW_EVENT_MON_CREATE, .name = "mon.create", .refusable = 0,
      .fields = g_f_mon_create, .field_count = BW_RULE_FIELDS(g_f_mon_create) },
    { .kind = BW_EVENT_MON_RECEIVE, .name = "mon.receive", .refusable = 0,
      .fields = g_f_mon_receive, .field_count = BW_RULE_FIELDS(g_f_mon_receive) },
    { .kind = BW_EVENT_MON_NICKNAME, .name = "mon.nickname", .refusable = 0,
      .fields = g_f_mon_nickname, .field_count = BW_RULE_FIELDS(g_f_mon_nickname) },
    { .kind = BW_EVENT_MON_EVOLVE, .name = "mon.evolve", .refusable = 1,
      .fields = g_f_mon_evolve, .field_count = BW_RULE_FIELDS(g_f_mon_evolve) },
    { .kind = BW_EVENT_MON_EXP, .name = "mon.exp", .refusable = 0,
      .fields = g_f_mon_exp, .field_count = BW_RULE_FIELDS(g_f_mon_exp) },
    { .kind = BW_EVENT_MON_LEVELUP, .name = "mon.levelup", .refusable = 0,
      .fields = g_f_mon_levelup, .field_count = BW_RULE_FIELDS(g_f_mon_levelup) },
    { .kind = BW_EVENT_MOVE_LEARN, .name = "move.learn", .refusable = 1,
      .fields = g_f_move_learn, .field_count = BW_RULE_FIELDS(g_f_move_learn) },
    { .kind = BW_EVENT_MON_RELEASE, .name = "mon.release", .refusable = 1,
      .fields = g_f_mon_release, .field_count = BW_RULE_FIELDS(g_f_mon_release) },
    { .kind = BW_EVENT_BOX_DEPOSIT, .name = "box.deposit", .refusable = 1,
      .fields = g_f_box_deposit, .field_count = BW_RULE_FIELDS(g_f_box_deposit) },
    { .kind = BW_EVENT_BOX_WITHDRAW, .name = "box.withdraw", .refusable = 1,
      .fields = g_f_box_withdraw, .field_count = BW_RULE_FIELDS(g_f_box_withdraw) },
    { .kind = BW_EVENT_PARTY_SWAP, .name = "party.swap", .refusable = 1,
      .fields = g_f_party_swap, .field_count = BW_RULE_FIELDS(g_f_party_swap) },
    { .kind = BW_EVENT_MON_HELDITEM, .name = "mon.helditem", .refusable = 0,
      .fields = g_f_mon_helditem, .field_count = BW_RULE_FIELDS(g_f_mon_helditem) },
    { .kind = BW_EVENT_EGG_HATCH, .name = "egg.hatch", .refusable = 0,
      .fields = g_f_egg_hatch, .field_count = BW_RULE_FIELDS(g_f_egg_hatch) },
    { .kind = BW_EVENT_TRADE_INGAME, .name = "trade.ingame", .refusable = 1,
      .fields = g_f_trade_ingame, .field_count = BW_RULE_FIELDS(g_f_trade_ingame) },

    { .kind = BW_EVENT_BATTLE_START, .name = "battle.start", .refusable = 0,
      .fields = g_f_battle_start, .field_count = BW_RULE_FIELDS(g_f_battle_start) },
    { .kind = BW_EVENT_BATTLE_ACTION, .name = "battle.action",
      .refusable = 1, .fields = g_f_battle_action, .field_count = BW_RULE_FIELDS(g_f_battle_action) },
    { .kind = BW_EVENT_BATTLE_ITEM, .name = "battle.item", .refusable = 1,
      .fields = g_f_battle_item, .field_count = BW_RULE_FIELDS(g_f_battle_item) },
    { .kind = BW_EVENT_BATTLE_SWITCH, .name = "battle.switch",
      .refusable = 0, .fields = g_f_battle_switch, .field_count = BW_RULE_FIELDS(g_f_battle_switch) },
    { .kind = BW_EVENT_BATTLE_ESCAPE, .name = "battle.escape",
      .refusable = 1, .fields = g_f_battle_escape, .field_count = BW_RULE_FIELDS(g_f_battle_escape) },
    { .kind = BW_EVENT_BATTLE_MOVE, .name = "battle.move", .refusable = 0,
      .fields = g_f_battle_move, .field_count = BW_RULE_FIELDS(g_f_battle_move) },
    { .kind = BW_EVENT_BATTLE_DAMAGE, .name = "battle.damage",
      .refusable = 0, .fields = g_f_battle_damage, .field_count = BW_RULE_FIELDS(g_f_battle_damage) },
    { .kind = BW_EVENT_BATTLE_FAINT, .name = "battle.faint", .refusable = 0,
      .fields = g_f_battle_faint, .field_count = BW_RULE_FIELDS(g_f_battle_faint) },
    { .kind = BW_EVENT_CATCH_ATTEMPT, .name = "catch.attempt",
      .refusable = 1, .fields = g_f_catch_attempt, .field_count = BW_RULE_FIELDS(g_f_catch_attempt) },
    { .kind = BW_EVENT_CATCH_RESULT, .name = "catch.result", .refusable = 0,
      .fields = g_f_catch_result, .field_count = BW_RULE_FIELDS(g_f_catch_result) },
    { .kind = BW_EVENT_BATTLE_END, .name = "battle.end", .refusable = 0,
      .fields = g_f_battle_end, .field_count = BW_RULE_FIELDS(g_f_battle_end) },
    { .kind = BW_EVENT_WHITEOUT, .name = "whiteout", .refusable = 0,
      .fields = g_f_whiteout, .field_count = BW_RULE_FIELDS(g_f_whiteout) },
    { .kind = BW_EVENT_BATTLE_EXP, .name = "battle.exp", .refusable = 1,
      .fields = g_f_battle_exp, .field_count = BW_RULE_FIELDS(g_f_battle_exp) },
    { .kind = BW_EVENT_BATTLE_AI, .name = "battle.ai", .refusable = 0,
      .fields = g_f_battle_ai, .field_count = BW_RULE_FIELDS(g_f_battle_ai) },
    { .kind = BW_EVENT_BATTLE_AI_REPLACE, .name = "battle.ai_replace",
      .refusable = 0, .fields = g_f_battle_ai_replace, .field_count = BW_RULE_FIELDS(g_f_battle_ai_replace) },
    { .kind = BW_EVENT_BATTLE_ABILITY, .name = "battle.ability", .refusable = 0,
      .fields = g_f_battle_ability, .field_count = BW_RULE_FIELDS(g_f_battle_ability) },
    { .kind = BW_EVENT_BATTLE_STAT, .name = "battle.stat", .refusable = 0,
      .fields = g_f_battle_stat, .field_count = BW_RULE_FIELDS(g_f_battle_stat) },
    { .kind = BW_EVENT_BATTLE_HELD_ITEM, .name = "battle.held_item",
      .refusable = 0, .fields = g_f_battle_held_item, .field_count = BW_RULE_FIELDS(g_f_battle_held_item) },
    { .kind = BW_EVENT_BATTLE_STATUS, .name = "battle.status", .refusable = 0,
      .fields = g_f_battle_status, .field_count = BW_RULE_FIELDS(g_f_battle_status) },
    { .kind = BW_EVENT_BATTLE_TURN, .name = "battle.turn", .refusable = 0,
      .fields = g_f_battle_turn, .field_count = BW_RULE_FIELDS(g_f_battle_turn) },
    { .kind = BW_EVENT_BATTLE_TRAINER_MON, .name = "battle.trainer_mon",
      .refusable = 1, .fields = g_f_battle_trainer_mon, .field_count = BW_RULE_FIELDS(g_f_battle_trainer_mon) },

    { .kind = BW_EVENT_ITEM_ADD, .name = "item.add", .refusable = 0,
      .fields = g_f_item_add, .field_count = BW_RULE_FIELDS(g_f_item_add) },
    { .kind = BW_EVENT_ITEM_USE, .name = "item.use", .refusable = 1,
      .fields = g_f_item_use, .field_count = BW_RULE_FIELDS(g_f_item_use) },
    { .kind = BW_EVENT_SHOP_BUY, .name = "shop.buy", .refusable = 1,
      .fields = g_f_shop_buy, .field_count = BW_RULE_FIELDS(g_f_shop_buy) },
    { .kind = BW_EVENT_MONEY_CHANGE, .name = "money.change", .refusable = 0,
      .fields = g_f_money_change, .field_count = BW_RULE_FIELDS(g_f_money_change) },
    { .kind = BW_EVENT_HEAL, .name = "heal", .refusable = 1,
      .fields = g_f_heal, .field_count = BW_RULE_FIELDS(g_f_heal) },
    { .kind = BW_EVENT_HEAL_HP, .name = "heal.hp", .refusable = 1,
      .fields = g_f_heal_hp, .field_count = BW_RULE_FIELDS(g_f_heal_hp) },
    { .kind = BW_EVENT_MON_REVIVE, .name = "mon.revive", .refusable = 1,
      .fields = g_f_mon_revive, .field_count = BW_RULE_FIELDS(g_f_mon_revive) },
    { .kind = BW_EVENT_MON_CURE, .name = "mon.cure", .refusable = 1,
      .fields = g_f_mon_cure, .field_count = BW_RULE_FIELDS(g_f_mon_cure) },
    { .kind = BW_EVENT_MON_PP, .name = "mon.pp", .refusable = 1,
      .fields = g_f_mon_pp, .field_count = BW_RULE_FIELDS(g_f_mon_pp) },
    { .kind = BW_EVENT_MON_FORM, .name = "mon.form", .refusable = 1,
      .fields = g_f_mon_form, .field_count = BW_RULE_FIELDS(g_f_mon_form) },

    { .kind = BW_EVENT_BADGE_GET, .name = "badge.get", .refusable = 0,
      .fields = g_f_badge_get, .field_count = BW_RULE_FIELDS(g_f_badge_get) },
    { .kind = BW_EVENT_FLAG_SET, .name = "flag.set", .refusable = 0,
      .fields = g_f_flag_set, .field_count = BW_RULE_FIELDS(g_f_flag_set) },
    { .kind = BW_EVENT_DEX_REGISTER, .name = "dex.register", .refusable = 0,
      .fields = g_f_dex_register, .field_count = BW_RULE_FIELDS(g_f_dex_register) },

    /* version 6 */
    { .kind = BW_EVENT_SCRIPT_DONE, .name = "script.done", .refusable = 0,
      .fields = g_f_script_done, .field_count = BW_RULE_FIELDS(g_f_script_done) },
    { .kind = BW_EVENT_MOVE_FORGET, .name = "move.forget", .refusable = 0,
      .fields = g_f_move_forget, .field_count = BW_RULE_FIELDS(g_f_move_forget) },
    { .kind = BW_EVENT_MON_SHINY, .name = "mon.shiny", .refusable = 0,
      .fields = g_f_mon_shiny, .field_count = BW_RULE_FIELDS(g_f_mon_shiny) },
    { .kind = BW_EVENT_ITEM_USABLE, .name = "item.usable", .refusable = 0,
      .fields = g_f_item_usable, .field_count = BW_RULE_FIELDS(g_f_item_usable) },
    { .kind = BW_EVENT_SEASON_CHANGE, .name = "season.change", .refusable = 0,
      .fields = g_f_season_change, .field_count = BW_RULE_FIELDS(g_f_season_change) },
    { .kind = BW_EVENT_ENCOUNTER_SLOT, .name = "encounter.slot", .refusable = 0,
      .fields = g_f_encounter_slot, .field_count = BW_RULE_FIELDS(g_f_encounter_slot) },
    { .kind = BW_EVENT_BATTLE_TYPE_EFFECT, .name = "battle.type_effect",
      .refusable = 0, .fields = g_f_battle_type_effect, .field_count = BW_RULE_FIELDS(g_f_battle_type_effect) },
    { .kind = BW_EVENT_STARTER_CHOICES, .name = "starter.choices", .refusable = 0,
      .fields = g_f_starter_choices, .field_count = BW_RULE_FIELDS(g_f_starter_choices) },
    { .kind = BW_EVENT_EGG_SPECIES, .name = "egg.species", .refusable = 0,
      .fields = g_f_egg_species, .field_count = BW_RULE_FIELDS(g_f_egg_species) },
    { .kind = BW_EVENT_TEXT_INPUT_DONE, .name = "text_input.done", .refusable = 0,
      .fields = g_f_text_input_done, .field_count = BW_RULE_FIELDS(g_f_text_input_done) },
    { .kind = BW_EVENT_WORLD, .name = "world", .refusable = 0,
      .fields = g_f_world, .field_count = BW_RULE_FIELDS(g_f_world) },
    { .kind = BW_EVENT_AP, .name = "ap", .refusable = 0,
      .fields = g_f_ap, .field_count = BW_RULE_FIELDS(g_f_ap) },
    { .kind = BW_EVENT_MOVE_KNOWN, .name = "move.known", .refusable = 0,
      .fields = g_f_move_known, .field_count = BW_RULE_FIELDS(g_f_move_known) },
    { .kind = BW_EVENT_WEB, .name = "web", .refusable = 0,
      .fields = g_f_web, .field_count = BW_RULE_FIELDS(g_f_web) },
    /* (its key is a text: rules see that it fired, a code mod reads it) */
    { .kind = BW_EVENT_SETTING_BUTTON, .name = "setting.button", .refusable = 0,
      .fields = NULL, .field_count = 0 },
    /* (a rule sees only its own mod's answers: run_rule) */
    { .kind = BW_EVENT_CONFIRM_DONE, .name = "confirm.done", .refusable = 0,
      .fields = g_f_confirm_done, .field_count = BW_RULE_FIELDS(g_f_confirm_done) },
    { .kind = BW_EVENT_TRADE_LINK, .name = "trade.link", .refusable = 1,
      .fields = g_f_trade_link, .field_count = BW_RULE_FIELDS(g_f_trade_link) },
    { .kind = BW_EVENT_BATTLE_LINK, .name = "battle.link", .refusable = 1,
      .fields = g_f_battle_link, .field_count = BW_RULE_FIELDS(g_f_battle_link) },
    { .kind = BW_EVENT_BATTLE_GIMMICK, .name = "battle.gimmick", .refusable = 1,
      .fields = g_f_battle_gimmick, .field_count = BW_RULE_FIELDS(g_f_battle_gimmick) },
    { .kind = BW_EVENT_BATTLE_GIMMICK_END, .name = "battle.gimmick_end", .refusable = 0,
      .fields = g_f_battle_gimmick, .field_count = BW_RULE_FIELDS(g_f_battle_gimmick) },
    { .kind = BW_EVENT_BATTLE_CODE, .name = "battle.code", .refusable = 0,
      .fields = g_f_battle_code, .field_count = BW_RULE_FIELDS(g_f_battle_code) }
};

#define BW_RULE_EVENT_COUNT \
    ((u32)(sizeof(g_events) / sizeof(g_events[0])))

const BwRuleStateField g_rule_state_fields[] = {
    { .name = "money", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "badges", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "badge", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "zone", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "player_x", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "player_z", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_count", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_SPECIES },
    { .name = "level", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_LEVEL },
    { .name = "hp", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_HP },
    { .name = "max_hp", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MAX_HP },
    { .name = "type1", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_TYPE1 },
    { .name = "type2", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_TYPE2 },
    { .name = "shiny", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "held_item", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_ITEM },
    { .name = "species_type1", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_type2", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_bst", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "caught", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "item_count", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* Version 6: a script work variable by its id (work_get, work_set). */
    { .name = "work", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },

    /* Interface version 4: more of a Pokemon's own fields. */
    { .name = "personality", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_PERSONALITY },
    { .name = "ot_id", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_OT_ID },
    { .name = "exp", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EXP },
    { .name = "friendship", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_FRIENDSHIP },
    { .name = "ability", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_ABILITY },
    { .name = "move1", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_MOVE1 },
    { .name = "move2", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_MOVE2 },
    { .name = "move3", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_MOVE3 },
    { .name = "move4", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_MOVE4 },
    { .name = "is_egg", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_IS_EGG },
    { .name = "gender", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_GENDER },
    { .name = "form", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_FORM },
    { .name = "nature", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_NATURE },
    { .name = "has_nickname", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_HAS_NICKNAME },
    { .name = "fateful", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_FATEFUL },
    { .name = "origin_game", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_ORIGIN_GAME },
    { .name = "met_location", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MET_LOCATION },
    { .name = "ball", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_BALL },
    { .name = "met_level", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MET_LEVEL },
    /* Where a reference points: its place (BW_MON_*) and, in a battle,
     * its side (0 the player's). */
    { .name = "place", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "side", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },

    /* Interface version 4: the species data by name. */
    { .name = "species_stage", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "gender_ratio", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "egg_group1", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "egg_group2", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "growth", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "catch_rate", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_base", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },

    /* Interface version 4: the world, the battle, the party as a whole,
     * item and move data. */
    { .name = "area", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "area_of", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "wild_battle", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_trainer", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_trainer2", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "play_seconds", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "owned", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_max_level", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_alive", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_has_type", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "item_pocket", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_type", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_power", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_class", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_accuracy", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_priority", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_style", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* Version 7: the Pokedex's National mode (national_dex,
     * national_dex_set).  Only 1 can be written: the game has no call
     * that turns the mode off. */
    { .name = "national_dex", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "in_battle", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* The battle gimmicks' values of a Pokemon in the party or a box, kept
     * in its record's spare word (sdk/battle_gimmick.h): the Tera type (-1
     * none set), the Dynamax level (0 to 10) and Gigantamax (0 or 1). */
    { .name = "tera_type", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "dynamax_level", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "gigantamax", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    /* Version 9: a Pokemon's numbers, in a battle the battle's own. */
    { .name = "atk", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_ATK },
    { .name = "def", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_DEF },
    { .name = "spatk", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_SPATK },
    { .name = "spdef", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_SPDEF },
    { .name = "speed", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_SPEED },
    { .name = "stage_atk", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_ATK },
    { .name = "stage_def", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_DEF },
    { .name = "stage_spatk", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_SPATK },
    { .name = "stage_spdef", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_SPDEF },
    { .name = "stage_speed", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_SPEED },
    { .name = "stage_accuracy", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_ACCURACY },
    { .name = "stage_evasion", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STAGE_EVASION },
    { .name = "status", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_STATUS },
    { .name = "battle_ability", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_BATTLE_ABILITY },
    { .name = "pp1", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_PP1 },
    { .name = "pp2", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_PP2 },
    { .name = "pp3", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_PP3 },
    { .name = "pp4", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_PP4 },
    { .name = "max_pp1", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MAX_PP1 },
    { .name = "max_pp2", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MAX_PP2 },
    { .name = "max_pp3", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MAX_PP3 },
    { .name = "max_pp4", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MAX_PP4 },
    { .name = "iv_hp", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_IV_HP },
    { .name = "iv_atk", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_IV_ATK },
    { .name = "iv_def", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_IV_DEF },
    { .name = "iv_speed", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_IV_SPEED },
    { .name = "iv_spatk", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_IV_SPATK },
    { .name = "iv_spdef", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_IV_SPDEF },
    { .name = "ev_hp", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EV_HP },
    { .name = "ev_atk", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EV_ATK },
    { .name = "ev_def", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EV_DEF },
    { .name = "ev_speed", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EV_SPEED },
    { .name = "ev_spatk", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EV_SPATK },
    { .name = "ev_spdef", .kind = BW_RULE_SK_MON, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = BW_MON_FIELD_EV_SPDEF },
    { .name = "weight", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_WEIGHT },
    { .name = "turns_out", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_TURNS_OUT },
    { .name = "last_move", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_LAST_MOVE },
    { .name = "move_streak", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_MOVE_STREAK },
    { .name = "hits_taken", .kind = BW_RULE_SK_MON, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = BW_MON_FIELD_HITS_TAKEN },
    /* ... the battle: its turn, a side's fainted Pokemon and hazards. */
    { .name = "battle_turn", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "fainted", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "spikes", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "toxic_spikes", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "stealth_rock", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* ... and, in a battle.code rule, the Pokemon of a battle id, of the
     * event's attacker and of its defender, as a subscript of the above
     * (rule_state_mon). */
    { .name = "battler", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_attacker", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_defender", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* In a battle.code rule (docs/battle-code.md): a value of the running
     * battle event by its key (battle_var, battle_var_set); the same value,
     * set multiplies it by a ratio of 4096 (battle_var_mul); the four
     * numbers the factor keeps (battle_work, battle_work_set). */
    { .name = "battle_value", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_ratio", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_work", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    /* The state of the battle's field (battle_terrain_get,
     * battle_weather_get, battle_grounded): the terrain that is up and its
     * turns left, the weather as it counts and its turns left, whether the
     * Pokemon of a battle id is on the ground. */
    { .name = "battle_terrain", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_terrain_turns", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_weather", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_weather_turns", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_grounded", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* Version 9 too: what a move, a battle, a species and the player's own
     * things are like (sdk/battle_more.c, rule_state_read). */
    { .name = "move_contact", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_punch", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_sound", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_bite", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_pulse", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_ball", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_powder", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_slicing", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_wind", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_dance", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "move_heals", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_contact", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_trick_room", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_gravity", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_weather_id", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_wonder_room", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_magic_room", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "chance", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "moved", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "stats_rose", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "stats_fell", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "highest_stat", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "last_move", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "last_target", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "missed", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "fainted_member", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "failed_ball", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "picked_move", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "picked_priority", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "hp_before", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "eaten", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "ability_on_field", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "dynamaxed", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "terastallized", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "reflect", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "light_screen", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "safeguard", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "mist", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "tailwind", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "lucky_chant", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "base_hp", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "base_atk", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "base_def", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "base_speed", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "base_spatk", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "base_spdef", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_height", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_weight", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_color", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_ability1", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_ability2", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "species_ability_h", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_types", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_moves", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "party_species", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "dex_seen", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "item_kinds", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "hour", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "weekday", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "season", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "night", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "knows", .kind = BW_RULE_SK_MON_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "learns", .kind = BW_RULE_SK_MON_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "battle_priority", .kind = BW_RULE_SK_PLAIN, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "ally", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "ally2", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    { .name = "on_field", .kind = BW_RULE_SK_INT, .writable = 0,
      .readable = 1, .writable_ok = 0, .mon_field = 0 },
    /* Clock hour offset (-23..23) and opt-in battle formula overrides (default: Gen 5). */
    { .name = "time_offset", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_crit_ratio", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_para_percent", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_status_phys_ratio", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_status_spec_ratio", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "battle_status_chip_divisor", .kind = BW_RULE_SK_INT, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    /* Runtime player battle sprite overrides (-1 = default, 0..65535 = graphic index). */
    { .name = "player_back_sprite", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    { .name = "player_front_sprite", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 },
    /* Repel steps remaining (0..255). */
    { .name = "repel_steps", .kind = BW_RULE_SK_PLAIN, .writable = 1,
      .readable = 1, .writable_ok = 1, .mon_field = 0 }
};

#define BW_RULE_STATE_COUNT \
    ((u32)(sizeof(g_rule_state_fields) / sizeof(g_rule_state_fields[0])))

/* ------------------------------------------------------------------ */
/* The name lookups                                                   */
/* ------------------------------------------------------------------ */

/* The event with this name, or NULL. */
const BwRuleEvent *rule_event_by_name(const char *name)
{
    u32 i;

    if (name == NULL || *name == '\0') {
        return NULL;
    }
    for (i = 0; i < BW_RULE_EVENT_COUNT; i++) {
        if (strcmp(g_events[i].name, name) == 0) {
            return &g_events[i];
        }
    }
    return NULL;
}

/* The event with this id, or NULL. */
const BwRuleEvent *rule_event_by_kind(u32 kind)
{
    u32 i;

    for (i = 0; i < BW_RULE_EVENT_COUNT; i++) {
        if (g_events[i].kind == kind) {
            return &g_events[i];
        }
    }
    return NULL;
}

u32 bw_mod_rule_event_kind(const char *name)
{
    const BwRuleEvent *e = rule_event_by_name(name);

    return e != NULL ? e->kind : 0u;
}

const char *bw_mod_rule_event_name(u32 kind)
{
    const BwRuleEvent *e = rule_event_by_kind(kind);

    return e != NULL ? e->name : NULL;
}

/*
 * The payload field with this name in this event, or NULL.
 */
const BwRuleField *rule_field_by_name(const BwRuleEvent *event,
                                        const char *name)
{
    u16 i;

    if (event == NULL || name == NULL) {
        return NULL;
    }
    for (i = 0; i < event->field_count; i++) {
        if (strcmp(event->fields[i].name, name) == 0) {
            return &event->fields[i];
        }
    }
    return NULL;
}

/* The state field with this name, or NULL. */
const BwRuleStateField *rule_state_by_name(const char *name)
{
    u32 i;

    if (name == NULL || *name == '\0') {
        return NULL;
    }
    for (i = 0; i < BW_RULE_STATE_COUNT; i++) {
        if (strcmp(g_rule_state_fields[i].name, name) == 0) {
            return &g_rule_state_fields[i];
        }
    }
    return NULL;
}
