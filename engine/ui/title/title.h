/*
 * engine/ui/title/title.h -- what the files of engine/ui/title/ share.
 *
 * The title screen, its menu, and the screens the port opens from that menu
 * (the interface style, the mods, the other version, the save files).
 *
 * Both scenes run on the global proc stack (g_ProcSys), overlay 88:
 *
 *   Title screen  ProcData 0x021BD574.  The attract loop: Reshiram's 3D on
 *                 the screen that carries it (the loop swaps the two DS
 *                 screens, so the recipe always shows the 3D screen as the
 *                 world), the logo and PRESS START on the other screen.  The
 *                 recipe fills the window with the 3D, draws the logo from
 *                 the game's files (faded as the other screen fades it), and draws
 *                 PRESS START on a dark plate that blinks like the game's.
 *                 A click anywhere is START.
 *   Title menu    ProcData 0x021BD66C.  The menu's rows are the proc's own
 *                 list (StartMenuWork.rowIds), the cursor is its cursorIndex.
 *                 The game has no touch here, so a click on a row is the
 *                 presses the game wants: UP or DOWN until the cursor is on
 *                 the row, then A.  The CONTINUE card shows the save (name,
 *                 play time, badges, Pokedex, the party) and the player's
 *                 overworld figure, which walks while the mouse is over the
 *                 card.
 *
 * Everything shown is read from the game's own structs (32-bit layouts, the
 * offsets are in the comments); a missing accessor leaves its part out.
 */

#ifndef EIDOS_ENGINE_UI_TITLE_H
#define EIDOS_ENGINE_UI_TITLE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../game_mem.h"
#include "../game_text.h"
#include "../game_state.h"
#include "../ui.h"
#include "../kit.h"
#include "../ui_lang.h"
#include "../theme.h"
#include "input.h"
#include "../choice_list.h"
#include "../textbox.h"
#include "../theme_pages.h"
#include "g2d.h"
#include "port.h"
#include "settings.h"
#include "avatar.h"
#include "way.h"

#define TT_WEAK __attribute__((weak))

#define CUT_DEF (UI_CUT_TL | UI_CUT_BR)

/* The heroine's figure in the kit (assets_sprites.c); the hero is 0. */
#define SPRITE_HERO     0

#define SPRITE_HEROINE  33

/* Proc (arm9/procsys.h): data 0x00, overlayId 0x04, seq 0x08, subSeq 0x0C,
 * procWork 0x10, work 0x14.  ProcSys: current 0x08. */
typedef struct TtProc {
    const void *data;
    u32 overlayId, seq, subSeq;
    void *procWork, *work;
} TtProc;

#define TT_SCENE_NONE   0

#define TT_SCENE_MENU   2

/* StartMenuWork (ov088/startmenu_types.h) */
#define SM_SAVE         0x00    /* void *saveData                          */

#define SM_PLAYER       0x04    /* void *playerData (MyStatus)             */

#define SM_UNLOCK       0x08    /* void *unlockData (the MISC block)       */

#define SM_EVENT        0x10    /* void *eventWork                         */

#define SM_ROWS         0x120   /* u8 rowIds[8]                            */

#define SM_CURSOR       0x128   /* u8 cursorIndex                          */

#define SM_STATE        0x13C   /* int state                               */

/* The menu's states (docs/unified-view-recipes.md section 15). */
#define SM_STATE_SELECT 5
#define SM_STATE_READY 4        /* the rows are there, no key is taken yet */

static inline TtProc *root_proc(void)
{
    void *sys;

    sys = ui_root_procsys();
    if (sys == NULL) {
        return NULL;
    }
    return *(TtProc **)((char *)sys + 0x08);
}

static inline int addr_is(const void *p, void *const *ref, uintptr_t ds)
{
    if (p == NULL) {
        return 0;
    }
    if (ref != NULL && *ref != NULL) {
        return p == *ref;
    }
    return (uintptr_t)p == ds;
}

/* The logo, read from the game's files: the title's logo layer (overlay 88's
 * STARTMENU_LogoInit) is archive a/0/2/6, member 0 the 256-colour tiles,
 * member 1 the screen, member 2 the palette.  The layer sits at (0, 0) on
 * its DS screen, so the picture lines up with that screen's pixels (the
 * fade below compares the two).  Colour 0 is the backdrop. */
#define LOGO_ARC "a/0/2/6"

#define LOGO_W   256

#define LOGO_H   192

