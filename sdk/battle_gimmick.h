/*
 * sdk/battle_gimmick.h -- battle gimmicks: Mega Evolution, Z-Moves, Dynamax,
 * Terastallization and a mod's own kinds (docs/battle-gimmicks.md).
 *
 * The choice travels in the fight action word: the gimmick kind in bits
 * 23-25 (low three bits) and 27-31 (high five bits), 0 for none.  The
 * client adds it when its choice step ends (stubs/ov/patch_ov093_btl_client_auto.c),
 * and the server's gimmick step runs it before the turn's first move
 * (stubs/ov/patch_ov093_btl_server_flow_gimmick.c).
 *
 * The tables come from the mods: <mod>/eidos/tables/mega.txt, one line a
 * Mega Evolution:
 *
 *     <species>[.<form>] = form=<form> item=<item>
 *     <species>[.<form>] = form=<form> move=<move>
 *
 * Everything here takes and gives plain numbers: the game's structs stay in
 * the patches.
 */
#ifndef BW_PORT_BATTLE_GIMMICK_H
#define BW_PORT_BATTLE_GIMMICK_H

#include "game_numbers.h"
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The kinds.  0 is none; a mod's own kinds come after ours. */
enum {
    BW_GIMMICK_NONE = 0,
    BW_GIMMICK_MEGA = 1,
    BW_GIMMICK_Z = 2,
    BW_GIMMICK_DYNAMAX = 3,
    BW_GIMMICK_TERA = 4,
    BW_GIMMICK_KINDS = 256
};

/*
 * eidos's own server command, past the game's last (docs/battle-gimmicks.md,
 * "The server's command"): the packing (a byte, a byte, two halfwords) and
 * the sub-op the terrains use, 6: the view holds the background whose first
 * file of a/0/9/5 is the first value - 1 (0: none), with the movement in the
 * second, a signed byte across and one down (sdk/battle_held_bg.h).  Sub-ops
 * 7 and 8 are a gimmick's animation (docs/battle-gimmicks.md, "The start
 * animation").
 */
#define BW_GIMMICK_CMD        0x60
#define BW_GIMMICK_CMD_LAYOUT 0x54
#define BW_GIMMICK_BACKGROUND 6
#define BW_GIMMICK_ANIM_ARM   7
#define BW_GIMMICK_ANIM_PLAY  8
#define BW_GIMMICK_HIDE       9     /* a Pokemon's picture is hidden (1) or there again (0) */

#define BW_GIMMICK_CLIENTS 4    /* the battle's clients (BTL_CLIENT_MAX) */
#define BW_GIMMICK_POKES 24     /* battle ids 0..23 */

/* The kind a fight action word carries, and the word with `kind` in it. */
u32 bw_gimmick_word_kind(u32 word);
u32 bw_gimmick_word_set(u32 word, u32 kind);

/* Read the tables of the enabled mods (after bw_bh_load). */
void bw_gimmick_load(void);

/*
 * The gimmicks' own battle lines, in the battle's bank of lines that name a
 * Pokemon (bank 14: a row for the player's own, the next for a wild one, the
 * next for a foe's): "X has Mega Evolved into Mega Y!" (argument 1 is the
 * Pokemon again, for its species' name: two names, so the game reads the
 * rows as a pair's, 0 the player's, 4 a wild one's, 6 a foe's), "X
 * surrounded itself with its Z-Power!" and "X unleashes its full-force
 * Z-Move!".  The wording is the later games' own in English, French,
 * Italian, German and Spanish.  A mod's own line at a row wins.
 * bw_gimmick_battle_line: the row, or 0 when it has no line in the game's
 * language (the game's own line is shown, or none).
 */
#define BW_GIMMICK_LINE_BANK        GAME_TEXT_BATTLE_SETS
#define BW_GIMMICK_LINE_MEGA        0
#define BW_GIMMICK_LINE_Z_POWER     1
#define BW_GIMMICK_LINE_Z_MOVE      2
#define BW_GIMMICK_LINE_DYN_BLOCK   3       /* "The move was blocked by the power of Dynamax!" */
#define BW_GIMMICK_LINE_Z_RESET     4       /* "X returned its decreased stats to normal using its Z-Power!" */
#define BW_GIMMICK_LINE_COUNT       5
#define BW_GIMMICK_ROW_MEGA         2100u   /* 2100 to 2106 */
#define BW_GIMMICK_ROW_Z_POWER      2110u   /* 2110 to 2112 */
#define BW_GIMMICK_ROW_Z_MOVE       2113u   /* 2113 to 2115 */
#define BW_GIMMICK_ROW_DYN_BLOCK    2116u   /* 2116 to 2118 (no name in it: the three rows are one sentence) */
#define BW_GIMMICK_ROW_Z_RESET      2119u   /* 2119 to 2121 */
u32 bw_gimmick_battle_line(int which);

