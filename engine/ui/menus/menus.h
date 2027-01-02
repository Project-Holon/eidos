/*
 * engine/ui/menus/menus.h -- what the screens of engine/ui/menus/ share.
 *
 * One file draws one of the game's menus as a one-screen interface: its
 * match function says when the game runs it, its run function draws it from
 * the game's memory and gives the game the keys and taps of what the player
 * chose (EidosUiRecipe, ../ui.h).  common.c holds the shared parts and the
 * list of the recipes.
 */

#ifndef EIDOS_ENGINE_UI_MENUS_H
#define EIDOS_ENGINE_UI_MENUS_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../game_mem.h"
#include "../game_text.h"
#include "../game_state.h"
#include "../ui.h"
#include "../kit.h"
#include "../ui_lang.h"
#include "dsmem.h"
#include "../assets.h"
#include "input.h"
#include "../textbox.h"
#include "../theme.h"
#include "../choice_list.h"
#include "overlay.h"
#include "plat_thread.h"
#include "port.h"
#include "settings.h"
#include "g2d.h"

#if defined(__GNUC__) || defined(__clang__)
#define MN_WEAK __attribute__((weak))
#else
#define MN_WEAK
#endif

/* The recipes read the game's structs at the DS layout: 32-bit pointers. */
#if UINTPTR_MAX == 0xFFFFFFFFu
#define MN_GAME 1
#else
#define MN_GAME 0
#endif

#define CUT_DEF (UI_CUT_TL | UI_CUT_BR)

extern void g2d_hw_hide_main_bgs(u32 mask) MN_WEAK;
extern u32 g_ui_hidden_bgs;     /* core/frame.c: the layers it left out */
extern void  *GAMESYSTEM_GetGameData(const void *gs) MN_WEAK;

#define PARAM_SPECIES 0x05u

#define PARAM_IS_EGG  0x4Cu

#define PARAM_FORM    0x6Fu

#define PARAM_GENDER  0x6Eu

#define PARAM_LEVEL   0x9Eu

/* Reads at a DS byte offset of a game struct. */

static inline int debug_on(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_UI_DEBUG") != NULL;
    }
    return on;
}

/* The work of the proc on top when it is overlay `id` and past its init. */
static inline void *app_work(int id)
{
    return MN_GAME ? ui_game_app(id) : NULL;
}

static inline void *game_data(void)
{
    void *gs = ui_game_system();

    return (gs != NULL && GAMESYSTEM_GetGameData != NULL) ? GAMESYSTEM_GetGameData(gs) : NULL;
}

/* ------------------------------------------------------------------ */
/* Drawing helpers                                                     */
/* ------------------------------------------------------------------ */

typedef struct Metric { int top, h, ok; } Metric;

/* The modal's rectangle: a fraction of the canvas above the footer,
 * clamped, centred. */
typedef struct Modal { int x, y, w, h; } Modal;

/* One touch on the game's bottom screen, held three frames. */
static inline void tap(int x, int y)
{
    eidos_ui_tap(x, y, 3);
}

/* ------------------------------------------------------------------ */
/* The game's text                                                     */
/* ------------------------------------------------------------------ */

/* Replace the line breaks of a text by spaces (the kit wraps by itself). */
static inline void flatten(const char *s, char *out, int max)
{
    int n = 0;

    for (; *s != '\0' && n < max - 1; s++) {
        out[n++] = *s == '\n' ? ' ' : *s;
    }
    out[n] = '\0';
}

/* Wrapped text from (x, y), line step `step`, at most maxn lines; returns
 * the number of lines. */
static inline int wrapped(EidosUiCtx *c, int x, int y, int width, int step, int font,
                   const char *text, u32 color, s32 shadow, int maxn)
{
    char flat[512];

    flatten(text, flat, (int)sizeof flat);
    return ui_text_wrapped(c, x, y, width, step, maxn, flat, color, shadow, font);
}

extern u32 avatar_version(void) __attribute__((weak));

extern u32 avatar_card_generation(void) __attribute__((weak));

#define PIC_LOOK() ((avatar_version != NULL ? avatar_version() : 0u) \
                    + 0x10000u * (avatar_card_generation != NULL ? avatar_card_generation() : 0u))

