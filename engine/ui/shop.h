/*
 * engine/ui/shop.h -- the shop's own parts: recipe_shop.c reads the game and
 * draws the plain arrangement, shop_page.c fills a theme's page.
 */
#ifndef EIDOS_UI_SHOP_H
#define EIDOS_UI_SHOP_H

#include "ui.h"
#include "kit.h"

/* ShopWork.state (SHOP_STATE_*). */
enum {
    S_INIT = 0, S_LIST = 1, S_QTY_ENTER = 2, S_QTY = 3, S_LIST_RESUME = 4,
    S_YESNO_OPEN = 5, S_YESNO_OPEN2 = 6, S_YESNO = 7, S_PURCHASE = 8,
    S_BONUS = 9, S_MESSAGE = 10, S_EXIT = 11
};

enum { SHOP_PAYS_MONEY, SHOP_PAYS_BP, SHOP_PAYS_ITEM };

#define BANK_MOVES      203     /* a move's name and its words, by its number */
#define BANK_MOVE_TEXTS 202

typedef struct Shop {
    const u8 *t;            /* the ShopTask                                */
    int       state;        /* S_*                                         */
    int       count;        /* items for sale                              */
    int       cursor;       /* the game's cursor: 0..count (count = Quit)  */
    int       pays;         /* SHOP_PAYS_*                                 */
    u32       pay_item;     /* the item it takes                           */
    int       tm;           /* a TM shop                                   */
    int       moves;        /* it teaches moves: the list has their numbers */
} Shop;

int shop_state(int state);
int shop_room_ends(void);       /* the player's room is a Pokémon Center's */
void shop_trade(Shop *s);
int shop_read(Shop *s, const u8 *t);
const char *shop_quit(const Shop *s);
void shop_said(const Shop *s, char *out, int max);
u32 shop_purse(const Shop *s);
u32 shop_item(const Shop *s, int i, u32 *price);
u32 shop_in_bag(const Shop *s, u32 item);
u32 shop_amount(const Shop *s, u32 *most, u32 *price);
const char *shop_name(const Shop *s, u32 id, char *out, int max);
const char *shop_desc(const Shop *s, u32 id);
void shop_put(const Shop *s, int idx, int first);
int shop_yesno(const Shop *s);
void shop_yesno_put(const Shop *s, int i);

/* shop_page.c */
void shop_page(EidosUiCtx *c, const EidosUiFrame *in, const Shop *s, EidosUiView *view);

#endif