/*
 * What a Dynamaxed Pokemon stops (docs/battle-gimmicks.md, "Dynamax's
 * immunities").  bw_gimmick_dyn_blocks: how the move `move` of the game's
 * category `category` (WAZA_TOOL_GetCategory) ends against a Dynamaxed
 * target: BW_GIMMICK_DYN_PASS, or it is stopped with the block line (a
 * move whose power comes from the target's weight, a status move that
 * forces a switch), with "It doesn't affect X..." (a one-hit KO move) or
 * with "But it failed!" (Skill Swap, Entrainment).  A mod's move that works
 * like one of them (sdk/battle_handlers.h) counts as it.
 * bw_gimmick_dyn_no_sick: 1 for a condition a Dynamaxed Pokemon cannot get
 * (Disable, also from Cursed Body, Encore, Torment).
 */
#define BW_GIMMICK_DYN_PASS         0
#define BW_GIMMICK_DYN_BLOCKED      1
#define BW_GIMMICK_DYN_UNAFFECTED   2
#define BW_GIMMICK_DYN_FAILED       3
int bw_gimmick_dyn_blocks(u32 move, u32 category);
int bw_gimmick_dyn_no_sick(u32 sickId);

/*
 * A status move as a Z-Move (the later games' rule): the move itself runs,
 * and before it the user gets the move's Z-Power effect.
 * bw_gimmick_z_status: 1 when `item` is the Z-Crystal of `type` (a
 * z_moves.txt type line), so a status move of that type can be one.
 * bw_gimmick_z_effect: the effect of `move` (BW_Z_*; a z_moves.txt
 * `status <move> = effect=<n> [stat=<n>] [stages=<n>]` line, else the
 * later games' list for this game's moves), with the stat (1 Attack,
 * 2 Defense, 3 Sp. Atk, 4 Sp. Def, 5 Speed, 6 accuracy, 7 evasiveness)
 * and the stages of a BW_Z_BOOST.
 */
#define BW_Z_NONE           0
#define BW_Z_BOOST          1       /* one stat rises */
#define BW_Z_ALL            2       /* Attack, Defense, Sp. Atk, Sp. Def and Speed rise one stage */
#define BW_Z_CRIT           3       /* the critical-hit ratio rises two stages (as Focus Energy) */
#define BW_Z_RESET          4       /* the user's lowered stats go back to normal */
#define BW_Z_HEAL           5       /* the user's HP is restored in full */
#define BW_Z_HEAL_NEXT      6       /* the HP of the Pokemon that comes in for the user is restored in full */
#define BW_Z_CENTER         7       /* the user becomes the centre of attention (as Follow Me) */
#define BW_Z_CURSE          8       /* a Ghost type: BW_Z_HEAL; any other: Attack one stage */
int bw_gimmick_z_status(u32 item, u32 type);
int bw_gimmick_z_effect(u32 move, u32 *stat, u32 *stages);

/* A new battle: no trainer has used a gimmick, no Pokemon keeps a form. */
void bw_gimmick_battle_reset(void);

/*
 * The Mega Evolution a Pokemon can take: its species, its form now, the
 * item it holds and its moves (`moves[count]`).  Gives the Mega form, or -1
 * when no line fits.
 */
int bw_gimmick_mega_form(u32 species, u32 form, u32 item, const u16 *moves, u32 count);

/*
 * Z-Moves (<mod>/eidos/tables/z_moves.txt):
 *
 *     type <type> = item=<item> zmove=<move> [power=<n>]
 *     <species>[.<form>] = item=<item> move=<move> zmove=<move> [power=<n>]
 *
 * bw_gimmick_z_for: the Z-Move a Pokemon of `species` and `form` holding
 * `item` makes of `move` (of type `type`; `damaging` 0 for a status move,
 * which a type line does not take), or 0; *power the line's power or 0
 * (the later games' table from the base move's power then:
 * bw_gimmick_z_power).  A species line comes before a type line.
 */
u32 bw_gimmick_z_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging, u32 *power);
u32 bw_gimmick_z_power(u32 basePower);

