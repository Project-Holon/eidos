/*
 * engine/ui/recipe_shop.c -- the one-screen recipe for the Poke Mart's
 * buy list (the shop script command, ov021 scrcmd_shop.c; the work is the
 * ShopTask the command allocates, docs/unified-view-recipes.md).
 *
 * The shop is a modal over the blurred world: the item list (the game's
 * item icons, names, prices), the money, the selected item's details (the
 * icon at 2x, the game's description, how many are in the bag) and the
 * prompts: the quantity chooser, the buy confirmation and the game's own
 * messages.  Blue is the Mart's colour.
 *
 * The game keeps all the logic.  Everything shown is read from the game's
 * ShopTask (32-bit layout, offsets in the comments); every control becomes
 * the key the game tests: the list and the yes/no list move with UP and
 * DOWN, the quantity with UP, DOWN, LEFT and RIGHT, A decides and B backs
 * out.  A click on a row therefore walks the game's cursor to that row, one
 * step every few frames, and presses A when it is there.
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
#include "ui_lang.h"
#include "dsmem.h"
#include "input.h"
#include "overlay.h"
#include "shop.h"
#include "theme_pages.h"

/* ------------------------------------------------------------------ */
/* The game                                                            */
/* ------------------------------------------------------------------ */

#if defined(__GNUC__) || defined(__clang__)
#define SH_WEAK __attribute__((weak))
#else
#define SH_WEAK
#endif

extern void *GAMESYSTEM_GetGameData(const void *gs) SH_WEAK;
extern void *GAME_DATA_GetMiscSave(void *gd) SH_WEAK;
extern void *GAMESYSTEM_GetMyPlayerWork(const void *gs) SH_WEAK;
extern u16   GAME_DATA_GetPlayerZoneId(const void *pw) SH_WEAK;
extern u32   ZONEDATA_GetMatrixId(u32 zone) SH_WEAK;
extern void *GAME_DATA_GetMyItem(void *gd) SH_WEAK;
extern u32   MISC_GetMoney(void *misc) SH_WEAK;
extern u32   BSUBWAY_SCOREDATA_GetBattlePoints(void *data) SH_WEAK;
extern u32   MYITEM_SAVEDATA_GetItemQuantity(void *bag, u32 item, u32 heap) SH_WEAK;
extern void  BMP_MENULIST_GetPos(void *menu, u16 *scroll, u16 *row) SH_WEAK;
extern u8    UI_GetInputMode(void) SH_WEAK;
extern void  UI_SetInputMode(u32 value) SH_WEAK;
#include "core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

/* Reads at a DS byte offset of a game struct (the layout is the decomp's;
 * pointers are 32 bits in this build). */

/* ShopTask (ov021/scrcmd_proc_fld_types.h): state 0x00, shopKind 0x02,
 * ShopWork at 0x08.  The ShopWork offsets below are from the task start. */
#define T_STATE       0x00u     /* u8: 4 while the shop screen runs        */
#define T_KIND        0x02u     /* u8                                      */
#define T_MONEY       0x14u     /* MiscSave*                               */
#define T_BAG         0x18u     /* MyItem*                                 */
#define T_HEAP        0x0Cu     /* u16                                     */
#define T_SHOPSTATE   0x08u     /* u8: the shop's own state                */
#define T_ITEMS       0x28u     /* ShopItem[40]: u16 id, pad, s32 price    */
#define T_COUNT       0x168u    /* u16                                     */
#define T_ISTM        0x16Au    /* u8                                      */
#define T_USESBP      0x16Bu    /* u8: battle points instead of money      */
#define SHOP_ITEMS    40
#define T_YESNO       0x18Cu    /* BmpMenu*                                */
#define T_MSGBANK     0x190u    /* the shop's message bank                 */
#define T_TEXT        0x1A0u    /* Strbuf*: the message the game prints    */
#define T_PRINTER     0x1C0u    /* TextPrinter*: what prints it            */
#define T_LIST        0x1ACu    /* BmpMenuList*                            */
#define ML_COUNT      0x10u     /* its entries, rows shown, first and row  */
#define ML_ROWS       0x12u
#define ML_SCROLL     0x40u
#define ML_ROW        0x42u
#define T_ITEMID      0x204u    /* u16: the picked item                    */
#define T_PRICE       0x208u    /* u32                                     */
#define T_MAXQTY      0x20Cu    /* u32                                     */
#define T_QTY         0x210u    /* u16                                     */
#define T_BPDATA      0x20u     /* BsubwayScoreData*                       */
#define YN_CUR        0x2Du     /* BmpMenu: the row its cursor is on       */

#define MSG_QUIT      11        /* the shop's bank: the list's last row     */
#define ITEM_ID_MAX   0x280
/* ------------------------------------------------------------------ */
/* Finding the shop                                                    */
/* ------------------------------------------------------------------ */

