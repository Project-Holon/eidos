/*
 * engine/ui/field/field.h -- what the files of engine/ui/field/ share.
 *
 * The field's one-screen interface: the walk with its C-Gear bar, the X menu,
 * and the lower screen's apps when one is in use.
 *
 * Three recipes, in this priority order:
 *
 *   field-menu   the X menu (field sub-screen mode 1).  The world stays
 *                visible; the party is a column on the left and the six
 *                buttons are a column on the right, drawn with the shape of
 *                the original buttons (a folder tab at the top left, a
 *                diagonal sheen, a black outline, the cyan selected state).
 *                The icons are the game's own: the game still draws the menu
 *                on the bottom screen, and each button's picture is cut out
 *                of it.  A click is a tap at the original button's centre
 *                (docs/unified-view-recipes.md, section 2), so the game does
 *                what it does for a stylus.  The selected button is the
 *                game's own cursor.
 *
 *   field        nothing open (the C-Gear or the no-gear panel below): the
 *                world fills the window, and a thin C-Gear bar runs along
 *                the top: the place name, the time on a slanted tab, the
 *                radio state and the battery.  A click on the bar opens the
 *                menu (the X press); the C-GEAR button opens a sheet with
 *                a tile for each button of the game's own C-Gear
 *                (field_cgear_drop), until a tile is chosen, a right click or B.
 *
 *   field-lower  the field's other lower screens (the Union Room, the
 *                Entralink's map): the world, and the game's lower
 *                screen as the same sheet; the Dowsing Machine's rods
 *                on a small card (field_dowsing_card).  The save report has its
 *                own recipe (engine/ui/menus/).
 *
 * The game's state is read the way sdk/mp.c reads it: the game system's
 * global, then the field map, the field sub-screen and the menu by their
 * 32-bit offsets (docs/unified-view-recipes.md, sections 0.4, 1, 2, 16).
 */

#ifndef EIDOS_ENGINE_UI_FIELD_H
#define EIDOS_ENGINE_UI_FIELD_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "../game_mem.h"
#include "../game_text.h"
#include "../game_state.h"
#include "../ui.h"
#include "../kit.h"
#include "../theme.h"
#include "../theme_pages.h"
#include "plat_thread.h"
#include "port.h"
#include "dsmem.h"
#include "input.h"
#include "../choice_list.h"
#include "../textbox.h"
#include "../item_show.h"
#include "../ui_lang.h"
#include "overlay.h"

#define WEAK __attribute__((weak))

struct FieldNow;

extern void bw_mod_restart(u32 flags) WEAK;

static inline void title_restart(void *arg)
{
    (void)arg;
    bw_mod_restart(0);
}

#define P_SPECIES    0x05u

#define P_ITEM       0x06u

#define P_IS_EGG     0x4Cu

#define P_GENDER     0x6Eu

#define P_FORM       0x6Fu

#define P_NICKNAME   0x74u

#define P_STATUS     0x9Du

#define P_LEVEL      0x9Eu

#define P_HP         0xA0u

#define P_MAX_HP     0xA1u

/* ------------------------------------------------------------------ */
/* Reading the game                                                    */
/* ------------------------------------------------------------------ */

/* the game's sound effects (arm9/gfl_use.c) */

typedef struct FieldNow {
    u8 *gs;                 /* the game system                            */
    u8 *fm;                 /* the field map                              */
    u8 *sub;                /* the field sub-screen                       */
    u8 *panel;              /* sub->cgear: the C-Gear or the menu work    */
    u32 mode;               /* the sub-screen's mode                      */
    u32 sstate;             /* the sub-screen's state                     */
    u32 main_state;         /* fieldMap->mainState: 1 running              */
} FieldNow;

/* ------------------------------------------------------------------ */
/* The game's text                                                     */
/* ------------------------------------------------------------------ */

/* One message of the menus' text archive; empty when the data is missing. */
static inline void msg_text(u32 member, u32 index, char *out, int n)
{
    (void)ui_bank_text(2, (int)member, index, out, n, UI_TEXT_LINES, NULL);
}