/*
 * A Z-Move's turn on the server: the step notes it (bw_gimmick_z_set), the
 * move's turn takes it in place of the move chosen (bw_gimmick_z_take, once),
 * and the power calculation asks for its power while the move runs
 * (bw_gimmick_z_power_of: 0 when `move` is not the Pokemon's Z-Move this
 * turn).  bw_gimmick_z_turn: a new turn, no Z-Move runs.
 */
void bw_gimmick_z_set(int pokeId, u32 zmove, u32 power);
int  bw_gimmick_z_take(int pokeId, u32 *zmove);
u32  bw_gimmick_z_power_of(int pokeId, u32 move);
void bw_gimmick_z_turn(void);

/*
 * Dynamax (<mod>/eidos/tables/max_moves.txt):
 *
 *     type <type> = move=<move>                     the Max Move of a type
 *     guard = move=<move>                           what a status move becomes
 *     <species>[.<form>] = gmax=<form> type=<type> move=<move>
 *
 * A table with a type line turns Dynamax on.  bw_gimmick_max_for: the Max
 * Move a move of `type` becomes (`damaging` 0: the guard), the G-Max Move
 * when `gmax` and a species line fits; bw_gimmick_gmax_form: the
 * Gigantamax form of a species line, or 0.  bw_gimmick_max_power: the later
 * games' table from the base move's power (`low`: a Fighting or Poison move).
 */
int bw_gimmick_dynamax_on(void);
u32 bw_gimmick_max_for(u32 species, u32 form, int gmax, u32 type, int damaging);
u32 bw_gimmick_gmax_form(u32 species, u32 form);
u32 bw_gimmick_max_power(u32 basePower, int low);

/*
 * A Dynamax on each copy of a battle Pokemon: its max HP before, the ratio
 * in 4096ths, and whether the copy is the server's (which counts the
 * turns).  The battle's resets, write-backs and reloads unscale and rescale
 * the HP with it.  bw_gimmick_dynamaxed: the server's copy is.
 * bw_gimmick_dyn_tick: one turn of the Pokemon's Dynamax is over; 1 when
 * it was the last.  bw_gimmick_swap_active: the move `move` runs this turn
 * in place of the one chosen, with `power` (a Max Move).  bw_gimmick_flow:
 * the server's flow, kept by the gimmick step for the turn's end.
 */
void bw_gimmick_dyn_set(int pokeId, const void *poke, u32 baseMax, u32 mult, int server);
int  bw_gimmick_dyn(int pokeId, const void *poke, u32 *baseMax, u32 *mult, int *server);
void bw_gimmick_dyn_clear(int pokeId, const void *poke);
int  bw_gimmick_dynamaxed(int pokeId);

/* gimmick_items.txt `ability=switch` (1: between its species' two) and `ability=hidden` (2: to the hidden one, and back);
 * 0: another item.  The line that says what it has now. */
int  bw_gimmick_item_ability(u32 item);
u32  bw_gimmick_ability_line(u32 ability, int language, const u16 *mon_tag, u32 tag_len,
                             u32 (*name)(u32 ability, u16 *out, u32 max), u16 *out, u32 max);
u32  bw_ability_item_to(void *pp, u32 item);    /* sdk/mod_event_items.c */
void bw_gimmick_dyn_turns_set(int pokeId, u32 turns);
int  bw_gimmick_dyn_tick(int pokeId);
void bw_gimmick_swap_active(int pokeId, u32 move, u32 power);
/* Its damage class (1 physical, 2 special), which is the chosen move's for a type line's; 0: its own record's. */
void bw_gimmick_class_set(u32 move, u32 cls);
u32  bw_gimmick_class_of(u32 move);
int  bw_gimmick_z_own(u32 zmove);       /* a species line names it */

/* The move chosen, which a Z-Move or Max Move runs in place of: the server
 * does not announce it or play it ("X used Tackle!" before the Z-Move).
 * bw_gimmick_swap_quiet_set notes it when the swap is made;
 * bw_gimmick_swap_quiet answers 1 for that Pokemon and move until `done`
 * is passed (the last of the two calls). */
void bw_gimmick_swap_quiet_set(int pokeId, u32 move);
int  bw_gimmick_swap_quiet(int pokeId, u32 move, int done);
void bw_gimmick_flow_set(void *flow);
void *bw_gimmick_flow(void);

/*
 * Terastallization (<mod>/eidos/tables/tera.txt, which turns it on, empty
 * or not):
 *
 *     <species>[.<form>] = type=<type>      a Tera type the species always has
 *
 * bw_gimmick_tera_type: the Tera type of a Pokemon of `species` and `form`
 * (a line's, else `firstType`, the species' first type, until the
 * per-Pokemon data has its own).  bw_gimmick_tera_set and bw_gimmick_tera:
 * a copy's Tera type and the types it had, which the copy keeps when it
 * comes in again and which still count for the same-type bonus.
 */
