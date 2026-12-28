/*
 * games/bw2/ui/sets/title/title.c -- what the title of this game has of its
 * own.
 *
 * eidos has no release with this game yet, so there is no newer one to look
 * for: the title's update flag never shows.
 */

#include <math.h>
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
#include "title/way.h"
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

/*
 * The way between the title and its menu, which the menu's page and the scene go together (one screen, a theme with a
 * page for the menu).  games/bw2/ov/patch_ov162_startmenu.c moves it on:
 *
 *   CLOSE   START was pressed: the close-up with the cry.  The title's own words and its bar go.
 *   KEEP    the title ends: its last picture is kept
 *   SWITCH  ... and stands until the menu's scene has been drawn in its place
 *   IN      the camera goes back to the whole view, the page comes
 *   OUT     B: the page goes
 *   BACK    the menu's last picture stands until the title's scene has been drawn
 *   HOME    the title's words and its bar come
 */
enum { WAY_NONE, WAY_CLOSE, WAY_KEEP, WAY_SWITCH, WAY_IN, WAY_OUT, WAY_BACK, WAY_HOME };
#define WAY_PULL_FRAMES 46      /* the camera */
#define WAY_COME_FRAMES 44      /* the page */
#define WAY_GO_FRAMES   30
#define WAY_FOOT_FRAMES 16
#define WAY_DRAWN       3       /* frames of a new scene until the window shows it */
#define WAY_STEP_MOST   2       /* a frame that took long moves it no further than this */

static struct { int at, frames, drawn; float come, pull; } g_way = { WAY_NONE, 0, 0, 1.0f, 1.0f };

int bw2_title_way_wanted(void)
{
    const UiThemePages *t = ui_theme_pages();

    return bw2_title_scene_wanted() && t != NULL && t->title_menu != NULL;
}

int bw2_title_way(void)
{
    return g_way.at;
}

void bw2_title_way_to(int stage)
{
    g_way.at = stage;
    g_way.frames = g_way.drawn = 0;
    if (stage == WAY_KEEP) {
        g_way.come = g_way.pull = 0.0f;
    } else if (stage == WAY_NONE) {
        g_way.come = g_way.pull = 1.0f;
    }
}

/* So many frames later, `drawn` with the new scene drawn; returns the stage. */
int bw2_title_way_frame(int steps, int drawn)
{
    steps = steps < 0 ? 0 : steps > WAY_STEP_MOST ? WAY_STEP_MOST : steps;
    g_way.frames += steps;
    g_way.drawn += drawn;
    switch (g_way.at) {
    case WAY_SWITCH:
        if (g_way.drawn >= WAY_DRAWN) {
            bw2_title_way_to(WAY_IN);
        }
        break;
    case WAY_IN:
        g_way.come = fminf(g_way.come + (float)steps / WAY_COME_FRAMES, 1.0f);
        g_way.pull = fminf(g_way.pull + (float)steps / WAY_PULL_FRAMES, 1.0f);
        if (g_way.come >= 1.0f && g_way.pull >= 1.0f) {
            bw2_title_way_to(WAY_NONE);
        }
        break;
    case WAY_OUT:
        /* (from where the page stands: it can have been on its way in) */
        g_way.come = fmaxf(g_way.come - (float)steps / WAY_GO_FRAMES, 0.0f);
        g_way.pull = fminf(g_way.pull + (float)steps / WAY_PULL_FRAMES, 1.0f);
        if (g_way.come <= 0.0f && g_way.pull >= 1.0f) {
            bw2_title_way_to(WAY_BACK);
        }
        break;
    case WAY_BACK:
        if (g_way.drawn >= WAY_DRAWN) {
            bw2_title_way_to(WAY_HOME);
        }
        break;
    default:
        break;
    }
    return g_way.at;
}

static float way_smooth(float t)
{
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * t * (t * (6.0f * t - 15.0f) + 10.0f);
}

/* How far the camera is from the title's close-up (0) to the whole view (1). */
float bw2_title_way_pull(void)
{
    return g_way.at < WAY_KEEP || g_way.at > WAY_OUT ? 1.0f : way_smooth(g_way.pull);
}

int eidos_title_way(TitleWay *w)
{
    const float foot = (float)g_way.frames / (float)WAY_FOOT_FRAMES;

    w->hold = g_way.at == WAY_SWITCH || g_way.at == WAY_BACK;
    w->keep = g_way.at == WAY_CLOSE || g_way.at == WAY_KEEP || g_way.at == WAY_OUT;
    w->bright = w->hold || g_way.at == WAY_KEEP || g_way.at == WAY_HOME;
    w->foot = g_way.at == WAY_CLOSE ? way_smooth(foot) : g_way.at == WAY_HOME ? 1.0f - way_smooth(foot)
              : g_way.at == WAY_NONE ? 0.0f : 1.0f;
    w->come = g_way.at == WAY_IN || g_way.at == WAY_OUT ? g_way.come
              : g_way.at == WAY_NONE ? 1.0f : 0.0f;
    w->back = g_way.at >= WAY_OUT;
    return g_way.at != WAY_NONE;
}

/* Where the scene stands beside its place on the title, in dots: Kyurem between the card and the rows, and what the
 * theme's rows need more. */
static void scene_place(int *x, int *y)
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

void bw2_title_scene_shift(float *x, float *y)
{
    TitleWay w;
    int dx, dy;
    float k;

    scene_place(&dx, &dy);
    k = eidos_title_way(&w) ? way_smooth(w.come) : 1.0f;
    *x = (float)dx * k;
    *y = (float)dy * k;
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