#define LOGO_BYTES ((size_t)LOGO_W * LOGO_H * 4)

/* The title's scene is built for the DS's 4:3 frame: a window taller than
 * that (an iPad held upright) would show past it, below Reshiram.  There
 * the view zooms in until the frame's height fills the window, trimming
 * the sides instead (2.0 at most, the world's largest zoom). */
static inline float title_zoom(const EidosUiFrame *in)
{
    float a = in->win_h > 0 ? (float)in->win_w / (float)in->win_h : 0.0f;
    float z = a > 0.0f && a < 4.0f / 3.0f ? (4.0f / 3.0f) / a : 1.0f;

    return z > 2.0f ? 2.0f : z;
}

typedef struct SaveInfo {
    int ok;
    int zone;                       /* where it was saved, or -1           */
    int saved[5];                   /* month, day, year of the century, hour, minute; month 0: not known */
    char name[40];
    int hours, minutes, badges, seen, seen_on, sex;
    int nkey, key[3];               /* UI_TITLE_KEY_* (pages/title.h)       */
    int nmon;
    struct { u16 species; u8 form, gender, egg; } mon[6];
} SaveInfo;

#define ACT_LEFT  1

#define ACT_RIGHT 2

extern const char *bw_lang_gamecode(void) TT_WEAK;

/* Whether the game is Pokemon White (the cartridge's game code, IRA?). */
static inline int tt_white(void)
{
    const char *code = bw_lang_gamecode != NULL ? bw_lang_gamecode() : NULL;

    return code != NULL && code[0] != '\0' && code[1] != '\0' && code[2] == 'A';
}

#define STYLE_FLAG_W 70

#define STYLE_FLAG_H 30

extern int         bw_mod_menu_manager(void) TT_WEAK;

extern u32         bw_mod_menu_count(void) TT_WEAK;

#define MODS_MAX 64

static inline int mods_on(void)
{
    return bw_mod_menu_manager != NULL && bw_mod_menu_count != NULL && bw_mod_menu_manager();
}

extern int  eidos_boot_game(void) TT_WEAK;
extern int  eidos_boot_came_over(void) TT_WEAK;      /* this module began because the player changed the game */

extern int  eidos_boot_game_state(int game) TT_WEAK;

extern int  eidos_boot_game_switch(int game) TT_WEAK;

extern int  eidos_boot_game_add(int game) TT_WEAK;

extern int  eidos_boot_game_add_state(int *permille, const char **text) TT_WEAK;

extern void eidos_boot_game_add_cancel(void) TT_WEAK;

/* install.h's BW_GAME_*, and engine/boot/boot.h's answers of eidos_boot_game_state */
enum { VER_BLACK = 1, VER_WHITE, VER_BLACK2, VER_WHITE2, VER_GAMES };
enum { VER_NONE, VER_THERE, VER_MISSING, VER_NOW };

#define VER_FLAG_W 86

/* The other games this run offers, in their order; how many. */
static inline int ver_others(int game[VER_GAMES])
{
    int g, n = 0;

    for (g = VER_BLACK; g < VER_GAMES; g++) {
        const int state = eidos_boot_game_state(g);

        if (state == VER_THERE || state == VER_MISSING) {
            game[n++] = g;
        }
    }
    return n;
}

static inline int ver_on(void)
{
    int game[VER_GAMES];

    return eidos_boot_game_state != NULL && eidos_boot_game != NULL && eidos_boot_game_switch != NULL
           && eidos_boot_game_add != NULL && eidos_boot_game_add_state != NULL
           && eidos_boot_game_add_cancel != NULL && ver_others(game) != 0;
}

/* The flag's box: at the menu's top, in the middle, or at the window's
 * foot on the hint bar in a style that asks for it (theme.h,
 * title_version_flag_low). */
static inline EidosUiRect ver_flag_box(EidosUiCtx *c, int W, int H)
{
    EidosUiRect r;

    r.w = VER_FLAG_W;
    r.h = STYLE_FLAG_H;
    r.x = (W - r.w) / 2;
    r.y = ui_theme_active()->title_version_flag_low ? H - ui_bar_h(c) - r.h : 0;
    return r;
}

extern int  bw_saves_offered(void) TT_WEAK;

extern int  bw_saves_import_file(const char *path, int *slot, char *note, size_t note_size) TT_WEAK;

static inline int saves_on(void)
{
    return bw_saves_offered != NULL && bw_saves_import_file != NULL && bw_saves_offered();
}

