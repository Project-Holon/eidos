/*
 * engine/ui/ui.h -- the one-screen layout: scenes, recipes, the interface
 * layer and the mouse (docs/archive/unified-view-plan.md, docs/ui-kit.md).
 *
 * What it is
 * ----------
 *
 * In the one-screen layout the window shows one picture: the game's world
 * (the screen that carries the 3D, widened to the window's shape) and, over
 * it, the interface the second screen used to hold, redrawn with the kit
 * (engine/ui/kit.h).  Each frame the port asks this layer which scene the
 * game is in; the scene's recipe says what the window shows and draws the
 * interface; the mouse is read against the recipe's hit regions.
 *
 * A scene without a recipe falls back: the window shows the two DS screens
 * side by side, as the side-by-side layout does, and the mouse is the
 * stylus on the bottom screen.  So every scene is playable from the start,
 * and each recipe only makes one scene better.
 *
 * The game does the work
 * ----------------------
 *
 * A recipe never replaces the game's logic.  It reads the state the game
 * keeps (the menu's cursor, the party, the bag) and draws it; a click
 * becomes what the game expects from the player: a tap at the bottom-screen
 * position of the control the game drew there, or a button press.  The
 * game still owns every decision, so a recipe cannot break the game, only
 * show it.
 *
 * The frame
 * ---------
 *
 *   1. the game runs its frame;
 *   2. the port calls eidos_ui_frame() with the window and the mouse;
 *   3. the recipe fills the view (what the presenter shows) and the
 *      canvas (the interface picture), and queues the input it wants the
 *      game to see on the next frame;
 *   4. the presenter shows the view with the canvas on top.
 *
 * Coordinates
 * -----------
 *
 * The canvas is the window divided by the interface scale k (a whole
 * number, eidos_ui_scale): one canvas pixel is one DS pixel of art, shown
 * as k x k window pixels.  Hit regions are in canvas pixels.  DS positions
 * (taps) are bottom-screen pixels, 0..255 x 0..191.
 */

#ifndef EIDOS_UI_H
#define EIDOS_UI_H

#include <string.h>
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* The canvas: the interface picture                                   */
/* ------------------------------------------------------------------ */

typedef struct EidosUiCanvas {
    int w, h;               /* canvas pixels (window / k)                  */
    int k;                  /* window pixels per canvas pixel              */
    u8 *rgba;               /* w * h * 4, R G B A, premultiplied: no       */
    u32 generation;         /* bumped when the picture changed             */
    int sub;                /* the buffer's pixels a canvas pixel, each way:
                               1 (or 0), or more with a theme that draws
                               finer (engine/ui/fine.h); rgba then has
                               w * sub x h * sub pixels                     */
    u32 from;               /* the generation this picture differs from only */
    int y0, y1;             /* ... in the buffer's rows y0 up to y1 (ui_keep_prev) */
} EidosUiCanvas;

static inline int ui_canvas_sub(const EidosUiCanvas *cv) { return cv->sub > 1 ? cv->sub : 1; }
/* The buffer's size in pixels. */
static inline int ui_canvas_pw(const EidosUiCanvas *cv) { return cv->w * ui_canvas_sub(cv); }
static inline int ui_canvas_ph(const EidosUiCanvas *cv) { return cv->h * ui_canvas_sub(cv); }
/* Whether the n pixels at p are all opaque, sixteen at a time: a whole window is asked every frame. */
static inline int ui_all_opaque(const u8 *p, size_t n)
{
    unsigned long long v[8], all;
    int i;

    for (; n >= 16u; n -= 16u, p += 64) {
        memcpy(v, p, sizeof v);
        all = v[0];
        for (i = 1; i < 8; i++) {
            all &= v[i];
        }
        if ((all & 0xFF000000FF000000ull) != 0xFF000000FF000000ull) {
            return 0;
        }
    }
    for (; n > 0u; n--, p += 4) {
        if (p[3] != 255u) {
            return 0;
        }
    }
    return 1;
}
/* The first pixel of canvas pixel (x, y). */
static inline u8 *ui_canvas_at(const EidosUiCanvas *cv, int x, int y)
{
    const size_t s = (size_t)ui_canvas_sub(cv);

    return cv->rgba + ((size_t)y * s * ((size_t)cv->w * s) + (size_t)x * s) * 4u;
}

