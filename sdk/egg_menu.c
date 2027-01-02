/*
 * sdk/egg_menu.c -- the pages of the party list's menu that name the Pokemon
 * a Bad Egg of the binding move fault was (egg_menu.h).
 *
 * RESTORE opens the list of the species that fit the egg, the most evolved
 * first.  The game's menu has eight entries: up to seven species and QUIT,
 * or six, MORE and QUIT when more fit (MORE goes on to the next six and
 * round to the first).  A species opens CONFIRM and QUIT, since a wrong one
 * cannot be taken back once the game is saved.  QUIT goes back a step.
 */

#include <stddef.h>

#include "egg_menu.h"
#include "egg_repair.h"

#define CMD_QUIT   6
#define PAGE_SIZE  6
#define FITS_MAX   649

static u16 g_fit[FITS_MAX];
static int g_fits, g_first, g_page;
static u16 g_pick;

/* engine/ui/ui_lang.c: a label in the game's language (UTF-8) */
extern const char *ui_tr(const char *en) __attribute__((weak));

int bw_egg_menu_offered(const void *mon)
{
    return mon != NULL && bw_egg_repair_fits(mon, NULL, 0) > 0;
}

static int on_page(void)
{
    int left = g_fits - g_first;

    return g_fits <= PAGE_SIZE + 1 ? g_fits : left < PAGE_SIZE ? left : PAGE_SIZE;
}

int bw_egg_menu_page(u16 *ids, u16 *species, int cap)
{
    int n = 0, i;

    if (g_page == BW_EGG_PAGE_NONE || cap < PAGE_SIZE + 2) {
        return 0;
    }
    if (g_page == BW_EGG_PAGE_CONFIRM) {
        ids[n++] = BW_EGG_CMD_CONFIRM;
    } else {
        for (i = 0; i < on_page(); i++) {
            species[n] = g_fit[g_first + i];
            ids[n++] = (u16)(BW_EGG_CMD_MON0 + i);
        }
        if (g_fits > PAGE_SIZE + 1) {
            ids[n++] = BW_EGG_CMD_MORE;
        }
    }
    ids[n++] = CMD_QUIT;
    return n;
}

int bw_egg_menu_label(int id, u16 *units, int cap)
{
    const char *en = id == BW_EGG_CMD_RESTORE ? "RESTORE" : id == BW_EGG_CMD_MORE ? "MORE"
                     : id == BW_EGG_CMD_CONFIRM ? "CONFIRM" : NULL;
    const unsigned char *s;
    int n = 0;

    if (en == NULL) {
        return 0;
    }
    s = (const unsigned char *)(ui_tr != NULL ? ui_tr(en) : en);
    while (*s != 0 && n + 1 < cap) {
        u32 c = *s++;

        if (c >= 0xE0u && s[0] != 0 && s[1] != 0) {
            c = ((c & 0x0Fu) << 12) | ((u32)(s[0] & 0x3Fu) << 6) | (s[1] & 0x3Fu);
            s += 2;
        } else if (c >= 0xC0u && s[0] != 0) {
            c = ((c & 0x1Fu) << 6) | (s[0] & 0x3Fu);
            s += 1;
        }
        units[n++] = (u16)c;
    }
    units[n] = 0xFFFFu;
    return n;
}

int bw_egg_menu_choose(int id, const void *mon, u16 *species)
{
    int page = g_page;

    *species = 0;
    if (page == BW_EGG_PAGE_NONE && id == BW_EGG_CMD_RESTORE) {
        g_fits = bw_egg_repair_fits(mon, g_fit, FITS_MAX);
        g_first = 0;
        g_page = g_fits > 0 ? BW_EGG_PAGE_LIST : BW_EGG_PAGE_NONE;
    } else if (page == BW_EGG_PAGE_LIST && id == BW_EGG_CMD_MORE) {
        g_first = g_first + PAGE_SIZE < g_fits ? g_first + PAGE_SIZE : 0;
    } else if (page == BW_EGG_PAGE_LIST && id >= BW_EGG_CMD_MON0 && id < BW_EGG_CMD_MON0 + on_page()) {
        g_pick = g_fit[g_first + id - BW_EGG_CMD_MON0];
        g_page = BW_EGG_PAGE_CONFIRM;
    } else if (page == BW_EGG_PAGE_CONFIRM && id == BW_EGG_CMD_CONFIRM) {
        *species = g_pick;
        g_page = BW_EGG_PAGE_NONE;
        return -1;
    } else if (page == BW_EGG_PAGE_CONFIRM && id == CMD_QUIT) {
        g_page = BW_EGG_PAGE_LIST;
    } else {
        g_page = BW_EGG_PAGE_NONE;
    }
    return g_page;
}

int bw_egg_menu_now(u16 *species)
{
    if (species != NULL) {
        *species = g_page == BW_EGG_PAGE_CONFIRM ? g_pick : 0;
    }
    return g_page;
}

void bw_egg_menu_close(void)
{
    g_page = BW_EGG_PAGE_NONE;
}