/* The logo over a column `tot` tall, in a room `avail` tall that starts at
 * y 6.  The logo keeps to the top and the column stands in the middle of the
 * room under it, so the free room is under the logo and under the menu, not
 * over the logo with the menu right against it.  The logo stands there only
 * with LOGO_REST rows to spare, which leaves at least 12 between it and the
 * column.  A logo too tall for that is made narrower, down to `min_w`,
 * before it is left out.  Returns the column's top; *lh 0: no logo here. */
#define LOGO_REST 28

/* title.c */
int title_scene(TtProc **out);
extern int g_title_passed;

/* logo.c */
extern u8 *g_title_logo_px;
extern int g_title_logo_have;
void title_logo_load(void);
extern int bw_logo_edge(u32 key, UiLogoEdge *out) TT_WEAK;      /* the game's answer (pages/title.h) */
u8 *title_logo_edge(const u8 *px, const int box[4], const char *outline, const char *exact, int ground);
const UiImage *title_logo_fine(void);       /* NULL: only the logo as it is */
int title_logo_bounds(int *x0, int *y0, int *x1, int *y1);
int title_logo_draw(EidosUiCtx *c, int x, int y, int w, int alpha);

/* The title menu as a theme's page (menu_page.c). */
enum { TITLE_MENU_MAX_ROWS = 9 };

typedef struct TitleMenuNow {
    int n, kinds[TITLE_MENU_MAX_ROWS];                /* the game's rows, by kind (kind_label)   */
    int cursor, state, card;        /* card: the row that is the save's, or -1 */
    const SaveInfo *info;
    int slots;
    const char *slot;               /* "< 1/3 >"                               */
    const EidosUiFrame *in;
    const TitleWay *way;            /* NULL: the page stands                   */
    int still;                      /* a picture of the page (the chooser's cards): nothing moves, nothing can be pressed */
} TitleMenuNow;
void title_menu_page(EidosUiCtx *c, const TitleMenuNow *now);
/* The save files as a theme's page: `now` names the save as for the menu (card: 0, or -1 without one), `m` holds its
 * rows, its words and its cursor.  What was pressed: 'A' on m->cur, 'L' or 'R' for the save before or after, or 0. */
struct UiSavesPage;
int title_saves_page(EidosUiCtx *c, struct UiSavesPage *m, const TitleMenuNow *now);
/* The theme draws the title menu: how it wants the arrows (UiTitlePage.one_list). */
int title_menu_page_list(void);
/* The menu's ground is the last picture of the title's scene. */
int title_scene_behind(void);
/* The game has such a scene: the floor (title_backdrop) is not its title's, and nothing stands in for the scene. */
int title_has_scene(void);
/* How dark the ground behind a window is: `floor` on the floor. */
int title_dim(int floor);
/* The heading of a chooser over a title's scene (title_has_scene): a plate whose foot is at `foot`. */
void title_heading(EidosUiCtx *c, int x, int foot, int w, const char *head, const char *sub);

/* The way now, and what it asks of the view. */
int title_way(TitleWay *w, EidosUiView *view);
/* The player's keys while neither the title nor the menu takes them: kept, and pressed when `ready`. */
void title_way_keys(const TitleWay *w, int ready);
/* The logo's place on the title. */
void title_logo_place(int canvas_w, int *x, int *y, int *w);

/* A game with a key system: the settings of the save that are not the plain ones, three at most, and the words for
 * them (kind -1: the key system's own name). */
extern int title_keys_read(const void *menu, int kind[3]) TT_WEAK;
extern const char *title_key_name(int kind) TT_WEAK;

/* The Trainer Card's picture of the player (engine/ui/menus/trainer_picture.c); NULL: not there. */
extern const UiImage *menu_player_picture(int sex) TT_WEAK;

/* title.c */

/* menu.c */
extern SaveInfo g_title_info;
void title_slots_label(char *out, u32 size);
const SaveInfo *title_info_get(void *work, const EidosUiFrame *in, int state);
int title_slot_count(void);
extern int g_title_target, g_title_act, g_title_wait, g_title_age;
extern int g_title_ver_open, g_title_ver_cool;
extern const EidosUiRecipe title_recipe_menu;
extern int g_title_keys;
int title_menu_rows(const void *work, int kinds[TITLE_MENU_MAX_ROWS]);
const char *title_menu_label(int kind);
int title_quit_on(void);        /* the menu has its Quit button */
int title_quit_asked(void);     /* ... and asks */
int title_quit_keys(const EidosUiFrame *in, int state);     /* the button and the question by their keys alone */