/* The interface scale for a window: max(1, min(floor(h / 270), floor(w / 360))).
 * With a theme that draws finer it is the largest that leaves 640 x 360. */
int eidos_ui_scale(int win_w, int win_h);

/* ------------------------------------------------------------------ */
/* The view: what the presenter shows under the canvas                 */
/* ------------------------------------------------------------------ */

#define EIDOS_VIEW_FALLBACK  0  /* the two DS screens side by side        */
#define EIDOS_VIEW_WORLD     1  /* one DS screen fills the window          */

#define EIDOS_VIEW_INSETS 3
typedef struct EidosUiView {
    int mode;               /* EIDOS_VIEW_*                                */
    int world_screen;       /* WORLD: 0 top, 1 bottom: the screen shown    */
    int follow_3d;          /* non-zero: the world is the screen the 3D is
                               on, frame by frame, whatever world_screen
                               says: a scene that swaps its two screens
                               every frame (the double 3D display, the Hall
                               of Fame's type effects) has its 3D on the
                               other screen by the time the frame is shown */
    /* WORLD: the 3D is widened to the window's shape (the DS's vertical
     * view kept, more shown to the sides); zoom < 1.0 shows more in both
     * directions (a slight zoom-out for scenes that need room).  The
     * screen's 2D layers stay at the DS size, centred where the DS screen
     * sits in the wider view. */
    float zoom;             /* 1.0: the DS's own vertical view             */
    int ds_only;            /* non-zero: nothing of the 3D shows outside the
                               DS screen's rectangle (the sides stay black),
                               for scenes drawn for the DS's own frame;
                               2: the 3D is widened, and the screen's 2D
                               ground goes on under it to the window's
                               sides, row by row                            */
    int blur;               /* non-zero: the world is blurred and dimmed;
                               after eidos_ui_frame, how much: 1..16 as it
                               eases in and out
                               (behind a modal)                            */
    int sharp;              /* with blur: a page of the theme's stands over
                               the world as a modal does (the game's fades,
                               the way back), the world is shown as it is   */
    int lower_only;         /* non-zero: an app that shows the lower screen
                               alone (the upper one is off on purpose): its
                               fades are read from the lower screen       */
    int black_world;        /* non-zero: the recipe's picture covers the
                               window, and while it fades in it stands on
                               black, so nothing of the game shows through
                               it (the title's menu: the DS menu did)      */
    int hide_2d;            /* non-zero: the world screen's 2D layers are
                               not shown (the recipe redraws them)          */
    int no_fade;            /* non-zero: the game's fade to black is not
                               applied to the world (a modal app opening or
                               closing over it); while the world is not
                               drawn, the last picture of it stands         */
    int own_fade;           /* non-zero: the interface is not darkened
                               with the world's fade to black: the recipe
                               draws the fade itself, under a part that
                               stays lit through it (the Hall of Fame's
                               heading between two Pokemon)                 */
    int hold_world;         /* non-zero: the world is the last picture of
                               the field, not the live 3D (an app that
                               replaced the field, with or without its
                               modal: blurred with blur, as it was without) */
    int keep_world;         /* non-zero: this is the field, the picture an
                               app's hold_world shows later is taken from
                               it                                           */
    int spare_world;        /* non-zero: a live scene between two apps over
                               the field (an evolution after a Rare Candy):
                               the kept picture of the field stays for the
                               app it goes back to                          */
    int held_backdrop;      /* 1: live world with kept picture halved behind it;
                               2: kept picture at full brightness (cut-in with
                               darkenScreen == 0). Set only on cut-in overlays */
    int wide_bg;            /* non-zero: the world screen's text BGs (a
                               move's effect background in BG3) continue
                               past the DS screen's left and right edges, as
                               their maps wrap, instead of the 3D's ground */
    int cover_2d;           /* non-zero: the world screen's 2D is drawn
                               larger, so that the DS screen's width fills
                               the window's (its top and bottom are cut): a
                               move's effect background with nothing past
                               the DS screen's sides                      */
    int dark;              /* how far the game has faded the world's
                               screen to black, 0..16 (filled by
                               eidos_ui_frame): the kept picture fades with
                               it                                           */
    int stretch;            /* non-zero: the 3D is the DS's own view, not
                               widened, stretched to the window: an effect
                               the game draws from a picture of the DS
                               screen (which holds the wide view, squeezed)
                               fills the window as the view it was taken of */
    int bottom;             /* window pixels at the bottom the world leaves
                               free for a hint bar on the bottom edge
                               (filled by eidos_ui_frame on a phone, where
                               the bar is taller than the home indicator;
                               0: the world fills the window)               */
    int box_x, box_y;       /* WORLD in a box: the world is drawn in this   */
    int box_w, box_h;       /* rectangle of the window (window pixels), not
                               over the whole window; the interface draws
                               what is round it.  box_w 0: no box.  For a
                               scene whose picture is one part of a screen
                               the interface lays out (the Musical's stage) */
    int side;               /* WORLD without a box: canvas dots the world
                               stands right of the window's middle (a panel
                               covers one side); eases, and back when no
                               recipe asks for it.  eidos_ui_frame makes a
                               box of it that goes on past the window      */
    int down;               /* the same, dots it stands lower: the strip
                               over it is black, for a page's top bar to
                               cover                                       */
    int n_inset;            /* WORLD: small copies of the world's picture,
                               over it and under the interface (the title's
                               scene behind the style chooser's pages): the
                               part src_* of the window (window pixels, wholly
                               inside it) in the rectangle x, y, w, h        */
    struct { int x, y, w, h, src_x, src_y, src_w, src_h; } inset[EIDOS_VIEW_INSETS];
    int cap_mix;            /* 0..16: how much of the game's screen capture
                               (the old picture a door blends out over the
                               new world) covers the world; the kept wide
                               picture stands in for it at that weight      */
} EidosUiView;