/*
 * The field's text: its open windows as the interface's text boxes
 * (engine/ui/textbox.c), the game's own windows and balloon polygons left
 * out of the screen.  The DS screen stands at the window's height,
 * centred.  Returns 1 while a window is open.
 */
/* For before-and-after pictures only: EIDOS_UI_PLAIN_FIELD leaves the
 * game's own windows, lists, banners and lower cards on the field. */
static inline int plain_field(void)
{
    static int plain = -1;

    if (plain < 0) {
        plain = getenv("EIDOS_UI_PLAIN_FIELD") != NULL;
    }
    return plain;
}

/* The bar's ground as the name fades into it (UI_INK under the bar's alpha
 * over the world, about). */
#define BAR_INK 0x101214u

/* a over b by alpha (0..255) */
static inline u32 mix_rgb(u32 a, u32 b, int alpha)
{
    u32 r = (((a >> 16) & 255u) * (u32)alpha + ((b >> 16) & 255u) * (u32)(255 - alpha)) / 255u;
    u32 g = (((a >> 8) & 255u) * (u32)alpha + ((b >> 8) & 255u) * (u32)(255 - alpha)) / 255u;
    u32 bl = ((a & 255u) * (u32)alpha + (b & 255u) * (u32)(255 - alpha)) / 255u;

    return r << 16 | g << 8 | bl;
}

/* The width field_small_button gives a label and its key. */
static inline int small_button_w(const char *label, const char *key)
{
    int kw = key != NULL ? ui_keycap_w(key) : 0;

    return ui_text_w(ui_tr(label), UI_FONT_SMALL) + 10 + (kw > 0 ? (kw < 13 ? 13 : kw) + 3 : 0);
}

/*
 * The C-Gear's first start-up (cgear_intro) in the one-screen field: the
 * bar's C-Gear sheet unfolds from the bar, then the channels light one
 * after the other (ONLINE, then WIRELESS; IR stays unavailable) with a
 * flash along the bar's edge; it stays a moment and folds back into the
 * bar, and the bar goes as in any scene, while the game's own start-up
 * runs on.  A text box coming up folds it at once: the interface keeps its
 * size while the sheet shows (field_match), and the game's text takes the
 * game's size only when the bar is gone.  It takes no clicks.
 */
#define INTRO_UNFOLD 12             /* frames to unfold, and to fold back */

static inline void battery(EidosUiCtx *c, int x, int y)
{
    ui_fill(c, x, y + 1, 15, 8, UI_LIGHT, 255);
    ui_fill(c, x + 1, y + 2, 13, 6, UI_INK, 255);
    ui_fill(c, x + 15, y + 3, 2, 4, UI_LIGHT, 255);
    ui_fill(c, x + 2, y + 3, 3, 4, UI_HP_G, 255);
    ui_fill(c, x + 6, y + 3, 3, 4, UI_HP_G, 255);
    ui_fill(c, x + 10, y + 3, 3, 4, UI_HP_G, 255);
}

/* ------------------------------------------------------------------ */
/* The field: the stick                                                */
/* ------------------------------------------------------------------ */

/* A stick that appears where the finger (or the mouse) goes down on the
 * world and follows it: the knob shows the way, the player walks the one
 * of the four directions the drag is closest to, and runs (B, with the
 * Running Shoes) once the knob reaches the ring.  A tap that does not
 * drag is A (talk, read a sign).  The keys are pressed as the player's own
 * would be, so the game moves the player exactly as with the D-pad. */
#define STICK_R      18     /* the ring, canvas pixels                     */

#define STICK_KNOB   7

#define STICK_DEAD   5      /* a drag shorter than this walks nowhere      */

#define STICK_TAP    15u    /* frames: a shorter press with no drag is A   */

typedef struct Stick {
    int on;                 /* held, down on the world                     */
    int ax, ay;             /* where it went down                          */
    int moved;              /* the drag left the dead zone                 */
    u32 since;
} Stick;

static inline void lower_reset(void)
{
}

