/*
 * engine/access/menus_bag.c -- the Bag (ov070 "ITEMMENU").
 *
 * The state is the Bag's task function; the focus is its pocket, cursor row
 * and scroll (ItemMenuWork, ov070/itemmenu_types.h).  The Bag types some of
 * its messages out (message.c says those) and puts others up at once: both
 * go through one string, so a message is said here when no printer types it.
 */
#include <stdio.h>
#include <string.h>

#include "menus_parts.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "overlay.h"
#include "ui_lang.h"

#define BAG_WEAK __attribute__((weak))

extern u32   MYITEM_SAVEDATA_CountUsedSlotsInPocket(void *bag, u32 pocket) BAG_WEAK;
extern void *MYITEM_SAVEDATA_GetSlot(void *bag, u32 pocket, u32 index) BAG_WEAK;
extern u32   ITEM_GetRegisterFlagId(u32 id) BAG_WEAK;
extern u32   GAME_DATA_ContainsRecentId(void *gameData, u32 id) BAG_WEAK;
extern u16   FILE_UTIL_GetMachineMove(u16 item) BAG_WEAK;
extern u32   FILE_UTIL_GetItemParam(u32 item, u32 param, u32 heap) BAG_WEAK;
#include "../ui/core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

extern void ov070_ITEMMENU_TaskBagMain(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskListInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_HandleActionMenuChoice(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskActionMenuInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskTossConfirmInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSellConfirmInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskTossQuantityInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSellQuantityInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskOpenTossConfirm(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskOpenActionMenu(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskBeginReturnToList(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitMessageDismiss(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitMessageThenList(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskReturnToListAfterMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskStartRegisterResult(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskRegisterResultMessage(void *) BAG_WEAK;

/* recipe_bag.c */
void *ui_bag_work_now(void);

static char item_name[96];      /* for ui_item_full_name */

/* ItemMenuWork */
#define W_SAVEDATA    0x000u
#define W_BAGMODE     0x010u    /* 2: an item to hold, 4: selling, 5: a script takes one */
#define W_BAG         0x018u
#define W_ITEMS       0x020u    /* BagSlot[310]: the move mode's copy        */
#define W_TASKFN      0x4F8u
#define W_PRINTER     0x510u    /* TextStream*: a message is being typed     */
#define W_MESSAGE     0x528u    /* Strbuf*                                   */
#define W_HEAP        0x544u    /* u16                                       */
#define W_MENULIST    0x77Cu    /* TaskMenuWork*                             */
#define W_LISTMODE    0x7ECu    /* 2: the quantity shows what it sells for   */
#define W_QUANTITY    0x7F4u
#define W_POCKET      0x80Cu
#define W_CURSORROW   0x810u
#define W_SCROLL      0x814u
#define W_WORKCOPY    0x81Cu
#define W_ACTIONS     0x828u    /* u32[4]                                    */
#define W_PICKED      0x84Cu    /* the item an action is for                 */

#define POCKETS    5
#define POCKET_TM  2
#define POCKET_KEY 4
#define MSG_EMPTY  135          /* the Bag's bank, a/0/0/2 file 3            */
#define MSG_YES    132

enum { B_PASSING, B_LIST, B_MOVE, B_ACTIONS, B_QUANTITY, B_YESNO, B_MESSAGE };

static MenuFocus g_b;
static int g_pocket, g_index, g_registered, g_item;
static int g_action;            /* the entry of an item's own menu            */
static u32 g_amount, g_price;
static char g_text[512];        /* the message said (or typed) last          */

static int task_is(const void *work, void (*fn)(void *))
{
    return fn != NULL && (void *)(uintptr_t)rd32(work, W_TASKFN) == (void *)fn;
}

static int bag_state(const void *w)
{
    if (task_is(w, ov070_ITEMMENU_TaskBagMain)) {
        return B_LIST;
    }
    if (task_is(w, ov070_ITEMMENU_TaskListInput)) {
        return B_MOVE;
    }
    if (task_is(w, ov070_ITEMMENU_TaskTossQuantityInput) || task_is(w, ov070_ITEMMENU_TaskSellQuantityInput)) {
        return B_QUANTITY;
    }
    if (rdp(w, W_MENULIST) != NULL) {
        if (task_is(w, ov070_ITEMMENU_HandleActionMenuChoice)) {
            return B_ACTIONS;
        }
        if (task_is(w, ov070_ITEMMENU_TaskTossConfirmInput) || task_is(w, ov070_ITEMMENU_TaskSellConfirmInput)
            || task_is(w, ov070_ITEMMENU_TaskActionMenuInput)) {
            return B_YESNO;
        }
    }
    if (task_is(w, ov070_ITEMMENU_TaskWaitMessage) || task_is(w, ov070_ITEMMENU_TaskWaitMessageDismiss)
        || task_is(w, ov070_ITEMMENU_TaskWaitMessageThenList) || task_is(w, ov070_ITEMMENU_TaskBeginReturnToList)
        || task_is(w, ov070_ITEMMENU_TaskReturnToListAfterMessage) || task_is(w, ov070_ITEMMENU_TaskOpenTossConfirm)
        || task_is(w, ov070_ITEMMENU_TaskStartRegisterResult) || task_is(w, ov070_ITEMMENU_TaskRegisterResultMessage)
        || task_is(w, ov070_ITEMMENU_TaskOpenActionMenu)) {
        return B_MESSAGE;
    }
    return B_PASSING;       /* a fade, a flash, a button's picture: a few frames */
}

static int bag_count(const void *w, int pocket)
{
    if (rd32(w, W_WORKCOPY) != 0) {
        int i;

        for (i = 0; i < 310 && rd16(w, W_ITEMS + 4u * (u32)i) != 0; i++) {
        }
        return i;
    }
    return (int)MYITEM_SAVEDATA_CountUsedSlotsInPocket(rdp(w, W_BAG), (u32)pocket);
}

/* Entry `index`'s item, 0 for none. */
static int bag_item(const void *w, int pocket, int index, int count, int *quantity)
{
    const u8 *slot;

    *quantity = 0;
    if (index < 0 || index >= count) {
        return 0;
    }
    slot = rd32(w, W_WORKCOPY) != 0 ? (const u8 *)w + W_ITEMS + 4 * index
           : (const u8 *)MYITEM_SAVEDATA_GetSlot(rdp(w, W_BAG), (u32)pocket, (u32)index);
    if (slot == NULL) {
        return 0;
    }
    *quantity = (int)rd16(slot, 2);
    return (int)rd16(slot, 0);
}

/* On the Y menu: an item, or a whole pocket (ITEMMENU_PocketToSortFlag:
 * the ids 10 to 14 of that menu, in the pockets' order). */
static int registered_id(const void *w, u32 id)
{
    void *save = rdp(w, W_SAVEDATA);

    return save != NULL && GAME_DATA_ContainsRecentId != NULL && GAME_DATA_ContainsRecentId(save, id) == 1;
}

static int registered(const void *w, int pocket, int item)
{
    if (pocket == POCKET_KEY) {
        const u32 id = item != 0 && ITEM_GetRegisterFlagId != NULL ? ITEM_GetRegisterFlagId((u32)item) : 0x19u;

        return id != 0x19u && registered_id(w, id);
    }
    return registered_id(w, 10u + (u32)pocket);
}

/* The entry under the cursor.  `whole`: with its facts and its text. */
static void bag_entry(AccLine *l, const void *w, int pocket, int index, int count, int whole)
{
    int n, id = bag_item(w, pocket, index, count, &n);
    const u32 move = id != 0 && FILE_UTIL_GetMachineMove != NULL ? FILE_UTIL_GetMachineMove((u16)id) : 0;

    if (id == 0) {
        acc_part(l, "%s", ui_game_line(2, 3, MSG_EMPTY));
        return;
    }
    acc_part(l, "%s", ui_item_full_name((u32)id, item_name, (int)sizeof item_name));
    if (pocket != POCKET_KEY && !(pocket == POCKET_TM && n <= 1)) {
        acc_part(l, "%d", n);
    }
    if (pocket == POCKET_KEY && registered(w, pocket, id)) {
        acc_part(l, "%s", ui_tr("registered"));
    }
    if (whole) {
        if (move != 0) {
            menu_move_facts(l, move);
            acc_part(l, ui_trf("%d PP"), (int)menu_move_pp(move));
        }
        acc_part(l, "%s", ui_item_desc((u32)id));
    }
    acc_position(l, index + 1, count);
}

static void bag_title(AccLine *l, const void *w)
{
    const u32 mode = rd32(w, W_BAGMODE);
    char money[32];
    u32 have;

    acc_part(l, "%s", ui_tr("Bag"));
    if (mode == 2) {
        acc_part(l, "%s", ui_tr("choose an item to hold"));
    } else if (mode == 4) {
        acc_part(l, "%s", ui_tr("choose an item to sell"));
        if (menu_money(&have)) {
            menu_money_text(have, money, (int)sizeof money);
            acc_part(l, ui_trf("money %s"), money);
        }
    } else if (mode == 5) {
        acc_part(l, "%s", ui_tr("choose an item"));
    }
}

static void say_list(const void *w, int from)
{
    const int pocket = (int)rd32(w, W_POCKET), count = bag_count(w, pocket);
    const int index = rds32(w, W_CURSORROW) + rds32(w, W_SCROLL) + 1;
    int n, item = bag_item(w, pocket, index, count, &n);
    const int reg = registered(w, pocket, item);
    const u32 sig = menu_sig((u32)pocket, (u32)index, (u32)count, (u32)item, (u32)n);
    AccLine l;

    if (!g_b.fresh && from == B_LIST && sig == g_b.sig) {
        if (reg != g_registered) {
            g_registered = reg;
            acc_line_start(&l);
            if (pocket == POCKET_KEY) {
                acc_part(&l, "%s", ui_item_full_name((u32)item, item_name, (int)sizeof item_name));
            } else {
                acc_part(&l, ui_trf("%s pocket"), ui_game_line(2, 55, (u32)pocket));
            }
            acc_part(&l, "%s", reg ? ui_tr("registered") : ui_tr("no longer registered"));
            acc_line_say(&l, ACC_NOW);
        }
        return;
    }
    acc_line_start(&l);
    if (g_b.fresh) {
        bag_title(&l, w);
    }
    if (g_b.fresh || pocket != g_pocket) {
        acc_part(&l, ui_trf("%s pocket"), ui_game_line(2, 55, (u32)pocket));
    }
    /* back from the item's own menu or a message: the item again, short */
    bag_entry(&l, w, pocket, index, count,
              g_b.fresh || from == B_LIST || from == B_PASSING || index != g_index || pocket != g_pocket
              || item != g_item);
    acc_line_say(&l, ACC_NOW);
    g_b.fresh = 0;
    g_b.sig = sig;
    g_pocket = pocket;
    g_index = index;
    g_item = item;
    g_registered = reg;
}

/* Moving an item: it goes with the cursor through a copy of the pocket. */
static void say_move(const void *w, int from)
{
    const int pocket = (int)rd32(w, W_POCKET), count = bag_count(w, pocket);
    const int index = rds32(w, W_CURSORROW) + rds32(w, W_SCROLL) + 1;
    int n, item = bag_item(w, pocket, index, count, &n), above;
    AccLine l;

    if (from == B_MOVE && index == g_index) {
        return;
    }
    acc_line_start(&l);
    if (from != B_MOVE) {
        acc_part(&l, ui_trf("Moving %s"), ui_item_full_name((u32)item, item_name, (int)sizeof item_name));
    } else {
        above = bag_item(w, pocket, index - 1, count, &n);
        if (above != 0) {
            acc_part(&l, ui_trf("after %s"), ui_item_full_name((u32)above, item_name, (int)sizeof item_name));
        } else {
            acc_part(&l, "%s", ui_tr("first"));
        }
    }
    acc_position(&l, index + 1, count);
    acc_line_say(&l, ACC_NOW);
    g_index = index;
}

static void say_actions(const void *w, int from)
{
    /* the words of the game's action ids (sActionMsgIds, ov070 0x021BB998) */
    static const u8 k_msg[11] = { 0, 6, 16, 1, 2, 18, 3, 5, 8, 87, 0 };
    const void *menu = rdp(w, W_MENULIST);
    const int n = menu_task_count(menu), at = n > 0 ? menu_task_cursor(menu) : 0;
    u32 id;
    AccLine l;

    if (n == 0 || n > 4 || at >= n || (from == B_ACTIONS && at == g_action && !g_b.fresh)) {
        return;
    }
    id = rd32(w, W_ACTIONS + 4u * (u32)at);
    acc_line_start(&l);
    if (g_b.fresh) {
        acc_part(&l, "%s", ui_item_full_name(rd32(w, W_PICKED), item_name, (int)sizeof item_name));
    }
    acc_part(&l, "%s", ui_game_line(2, 3, id < 11 ? k_msg[id] : 0));
    acc_position(&l, at + 1, n);
    acc_line_say(&l, ACC_NOW);
    g_action = at;
    g_b.fresh = 0;
}

static void message_now(const void *w, char *out, int cap)
{
    char raw[512];

    (void)ui_strbuf_utf8(rdp(w, W_MESSAGE), raw, (int)sizeof raw, UI_TEXT_LINES);
    acc_clean(raw, out, cap);
}

static void say_quantity(const void *w, int from)
{
    const u32 n = rd32(w, W_QUANTITY);
    const int pocket = (int)rd32(w, W_POCKET), count = bag_count(w, pocket);
    const int index = rds32(w, W_CURSORROW) + rds32(w, W_SCROLL) + 1;
    const int opened = from != B_QUANTITY || g_b.fresh;
    char text[512], money[32];
    int have, item;
    AccLine l;

    if (!opened && n == g_amount) {
        return;
    }
    item = bag_item(w, pocket, index, count, &have);
    acc_line_start(&l);
    if (opened) {
        /* the game's question stands in the string until the count changes */
        message_now(w, text, (int)sizeof text);
        if (n == 1 && text[0] != 'x' && text[0] != '+') {
            acc_part(&l, "%s", text);
        }
        /* what the Bag sells an item for: half its price (ITEMMENU_GetSellTotal) */
        g_price = rd32(w, W_LISTMODE) == 2 && item != 0 && FILE_UTIL_GetItemParam != NULL
                  ? FILE_UTIL_GetItemParam((u32)item, 0, rd16(w, W_HEAP)) / 2u : 0;
    }
    acc_part(&l, "%u", (unsigned)n);
    if (g_price != 0) {
        menu_money_text(g_price * n, money, (int)sizeof money);
        acc_part(&l, "%s", money);
    }
    if (opened) {
        acc_part(&l, ui_trf("up to %d"), have);
    }
    acc_line_say(&l, ACC_NOW);
    g_amount = n;
    g_b.fresh = 0;
}

/* A message put up at once is said here; one that is typed is noted, so it
 * is not said again when its printer is gone. */
static void say_message(const void *w)
{
    char text[512];

    message_now(w, text, (int)sizeof text);
    if (text[0] == '\0' || strcmp(text, g_text) == 0) {
        return;
    }
    memcpy(g_text, text, sizeof g_text);
    if (rdp(w, W_PRINTER) == NULL) {
        acc_say(ACC_QUEUE, text);
    }
}

static void bag_poll(int entering)
{
    const void *w = ui_bag_work_now();
    int state, from;

    if (entering) {
        g_b.fresh = 1;
        g_b.state = B_PASSING;
    }
    if (w == NULL || MYITEM_SAVEDATA_GetSlot == NULL || MYITEM_SAVEDATA_CountUsedSlotsInPocket == NULL
        || rd32(w, W_POCKET) >= POCKETS) {
        return;
    }
    state = bag_state(w);
    from = g_b.state;
    if (state == B_PASSING) {
        return;
    }
    if (state == B_MESSAGE || state == B_YESNO) {
        say_message(w);
    } else {
        g_text[0] = '\0';
    }
    switch (state) {
    case B_LIST:
        say_list(w, from);
        break;
    case B_MOVE:
        say_move(w, from);
        break;
    case B_ACTIONS:
        say_actions(w, from);
        break;
    case B_QUANTITY:
        say_quantity(w, from);
        break;
    case B_YESNO: {
        const void *menu = rdp(w, W_MENULIST);
        const int at = menu_task_cursor(menu) != 0;

        g_b.state = from;
        menu_answer(&g_b, B_YESNO, ui_game_line(2, 3, MSG_YES + (u32)at), at, 2);
        break;
    }
    default:
        break;
    }
    g_b.state = state;
}

static int bag_match(void)
{
    return ui_bag_work_now() != NULL;
}

/* what each pocket holds (arm9/myitem_savedata.c, BAG_*_COUNT) */
static const int k_room[POCKETS] = { 310, 48, 109, 64, 83 };

/* The item, the room in its pocket, the money where it is sold. */
static void bag_lines(void)
{
    const void *w = ui_bag_work_now();
    const int state = w != NULL ? bag_state(w) : B_MESSAGE, pocket = w != NULL ? (int)rd32(w, W_POCKET) : 0;
    char money[32];
    int count, n, id;
    u32 have, move;
    AccLine first;

    if (state == B_MESSAGE || state == B_YESNO || pocket >= POCKETS) {
        return;
    }
    count = bag_count(w, pocket);
    id = bag_item(w, pocket, rds32(w, W_CURSORROW) + rds32(w, W_SCROLL) + 1, count, &n);
    if (id != 0) {
        acc_line_start(&first);
        acc_part(&first, "%s", ui_item_full_name((u32)id, item_name, (int)sizeof item_name));
        if (pocket != POCKET_KEY && !(pocket == POCKET_TM && n <= 1)) {
            acc_part(&first, "%d", n);
        }
        acc_lines_add("%s", first.s);
        acc_lines_add("%s", registered(w, pocket, id) ? ui_tr("registered") : "");
        move = FILE_UTIL_GetMachineMove != NULL ? FILE_UTIL_GetMachineMove((u16)id) : 0;
        if (move != 0) {
            menu_move_facts(acc_lines_each(), move);
            acc_lines_add(ui_trf("%d PP"), (int)menu_move_pp(move));
        }
        acc_lines_text(ui_item_desc((u32)id));
    }
    if (rd32(w, W_WORKCOPY) == 0) {
        acc_lines_add(ui_trf("%d free of %d"), k_room[pocket] - count, k_room[pocket]);
    }
    if (rd32(w, W_BAGMODE) == 4 && menu_money(&have)) {
        menu_money_text(have, money, (int)sizeof money);
        acc_lines_add(ui_trf("Money %s"), money);
    }
}

const AccScreen menu_screen_bag = { "bag", bag_match, bag_poll, NULL, bag_lines };