#define SCRIPT_WORK_MAGIC 0x3643Fu

/* A pointer into the game's main memory, wherever the host keeps it
 * (sdk/dsmem.h): the words read on the way are not always pointers. */
static int ds_ptr(const void *p)
{
    return bw_ds_game_ptr(p);
}

static int g_log;

/* The ShopTask while the shop screen runs, else NULL: the current event is
 * a script event whose script work keeps the task as its user work. */
static const u8 *shop_task(void)
{
    void *gs, *ev, *ew, *gd, *sw = NULL;
    const u8 *task;
    int i;

    if (!bw_overlay_is_loaded(21) || ui_game_system() == NULL || GAMESYSTEM_GetGameData == NULL ||
        GAME_DATA_GetMiscSave == NULL || GAME_DATA_GetMyItem == NULL) {
        return NULL;
    }
    gs = ui_game_system();
    if (!ds_ptr(gs)) {
        return NULL;
    }
    ev = rdp(gs, 0x18);
    if (!ds_ptr(ev)) {
        return NULL;
    }
    ew = rdp(ev, 0x0C);
    if (!ds_ptr(ew)) {
        return NULL;
    }
    /* the event work: the script system and the script work, in one order
     * or the other */
    for (i = 0; i < 2 && sw == NULL; i++) {
        void *cand = rdp(ew, 4u * (u32)i);

        if (ds_ptr(cand) && rd32(cand, 0x00) == SCRIPT_WORK_MAGIC) {
            sw = cand;
        }
    }
    if (sw == NULL) {
        return NULL;
    }
    task = (const u8 *)rdp(sw, 0x3C);
    if (!ds_ptr(task)) {
        return NULL;
    }
    gd = GAMESYSTEM_GetGameData(gs);
    /* the task has the shop's save pointers the start command filled in */
    if (gd == NULL || rdp(task, T_MONEY) != GAME_DATA_GetMiscSave(gd) ||
        rdp(task, T_BAG) != GAME_DATA_GetMyItem(gd) || rd16(task, T_HEAP) != 0x15u) {
        return NULL;
    }
    return task;
}

/* For the spoken shop (engine/access/menus_shop.c). */
const u8 *ui_shop_task_now(void) { return shop_task(); }

/* The map every Pokemon Center has.  Its room ends just right of the shop's clerk, the Mall's goes on. */
#define SHOP_CENTER_MATRIX 13u

int shop_room_ends(void)
{
    const void *pw = ui_game_system() != NULL && GAMESYSTEM_GetMyPlayerWork != NULL
                   ? GAMESYSTEM_GetMyPlayerWork(ui_game_system()) : NULL;

    return pw != NULL && GAME_DATA_GetPlayerZoneId != NULL && ZONEDATA_GetMatrixId != NULL
        && ZONEDATA_GetMatrixId(GAME_DATA_GetPlayerZoneId(pw)) == SHOP_CENTER_MATRIX;
}

/* The shop's own state as an S_*. */
int shop_state(int state)
{
    return state;
}

/* What it sells and what it takes for it. */
void shop_trade(Shop *s)
{
    s->tm = rd8(s->t, T_ISTM) == 1;
    s->pays = rd8(s->t, T_USESBP) != 0 ? SHOP_PAYS_BP : SHOP_PAYS_MONEY;
}

int shop_read(Shop *s, const u8 *t)
{
    u16 scroll = 0, row = 0;
    void *list;

    memset(s, 0, sizeof *s);
    s->t = t;
    s->state = shop_state((int)rd8(t, T_SHOPSTATE));
    s->count = (int)rd16(t, T_COUNT);
    shop_trade(s);
    if (s->count < 0 || s->count > SHOP_ITEMS || s->state == S_INIT || s->state >= S_EXIT) {
        return 0;
    }
    list = rdp(t, T_LIST);
    if (list != NULL && BMP_MENULIST_GetPos != NULL) {
        BMP_MENULIST_GetPos(list, &scroll, &row);
        s->cursor = (int)scroll + (int)row;
    }
    if (s->cursor > s->count) {
        s->cursor = s->count;
    }
    return 1;
}

/* The recipe holds the scene while the camera moves in and out too (task
 * states 0 to 3 and 5 to 6), so the world does not change look between the
 * speech and the shop. */
static int match_shop(void)
{
    const u8 *t = shop_task();

    return t != NULL && rd8(t, T_STATE) <= 6u;
}

/* A shop is up (engine/access/front_choice.c leaves its lists to the shop's reader). */
int eidos_ui_shop_up(void) { return match_shop(); }

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */

static char g_quit[32];
static const void *g_seen;

