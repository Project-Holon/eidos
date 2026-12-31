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
#include "ui.h"
#include "ui_styles.h"
#include "game_mem.h"
#include "game_text.h"
#include "theme_pages.h"
#include "core/core.h"
#include "title/way.h"
#include "title/style_cards.h"
#include "title/light_page.h"
#include "../../own_text.h"
#include "signs.h"
#include "addrs.h"

extern int g_title_style_open;          /* engine/ui/title/style.c: the chooser is up */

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
    const u8 text[] = { 20, 21, BW2_WHITE2 ? 23 : 22, 25, 26 };
    static char name[6][48];

    if (kind < -1 || kind > UI_TITLE_KEY_CHAMBER_2) {
        return "";
    }
    (void)ui_bank_text(2, OWN_BANK(BANK_TITLE), kind < 0 ? TEXT_KEYS : text[kind], name[kind + 1], (int)sizeof name[0], 0, NULL);
    return name[kind + 1];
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

/* (White 2's Kyurem stands in another place than Black 2's) */
#define SCENE_X (BW2_WHITE2 ? 4 : -10)
#define SCENE_Y (BW2_WHITE2 ? -6 : -22)
#define CHOOSER_X (BW2_WHITE2 ? 130 : 32)
#define CHOOSER_X_UPRIGHT (BW2_WHITE2 ? 2 : -6)
#define CHOOSER_Y (-30)

/* Where the scene stands beside its place on the title, in dots: Kyurem between the card and the rows, and what the
 * theme's rows need more. */
static void menu_place(int *x, int *y)
{
    const UiThemePages *t = ui_theme_pages();
    int dx, dy;

    *x = SCENE_X;
    *y = SCENE_Y;
    if (t != NULL && t->title_menu != NULL && ui_page_title_scene_at(&dx, &dy)) {
        *x += dx;
        *y += dy;
    } else if (t != NULL && t->title_menu != NULL) {
        *x += t->title_dx;
        *y += t->title_dy;
    }
}

/* The style chooser has it over its cards, at the same place in every style: in the middle of where the three menus have
 * it, so that each card's small one finds its own part in the window's picture.  An upright window has only its middle. */
static void scene_place(int *x, int *y)
{
    if (g_title_style_open) {
        *x = style_cards_upright(g_ui_canvas.w, g_ui_canvas.h) ? CHOOSER_X_UPRIGHT : CHOOSER_X;
        *y = CHOOSER_Y;
    } else {
        menu_place(x, y);
    }
}

/* title/style_cards.h */
void eidos_title_scene_menu(float *x, float *y)
{
    int dx, dy;

    menu_place(&dx, &dy);
    *x = (float)dx;
    *y = (float)dy;
}

/* themes/logo.h */
int bw2_title_head_left(void)
{
    return BW2_WHITE2 ? 114 : 0;
}

static float at_x, at_y;        /* where it is; it glides to a new place while the page stands */

void eidos_title_scene_now(float *x, float *y)
{
    *x = at_x;
    *y = at_y;
}

void bw2_title_scene_shift(float *x, float *y)
{
    TitleWay w;
    int dx, dy;

    scene_place(&dx, &dy);
    if (eidos_title_way(&w)) {
        const float k = way_smooth(w.come);

        at_x = (float)dx * k;
        at_y = (float)dy * k;
    } else {
        at_x += ((float)dx - at_x) * 0.14f;
        at_y += ((float)dy - at_y) * 0.14f;
    }
    *x = at_x;
    *y = at_y;
}

/* This game's own styles on the chooser (engine/ui/title/style.c), first there.  Each game's Horos and Helix have
 * the shade of its name: Black 2, White 2. */
#define OWN_STYLES(shade) { \
    { .style = EIDOS_UI_STYLE_ACHROMA, .line = "Black and white", .draw = bw2_sign_achroma }, \
    { .style = EIDOS_UI_STYLE_HOROS, .line = shade ", pointed", .draw = bw2_sign_horos }, \
    { .style = EIDOS_UI_STYLE_HELIX, .line = shade ", slanted", .draw = bw2_sign_helix }, \
}
static const UiStyleSign k_own[2][3] = { OWN_STYLES("Dark"), OWN_STYLES("Light") };

