/*
 * engine/access/menus_x.c -- the X menu, and the list of registered items
 * (the game's Y button).
 *
 * Both run in the field: the X menu is the field sub-screen's mode 1
 * (FieldMenu, ov021/field_menu.c), the list belongs to the shortcut's event
 * (ShortcutMenu, ov021/shortcut_menu.c).
 */
#include <stdio.h>
#include <string.h>

#include "field/field.h"
#include "menus_parts.h"
#include "offsets.h"

extern const u16 *MYSTATUS_GetName(const void *mystatus) WEAK;
extern void *GAME_DATA_GetMyParty(const void *gd) WEAK;
extern u32   POKEPARTY_GetCount(const void *party) WEAK;
extern void *POKEPARTY_GetMember(void *party, u32 pos) WEAK;
extern void  BMP_MENULIST_GetPos(void *menu, u16 *outScroll, u16 *outRow) WEAK;

/* ---- the X menu ---- */

/* FieldMenu */
#define FM_STATE   0x0Cu        /* 3: waits for a choice                     */
#define FM_STATUS  0x18u        /* MyStatus*                                 */
#define FM_COL     0x1Eu
#define FM_ROW     0x1Fu
#define FM_ITEMS   0x34u        /* 0x1C each: inUse 0, buttonId 8            */

#define BTN_CARD   4            /* its label is the player's name            */

static MenuFocus g_x;
static u32 g_x_ready;           /* frames it has waited for a choice         */
static int g_x_from_app;        /* it came up as an app closed               */
static int g_app_seen;          /* frames since an app ran over the field    */

void menu_x_tick(void)
{
    if (ui_game_system() == NULL || ui_game_field() == NULL) {
        g_app_seen = 0;
    } else if (g_app_seen < 1000) {
        g_app_seen++;
    }
}

static int x_match(void)
{
    FieldNow f;

    return field_now(&f) && f.mode == 1 && f.panel != NULL;
}

/* A button's words: the game's text (bank 34), the player's name on the
 * Trainer Card's. */
static void x_label(const u8 *menu, int id, char *out, int cap)
{
    static const u8 k_msg[7] = { 7, 2, 1, 3, 4, 5, 6 };

    out[0] = '\0';
    if (id == BTN_CARD) {
        const void *status = rdp(menu, FM_STATUS);

        if (status != NULL && MYSTATUS_GetName != NULL) {
            (void)ui_utf8(MYSTATUS_GetName(status), 16, out, cap, 0);
        }
    } else {
        (void)ui_bank_text(2, 34, k_msg[id], out, cap, 0, NULL);
    }
}

static void x_poll(int entering)
{
    FieldNow f;
    const u8 *menu;
    int i, n = 0, at = -1, id = 0, cursor;
    u32 sig;
    char label[48];
    AccLine l;

    if (entering) {
        g_x.fresh = 1;
        g_x_ready = 0;
        g_x_from_app = g_app_seen < 200;
    }
    if (!field_now(&f) || (menu = f.panel) == NULL) {
        return;
    }
    if (rd32(menu, FM_STATE) != 3 || f.sstate != 0) {
        g_x_ready = 0;
        return;
    }
    g_x_ready++;
    /* an app can open the next one at once (the party list, then the
     * summary): the menu then only passes by */
    if (g_x_from_app && g_x_ready < 20u) {
        return;
    }
    g_x_from_app = 0;
    cursor = (int)rd8(menu, FM_COL) + 2 * (int)rd8(menu, FM_ROW);
    for (i = 0; i < 6; i++) {
        const u8 *it = menu + FM_ITEMS + 0x1Cu * (u32)i;
        const u32 b = rd32(it, 8);

        if (rd32(it, 0) != 0 && b >= 1 && b <= 6) {
            if (i == cursor) {
                at = n;
                id = (int)b;
            }
            n++;
        }
    }
    if (at < 0) {
        return;
    }
    sig = menu_sig((u32)id, (u32)at, (u32)n, 0, 0);
    if (!g_x.fresh && sig == g_x.sig) {
        return;
    }
    acc_line_start(&l);
    if (g_x.fresh) {
        acc_part(&l, "%s", ui_tr("Menu"));
    }
    x_label(menu, id, label, (int)sizeof label);
    acc_part(&l, "%s", label);
    if (id == BTN_CARD) {
        acc_part(&l, "%s", ui_tr("Trainer Card"));
    }
    acc_position(&l, at + 1, n);
    acc_line_say(&l, ACC_NOW);
    g_x.fresh = 0;
    g_x.sig = sig;
}

/* What stands beside the buttons: the party; and the money, which the game
 * shows on the Trainer Card. */
