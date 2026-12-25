/*
 * engine/access/menus_shop.c -- buying at the Poke Mart and the other shops
 * (ShopTask, ov021/scrcmd_proc_fld_types.h).  Selling is the Bag's
 * (menus_bag.c); the clerk's words are typed out, so message.c says them.
 */
#include <stdio.h>
#include <string.h>

#include "menus_parts.h"
#include "game_mem.h"
#include "game_text.h"
#include "input.h"
#include "offsets.h"
#include "ui_lang.h"

#define SH_WEAK __attribute__((weak))

extern u32  MYITEM_SAVEDATA_GetItemQuantity(void *bag, u32 item, u32 heap) SH_WEAK;
extern u32  BSUBWAY_SCOREDATA_GetBattlePoints(void *data) SH_WEAK;
extern u32  MISC_GetMoney(void *misc) SH_WEAK;
extern void BMP_MENULIST_GetPos(void *menu, u16 *scroll, u16 *row) SH_WEAK;
extern u16  FILE_UTIL_GetMachineMove(u16 item) SH_WEAK;

const u8 *ui_shop_task_now(void);       /* recipe_shop.c */

/* ShopTask, its ShopWork at 0x08 */
#define T_STATE     0x00u       /* u8: 4 while the shop screen runs          */
#define T_SHOPSTATE 0x08u       /* u8                                        */
#define T_HEAP      0x0Cu       /* u16                                       */
#define T_MONEY     0x14u       /* MiscSave*                                 */
#define T_BAG       0x18u
#define T_POINTS    0x20u       /* the Battle Points' record                 */
#define T_ITEMS     0x28u       /* ShopItem[40]: u16 id, pad, s32 price      */
#define T_COUNT     0x168u      /* u16                                       */
#define T_USESBP    0x16Bu      /* u8                                        */
#define T_YESNO     0x18Cu      /* BmpMenu*: its cursor 0x2D                 */
#define T_MSGBANK   0x190u
#define T_LIST      0x1ACu      /* BmpMenuList*                              */
#define T_PRICE     0x208u
#define T_MAXQTY    0x20Cu
#define T_QTY       0x210u      /* u16                                       */

enum { S_LIST = 1, S_QTY = 3, S_YESNO = 7, S_MESSAGE = 10 };
#define MSG_QUIT 11             /* the shop's bank: the list's last row      */

static MenuFocus g_sh;
static u32 g_have, g_amount;
static int g_paid;              /* the money changed and the list is still to come */

static int shop_match(void)
{
    const u8 *t = ui_shop_task_now();

    return t != NULL && rd8(t, T_STATE) == 4u;
}

static u32 purse(const u8 *t)
{
    if (rd8(t, T_USESBP) != 0) {
        return rdp(t, T_POINTS) != NULL && BSUBWAY_SCOREDATA_GetBattlePoints != NULL
               ? BSUBWAY_SCOREDATA_GetBattlePoints(rdp(t, T_POINTS)) : 0;
    }
    return MISC_GetMoney != NULL ? MISC_GetMoney(rdp(t, T_MONEY)) : 0;
}

static void price_text(const u8 *t, u32 price, char *out, int cap)
{
    if (rd8(t, T_USESBP) != 0) {
        snprintf(out, (size_t)cap, ui_trf("%u BP"), (unsigned)price);
    } else {
        menu_money_text(price, out, cap);
    }
}

static void say_purse(const u8 *t, unsigned how)
{
    char text[32];

    price_text(t, purse(t), text, (int)sizeof text);
    acc_sayf(how, rd8(t, T_USESBP) != 0 ? ui_trf("You have %s") : ui_trf("Money %s"), text);
}

void menu_shop_money(unsigned how)
{
    const u8 *t = ui_shop_task_now();

    if (t != NULL) {
        say_purse(t, how);
    }
}

/* Entry `at` of the list; `whole`: with its facts and its text. */
static void item_part(AccLine *l, const u8 *t, int at, int whole)
{
    const u32 id = rd16(t, T_ITEMS + 8u * (u32)at);
    const u32 move = FILE_UTIL_GetMachineMove != NULL ? FILE_UTIL_GetMachineMove((u16)id) : 0;
    char text[96];

    acc_part(l, "%s", ui_item_full_name(id, text, (int)sizeof text));
    price_text(t, rd32(t, T_ITEMS + 8u * (u32)at + 4u), text, (int)sizeof text);
    acc_part(l, "%s", text);
    if (MYITEM_SAVEDATA_GetItemQuantity != NULL && rdp(t, T_BAG) != NULL) {
        acc_part(l, ui_trf("%d in the Bag"), (int)MYITEM_SAVEDATA_GetItemQuantity(rdp(t, T_BAG), id, rd16(t, T_HEAP)));
    }
    if (whole) {
        if (move != 0) {
            menu_move_facts(l, move);
        }
        acc_part(l, "%s", ui_item_desc(id));
    }
}