/* ------------------------------------------------------------------ */
/* The mouse                                                           */
/* ------------------------------------------------------------------ */

typedef struct EidosUiMouse {
    int x, y;               /* window pixels; -1 when outside              */
    int down;               /* the left button is held                     */
    int pressed;            /* went down this frame                        */
    int released;           /* went up this frame                          */
    int right_pressed;      /* the right button went down this frame (B)   */
    int wheel;              /* wheel steps this frame, + up                */
    int touch;              /* the pointer is a finger (no hover once it lifts) */
} EidosUiMouse;

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

typedef struct EidosUiFrame {
    int win_w, win_h;       /* the window's drawable size                  */
    /* What the system covers on each side, in window pixels (a phone's
     * notch, rounded corners, home indicator; 0 on a desktop).  The
     * canvas covers the whole window; backgrounds fill it, and only what
     * is read or touched keeps inside these (EidosUiCtx's safe_*). */
    int safe_l, safe_t, safe_r, safe_b;
    EidosUiMouse mouse;
    u32 buttons;            /* the player's BW_KEY_* this frame            */
    u32 frame;              /* bw_input_frame_number()                     */
    /* The two DS screens as the game composed them this frame, 256 x 192
     * RGBA at 1x (0 top, 1 bottom; NULL when not available).  The game
     * keeps drawing the screen a recipe hides, so a recipe can copy the
     * game's own pictures from it (a Pokemon's front sprite, a menu icon)
     * with ui_blit_screen (engine/ui/kit.h). */
    const u8 *screen_rgba[2];
    /* The OBJs of each screen alone, 256 x 192 RGBA at 1x, alpha 0 where
     * no OBJ shows: the game's sprites without the BGs behind them (NULL
     * unless a recipe asked last frame with eidos_ui_want_objs). */
    const u8 *objs_rgba[2];
    /* Text the player typed on the PC keyboard this frame (UTF-8; "\b" a
     * Backspace, "\n" Return), only while a recipe asked for it with
     * eidos_ui_want_text; NULL otherwise. */
    const char *text;
    /* The keys the phone's on-screen controller holds this frame (the
     * platform's fingers on it; 0 without one): it lights them. */
    u32 touch_keys;
    /* A finger on its stick (touch_stick 1): where, from the stick's
     * middle, in window pixels. */
    int touch_stick, touch_stick_dx, touch_stick_dy;
} EidosUiFrame;

/* Non-zero when the one-screen layout is on (the layout setting is ONE).
 * The platform says so whenever the layout changes. */
int  eidos_ui_enabled(void);
void eidos_ui_set_enabled(int on);

/*
 * One frame of the layer: detect the scene, run its recipe, fill the view
 * and the canvas.  The canvas is owned by the layer and stays valid until
 * the next call.  Input the recipe wants is queued into the port's input
 * layer (sdk/input.h) for the next game frame.
 */