#define PIC_STALE(sex) (g_menu_pic_ok < 0 || g_menu_pic_sex != (sex) || g_menu_pic_gen != eidos_ui_data_generation() \
                        || g_menu_pic_look != PIC_LOOK())

#define PIC_W 80

#define PIC_H 80

/* A word of ONLINE's bank (a/0/0/2 member 39). */
static inline const char *wl_game_word(u32 idx, const char *fallback)
{
    const char *t = ui_game_text(2, 39, idx);

    return t[0] != '\0' ? t : ui_tr(fallback);
}

/* ------------------------------------------------------------------ */
/* The inner screens' parts (the Entree, the Survey Radar)             */
/* ------------------------------------------------------------------ */

/*
 * The inner screens of the Entree and the Survey Radar (mock-ups
 * "pass_power", "entree_status", "survey_list", "survey_report"): a dark
 * window over the blurred world, the game's own words copied out of its
 * windows (ui_letters: its font, its language, what it printed), battle
 * tiles for what can be chosen.  The keys stay the game's; a click taps
 * the game's own button or moves its cursor with its keys, so the game
 * does what it does for the stylus or the pad.
 */
#define IN_TITLE   0x62BEFFu    /* the window's title                     */

#define IN_MBODY   0x060E1Au

#define IN_MEDGE   0x103C5Au

#define IN_HL      0x008BACu

#define IN_SHADOW  0x313131u

#define IN_HEAD    28           /* the title and its rule                  */

/* The work of the proc on top of a ProcSys (current 0x08; Proc work
 * 0x14), NULL before it has one. */
static inline void *proc_work_of(void *procsys)
{
    void *cur = procsys != NULL ? rdp(procsys, 0x08) : NULL;

    return cur != NULL ? rdp(cur, 0x14) : NULL;
}

/* The Bmp of a BmpWin, NULL when the window is not live. */
static inline const void *win_bmp_of(const void *win)
{
    return win != NULL ? ui_bmpwin_bmp(win) : NULL;
}

/* A panel for words that are only read. */
static inline void in_panel(EidosUiCtx *c, int x, int y, int w, int h)
{
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
}

/* The centre of rectangle i of a game touch table ({top, bottom, left,
 * right} bytes); 0 when it is not a rectangle. */
static inline int touch_rect_mid(const u8 *table, int i, int *x, int *y)
{
    const u8 *r = table + 4 * i;

    if (r[0] == 0xFF || r[0] == 0xFE || r[1] <= r[0] || r[3] <= r[2]) {
        return 0;
    }
    *x = (r[2] + r[3]) / 2;
    *y = (r[0] + r[1]) / 2;
    return 1;
}

static inline void tap_rect(const u8 *table, int i)
{
    int x, y;

    if (touch_rect_mid(table, i, &x, &y)) {
        eidos_ui_tap(x, y, 3);
    }
}

static inline void in_view(EidosUiView *view)
{
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
}

/* ------------------------------------------------------------------ */
/* In-game trades                                                      */
/* ------------------------------------------------------------------ */

/*
 * An in-game trade's demo (overlay 119, ov119/pokemontrade_*.c, opened by
 * ov021 fld_trade.c; mock-up "npc_trade"): the game's own scene is the
 * world the window shows, a card at the top shows the two Pokemon (the one
 * that leaves and the one that arrives: icon, name, level) with the
 * arrow between them, and the game's words are the white box at the
 * bottom (its window left out of the screen).  A click is A.
 *
 * The trade's event (FLD_TRADE_EventMain, a parent of the proc's event):
 * sentMon 0x48, receivedMon 0x4C.  TradeWork (ov119/pokemontrade_types.h):
 * messageWin 0x71C.
 */
#define TRADE_OVERLAY 119

/* common.c */
const Metric *menu_font_metric(int font);
int menu_text_cy(int h, int font);
int menu_box_text(EidosUiCtx *c, int x, int y, int w, int h, const char *s,
                    u32 color, s32 shadow, int font, int align, int pad);