const char *shop_quit(const Shop *s)
{
    if (g_quit[0] == '\0') {
        (void)ui_open_bank_text(rdp(s->t, T_MSGBANK), MSG_QUIT, g_quit, (int)sizeof g_quit, 0);
        if (g_quit[0] == '\0') {
            snprintf(g_quit, sizeof g_quit, "%s", ui_tr("Quit"));
        }
    }
    return g_quit;
}

/* The page of the message that the game shows (its text buffer), as UTF-8. */
void shop_said(const Shop *s, char *out, int max)
{
    (void)ui_strbuf_page(rdp(s->t, T_TEXT), rdp(s->t, T_PRINTER), out, max, 0);
}

/* What the player has of what the shop takes. */
u32 shop_purse(const Shop *s)
{
    if (s->pays == SHOP_PAYS_BP) {
        void *bp = rdp(s->t, T_BPDATA);

        return bp != NULL && BSUBWAY_SCOREDATA_GetBattlePoints != NULL ? BSUBWAY_SCOREDATA_GetBattlePoints(bp) : 0;
    }
    if (s->pays == SHOP_PAYS_ITEM) {
        return shop_in_bag(s, s->pay_item);
    }
    return MISC_GetMoney != NULL ? MISC_GetMoney(rdp(s->t, T_MONEY)) : 0;
}

/* An entry of its list: 0 past the last. */
u32 shop_item(const Shop *s, int i, u32 *price)
{
    if (i < 0 || i >= s->count) {
        *price = 0;
        return 0;
    }
    *price = rd32(s->t, T_ITEMS + 8u * (u32)i + 4u);
    return rd16(s->t, T_ITEMS + 8u * (u32)i);
}

const char *shop_name(const Shop *s, u32 id, char *out, int max)
{
    return s->moves ? ui_game_line(2, BANK_MOVES, id) : ui_item_full_name(id, out, max);
}

const char *shop_desc(const Shop *s, u32 id)
{
    return s->moves ? ui_game_line(2, BANK_MOVE_TEXTS, id) : ui_item_desc(id);
}

/* How many of an item the Bag holds. */
u32 shop_in_bag(const Shop *s, u32 item)
{
    void *bag = rdp(s->t, T_BAG);

    return bag != NULL && MYITEM_SAVEDATA_GetItemQuantity != NULL
           ? MYITEM_SAVEDATA_GetItemQuantity(bag, item, rd16(s->t, T_HEAP)) : 0;
}

/* The number chosen, the most there can be, and the price of one. */
u32 shop_amount(const Shop *s, u32 *most, u32 *price)
{
    *most = rd32(s->t, T_MAXQTY);
    *price = rd32(s->t, T_PRICE);
    return rd16(s->t, T_QTY);
}

/* The game's cursor goes to entry idx; `first` is the first one shown. */
void shop_put(const Shop *s, int idx, int first)
{
    u8 *list = (u8 *)rdp(s->t, T_LIST);
    int rows, last;
    u16 scroll, row;

    if (list == NULL) {
        return;
    }
    rows = ui_max(1, (int)rd16(list, ML_ROWS));
    last = ui_max(0, (int)rd16(list, ML_COUNT) - rows);
    scroll = (u16)ui_clamp(first, 0, last);
    if (idx < (int)scroll || idx >= (int)scroll + rows) {
        scroll = (u16)ui_clamp(idx < (int)scroll ? idx : idx - rows + 1, 0, last);
    }
    row = (u16)ui_clamp(idx - (int)scroll, 0, rows - 1);
    memcpy(list + ML_SCROLL, &scroll, sizeof scroll);
    memcpy(list + ML_ROW, &row, sizeof row);
}

/* YES and NO: the row the game's cursor is on, or -1; and put there. */
int shop_yesno(const Shop *s)
{
    const void *menu = rdp(s->t, T_YESNO);

    return s->state == S_YESNO && menu != NULL ? (int)rd8(menu, YN_CUR) : -1;
}

void shop_yesno_put(const Shop *s, int i)
{
    u8 *menu = (u8 *)rdp(s->t, T_YESNO);

    if (menu != NULL) {
        menu[YN_CUR] = (u8)i;
    }
}

/* ------------------------------------------------------------------ */
/* Input to the game                                                   */
/* ------------------------------------------------------------------ */

/* The game's cursor walks to a goal row, one step every few frames; at the
 * goal A is pressed when `decide` is set.  One goal at a time: a new click
 * replaces the old.  The yes/no list has its own goal. */
static int g_goal = -1, g_goal_a;
static int g_yn_goal = -1;
static u32 g_next;
static int g_top;               /* the first list row shown                */
static int g_scroll_px;         /* pixel-accurate direct touch scroll      */
static int g_prev_cursor = -1;  /* last game cursor seen (follow on change)*/