void eidos_ui_frame(const EidosUiFrame *in, EidosUiView *view,
                    const EidosUiCanvas **canvas);

/*
 * The battle gimmick's control in the two-screen layouts, where the layer
 * does not run and the game draws its own move menu (engine/ui/
 * engine/ui/battle/; the port paints the icon and reads the keys).  Returns 1
 * while that menu is up for a Pokemon that can use a gimmick, with the kind
 * the control shows (sdk/battle_gimmick.h), whether it is on, and the
 * battle's rule (0 single, 1 double, 2 triple, 3 rotation).  `press`: the
 * control was pressed.
 */
int eidos_ui_ds_gimmick(int press, u32 *kind, int *on, int *rule);

/*
 * The steady parts of a frame whose canvas has the game's text size (engine/ui/core/
 * steady_over): the Dowsing Machine's card asks to be drawn at the
 * interface's own scale (its picture, a DS screen's), and the layer draws
 * it with eidos_ui_dowsing_card_draw (engine/ui/field/).
 */
struct EidosUiCtx;
void eidos_ui_steady_card(const u8 *pic);
const struct EidosUiCanvas *eidos_ui_over(void);    /* this frame's second canvas, NULL: none (engine/ui/core/ steady_over) */
void eidos_ui_dowsing_card_draw(struct EidosUiCtx *c, const u8 *pic);

/* From a recipe's match: this frame's canvas takes the DS screen's own
 * scale (the window's height over 192), so text the recipe shows in the
 * game's letters is as big as the game shows it (engine/ui/textbox.c). */
void eidos_ui_want_ds_scale(void);
/* From a match: this frame's canvas keeps the interface's usual scale, the
 * recipe's round_scale left out (a theme's page of 640 x 360).  Only from a
 * recipe's match, each frame, while the theme draws its page. */
void eidos_ui_want_own_scale(void);
/* From a match, each frame: a page that draws at the window's own pixels
 * (fine.h), for a theme that is not drawn so as a whole. */
void eidos_ui_want_fine(void);
/* The same, but the canvas keeps at least `rows` rows (a scene that shows
 * the game's lower screen as a sheet beside its text needs 216): the
 * largest whole scale that leaves them. */
void eidos_ui_want_ds_scale_rows(int rows);
/* The same with the columns the layout needs beside the screen: the scale
 * is the largest whole one whose canvas is `rows` high and `cols` wide. */
void eidos_ui_want_ds_scale_size(int rows, int cols);
/* From a recipe's match: `fits` says whether the page has the room it needs
 * on a canvas (its size and what the system covers; nothing is drawn).
 * While it says 0 the canvas takes the next smaller scale, so nothing of
 * the page is cut off.  A page that fits keeps its scale. */
void eidos_ui_want_fit(int (*fits)(struct EidosUiCtx *c));

/* The style chooser's preview: the real game on a save kept in memory
 * (sdk/save_slots.h, bw_slots_try_begin).  State: 0 none, 1 going in, 2 in
 * the game, 3 going back to the title menu (where the chooser opens
 * again).  It shows four screens: the X menu, the party, the Bag, a
 * battle's command menu; Y goes to the next, by the game's own ways, under
 * a cover.  SELECT is the next style, START goes back.
 * eidos_ui_try_menu_want: the X menu's button the way there presses now
 * (1 Pokemon, 3 Bag; 0 none), taken by the X menu's recipe.
 * eidos_ui_quiet: the cover is up, the game under it is not to be heard. */
void eidos_ui_try_begin(void);
int  eidos_ui_try_state(void);
void eidos_ui_try_clear(void);
int  eidos_ui_try_menu_want(void);
int  eidos_ui_quiet(void);

/* The fast forward factor of this frame (eidos_platform_fast_forward):
 * above 1 the interface shows it in a badge at the top right. */
void eidos_ui_set_speed(int speed);
/* The chooser's cards are the player's own: while the preview stands on the
 * battle's command menu the game takes one picture of its window for the
 * style on show (once a preview, each style).  eidos_ui_card_shot: 1 when
 * the frame just shown is that picture, with the file to write (the boot
 * asks after each frame it shows); the interface then makes the card of it
 * (engine/ui/title/). */
int  eidos_ui_card_shot(char *path, int cap);
int  eidos_ui_style_card_tmp(char *out, int cap);
int  eidos_ui_style_card_there(int style);      /* that style has a picture already */
void eidos_ui_style_card_from(const char *bmp, int style);