/* What the pages on its cards show (engine/ui/title/style_cards.h): the start of the story, on Route 19. */
static const UiStyleSample k_sample = {
    .party = {
        { 498, 10, 0, 100, { 33, 39, 316, 52 } },       /* Tepig: Tackle, Tail Whip, Odor Sleuth, Ember */
        { 447, 7, 0, 82, { 0 } },                       /* Riolu */
        { 179, 7, 1, 100, { 0 } },                      /* Mareep */
        { 54, 6, 0, 55, { 0 } },                        /* Psyduck */
        { 506, 6, 1, 100, { 0 } },                      /* Lillipup */
        { 509, 5, 0, 91, { 0 } },                       /* Purrloin */
    },
    .foe = { 504, 4, 0, 100, { 0 } },                   /* Patrat */
    .pocket = 1,
    .item = { { 17, 5 }, { 26, 2 }, { 18, 3 }, { 22, 2 }, { 21, 1 }, { 28, 1 } },
    .zone = 437, .px = 936.0f, .pz = 11160.0f, .facing = 90,
    .season = 0, .hour = 12, .minute = 30,
    .player = "Nate",
    .head_x = 0.70f, .head_y = 0.24f,                   /* Kyurem's; White 2's: eidos_ui_game_style_sample */
    .place = world_card_draw,
};

const UiStyleSample *eidos_ui_game_style_sample(void)
{
    static UiStyleSample white2;

    if (!BW2_WHITE2) {
        return &k_sample;
    }
    white2 = k_sample;
    white2.head_x = 0.56f;
    white2.head_y = 0.10f;
    return &white2;
}

/* The page after it, the shadow style (engine/ui/title/light_page.h): the beach of Undella Town. */
static const UiLightSample k_light = {
    .zone = 412, .px = 11848.0f, .pz = 4968.0f, .other_x = 11896.0f, .other_z = 4968.0f,
    .fight = {
        { .zone = 120, .x = 6344.0f, .z = 2248.0f, .facing = 0, .sun = 17.0f, .own = 635, .foe = 612 },     /* Opelucid City: Hydreigon, Haxorus */
        { .zone = 465, .x = 12760.0f, .z = 2200.0f, .facing = 0, .sun = 9.0f, .own = 503, .foe = 537 },     /* Humilau City: Samurott, Seismitoad */
        { .zone = 448, .x = 3096.0f, .z = 10408.0f, .facing = 0, .sun = 15.0f, .own = 545, .foe = 569 },    /* Virbank City: Scolipede, Garbodor */
        { .zone = 62, .x = 6936.0f, .z = 7480.0f, .facing = 180, .sun = 10.0f, .own = 523, .foe = 530 },    /* Nimbasa City: Zebstrika, Excadrill */
    },
    .lamp = {
        { .zone = 437, .x = 1000.0f, .z = 11096.0f, .facing = 0, .foe = 607 },                              /* Route 19: Litwick */
        { .zone = 446, .x = 2504.0f, .z = 10424.0f, .facing = 90, .foe = 500 },                             /* Route 20: Emboar */
        { .zone = 319, .x = 12456.0f, .z = 10104.0f, .facing = 90, .foe = 555 },                            /* Route 2: Darmanitan */
        { .zone = 374, .x = 11720.0f, .z = 5496.0f, .facing = 270, .foe = 609 },                            /* Route 14: Chandelure */
    },
    .facing = 0, .other_dir = 2,
    .season = 0, .girl = 0,
    .from = 7.0f, .to = 18.0f, .tall = 0.40f,
    .run = world_light_run, .drop = world_light_free,
};

const UiLightSample *eidos_ui_game_light_sample(void)
{
    return &k_light;
}

const UiStyleSign *eidos_ui_game_style_signs(int *n)
{
    *n = (int)(sizeof k_own[0] / sizeof k_own[0][0]);
    return k_own[BW2_WHITE2];
}
