/*
 * engine/ui/recipe_bag.c -- the one-screen recipe for the field Bag
 * (ov070, "ITEMMENU"; docs/unified-view-recipes.md, section 3).
 *
 * The Bag is a modal over the blurred world: five pocket tabs, the item
 * list (the game's item icons, counts), the selected item's details (the
 * icon at 2x, the name, the game's own description text) and, when an item
 * is chosen, the action list (USE, GIVE, TRASH, REGISTER, ...).
 *
 * The game keeps all the logic.  Everything shown is read from the game's
 * own work area (ItemMenuWork, 32-bit layout, offsets in the comments) and
 * from its own message banks; every control becomes the bottom-screen tap
 * the game tests for (the BUTTON_MAN table sButtonHitTable, the pop-up
 * list's run-time rectangles) or a button press.
 *
 * Sub-screens the recipe does not redraw (the quantity chooser, yes/no
 * questions, messages, the move-an-item mode) show the game's own bottom
 * screen in the middle, and a click on it is a tap at that point, so no
 * state of the Bag can leave the player stuck.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "game_state.h"
#include "ui.h"
#include "kit.h"
#include "theme.h"
#include "ui_lang.h"
#include "input.h"
#include "overlay.h"
#include "bag.h"
#include "theme_pages.h"
#include "title/style_plain.h"

/* ------------------------------------------------------------------ */
/* The game                                                            */
/* ------------------------------------------------------------------ */

#if defined(__GNUC__) || defined(__clang__)
#define BAG_WEAK __attribute__((weak))
#else
#define BAG_WEAK
#endif

/* The game system (src/game/arm9/gamesystem.c), the way sdk/mp.c reads it. */

/* src/game/arm9: the bag, the messages, the input mode. */
extern u32   MYITEM_SAVEDATA_CountUsedSlotsInPocket(void *bag, u32 pocket) BAG_WEAK;
extern void *MYITEM_SAVEDATA_GetSlot(void *bag, u32 pocket, u32 index) BAG_WEAK;
extern u32   ITEM_GetRegisterFlagId(u32 id) BAG_WEAK;
extern u32   GAME_DATA_ContainsRecentId(void *gameData, u32 id) BAG_WEAK;
extern u8    UI_GetInputMode(void) BAG_WEAK;
extern void  UI_SetInputMode(u32 value) BAG_WEAK;