/* The frame being drawn, for a recipe's match (NULL outside
 * eidos_ui_frame). */
const EidosUiFrame *eidos_ui_frame_in(void);

/* The name of the scene the last frame detected ("fallback" when none
 * matched), for logs and tests. */
const char *eidos_ui_scene_name(void);

/* Forget every recipe's state (a restart, a new run). */
void eidos_ui_reset(void);

/*
 * The game data's generation.  The interface keeps what it read from the
 * game's files (text banks, the fonts, icons, the title's logo) and the
 * archives it opened, for the whole run.  When the game data becomes
 * another game's while the program runs (the other version,
 * engine/boot/), eidos_ui_data_changed closes the shared archives,
 * drops the shared pictures and gives the generation its next number; a
 * recipe's own cache keeps the number it was made at and is made again
 * when the number is another.
 */
u32  eidos_ui_data_generation(void);
void eidos_ui_data_changed(void);

/* ------------------------------------------------------------------ */
/* For recipes: actions and hit regions                                */
/* ------------------------------------------------------------------ */

/* A tap on the bottom screen at (x, y) DS pixels, held `frames` frames
 * from the next game frame; the game sees the stylus there. */
void eidos_ui_tap(int x, int y, u32 frames);
/* A touch dragged from (x0, y0) to (x1, y1) on the game's lower screen. */
void eidos_ui_drag(int x0, int y0, int x1, int y1);

/* A button press (BW_KEY_* mask), held `frames` frames from the next game
 * frame; the player's own buttons are not disturbed. */
void eidos_ui_press(u32 keys, u32 frames);
/* A key hint was tapped: the player's press of that key.  A key the screen
 * took from the game (eidos_ui_take_keys, this frame or the last) goes to
 * the screen, in eidos_ui_keys_pressed on the next frame, and not to the
 * game, as the key itself would; any other key is pressed for the game. */
void eidos_ui_hint_press(u32 keys);
/* The input frame of the last B (the player's, a hint's or a right
 * click's). */
u32  eidos_ui_b_frame(void);

typedef struct EidosUiRect { int x, y, w, h; } EidosUiRect;

/*
 * A hit region for this frame, in canvas pixels.  Returns the region's
 * state: bit 0 the mouse is over it (hover), bit 1 it was clicked this
 * frame (pressed and released over it).  A recipe draws the hover look
 * from bit 0 and acts on bit 1.  Regions are tested in the order given,
 * the last one on top.
 */
#define EIDOS_UI_HOVER   1
#define EIDOS_UI_CLICK   2
int  eidos_ui_hit(EidosUiRect r);

/* The wheel steps over a region this frame (0 when the mouse is not over
 * it). */
int  eidos_ui_wheel(EidosUiRect r);
/* Direct 1:1 pixel-by-pixel scrolling for modern touch lists: updates
 * *scroll_px (clamped to [0, max_px]) from touch drag (natural direction:
 * finger up increases *scroll_px), scrollbar drag, or mouse wheel (by
 * row_pitch).  Returns 1 while a touch/scrollbar drag is active. */
int  eidos_ui_scroll_px(EidosUiRect r, int row_pitch, int *scroll_px, int max_px);
/* A list's scroll bar as drawn this frame (ui_scrollbar calls it): a press on
 * it moves the list beside it (eidos_ui_wheel / eidos_ui_scroll_px). */
void eidos_ui_note_scrollbar(int x, int y, int w, int h, int first, int shown, int total);

/* The right button went down this frame (B), from the real mouse or the
 * test script; use this rather than EidosUiFrame.mouse.right_pressed. */
int  eidos_ui_right_click(void);
/* The pointer in canvas pixels (-1 when outside), whether the left button
 * went down or up this frame; returns whether it is held.  For a recipe
 * that follows a drag (the field's stick) rather than a click. */
int  eidos_ui_pointer(int *x, int *y, int *pressed, int *released);

/* The phone's on-screen controller (engine/ui/touchpad.c): available on
 * Android and iOS only (EIDOS_PHONE), on while the player keeps it on (the
 * hint bar's right end; kept in the user folder).  touch_controls gives its
 * controls this frame in window pixels, for the platform to follow the
 * fingers on them: keys the BW_KEY_* a control holds, dpad 1 for the stick
 * (the direction from its middle, the D-pad's keys, diagonals two). */
