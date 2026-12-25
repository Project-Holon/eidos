/*
 * engine/access/menus.c -- the group of the menus (access.h): the screens in
 * their order, and the keys they share.  Each screen's reader is in a
 * menus_*.c file of its own.
 */
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "access.h"
#include "menus_parts.h"
#include "ui_lang.h"

static const AccScreen *const k_screens[] = {
    /* apps over apps first: the summary runs inside the evolution, the Bag
     * and the summary inside the boxes */
    &menu_screen_summary, &menu_screen_bag, &menu_screen_party, &menu_screen_relearn,
    &menu_screen_evolution, &menu_screen_egg, &menu_screen_shop, &menu_screen_shortcut, &menu_screen_x,
    NULL
};

/* The menus' screen on show, or NULL. */
static const AccScreen *screen_now(void)
{
    const char *now = acc_screen_name();
    int i;

    for (i = 0; k_screens[i] != NULL; i++) {
        if (strcmp(k_screens[i]->name, now) == 0) {
            return k_screens[i];
        }
    }
    return NULL;
}

static int menus_key(int scancode, unsigned mods)
{
    const AccScreen *s = screen_now();

    if (s == NULL) {
        return 0;
    }
    if (scancode == SC_M && (mods & ACC_MOD_SHIFT) != 0) {
        char text[32];
        u32 money;

        if (s == &menu_screen_shop) {
            menu_shop_money(ACC_NOW);       /* its own: some take Battle Points */
        } else if (menu_money(&money)) {
            menu_money_text(money, text, (int)sizeof text);
            acc_sayf(ACC_NOW, ui_trf("Money %s"), text);
        }
        return 1;
    }
    if (s == &menu_screen_x) {
        return menu_x_key(scancode, mods);
    }
    return 0;
}

static const char *menus_help(void)
{
    const AccScreen *s = screen_now();

    if (s == NULL) {
        return NULL;
    }
    if (s == &menu_screen_x) {
        return ui_tr("Shift M: your money. Shift T twice: back to the title screen without saving.");
    }
    if (s == &menu_screen_bag) {
        return acc_keys(ui_tr("{LEFT} and {RIGHT}: change pocket. {START}: sort the pocket. {SELECT}: move an item. "
                              "{Y}: register for the {Y} menu. Shift M: your money."));
    }
    if (s == &menu_screen_summary) {
        return acc_keys(ui_tr("{L} and {R}: change page. {UP} and {DOWN}: change Pokemon."));
    }
    return ui_tr("Shift M: your money.");
}

static unsigned menus_at(void)
{
    return screen_now() != NULL ? ACC_AT_MENU : 0u;
}

const AccGroup acc_group_menus = { "menus", k_screens, menu_x_tick, menus_key, menus_help, NULL, menus_at };
