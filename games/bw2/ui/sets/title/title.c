/*
 * games/bw2/ui/sets/title/title.c -- what the title of this game has of its
 * own.
 *
 * eidos has no release with this game yet, so there is no newer one to look
 * for: the title's update flag never shows.
 */

#include <stddef.h>
#include <stdio.h>

#include "update_check.h"
#include "ui.h"
#include "game_mem.h"
#include "game_text.h"
#include "theme_pages.h"
#include "../../own_text.h"

extern u32 KEY_INFO_GetDifficulty(void *info);
extern u32 KEY_INFO_GetCityKey(void *info);
extern u32 KEY_INFO_GetChamberKey(void *info);

#define SM_KEY_INFO  0x14       /* StartMenuWork.keyInfo */
#define BANK_TITLE   0x173      /* the title menu's own words */
#define TEXT_KEYS    19

/* The settings the card names (STARTMENU_ShowSavedGame's windows). */
int title_keys_read(const void *menu, int kind[3])
{
    void *info = rdp(menu, SM_KEY_INFO);
    int n = 0;
    u32 v;

    if (info == NULL) {
        return 0;
    }
    v = KEY_INFO_GetDifficulty(info);
    if (v == 0u || v == 2u) {
        kind[n++] = v == 0u ? UI_TITLE_KEY_EASY : UI_TITLE_KEY_CHALLENGE;
    }
    if (KEY_INFO_GetCityKey(info) != 0u) {
        kind[n++] = UI_TITLE_KEY_CITY;
    }
    v = KEY_INFO_GetChamberKey(info);
    if (v == 1u || v == 2u) {
        kind[n++] = v == 1u ? UI_TITLE_KEY_CHAMBER_1 : UI_TITLE_KEY_CHAMBER_2;
    }
    return n;
}

const char *title_key_name(int kind)
{
#ifdef EIDOS_BW2_WHITE2
    static const u8 text[] = { 20, 21, 23, 25, 26 };
#else
    static const u8 text[] = { 20, 21, 22, 25, 26 };
#endif
    static char name[6][48];

    if (kind < -1 || kind > UI_TITLE_KEY_CHAMBER_2) {
        return "";
    }
    (void)ui_bank_text(2, OWN_BANK(BANK_TITLE), kind < 0 ? TEXT_KEYS : text[kind], name[kind + 1], (int)sizeof name[0], 0, NULL);
    return name[kind + 1];
}

void bw_update_check_start(void)
{
}

const char *bw_update_available(void)
{
    return NULL;
}