typedef struct EidosTouchControl { int x, y, w, h; u32 keys; int dpad; } EidosTouchControl;
int  eidos_ui_touchpad_available(void);
int  eidos_ui_touchpad_on(void);
void eidos_ui_touchpad_set(int on);
int  eidos_ui_touch_controls(EidosTouchControl *out, int max);
/* The pointer is held (the left button, a finger, the test script); use
 * this rather than EidosUiFrame.mouse.down, which only sees the mouse. */
int  eidos_ui_held(void);
/* Non-zero when the current/last pointer input came from a touch screen. */
int  eidos_ui_is_touch(void);
/* Non-zero when the "Touch bar size = Large" setting is active. */
int  eidos_ui_touch_bars(void);
/* Whether a screen draws its keys' cursor: not while the mouse is the
 * device in use (it moved or clicked since the last key), so the mouse's
 * highlight and the keys' never show two different things. */
int  eidos_ui_keys_lit(void);
/* The pointer lights what is under it now: not when the keys were used last,
 * nor once a finger has lifted (until the next touch), nor after a drag until
 * the pointer moves.  For a screen that finds what is under the pointer
 * itself rather than by eidos_ui_hit. */
int  eidos_ui_hover_live(void);

/* Frames since the current scene began (0 on its first frame): for a
 * recipe's own small animations (a panel sliding in, a highlight
 * easing). */
u32  eidos_ui_scene_age(void);

/*
 * Keys a recipe means differently from the game (up and down along a
 * column the game lays out as a square): take_keys hides them from the
 * game for as long as the recipe asks, every frame; keys_pressed gives the
 * player's presses this frame of the keys that were taken when they were
 * pressed, so the recipe presses what it means with eidos_ui_press or moves
 * the game's own cursor.  A press of any other key went to the game, which
 * has acted on it already: the press that opened a menu is not one in it.
 */
void eidos_ui_take_keys(u32 mask);
u32  eidos_ui_keys_pressed(void);

/* For a screen that only watches the game's keys: every press this frame,
 * none on the first frame of the screen (`last`: its own, 0 at first). */
u32  eidos_ui_keys_seen(u32 *last);

/*
 * Intents: one recipe asks the next scene to go on with a step (the start
 * menu's party row: open the party list, then pick that Pokemon).  An
 * intent lasts `frames` frames; take_intent returns non-zero once and
 * clears it.
 */
#define EIDOS_UI_INTENT_PARTY_PICK 1   /* arg: the party slot */
void eidos_ui_set_intent(int kind, int arg, u32 frames);
int  eidos_ui_take_intent(int kind, int *arg);

/* The mouse in canvas pixels relative to the drawing origin; 0 (and -1s)
 * when the mouse is outside the window. */
int  eidos_ui_mouse_pos(int *x, int *y);

/* A recipe that takes typing (a name entry) calls this every frame it
 * wants it: the platform then turns the PC keyboard's letters into text
 * (EidosUiFrame.text) instead of game buttons; the arrows still move.  The
 * request lasts one frame. */
void eidos_ui_want_text(int on);
int  eidos_ui_text_wanted(void);

/* A recipe that takes the game's sprites apart from what is behind them
 * (a menu's icons) calls this every frame it wants a screen's OBJ layer
 * alone (EidosUiFrame.objs_rgba): it costs a composition, so the platform
 * makes it only on request.  The request lasts one frame;
 * eidos_ui_objs_wanted returns the screens asked, one bit each. */
void eidos_ui_want_objs(int screen);
int  eidos_ui_objs_wanted(void);

/* A DS screen's picture (EidosUiFrame.screen_rgba), for a recipe that reads
 * it: every read goes through here, so the interface knows which screens a
 * page reads (eidos_ui_screens_read, one bit each, the last frame's). */
extern void eidos_ui_screen_note(int screen) __attribute__((weak));     /* (the tests link recipes without engine/ui/core/) */
int eidos_ui_screens_read(void);
/* The platform's: called before a read, makes the screen's picture now when the last frame left it out. */
void eidos_ui_set_screen_maker(void (*make)(int screen));

static inline const u8 *eidos_ui_screen(const EidosUiFrame *in, int screen)
{
    if (eidos_ui_screen_note != NULL) {
        eidos_ui_screen_note(screen);
    }
    return in->screen_rgba[screen];
}

