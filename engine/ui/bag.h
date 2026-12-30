/*
 * engine/ui/bag.h -- the field Bag's own parts: recipe_bag.c reads the game
 * and draws the plain arrangement, bag_page.c fills a theme's page.
 */
#ifndef EIDOS_UI_BAG_H
#define EIDOS_UI_BAG_H

#include "ui.h"
#include "kit.h"

#define BAG_ROWS     6          /* the rows of the game's list                 */
#define BAG_MENU_MAX 8

struct UiStyleSample;

typedef struct BagView {
    void *work;
    int   pocket;
    int   cursor_row;
    int   scroll;           /* first visible entry is scroll + 1           */
    int   count;            /* entries in the shown list                   */
    int   mode;             /* bagMode                                     */
    int   popup;            /* the action list is up                       */
    int   other;            /* a sub-screen the recipe does not redraw     */
    int   dialog;           /* a message, a question or the quantity chooser */
    int   quantity;         /* the quantity chooser is up                  */
    int   yesno;            /* a yes/no list is up                         */
    int   waiting;          /* a message waits for a key (A advances it)   */
    int   browsing;         /* the list takes the keys                     */
    int   moving;           /* the chosen item is being moved by hand      */
    const struct UiStyleSample *sample; /* a made-up player's Bag (bag_plain; work NULL then), or NULL */
} BagView;

extern const int bag_pockets;

void *ui_bag_work_now(void);
int bag_read(BagView *v, void *work);
const u16 *bag_slot(const BagView *v, int index);           /* the item's number, how many */
int bag_pocket_count(const void *work, int pocket);
const u16 *bag_pocket_slot(const void *work, int pocket, int index);
const char *bag_pocket_name(int p);
const char *bag_msg(const void *work, u32 index);
void bag_said(const BagView *v, char *out, int max);
int bag_menu_words(const void *work, int n, const char **label);
int bag_menu_of_kinds(const void *work);
void bag_menu_tap(const void *menu, int i, int n);
int bag_registrable(u32 id);
int bag_registered(const BagView *v, u32 id);
int bag_sorts(const BagView *v);
int bag_tm_move(u32 id);
void bag_put_place(const BagView *v, int scroll, int row);  /* the game's list and its cursor */
void bag_tap_row(int row);
void bag_tap_mark(int row);
void bag_tap_pocket(int p);
int bag_menu_state(const BagView *v, int *cur);
void bag_menu_put(const BagView *v, int i);
void bag_menu_pick(const BagView *v, int i, int n);
int bag_amount(const BagView *v);
int bag_sells(const BagView *v);
int bag_sell_total(const BagView *v, u32 id, int amount);
int bag_money(const BagView *v);
int bag_of_girl(const BagView *v);

/* bag_page.c */
void bag_page(EidosUiCtx *c, const EidosUiFrame *in, const BagView *v);

#endif