static void set_goal(int row, int decide)
{
    g_goal = row;
    g_goal_a = decide;
}

static void walk_list(const Shop *s, u32 now)
{
    if (g_goal < 0 || s->state != S_LIST) {
        if (s->state != S_LIST) {
            g_goal = -1;
        }
        return;
    }
    if (now < g_next) {
        return;
    }
    if (s->cursor == g_goal) {
        if (g_goal_a) {
            ui_game_key(BW_KEY_A);
        }
        g_goal = -1;
        g_next = now + 6;
    } else {
        ui_game_key(s->cursor > g_goal ? BW_KEY_UP : BW_KEY_DOWN);
        if (g_log == 1) fprintf(stderr, "ui: shop walk %d to %d" "\n", s->cursor, g_goal);
        g_next = now + 4;
    }
}

static void walk_yesno(const Shop *s, u32 now)
{
    const void *menu = rdp(s->t, T_YESNO);
    int cur;

    if (g_yn_goal < 0 || s->state != S_YESNO || menu == NULL) {
        if (s->state != S_YESNO) {
            g_yn_goal = -1;
        }
        return;
    }
    if (now < g_next) {
        return;
    }
    cur = (int)rd8(menu, YN_CUR);
    if (cur == g_yn_goal) {
        ui_game_key(BW_KEY_A);
        g_yn_goal = -1;
        g_next = now + 6;
    } else {
        ui_game_key(cur > g_yn_goal ? BW_KEY_UP : BW_KEY_DOWN);
        g_next = now + 4;
    }
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

#define MODAL_FILL   0x081A33u
#define MODAL_FILL2  0x06142Au
#define ROW_FILL     0x0B2646u
#define ROW_EMPTY    0x07182Cu
#define ROW_HOVER    0x124A7Au
#define EDGE_BLUE    0x0A4F82u
#define ACCENT       UI_SKY
#define ACCENT2      UI_CYAN2
#define SHADOW       0x041428u
#define MONEY_SIGN   "$"         /* the game's font draws its own sign for it */

typedef struct Hint {
    const char *key, *what;
    u32 keymask;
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
            ui_game_key(h[i].keymask);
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

    (void)ui_text_wrapped(c, x, y, w, step, h / step, text, UI_LIGHT, SHADOW, small ? UI_FONT_SMALL : UI_FONT_MEDIUM);
}

/* A button with a word or a symbol; returns non-zero on a click. */
static int small_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label)
{
    int st = eidos_ui_hit(ui_rect(x, y, w, h));

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 3, (st & EIDOS_UI_HOVER) ? ROW_HOVER : ROW_FILL,
             (st & EIDOS_UI_HOVER) ? UI_WHITE : EDGE_BLUE, 255);
    ui_text(c, x + (w - ui_text_w(label, UI_FONT_LARGE)) / 2, y + ui_text_y(h, UI_FONT_LARGE),
            label, UI_WHITE, SHADOW, UI_FONT_LARGE, 1);
    return (st & EIDOS_UI_CLICK) != 0;
}

/* One row of the list: icon, name, price. */
static void list_row(EidosUiCtx *c, int x, int y, int w, int h, const UiImage *icon,
                     const char *name, const char *price, int lit, int hover)
{
    int ty = ui_text_y(h, UI_FONT_LARGE), tx = 6;
    EidosUiRect saved;
    int room = w - 12;

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 4,
             lit ? ACCENT2 : (hover ? ROW_HOVER : ROW_FILL), lit ? UI_WHITE : EDGE_BLUE, 255);
    if (icon != NULL) {
        ui_image(c, x + 4, y + (h - icon->h) / 2, icon, 1);
        tx = 4 + icon->w + 4;
        room = w - tx - 6;
    }
    if (price != NULL && price[0] != '\0') {
        room -= ui_text_w(price, UI_FONT_LARGE) + 8;
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, x + tx, y, ui_max(room, 8), h);
    ui_text(c, x + tx, y + ty, name, UI_WHITE, SHADOW, UI_FONT_LARGE, 1);
    ui_pop(c, 0, 0, &saved);
    if (price != NULL && price[0] != '\0') {
        ui_text(c, x + w - 8 - ui_text_w(price, UI_FONT_LARGE), y + ty, price, UI_WHITE, SHADOW,
                UI_FONT_LARGE, 1);
    }
}

static void price_text(const Shop *s, u32 price, char *out, int max)
{
    if (s->pays == SHOP_PAYS_BP) {
        snprintf(out, (size_t)max, ui_trf("%u BP"), price);
    } else if (s->pays == SHOP_PAYS_ITEM) {
        snprintf(out, (size_t)max, "\xC3\x97%u", price);
    } else {
        snprintf(out, (size_t)max, MONEY_SIGN "%u", price);
    }
}