int  bw_gimmick_tera_on(void);
u32  bw_gimmick_tera_type(u32 species, u32 form, u32 firstType);
void bw_gimmick_tera_set(int pokeId, const void *poke, u32 type, u32 orig1, u32 orig2);
int  bw_gimmick_tera(int pokeId, const void *poke, u32 *type, u32 *orig1, u32 *orig2);

/*
 * The per-Pokemon data, in the box record's spare word (the game's value id
 * 0x72, POKE_TOOL_PARAM_SPARE_WORD; the game never reads it):
 *
 *     bits 0-7    (the ability's high byte, for mods past ability 255)
 *     bits 8-12   Tera type + 1, 0 none (the table's or the species' type)
 *     bits 13-16  Dynamax level 0-10
 *     bit 17      Gigantamax
 *     bits 18-31  a trainer's member: the gimmick kinds its trainer may use
 *                 with it, bit 17 + kind (kinds 1 to 14); the player's own
 *                 Pokemon do not use them
 *
 * bw_gimmick_mon_allows: whether the word lets a trainer use `kind`.  The
 * setters give the word with one field changed (`allowed`: bit kind - 1 a
 * kind).
 *
 * bw_gimmick_mon_tera: the Tera type the word gives, or -1.
 * bw_gimmick_dynamax_mult: the max HP ratio in 4096ths of the word's Dynamax
 * level (150% and 5% a level, as the later games).
 */
/* Gigantamax on the server: the form Pokemon `pokeId` goes back to when its
 * Dynamax ends (-1 clears; bw_gimmick_gmax_base answers -1 for none). */
void bw_gimmick_gmax_set(int pokeId, int baseForm);
int  bw_gimmick_gmax_base(int pokeId);

/*
 * The animations of the gimmicks (the tables' `anim` and `anim_end`, a move
 * whose script plays; 0 none) and the size a Dynamax holds (`size`, 4096ths;
 * 0 none): a line's own value, else its table's.
 */
#define BW_GIMMICK_LOOK_ANIM      0
#define BW_GIMMICK_LOOK_ANIM_END  1
#define BW_GIMMICK_LOOK_SIZE      2
u32 bw_gimmick_mega_anim(u32 species, u32 form, u32 item, const u16 *moves, u32 count);
u32 bw_gimmick_z_anim_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging);
u32 bw_gimmick_max_look(u32 species, u32 form, int gmax, int which);
u32 bw_gimmick_tera_anim(u32 species, u32 form);

/* The start animation of the Z-Move noted for the turn (bw_gimmick_z_set). */
void bw_gimmick_z_anim_set(int pokeId, u32 anim);
u32  bw_gimmick_z_anim(int pokeId);

/*
 * On a client.  bw_gimmick_size_set: the copy `poke` is shown at `size`
 * 4096ths of its own size until it is set again (4096) or leaves the field
 * (bw_gimmick_size_leave); bw_gimmick_size answers it, 4096 for none.
 * bw_gimmick_change_set: what an animation changes (sprite, HP box);
 * bw_gimmick_change_now runs it, once: the effect script's command
 * ShowNewForm (80), else the script's end.
 */
void bw_gimmick_size_set(int pokeId, const void *poke, u32 size);
u32  bw_gimmick_size(int pokeId, const void *poke);
/* The client's battle the sizes are of (its BtlMain and BtlSide): 0 when no
 * size is held. */
void bw_gimmick_size_battle_set(void *main, void *side);
int  bw_gimmick_size_battle(void **main, void **side);
void bw_gimmick_size_reset(void);       /* a battle view begins or ends: no size is held */
void bw_gimmick_size_leave(int pokeId, const void *poke);
void bw_gimmick_change_set(int (*change)(void));
void bw_gimmick_change_now(void);

/* A gimmick's animation has no script: said once a move on stderr. */
void bw_gimmick_anim_missing(u32 move);

#define BW_GIMMICK_SPARE_WORD 0x72u
int bw_gimmick_mon_tera(u32 spare);
u32 bw_gimmick_dynamax_mult(u32 spare);
u32 bw_gimmick_mon_dynamax(u32 spare);
int bw_gimmick_mon_gmax(u32 spare);
int bw_gimmick_mon_allows(u32 spare, u32 kind);
u32 bw_gimmick_spare_set_tera(u32 spare, u32 type);
u32 bw_gimmick_spare_set_dynamax(u32 spare, u32 level);
u32 bw_gimmick_spare_set_gmax(u32 spare, int on);
u32 bw_gimmick_spare_set_allowed(u32 spare, u32 allowed);

