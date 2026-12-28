/*
 * games/bw2/ui/sets/title/title.c -- what the title of this game has of its
 * own.
 *
 * eidos has no release with this game yet, so there is no newer one to look
 * for: the title's update flag never shows.
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "settings.h"
#include "update_check.h"
#include "ui.h"
#include "ui_styles.h"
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

/* The title's scene behind the menu (games/bw2/ov/patch_ov162_startmenu.c): with one screen only. */
static int g_scene_live;

int bw2_title_scene_wanted(void)
{
    return eidos_settings_get(EIDOS_OPT_LAYOUT_ARRANGEMENT) == EIDOS_LAYOUT_ONE;
}

void bw2_title_scene_live(int on)
{
    g_scene_live = on;
}

/* The memory of the scene's heap, 0 bytes: give it back.  (A soft reset leaves the menu without its end: the
 * block it had is taken again.) */
void *bw2_title_scene_block(u32 bytes)
{
    static void *block;

    if (bytes == 0u) {
        free(block);
        block = NULL;
    } else if (block == NULL && (block = malloc(bytes)) == NULL) {
        fprintf(stderr, "eidos_bw2: title scene: no memory (%u KB), the title menu stands on black\n",
                (unsigned)(bytes / 1024u));
    }
    return block;
}

/* EIDOS_TITLE_DEBUG: what the scene takes. */
void bw2_title_scene_room(const char *what, u32 bytes)
{
    if (getenv("EIDOS_TITLE_DEBUG") != NULL) {
        fprintf(stderr, "eidos_bw2: title scene: %s: %u KB free\n", what, (unsigned)(bytes / 1024u));
    }
}

int eidos_title_scene_live(void)
{
    return g_scene_live;
}

/* Where the scene stands beside its place on the title, in dots: Kyurem between the card and the rows, and what the
 * theme's rows need more. */
void bw2_title_scene_shift(int *x, int *y)
{
    const UiThemePages *t = ui_theme_pages();
    int dx, dy;

#ifdef EIDOS_BW2_WHITE2
    *x = 4;
    *y = -6;
#else
    *x = -10;
    *y = -22;
#endif
    if (t != NULL && t->title_menu != NULL && ui_page_title_scene_at(&dx, &dy)) {
        *x += dx;
        *y += dy;
    } else if (t != NULL && t->title_menu != NULL) {
        *x += t->title_dx;
        *y += t->title_dy;
    }
}

/* This game's own styles on the chooser (engine/ui/title/style.c), first there. */
static const UiStyleSign k_own[] = {
    { EIDOS_UI_STYLE_ACHROMA, "Black and white", { 0xF4F4F0u, 0xC8C8C2u, 0x5A5A5Eu }, {
        "....DDLLL....",
        "..DDDDLLLLL..",
        ".DDDDDLLLLLL.",
        ".DDDDDLLLLLL.",
        "DDDDDDLLLLLLL",
        "DDDDDDLLLLLLL",
        "DDDDDDLLLLLLL",
        "DDDDDDLLLLLLL",
        "DDDDDDLLLLLLL",
        ".DDDDDLLLLLL.",
        ".DDDDDLLLLLL.",
        "..DDDDLLLLL..",
        "....DDLLL...." } },
    { EIDOS_UI_STYLE_HOROS, "Everything meets in a point", { 0xF4F6F9u, 0xE0642Au, 0x2A2D34u }, {
        "..BBBBDDDDD..",
        ".BBBBDDDDDDD.",
        "BBBBBDDDDDDDD",
        "BBBBDDDDDDDDD",
        "BBBBDDDDDDDDD",
        "BBBLLLLLLLLLL",
        "BBBLLLLLLLLLL",
        "BBBLLLLLLLLLL",
        "BBBBDDDDDDDDD",
        "BBBBDDDDDDDDD",
        "BBBBBDDDDDDDD",
        ".BBBBDDDDDDD.",
        "..BBBBDDDDD.." } },
    { EIDOS_UI_STYLE_HELIX, "Everything stands in lanes", { 0xF4F6F9u, 0x2A9C78u, 0x2A2D34u }, {
        "..BBBBDDDLL..",
        ".BBBBBDDDLLL.",
        "BBBBBBDDDLLLL",
        "BBBBBDDDLLLLD",
        "BBBBBDDDLLLLD",
        "BBBBDDDLLLLDD",
        "BBBBDDDLLLLDD",
        "BBBBDDDLLLLDD",
        "BBBDDDLLLLDDD",
        "BBBDDDLLLLDDD",
        "BBDDDLLLLDDDD",
        ".BDDDLLLLDDD.",
        "..DDDLLLLDD.." } },
};

const UiStyleSign *eidos_ui_game_style_signs(int *n)
{
    *n = (int)(sizeof k_own / sizeof k_own[0]);
    return k_own;
}