Modal menu_modal_rect(const EidosUiCtx *c, int fw_pct, int wmin, int wmax,
                        int fh_pct, int hmin, int hmax, int hneed);
void menu_pill(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                 int state, u32 accent, u32 accent2, int font);
int menu_hint_bar(EidosUiCtx *c, const EidosUiFrame *in, const char *const *pairs, int n);
extern u32 g_menu_frame;
void menu_pend_clear(void);
void menu_pend_press(u32 keys, u32 delay);
void menu_pend_pump(void);
void menu_press_key(u32 keys);
int menu_outside_click(const EidosUiCtx *c, Modal m);
int menu_sheet_tile_hit(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit);

/* options.c */
extern const EidosUiRecipe menu_recipe_options;

/* save.c */
void menu_info_line(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value);
extern const EidosUiRecipe menu_recipe_save;

/* card.c */
extern int g_menu_pic_ok;
extern int g_menu_pic_sex;
extern u32 g_menu_pic_gen;
extern u32 g_menu_pic_look;
extern UiImage g_menu_pic_im;
void menu_pic_load(int sex);
extern const EidosUiRecipe menu_recipe_card;

/* wireless.c */
extern const EidosUiRecipe menu_recipe_wireless;

/* online.c */
extern const EidosUiRecipe menu_recipe_online;

/* cgear_help.c */
extern const EidosUiRecipe menu_recipe_cghelp;

/* geonet.c */
extern const EidosUiRecipe menu_recipe_geonet;

/* entree.c */
/* (app: the screen's name for the theme) */
void menu_in_window(EidosUiCtx *c, const char *app, int x, int y, int w, int h, const void *title_bmp);
int menu_in_tile(EidosUiCtx *c, int x, int y, int w, int h, int lit, int *dy);
int menu_in_tile_words(EidosUiCtx *c, int x, int y, int w, int h, const void *bmp, const char *text,
                         int lit, int dim);
void menu_in_sys_text(EidosUiCtx *c, int x, int y, int w, int h, const char *s);
int menu_in_arrow(EidosUiCtx *c, int x, int y, int h, int right, int lit);
extern const EidosUiRecipe menu_recipe_entree;

/* survey.c */
extern const EidosUiRecipe menu_recipe_survey;

/* townmap.c */
extern const EidosUiRecipe menu_recipe_townmap;

/* diploma.c */
extern const EidosUiRecipe menu_recipe_diploma;

/* manual.c */
extern const EidosUiRecipe menu_recipe_manual;
extern const EidosUiRecipe menu_recipe_hall;

/* mail.c */
extern const EidosUiRecipe menu_recipe_mail;

/* catch.c */
extern const EidosUiRecipe menu_recipe_catch;

/* relearn.c */
extern const EidosUiRecipe menu_recipe_relearn;

/* tvt.c */
extern const EidosUiRecipe menu_recipe_tvt;

/* ending.c */
extern const EidosUiRecipe menu_recipe_ending;
int  ending_own(int ov);
void ending_own_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in);
/* A pixel of a DS picture under its engine's MASTER_BRIGHT `mb`. */
u32  ending_lit(const u8 *p, u32 mb);

/* demo3d.c */
extern const EidosUiRecipe menu_recipe_demo3d;
void demo3d_own(EidosUiCtx *c);

/* egg.c */
extern const EidosUiRecipe menu_recipe_egg;

/* trade.c */
const u8 *menu_trade_event_work(void);
int menu_trade_backdrop_dark(void);     /* trade.c: the scene has darkened its backdrop alone */
void menu_trade_mon(EidosUiCtx *c, void *mon, int x, int y, u32 frame);
extern const EidosUiRecipe menu_recipe_trade;

/* oekaki.c */
extern const EidosUiRecipe menu_recipe_oekaki;

/* spin_trade.c */
extern const EidosUiRecipe menu_recipe_guru2;
extern const EidosUiRecipe menu_recipe_guru2_lobby;

/* link_trade.c */
extern const EidosUiRecipe menu_recipe_union_trade;

/* vs.c */
extern const EidosUiRecipe menu_recipe_vs;

#endif /* EIDOS_ENGINE_UI_MENUS_H */