/* The dialog over the list: the game's message and what it waits for. */
static void draw_dialog(EidosUiCtx *c, const Shop *s, int mx, int my, int mw, int mh)
{
    char msg[256];
    int dw = ui_min(mw - 24, 320), lines, dh, dx, dy, i;
    int row_h = 20;
    int qty = s->state == S_QTY, yn = s->state == S_YESNO;
    int wait = !qty && !yn;

    shop_said(s, msg, (int)sizeof msg);
    lines = ui_wrap(msg, dw - 24, UI_FONT_LARGE, NULL, NULL);
    if (lines < 1) {
        lines = 1;
    }
    dh = 12 + lines * 16 + ((qty || yn) ? row_h + 10 : 0) + 6;
    if (qty) {
        dh += row_h + 6;
    }
    dx = mx + (mw - dw) / 2;
    dy = my + (mh - dh) / 2;
    ui_fill(c, mx + 6, my + 6, mw - 12, mh - 12, UI_INK, 120);
    if (wait && (eidos_ui_hit(ui_rect(0, 0, c->canvas->w, c->canvas->h)) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_A);        /* a click anywhere moves a message on */
    }
    ui_panel(c, dx, dy, dw, dh, UI_CUT_TL | UI_CUT_BR, 8, MODAL_FILL2, ACCENT, 255);
    (void)ui_text_wrapped(c, dx + 12, dy + 10, dw - 24, 16, 6, msg, UI_LIGHT, SHADOW, UI_FONT_LARGE);
    if (yn) {
        const void *menu = rdp(s->t, T_YESNO);
        int cur = menu != NULL ? (int)rd8(menu, YN_CUR) : 0;
        const char *labels[2];
        int bw = 56, by = dy + dh - row_h - 8, hover = -1;

        labels[0] = ui_tr("YES");
        labels[1] = ui_tr("NO");
        for (i = 0; i < 2; i++) {
            int bx = dx + dw - 12 - (2 - i) * bw - (1 - i) * 6;

            if (eidos_ui_hit(ui_rect(bx, by, bw, row_h)) & EIDOS_UI_HOVER) {
                hover = i;
            }
        }
        for (i = 0; i < 2; i++) {
            int bx = dx + dw - 12 - (2 - i) * bw - (1 - i) * 6;
            int st = eidos_ui_hit(ui_rect(bx, by, bw, row_h));
            int lit = hover >= 0 ? hover == i : (cur == i && eidos_ui_keys_lit());

            ui_panel(c, bx, by, bw, row_h, UI_CUT_TL | UI_CUT_BR, 4, lit ? ACCENT2 : ROW_FILL,
                     lit ? UI_WHITE : EDGE_BLUE, 255);
            ui_text(c, bx + (bw - ui_text_w(labels[i], UI_FONT_LARGE)) / 2,
                    by + ui_text_y(row_h, UI_FONT_LARGE), labels[i], UI_WHITE, SHADOW,
                    UI_FONT_LARGE, 1);
            if (st & EIDOS_UI_CLICK) {
                g_yn_goal = i;
            }
        }
    } else if (qty) {
        u32 n = rd16(s->t, T_QTY), price = rd32(s->t, T_PRICE);
        char num[24], total[32], tot_price[24];
        int by = dy + dh - row_h * 2 - 14, bx = dx + 12, nw = 52, wh;

        if (small_button(c, bx, by, 28, row_h, "-10")) {
            ui_game_key(BW_KEY_LEFT);
        }
        if (small_button(c, bx + 32, by, 24, row_h, "-")) {
            ui_game_key(BW_KEY_DOWN);
        }
        snprintf(num, sizeof num, "\xC3\x97%u", n);
        ui_panel(c, bx + 60, by, nw, row_h, UI_CUT_TL | UI_CUT_BR, 3, ROW_EMPTY, EDGE_BLUE, 255);
        ui_text(c, bx + 60 + (nw - ui_text_w(num, UI_FONT_LARGE)) / 2,
                by + ui_text_y(row_h, UI_FONT_LARGE), num, UI_WHITE, SHADOW, UI_FONT_LARGE, 1);
        if (small_button(c, bx + 60 + nw + 4, by, 24, row_h, "+")) {
            ui_game_key(BW_KEY_UP);
        }
        if (small_button(c, bx + 60 + nw + 32, by, 28, row_h, "+10")) {
            ui_game_key(BW_KEY_RIGHT);
        }
        price_text(s, n * price, tot_price, (int)sizeof tot_price);
        snprintf(total, sizeof total, "%s", tot_price);
        ui_text(c, dx + dw - 12 - ui_text_w(total, UI_FONT_LARGE), by + ui_text_y(row_h, UI_FONT_LARGE),
                total, UI_WHITE, SHADOW, UI_FONT_LARGE, 1);
        by += row_h + 6;
        if (small_button(c, dx + dw - 12 - 56 * 2 - 6, by, 56, row_h, ui_tr("OK"))) {
            ui_game_key(BW_KEY_A);
        }
        if (small_button(c, dx + dw - 12 - 56, by, 56, row_h, ui_tr("BACK"))) {
            ui_game_key(BW_KEY_B);
        }
        wh = eidos_ui_wheel(ui_rect(mx, my, mw, mh));
        if (wh != 0) {
            ui_game_key(wh > 0 ? BW_KEY_UP : BW_KEY_DOWN);
        }
    }
}

