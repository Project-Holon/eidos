/*
 * sdk/egg_menu.h -- "Restore" in the party list's menu: the pages of the
 * menu that name the Pokemon a Bad Egg of the binding move fault was
 * (sdk/egg_menu.c; the egg itself: sdk/egg_repair.h).
 */
#ifndef BW_EGG_MENU_H
#define BW_EGG_MENU_H

#include "types.h"

/* The ids the pages' entries have in the party list's menu, after the
 * game's own (0 to 21; 23 is "none yet").  6 is the game's QUIT. */
#define BW_EGG_CMD_RESTORE 0x60
#define BW_EGG_CMD_MORE    0x61
#define BW_EGG_CMD_CONFIRM 0x62
#define BW_EGG_CMD_MON0    0x68     /* the species of the page, from its first */

enum { BW_EGG_PAGE_NONE, BW_EGG_PAGE_LIST, BW_EGG_PAGE_CONFIRM };

/* 1 when the Pokemon (a party record) is such an egg and a species fits it. */
int bw_egg_menu_offered(const void *mon);

/* The entries of the page that is open: their ids and, for a species, its
 * number (else 0).  0 entries while no page is open. */
int bw_egg_menu_page(u16 *ids, u16 *species, int cap);

/* The words of an entry that is not a species, as UTF-16 with its end
 * (0xFFFF): how many units before the end, 0 when the game has the words. */
int bw_egg_menu_label(int id, u16 *units, int cap);

/* An entry was chosen for the Pokemon `mon`: the page that opens next
 * (BW_EGG_PAGE_*), or -1 when `*species` was confirmed.  Any id that is not
 * a page's closes the pages. */
int bw_egg_menu_choose(int id, const void *mon, u16 *species);

/* The page open now and the species it asks to confirm. */
int bw_egg_menu_now(u16 *species);
void bw_egg_menu_close(void);

#endif