/* field.c */
int field_now(FieldNow *f);
int field_right_click(const EidosUiFrame *in);
void field_logf_scene(const char *what);
int field_hint_bar(EidosUiCtx *c, int y, int w, const char *const *pairs, int n);
extern int g_field_show_cgear;
int field_choices_now(const FieldNow *f, u8 **list, u8 **win);
extern int g_field_text_up;
void field_world_place(const EidosUiCtx *c, float *s, float *ox, float *oy);
/* engine/ui/field/weather.c */
void field_weather(EidosUiCtx *c, const FieldNow *f);
int field_text(EidosUiCtx *c, const FieldNow *f);
void field_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in);
/* The top bar as a theme's page (theme_pages.h's field_bar): drawn, `slide`
 * rows out of sight, and what the pointer did on it. */
typedef struct FieldBarHits {
    int button[UI_BAR_BUTTONS];         /* eidos_ui_hit's answer for each */
    int bar;                            /* ... and for the bar beside them */
} FieldBarHits;
const UiFieldBar *field_bar_page(EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f, int slide, FieldBarHits *hit);

/* menu.c */
extern u32 g_field_menu_last_frame;
extern const EidosUiRecipe field_recipe_menu;
/* What field_text read, drawn by the theme (theme_pages.h's field_talk). */
void field_talk_page(EidosUiCtx *c, const EidosUiFrame *in, int keys);
int field_talk_top(const EidosUiCtx *c);
void field_note_page(EidosUiCtx *c, const EidosUiFrame *in, int foot);   /* a theme's card of what the player got */
/* The theme's X menu on its way out, over the field. */
void field_menu_tail(EidosUiCtx *c, const EidosUiFrame *in);

/* cards.c */
extern int g_field_item_card_drawn;
void field_item_card(EidosUiCtx *c, const FieldNow *f, int text_up);
int field_item_show_active(void);
int field_mon_show(EidosUiCtx *c, const FieldNow *f);
int field_item_show(EidosUiCtx *c, const FieldNow *f);
int field_cutin_other(const FieldNow *f);
void field_cutin_view(EidosUiView *view, const FieldNow *f, int cw, int ch);

/* cgear.c */
int field_shortcut_any(const FieldNow *f);
int field_shortcut_step(const FieldNow *f);
int field_shortcut_event(const FieldNow *f);
u8 *field_shortcut_now(const FieldNow *f);
const UiImage *field_shortcut_icon(const char *text);
extern int g_field_item_btn_x;
extern int g_field_item_btn_bh;
extern int g_field_shortcut_open;
extern int g_field_shortcut_was;
extern u32 g_field_shortcut_since;
void field_bar_trapezoid(EidosUiCtx *c, int cx, int w, int h, int hot);
int field_small_button(EidosUiCtx *c, int *x, int y, const char *label, int h,
                        const char *key);
int field_cgear_mark_button(EidosUiCtx *c, int *x, int h);
int field_lower_sheet(EidosUiCtx *c, const EidosUiFrame *in, int cw, int ch, int top);
extern int g_field_cgear_btn_x;
extern int g_field_bar_bare;
extern void *g_field_cgear_panel;
int field_cgear_drop(EidosUiCtx *c, const EidosUiFrame *in, int cw, int top,
                      int wireless_lit, int online_lit, int on);
extern int g_field_intro_t;
extern int g_field_intro_shown;
extern int g_field_intro_fold;
extern int g_field_intro_done;
int field_intro_showing(void);
void field_cgear_intro_sheet(EidosUiCtx *c, const EidosUiFrame *in, int cw, int bh);

/* stick.c */
extern Stick g_field_stick;
extern EidosUiRect g_field_card;
void field_stick(EidosUiCtx *c, const EidosUiFrame *in, int top, int blocked);

/* lower.c */
extern const EidosUiRecipe field_recipe_lower;

/* lower_cards.c */
int field_dowsing_card(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work);
int field_lower_own(EidosUiCtx *c, const FieldNow *f);
int field_power_card(EidosUiCtx *c, const FieldNow *f);
int field_power_want(void);     /* from the match: 1 when a theme draws the question as a page, on its own canvas */
int field_union_card(EidosUiCtx *c, const EidosUiFrame *in, const FieldNow *f);
int field_entralink_card(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work);

#endif /* EIDOS_ENGINE_UI_FIELD_H */