/* src/game/ov070/itemmenu.c: the task functions, by the overlay link's names. */
extern int  ov070_ITEMMENU_GetSellTotal(int item, int count, unsigned int heap) BAG_WEAK;
extern void *GAME_DATA_GetMiscSave(void *gameData) BAG_WEAK;
extern u32  MISC_GetMoney(void *misc) BAG_WEAK;
extern void *GAME_DATA_GetMyStatus(void *gameData) BAG_WEAK;
extern int  MYSTATUS_GetSex(void *status) BAG_WEAK;
extern void ov070_ITEMMENU_TaskBagMain(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskListInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSelectItemFlash(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSelectItem(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskOpenActionMenu(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskActionMenuInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_HandleActionMenuChoice(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskStartFadeIn(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitFadeIn(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitPocketTabPress(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitSideButtonPress(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskBeginReturnToList(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskReturnToListFromQuantity(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskReopenListFromQuantity(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskReturnFromQuantity(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitMessageDismiss(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskWaitMessageThenList(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskReturnToListAfterMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskUseNoticeMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskRegisterResultMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskStartRegisterResult(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskInputGuardMessage(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskOpenTossConfirm(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskTossAskQuantity(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskTossQuantityInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskTossConfirmInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSellQuantityInput(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSellAskConfirm(void *) BAG_WEAK;
extern void ov070_ITEMMENU_TaskSellConfirmInput(void *) BAG_WEAK;
#include "core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

/* Reads at a DS byte offset of a game struct (the layout is the decomp's;
 * pointers are 32 bits in this build). */

/* ItemMenuWork (src/game/ov070/itemmenu_types.h). */
#define W_BAGMODE     0x010u
#define W_BAG         0x018u
#define W_BAGFILTER   0x01Cu
#define W_ITEMS       0x020u    /* BagSlot[310]: the move mode's copy      */
#define W_TASKFN      0x4F8u
#define W_MSGOPEN     0x514u
#define W_MSGBANK     0x51Cu
#define W_HEAP        0x544u    /* u16                                     */
#define W_MENULIST    0x77Cu    /* TaskMenuWork*, non-zero with a pop-up   */
#define W_SAVEDATA    0x000u
#define W_POCKET      0x80Cu
#define W_CURSORROW   0x810u
#define W_SCROLL      0x814u
#define W_WORKCOPY    0x81Cu
#define W_MESSAGE     0x528u    /* Strbuf*: what the game says            */
#define W_AMOUNT      0x7F4u    /* listCount: the quantity chooser's number */
#define W_ACTIONS     0x828u    /* u32[4]: the pop-up's action ids         */

/* TaskMenuWork (src/game/arm9/app_taskmenu.c). */
#define TM_CURSOR     0x00u     /* u8                                      */
#define TM_ITEMNUM    0x24u     /* u8                                      */
#define TM_POSTYPE    0x2Cu
#define TM_CHARX      0x30u     /* u8                                      */
#define TM_CHARY      0x31u     /* u8                                      */
#define TM_WIDTH      0x32u     /* u8, in 8 px characters                  */
#define TM_HEIGHT     0x33u     /* u8                                      */

#define POCKETS 5
#define ROWS    BAG_ROWS
#define BAG_MODE_SELL 4         /* bagMode: opened by a Mart                  */

/* Bank 3 of a/0/0/2 is the bag's own: the labels and the empty state. */
#define MSG_USE      0
#define MSG_EMPTY    135
/* The game's action id to message id table (sActionMsgIds, ov070
 * 0x021BB998): USE, WALK, CHECK, GIVE, TRASH, REGISTER, DESELECT, ... */
static const u8 k_action_msg[11] = { 0, 6, 16, 1, 2, 18, 3, 5, 8, 87, 0 };

/* The pocket names, bank 0x37 of a/0/0/2 (the game's own text, used when
 * the bank cannot be read). */
const int bag_pockets = POCKETS;
static const char *const k_pocket_fallback[POCKETS] = {
    "Items", "Medicine", "TMs & HMs", "Berries", "Key Items"
};

/* The bottom-screen tap centres of the pocket tabs, by pocket id
 * (sButtonHitTable entries 4, 0, 1, 2, 3 through sTabPockets). */
static const int k_tab_tap[POCKETS][2] = {
    { 31, 72 }, { 18, 123 }, { 55, 124 }, { 92, 111 }, { 89, 74 }
};
/* The row taps: the list row r (sButtonHitTable entries 11 to 16) and the
 * registration toggle of that row (entries 17 to 22). */
static int row_tap_y(int r) { return 23 + 24 * r; }
#define ROW_TAP_X      183
#define REG_TAP_X      131
/* The bottom row of buttons: previous and next pocket, sort. */
#define PREV_TAP_X     12
#define NEXT_TAP_X     131
#define SORT_TAP_X     163
#define BUTTON_TAP_Y   180

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static void *g_seen_work;       /* the work area the caches belong to      */
static int   g_wheel_pending;
static int   g_scroll_px;       /* pixel-accurate smooth touch scroll      */
static int   g_last_scroll = -999;
static int   g_last_pocket = -1;
static int   g_was_quantity;    /* the chooser's prompt is kept in g_prompt */
static char  g_prompt[256];
static u32   g_wheel_next;

/* ------------------------------------------------------------------ */
/* Text from the game's banks                                          */
/* ------------------------------------------------------------------ */

/* The bank texts, per work area. */
#define BAG_LINES 192
static char g_msg[BAG_LINES][64];
static u8   g_msg_ok[BAG_LINES];

static void caches_clear(void)
{
    memset(g_msg_ok, 0, sizeof g_msg_ok);
}

/* A TM's or HM's move (FILE_UTIL_GetMachineMove, as the game's bag reads
 * it in ITEMMENU_DrawMoveInfo), 0 for any other item. */
extern u16 FILE_UTIL_GetMachineMove(u16 item) __attribute__((weak));
extern u32 WAZA_TOOL_GetParam(u32 move, u32 param) __attribute__((weak));

int bag_tm_move(u32 id)
{
    return FILE_UTIL_GetMachineMove != NULL && id != 0
           ? (int)FILE_UTIL_GetMachineMove((u16)id) : 0;
}

/* A message of the bag's own bank, which the game has open. */
const char *bag_msg(const void *work, u32 index)
{
    if (index >= BAG_LINES) {
        return "";
    }
    if (!g_msg_ok[index]) {
        (void)ui_open_bank_text(rdp(work, W_MSGBANK), index, g_msg[index], (int)sizeof g_msg[index], 0);
        g_msg_ok[index] = 1;
    }
    return g_msg[index];
}

/* ------------------------------------------------------------------ */
/* Reading the game's Bag                                              */
/* ------------------------------------------------------------------ */

/* What a pocket lists, and the entry at a place in it. */
int bag_pocket_count(const void *work, int pocket)
{
    return (int)MYITEM_SAVEDATA_CountUsedSlotsInPocket(rdp(work, W_BAG), (u32)pocket);
}

const u16 *bag_pocket_slot(const void *work, int pocket, int index)
{
    return (const u16 *)MYITEM_SAVEDATA_GetSlot(rdp(work, W_BAG), (u32)pocket, (u32)index);
}

/* The words of the open list of choices, in its order: their number. */
int bag_menu_words(const void *work, int n, const char **label)
{
    int i;

    for (i = 0; i < n; i++) {
        const int id = (int)rd32(work, W_ACTIONS + 4u * (u32)i);

        label[i] = bag_msg(work, k_action_msg[id < 0 || id > 10 ? 10 : id]);
    }
    return n;
}

/* The list asks how to sort or what to show, not what to do with an item. */
int bag_menu_of_kinds(const void *work)
{
    (void)work;
    return 0;
}

/* It can stand on the field's Y menu. */
int bag_registrable(u32 id)
{
    return ITEM_GetRegisterFlagId != NULL && ITEM_GetRegisterFlagId(id) != 0x19;
}

/* START sorts this pocket. */
int bag_sorts(const BagView *v)
{
    return v->pocket != 2 && v->pocket != 3 && v->pocket != 4 && v->count > 1;
}

static int task_is(const void *work, void (*fn)(void *))
{
    return fn != NULL && (void *)(uintptr_t)rd32(work, W_TASKFN) == (void *)fn;
}

/* The Bag's work area while the Bag is the app on top, else NULL.  (The spoken Bag
 * asks it too: engine/access/menus_bag.c.) */
void *ui_bag_work_now(void)
{
    void *gs, *procsys, *cur, *work;

    if (!bw_overlay_is_loaded(70)) {
        return NULL;
    }
    if (ui_game_system() == NULL ||
        MYITEM_SAVEDATA_GetSlot == NULL || MYITEM_SAVEDATA_CountUsedSlotsInPocket == NULL) {
        return NULL;
    }
    gs = ui_game_system();
    if (gs == NULL) {
        return NULL;
    }
    procsys = rdp(gs, 0x08);
    if (procsys == NULL) {
        return NULL;
    }
    cur = rdp(procsys, 0x08);
    if (cur != NULL && (int)rd32(cur, 0x04) == 170 && rdp(cur, 0x14) != NULL) {
        /* the PC boxes (BoxTask: procSys 0x04) run it on a proc system of their own, for a held item */
        procsys = rdp(rdp(cur, 0x14), 0x04);
        cur = procsys != NULL ? rdp(procsys, 0x08) : NULL;
    }
    if (cur == NULL || (int)rd32(cur, 0x04) != 70 || (int)rd32(cur, 0x08) != 2) {
        return NULL;
    }
    work = rdp(cur, 0x14);
    if (work == NULL || rdp(work, W_BAG) == NULL) {
        return NULL;
    }
    return work;
}

const u16 *bag_slot(const BagView *v, int index)
{
    if (index < 0 || index >= v->count) {
        return NULL;
    }
    if (v->sample != NULL) {
        return &v->sample->item[index].id;      /* (its number, then how many, as the game's) */
    }
    if (rd32(v->work, W_WORKCOPY) != 0) {
        return (const u16 *)((const u8 *)v->work + W_ITEMS) + 2 * index;
    }
    return bag_pocket_slot(v->work, v->pocket, index);
}

int bag_read(BagView *v, void *work)
{
    int i;

    memset(v, 0, sizeof *v);
    v->work = work;
    v->pocket = (int)rd32(work, W_POCKET);
    v->cursor_row = (int)rd32(work, W_CURSORROW);
    v->scroll = (int)rd32(work, W_SCROLL);
    v->mode = (int)rd32(work, W_BAGMODE);
    if (v->pocket < 0 || v->pocket >= POCKETS) {
        return 0;
    }
    if (rd32(work, W_WORKCOPY) != 0) {
        const u16 *items = (const u16 *)((const u8 *)work + W_ITEMS);

        for (i = 0; i < 310 && items[2 * i] != 0; i++) {
        }
        v->count = i;
    } else {
        v->count = bag_pocket_count(work, v->pocket);
    }
    /* ITEMMENU_TaskActionMenuInput is not the action list: the game opens
     * it after a TM's "Teach [move] to a Pokemon?" (message 0x3E,
     * ITEMMENU_TaskRegisterResultMessage) as that question's YES / NO.
     * Taken for the action list, it showed USE / CANCEL without the
     * question, so the move's name never showed (#24). */
    v->popup = rdp(work, W_MENULIST) != NULL &&
               (task_is(work, ov070_ITEMMENU_HandleActionMenuChoice) || bag_menu_of_kinds(work));
    v->quantity = task_is(work, ov070_ITEMMENU_TaskTossQuantityInput) ||
                  task_is(work, ov070_ITEMMENU_TaskTossAskQuantity) ||
                  task_is(work, ov070_ITEMMENU_TaskSellQuantityInput);
    v->yesno = rdp(work, W_MENULIST) != NULL && !v->popup &&
               (task_is(work, ov070_ITEMMENU_TaskTossConfirmInput) ||
                task_is(work, ov070_ITEMMENU_TaskSellConfirmInput) ||
                task_is(work, ov070_ITEMMENU_TaskActionMenuInput));
    v->waiting = task_is(work, ov070_ITEMMENU_TaskWaitMessage) ||
                 task_is(work, ov070_ITEMMENU_TaskWaitMessageDismiss) ||
                 task_is(work, ov070_ITEMMENU_TaskWaitMessageThenList) ||
                 task_is(work, ov070_ITEMMENU_TaskReturnToListAfterMessage) ||
                 task_is(work, ov070_ITEMMENU_TaskUseNoticeMessage) ||
                 task_is(work, ov070_ITEMMENU_TaskRegisterResultMessage) ||
                 task_is(work, ov070_ITEMMENU_TaskInputGuardMessage);
    v->dialog = v->quantity || v->yesno || v->waiting ||
                task_is(work, ov070_ITEMMENU_TaskOpenTossConfirm) ||
                task_is(work, ov070_ITEMMENU_TaskSellAskConfirm) ||
                task_is(work, ov070_ITEMMENU_TaskStartRegisterResult) ||
                task_is(work, ov070_ITEMMENU_TaskOpenActionMenu);
    /* States the recipe draws: the list (also while a pick flashes and the
     * pop-up opens, during the opening and while the game goes back to the
     * list), the action pop-up and the dialogs.  Anything else (the move
     * mode) shows the game's bottom screen. */
    v->other = !(v->popup || v->dialog || task_is(work, ov070_ITEMMENU_TaskBagMain) ||
                 task_is(work, ov070_ITEMMENU_TaskSelectItemFlash) ||
                 task_is(work, ov070_ITEMMENU_TaskSelectItem) ||
                 task_is(work, ov070_ITEMMENU_TaskOpenActionMenu) ||
                 task_is(work, ov070_ITEMMENU_TaskStartFadeIn) ||
                 task_is(work, ov070_ITEMMENU_TaskWaitFadeIn) ||
                 task_is(work, ov070_ITEMMENU_TaskWaitPocketTabPress) ||
                 task_is(work, ov070_ITEMMENU_TaskWaitSideButtonPress) ||
                 task_is(work, ov070_ITEMMENU_TaskBeginReturnToList) ||
                 task_is(work, ov070_ITEMMENU_TaskReturnToListFromQuantity) ||
                 task_is(work, ov070_ITEMMENU_TaskReopenListFromQuantity) ||
                 task_is(work, ov070_ITEMMENU_TaskReturnFromQuantity));
    v->browsing = task_is(work, ov070_ITEMMENU_TaskBagMain);
    v->moving = task_is(work, ov070_ITEMMENU_TaskListInput);
    if (rd32(work, W_TASKFN) == 0) {
        v->other = 0;       /* closing: keep the picture */
        v->dialog = 0;
    }
    {
        /* A state the list above does not name, for a frame or two (a
         * pocket change passes through one), is not the move mode: the
         * game's own screen shows only once such a state lasts. */
        static int unknown_frames;

        if (v->other && !task_is(work, ov070_ITEMMENU_TaskListInput)) {
            unknown_frames++;
            if (unknown_frames < 4) {
                v->other = 0;
            }
        } else {
            unknown_frames = 0;
        }
    }
    return 1;
}

const char *bag_pocket_name(int p)
{
    const char *name = ui_game_line(2, 0x37, (u32)p);

    return name[0] != '\0' ? name : ui_tr(k_pocket_fallback[p]);
}

/* ------------------------------------------------------------------ */
/* Input to the game                                                   */
/* ------------------------------------------------------------------ */

static void tap_ds(int x, int y)
{
    eidos_ui_tap(x, y, 3);
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

#define MODAL_FILL   0x2A0814u
#define MODAL_FILL2  0x1E060Eu
#define ROW_FILL     0x3C0A1Au
#define ROW_EMPTY    0x240A12u

/* The key hints bar: each hint is a button.  action: 0 press key, 1 tap. */
typedef struct Hint {
    const char *key, *what;
    u32 keymask;
    int tap_x, tap_y;       /* tap_x < 0: press keymask                    */
} Hint;

static void hints_bar(EidosUiCtx *c, int y, int w, const Hint *h, int n)
{
    int bh, top = ui_bottom_bar(c, y, 17, &bh), i, x = 6;

    if (!ui_hint_ground(c, 0, top, w, bh)) {
        ui_fill(c, 0, top, w, bh, UI_BODY2, 235);
        ui_fill(c, 0, top, w, 1, UI_EDGE, 255);
    }
    y = top + (bh - 17) / 2;
    for (i = 0; i < n; i++) {
        int kw = ui_keycap_w(h[i].key);
        int aw = ui_text_w(ui_tr(h[i].what), UI_FONT_SMALL);
        int rw = kw + 4 + aw + 4;
        int st = eidos_ui_hit(ui_rect(x - 2, top, rw, bh));

        if (st & EIDOS_UI_HOVER) {
            ui_fill(c, x - 2, y + 1, rw, 15, UI_EDGE, 255);
        }
        if (st & EIDOS_UI_CLICK) {
            if (h[i].tap_x >= 0) {
                tap_ds(h[i].tap_x, h[i].tap_y);
            } else {
                ui_game_key(h[i].keymask);
            }
        }
        ui_keycap(c, x, y + 2, h[i].key);
        x += kw + 4;
        x = ui_text(c, x, y + 2 + ui_text_y(13, UI_FONT_SMALL), ui_tr(h[i].what), UI_LIGHT,
                    UI_EDGE, UI_FONT_SMALL, 1) + 10;
    }
}

/* The description, wrapped to the box, small when it is long. */
static void draw_description(EidosUiCtx *c, int x, int y, int w, int h, const char *text)
{
    const int small = ui_wrap(text, w, UI_FONT_MEDIUM, NULL, NULL) * 14 > h, step = small ? 12 : 14;

    (void)ui_text_wrapped(c, x, y, w, step, h / step, text, UI_LIGHT, UI_RED2, small ? UI_FONT_SMALL : UI_FONT_MEDIUM);
}

static void item_row(EidosUiCtx *c, int x, int y, int w, int h, const UiImage *icon,
                     const char *name, int count, int selected, int hover)
{
    int ty = ui_text_y(h, UI_FONT_LARGE), tx = 6;
    u32 fill = selected ? UI_PINK2 : (hover ? 0x5A1530u : ROW_FILL);

    if (ui_theme_active()->bag_row != NULL) {
        ui_theme_active()->bag_row(c, x, y, w, h, icon, name, count, selected, hover);
        return;
    }
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 4, fill, selected ? UI_WHITE : UI_RED, 255);
    if (icon != NULL) {
        ui_image(c, x + 4, y + (h - icon->h) / 2, icon, 1);
        tx = 4 + icon->w + 4;
    }
    {
        EidosUiRect saved;
        char s[16];
        int room = w - tx - 6;

        s[0] = '\0';
        if (count > 0) {
            snprintf(s, sizeof s, "\xC3\x97%d", count);
            room -= ui_text_w(s, UI_FONT_LARGE) + 6;
        }
        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + tx, y, ui_max(room, 8), h);
        {
            /* a name too long for the row in the narrower letters */
            const int f = ui_text_w(name, UI_FONT_LARGE) <= room ? UI_FONT_LARGE : UI_FONT_MEDIUM;

            ui_text(c, x + tx, y + ui_text_y(h, f), name, UI_WHITE, UI_RED2, f, 1);
        }
        ui_pop(c, 0, 0, &saved);
        if (count > 0) {
            ui_text(c, x + w - 8 - ui_text_w(s, UI_FONT_LARGE), y + ty, s, UI_WHITE, UI_RED2,
                    UI_FONT_LARGE, 1);
        }
    }
}

/* A small round Y badge: the item is registered to the Y button. */
static void reg_badge(EidosUiCtx *c, int x, int y, int on, int hover)
{
    ui_ellipse(c, x, y, 12, 12, on ? UI_BAGY : UI_BODY, on ? UI_INK : UI_EDGE2, 255);
    if (hover && !on) {
        ui_ellipse(c, x + 1, y + 1, 10, 10, UI_NONE, UI_BAGY, 255);
    }
    ui_text(c, x + (12 - ui_text_w("Y", UI_FONT_SMALL)) / 2, y + ui_text_y(12, UI_FONT_SMALL), "Y",
            on ? UI_INK : UI_GREY, -1, UI_FONT_SMALL, 1);
}

int bag_registered(const BagView *v, u32 id)
{
    void *save = rdp(v->work, W_SAVEDATA);

    if (ITEM_GetRegisterFlagId == NULL || GAME_DATA_ContainsRecentId == NULL || save == NULL) {
        return 0;
    }
    return GAME_DATA_ContainsRecentId(save, ITEM_GetRegisterFlagId(id)) == 1;
}

/* The game's own bottom screen, in the middle, for the states the recipe
 * does not redraw; a click is a tap at that point. */
static void draw_game_pane(EidosUiCtx *c, const EidosUiFrame *in, int cw, int hints_y)
{
    const int cell = 4;
    int k = 1, x, y, cx, cy;
    int avail_h = hints_y - 6;

    if (in->screen_rgba[1] == NULL) {
        return;
    }
    if (avail_h >= 192 * 2 && cw >= 256 * 2) {
        k = 2;
    }
    x = (cw - 256 * k) / 2;
    y = ui_max(2, (avail_h - 192 * k) / 2 + 2);
    ui_panel(c, x - 4, y - 4, 256 * k + 8, 192 * k + 8, UI_CUT_TL | UI_CUT_BR, 6, MODAL_FILL,
             UI_RED, 255);
    ui_blit_screen(c, x, y, eidos_ui_screen(in, 1), 0, 0, 256, 192, k, 0);
    for (cy = 0; cy < 192; cy += cell) {
        for (cx = 0; cx < 256; cx += cell) {
            int st = eidos_ui_hit(ui_rect(x + cx * k, y + cy * k, cell * k, cell * k));

            if (st & EIDOS_UI_CLICK) {
                tap_ds(cx + cell / 2, cy + cell / 2);
            }
        }
    }
}

/* The tap that picks entry i of the game's pop-up list (arm9/app_taskmenu.c:
 * each entry's rectangle is built at run time from its template, the
 * template's position being the bottom right corner when posType is not 0).
 * Every pop-up list of the Bag (actions, yes/no) is one. */
void bag_menu_tap(const void *menu, int i, int n)
{
    u32 posType = rd32(menu, TM_POSTYPE);
    u32 pk = rd32(menu, TM_CHARX);
    int cx = (int)(pk & 0xFFu), cy = (int)((pk >> 8) & 0xFFu);
    int width = (int)((pk >> 16) & 0xFFu), height = (int)((pk >> 24) & 0xFFu);
    int posx = posType != 0 ? cx - width : cx;
    int posy = posType != 0 ? cy - height * n : cy;

    tap_ds(posx * 8 + width * 4, posy * 8 + 8 * height * i + height * 4);
}

/* ---- what bag_page.c does to the game ---- */

void bag_put_place(const BagView *v, int scroll, int row)
{
    const u32 s = (u32)scroll, r = (u32)row;

    memcpy((u8 *)v->work + W_SCROLL, &s, sizeof s);
    memcpy((u8 *)v->work + W_CURSORROW, &r, sizeof r);
}

void bag_tap_row(int row)    { tap_ds(ROW_TAP_X, row_tap_y(row)); }
void bag_tap_mark(int row)   { tap_ds(REG_TAP_X, row_tap_y(row)); }
void bag_tap_pocket(int p)   { tap_ds(k_tab_tap[p][0], k_tab_tap[p][1]); }

/* The open list of choices: how many, and the one its cursor is on. */
int bag_menu_state(const BagView *v, int *cur)
{
    const void *menu = rdp(v->work, W_MENULIST);

    *cur = -1;
    if (menu == NULL) {
        return 0;
    }
    *cur = (int)(rd32(menu, TM_CURSOR) & 0xFFu);
    return (int)(rd32(menu, TM_ITEMNUM) & 0xFFu);
}

void bag_menu_put(const BagView *v, int i)
{
    *((u8 *)rdp(v->work, W_MENULIST) + TM_CURSOR) = (u8)i;
}

void bag_menu_pick(const BagView *v, int i, int n)
{
    bag_menu_tap(rdp(v->work, W_MENULIST), i, n);
}

int bag_amount(const BagView *v)
{
    return (int)rd32(v->work, W_AMOUNT);
}

/* The Mart buys here: what it pays for so many, and the player's money. */
int bag_sells(const BagView *v)
{
    return v->mode == BAG_MODE_SELL;
}

int bag_sell_total(const BagView *v, u32 id, int amount)
{
    return ov070_ITEMMENU_GetSellTotal != NULL
           ? ov070_ITEMMENU_GetSellTotal((int)id, amount, rd16(v->work, W_HEAP)) : UI_NO_VALUE;
}

int bag_money(const BagView *v)
{
    void *save = rdp(v->work, W_SAVEDATA);

    return save != NULL && GAME_DATA_GetMiscSave != NULL && MISC_GetMoney != NULL
           ? (int)MISC_GetMoney(GAME_DATA_GetMiscSave(save)) : 0;
}

int bag_of_girl(const BagView *v)
{
    void *save = rdp(v->work, W_SAVEDATA);

    return save != NULL && GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetSex != NULL && MYSTATUS_GetSex(GAME_DATA_GetMyStatus(save)) == 1;
}

/* A stack of choice buttons for a pop-up list, from (x, y), going down. */
static void menu_buttons(EidosUiCtx *c, const BagView *v, const char *const *labels, int n,
                         int x, int y, int bw, int bh, int gap)
{
    void *menu = rdp(v->work, W_MENULIST);
    int cursor = menu != NULL ? (int)(rd32(menu, TM_CURSOR) & 0xFFu) : -1;
    int hover = -1, i;
    int keys = UI_GetInputMode != NULL && UI_GetInputMode() == 0;

    for (i = 0; i < n; i++) {
        if (eidos_ui_hit(ui_rect(x, y + i * (bh + gap), bw, bh)) & EIDOS_UI_HOVER) {
            hover = i;
        }
    }
    if (hover >= 0 && menu != NULL && hover != cursor && hover < n) {
        /* the game's cursor follows the mouse, so a key goes on from the
         * entry the mouse was on */
        *((u8 *)menu + TM_CURSOR) = (u8)hover;
    }
    for (i = 0; i < n; i++) {
        int ry = y + i * (bh + gap);
        int st = eidos_ui_hit(ui_rect(x, ry, bw, bh));
        int lit = hover >= 0 ? hover == i : (keys && cursor == i);

        if (ui_theme_active()->party_menu_entry != NULL) {
            /* the theme's menu button, as the party's */
            ui_theme_active()->party_menu_entry(c, x, ry, bw, bh, labels[i], lit, 0);
        } else {
            ui_panel(c, x, ry, bw, bh, UI_CUT_TL | UI_CUT_BR, 4, lit ? UI_PINK2 : ROW_FILL,
                     lit ? UI_WHITE : UI_RED, 255);
            ui_text(c, x + (bw - ui_text_w(labels[i], UI_FONT_LARGE)) / 2,
                    ry + ui_text_y(bh, UI_FONT_LARGE), labels[i], UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
        }
        if ((st & EIDOS_UI_CLICK) && menu != NULL) {
            bag_menu_tap(menu, i, n);
        }
    }
}

/* The action list, over the list, next to the picked row. */
static void draw_popup(EidosUiCtx *c, const BagView *v, int lx, int ly, int lw, int lh, int rowh)
{
    void *menu = rdp(v->work, W_MENULIST);
    const char *labels[BAG_MENU_MAX];
    int n, i, bw = 84, bh = 20, gap = 3, x, y, total;

    if (menu == NULL) {
        return;
    }
    n = (int)(rd32(menu, TM_ITEMNUM) & 0xFFu);
    if (n < 1 || n > BAG_MENU_MAX) {
        return;
    }
    n = bag_menu_words(v->work, n, labels);
    for (i = 0; i < n; i++) {
        bw = ui_max(bw, ui_text_w(labels[i], UI_FONT_LARGE) + 24);
    }
    {
        /* a theme whose picked row turns over for the choices: they stand
         * side by side inside it, and the arrows move across them */
        UiPart row = { { lx, ly + ui_clamp(v->cursor_row, 0, ROWS - 1) * (rowh + 2), lw - (v->count > ROWS ? 8 : 0), rowh },
                       1, 0, 0, 0 };

        if (ui_theme_active()->party_menu_entry != NULL && ui_part(c, "bag-menu-row", &row)) {
            int fx = row.r.x, fy = row.r.y, fw = row.r.w, fh = row.r.h;
            int cw = (fw - 16 - (n - 1) * 3) / n, cur = (int)(rd32(menu, TM_CURSOR) & 0xFFu), hover = -1;
            int keys = UI_GetInputMode != NULL && UI_GetInputMode() == 0;
            u32 k = eidos_ui_keys_pressed();

            cw = cw > 96 ? 96 : cw;
            eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_UP | BW_KEY_DOWN);
            if ((k & (BW_KEY_LEFT | BW_KEY_UP)) && cur > 0) {
                *((u8 *)menu + TM_CURSOR) = (u8)(--cur);
                eidos_ui_sound(0x548);
            } else if ((k & (BW_KEY_RIGHT | BW_KEY_DOWN)) && cur < n - 1) {
                *((u8 *)menu + TM_CURSOR) = (u8)(++cur);
                eidos_ui_sound(0x548);
            }
            for (i = 0; i < n; i++) {
                /* from the row's right end, the first choice at the left */
                EidosUiRect r = ui_rect(fx + fw - 8 - (n - i) * (cw + 3) + 3, fy + 3, cw, fh - 6);
                int st = eidos_ui_hit(r);

                if (st & EIDOS_UI_HOVER) {
                    hover = i;
                    if (i != cur) {
                        *((u8 *)menu + TM_CURSOR) = (u8)i;
                    }
                }
                ui_theme_active()->party_menu_entry(c, r.x, r.y, r.w, r.h, labels[i], hover == i || (hover < 0 && keys && cur == i), 1);
                if (st & EIDOS_UI_CLICK) {
                    bag_menu_tap(menu, i, n);
                }
            }
            return;
        }
    }
    total = n * bh + (n - 1) * gap + 12;
    x = lx + lw - bw - 6;
    y = ly + ui_clamp(v->cursor_row, 0, ROWS - 1) * (rowh + 2);
    y = ui_clamp(y + 6, ly + 6, ly + lh - total + 6);
    if (ui_theme_active()->party_menu_entry == NULL) {
        ui_panel(c, x - 6, y - 6, bw + 12, total, UI_CUT_TL | UI_CUT_BR, 6, MODAL_FILL2, UI_PINK, 250);
    } else {
        ui_fill(c, x - 4, y - 3, bw + 8, total - 6, 0x01000000u, 110);     /* a shade under the buttons */
    }
    menu_buttons(c, v, labels, n, x, y, bw, bh, gap);
}

/* The text of the game's current message, as UTF-8. */
void bag_said(const BagView *v, char *out, int max)
{
    (void)ui_strbuf_utf8(rdp(v->work, W_MESSAGE), out, max, 0);
}

/* A button with a word or a symbol; returns non-zero on a click. */
static int small_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label)
{
    int st = eidos_ui_hit(ui_rect(x, y, w, h));

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 3, (st & EIDOS_UI_HOVER) ? UI_PINK2 : ROW_FILL,
             (st & EIDOS_UI_HOVER) ? UI_WHITE : UI_RED, 255);
    ui_text(c, x + (w - ui_text_w(label, UI_FONT_LARGE)) / 2, y + ui_text_y(h, UI_FONT_LARGE),
            label, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
    return (st & EIDOS_UI_CLICK) != 0;
}

/* The dialog over the Bag: the game's own message, and what the game waits
 * for (a key, a yes/no choice, or the quantity). */
static void draw_dialog(EidosUiCtx *c, const BagView *v, int mx, int my, int mw, int mh)
{
    char msg[256];
    int dw = ui_min(mw - 24, 300), lines, dh, dx, dy, i;
    int row_h = 20;

    bag_said(v, msg, (int)sizeof msg);
    if (v->quantity) {
        /* the game overwrites the prompt with the count ("x3") while the
         * chooser runs: keep the prompt it printed first */
        if (!g_was_quantity || !(msg[0] == 'x' && msg[1] >= '0' && msg[1] <= '9')) {
            snprintf(g_prompt, sizeof g_prompt, "%s", msg);
        }
        g_was_quantity = 1;
        snprintf(msg, sizeof msg, "%s", g_prompt);
    } else {
        g_was_quantity = 0;
    }
    lines = ui_wrap(msg, dw - 24, UI_FONT_LARGE, NULL, NULL);
    if (lines < 1) {
        lines = 1;
    }
    dh = 12 + lines * 16 + ((v->quantity || v->yesno) ? row_h + 10 : 0) + 6;
    dx = mx + (mw - dw) / 2;
    dy = my + (mh - dh) / 2;
    ui_fill(c, mx + 6, my + 6, mw - 12, mh - 12, UI_INK, 120);
    if (v->waiting) {
        /* a click anywhere moves a message on, as A does */
        if (eidos_ui_hit(ui_rect(0, 0, c->canvas->w, c->canvas->h)) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_A);
        }
    }
    ui_panel(c, dx, dy, dw, dh, UI_CUT_TL | UI_CUT_BR, 8, MODAL_FILL2, UI_PINK, 255);
    (void)ui_text_wrapped(c, dx + 12, dy + 10, dw - 24, 16, lines, msg, UI_WHITE, UI_RED2, UI_FONT_LARGE);
    if (v->yesno) {
        void *menu = rdp(v->work, W_MENULIST);
        const char *labels[2];
        int bw = 56, by = dy + dh - row_h - 8;

        labels[0] = bag_msg(v->work, 132);
        labels[1] = bag_msg(v->work, 133);
        if (labels[0][0] == '\0') labels[0] = ui_tr("YES");
        if (labels[1][0] == '\0') labels[1] = ui_tr("NO");
        int cur = menu != NULL ? (int)(rd32(menu, TM_CURSOR) & 0xFFu) : -1, hover = -1;
        int keys = UI_GetInputMode != NULL && UI_GetInputMode() == 0;

        /* the game's list is stacked (UP and DOWN move its cursor); the two
         * buttons stand side by side here, so LEFT and RIGHT move it too */
        if (menu != NULL) {
            u32 k = eidos_ui_keys_pressed();

            eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
            if ((k & BW_KEY_LEFT) && cur == 1) {
                ui_game_key(BW_KEY_UP);
            } else if ((k & BW_KEY_RIGHT) && cur == 0) {
                ui_game_key(BW_KEY_DOWN);
            }
        }
        for (i = 0; i < 2; i++) {
            int bx = dx + dw - 12 - (2 - i) * bw - (1 - i) * 6;

            if (eidos_ui_hit(ui_rect(bx, by, bw, row_h)) & EIDOS_UI_HOVER) {
                hover = i;
            }
        }
        /* each button taps its own rectangle of the game's.  Lit: the
         * pointer's, else the game's cursor (#50: only the pointer lit one,
         * so with the keys neither answer showed as chosen) */
        for (i = 0; i < 2; i++) {
            int bx = dx + dw - 12 - (2 - i) * bw - (1 - i) * 6;
            int st = eidos_ui_hit(ui_rect(bx, by, bw, row_h));
            int lit = hover >= 0 ? hover == i : (keys && cur == i);

            ui_panel(c, bx, by, bw, row_h, UI_CUT_TL | UI_CUT_BR, 4, lit ? UI_PINK2 : ROW_FILL,
                     lit ? UI_WHITE : UI_RED, 255);
            ui_text(c, bx + (bw - ui_text_w(labels[i], UI_FONT_LARGE)) / 2,
                    by + ui_text_y(row_h, UI_FONT_LARGE), labels[i], UI_WHITE, UI_RED2,
                    UI_FONT_LARGE, 1);
            if ((st & EIDOS_UI_CLICK) && menu != NULL) {
                bag_menu_tap(menu, i, 2);
            }
        }
    } else if (v->quantity) {
        int cnt = bag_amount(v);
        char num[24];
        int bx = dx + 12, by = dy + dh - row_h - 8, nw = 64, wh;

        if (small_button(c, bx, by, 24, row_h, "-")) {
            ui_game_key(BW_KEY_DOWN);
        }
        snprintf(num, sizeof num, "\xC3\x97%d", cnt);
        ui_panel(c, bx + 28, by, nw, row_h, UI_CUT_TL | UI_CUT_BR, 3, ROW_EMPTY, UI_RED, 255);
        ui_text(c, bx + 28 + (nw - ui_text_w(num, UI_FONT_LARGE)) / 2,
                by + ui_text_y(row_h, UI_FONT_LARGE), num, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
        if (small_button(c, bx + 28 + nw + 4, by, 24, row_h, "+")) {
            ui_game_key(BW_KEY_UP);
        }
        if (small_button(c, dx + dw - 12 - 56 * 2 - 6, by, 56, row_h, ui_tr("OK"))) {
            ui_game_key(BW_KEY_A);
        }
        if (small_button(c, dx + dw - 12 - 56, by, 56, row_h, bag_msg(v->work, 8))) {
            ui_game_key(BW_KEY_B);
        }
        wh = eidos_ui_wheel(ui_rect(mx, my, mw, mh));
        if (wh != 0) {
            ui_game_key(wh > 0 ? BW_KEY_UP : BW_KEY_DOWN);
        }
    }
}

static int match_bag(void)
{
    return ui_bag_work_now() != NULL;
}

/* The Bag in the plain arrangement or in the theme's pieces. */
static void draw_bag(EidosUiCtx *c, const EidosUiFrame *in, BagView v)
{
    void *work = v.work;
    int cw = c->canvas->w, ch = c->canvas->h;
    int hints_y, mx, my, mw, mh, pad = 8, hdr = 22;
    int tabs_x, tabs_w, list_x, list_w, det_x, det_w, body_y, body_h;
    int rowh, i, hover_row = -1, hover_item = 0, sel_item = 0;
    int browse_input;
    char title[48];
    u32 now = in->frame;
    UiBagLayout bl;
    const UiThemeOps *theme = ui_theme_active();
    int themed = theme->bag_layout != NULL, list_y;

    hints_y = ch - ui_bar_h(c);

    /* ---- the modal ------------------------------------------------- */
    mw = ui_clamp(cw * 90 / 100, 330, 520);
    mw = ui_min(mw, cw - 8);
    mh = ui_clamp(ch * 88 / 100, 200, 300);
    mh = ui_min(mh, hints_y - 4);
    mx = (cw - mw) / 2;
    my = (hints_y - mh) / 2;
    memset(&bl, 0, sizeof bl);
    if (themed) {
        bl.w = cw;
        bl.h = hints_y;
        bl.frame.x = mx;
        bl.frame.y = my;
        bl.frame.w = mw;
        bl.frame.h = mh;
        theme->bag_layout(&bl);
        mx = bl.frame.x;
        my = bl.frame.y;
        mw = bl.frame.w;
        mh = bl.frame.h;
    }

    /* outside the modal: a click is B (not while a sub-screen is up, where
     * the pane holds the game's own screen) */
    browse_input = !v.other && !v.dialog;

    /* The pockets change with left and right, as on the DS (the game's own
     * keys), and with L and R too (the pockets are a column here): L and R
     * press the game's left and right. */
    if (browse_input && !v.popup && !v.quantity) {
        u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_L | BW_KEY_R);
        if (k & BW_KEY_L) {
            ui_game_key(BW_KEY_LEFT);
        } else if (k & BW_KEY_R) {
            ui_game_key(BW_KEY_RIGHT);
        }
    }
    if (browse_input) {
        int st = eidos_ui_hit(ui_rect(0, 0, cw, my)) | eidos_ui_hit(ui_rect(0, my + mh, cw, hints_y - my - mh)) |
                 eidos_ui_hit(ui_rect(0, my, mx, mh)) | eidos_ui_hit(ui_rect(mx + mw, my, cw - mx - mw, mh));

        if (st & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_B);
        }
    }
    if (eidos_ui_right_click()) {
        ui_game_key(BW_KEY_B);
    }

    snprintf(title, sizeof title, "%s", bag_pocket_name(v.pocket));
    if (themed) {
        if (theme->bag_backdrop != NULL) {
            theme->bag_backdrop(c, &bl, title);
        }
    } else {
        int tx;

        ui_panel(c, mx, my, mw, mh, UI_CUT_TL | UI_CUT_BR, 10, MODAL_FILL, UI_RED, 245);

        ui_fill(c, mx + 6, my + 6, mw - 12, hdr - 3, UI_BODY2, 255);
        ui_fill(c, mx + 6, my + 6 + hdr - 3, mw - 12, 1, UI_PINK, 255);
        for (i = 0; i < 5; i++) {
            ui_fill(c, mx + 10 + i, my + 10 + i, 1, 11 - 2 * i, UI_PINK, 255);
        }
        tx = ui_text(c, mx + 20, my + 6 + ui_text_y(hdr - 3, UI_FONT_LARGE), ui_tr("BAG"), UI_WHITE,
                     UI_EDGE, UI_FONT_LARGE, 1);
        ui_line(c, tx + 6, my + 6 + 15, tx + 11, my + 6 + 4, UI_EDGE2, 255);
        ui_text(c, tx + 15, my + 6 + ui_text_y(hdr - 3, UI_FONT_LARGE), title, UI_GREY, UI_EDGE,
                UI_FONT_LARGE, 1);
        /* the pocket arrows, right of the header: previous and next */
        {
            int ax = mx + mw - 6 - 40, ay = my + 6, st;

            st = eidos_ui_hit(ui_rect(ax, ay, 18, hdr - 3));
            ui_text(c, ax + 3, ay + ui_text_y(hdr - 3, UI_FONT_LARGE), "\xE2\x86\x90",
                    (st & EIDOS_UI_HOVER) ? UI_PINK : UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
            if ((st & EIDOS_UI_CLICK) && browse_input) {
                tap_ds(PREV_TAP_X, BUTTON_TAP_Y);
            }
            st = eidos_ui_hit(ui_rect(ax + 20, ay, 18, hdr - 3));
            ui_text(c, ax + 23, ay + ui_text_y(hdr - 3, UI_FONT_LARGE), "\xE2\x86\x92",
                    (st & EIDOS_UI_HOVER) ? UI_PINK : UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
            if ((st & EIDOS_UI_CLICK) && browse_input) {
                tap_ds(NEXT_TAP_X, BUTTON_TAP_Y);
            }
        }
    }

    body_y = my + 6 + hdr + 4;
    body_h = my + mh - 6 - body_y;
    tabs_x = mx + pad;
    tabs_w = mw < 360 ? 64 : 76;
    {
        /* wide enough for the longest pocket name and its count, when
         * the panel has room (a tablet's narrower canvas) */
        int need = 0;

        for (i = 0; i < POCKETS; i++) {
            need = ui_max(need, 6 + ui_text_w(bag_pocket_name(i), UI_FONT_LARGE) + 4 +
                                  ui_text_w("99", UI_FONT_SMALL) + 8);
        }
        if (need > tabs_w && need <= tabs_w + 16 && mw >= 330) {
            tabs_w = need;
        }
    }
    det_w = ui_max(mw < 360 ? 96 : 120, (mw - 2 * pad - tabs_w) * 40 / 100);
    det_x = mx + mw - pad - det_w;
    list_x = tabs_x + tabs_w + 6;
    list_w = det_x - 6 - list_x;
    rowh = ui_clamp((body_h - (ROWS - 1) * 2) / ROWS, 24, 30);
    if (themed) {
        list_x = bl.list.x;
        list_w = bl.list.w;
        body_y = bl.list.y;
        rowh = bl.rowh;
        det_x = bl.detail.x;
        det_w = bl.detail.w;
    }
    list_y = body_y;

    /* ---- the pockets ------------------------------------------------ */
    {
        int th = ui_clamp((body_h - 4 * 4) / POCKETS, 18, 26);

        for (i = 0; i < POCKETS; i++) {
            int ty = body_y + i * (th + 4);
            int st = eidos_ui_hit(themed ? bl.pocket[i] : ui_rect(tabs_x, ty, tabs_w, th));
            int sel = i == v.pocket;
            int n = v.sample != NULL ? (i == v.pocket ? v.count : 0) : bag_pocket_count(work, i);
            const char *nm = bag_pocket_name(i);

            if (themed) {
                if (theme->bag_pocket != NULL) {
                    theme->bag_pocket(c, &bl.pocket[i], i, nm, n, sel, (st & EIDOS_UI_HOVER) != 0);
                }
                if ((st & EIDOS_UI_CLICK) && browse_input && !sel) {
                    tap_ds(k_tab_tap[i][0], k_tab_tap[i][1]);
                }
                continue;
            }

            ui_panel(c, tabs_x, ty, tabs_w, th, UI_CUT_TL | UI_CUT_BR, 4,
                     sel ? UI_PINK : ((st & EIDOS_UI_HOVER) ? 0x5A1530u : ROW_FILL),
                     sel ? UI_WHITE : UI_RED, 255);
            ui_text(c, tabs_x + 6, ty + ui_text_y(th, UI_FONT_LARGE), nm, UI_WHITE,
                    sel ? (s32)UI_PINK2 : (s32)UI_RED2, UI_FONT_LARGE, 1);
            if (n > 0 && !sel) {
                char cnt[12];

                snprintf(cnt, sizeof cnt, "%d", n);
                if (6 + ui_text_w(nm, UI_FONT_LARGE) + 4 + ui_text_w(cnt, UI_FONT_SMALL) + 8 > tabs_w) {
                    cnt[0] = '\0';         /* no room beside the name */
                }
                ui_text(c, tabs_x + tabs_w - 8 - ui_text_w(cnt, UI_FONT_SMALL),
                        ty + ui_text_y(th, UI_FONT_SMALL), cnt, UI_GREY, UI_RED2, UI_FONT_SMALL, 1);
            }
            if ((st & EIDOS_UI_CLICK) && browse_input && !sel) {
                tap_ds(k_tab_tap[i][0], k_tab_tap[i][1]);
            }
        }
    }

    /* ---- the list --------------------------------------------------- */
    {
        int sb = v.count > ROWS ? 8 : 0;
        int rw = list_w - sb;
        int row_pitch = rowh + 2;
        int list_h = ROWS * row_pitch - 2;
        int max_px = ui_max(0, (v.count - ROWS) * row_pitch);
        int is_touch = eidos_ui_is_touch();
        int dragging = 0, base_row = ui_max(0, v.scroll + 1), sub_px = 0, vis_rows = ROWS;
        EidosUiRect list_clip;

        if (v.pocket != g_last_pocket || v.scroll != g_last_scroll || v.count <= ROWS) {
            g_scroll_px = ui_clamp(ui_max(0, v.scroll + 1) * row_pitch, 0, max_px);
            g_last_pocket = v.pocket;
            g_last_scroll = v.scroll;
        }
        if (browse_input && !v.popup) {
            if (v.count > ROWS) {
                if (task_is(work, ov070_ITEMMENU_TaskBagMain)) {
                    dragging = eidos_ui_scroll_px(ui_rect(list_x, body_y, list_w, list_h),
                                                  row_pitch, &g_scroll_px, max_px);
                    if (!dragging && (g_scroll_px % row_pitch) != 0) {
                        int snap = ui_clamp((g_scroll_px + row_pitch / 2) / row_pitch, 0, v.count - ROWS);

                        g_scroll_px = snap * row_pitch;
                    }
                    base_row = g_scroll_px / row_pitch;
                    sub_px = g_scroll_px % row_pitch;
                    if (base_row - 1 != v.scroll) {
                        u32 sc = (u32)(base_row - 1);

                        memcpy((u8 *)work + W_SCROLL, &sc, sizeof sc);
                        v.scroll = base_row - 1;
                    }
                    g_last_scroll = v.scroll;
                    g_wheel_pending = 0;
                } else {
                    int wh = eidos_ui_wheel(ui_rect(list_x, body_y, list_w, list_h));

                    if (wh != 0) {
                        g_wheel_pending = ui_clamp(g_wheel_pending + wh, -6, 6);
                    }
                }
            } else {
                g_wheel_pending = 0;
            }
        }
        vis_rows = sub_px > 0 ? ROWS + 1 : ROWS;

        ui_push(c, 0, 0, &list_clip);
        ui_clip(c, list_x - 2, body_y, rw + 4, list_h);
        for (i = 0; i < vis_rows; i++) {
            int ry = body_y + i * row_pitch - sub_px;
            int idx = base_row + i;
            const u16 *slot = bag_slot(&v, idx);

            if (slot == NULL || slot[0] == 0) {
                if (v.count == 0) {
                    continue;       /* the empty state is drawn below */
                }
                if (theme->bag_row != NULL) {
                    theme->bag_row(c, list_x, ry, rw, rowh, NULL, NULL, 0, 0, 0);
                } else {
                    ui_panel(c, list_x, ry, rw, rowh, UI_CUT_TL | UI_CUT_BR, 4, ROW_EMPTY, 0x4A0F22u, 255);
                }
                continue;
            } else {
                u32 id = slot[0];
                int hy0 = ui_max(ry, body_y), hy1 = ui_min(ry + rowh, body_y + list_h);
                int st = hy1 > hy0 ? eidos_ui_hit(ui_rect(list_x, hy0, rw, hy1 - hy0)) : 0;
                int cur = i < ROWS && i == v.cursor_row, sel = cur && !dragging;
                int reg = v.pocket == 4 && bag_registrable(id);
                char name[64];

                if (st & EIDOS_UI_HOVER) {
                    hover_row = i;
                    hover_item = (int)id;
                    if (!is_touch && !dragging && browse_input && !v.popup && i < ROWS &&
                        i != v.cursor_row && task_is(work, ov070_ITEMMENU_TaskBagMain)) {
                        /* the game's cursor follows the mouse, so a key
                         * goes on from the row the mouse was on */
                        u32 row = (u32)i;

                        memcpy((u8 *)work + W_CURSORROW, &row, sizeof row);
                    }
                }
                if (cur) {
                    sel_item = (int)id;     /* (its details stay up while the list is dragged) */
                }
                item_row(c, list_x, ry, rw, rowh, ui_item_icon((u16)id),
                         ui_item_full_name(id, name, (int)sizeof name),
                         v.pocket == 4 ? 0 : slot[1], sel && eidos_ui_keys_lit(),
                         (st & EIDOS_UI_HOVER) && !v.popup && !dragging);
                if (reg) {
                    int bx = list_x + rw - (v.pocket == 4 ? 18 : 0);
                    int bst = hy1 > hy0 ? eidos_ui_hit(ui_rect(bx, ry + (rowh - 12) / 2, 12, 12)) : 0;

                    reg_badge(c, bx, ry + (rowh - 12) / 2, bag_registered(&v, id), bst & EIDOS_UI_HOVER);
                    if (!dragging && (bst & EIDOS_UI_CLICK) && browse_input && !v.popup && i < ROWS) {
                        g_wheel_pending = 0;
                        tap_ds(REG_TAP_X, row_tap_y(i));
                    } else if (!dragging && (st & EIDOS_UI_CLICK) && browse_input && !v.popup &&
                               !(bst & EIDOS_UI_HOVER) && i < ROWS) {
                        g_wheel_pending = 0;
                        tap_ds(ROW_TAP_X, row_tap_y(i));
                    }
                } else if (!dragging && (st & EIDOS_UI_CLICK) && browse_input && !v.popup && i < ROWS) {
                    g_wheel_pending = 0;
                    tap_ds(ROW_TAP_X, row_tap_y(i));
                }
            }
        }
        ui_pop(c, 0, 0, &list_clip);
        if (v.count == 0) {
            const char *e = bag_msg(work, MSG_EMPTY);
            int eh = 30, ey = body_y + (ROWS * (rowh + 2) - eh) / 2;

            ui_panel(c, list_x, ey, rw, eh, UI_CUT_TL | UI_CUT_BR, 4, ROW_EMPTY, 0x4A0F22u, 255);
            ui_text(c, list_x + (rw - ui_text_w(e, UI_FONT_LARGE)) / 2,
                    ey + ui_text_y(eh, UI_FONT_LARGE), e, UI_LIGHT, UI_RED2, UI_FONT_LARGE, 1);
        }
        if (sb != 0) {
            int sh = list_h;
            int sx = list_x + rw + 3;

            ui_scrollbar(c, sx, body_y, sh, base_row, ROWS, v.count, UI_PINK);
        }
    }

    /* the wheel: fallback key stepper when not in BagMain */
    if (g_wheel_pending != 0 && now >= g_wheel_next && browse_input && !v.popup) {
        ui_game_key(g_wheel_pending > 0 ? BW_KEY_UP : BW_KEY_DOWN);
        g_wheel_pending += g_wheel_pending > 0 ? -1 : 1;
        g_wheel_next = now + 2;
    } else if (v.popup || v.other) {
        g_wheel_pending = 0;
    }

    /* ---- the details ------------------------------------------------ */
    {
        int shown = hover_item != 0 && !v.popup ? hover_item : sel_item;
        int dh = ROWS * (rowh + 2) - 2;
        int ix, iy;
        const UiImage *big;

        dh = ui_max(dh, body_h);
        if (themed) {
            body_y = bl.detail.y;
            body_h = bl.detail.h;
            if (theme->bag_detail_frame != NULL) {
                theme->bag_detail_frame(c, &bl.detail, shown != 0);
            }
        } else {
            ui_panel(c, det_x, body_y, det_w, body_h, UI_CUT_TR | UI_CUT_BL, 8, MODAL_FILL2, UI_RED, 255);
        }
        (void)hover_row;
        if (shown != 0) {
            char name[64];
            const char *nm = ui_item_full_name((u32)shown, name, (int)sizeof name);
            int mv = bag_tm_move((u32)shown), ty0;

            big = ui_item_icon((u16)shown);
            ix = det_x + det_w / 2;
            iy = body_y + 8;
            if (!themed) {
                ui_ellipse(c, ix - 28, iy + 40, 56, 14, 0x4A0F22u, UI_NONE, 255);
            }
            if (big != NULL) {
                ui_image(c, ix - big->w, iy, big, 2);
            }
            ty0 = iy + 50;
            ui_text(c, det_x + (det_w - ui_text_w(nm, UI_FONT_LARGE)) / 2, ty0, nm, UI_WHITE,
                    UI_RED2, UI_FONT_LARGE, 1);
            if (mv != 0 && WAZA_TOOL_GetParam != NULL) {
                /* the move's type, power, accuracy and PP, as the game's
                 * bag shows them under its name */
                int pw = (int)WAZA_TOOL_GetParam((u32)mv, 3), ac = ui_move_accuracy((u32)mv);
                char line[48], p1[8] = "---", a1[8] = "---";

                ui_type_tag(c, det_x + 8, ty0 + 18, 46, (int)WAZA_TOOL_GetParam((u32)mv, 0));
                if (pw > 1) snprintf(p1, sizeof p1, "%d", pw);
                if (ac > 0 && ac <= 100) snprintf(a1, sizeof a1, "%d", ac);
                snprintf(line, sizeof line, "%s %s  %s %s  PP %d", ui_tr("POWER"), p1, ui_tr("ACC"), a1,
                         (int)WAZA_TOOL_GetParam((u32)mv, 5));
                if (60 + ui_text_w(line, UI_FONT_SMALL) > det_w) {
                    /* no room beside the type: under it */
                    ui_text(c, det_x + 8, ty0 + 35, line, UI_LIGHT, UI_RED2, UI_FONT_SMALL, 1);
                    ty0 += 16;
                } else {
                    ui_text(c, det_x + 60, ty0 + 19, line, UI_LIGHT, UI_RED2, UI_FONT_SMALL, 1);
                }
                ty0 += 16;
            }
            draw_description(c, det_x + 8, ty0 + 20, det_w - 16, body_y + body_h - 6 - (ty0 + 20),
                             ui_item_desc((u32)shown));
        }
    }

    /* ---- the action list or the game's own screen ------------------- */
    if (v.popup) {
        draw_popup(c, &v, list_x, list_y, list_w, ROWS * (rowh + 2), rowh);
    }
    if (v.dialog) {
        draw_dialog(c, &v, mx, my, mw, mh);
    }

    /* ---- the key hints ---------------------------------------------- */
    {
        Hint h[5];
        int n = 0;

        h[n].key = "A";
        h[n].what = v.popup ? "Select" : (v.mode == 0 || v.mode == 1 || v.mode == 3 ? "Use" : "Select");
        h[n].keymask = BW_KEY_A;
        h[n].tap_x = -1;
        h[n].tap_y = 0;
        n++;
        h[n].key = "B";
        h[n].what = v.popup ? "Cancel" : "Back";
        h[n].keymask = BW_KEY_B;
        h[n].tap_x = -1;
        h[n].tap_y = 0;
        n++;
        h[n].key = "L R";
        h[n].what = "Pocket";
        h[n].keymask = BW_KEY_R;
        h[n].tap_x = NEXT_TAP_X;
        h[n].tap_y = BUTTON_TAP_Y;
        n++;
        if (eidos_ui_try_state() != 0) {
            /* the style chooser's preview: Y and START are its own keys */
        } else if (v.pocket == 4) {
            h[n].key = "Y";
            h[n].what = "Register";
            h[n].keymask = BW_KEY_Y;
            h[n].tap_x = -1;
            h[n].tap_y = 0;
            n++;
        } else if (bag_sorts(&v)) {
            h[n].key = "START";
            h[n].what = "Sort";
            h[n].keymask = BW_KEY_START;
            h[n].tap_x = SORT_TAP_X;
            h[n].tap_y = BUTTON_TAP_Y;
            n++;
        }
        if (v.dialog) {
            n = 0;
            if (v.quantity) {
                h[n].key = "A"; h[n].what = "OK"; h[n].keymask = BW_KEY_A;
                h[n].tap_x = -1; h[n].tap_y = 0; n++;
                h[n].key = "B"; h[n].what = "Cancel"; h[n].keymask = BW_KEY_B;
                h[n].tap_x = -1; h[n].tap_y = 0; n++;
                h[n].key = "UP DOWN"; h[n].what = "Amount";
                h[n].keymask = BW_KEY_UP; h[n].tap_x = -1; h[n].tap_y = 0; n++;
            } else if (v.yesno) {
                /* (A takes the answer under the cursor, which may be NO) */
                h[n].key = "A"; h[n].what = "Choose"; h[n].keymask = BW_KEY_A;
                h[n].tap_x = -1; h[n].tap_y = 0; n++;
                h[n].key = "B"; h[n].what = "No"; h[n].keymask = BW_KEY_B;
                h[n].tap_x = -1; h[n].tap_y = 0; n++;
            } else {
                h[n].key = "A"; h[n].what = "Continue"; h[n].keymask = BW_KEY_A;
                h[n].tap_x = -1; h[n].tap_y = 0; n++;
            }
        } else if (v.other) {
            n = 0;
            h[n].key = "B"; h[n].what = "Back"; h[n].keymask = BW_KEY_B;
            h[n].tap_x = -1; h[n].tap_y = 0; n++;
        }
        if (1) {
            hints_bar(c, hints_y, cw, h, n);
        }
    }

    if (v.other) {
        draw_game_pane(c, in, cw, hints_y);
        if (eidos_ui_right_click()) {
            ui_game_key(BW_KEY_B);
        }
    }
}

static void run_bag(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    BagView v;
    void *work = ui_bag_work_now();

    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;     /* an app: the field is not running */
    view->hide_2d = 1;
    if (work == NULL || !bag_read(&v, work)) {
        return;
    }
    if (work != g_seen_work) {
        g_seen_work = work;
        caches_clear();
        g_wheel_pending = 0;
    }
    if (UI_THEME_PAGE(bag)) {
        view->sharp = 1;
        bag_page(c, in, &v);
        if (v.other && !v.moving) {
            draw_game_pane(c, in, c->canvas->w, c->canvas->h - ui_bar_h(c));
        }
        return;
    }
    draw_bag(c, in, v);
}

/* The Bag of a made-up player (title/style_plain.h), its second item chosen. */
int bag_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon)
{
    const EidosUiFrame *in = eidos_ui_frame_in();
    BagView v;

    (void)mon;
    if (in == NULL) {
        return -1;
    }
    memset(&v, 0, sizeof v);
    v.sample = s;
    v.pocket = s->pocket;
    v.scroll = -1;
    v.cursor_row = 1;
    while (v.count < UI_SAMPLE_ITEMS && s->item[v.count].id != 0) {
        v.count++;
    }
    g_last_pocket = -1;
    draw_bag(c, in, v);
    g_last_pocket = -1;
    return 1;
}

static void reset_bag(void)
{
    g_seen_work = NULL;
    g_wheel_pending = 0;
    g_scroll_px = 0;
    g_last_scroll = -999;
    g_last_pocket = -1;
    g_wheel_next = 0;
    caches_clear();
}

static const EidosUiRecipe recipe_bag = { "bag", match_bag, run_bag, reset_bag, 0 };

const EidosUiRecipe *const ui_recipes_bag[] = { &recipe_bag };
const u32 ui_recipes_bag_count = 1;
