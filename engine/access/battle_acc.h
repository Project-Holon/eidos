/*
 * engine/access/battle_acc.h -- what the files of the battle's speech share.
 *
 *   battle.c        whether a battle is on, its messages, the sides and their
 *                   HP, what shows without words, the keys
 *   battle_menu.c   the commands, the moves, the targets, the yes / no choice
 *   battle_bag.c    the battle Bag (ov197)
 *   battle_party.c  the battle's party list with its pages (ov198)
 *   battle_catch.c  after a catch: the Pokedex registration, the nickname question
 *
 * Every record is read through engine/ui/battle/ (bt_read finds the battle).
 */
#ifndef EIDOS_ACCESS_BATTLE_ACC_H
#define EIDOS_ACCESS_BATTLE_ACC_H

#include "access.h"
#include "battle/battle.h"

/* ---- what is said, and when --------------------------------------- */

/* A menu opens: it waits for the messages before it, else it cuts in. */
void ab_open(const AccLine *l);
/* The focus moved. */
void ab_focus(const AccLine *l);

/* 1 once a turn: the first menu of it opens. */
int  ab_turn_starts(void);
/* The Pokemon on both sides, a line each (own, foe: which sides), and how. */
void ab_sides(int own, int foe, int all, unsigned how);
/* The same for reading a line at a time. */
void ab_side_lines(void);

/* ---- words --------------------------------------------------------- */

/* 80 for "80%": never 0 for a Pokemon that stands, never 100 for a hurt one. */
int  ab_percent(int hp, int max);
/* The name of a Pokemon in battle, "Foe X" for the other side. */
void ab_name(const Bt *b, int vp, char *out, int cap);
/* Where a view position of a double or triple battle stands: "left". */
const char *ab_place(int rule, int vp);
/* The facts of a move, after its name: type, PP, class, power, accuracy. */
void ab_move_facts(AccLine *l, int id, int pp, int maxpp);

/* ---- the screens --------------------------------------------------- */

extern const AccScreen ab_screen_action, ab_screen_move, ab_screen_target, ab_screen_choice;
extern const AccScreen ab_screen_bag, ab_screen_party, ab_screen_catch;
/* battle_catch.c: the question about a nickname is typed before the Pokedex
 * entry shows; it is kept until the entry was said.  1: kept. */
int  ab_catch_message(const AccMessage *m);
void ab_catch_tick(void);

#endif