/* backdrop.c: the title's ground behind a window (a game with a scene there: the scene, which is in the view) */
void title_backdrop(EidosUiCtx *c, int W, int H, int frame);
/* The same with black over it, `dim` of 255 (what ui_fill makes of it), in one go. */
void title_backdrop_dim(EidosUiCtx *c, int W, int H, int frame, int dim);
/* The same floor as it was last drawn, at w x h pixels with its corner at (x, y): the style cards' title menus. */
void title_backdrop_small(EidosUiCtx *c, int x, int y, int w, int h);
void title_backdrop_small_drop(void);
void title_row_draw(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                     int selected, int hover);
extern int g_title_card_lr;
int title_card_draw(EidosUiCtx *c, int x, int y, int w, int h, const SaveInfo *info,
                     int sel, int hov, const char *label, int slots,
                     const EidosUiFrame *in);
void title_request(int target, int act);
void title_yes_no(EidosUiCtx *c, const EidosUiFrame *in, const u8 *menu, int right, int foot);

/* style.c */
int title_style_now(void);
/* menu.c: the menu's page in the style in use, drawn on `c` for that style's card.  1: done, 0: not yet, -1: there is
 * no such page. */
int title_menu_card(EidosUiCtx *c);
/* A zone's place name, from the game's files (menu_page.c). */
const char *title_place_name(int zone, int white);
EidosUiRect title_style_flag(EidosUiCtx *c, int W, int hot);
extern int g_title_style_open, g_title_style_first, g_title_style_before, g_title_style_cool, g_title_style_asked, g_title_style_demo, g_title_style_go;
void title_style_show(void);
const char *title_style_text(int style, int what);
int title_style_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready, int arriving);

/* prepare.c */
int title_prep_screen(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, int ready, int arriving);

int title_prep_now(int *run, int *cur, int *done, int *total);

/* mods.c */
extern int g_title_mods_open, g_title_mods_cur, g_title_mods_first, g_title_mods_cool;
int title_mods_listed(u32 *idx, int *on);
EidosUiRect title_mods_flag(EidosUiCtx *c, int hot, int on);
void title_flag_draw(EidosUiCtx *c, EidosUiRect r, int hot, const char *head, const char *line);
void title_mods_show(void);
const char *title_mods_fit(const char *text, int width, int font, char *buf, size_t size);
int title_mods_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready);

/* The window as last drawn, for engine/access: the tab (0 installed, 1
 * available), the line the choice is on (kind 0 an installed mod, 1 one of
 * the index, 2 "could not load", -1 none; ref its index), its place among
 * the lines that can be chosen, and what the index and an install do. */
typedef struct TitleModsLook {
    int tabs, tab, on, listed, kind, ref, pos, count;
    int update;                 /* the index's newer version of it, or -1 */
    int removable, cat_state, job, job_cat, busy, ask, ask_cur;
    unsigned long long got, total;
    const char *note, *ask_name;
} TitleModsLook;
/* The question that is up over the list, and its first answer. */
const char *title_mods_question(void);
const char *title_mods_answer(void);
const TitleModsLook *title_mods_look(void);

/* update.c */
extern int g_title_upd_open;
int title_upd_on(void);
EidosUiRect title_upd_box(EidosUiCtx *c, int W, int H);
void title_upd_flag(EidosUiCtx *c, int W, int H, int hot);
void title_upd_show(void);
int title_upd_screen(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, int ready);

/* version.c */
EidosUiRect title_ver_flag(EidosUiCtx *c, int W, int H, int hot);
void title_ver_press(void);
const char *title_ver_name(int game);      /* "BLACK 2", for the flag */
int title_ver_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready);

/* saves.c */
extern int g_title_sv_open, g_title_sv_cool, g_title_sv_cur, g_title_sv_bad, g_title_sv_folders;
void title_saves_show(void);
int title_saves_look(const char **note);
const char *title_saves_folder(int out);
int title_saves_screen(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int W, int H, int ready,
                        const void *work, int state);

/* boot.c */
u8 *title_intro_cmd_work(void);
const u32 *title_intro_gender(void);
extern const EidosUiRecipe title_recipe_boot;

#endif /* EIDOS_ENGINE_UI_TITLE_H */
