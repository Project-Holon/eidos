/*
 * engine/access/menus_parts.h -- what the menus' readers (menus_*.c) share:
 * a Pokemon, a move, an item and the money as spoken words, and what a
 * screen said last.
 */
#ifndef EIDOS_ACCESS_MENUS_PARTS_H
#define EIDOS_ACCESS_MENUS_PARTS_H

#include "access.h"

/* What a screen's focus was when it was last spoken.  `fresh`: say the
 * screen's title too, once it can be read (its first frames often cannot). */
typedef struct MenuFocus {
    u32 sig;
    int state;
    int fresh;
} MenuFocus;

/* One number of up to five, for comparing a focus with the last one. */
u32 menu_sig(u32 a, u32 b, u32 c, u32 d, u32 e);


/* ---- Pokemon ---- */
/* Name, species and form where the name does not tell them, shiny, level, HP, status, gender and held item as the party list shows
 * them; an Egg is only "Egg".  hp < 0: the Pokemon's own. */
void menu_mon(AccLine *l, void *mon, int hp);
void menu_mon_name(void *mon, char *out, int cap);          /* an Egg: "Egg"         */
const char *menu_status(void *mon, u32 hp);                 /* "poisoned", ... or "" */

/* ---- moves ---- */
const char *menu_move_name(u32 move);
/* Type, category, power, accuracy. */
void menu_move_facts(AccLine *l, u32 move);
const char *menu_move_text(u32 move);
u32 menu_move_pp(u32 move);

/* ---- money ---- */
int  menu_money(u32 *out);                                  /* 0: not known          */
void menu_money_text(u32 amount, char *out, int cap);       /* "$3000"               */

/* ---- the game's touch menus (APP_TASKMENU) ---- */
int  menu_task_count(const void *menu);
int  menu_task_cursor(const void *menu);
void menu_task_label(const void *menu, int i, char *out, int cap);
/* A yes/no: its answer under the cursor, said when it opens (after its
 * question) and when the cursor moves. */
void menu_answer(MenuFocus *f, int state, const char *label, int at, int count);

/* ---- the screens ---- */
extern const AccScreen menu_screen_x;           /* menus_x.c       */
extern const AccScreen menu_screen_shortcut;
extern const AccScreen menu_screen_bag;         /* menus_bag.c     */
extern const AccScreen menu_screen_party;       /* menus_party.c   */
extern const AccScreen menu_screen_summary;     /* menus_summary.c */
extern const AccScreen menu_screen_relearn;     /* menus_learn.c   */
extern const AccScreen menu_screen_evolution;
extern const AccScreen menu_screen_egg;
extern const AccScreen menu_screen_shop;        /* menus_shop.c    */
void menu_shop_money(unsigned how);             /* or the Battle Points */

void menu_x_tick(void);
int menu_x_key(int scancode, unsigned mods);

/* SDL's scancodes */
#define SC_T_KEY  23

#endif