static int list_at(const u8 *t)
{
    void *list = rdp(t, T_LIST);
    u16 scroll = 0, row = 0;

    if (list == NULL || BMP_MENULIST_GetPos == NULL) {
        return -1;
    }
    BMP_MENULIST_GetPos(list, &scroll, &row);
    return (int)scroll + (int)row;
}

static void say_item(const u8 *t, int from)
{
    const int count = (int)rd16(t, T_COUNT), at = list_at(t);
    u32 sig;
    char text[96];
    AccLine l;

    if (at < 0 || count > 40) {
        return;
    }
    sig = menu_sig((u32)at, (u32)count, 0, 0, 0);
    if (at > count || (!g_sh.fresh && from == S_LIST && sig == g_sh.sig)) {
        return;
    }
    acc_line_start(&l);
    if (g_sh.fresh) {
        acc_part(&l, "%s", ui_tr("Shop"));
        price_text(t, purse(t), text, (int)sizeof text);
        acc_part(&l, ui_trf("you have %s"), text);
    }
    if (at < count) {
        item_part(&l, t, at, g_sh.fresh || from == S_LIST || sig != g_sh.sig);
    } else {
        (void)ui_open_bank_text(rdp(t, T_MSGBANK), MSG_QUIT, text, (int)sizeof text, 0);
        acc_part(&l, "%s", text);
    }
    acc_position(&l, at + 1, count + 1);
    /* after a purchase: behind the money that is left */
    acc_line_say(&l, from == S_LIST || g_sh.fresh || !g_paid ? ACC_NOW : ACC_QUEUE);
    g_paid = 0;
    g_sh.fresh = 0;
    g_sh.sig = sig;
}

static void say_amount(const u8 *t, int from)
{
    const u32 n = rd16(t, T_QTY);
    char text[32];
    AccLine l;

    if (from == S_QTY && n == g_amount && !g_sh.fresh) {
        return;
    }
    price_text(t, n * rd32(t, T_PRICE), text, (int)sizeof text);
    acc_line_start(&l);
    acc_part(&l, "%u", (unsigned)n);
    acc_part(&l, "%s", text);
    if (from != S_QTY) {
        acc_part(&l, ui_trf("up to %d"), (int)rd32(t, T_MAXQTY));
    }
    /* the clerk's "how many?" first */
    acc_line_say(&l, from == S_QTY ? ACC_NOW : ACC_QUEUE);
    g_amount = n;
    g_sh.fresh = 0;
}

static void shop_poll(int entering)
{
    const u8 *t = ui_shop_task_now();
    int state, from;
    u32 have;

    if (entering) {
        g_sh.fresh = 1;
        g_sh.state = 0;
        g_paid = 0;
    }
    if (t == NULL) {
        return;
    }
    state = (int)rd8(t, T_SHOPSTATE);
    from = g_sh.state;
    have = purse(t);
    if (g_sh.fresh) {
        g_have = have;
    } else if (have != g_have) {
        g_have = have;
        g_paid = 1;
        say_purse(t, ACC_QUEUE);
    }
    switch (state) {
    case S_LIST:
        say_item(t, from);
        break;
    case S_QTY:
        say_amount(t, from);
        break;
    case S_YESNO: {
        const void *menu = rdp(t, T_YESNO);
        const int at = menu != NULL ? (int)rd8(menu, MENU_SELECTED) & 1 : 0;

        if (menu == NULL) {
            return;
        }
        menu_answer(&g_sh, S_YESNO, at == 0 ? ui_tr("YES") : ui_tr("NO"), at, 2);
        break;
    }
    default:
        return;                 /* a message, or between two states */
    }
    g_sh.state = state;
}

static void shop_lines(void)
{
    const u8 *t = ui_shop_task_now();
    const int at = t != NULL ? list_at(t) : -1;
    char text[32];

    if (t == NULL || rd8(t, T_SHOPSTATE) == S_MESSAGE || rd8(t, T_SHOPSTATE) == S_YESNO) {
        return;
    }
    if (at >= 0 && at < (int)rd16(t, T_COUNT) && at < 40) {
        item_part(acc_lines_each(), t, at, 1);
    }
    price_text(t, purse(t), text, (int)sizeof text);
    acc_lines_add(rd8(t, T_USESBP) != 0 ? ui_trf("You have %s") : ui_trf("Money %s"), text);
}

const AccScreen menu_screen_shop = { "shop", shop_match, shop_poll, NULL, shop_lines };