/* A recipe that composes a screen with its 3D itself (the screens it gets,
 * EidosUiFrame.screen_rgba, hold one placeholder colour where the GPU
 * draws the 3D) calls this every frame it wants the 3D frame at DS size:
 * the CPU rasteriser then also draws it (g3d_hw_frame, at 1x), from the
 * next frame on.  The request lasts one frame. */
void eidos_ui_want_3d(void);
int  eidos_ui_3d_wanted(void);

/* ------------------------------------------------------------------ */
/* Recipes                                                             */
/* ------------------------------------------------------------------ */

typedef struct EidosUiCtx EidosUiCtx;   /* the kit's drawing context       */

/*
 * Play one of the game's sound effects (its sequence number), as the game
 * does for its own cursor.  The interface runs on the frame thread and the
 * game's sound system may only be called from the game's thread, so the
 * sound is queued and played at the start of the game's next frame
 * (eidos_ui_game_frame, called by the port's NitroMain).
 */
void eidos_ui_sound(u32 seq);
/* Crossfade from the last frame's picture to this one's (a recipe whose
 * picture changes at once within its scene: a menu that closes). */
void eidos_ui_crossfade(void);
/* The game's fades show on the world again at once: after a view with no_fade they are left out for a while more. */
void eidos_ui_fades_shown(void);
/* Show the last frame's picture again (a recipe that cannot read the game
 * for a frame keeps what was on screen instead of showing nothing). */
void eidos_ui_hold_canvas(void);
/* The game is fading between two screens of an app and the interface holds
 * the old screen's picture meanwhile. */
int eidos_ui_holding(void);
/* This frame's recipe shows its own change of screen (the Pokedex's doors):
 * no crossfade when the held picture lets go. */
void eidos_ui_own_reveal(void);
/* This frame's recipe draws through the game's fade between two screens of
 * its app (the Pokedex's device opening): its picture is not held. */
void eidos_ui_no_hold(void);
/* A Pokemon's cry, queued like eidos_ui_sound and played on the game's
 * thread at its next frame. */
void eidos_ui_cry(u32 species);
void eidos_ui_game_frame(void);
/* EIDOS_UI_SCRIPT (docs/test-switches.md): a test's steps, run once a game
 * frame.  _draw: this frame must be shown (a picture is about to be taken);
 * _shot: a picture is due now, its name in `name`; _quit: the script ended
 * (1) or failed (2). */
int  eidos_ui_script_draw(void);
int  eidos_ui_script_shot(char *name, int cap);
int  eidos_ui_script_quit(void);
/* Non-zero once the script's `freeze` step ran: the game's steps stop, the
 * interface and the window go on (the theme review app). */
int  eidos_ui_script_frozen(void);
/* Run fn(arg) on the game's thread at the start of its next frame, in the
 * order queued (a recipe that applies a change through the game's own
 * functions: they allocate and draw, so only the game's thread may call
 * them).  Returns 0 when the queue (16 calls) is full.  arg must stay valid
 * until the call runs: pass a value, not a pointer to a stack object. */
int eidos_ui_game_call(void (*fn)(void *arg), void *arg);

typedef struct EidosUiRecipe {
    const char *name;
    /* Non-zero when the game is in this recipe's scene now. */
    int  (*match)(void);
    /* Fill the view and draw the interface into ctx (the canvas). */
    void (*run)(EidosUiCtx *ctx, EidosUiView *view, const EidosUiFrame *in);
    /* Forget the recipe's state (optional). */
    void (*reset)(void);
    /* Non-zero: the canvas scale is the window's height over 270 rounded,
     * not rounded down: a full-screen app drawn for about 240 rows (the
     * PC) keeps the same size against the window at 720p as at 1080p. */
    int round_scale;
} EidosUiRecipe;

/*
 * The recipes, in priority order (the first that matches wins).  Each
 * recipe file exports one group, an array of its recipes in its own
 * priority order (ui_recipes_<name>, ui_recipes_<name>_count); the list of
 * groups is engine/ui/recipes.c.  A recipe file never edits another.
 */
typedef struct EidosUiRecipeGroup {
    const EidosUiRecipe *const *recipes;
    const u32 *count;
} EidosUiRecipeGroup;

extern const EidosUiRecipeGroup eidos_ui_groups[];
extern const u32 eidos_ui_group_count;

/* The battle message's work memory, taken at the first frame (battle/message.c). */
void bt_message_start(void);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_UI_H */