/*
 * Items that change a Pokemon's gimmick values when used on it from the Bag
 * (<mod>/eidos/tables/gimmick_items.txt):
 *
 *     <item> = [tera=<type id>] [dynamax=<1..10>] [gigantamax=on|off|switch]
 *
 * `tera` sets the Tera type, `dynamax` raises the Dynamax level by that
 * much (10 at most), `gigantamax` turns Gigantamax on, off or over.
 * bw_gimmick_item: the item has a line.  bw_gimmick_item_apply: the spare
 * word `spare` after the item (the same word when it changes nothing: the
 * party screen then says the game's "it won't have any effect").
 */
int bw_gimmick_item(u32 item);
u32 bw_gimmick_item_apply(u32 item, u32 spare);

/*
 * The line the party screen shows when the item is used on a Pokemon whose
 * spare word is `spare`, in the game's language, as text units: its first
 * change's (the Tera type, else the Dynamax level, else Gigantamax).
 * `mon_tag` (`tag_len` units) is the game's own tag for the Pokemon's name,
 * put where the line names it; `type_name` gives a type's name as units.
 * Returns the count, 0 when the item changes nothing.
 */
u32 bw_gimmick_item_line(u32 item, u32 spare, int language, const u16 *mon_tag, u32 tag_len,
                         u32 (*type_name)(u32 type, u16 *out, u32 max), u16 *out, u32 max);

/* 1 when `form` of `species` is a form only a gimmick gives in battle (a
 * Mega form): the battle keeps it on switch-out, and the party gets the
 * Pokemon's own form back at the end. */
int bw_gimmick_is_battle_form(u32 species, u32 form);

/* Whether the trainer of client `clientId` used `kind` in this battle, and
 * the mark that it did: the server's record. */
int  bw_gimmick_used(u32 clientId, u32 kind);
void bw_gimmick_mark_used(u32 clientId, u32 kind);

/* The same on the client's side: the client sent `kind` in an action word
 * (the server runs on one machine of a link battle, so a client keeps its
 * own record, which hides the move screen's button). */
int  bw_gimmick_sent(u32 clientId, u32 kind);
void bw_gimmick_mark_sent(u32 clientId, u32 kind);

/*
 * The form and ability a copy `poke` of battle Pokemon `pokeId` keeps for the
 * rest of the battle (a Mega's), which the battle's resets on switch-out go
 * back to in place of the Pokemon's own.  The server and every client keep
 * copies: each sets its own when it changes the copy's form
 * (BTL_POKEPARAM_ChangeForm).  bw_gimmick_kept answers 1 and the two values
 * when the copy keeps one.
 */
void bw_gimmick_keep(int pokeId, const void *poke, u32 form, u32 ability);
int  bw_gimmick_kept(int pokeId, const void *poke, u32 *form, u32 *ability);
void bw_gimmick_keep_clear(int pokeId, const void *poke);

/*
 * Test switch EIDOS_DEBUG_GIMMICK (docs/test-switches.md): the kind the
 * player's side uses whenever it can, as if chosen on the move screen
 * (1 Mega), else 0.
 */
u32 bw_gimmick_debug_player(void);

/*
 * The move screen (engine/ui/battle/).  bw_gimmick_offer: the kinds
 * the screen offers battle Pokemon `pokeId` (its trainer's client is
 * pokeId / 6) with its species, form, held item and moves (their types and
 * whether they deal damage), one bit a kind (1u << kind), or 0: for each,
 * its trainer has not sent the kind, no other Pokemon of the trainer has it
 * chosen this turn, and a table line fits.  bw_gimmick_ui_set: the player's
 * choice for the Pokemon (0 none), which the client adds to the move's
 * action word when the turn's choices are sent, and then clears
 * (stubs/ov/patch_ov093_btl_client_auto.c).
 */
u32  bw_gimmick_offer(int pokeId, u32 species, u32 form, u32 item, const u16 *moves, const u8 *types,
                      const u8 *damaging, u32 count, int transformed);
void bw_gimmick_ui_set(int pokeId, u32 kind);
u32  bw_gimmick_ui(int pokeId);
void bw_gimmick_ui_clear(void);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_BATTLE_GIMMICK_H */