static void x_lines(void)
{
    const void *gd = acc_game_data();
    void *party = gd != NULL && GAME_DATA_GetMyParty != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    const int n = party != NULL && POKEPARTY_GetCount != NULL && POKEPARTY_GetMember != NULL ? (int)POKEPARTY_GetCount(party) : 0;
    char text[32];
    u32 money;
    int i;

    for (i = 0; i < n && i < 6; i++) {
        void *mon = POKEPARTY_GetMember(party, (u32)i);
        AccLine l;

        acc_line_start(&l);
        if (mon != NULL) {
            menu_mon(&l, mon, -1);
        }
        acc_lines_add("%s", l.s);
    }
    if (menu_money(&money)) {
        menu_money_text(money, text, (int)sizeof text);
        acc_lines_add(ui_trf("Money %s"), text);
    }
}

const AccScreen menu_screen_x = { "menu", x_match, x_poll, NULL, x_lines };

int menu_x_key(int scancode, unsigned mods)
{
    static u32 asked;
    const u32 now = bw_input_frame_number();

    /* the menu's "Title screen" button, which only the mouse reaches; as
     * there, the first press asks and the second does it */
    if (scancode == SC_T_KEY && (mods & ACC_MOD_SHIFT) != 0) {
        if (asked != 0 && now - asked < 600u) {
            asked = 0;
            if (bw_mod_restart != NULL) {
                acc_say(ACC_NOW, ui_tr("Title screen"));
                (void)eidos_ui_game_call(title_restart, NULL);
            }
        } else {
            asked = now != 0 ? now : 1u;
            acc_say(ACC_NOW, ui_tr("Back to the title screen? Unsaved progress is lost. Do that again for yes."));
        }
        return 1;
    }
    return 0;
}

/* ---- the registered items ---- */

/* ShortcutMenu */
#define SM_LIST    0x04u        /* BmpMenuList*                              */
#define SM_MOVING  0x24u        /* 1 while an entry is being moved           */
#define SM_WRAPPED 0x40u        /* 1: it goes after the last entry           */
#define SM_STATE   0x70u        /* u16, 3: waits for a choice                */
/* BmpMenuList: items 0x00 (Strbuf*, value), count 0x10 (u16) */

static MenuFocus g_s;

static const u8 *shortcut_now(void)
{
    FieldNow f;

    return field_now(&f) ? field_shortcut_now(&f) : NULL;
}

static int s_match(void)
{
    return shortcut_now() != NULL;
}

static void s_poll(int entering)
{
    const u8 *sm = shortcut_now(), *list, *items, *sb;
    u16 scroll = 0, row = 0;
    int at, n, moving, last;
    u32 sig;
    char name[64], *gt;
    AccLine l;

    if (entering) {
        g_s.fresh = 1;
    }
    if (sm == NULL || rd16(sm, SM_STATE) != 3 || BMP_MENULIST_GetPos == NULL
        || (list = (const u8 *)rdp(sm, SM_LIST)) == NULL) {
        return;
    }
    BMP_MENULIST_GetPos((void *)(uintptr_t)list, &scroll, &row);
    at = (int)scroll + (int)row;
    n = (int)rd16(list, LIST_COUNT);
    moving = rd32(sm, SM_MOVING) == 1;
    items = (const u8 *)rdp(list, LIST_ITEMS);
    if (at >= n || items == NULL || !bw_ds_game_ptr(items)) {
        return;
    }
    sb = (const u8 *)rdp(items, 8u * (u32)at);
    if (sb == NULL || !bw_ds_game_ptr(sb)) {
        return;
    }
    last = moving && rd32(sm, SM_WRAPPED) == 1;
    sig = menu_sig((u32)at, (u32)n, (u32)moving, rd32(items, 8u * (u32)at + 4u), (u32)last);
    if (!g_s.fresh && sig == g_s.sig) {
        return;
    }
    (void)ui_strbuf_utf8(sb, name, (int)sizeof name, 0);
    /* "Bag>TMs & HMs": the sign between the screen and its page is drawn */
    if ((gt = strchr(name, '>')) != NULL) {
        *gt = ' ';
    }
    acc_line_start(&l);
    if (g_s.fresh) {
        acc_part(&l, "%s", ui_tr("Registered items"));
        g_s.state = moving;
    }
    if (moving != g_s.state) {
        acc_part(&l, moving ? ui_trf("Moving %s") : "%s", name);
    } else if (last) {
        acc_part(&l, "%s", ui_tr("at the end"));
    } else {
        acc_part(&l, moving ? ui_trf("before %s") : "%s", name);
    }
    if (!last) {
        acc_position(&l, at + 1, n);
    }
    acc_line_say(&l, ACC_NOW);
    g_s.fresh = 0;
    g_s.state = moving;
    g_s.sig = sig;
}

const AccScreen menu_screen_shortcut = { "registered items", s_match, s_poll, NULL };