static void run_shop(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    Shop s;
    const u8 *t = shop_task();
    int cw = c->canvas->w, ch = c->canvas->h;
    int hints_y = ch - ui_bar_h(c), mx, my, mw, mh, pad = 8, hdr = 22;
    int list_x, list_w, det_x, det_w, body_y, body_h, rowh, rows, total, i, sb, rw;
    int hover_item = 0, sel_item = 0, hover_row = -1;
    int browse;
    u32 now = in->frame;
    char buf[48];

    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hide_2d = 1;
    if (t == NULL || rd8(t, T_STATE) != 4u || !shop_read(&s, t)) {
        view->blur = 0;
        view->hide_2d = 0;
        return;
    }
    if ((const void *)t != g_seen) {
        g_seen = t;
        g_quit[0] = '\0';
        g_goal = g_yn_goal = -1;
        g_top = 0;
    }
    if (g_log == 0) {
        g_log = getenv("EIDOS_UI_DEBUG") != NULL ? 1 : 2;
    }
    if (g_log == 1 && (now % 30u) == 0) {
        fprintf(stderr, "ui: shop state %d cursor %d count %d qty %u max %u tm %d bp %d\n", s.state,
                s.cursor, s.count, rd16(t, T_QTY), rd32(t, T_MAXQTY), s.tm, s.pays);
    }
    if (UI_THEME_PAGE(shop)) {
        view->sharp = 1;
        shop_page(c, in, &s, view);
        return;
    }
    browse = s.state == S_LIST || s.state == S_QTY_ENTER || s.state == S_LIST_RESUME;

    mw = ui_clamp(cw * 90 / 100, 330, 520);
    mw = ui_min(mw, cw - 8);
    mh = ui_clamp(ch * 88 / 100, 200, 300);
    mh = ui_min(mh, hints_y - 4);
    mx = (cw - mw) / 2;
    my = (hints_y - mh) / 2;

    /* outside the modal, or a right click: B */
    if (s.state == S_LIST) {
        int st = eidos_ui_hit(ui_rect(0, 0, cw, my)) | eidos_ui_hit(ui_rect(0, my + mh, cw, hints_y - my - mh)) |
                 eidos_ui_hit(ui_rect(0, my, mx, mh)) | eidos_ui_hit(ui_rect(mx + mw, my, cw - mx - mw, mh));

        if (st & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_B);
        }
    }
    if (eidos_ui_right_click() && (s.state == S_LIST || s.state == S_QTY || s.state == S_YESNO)) {
        ui_game_key(BW_KEY_B);
    }

    (void)ui_window(c, "shop", &mx, &my, &mw, &mh, &ui_look_shop);
    {
        int tx;
        char money[40];

        ui_fill(c, mx + 6, my + 6, mw - 12, hdr - 3, UI_BODY2, 255);
        ui_fill(c, mx + 6, my + 6 + hdr - 3, mw - 12, 1, ACCENT, 255);
        for (i = 0; i < 5; i++) {
            ui_fill(c, mx + 10 + i, my + 10 + i, 1, 11 - 2 * i, ACCENT, 255);
        }
        tx = ui_text(c, mx + 20, my + 6 + ui_text_y(hdr - 3, UI_FONT_LARGE), ui_tr("MART"), UI_WHITE,
                     UI_EDGE, UI_FONT_LARGE, 1);
        ui_line(c, tx + 6, my + 6 + 15, tx + 11, my + 6 + 4, UI_EDGE2, 255);
        ui_text(c, tx + 15, my + 6 + ui_text_y(hdr - 3, UI_FONT_LARGE), s.pays == SHOP_PAYS_BP ? ui_tr("BATTLE POINTS") : ui_tr("BUY"),
                UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
        price_text(&s, shop_purse(&s), money, (int)sizeof money);
        ui_text(c, mx + mw - 12 - ui_text_w(money, UI_FONT_LARGE), my + 6 + ui_text_y(hdr - 3, UI_FONT_LARGE),
                money, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    }

    body_y = my + 6 + hdr + 4;
    body_h = my + mh - 6 - body_y;
    det_w = ui_max(mw < 360 ? 110 : 140, (mw - 2 * pad) * 40 / 100);
    det_x = mx + mw - pad - det_w;
    list_x = mx + pad;
    list_w = det_x - 6 - list_x;
    total = s.count + 1;
    rowh = 24;
    rows = ui_max(1, ui_min(total, (body_h + 2) / (rowh + 2)));
    rowh = ui_clamp((body_h - (rows - 1) * 2) / rows, 22, 30);
    {
        int row_pitch = rowh + 2;
        int list_h = rows * row_pitch - 2;
        int max_px = ui_max(0, (total - rows) * row_pitch);
        int dragging = 0, base_row, sub_px, vis_rows;
        EidosUiRect list_clip;

        if (s.cursor != g_prev_cursor) {
            if (s.cursor * row_pitch < g_scroll_px) {
                g_scroll_px = s.cursor * row_pitch;
            } else if ((s.cursor + 1) * row_pitch - 2 > g_scroll_px + list_h) {
                g_scroll_px = (s.cursor + 1) * row_pitch - 2 - list_h;
            }
            g_prev_cursor = s.cursor;
        }
        g_scroll_px = ui_clamp(g_scroll_px, 0, max_px);
        if (s.state == S_LIST && total > rows) {
            dragging = eidos_ui_scroll_px(ui_rect(list_x, body_y, list_w, list_h),
                                          row_pitch, &g_scroll_px, max_px);
        }
        base_row = g_scroll_px / row_pitch;
        sub_px = g_scroll_px % row_pitch;
        g_top = base_row;
        sb = total > rows ? 8 : 0;
        rw = list_w - sb;
        vis_rows = sub_px > 0 ? rows + 1 : rows;

        if (s.cursor >= 0 && s.cursor < s.count) {
            sel_item = (int)rd16(t, T_ITEMS + 8u * (u32)s.cursor);
        }
        ui_push(c, 0, 0, &list_clip);
        ui_clip(c, list_x - 2, body_y, rw + 4, list_h);
        for (i = 0; i < vis_rows; i++) {
            int idx = base_row + i, ry = body_y + i * row_pitch - sub_px;
            int hy0 = ui_max(ry, body_y), hy1 = ui_min(ry + rowh, body_y + list_h);
            int st = hy1 > hy0 ? eidos_ui_hit(ui_rect(list_x, hy0, rw, hy1 - hy0)) : 0;
            int lit = idx == s.cursor && (eidos_ui_keys_lit() || eidos_ui_is_touch());

            if (idx >= total) {
                break;
            }
            if (st & EIDOS_UI_HOVER) {
                hover_row = idx;
            }
            if (idx < s.count) {
                u32 id = rd16(t, T_ITEMS + 8u * (u32)idx);
                u32 price = rd32(t, T_ITEMS + 8u * (u32)idx + 4u);
                char name[64];

                if (st & EIDOS_UI_HOVER) {
                    hover_item = (int)id;
                }
                price_text(&s, price, buf, (int)sizeof buf);
                list_row(c, list_x, ry, rw, rowh, s.moves ? NULL : ui_item_icon((u16)id), shop_name(&s, id, name, (int)sizeof name), buf,
                         lit, (st & EIDOS_UI_HOVER) && browse && !dragging);
            } else {
                list_row(c, list_x, ry, rw, rowh, NULL, shop_quit(&s), NULL,
                         lit, (st & EIDOS_UI_HOVER) && browse && !dragging);
            }
            if (!dragging && (st & EIDOS_UI_CLICK) && s.state == S_LIST) {
                void *list = rdp(t, T_LIST);
                /* On touch, 1st tap focuses an unfocused item; 2nd tap confirms/buys it. */
                int focus_only = eidos_ui_is_touch() && idx < s.count && idx != s.cursor;

                if (list != NULL) {
                    u16 l_cnt = (u16)rd16(list, ML_COUNT);
                    u16 l_rows = (u16)rd16(list, ML_ROWS);
                    u16 sc, rw_i;
                    int max_sc;

                    if (l_rows == 0) {
                        l_rows = 1;
                    }
                    max_sc = ui_max(0, (int)l_cnt - (int)l_rows);
                    sc = (u16)ui_clamp(base_row, 0, max_sc);
                    if (idx < (int)sc || idx >= (int)sc + (int)l_rows) {
                        sc = (u16)ui_clamp(idx, 0, max_sc);
                    }
                    rw_i = (u16)ui_clamp(idx - (int)sc, 0, (int)l_rows - 1);
                    memcpy((u8 *)list + ML_SCROLL, &sc, sizeof sc);
                    memcpy((u8 *)list + ML_ROW, &rw_i, sizeof rw_i);
                    g_prev_cursor = idx;
                    g_goal = -1;
                    if (focus_only) {
                        sel_item = (int)rd16(t, T_ITEMS + 8u * (u32)idx);
                        eidos_ui_sound(0x548);
                    } else {
                        ui_game_key(BW_KEY_A);
                    }
                } else {
                    set_goal(idx, focus_only ? 0 : 1);
                }
                if (g_log == 1) fprintf(stderr, "ui: shop click row %d cursor %d focus %d\n", idx, s.cursor, focus_only);
            }
        }
        ui_pop(c, 0, 0, &list_clip);
        if (sb != 0) {
            int sx = list_x + rw + 3;

            ui_scrollbar(c, sx, body_y, list_h, base_row, rows, total, ACCENT);
        }
    }
    walk_list(&s, now);
    walk_yesno(&s, now);

    /* ---- the details ------------------------------------------------ */
    {
        int shown = hover_item != 0 && browse ? hover_item : sel_item;

        ui_panel(c, det_x, body_y, det_w, body_h, UI_CUT_TR | UI_CUT_BL, 8, MODAL_FILL2, EDGE_BLUE, 255);
        if (shown != 0) {
            char name[64];
            const char *nm = shop_name(&s, (u32)shown, name, (int)sizeof name);
            const UiImage *big = s.moves ? NULL : ui_item_icon((u16)shown);
            int ix = det_x + det_w / 2, iy = body_y + 8, ty0 = iy + 50, hav = 0, k;
            int nm_font = ui_text_w(nm, UI_FONT_LARGE) <= det_w - 12 ? UI_FONT_LARGE : UI_FONT_MEDIUM;
            u32 price = 0;

            for (k = 0; k < s.count; k++) {
                if (rd16(t, T_ITEMS + 8u * (u32)k) == (u32)shown) {
                    price = rd32(t, T_ITEMS + 8u * (u32)k + 4u);
                    break;
                }
            }
            ui_ellipse(c, ix - 28, iy + 40, 56, 14, 0x0A2A4Cu, UI_NONE, 255);
            if (big != NULL) {
                ui_image(c, ix - big->w, iy, big, 2);
            }
            ui_text(c, det_x + (det_w - ui_text_w(nm, nm_font)) / 2, ty0, nm, UI_WHITE, SHADOW,
                    nm_font, 1);
            ty0 += 18;
            if (!s.tm && !s.moves) {
                hav = (int)shop_in_bag(&s, (u32)shown);
                snprintf(buf, sizeof buf, ui_trf("In bag \xC3\x97%d"), hav);
                ui_text(c, det_x + (det_w - ui_text_w(buf, UI_FONT_SMALL)) / 2, ty0, buf, ACCENT,
                        SHADOW, UI_FONT_SMALL, 1);
                ty0 += 14;
            }
            (void)price;
            draw_description(c, det_x + 8, ty0 + 2, det_w - 16, body_y + body_h - 6 - (ty0 + 2),
                             shop_desc(&s, (u32)shown));
        }
    }
    (void)hover_row;

    if (!browse && s.state != S_INIT) {
        draw_dialog(c, &s, mx, my, mw, mh);
    }

    /* ---- the key hints ---------------------------------------------- */
    {
        Hint h[4];
        int n = 0;

        if (s.state == S_QTY) {
            h[n].key = "A"; h[n].what = "Buy"; h[n].keymask = BW_KEY_A; n++;
            h[n].key = "B"; h[n].what = "Back"; h[n].keymask = BW_KEY_B; n++;
            h[n].key = "UP DOWN"; h[n].what = "Amount"; h[n].keymask = BW_KEY_UP; n++;
        } else if (s.state == S_YESNO) {
            h[n].key = "A"; h[n].what = "Choose"; h[n].keymask = BW_KEY_A; n++;
            h[n].key = "B"; h[n].what = "No"; h[n].keymask = BW_KEY_B; n++;
        } else if (!browse) {
            h[n].key = "A"; h[n].what = "Continue"; h[n].keymask = BW_KEY_A; n++;
        } else {
            h[n].key = "A"; h[n].what = "Select"; h[n].keymask = BW_KEY_A; n++;
            h[n].key = "B"; h[n].what = "Leave"; h[n].keymask = BW_KEY_B; n++;
        }
        hints_bar(c, hints_y, cw, h, n);
    }
}

static void reset_shop(void)
{
    g_seen = NULL;
    g_goal = g_yn_goal = -1;
    g_top = 0;
    g_scroll_px = 0;
    g_prev_cursor = -1;
    g_next = 0;
    g_quit[0] = '\0';
}

static const EidosUiRecipe recipe_shop = { "shop", match_shop, run_shop, reset_shop, 0 };

const EidosUiRecipe *const ui_recipes_shop[] = { &recipe_shop };
const u32 ui_recipes_shop_count = 1;
