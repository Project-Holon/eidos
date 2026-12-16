/*
 * engine/ui/ui.c -- the one-screen layout's frame: the scene, its recipe,
 * the hit regions and the mouse (engine/ui/ui.h).
 *
 * Immediate mode
 * --------------
 *
 * A recipe draws its interface every frame and asks for each control's hit
 * region while it draws it (eidos_ui_hit).  The answer comes from this
 * frame's mouse: over the region is a hover; a click is a press that started
 * over the region and ended over it.  Nothing is remembered between frames
 * but the point where the button went down, so a recipe whose controls move
 * (a list that scrolls) never sees a click land on the wrong row.
 *
 * Input to the game
 * -----------------
 *
 * A tap is the input layer's script stylus (sdk/input.h): the game sees the
 * stylus at the position from the next frame, for as many frames as asked.
 * A button is the input layer's injection: ORed into the player's own keys,
 * so the player's keyboard and pad are never disturbed.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ui.h"
#include "kit.h"
#include "popup.h"

int eidos_ui_battle_right_free_y(void);     /* recipe_battle.c */
#include "theme.h"
#include "ui_lang.h"
#include "dsmem.h"
#include "input.h"
#include "textbox.h"
#include "settings.h"
#include "overlay.h"
#include "move_anims.h"

/* The test switches (docs/test-switches.md), each read from the
 * environment once: the environment does not change while the game runs
 * (host/main.c sets its few before the start), and getenv walks all of it
 * at every call, about a hundred calls a frame here.  Keyed by the name's
 * address: every call site passes a string literal. */
static const char *ui_getenv(const char *name)
{
    static struct {
        const char *name;
        const char *value;
    } seen[160];
    static int n_seen;
    static volatile int lock;
    const char *value = NULL;
    int i, found = 0;

    while (__sync_lock_test_and_set(&lock, 1)) {
    }
    for (i = 0; i < n_seen; i++) {
        if (seen[i].name == name) {
            value = seen[i].value;
            found = 1;
            break;
        }
    }
    if (!found) {
        value = getenv(name);
        if (n_seen < (int)(sizeof seen / sizeof seen[0])) {
            seen[n_seen].name = name;
            seen[n_seen].value = value;
            n_seen++;
        }
    }
    __sync_lock_release(&lock);
    return value;
}

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static int g_enabled;
static EidosUiCanvas g_canvas;
static EidosUiCtx g_ctx;
static const char *g_scene = "fallback";
static const EidosUiRecipe *g_last;

/* This frame's mouse, in canvas pixels. */
static int g_mx = -1, g_my = -1, g_down, g_pressed, g_released, g_wheel;
/* The mouse highlights only while it is the device in use: it moved,
 * clicked or scrolled since the last key.  A key hands the highlight back
 * to the keys' cursor, so the two never show different things. */
static int g_mouse_live, g_last_mx = -1, g_last_my = -1;
static int g_down_x = -1, g_down_y = -1;     /* where the button went down */
static int g_down_wx = -1, g_down_wy = -1;   /* ... in window pixels (read_mouse) */
static int g_right;                          /* right button this frame    */
static int g_want_text, g_text_wanted;       /* typing asked this frame    */
static int g_want_objs, g_objs_wanted;       /* OBJ layers asked (bits)    */
static int g_want_3d, g_3d_wanted;           /* the 3D frame at DS size asked */
static u32 g_keys_prev, g_keys_now, g_keys_edge, g_take;   /* the player's keys    */
static u32 g_take_last;             /* the keys the screen took on the frame before */
static u32 g_tap_keys;              /* tapped hints of taken keys: presses of the next frame */
static int g_k = 2;

int eidos_ui_enabled(void)
{
    return g_enabled;
}

extern void g2d_hw_hide_main_bgs(u32 mask) __attribute__((weak));
extern void bw_ui_text_set_own(int on) __attribute__((weak));

void eidos_ui_set_enabled(int on)
{
    if (on != g_enabled) {
        g_enabled = on;
        /* the game draws its own text windows again (engine/ui/textbox.c) */
        if (g2d_hw_hide_main_bgs != NULL) {
            g2d_hw_hide_main_bgs(0);
        }
        if (bw_ui_text_set_own != NULL) {
            bw_ui_text_set_own(0);
        }
        eidos_ui_reset();
        bw_input_set_host_mask(0);      /* every button the game's again */
    }
}

int eidos_ui_scale(int win_w, int win_h)
{
    /* The layouts are made on a canvas of 360 rows (a 1280x720 window at
     * scale 2): the whole scale nearest to the window's height / 360, so a
     * 1920x1080 window (scale 3) and a 2560x1440 one (scale 4) show what
     * 1280x720 shows.  (The largest scale that kept 270 rows drew them a
     * third and a quarter larger than 720p: scales 4 and 5.)
     *
     * The layouts need at least 270 canvas rows (the menu's six buttons,
     * the battle's plates and sheets) and about 360 columns (a 4:3 window's
     * width at that height): a scale that leaves fewer rows is one lower,
     * and a window narrower than 4:3 (a tablet held upright) gets a smaller
     * scale instead of panels cut off at its sides. */
    int k = (2 * win_h + 360) / 720;

    if (k > 1 && win_h / k < 270) {
        k--;
    }
    if (win_w / 360 < k) {
        k = win_w / 360;
    }
    return k < 1 ? 1 : k;
}

const char *eidos_ui_scene_name(void)
{
    return g_scene;
}

static u32 g_data_generation;

u32 eidos_ui_data_generation(void)
{
    return g_data_generation;
}

extern void ui_assets_reset(void) __attribute__((weak));

void eidos_ui_data_changed(void)
{
    g_data_generation++;
    if (ui_assets_reset != NULL) {
        ui_assets_reset();      /* the fonts, the shared archives, the icons and the figures */
    }
}

void eidos_ui_reset(void)
{
    u32 i;

    for (i = 0; i < eidos_ui_group_count; i++) {
        const EidosUiRecipeGroup *g = &eidos_ui_groups[i];
        u32 j;

        for (j = 0; j < *g->count; j++) {
            if (g->recipes[j]->reset != NULL) {
                g->recipes[j]->reset();
            }
        }
    }
    g_last = NULL;
    g_scene = "fallback";
    g_down_x = g_down_y = g_down_wx = g_down_wy = -1;
}

/* ------------------------------------------------------------------ */
/* Actions                                                             */
/* ------------------------------------------------------------------ */

/*
 * The game's own touch / keys mode (GFL UI): after a touch the game hides
 * its key cursor and spends the next key press on showing it again.  The
 * one-screen layout mixes the mouse and the keys freely, so once a tap is
 * over the game goes back to keys mode: the next key moves the cursor from
 * where the tap left it.
 */
extern u8   UI_GetInputMode(void) __attribute__((weak));
extern void UI_SetInputMode(u32 value) __attribute__((weak));
static u32 g_tap_end;

void eidos_ui_tap(int x, int y, u32 frames)
{
    if (x < 0 || y < 0 || x >= BW_TOUCH_WIDTH || y >= BW_TOUCH_HEIGHT) {
        return;
    }
    g_tap_end = bw_input_frame_number() + (frames == 0 ? 1 : frames) + 2;
    (void)bw_input_script_touch(bw_input_frame_number(), x, y,
                                frames == 0 ? 1 : frames);
}

/* A touch dragged from (x0, y0) to (x1, y1) on the lower screen: down at
 * the start, moved there in steps of a frame or two, held and let go, for
 * the game's own drags (the summary's move swap, P_STA_SKILL_HandleTouch,
 * picks a move up once the touch moves more than 8 pixels). */
extern int bw_input_script_untouch(u32 frame);

void eidos_ui_drag(int x0, int y0, int x1, int y1)
{
    u32 f = bw_input_frame_number(), k;
    const u32 steps = 8;

    if (x0 < 0 || y0 < 0 || x0 >= BW_TOUCH_WIDTH || y0 >= BW_TOUCH_HEIGHT ||
        x1 < 0 || y1 < 0 || x1 >= BW_TOUCH_WIDTH || y1 >= BW_TOUCH_HEIGHT) {
        return;
    }
    (void)bw_input_script_touch(f, x0, y0, 0);
    for (k = 1; k <= steps; k++) {
        (void)bw_input_script_touch(f + 2 + k * 2, x0 + (x1 - x0) * (int)k / (int)steps,
                                    y0 + (y1 - y0) * (int)k / (int)steps, 0);
    }
    (void)bw_input_script_untouch(f + 2 + steps * 2 + 4);
    g_tap_end = f + 2 + steps * 2 + 6;
}

static u32 g_b_frame = 0x80000000u;     /* the input frame of the last B (the player's or a recipe's) */

/* The input frame of the last B, the player's or one a recipe pressed (a
 * hint, a right click). */
u32 eidos_ui_b_frame(void)
{
    return g_b_frame;
}

void eidos_ui_press(u32 keys, u32 frames)
{
    if (keys & BW_KEY_B) {
        g_b_frame = bw_input_frame_number();
    }
    (void)bw_input_inject(keys & BW_KEY_GAME, frames == 0 ? 1 : frames);
}

void eidos_ui_hint_press(u32 keys)
{
    u32 mine = keys & (g_take | g_take_last) & BW_KEY_GAME;

    g_tap_keys |= mine;
    if ((keys & ~mine) != 0) {
        eidos_ui_press(keys & ~mine, 2);
    }
}

/* ------------------------------------------------------------------ */
/* Hit regions                                                         */
/* ------------------------------------------------------------------ */

static int inside(EidosUiRect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

/*
 * Touch scrolling: a press held and dragged up or down over a list scrolls
 * it as the wheel does, a step every DRAG_STEP canvas pixels (a row's
 * height, about), the list following the finger; a press on a list's scroll
 * bar puts the list where the finger is on the bar.  The lists all take
 * their scrolling from eidos_ui_wheel, so each gets both.  A press that
 * dragged, or that went down on a bar, is no click when it lifts.
 */
#define DRAG_STEP       16
#define DRAG_STEP_TOUCH 24
#define DRAG_SLOP       6
#define DRAG_SLOP_TOUCH 12
#define SB_MAX          8
#define SB_GRIP         7               /* canvas pixels round a bar a finger takes */

typedef struct ScrollBarSeen {
    EidosUiRect r;                  /* the track, canvas pixels             */
    int first, shown, total;
    int k;                          /* the canvas's scale it was drawn at   */
} ScrollBarSeen;

static int g_wx = -1, g_wy = -1;    /* the pointer in window pixels (read_mouse) */

static ScrollBarSeen g_sb_seen[2][SB_MAX];     /* [0] this frame's, [1] the last frame's */
static int g_sb_n[2];
static int g_sb_press = -1;        /* the bar (of the last frame's) the press went down on */
static int g_sb_to = -1;           /* ... the place last asked for: each frame asks only for the change since,
                                      so a list that takes its steps over several frames (the Bag) does not
                                      overshoot */
static int g_drag_y, g_drag_acc, g_dragged, g_drag_steps, g_drag_dy;
static int g_hover_off, g_hover_mx = -1, g_hover_my = -1;   /* no hover while a drag runs, nor after it lifts
                                                                until the pointer moves (a list whose rows take
                                                                the cursor on hover would follow the finger) */
static int g_touch;                 /* the pointer is a finger: after any lift too (a finger that is up points at
                                       nothing; SDL keeps its last place, which would stay lit) */

void eidos_ui_note_scrollbar(int x, int y, int w, int h, int first, int shown, int total)
{
    ScrollBarSeen *b;

    if (g_sb_n[0] >= SB_MAX || total <= shown || h <= 0) {
        return;
    }
    b = &g_sb_seen[0][g_sb_n[0]++];
    b->r.x = x + g_ctx.ox;
    b->r.y = y + g_ctx.oy;
    b->r.w = w;
    b->r.h = h;
    b->first = first;
    b->shown = shown;
    b->total = total;
    b->k = g_k;
}

/* The bar under the pointer, each in the pixels of the canvas it was drawn
 * on: this runs before the scene chooses its scale, so the pointer's place
 * in this frame's first canvas is not a bar's own (a scene at the DS's
 * scale: a press beside its bar's place at the plain scale was taken for a
 * press on the bar, and was no click). */
static int bar_under(void)
{
    int i;

    for (i = 0; i < g_sb_n[1]; i++) {
        EidosUiRect r = g_sb_seen[1][i].r;
        int k = g_sb_seen[1][i].k > 0 ? g_sb_seen[1][i].k : 1;

        r.x -= SB_GRIP;
        r.w += 2 * SB_GRIP;
        if (g_wx >= 0 && inside(r, g_wx / k, g_wy / k)) {
            return i;
        }
    }
    return -1;
}

/* Once a frame, after the pointer is read: the drag's steps, the bars. */
static void touch_scroll_update(void)
{
    memcpy(g_sb_seen[1], g_sb_seen[0], sizeof g_sb_seen[0]);
    g_sb_n[1] = g_sb_n[0];
    g_sb_n[0] = 0;
    g_drag_steps = 0;
    g_drag_dy = 0;
    if (g_released && (g_dragged || g_sb_press >= 0 || g_touch)) {
        g_hover_off = 1;
        g_hover_mx = g_mx;
        g_hover_my = g_my;
    } else if (g_hover_off && !g_down && (g_mx != g_hover_mx || g_my != g_hover_my)) {
        g_hover_off = 0;
    }
    if (g_pressed && g_my >= 0) {
        g_hover_off = 0;
        g_drag_y = g_my;
        g_drag_acc = 0;
        g_dragged = 0;
        g_sb_press = bar_under();
        g_sb_to = g_sb_press >= 0 ? g_sb_seen[1][g_sb_press].first : -1;
        return;
    }
    if (!g_down || g_my < 0 || g_sb_press >= 0) {
        if (!g_down && !g_released) {
            g_sb_press = -1;
            g_sb_to = -1;
            g_drag_acc = 0;
        }
        return;
    }
    {
        int slop = g_touch ? DRAG_SLOP_TOUCH : DRAG_SLOP;
        int step = g_touch ? DRAG_STEP_TOUCH : DRAG_STEP;

        if (!g_dragged) {
            if (g_my - g_down_y > slop || g_down_y - g_my > slop) {
                g_dragged = 1;
                g_drag_steps = g_my > g_down_y ? 1 : -1;
                g_drag_dy = 0;
                g_drag_acc = 0;
                g_drag_y = g_my;
            }
            return;
        }
        g_drag_dy = g_my - g_drag_y;
        g_drag_acc += g_drag_dy;
        g_drag_y = g_my;
        /* the finger down: the list follows it down, the wheel's "up" */
        while (g_drag_acc >= step) {
            g_drag_steps++;
            g_drag_acc -= step;
        }
        while (g_drag_acc <= -step) {
            g_drag_steps--;
            g_drag_acc += step;
        }
    }
}

int eidos_ui_hit(EidosUiRect r)
{
    int s = 0;

    /* the region in canvas pixels, moved by the drawing origin */
    r.x += g_ctx.ox;
    r.y += g_ctx.oy;
    ui_touchpad_note(r);            /* the phone's controller keeps clear of it in a battle */
    if (inside(r, g_mx, g_my)) {
        if (g_mouse_live && !g_hover_off && !(g_down && (g_dragged || g_sb_press >= 0))) {
            s |= EIDOS_UI_HOVER;
        }
        if (g_released && inside(r, g_down_x, g_down_y) && !g_dragged && g_sb_press < 0) {
            s |= EIDOS_UI_CLICK;
        }
    }
    return s;
}

int eidos_ui_mouse_pos(int *x, int *y)
{
    if (x != NULL) *x = g_mx < 0 ? -1 : g_mx - g_ctx.ox;
    if (y != NULL) *y = g_my < 0 ? -1 : g_my - g_ctx.oy;
    return g_mx >= 0;
}

void eidos_ui_want_text(int on)
{
    if (on) {
        g_want_text = 1;
    }
}

int eidos_ui_text_wanted(void)
{
    return g_text_wanted;
}

void eidos_ui_want_objs(int screen)
{
    if (screen == 0 || screen == 1) {
        g_want_objs |= 1 << screen;
    }
}

static int g_screens_read, g_screens_now;

static void (*g_screen_maker)(int screen);

void eidos_ui_set_screen_maker(void (*make)(int screen))
{
    g_screen_maker = make;
}

void eidos_ui_screen_note(int screen)
{
    if (g_screen_maker != NULL) {
        g_screen_maker(screen & 1);
    }
    g_screens_now |= 1 << (screen & 1);
}

int eidos_ui_screens_read(void)
{
    return g_screens_read;
}

/* EIDOS_UI_SCREEN_LOG=1: each new set of (scene, DS screens read, view) is logged, with the frame it is first seen at. */
static void screens_done(const EidosUiView *view)
{
    static struct { char scene[48]; int key; } seen[256];
    static int n, on = -1;
    int key, i;

    g_screens_read = g_screens_now;
    g_screens_now = 0;
    if (on < 0) {
        on = ui_getenv("EIDOS_UI_SCREEN_LOG") != NULL;
    }
    if (!on || g_scene == NULL) {
        return;
    }
    key = g_screens_read | (view->mode << 2) | ((view->hide_2d != 0) << 5) | ((view->world_screen & 1) << 6)
        | ((view->follow_3d != 0) << 7) | ((view->hold_world != 0) << 8) | ((view->blur != 0) << 9);
    for (i = 0; i < n; i++) {
        if (seen[i].key == key && strncmp(seen[i].scene, g_scene, sizeof seen[i].scene - 1) == 0) {
            return;
        }
    }
    if (n < 256) {
        snprintf(seen[n].scene, sizeof seen[n].scene, "%s", g_scene);
        seen[n++].key = key;
    }
    fprintf(stderr, "eidos: screens: %s reads %s%s%s, mode %d, 2D %s, world on the %s screen%s%s%s (input frame %u)\n", g_scene,
            (g_screens_read & 1) ? "top " : "", (g_screens_read & 2) ? "bottom " : "", g_screens_read == 0 ? "none" : "", view->mode,
            view->hide_2d ? "hidden" : "shown", (view->world_screen & 1) ? "bottom" : "top", view->follow_3d ? ", follows the 3D" : "",
            view->hold_world ? ", held" : "", view->blur ? ", blurred" : "", bw_input_frame_number());
}

int eidos_ui_objs_wanted(void)
{
    return g_objs_wanted;
}

void eidos_ui_want_3d(void)
{
    g_want_3d = 1;
}

int eidos_ui_3d_wanted(void)
{
    return g_3d_wanted;
}

int eidos_ui_keys_lit(void)
{
    return !g_mouse_live;
}

int eidos_ui_hover_live(void)
{
    return g_mouse_live && !g_hover_off;
}

int eidos_ui_is_touch(void)
{
    return g_touch;
}

int eidos_ui_touch_bars(void)
{
    return eidos_settings_get(EIDOS_OPT_TOUCH_BARS) != 0;
}

int eidos_ui_right_click(void)
{
    return g_right;
}

int eidos_ui_pointer(int *x, int *y, int *pressed, int *released)
{
    *x = g_mx;
    *y = g_my;
    *pressed = g_pressed;
    *released = g_released;
    return g_down;
}

int eidos_ui_held(void)
{
    return g_down;
}

int eidos_ui_wheel(EidosUiRect r)
{
    int s = 0;

    r.x += g_ctx.ox;
    r.y += g_ctx.oy;
    if (inside(r, g_mx, g_my)) {
        s += g_wheel;
    }
    if (g_drag_steps != 0 && inside(r, g_down_x, g_down_y)) {
        s += g_drag_steps;
    }
    if (g_sb_press >= 0 && g_down && g_my >= 0) {
        /* the list whose bar the press took (the bar inside it or just
         * right of it, beside its rows): to the place under the finger */
        const ScrollBarSeen *b = &g_sb_seen[1][g_sb_press];

        if (b->r.x >= r.x - 2 && b->r.x <= r.x + r.w + 16 && b->r.y < r.y + r.h && b->r.y + b->r.h > r.y) {
            int th = b->r.h * b->shown / b->total, span = b->r.h - th, to;

            th = th < 8 ? 8 : th;
            span = b->r.h - th;
            to = span > 0 ? (g_my - b->r.y - th / 2) * (b->total - b->shown) / span : 0;
            to = to < 0 ? 0 : (to > b->total - b->shown ? b->total - b->shown : to);
            if (g_sb_to >= 0) {
                s += g_sb_to - to;
                g_sb_to = to;
            }
        }
    }
    return s;
}

int eidos_ui_scroll_px(EidosUiRect r, int row_pitch, int *scroll_px, int max_px)
{
    int active = 0;

    if (scroll_px == NULL || max_px <= 0) {
        if (scroll_px != NULL) {
            *scroll_px = 0;
        }
        return 0;
    }
    r.x += g_ctx.ox;
    r.y += g_ctx.oy;
    if (g_wheel != 0 && inside(r, g_mx, g_my)) {
        *scroll_px -= g_wheel * (row_pitch > 0 ? row_pitch : 16);
    }
    if (g_dragged && g_sb_press < 0 && inside(r, g_down_x, g_down_y)) {
        *scroll_px -= g_drag_dy;
        active = 1;
    }
    if (g_sb_press >= 0 && (g_down || g_pressed) && g_my >= 0) {
        const ScrollBarSeen *b = &g_sb_seen[1][g_sb_press];

        if (b->r.x >= r.x - 2 && b->r.x <= r.x + r.w + 16 &&
            b->r.y < r.y + r.h && b->r.y + b->r.h > r.y) {
            int th = b->total > 0 ? b->r.h * b->shown / b->total : b->r.h;
            int span;

            if (th < 8) {
                th = 8;
            }
            span = b->r.h - th;
            *scroll_px = span > 0 ? (g_my - b->r.y - th / 2) * max_px / span : 0;
            active = 1;
        }
    }
    if (*scroll_px < 0) {
        *scroll_px = 0;
    } else if (*scroll_px > max_px) {
        *scroll_px = max_px;
    }
    return active;
}

/* ------------------------------------------------------------------ */
/* Motion: scene changes and clicks                                    */
/* ------------------------------------------------------------------ */

/*
 * Every change of scene crossfades: the last picture of the old scene
 * fades out over the first frames of the new one while the new one fades
 * in and settles from a few pixels below.  A click leaves a short ring
 * where it landed.  Both are done here, on the finished canvas, so every
 * recipe gets them without drawing anything.
 */
#define FADE_FRAMES   10
#define SLIDE_PIXELS  0
#define RING_FRAMES   10

static u8 *g_prev;               /* the last frame's canvas               */
static int g_prev_w, g_prev_h;
static u8 *g_fade_from;          /* the old scene's last picture          */
static u8 *g_before;             /* the scene before this one, its last
                                    picture: what an app goes back to       */
static int g_before_w, g_before_h;
static int g_before_k;           /* the scale it was drawn at              */
static int g_prev_k;             /* the scale of g_prev                    */
/* The scenes under the one on show, oldest first, each with its last picture
 * at its own size and scale (g_before is the last one's).  An app's own
 * screens (the box's summary and bag) go on top and come off when the app is
 * back: the box then closes to the field, not to the bag it showed last.  The
 * pictures are never resized: a scene drawn at scale 3 and shrunk to another
 * scene's canvas and back lost rows of its letters. */
#define HIST_MAX 6
static struct {
    const void *scene;
    u8 *px;
    int w, h, k;
} g_hist[HIST_MAX];
static int g_nhist;
static const void *g_shown;      /* the last scene a recipe drew          */
static int g_fade_w, g_fade_h, g_fade_left;
static int g_ring_x = -1, g_ring_y, g_ring_age;
static u32 g_scene_frames;       /* frames since the scene began          */

static int g_intent_kind, g_intent_arg;
static u32 g_intent_left;

void eidos_ui_set_intent(int kind, int arg, u32 frames)
{
    g_intent_kind = kind;
    g_intent_arg = arg;
    g_intent_left = frames;
}

int eidos_ui_take_intent(int kind, int *arg)
{
    if (g_intent_left == 0 || g_intent_kind != kind) {
        return 0;
    }
    if (arg != NULL) {
        *arg = g_intent_arg;
    }
    g_intent_left = 0;
    return 1;
}

void eidos_ui_take_keys(u32 mask)
{
    g_take |= mask & BW_KEY_GAME;
}

u32 eidos_ui_keys_pressed(void)
{
    return g_keys_edge;
}

#define GAP_FRAMES 75
/* The game takes its own menu down a frame or two after its state moves
 * on (a YES / NO, a battle's command menu): a view that stops hiding the
 * game's 2D keeps it hidden this many frames more, so that menu does not
 * flash between the recipe's interface and the next picture. */
#define HIDE_TAIL_FRAMES 3
#define KEY_REPEAT_WAIT 16
#define KEY_REPEAT_STEP 4

/*
 * How dark the game has faded the screens (0..16): the master brightness
 * going down, or the darken effect (BLDCNT, BLDY), on either engine.
 */
static int g_lower_only;         /* this frame's view: lower screen alone */

static u32 game_darkness(void)
{
    u32 e, best = 0;
    /* POWCNT1 bit 15: the main engine is on the upper screen */
    u32 lower = (bw_io_read16(0x04000304u) & 0x8000u) ? 1u : 0u;

    for (e = 0; e < 2; e++) {
        u32 base = e == 0 ? 0x04000000u : 0x04001000u;

        if (g_lower_only && e != lower) {
            continue;               /* the upper screen is off on purpose */
        }
        u32 mb = bw_io_read16(base + 0x6Cu), f = 0;

        if (((mb >> 14) & 3u) == 2u) {
            f = mb & 0x1Fu;
        } else if (((bw_io_read16(base + 0x50u) >> 6) & 3u) == 3u) {
            f = bw_io_read16(base + 0x54u) & 0x1Fu;
        }
        if (f > 16u) {
            f = 16u;
        }
        if (f > best) {
            best = f;
        }
    }
    return best;
}

/*
 * An app over the world closes with the game's fade to black, then the
 * field loads.  Once a modal scene starts to fade out, its last picture
 * stands over the blurred world until the next scene is up, which then
 * crossfades from it: the window never goes empty in between.
 */
static int g_leaving;
/* An app that closes may open the next at once (the party list, the
 * summary to forget a move, the list again): for the first frames of a
 * close its own last picture stays, and the scene it goes back to (the
 * menu) shows only once that long has passed with no new app. */
static u32 g_leave_frame;
static int g_before_shown;          /* the scene before is on show */
#define LEAVE_OWN_FRAMES 30u

static void fade_start(void);
void eidos_ui_hold_canvas(void);
static void app_state(u32 *ov, u32 *seq, u32 *child_ov, u32 *child_seq);

/* The overlay of the game's top process while the world is on show with no
 * app over it (the field's): when the top process is that one again after
 * an app closed, no other app is opening. */
static u32 g_world_ov = 0xFFFFFFFFu;

static int back_in_world(void)
{
    u32 ov, sq, cov, csq;

    app_state(&ov, &sq, &cov, &csq);
    return g_world_ov != 0xFFFFFFFFu && ov == g_world_ov && cov == 0xFFFFFFFFu;
}

/* While an app closes: its own last picture for the first frames, then the
 * scene it goes back to (crossfading to it once).  Returns whether the
 * scene before is the one on show. */
static int before_due(void)
{
    return (bw_input_frame_number() - g_leave_frame >= LEAVE_OWN_FRAMES || back_in_world()) && g_before != NULL;
}

static int leave_picture(EidosUiView *view)
{
    if (before_due() && g_before_w == g_canvas.w && g_before_h == g_canvas.h) {
        if (!g_before_shown) {
            g_before_shown = 1;
            fade_start();
        }
        memcpy(g_canvas.rgba, g_before, (size_t)g_canvas.w * (size_t)g_canvas.h * 4);
        view->blur = 0;
        return 1;
    }
    eidos_ui_hold_canvas();
    view->blur = 1;
    return 0;
}
static u32 g_dark_prev;
static int g_fade_rising;        /* the game's fader is on its way to black (between two of its levels too) */
static int g_holding;            /* an app's picture held through its fade */
extern int FADE_IsActive(void) __attribute__((weak));

static void fade_start(void);

void eidos_ui_crossfade(void)
{
    fade_start();
}

static int g_own_reveal;         /* the recipe draws its own reveal */

void eidos_ui_own_reveal(void)
{
    g_own_reveal = 1;
}

static int g_no_hold;            /* the recipe draws through the game's fade */

void eidos_ui_no_hold(void)
{
    g_no_hold = 1;
}

int eidos_ui_holding(void)
{
    return g_holding;
}

void eidos_ui_hold_canvas(void)
{
    if (g_prev != NULL && g_prev_w == g_canvas.w && g_prev_h == g_canvas.h) {
        memcpy(g_canvas.rgba, g_prev, (size_t)g_prev_w * (size_t)g_prev_h * 4);
    }
}

/* The app on top of the game system's proc stack is ending (Proc.seq 3,
 * PROCSYS_StepProc's end step): it is closing, not changing screens inside
 * itself (the Pokedex's splash to its list fades the same way). */
extern u8 *bw_dsref__GameSystemGlobal __attribute__((weak));

static int app_ending(void)
{
    const u8 *gs, *ps, *cur;

    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL) {
        return 0;
    }
    gs = (const u8 *)(uintptr_t)*(const u32 *)bw_dsref__GameSystemGlobal;
    ps = gs != NULL ? (const u8 *)(uintptr_t)*(const u32 *)(gs + 0x08) : NULL;
    cur = ps != NULL ? (const u8 *)(uintptr_t)*(const u32 *)(ps + 0x08) : NULL;
    return cur != NULL && *(const u32 *)(cur + 0x08) == 3u;
}

/* For the log: the top proc's overlay and step, and its child's. */
static void app_state(u32 *ov, u32 *seq, u32 *child_ov, u32 *child_seq)
{
    const u8 *gs, *ps, *cur, *nx;

    *ov = *seq = *child_ov = *child_seq = 0xFFFFFFFFu;
    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL) {
        return;
    }
    gs = (const u8 *)(uintptr_t)*(const u32 *)bw_dsref__GameSystemGlobal;
    ps = gs != NULL ? (const u8 *)(uintptr_t)*(const u32 *)(gs + 0x08) : NULL;
    cur = ps != NULL ? (const u8 *)(uintptr_t)*(const u32 *)(ps + 0x08) : NULL;
    if (cur == NULL) {
        return;
    }
    *ov = *(const u32 *)(cur + 0x04);
    *seq = *(const u32 *)(cur + 0x08);
    nx = (const u8 *)(uintptr_t)*(const u32 *)(cur + 0x1C);
    if (nx != NULL) {
        *child_ov = *(const u32 *)(nx + 0x04);
        *child_seq = *(const u32 *)(nx + 0x08);
    }
}

/* A screen with no one-screen version (the window shows the game's two
 * screens): named in the log once a run, by the overlay of the process on
 * top and of its child, so a player's log says which screen it was (#50:
 * the party list in a mode no recipe took, found only by a report). */
#define FALLBACK_NOTE_FRAMES 180    /* three seconds of the two screens: a screen, not a load between two */

static u32 g_fallback_run;          /* frames in a row the two screens have shown */

static void fallback_note(void)
{
    static u8 seen[2][64];          /* overlays 0..511, the top process's and its child's */
    u32 ov, seq, cov, cseq;

    if (!eidos_ui_enabled() || ++g_fallback_run != FALLBACK_NOTE_FRAMES) {
        return;
    }
    app_state(&ov, &seq, &cov, &cseq);
    if (ov >= 512u || (cov != 0xFFFFFFFFu && cov >= 512u)) {
        return;
    }
    if ((seen[0][ov >> 3] & (1u << (ov & 7u))) != 0
        && (cov == 0xFFFFFFFFu || (seen[1][cov >> 3] & (1u << (cov & 7u))) != 0)) {
        return;
    }
    seen[0][ov >> 3] |= (u8)(1u << (ov & 7u));
    if (cov != 0xFFFFFFFFu) {
        seen[1][cov >> 3] |= (u8)(1u << (cov & 7u));
        fprintf(stderr, "eidos: one screen: no screen for overlay %u (step %u) under overlay %u: the two screens show\n",
                (unsigned)cov, (unsigned)cseq, (unsigned)ov);
    } else {
        fprintf(stderr, "eidos: one screen: no screen for overlay %u (step %u): the two screens show\n",
                (unsigned)ov, (unsigned)seq);
    }
}

/* An app closes with the game's wipe (WIPE_SYS_Start: a fade out of about
 * 18 frames) and its process ends only after it.  B, then a wipe running
 * within a few frames, is the app closing: the interface does not wait for
 * the process's end.  g_leave_guess: the frame that was taken as a close,
 * until the process's end confirms it. */
extern int WIPE_SYS_EndCheck(void) __attribute__((weak));
static u32 g_leave_guess;

static void leave_check(EidosUiView *view)
{
    u32 dark;

    g_lower_only = view->lower_only;
    dark = game_darkness();
    if (!g_leaving && !view->blur && view->mode == EIDOS_VIEW_WORLD && !view->hold_world) {
        /* the world with no app over it: its process is the one to know */
        u32 ov, sq, cov, csq;

        app_state(&ov, &sq, &cov, &csq);
        if (cov == 0xFFFFFFFFu && sq == 2u) {
            g_world_ov = ov;
        }
    }

    {
        /* the world's own screen (the main engine) only: a scene change
         * fades the bottom screen alone */
        u32 mb = bw_io_read16(0x0400006Cu), f = 0;

        if (((mb >> 14) & 3u) == 2u) {
            f = mb & 0x1Fu;
        } else if (((bw_io_read16(0x04000050u) >> 6) & 3u) == 3u) {
            f = bw_io_read16(0x04000054u) & 0x1Fu;
        }
        view->dark = (int)(f > 16u ? 16u : f);
    }
    if (ui_getenv("EIDOS_UI_DARK_LOG") != NULL) {
        u32 ov, sq, cov, csq;

        app_state(&ov, &sq, &cov, &csq);
        fprintf(stderr, "eidos: ui %u %s dark %u blur %d leaving %d proc %d/%d child %d/%d wipe %d\n",
                (unsigned)bw_input_frame_number(), g_scene, (unsigned)dark, view->blur,
                g_leaving, (int)ov, (int)sq, (int)cov, (int)csq,
                WIPE_SYS_EndCheck != NULL ? !WIPE_SYS_EndCheck() : -1);
    }
    {
        /* B, then the game's wipe on a screen that has been up for a while
         * (not its opening wipe): the app is closing.  The scene before
         * comes back at once: B goes back to it. */
        u32 now = bw_input_frame_number();

        if (view->blur && !g_leaving && g_before != NULL && now - g_b_frame < 60u && g_scene_frames > 30
            && WIPE_SYS_EndCheck != NULL && WIPE_SYS_EndCheck() == 0) {
            g_leaving = 1;
            g_leave_frame = now - LEAVE_OWN_FRAMES;
            g_before_shown = 0;
            g_leave_guess = now == 0u ? 1u : now;
        }
        if (g_leaving && g_leave_guess != 0u) {
            if (app_ending() || back_in_world()) {
                g_leave_guess = 0;          /* it did close */
            } else if (now - g_leave_guess > 90u) {
                g_leave_guess = 0;          /* it did not: back to the app */
                g_leaving = 0;
                fade_start();
            }
        } else if (!g_leaving) {
            g_leave_guess = 0;
        }
    }

    /* The game's fader (FADE_Start) can take several frames for one level of darkness (the nickname
     * question's end: a level every third frame).  Between two levels the darkness stands still, yet the
     * fade to black goes on: it counts as going out from its first rise until the fader stops or the
     * darkness falls.  (Read by the rises alone, such a fade held the picture on each rise and let it go
     * the frame after with a crossfade from the held one: a moving Pokemon showed as pale copies of
     * itself for the length of the fade.) */
    {
        /* (the game's two faders: FADE_Start's, and the wipe system's, WIPE_SYS_Start: the Pokedex's pages) */
        const int fading = (FADE_IsActive != NULL && FADE_IsActive()) || (WIPE_SYS_EndCheck != NULL && !WIPE_SYS_EndCheck());

        if (dark > g_dark_prev) {
            g_fade_rising = 1;
        } else if (dark < g_dark_prev || !fading) {
            g_fade_rising = 0;
        }
    }
    int fading_out = dark > g_dark_prev || dark >= 16u || g_fade_rising;

    if (ui_getenv("EIDOS_UI_FADE_LOG") != NULL && (dark != 0u || g_dark_prev != 0u || g_holding || g_leaving || g_fade_left > 0)) {
        fprintf(stderr, "eidos: ui fade: frame %u scene %s dark %u (before %u) holding %d leaving %d ending %d fade left %d"
                " canvas %dx%d k %d, last %dx%d k %d, before %dx%d k %d\n",
                (unsigned)bw_input_frame_number(), g_scene != NULL ? g_scene : "-", (unsigned)dark, (unsigned)g_dark_prev, g_holding,
                g_leaving, app_ending(), g_fade_left, g_canvas.w, g_canvas.h, g_k, g_prev_w, g_prev_h, g_prev_k,
                g_before_w, g_before_h, g_before_k);
    }
    if (view->blur && !g_leaving && app_ending()) {
        g_leaving = 1;
        g_leave_frame = bw_input_frame_number();
        g_before_shown = 0;
    } else if (g_leaving && dark < g_dark_prev && !app_ending()) {
        g_leaving = 0;                  /* it fades back in: the same app */
        fade_start();
    }
    g_dark_prev = dark;
    /* (A still picture is held while the game fades or loads; the game keeps
     * its own speed through that wait: run faster, its music ran faster too.) */
    if (g_leaving) {
        /* the modal's last picture stays, over the blurred world, until the
         * next scene is up and crossfades from it: no empty frames while
         * the game fades and loads */
        /* the scene the app goes back to (the menu), over the world as it
         * was, once no next app has opened (leave_picture) */
        (void)leave_picture(view);
        g_take = 0;
        view->hide_2d = 1;
        view->no_fade = 1;
        view->hold_world = 1;
    } else if (view->blur) {
        /* an app between two of its own screens: the game fades to black
         * and back; its last picture stays instead, and the next screen
         * crossfades from it, so the window never goes dark */
        if (fading_out && g_scene_frames > 0 && !g_no_hold) {
            eidos_ui_hold_canvas();
            g_holding = 1;
        } else if (g_holding) {
            g_holding = 0;
            if (!g_own_reveal) {
                fade_start();
            }
        }
    } else if (!view->no_fade && !view->own_fade) {
        /* The interface fades with the game: a screen that leaves with a
         * fade to black (the title, a menu, a battle) takes the interface
         * down with it instead of dropping it at the end.  Over the world
         * the world's own screen counts. */
        u32 d = view->mode == EIDOS_VIEW_WORLD ? (u32)view->dark : (dark > 16u ? 16u : dark);

        if (d > 0u) {
            u8 *p = g_canvas.rgba, *end = p + (size_t)g_canvas.w * (size_t)g_canvas.h * 4;
            u32 k = 16u - d;

            for (; p < end; p += 4) {
                u32 v;

                /* (most of the canvas is empty, 0 in all four bytes, and
                 * stays 0: those pixels are passed over) */
                memcpy(&v, p, 4);
                if (v == 0u) {
                    continue;
                }
                p[0] = (u8)(p[0] * k / 16u);
                p[1] = (u8)(p[1] * k / 16u);
                p[2] = (u8)(p[2] * k / 16u);
            }
        }
    }
}

extern void GFL_USE_PlaySeDefaultVolume(u32 seqNo) __attribute__((weak));

static u32 g_sound[4];
static volatile int g_sound_n;

void eidos_ui_sound(u32 seq)
{
    if (g_sound_n < 4) {
        g_sound[g_sound_n] = seq;
        g_sound_n++;
    }
}

static volatile u32 g_cry;              /* a species whose cry is queued */
extern u32 PM_VOICE_Play(u32 species, u32 form, u32 pan, u32 dual, u32 volumeBiasB,
                         u32 frequencyOffsetB, u32 reverse, void **recordedVoice)
    __attribute__((weak));

void eidos_ui_cry(u32 species)
{
    g_cry = species;
}

/* The spot editor's Preview in game (and tests): EIDOS_DEBUG_PARTY="species,species,..." and
 * EIDOS_DEBUG_LEVEL replace the party's members, once the field runs, with
 * fresh Pokemon of those species (the player's own trainer ID), on the
 * game's thread through the game's own functions.  A member may name its
 * own level and its experience: "species:level" or "species:level:-N",
 * N experience points short of the next level (-1: the next point levels
 * it up).  Members past the party's count are added.
 * EIDOS_DEBUG_ITEMS="item:count,..." puts items in the bag. */
extern void *GAME_DATA_GetMyParty(const void *gd) __attribute__((weak));
extern void *GAME_DATA_GetMyStatus(void *gd) __attribute__((weak));
extern u32 MYSTATUS_GetId(const void *ms) __attribute__((weak));
extern u32 POKEPARTY_GetCount(const void *party) __attribute__((weak));
extern void *POKEPARTY_GetMember(void *party, u32 pos) __attribute__((weak));
extern void POKE_TOOL_SetupPartyParam(void *pp, u16 species, u16 level, u64 otId) __attribute__((weak));
extern void POKE_TOOL_SetupPartyParamEx(void *pp, u16 species, u16 level, u64 otId, u32 ivs, u64 personality)
    __attribute__((weak));
extern u8 *bw_dsref__GameSystemGlobal __attribute__((weak));

/* A debug Pokemon set up as the game's POKE_TOOL_SetupPartyParam does it,
 * shiny when `shiny` (a trailing "s": "493.17s", "386s"): its personality's two
 * halves and the trainer id's two halves xor to below 8 (arm9 poke_tool.c,
 * POKE_TOOL_IsShinyOtIdPersonality). */
static void debug_setup_mon(void *pp, u16 species, u16 level, u32 otId, int shiny)
{
    u32 lo = (0x2B5Du * (u32)species + level) & 0xFFFFu;

    if (shiny && POKE_TOOL_SetupPartyParamEx != NULL) {
        u32 hi = lo ^ (otId >> 16) ^ (otId & 0xFFFFu);

        POKE_TOOL_SetupPartyParamEx(pp, species, level, otId, 0xFFFFFFFFu, (u64)(hi << 16 | lo));
        return;
    }
    POKE_TOOL_SetupPartyParam(pp, species, level, otId);
}
extern void POKE_TOOL_SetMoveSlot(void *pp, u16 move, u32 slot) __attribute__((weak));
extern void MISC_SetBadge(void *misc, u32 bit) __attribute__((weak));
extern void *GAME_DATA_GetMiscSave(void *gd) __attribute__((weak));
extern void *GAME_DATA_GetEventWork(const void *gd) __attribute__((weak));
extern void ZONEDATA_SetEventFlag(void *ev, int flagId) __attribute__((weak));
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level) __attribute__((weak));
extern void POKE_TOOL_SetPartyValue(void *pp, u32 paramId, uintptr_t value) __attribute__((weak));
extern uintptr_t POKE_TOOL_GetPartyValue(void *pp, u32 paramId, uintptr_t arg) __attribute__((weak));
extern u32 POKE_TOOL_ChangeForm(void *pp, u32 form) __attribute__((weak));
extern u32 POKE_TOOL_GetPlateTypeForwarder(u32 item) __attribute__((weak));
extern u32 POKE_TOOL_GetBoxParamIndex(u32 item) __attribute__((weak));
extern void POKE_TOOL_CalcParam(void *pp) __attribute__((weak));
extern void POKE_TOOL_SetMoveSlot(void *pp, u16 move, u32 slot) __attribute__((weak));
extern void *POKE_TOOL_Create(u16 species, u16 level, u64 otId, u16 heapId) __attribute__((weak));
extern u32 POKEPARTY_Add(void *party, const void *member) __attribute__((weak));
extern u32 POKEPARTY_RemoveMember(void *party, s32 pos) __attribute__((weak));
extern void *GAME_DATA_GetMyItem(const void *gd) __attribute__((weak));
extern void GAME_DATA_SetSubscreenType(void *gd, u32 type) __attribute__((weak));
extern void *BLOCK20_SAVEDATA_GetBlockFromSys(void *gd) __attribute__((weak));
extern void CGEAR_SAVE_SetObtained(void *cgearSave, u8 value) __attribute__((weak));
extern u32 MYITEM_SAVEDATA_AddItem(void *bag, u16 itemId, u16 quantity, u16 heapId) __attribute__((weak));
#define DEBUG_PARAM_EXP 0x08u           /* POKE_TOOL_PARAM_EXP                  */
#define DEBUG_PARAM_FORM 0x6Fu          /* the form                             */
#define DEBUG_FIELD_HEAP 0x15u          /* the field's heap                     */

/* How many whiteouts the run has seen (sdk/mod_event_battle.c). */
extern u32 bw_debug_whiteouts __attribute__((weak));

/* The party's size while the field runs; -1 before. */
static int debug_party_count(void)
{
    u8 *gs, *gd;
    void *party;

    if (&bw_dsref__GameSystemGlobal == NULL || GAME_DATA_GetMyParty == NULL || POKEPARTY_GetCount == NULL) {
        return -1;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || (gd = *(u8 **)(gs + 0x1C)) == NULL ||
        (party = GAME_DATA_GetMyParty(gd)) == NULL) {
        return -1;
    }
    return (int)POKEPARTY_GetCount(party);
}

/* EIDOS_DEBUG_WHEN (the party, the battle) and EIDOS_DEBUG_MOVE_WHEN (the
 * moves) hold a test switch until the game is there, instead of a frame
 * count: "party:N" the party has N members or more (the starter came:
 * party:1), "whiteout" a whiteout has happened, in battle or in the field,
 * "whiteout:N" N frames have passed since the first one, "whiteout-done"
 * the whiteout's own script (the blackout, the nurse's or the mother's
 * heal) has ended and the field runs with no event (A pressed after that
 * would talk to the nurse again), "field:N" N frames have passed since the
 * field first ran (past its fade-in, when the player can move: field:200).
 * Without the variable the switch is open. */
extern void *GAMESYSTEM_GetEvent(const void *gsys) __attribute__((weak));
static int debug_when(const char *env)
{
    static u32 whiteout_frame, field_frame, busy_frame;
    const char *w = ui_getenv(env);    /* (each caller names a literal) */
    unsigned n = 0;
    u32 now = bw_input_frame_number();
    int field = debug_party_count() >= 0;

    if (&bw_debug_whiteouts != NULL && bw_debug_whiteouts > 0u && whiteout_frame == 0u) {
        whiteout_frame = now == 0u ? 1u : now;
    }
    if (field_frame == 0u && field) {
        field_frame = now == 0u ? 1u : now;
    }
    if (!field || (GAMESYSTEM_GetEvent != NULL && &bw_dsref__GameSystemGlobal != NULL &&
                   GAMESYSTEM_GetEvent(*(void **)bw_dsref__GameSystemGlobal) != NULL)) {
        busy_frame = now;               /* no field yet, or an event runs */
    }
    if (w == NULL || *w == '\0') {
        return 1;
    }
    if (strcmp(w, "whiteout-done") == 0) {
        return whiteout_frame != 0u && busy_frame > whiteout_frame && now > busy_frame;
    }
    if (strncmp(w, "field", 5) == 0) {
        (void)sscanf(w, "field:%u", &n);
        return field_frame != 0u && now >= field_frame + n;
    }
    if (sscanf(w, "party:%u", &n) == 1) {
        return debug_party_count() >= (int)n;
    }
    if (strncmp(w, "whiteout", 8) == 0) {
        (void)sscanf(w, "whiteout:%u", &n);
        return whiteout_frame != 0u && now >= whiteout_frame + n;
    }
    {
        /* "zone:Z:N": N frames after the player first stood in zone Z with
         * no event running (the Colosseum of a link battle: zone:150:30) */
        static u32 zone_frame;
        unsigned z = 0;

        if (sscanf(w, "zone:%u:%u", &z, &n) == 2) {
            if (zone_frame == 0u && field && now > busy_frame && &bw_dsref__GameSystemGlobal != NULL) {
                const u8 *gs = *(const u8 *const *)bw_dsref__GameSystemGlobal;
                const u8 *gd = gs != NULL ? *(const u8 *const *)(gs + 0x1C) : NULL;
                /* GameData's player work 0 (arm9/game_data.c): the zone id first */
                const u8 *pw = gd != NULL ? gd + 4 + 4 * 0x44 : NULL;

                if (pw != NULL && (unsigned)(pw[0] | (pw[1] << 8)) == z) {
                    zone_frame = now;
                }
            }
            return zone_frame != 0u && now >= zone_frame + n;
        }
    }
    return 0;
}

/* EIDOS_DEBUG_A_UNTIL (a condition as EIDOS_DEBUG_WHEN's): A pressed every
 * 20 frames from EIDOS_DEBUG_A_FROM (a frame, default 0) until the
 * condition opens, through the battles and the texts of a scripted run. */
static void debug_a_until(u32 frame)
{
    const char *from = ui_getenv("EIDOS_DEBUG_A_FROM");

    if (ui_getenv("EIDOS_DEBUG_A_UNTIL") == NULL || (from != NULL && frame < (u32)strtoul(from, NULL, 10))) {
        return;
    }
    if (!debug_when("EIDOS_DEBUG_A_UNTIL") && frame % 20u == 0u) {
        eidos_ui_press(BW_KEY_A, 2);
    }
}

/* Tests: EIDOS_DEBUG_HELD="item,item,...": what the party's members hold, in
 * the party's order (0: as it is), set once the field runs (after
 * EIDOS_DEBUG_PARTY's party, which is made first).  POKE_TOOL_PARAM 6 is the
 * held item. */
static void debug_held(void)
{
    static int done;
    const char *list = ui_getenv("EIDOS_DEBUG_HELD");
    u8 *gs, *gd;
    void *party;
    u32 n, i;

    if (done || list == NULL || &bw_dsref__GameSystemGlobal == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_SetPartyValue == NULL || POKEPARTY_GetMember == NULL || POKEPARTY_GetCount == NULL
        || !debug_when("EIDOS_DEBUG_WHEN")) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL) {
        return;                         /* the field is not running yet    */
    }
    gd = *(u8 **)(gs + 0x1C);
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    done = 1;
    n = POKEPARTY_GetCount(party);
    for (i = 0; i < n && *list != '\0'; i++) {
        u32 item = (u32)strtoul(list, (char **)&list, 10);

        if (item != 0u) {
            void *mon = POKEPARTY_GetMember(party, i);
            u32 species;

            POKE_TOOL_SetPartyValue(mon, 6u, (uintptr_t)item);
            /* the form the item gives, as the party menu's give does
             * (ov091 PLIST_MENU_ApplyArceusPlateForm, _ApplyGenesectDriveForm) */
            species = POKE_TOOL_GetPartyValue != NULL ? (u32)POKE_TOOL_GetPartyValue(mon, 5u, 0) : 0u;
            if (POKE_TOOL_ChangeForm != NULL && species == 493u && POKE_TOOL_GetPlateTypeForwarder != NULL) {
                (void)POKE_TOOL_ChangeForm(mon, POKE_TOOL_GetPlateTypeForwarder(item));
            } else if (POKE_TOOL_ChangeForm != NULL && species == 649u && POKE_TOOL_GetBoxParamIndex != NULL) {
                (void)POKE_TOOL_ChangeForm(mon, POKE_TOOL_GetBoxParamIndex(item));
            }
            if (species == 493u || species == 649u) {
                fprintf(stderr, "eidos: debug held: member %u species %u item %u form %u\n", (unsigned)i,
                        (unsigned)species, (unsigned)item, (unsigned)POKE_TOOL_GetPartyValue(mon, 0x6Fu, 0));
            }
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
    fprintf(stderr, "eidos: debug held items\n");
}

static void debug_party(void)
{
    static int done;
    const char *list = ui_getenv("EIDOS_DEBUG_PARTY");
    u8 *gs, *gd;
    void *party;
    u32 n, i, id;
    u16 lv;

    if (list == NULL && (ui_getenv("EIDOS_DEBUG_ITEMS") != NULL || ui_getenv("EIDOS_DEBUG_PARTY_COUNT") != NULL
                         || ui_getenv("EIDOS_DEBUG_PROPS") != NULL || ui_getenv("EIDOS_DEBUG_DEX_NATIONAL") != NULL
                         || ui_getenv("EIDOS_DEBUG_DEX_AT") != NULL || ui_getenv("EIDOS_DEBUG_PARTY_FORM") != NULL)) {
        list = "";                      /* items or the count alone */
    }
    if (done || list == NULL || &bw_dsref__GameSystemGlobal == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_SetupPartyParam == NULL || POKEPARTY_GetMember == NULL || !debug_when("EIDOS_DEBUG_WHEN")) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL) {
        return;                         /* the field is not running yet    */
    }
    gd = *(u8 **)(gs + 0x1C);
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    done = 1;
    id = GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetId != NULL ? MYSTATUS_GetId(GAME_DATA_GetMyStatus(gd)) : 0;
    lv = (u16)(ui_getenv("EIDOS_DEBUG_LEVEL") ? atoi(ui_getenv("EIDOS_DEBUG_LEVEL")) : 50);
    n = POKEPARTY_GetCount(party);
    for (i = 0; i < 6 && *list != '\0'; i++) {
        u16 sp = (u16)strtoul(list, (char **)&list, 10), mlv = lv;
        long short_by = 0;
        u32 form = 0;
        int shiny = 0;
        void *pp;

        if (*list == '.') {
            form = (u32)strtoul(list + 1, (char **)&list, 10);     /* "species.form" */
        }
        if (*list == 's') {
            shiny = 1;                                              /* "species[.form]s" */
            list++;
        }
        if (*list == ':') {
            mlv = (u16)strtoul(list + 1, (char **)&list, 10);
            if (*list == ':') {
                short_by = -strtol(list + 1, (char **)&list, 10);   /* "-N" */
            }
        }
        if (sp != 0) {
            if (i >= n) {
                if (POKE_TOOL_Create == NULL || POKEPARTY_Add == NULL) {
                    break;
                }
                (void)POKEPARTY_Add(party, POKE_TOOL_Create(sp, mlv, id, DEBUG_FIELD_HEAP));
                n = POKEPARTY_GetCount(party);
            }
            pp = POKEPARTY_GetMember(party, i);
            debug_setup_mon(pp, sp, mlv, id, shiny);
            if (form != 0 && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_FORM, (uintptr_t)form);
                POKE_TOOL_CalcParam(pp);
            }
            if (short_by > 0 && POKE_TOOL_GetExpForLevel != NULL && POKE_TOOL_SetPartyValue != NULL
                && POKE_TOOL_CalcParam != NULL && mlv < 100) {
                u32 next = POKE_TOOL_GetExpForLevel(sp, 0, (u16)(mlv + 1));

                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_EXP, (uintptr_t)(next - (u32)short_by));
                POKE_TOOL_CalcParam(pp);
            }
            fprintf(stderr, "eidos: debug party slot %u = species %u lv %u%s\n", (unsigned)i, (unsigned)sp,
                    (unsigned)mlv, short_by > 0 ? " (short of the next level)" : "");
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
    /* EIDOS_DEBUG_PARTY_FORM="slot.form,...": the party member in that slot
     * (the same Pokemon) changes to that form, as a form change does */
    if (ui_getenv("EIDOS_DEBUG_PARTY_FORM") != NULL && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_PARTY_FORM");

        while (*m >= '0' && *m <= '9') {
            u32 slot = (u32)strtoul(m, (char **)&m, 10), form = 0;

            if (*m == '.') {
                form = (u32)strtoul(m + 1, (char **)&m, 10);
            }
            if (slot < POKEPARTY_GetCount(party)) {
                void *pp = POKEPARTY_GetMember(party, slot);

                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_FORM, (uintptr_t)form);
                POKE_TOOL_CalcParam(pp);
                fprintf(stderr, "eidos: debug party slot %u to form %u\n", (unsigned)slot, (unsigned)form);
            }
            while (*m == ',' || *m == ' ') {
                m++;
            }
        }
    }
    /* EIDOS_DEBUG_PARTY_COUNT=N: the party keeps its first N members (a
     * one-Pokemon party for the whiteout tests: A alone cannot pick the
     * next Pokemon after a faint) */
    if (ui_getenv("EIDOS_DEBUG_PARTY_COUNT") != NULL && POKEPARTY_RemoveMember != NULL && POKEPARTY_GetCount != NULL) {
        u32 keep = (u32)strtoul(ui_getenv("EIDOS_DEBUG_PARTY_COUNT"), NULL, 10);

        while (keep >= 1u && POKEPARTY_GetCount(party) > keep) {
            (void)POKEPARTY_RemoveMember(party, (s32)POKEPARTY_GetCount(party) - 1);
        }
        fprintf(stderr, "eidos: debug party: %u member(s)\n", (unsigned)POKEPARTY_GetCount(party));
    }
    /* EIDOS_DEBUG_MOVES="move,move,move,move": the first member's moves,
     * slot by slot (0 keeps a slot's move), each with its full PP.  (The
     * "member:move:slot,..." form is read below.) */
    if (ui_getenv("EIDOS_DEBUG_MOVES") != NULL && strchr(ui_getenv("EIDOS_DEBUG_MOVES"), ':') == NULL &&
        POKE_TOOL_SetMoveSlot != NULL && POKEPARTY_GetCount(party) > 0) {
        const char *m = ui_getenv("EIDOS_DEBUG_MOVES");
        u32 slot;

        for (slot = 0; slot < 4 && *m != '\0'; slot++) {
            u32 move = (u32)strtoul(m, (char **)&m, 10);

            if (move != 0u) {
                POKE_TOOL_SetMoveSlot(POKEPARTY_GetMember(party, 0), (u16)move, slot);
                fprintf(stderr, "eidos: debug move slot %u = move %u\n", (unsigned)slot, (unsigned)move);
            }
            while (*m == ',' || *m == ' ') {
                m++;
            }
        }
    }
    /* EIDOS_DEBUG_ITEMS="item:count,...": into the bag */
    if (ui_getenv("EIDOS_DEBUG_ITEMS") != NULL && GAME_DATA_GetMyItem != NULL && MYITEM_SAVEDATA_AddItem != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_ITEMS");
        unsigned item, count;
        int used;

        while (sscanf(m, "%u:%u%n", &item, &count, &used) == 2) {
            u32 ok = MYITEM_SAVEDATA_AddItem(GAME_DATA_GetMyItem(gd), (u16)item, (u16)count, DEBUG_FIELD_HEAP);

            fprintf(stderr, "eidos: debug item %u x%u %s\n", item, count, ok ? "added" : "refused");
            m += used;
            if (*m != ',') break;
            m++;
        }
    }
    /* EIDOS_DEBUG_PROPS=N: the first N Musical props owned (of 100) */
    if (ui_getenv("EIDOS_DEBUG_PROPS") != NULL) {
        extern void *GAME_DATA_GetSaveControl(void *gd) __attribute__((weak));
        extern void *MUSICAL_SAVE_GetFromSave(void *save) __attribute__((weak));
        extern void MUSICAL_SAVE_AddProp(void *musical, u32 prop) __attribute__((weak));

        if (GAME_DATA_GetSaveControl != NULL && MUSICAL_SAVE_GetFromSave != NULL && MUSICAL_SAVE_AddProp != NULL) {
            void *ms = MUSICAL_SAVE_GetFromSave(GAME_DATA_GetSaveControl(gd));
            int nprops = atoi(ui_getenv("EIDOS_DEBUG_PROPS")), k;

            for (k = 0; ms != NULL && k < nprops && k < 100; k++) {
                MUSICAL_SAVE_AddProp(ms, (u32)k);
            }
            fprintf(stderr, "eidos: debug props: the first %d owned\n", nprops);
        }
    }
    /* EIDOS_DEBUG_DEX_NATIONAL=1: the National Pokedex obtained and shown */
    if (ui_getenv("EIDOS_DEBUG_DEX_NATIONAL") != NULL && atoi(ui_getenv("EIDOS_DEBUG_DEX_NATIONAL")) != 0) {
        extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
        extern void *ZUKAN_SAVE_EnableNationalDex(void *pZukan) __attribute__((weak));
        extern void ZUKAN_SAVE_SetViewMode(void *pZukan, u32 value) __attribute__((weak));

        if (ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_EnableNationalDex != NULL && ZUKAN_SAVE_SetViewMode != NULL) {
            void *z = ZUKAN_SAVE_GetFromGameData(gd);

            (void)ZUKAN_SAVE_EnableNationalDex(z);
            ZUKAN_SAVE_SetViewMode(z, 1);
            fprintf(stderr, "eidos: debug dex: the National Pokedex\n");
        }
    }
    /* EIDOS_DEBUG_DEX_AT=N: the Pokedex opens on species N (the save's last
     * species shown) */
    if (ui_getenv("EIDOS_DEBUG_DEX_AT") != NULL && atoi(ui_getenv("EIDOS_DEBUG_DEX_AT")) > 0) {
        extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
        extern void ZUKAN_SAVE_SetLastViewedSpecies(void *pZukan, u32 value) __attribute__((weak));

        if (ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_SetLastViewedSpecies != NULL) {
            ZUKAN_SAVE_SetLastViewedSpecies(ZUKAN_SAVE_GetFromGameData(gd), (u32)atoi(ui_getenv("EIDOS_DEBUG_DEX_AT")));
            fprintf(stderr, "eidos: debug dex: at species %d\n", atoi(ui_getenv("EIDOS_DEBUG_DEX_AT")));
        }
    }
    /* EIDOS_DEBUG_DEX_SEEN="species.form[-last][s],...": those forms seen
     * (shiny with an "s"), as a sighting marks them (sdk/dex_save.c) */
    if (ui_getenv("EIDOS_DEBUG_DEX_SEEN") != NULL) {
        extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
        extern void ZUKAN_SAVE_SetSeenGenderFlag(void *pZukan, u32 species, int sel, int half) __attribute__((weak));
        extern void ZUKAN_SAVE_SetSeenFormFlag(void *pZukan, u32 species, u32 sel, u32 shiny, u32 form)
            __attribute__((weak));
        const char *m = ui_getenv("EIDOS_DEBUG_DEX_SEEN");

        while (ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_SetSeenGenderFlag != NULL
               && ZUKAN_SAVE_SetSeenFormFlag != NULL && *m != '\0') {
            void *z = ZUKAN_SAVE_GetFromGameData(gd);
            u32 sp = (u32)strtoul(m, (char **)&m, 10), first = 0, last, f;
            int shiny = 0;

            if (*m == '.') {
                first = (u32)strtoul(m + 1, (char **)&m, 10);
            }
            last = first;
            if (*m == '-') {
                last = (u32)strtoul(m + 1, (char **)&m, 10);
            }
            if (*m == 's') {
                shiny = 1;
                m++;
            }
            if (sp == 0) {
                break;
            }
            ZUKAN_SAVE_SetSeenGenderFlag(z, sp, 0, shiny);
            for (f = first; f <= last; f++) {
                ZUKAN_SAVE_SetSeenFormFlag(z, sp, 0, (u32)shiny, f);
            }
            fprintf(stderr, "eidos: debug dex: species %u forms %u-%u seen%s\n", (unsigned)sp, (unsigned)first,
                    (unsigned)last, shiny ? " (shiny)" : "");
            while (*m == ',' || *m == ' ') {
                m++;
            }
        }
    }
    /* EIDOS_DEBUG_FLAGS="hex,hex": event flags set (0x961 and 0x962 give
     * the field menu its POKEMON and POKEDEX buttons) */
    if (ui_getenv("EIDOS_DEBUG_FLAGS") != NULL && ZONEDATA_SetEventFlag != NULL && GAME_DATA_GetEventWork != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_FLAGS");
        unsigned flag;
        int used;

        while (sscanf(m, "%x%n", &flag, &used) == 1) {
            ZONEDATA_SetEventFlag(GAME_DATA_GetEventWork(gd), (int)flag);
            fprintf(stderr, "eidos: debug flag 0x%x set\n", flag);
            m += used;
            if (*m != ',') break;
            m++;
        }
    }
    /* EIDOS_DEBUG_CGEAR: the C-Gear obtained and on the bottom screen of
     * the next field (a warp after it shows it) */
    if (ui_getenv("EIDOS_DEBUG_CGEAR") != NULL && GAME_DATA_SetSubscreenType != NULL
        && CGEAR_SAVE_SetObtained != NULL && BLOCK20_SAVEDATA_GetBlockFromSys != NULL) {
        CGEAR_SAVE_SetObtained(BLOCK20_SAVEDATA_GetBlockFromSys(gd), 1);
        GAME_DATA_SetSubscreenType(gd, 0);
        fprintf(stderr, "eidos: debug C-Gear\n");
    }
    /* EIDOS_DEBUG_MOVES="member:move:slot,...": teach moves */
    if (ui_getenv("EIDOS_DEBUG_MOVES") != NULL && POKE_TOOL_SetMoveSlot != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_MOVES");
        unsigned mem, mv, sl;
        int used;

        while (sscanf(m, "%u:%u:%u%n", &mem, &mv, &sl, &used) == 3) {
            if (mem < n) {
                POKE_TOOL_SetMoveSlot(POKEPARTY_GetMember(party, mem), (u16)mv, sl);
                fprintf(stderr, "eidos: debug member %u move %u in slot %u\n", mem, mv, sl);
            }
            m += used;
            if (*m != ',') break;
            m++;
        }
    }
    /* EIDOS_DEBUG_UNLOCK: the eight badges and every fly destination (the
     * arrival flags of ov010's warp table d_02170FEC, 17 entries of 0x14
     * bytes: u16 flag, u16 bits (bit 0: a fly destination)) */
    if (ui_getenv("EIDOS_DEBUG_UNLOCK") != NULL && MISC_SetBadge != NULL && GAME_DATA_GetMiscSave != NULL
        && ZONEDATA_SetEventFlag != NULL && GAME_DATA_GetEventWork != NULL) {
        const u8 *tab = (const u8 *)(uintptr_t)0x02170FECu;

        for (i = 0; i < 8; i++) {
            MISC_SetBadge(GAME_DATA_GetMiscSave(gd), i);
        }
        for (i = 0; i < 17; i++) {
            const u8 *e = tab + i * 0x14;
            u16 flag = (u16)(e[0] | (e[1] << 8));

            if ((e[2] & 1) != 0) {
                ZONEDATA_SetEventFlag(GAME_DATA_GetEventWork(gd), flag);
                fprintf(stderr, "eidos: debug fly destination flag %u (zone %u)\n", flag, (unsigned)(e[4] | (e[5] << 8)));
            }
        }
    }
}

/* The save file cannot be written (a folder the system refuses, a full
 * disk): the game believes it saved, but the progress is only in memory.
 * A warning shows at the top of the window for a few seconds, so the
 * player knows not to quit (sdk/arm7/fs.c retries on its own); it shows
 * again if writes fail again after one succeeds. */
extern u32 bw_arm7_backup_failures(void) __attribute__((weak));

#define SAVE_NOTICE_FRAMES 480u

static void save_failing_notice(EidosUiCtx *c)
{
    static u32 shown;               /* frames it has been up this time      */
    const char *msg = ui_tr("The save could not be written to storage. Do not close the game.");
    int w, x, a;

    if (bw_arm7_backup_failures == NULL || bw_arm7_backup_failures() < 2u) {
        shown = 0;                  /* written: the next failure shows it again */
        return;
    }
    /* up for eight seconds, the last one fading; it does not stay over
     * the game while the writer keeps retrying */
    if (shown >= SAVE_NOTICE_FRAMES) {
        return;
    }
    shown++;
    a = shown + 60u > SAVE_NOTICE_FRAMES ? (int)(SAVE_NOTICE_FRAMES - shown) * 245 / 60 : 245;
    w = ui_text_w(msg, UI_FONT_LARGE) + 24;
    x = (c->canvas->w - w) / 2;
    ui_panel(c, x, 22, w, 22, UI_CUT_TL | UI_CUT_BR, 5, 0x3A0A10u, 0xE04050u, a);
    if (a > 120) {
        ui_text(c, x + 12, 22 + ui_text_y(22, UI_FONT_LARGE), msg, UI_WHITE, 0x200508u, UI_FONT_LARGE, 1);
    }
}

/* Fast forward: while it runs, a badge says how fast (x2 with Tab, x4 with
 * Tab and F, MAX with left Shift and Tab), drawn the style's way
 * (ui_speed_badge): at the top right under the field's bar, at the top's
 * middle in a battle (the styles' plates take its corners).  The boot loop
 * passes the speed in every frame. */
static int g_speed = 1;

void eidos_ui_set_speed(int speed)
{
    g_speed = speed;
}

static void speed_badge_blit_scaled(EidosUiCtx *dst_ctx, const EidosUiCanvas *src,
                                    int src_x0, int src_y0, int src_w, int src_h,
                                    int dst_x, int dst_y, int dst_w, int dst_h)
{
    int cw = dst_ctx->canvas->w, ch = dst_ctx->canvas->h;
    int dy, dx;

    if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) {
        return;
    }
    for (dy = 0; dy < dst_h; dy++) {
        int ty = dst_y + dy;
        int sy0, sy1;
        if (ty < 0 || ty >= ch) {
            continue;
        }
        sy0 = src_y0 + (dy * src_h) / dst_h;
        sy1 = src_y0 + ((dy + 1) * src_h + dst_h - 1) / dst_h;
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > src->h) sy1 = src->h;
        for (dx = 0; dx < dst_w; dx++) {
            int tx = dst_x + dx;
            int sx0, sx1, sy, sx;
            u32 ra = 0, ga = 0, ba = 0, aa = 0, n = 0;
            u8 *dp;
            if (tx < 0 || tx >= cw) {
                continue;
            }
            sx0 = src_x0 + (dx * src_w) / dst_w;
            sx1 = src_x0 + ((dx + 1) * src_w + dst_w - 1) / dst_w;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > src->w) sx1 = src->w;
            for (sy = sy0; sy < sy1; sy++) {
                const u8 *row = src->rgba + (size_t)sy * (size_t)src->w * 4u;
                for (sx = sx0; sx < sx1; sx++) {
                    u32 a = row[sx * 4 + 3];
                    ra += (u32)row[sx * 4 + 0] * a;
                    ga += (u32)row[sx * 4 + 1] * a;
                    ba += (u32)row[sx * 4 + 2] * a;
                    aa += a;
                    n++;
                }
            }
            if (aa == 0u || n == 0u) {
                continue;
            }
            {
                u32 a = aa / n;
                u32 r = ra / aa;
                u32 g = ga / aa;
                u32 b = ba / aa;
                u32 inv = 255u - a;
                dp = dst_ctx->canvas->rgba + ((size_t)ty * (size_t)cw + (size_t)tx) * 4u;
                dp[0] = (u8)((r * a + (u32)dp[0] * inv + 127u) / 255u);
                dp[1] = (u8)((g * a + (u32)dp[1] * inv + 127u) / 255u);
                dp[2] = (u8)((b * a + (u32)dp[2] * inv + 127u) / 255u);
                dp[3] = (u8)(a + ((u32)dp[3] * inv + 127u) / 255u);
            }
        }
    }
}

extern void eidos_platform_fast_touch_toggle(void) __attribute__((weak));

static void speed_badge(EidosUiCtx *c, const char *scene, const EidosUiFrame *in)
{
    const int battle = scene != NULL && strncmp(scene, "battle", 6) == 0;
    const int factor = g_speed >= 100 ? 0 : g_speed;
    const int k = c->canvas->k;
    const int base_k = in != NULL ? eidos_ui_scale(in->win_w, in->win_h) : k;
    const int field_y = eidos_settings_get(EIDOS_OPT_TOUCH_BARS) != 0 ? 24 : 20;
    const int touch_btn = eidos_ui_touchpad_available()
        && scene != NULL && strncmp(scene, "title", 5) != 0 && strcmp(scene, "boot") != 0;

    if (g_speed <= 1 && !touch_btn) {
        return;
    }
    if (g_speed <= 1) {
        /* Compact clickable >> toggle pill on touch devices when running at 1x */
        int pw = 28, ph = 18;
        int dx, dy, dw, dh;
        EidosUiRect r;
        if (k > base_k && base_k > 0) {
            dw = (pw * base_k + k / 2) / k;
            dh = (ph * base_k + k / 2) / k;
            dx = battle ? (c->canvas->w - dw) / 2
                        : c->canvas->w - dw - (6 * base_k + k / 2) / k;
            dy = battle ? (5 * base_k + k / 2) / k
                        : (field_y * base_k + k / 2) / k;
        } else {
            dw = pw; dh = ph;
            dx = battle ? (c->canvas->w - dw) / 2 : c->canvas->w - dw - 6;
            dy = battle ? 5 : field_y;
        }
        r.x = dx - 4; r.y = dy - 4; r.w = dw + 8; r.h = dh + 8;
        ui_panel(c, dx, dy, dw, dh, UI_CUT_TL | UI_CUT_BR, 4, UI_BODY, UI_EDGE2, 165);
        ui_text(c, dx + (dw - ui_text_w(">>", UI_FONT_SMALL)) / 2,
                dy + ui_text_y(dh, UI_FONT_SMALL), ">>", UI_GREY, -1, UI_FONT_SMALL, 1);
        if ((eidos_ui_hit(r) & EIDOS_UI_CLICK) && eidos_platform_fast_touch_toggle != NULL) {
            eidos_platform_fast_touch_toggle();
        }
        return;
    }
    if (k > base_k && base_k > 0) {
        /* When a scene temporarily switches to DS scale (e.g. NPC dialogue in
         * the overworld), render the badge at base_k into a small scratch
         * canvas and downscale it so its on-screen size and position stay
         * rock-solid without jumping. */
        static u8 s_rgba[128 * 32 * 4];
        EidosUiCanvas tmp;
        EidosUiCtx tctx;
        int minx = 128, miny = 32, maxx = -1, maxy = -1, x, y;

        memset(s_rgba, 0, sizeof s_rgba);
        memset(&tmp, 0, sizeof tmp);
        tmp.w = 128;
        tmp.h = 32;
        tmp.k = base_k;
        tmp.rgba = s_rgba;
        memset(&tctx, 0, sizeof tctx);
        tctx.canvas = &tmp;
        ui_speed_badge(&tctx, 124, 4, 0, factor);

        for (y = 0; y < 32; y++) {
            const u8 *row = s_rgba + (size_t)y * 128u * 4u;
            for (x = 0; x < 128; x++) {
                if (row[x * 4 + 3] != 0u) {
                    if (x < minx) minx = x;
                    if (x > maxx) maxx = x;
                    if (y < miny) miny = y;
                    if (y > maxy) maxy = y;
                }
            }
        }
        if (maxx >= minx && maxy >= miny) {
            int sw = maxx - minx + 1;
            int sh = maxy - miny + 1;
            int dw = (sw * base_k + k / 2) / k;
            int dh = (sh * base_k + k / 2) / k;
            int dx = battle ? (c->canvas->w - dw) / 2
                            : c->canvas->w - dw - (6 * base_k + k / 2) / k;
            int dy = battle ? (5 * base_k + k / 2) / k
                            : (field_y * base_k + k / 2) / k;
            speed_badge_blit_scaled(c, &tmp, minx, miny, sw, sh, dx, dy, dw, dh);
            if (touch_btn && eidos_platform_fast_touch_toggle != NULL) {
                EidosUiRect r = { dx - 4, dy - 4, dw + 8, dh + 8 };
                if (eidos_ui_hit(r) & EIDOS_UI_CLICK) {
                    eidos_platform_fast_touch_toggle();
                }
            }
        }
        return;
    }
    if (battle) {
        ui_speed_badge(c, c->canvas->w / 2, 5, 1, factor);
        if (touch_btn && eidos_platform_fast_touch_toggle != NULL) {
            EidosUiRect r = { c->canvas->w / 2 - 34, 1, 68, 28 };
            if (eidos_ui_hit(r) & EIDOS_UI_CLICK) {
                eidos_platform_fast_touch_toggle();
            }
        }
    } else {
        ui_speed_badge(c, c->canvas->w - 6, field_y, 0, factor);
        if (touch_btn && eidos_platform_fast_touch_toggle != NULL) {
            EidosUiRect r = { c->canvas->w - 72, field_y - 4, 70, 28 };
            if (eidos_ui_hit(r) & EIDOS_UI_CLICK) {
                eidos_platform_fast_touch_toggle();
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The style chooser's preview: the real game                          */
/* ------------------------------------------------------------------ */

enum { TRY_XMENU, TRY_PARTY, TRY_BAG, TRY_BATTLE, TRY_SCREENS };

static int g_try;                   /* (ui.h) 0 none, 1 going in, 2 in the game, 3 going back */
static int g_try_goal;              /* the screen asked for */
static int g_try_moving;            /* on the way to it, under the cover */
static u32 g_try_since;             /* frames on the way (or going back) */
static u32 g_try_leg;               /* frames since the way last started the game again */
static int g_try_hold;              /* frames until the way's next step */
static int g_try_reloads;
static int g_try_cover;             /* going back: the cover is up */
static int g_try_leave;             /* frames until the game is started again at the title menu */
static int g_try_battle;            /* a battle asked for (debug_battle) */
static int g_try_menu_want;         /* the X menu's button to press (recipe_field.c) */
static int g_try_show;              /* on the way, but on show: the battle's challenge and opening */
static int g_try_auto_a;            /* the battle's opening messages go on by themselves */
static int g_card_state;            /* a card's picture (ui.h): 1 asked, 2 the frame without the preview's keys is drawn,
                                     * 3 its file is written */
static int g_card_style;            /* the style it is of (0 Kosmos, 1 Plasma, 2 Harmonia) */
static int g_card_done[3];          /* taken in this preview */
static char g_card_path[700];
static const char *const k_try_ids[3] = { "kosmos", "plasma", "harmonia" };
static clock_t g_try_t0;            /* when the way began (EIDOS_UI_TRY_LOG) */
static volatile u32 g_try_game_frames;  /* the game's frames, counted on its thread (EIDOS_UI_TRY_LOG) */
static u32 g_try_gf0;               /* that count when the way began */
static const char *g_try_what;      /* that battle, as EIDOS_DEBUG_BATTLE words it */

extern void bw_mod_restart(u32 flags) __attribute__((weak));
extern void eidos_boot_restart_to(int what) __attribute__((weak));
extern void bw_slots_try_leave(void) __attribute__((weak));
extern void eidos_platform_fast_hidden(int hidden) __attribute__((weak));
extern void eidos_field_set_plain_continue(int on) __attribute__((weak));  /* sdk/field_fade.c */

void eidos_ui_try_begin(void)
{
    if (eidos_field_set_plain_continue != NULL) {
        eidos_field_set_plain_continue(1);  /* its starts fade the field in plainly: no season's sign */
    }
    memset(g_card_done, 0, sizeof(g_card_done));
    g_card_state = 0;
    g_try = 1;
    g_try_goal = TRY_XMENU;
    g_try_moving = 1;
    g_try_t0 = clock();
    g_try_gf0 = g_try_game_frames;
    g_try_since = 0;
    g_try_leg = 0;
    g_try_hold = 0;
    g_try_reloads = 0;
    g_try_cover = 0;
    g_try_leave = 0;
    g_try_battle = 0;
    g_try_menu_want = 0;
    g_try_show = 0;
    g_try_auto_a = 0;
}

int eidos_ui_try_state(void)
{
    return g_try;
}

void eidos_ui_try_clear(void)
{
    if (g_try == 3 && ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
        fprintf(stderr, "eidos: ui: preview left after %ld ms (%u of the game's frames)\n",
                (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC), (unsigned)(g_try_game_frames - g_try_gf0));
    }
    if (eidos_field_set_plain_continue != NULL) {
        eidos_field_set_plain_continue(0);
    }
    g_try = 0;
    g_try_moving = 0;
    g_try_cover = 0;
    g_try_leave = 0;
    g_try_battle = 0;
    g_try_menu_want = 0;
    g_try_show = 0;
    g_try_auto_a = 0;
}

int eidos_ui_try_menu_want(void)
{
    int w = g_try_menu_want;

    g_try_menu_want = 0;
    return w;
}

static int try_covered(void)
{
    return g_try != 0 && ((g_try_moving && !g_try_show) || g_try_cover);
}

int eidos_ui_card_shot(char *path, int cap)
{
    if (g_card_state != 2) {
        return 0;
    }
    if (!eidos_ui_style_card_tmp(g_card_path, (int)sizeof(g_card_path))) {
        g_card_state = 0;
        g_card_done[g_card_style] = 1;  /* (no folder to keep it in) */
        return 0;
    }
    snprintf(path, (size_t)cap, "%s", g_card_path);
    g_card_state = 3;
    return 1;
}

int eidos_ui_quiet(void)
{
    return try_covered() && g_try_since >= 8u;
}

/* On the game's thread: the game starts again on the preview's save. */
static void try_reload_call(void *arg)
{
    (void)arg;
    if (eidos_boot_restart_to != NULL) {
        eidos_boot_restart_to(1);
    }
}

/* On the game's thread: the preview's save is let go, and the game starts
 * again at the title menu (the title screen where the boot has no such
 * start). */
static void try_leave_call(void *arg)
{
    (void)arg;
    if (bw_slots_try_leave != NULL) {
        bw_slots_try_leave();
    }
    if (eidos_boot_restart_to != NULL) {
        eidos_boot_restart_to(2);
    } else if (bw_mod_restart != NULL) {
        bw_mod_restart(0);
    }
}

static void try_reload(void)
{
    g_try_reloads++;
    g_try_leg = 0;
    g_try_hold = 20;
    (void)eidos_ui_game_call(try_reload_call, NULL);
}

/* While the preview's game is on a screen: its three keys at the right end
 * of the bottom bar (on the bar's own ground, so on a screen with no bar
 * they stand on a piece of one), and what they do. */
static void try_overlay(EidosUiCtx *c)
{
    static const char *const *const ids = k_try_ids;
    static const char *const lab[6] = { "SELECT", "Style", "Y", "Next screen", "START", "Exit preview" };
    static const u32 key[3] = { BW_KEY_SELECT, BW_KEY_Y, BW_KEY_START };
    u32 k = g_keys_edge;
    int n = 3, i, w = 0, x, bh, top, act = -1;

    if (g_try != 2 || g_try_moving) {
        return;
    }
    eidos_ui_take_keys(BW_KEY_SELECT | BW_KEY_START | BW_KEY_Y);
    if (g_card_state == 1) {
        g_card_state = 2;               /* this frame is the card's picture: the screen without the preview's keys */
        return;
    }
    for (i = 0; i < n; i++) {
        int kw = ui_keycap_w(lab[2 * i]);

        w += (kw < 13 ? 13 : kw) + 4 + ui_text_w(lab[2 * i + 1], UI_FONT_SMALL) + 10;
    }
    top = ui_bottom_bar(c, c->canvas->h - ui_bar_h(c), 17, &bh);
    x = c->canvas->w - c->safe_r - ui_touchpad_hint_w() - w - 2;
    if (!ui_hint_ground(c, x - 8, top, c->canvas->w - (x - 8), bh)) {
        ui_fill(c, x - 8, top, c->canvas->w - (x - 8), bh, UI_BODY2, 235);
        ui_fill(c, x - 8, top, c->canvas->w - (x - 8), 1, UI_EDGE, 255);
    }
    for (i = 0; i < n; i++) {
        int kw = ui_keycap_w(lab[2 * i]), aw = ui_text_w(lab[2 * i + 1], UI_FONT_SMALL);
        EidosUiRect r;

        kw = kw < 13 ? 13 : kw;
        r.x = x - 2;
        r.y = top;
        r.w = kw + 4 + aw + 4;
        r.h = bh;
        if ((eidos_ui_hit(r) & EIDOS_UI_CLICK) || (k & key[i])) {
            act = (int)key[i];
        }
        ui_keycap(c, x, top + (bh - 13) / 2, lab[2 * i]);
        x += kw + 4;
        x = ui_text(c, x, top + (bh - 13) / 2 + ui_text_y(13, UI_FONT_SMALL), lab[2 * i + 1], UI_LIGHT, UI_EDGE,
                    UI_FONT_SMALL, 1) + 10;
    }
    if (act == (int)BW_KEY_SELECT) {
        int next = (eidos_settings_get(EIDOS_OPT_UI_THEME) + 1) % 3;
        const char *now = ui_theme_active()->id;

        for (i = 0; i < 3; i++) {
            if (now != NULL && strcmp(now, ids[i]) == 0) {
                next = (i + 1) % 3;     /* (a test may name the style: go on from the one shown) */
            }
        }
        (void)eidos_settings_set(EIDOS_OPT_UI_THEME, next);
        ui_theme_select(ids[next]);
        eidos_ui_sound(0x548);
        eidos_ui_crossfade();
    } else if (act == (int)BW_KEY_Y) {
        g_try_goal = (g_try_goal + 1) % TRY_SCREENS;
        g_try_moving = 1;
        g_try_show = 0;
        g_try_auto_a = 0;
        g_try_t0 = clock();
        g_try_gf0 = g_try_game_frames;
        g_try_since = 0;
        g_try_leg = 0;
        g_try_hold = 0;
        g_try_reloads = 0;
        eidos_ui_sound(0x54C);
    } else if (act == (int)BW_KEY_START) {
        g_try = 3;
        g_try_cover = 1;
        g_try_auto_a = 0;
        g_try_t0 = clock();
        g_try_gf0 = g_try_game_frames;
        g_try_since = 0;
        g_try_leave = 10;               /* (the key's sound first) */
        eidos_ui_sound(0x551);
    }
}

/* EIDOS_UI_TRY_LOG: a step of the way, with its time and the game's frame. */
static void try_log(const char *what)
{
    if (ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
        fprintf(stderr, "eidos: ui: preview way: %s at %ld ms, game frame %u\n", what,
                (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC), (unsigned)(g_try_game_frames - g_try_gf0));
    }
}

/* The field runs with no event: the player is free (X opens the menu). */
static int try_field_free(void)
{
    u8 *gs;

    if (&bw_dsref__GameSystemGlobal == NULL || GAMESYSTEM_GetEvent == NULL) {
        return 1;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    return gs != NULL && *(void **)(gs + 0x20) != NULL && GAMESYSTEM_GetEvent(gs) == NULL;
}

/* Every frame: the way to the screen asked for, and the cover over it. */
static void try_frame(EidosUiCtx *c)
{
    static int was;
    static const char *acted_in;        /* the scene the way's last step was taken in */
    const char *s = g_scene;
    int battle = strncmp(s, "battle_", 7) == 0, cover;

    if (!(g_try_moving && (g_try_goal == TRY_PARTY || g_try_goal == TRY_BAG))) {
        g_try_menu_want = 0;            /* (an ask the X menu never took is not kept) */
    }

    if (g_try == 2 && !g_try_moving && bw_overlay_is_loaded(88)) {
        /* the title again (the game's own reset): going back.  (Not on the
         * way somewhere: a start from the save again loads that overlay for
         * the boot's first process.) */
        g_try = 3;
    }
    if (g_try == 3) {
        if (g_try_leave > 0 && --g_try_leave == 0) {
            (void)eidos_ui_game_call(try_leave_call, NULL);
        }
        if (g_try_cover && ++g_try_since > 900u) {
            g_try_cover = 0;            /* (the title menu did not come: what the game shows) */
        }
    } else if (g_try != 0 && g_try_moving) {
        int at = g_try_goal == TRY_XMENU ? strcmp(s, "field-menu") == 0 && g_scene_frames > 8
                 : g_try_goal == TRY_PARTY ? strcmp(s, "party list") == 0 && g_scene_frames > 4
                 : g_try_goal == TRY_BAG ? strcmp(s, "bag") == 0 && g_scene_frames > 4
                 : battle && g_scene_frames > 2;

        g_try_since++;
        g_try_leg++;
        eidos_ui_take_keys(BW_KEY_GAME);        /* the player's keys wait */
        {
            static const char *seen;

            if (seen != s && ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
                fprintf(stderr, "eidos: ui: preview way: %s at %ld ms, game frame %u%s\n", s,
                        (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC),
                        (unsigned)(g_try_game_frames - g_try_gf0), try_covered() ? "" : " (shown)");
            }
            seen = s;
        }
        if (at || g_try_since > 4000u) {
            if (!at) {
                fprintf(stderr, "eidos: ui: the preview did not reach screen %d (scene %s)\n", g_try_goal, s);
            } else if (ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
                fprintf(stderr, "eidos: ui: preview screen %d after %ld ms (%u frames shown, %u of the game's)\n",
                        g_try_goal, (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC), (unsigned)g_try_since,
                        (unsigned)(g_try_game_frames - g_try_gf0));
            }
            g_try = 2;
            g_try_moving = 0;
            g_try_menu_want = 0;
            g_try_auto_a = at && g_try_goal == TRY_BATTLE && strcmp(s, "battle_action") != 0;
            g_try_show = 0;
            g_try_hold = 20;
        } else if (g_try_since < 8u) {
            /* the cover comes up, the key's sound plays */
        } else if (g_try_hold > 0 && acted_in == s) {
            g_try_hold--;               /* (a wait is for the scene it began in: it ends with it) */
        } else if (g_try_leg > 1500u && g_try_reloads < 2 && g_try == 2) {
            try_reload();               /* stuck somewhere: from the save again */
            acted_in = s;
        } else {
            g_try_hold = 0;
            acted_in = s;
            if (battle) {
                if (g_try_goal != TRY_BATTLE) {
                    try_reload();       /* a battle has no way out: the save again */
                }
            } else if (strcmp(s, "field") == 0) {
                if (try_field_free()) {
                    if (g_try_goal == TRY_BATTLE) {
                        /* the trainer's challenge and the battle's opening
                         * are the game's to show: the cover lifts here */
                        g_try_battle = 1;
                        g_try_show = 1;
                        g_try_hold = 300;
                        try_log("asks for the battle");
                    } else {
                        eidos_ui_press(BW_KEY_X, 2);
                        g_try_hold = 12;
                        try_log("presses X");
                    }
                }
            } else if (strcmp(s, "field-menu") == 0) {
                if (g_try_goal == TRY_BATTLE) {
                    if (g_scene_frames > 4) {
                        eidos_ui_press(BW_KEY_B, 2);
                        g_try_hold = 12;
                        try_log("presses B on the X menu");
                    }
                } else if (g_try_goal == TRY_PARTY || g_try_goal == TRY_BAG) {
                    /* the menu takes it when it is ready (recipe_field.c) */
                    g_try_menu_want = g_try_goal == TRY_PARTY ? 1 : 3;
                }
            } else if (g_try == 2 && strcmp(s, "fallback") != 0
                       && strcmp(s, g_try_goal == TRY_PARTY ? "party list" : g_try_goal == TRY_BAG ? "bag" : "") != 0) {
                /* (not the screen the way is going to, in its first frames) */
                eidos_ui_press(BW_KEY_B, 2);        /* any other screen: B leads back */
                g_try_hold = 14;
                try_log("presses B");
            }
        }
    }
    if (g_try == 2 && g_try_auto_a) {
        /* the battle's opening messages, up to its command menu (the
         * player's own A or B takes over) */
        if (!battle || strcmp(s, "battle_action") == 0 || (g_keys_edge & (BW_KEY_A | BW_KEY_B))) {
            g_try_auto_a = 0;
        } else if (g_try_hold > 0) {
            g_try_hold--;
        } else if (strcmp(s, "battle_plain") == 0) {
            eidos_ui_press(BW_KEY_A, 2);
            g_try_hold = 24;
        }
    }
    {
        /* the style's card: one picture of the battle's command menu once it
         * has stood 45 frames in that style (no crossfade left in it) */
        static const char *shown;
        static int stood;
        const char *now = ui_theme_active()->id;
        int st = -1, i;

        for (i = 0; i < 3; i++) {
            if (now != NULL && strcmp(now, k_try_ids[i]) == 0) {
                st = i;
            }
        }
        if (g_card_state == 3) {
            eidos_ui_style_card_from(g_card_path, g_card_style);
            g_card_done[g_card_style] = 1;
            g_card_state = 0;
        }
        if (g_try == 2 && !g_try_moving && !g_try_auto_a && strcmp(s, "battle_action") == 0 && shown == now) {
            stood++;
        } else {
            stood = 0;
            if (g_card_state == 1) {
                g_card_state = 0;       /* (the screen moved on before the picture) */
            }
        }
        shown = now;
        if (stood > 45 && g_scene_frames > 45 && g_card_state == 0 && st >= 0 && !g_card_done[st]) {
            g_card_state = 1;
            g_card_style = st;
        }
    }
    cover = try_covered();
    if (cover != was) {
        was = cover;
        fade_start();                   /* the cover comes and goes in a crossfade */
    }
    if (cover) {
        ui_fill(c, 0, 0, c->canvas->w, c->canvas->h, UI_RAW(0x0A0B0Eu), 255);
    }
    if (eidos_platform_fast_hidden != NULL) {
        eidos_platform_fast_hidden(eidos_ui_quiet());
    }
}

/* Tests: EIDOS_DEBUG_WARP="zone x y z dir" (map units, dir 0 up
 * 1 down 2 left 3 right) warps the player there through the game's own
 * map change, once the field has run 60 frames with no event. */
extern void *EVENT_MAPCHANGE_CreateWarpEventPlain(void *gsys, void *fieldMap, u16 zoneId, const s32 *pos, short dir) __attribute__((weak));
extern void GAMESYSTEM_SetEvent(void *gsys, void *event) __attribute__((weak));
extern void *GAMESYSTEM_GetEvent(const void *gsys) __attribute__((weak));
extern u8 GAME_DATA_GetWeatherId(const void *gameData) __attribute__((weak));
extern u8 GAME_DATA_GetSeason(const void *gameData) __attribute__((weak));
extern u8 COMM_PLAYER_SUPPORT_GetSeasonFromClock(void) __attribute__((weak));
extern void COMM_PLAYER_SUPPORT_SetSeason(void *gameData, s32 season) __attribute__((weak));

static void debug_warp(void)
{
    static int done, wait, after;
    const char *at = ui_getenv("EIDOS_DEBUG_WARP");
    unsigned z, d;
    float x, y, zz;
    s32 pos[3];
    u8 *gs;
    void *ev;

    if (done && at != NULL && ++after == 240) {
        /* where the player stands once the new map runs: the height the
         * battle tests use (GameData's player work, fx32 x y z at +4) */
        u8 *gd = *(u8 **)(*(u8 **)bw_dsref__GameSystemGlobal + 0x1C);
        const s32 *p = (const s32 *)(gd + 4 + 4 * 0x44 + 4);

        fprintf(stderr, "eidos: debug warp arrived at (%.1f, %.1f, %.1f)\n", p[0] / 4096.0, p[1] / 4096.0, p[2] / 4096.0);
        if (GAME_DATA_GetWeatherId != NULL && GAME_DATA_GetSeason != NULL && COMM_PLAYER_SUPPORT_GetSeasonFromClock != NULL) {
            /* (the weather the game stored for the place: the calendar's when the two seasons agree) */
            fprintf(stderr, "eidos: debug warp weather %u, season %u (the save's) %u (the clock's)\n", (unsigned)GAME_DATA_GetWeatherId(gd),
                    (unsigned)GAME_DATA_GetSeason(gd), (unsigned)COMM_PLAYER_SUPPORT_GetSeasonFromClock());
        }
    }
    if (done || at == NULL || &bw_dsref__GameSystemGlobal == NULL || EVENT_MAPCHANGE_CreateWarpEventPlain == NULL
        || GAMESYSTEM_SetEvent == NULL || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < 60 || sscanf(at, "%u %f %f %f %u", &z, &x, &y, &zz, &d) != 5) {
        return;
    }
    done = 1;
    pos[0] = (s32)(x * 4096.0f);
    pos[1] = (s32)(y * 4096.0f);
    pos[2] = (s32)(zz * 4096.0f);
    if (ui_getenv("EIDOS_DEBUG_WARP_SEASON") != NULL && COMM_PLAYER_SUPPORT_SetSeason != NULL
        && COMM_PLAYER_SUPPORT_GetSeasonFromClock != NULL) {
        /* The plain warp has no season check (the game's own map changes have one,
         * EVENT_MAPCHANGE_CheckSeasonChange): EIDOS_DEBUG_WARP_SEASON=1 takes the season from the clock here, as
         * that check ends, so a test with EIDOS_RTC sees the place in that date's season and calendar weather. */
        COMM_PLAYER_SUPPORT_SetSeason(*(void **)(gs + 0x1C), (s32)COMM_PLAYER_SUPPORT_GetSeasonFromClock());
    }
    ev = EVENT_MAPCHANGE_CreateWarpEventPlain(gs, *(void **)(gs + 0x20), (u16)z, pos, (short)d);
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        fprintf(stderr, "eidos: debug warp to zone %u (%.0f, %.0f, %.0f)\n", z, (double)x, (double)y, (double)zz);
    }
}

/*
 * Tests: EIDOS_DEBUG_BEACONS=N puts N passers-by (up to 30, the log's size) in the C-Gear's Tag Log, once the field
 * has run 60 frames with no event.  Each is the player's own beacon (GAME_BEACON_BuildMyInfo) with another trainer
 * number, name, look, game version and news, handed to the game's own receiver (GAME_BEACON_ReceiveInfo) as one
 * heard over the wireless is.  A test run hears none, so its Tag Log is empty without this.
 *
 * The beacon's block is src/game/arm9/game_beacon_types.h's GameBeaconInfo (0x5C bytes): the sex is the top bit
 * of +0x03; the word at +0x0C holds the game version (6 bits), the trainer's look (3), the research rank (3), the
 * favourite colour (4), the play hours (10) and minutes (6); the trainer number is at +0x10, the name at +0x12
 * (7 characters), the news' number at +0x30, its Pokemon at +0x32 and its value or nickname at +0x34.
 */
extern void GAME_BEACON_BuildMyInfo(void *info, void *gameData) __attribute__((weak));
extern int GAME_BEACON_ReceiveInfo(const void *info) __attribute__((weak));

static void debug_beacons(void)
{
    static const struct {
        const char *name;
        u8 sex, look, version, rank, colour;
        u16 hours, action, mon, value;
        const char *nick;
    } k_who[8] = {
        { "LENA",    1, 0, 20, 0,  2,  12, 0x01,   0,   0, NULL },      /* (passing by) */
        { "MARCO",   0, 1, 21, 1,  5,  48, 0x0E, 504,   0, NULL },      /* caught a Patrat */
        { "YUI",     1, 2, 21, 2,  9, 120, 0x10,   0,   0, "Momo" },    /* a Pokemon grew a level */
        { "ANTOINE", 0, 3, 20, 3, 12, 301, 0x11, 496,   0, "Leaf" },    /* a Pokemon evolved (into Servine) */
        { "SOFIA",   1, 4, 20, 0,  7,  75, 0x14,   0,  75, NULL },      /* play time */
        { "KENJI",   0, 5, 21, 4,  1, 512, 0x23,   0,  17, NULL },      /* used an item (a Potion) */
        { "NOOR",    1, 6, 21, 5, 14,   3, 0x0E, 519,   0, NULL },      /* caught a Pidove */
        { "OLE",     0, 7, 20, 1,  3, 999, 0x01,   0,   0, NULL }
    };
    static int done, wait;
    const char *n = ui_getenv("EIDOS_DEBUG_BEACONS");
    u8 *gs;
    int count, i;

    if (done || n == NULL || &bw_dsref__GameSystemGlobal == NULL || GAME_BEACON_BuildMyInfo == NULL
        || GAME_BEACON_ReceiveInfo == NULL || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 300 : 60)) {
        return;
    }
    done = 1;
    count = atoi(n);
    count = count < 0 ? 0 : count > 30 ? 30 : count;
    for (i = 0; i < count; i++) {
        const unsigned w = (unsigned)i % 8u;
        u8 b[0x5C];
        u32 word;
        unsigned k;

        memset(b, 0, sizeof b);
        GAME_BEACON_BuildMyInfo(b, *(void **)(gs + 0x1C));
        b[0x03] = (u8)((b[0x03] & 0x7Fu) | (k_who[w].sex << 7));
        word = (u32)k_who[w].version | ((u32)k_who[w].look << 6) | ((u32)k_who[w].rank << 9)
               | ((u32)k_who[w].colour << 12) | ((u32)((k_who[w].hours + (unsigned)i / 8u) & 0x3FFu) << 16)
               | ((u32)((unsigned)i * 7u % 60u) << 26);
        memcpy(b + 0x0C, &word, 4);
        b[0x10] = (u8)(1000 + i);
        b[0x11] = (u8)((1000 + i) >> 8);
        for (k = 0; k < 7u; k++) {
            /* (the game's text is UTF-16 with 0xFFFF at its end; a second round of the eight gets a number) */
            const char *s = k_who[w].name;
            const unsigned len = (unsigned)strlen(s);
            u16 ch = k < len ? (u16)(u8)s[k] : (k == len && i >= 8 && len < 6u) ? (u16)('1' + i / 8) : 0xFFFFu;

            memcpy(b + 0x12 + k * 2u, &ch, 2);
            if (ch == 0xFFFFu) {
                break;
            }
        }
        memcpy(b + 0x30, &k_who[w].action, 2);
        memcpy(b + 0x32, &k_who[w].mon, 2);
        memset(b + 0x34, 0, 20);
        if (k_who[w].nick != NULL) {
            const char *s = k_who[w].nick;

            for (k = 0; k < 10u; k++) {
                u16 ch = s[k] != '\0' ? (u16)(u8)s[k] : 0xFFFFu;

                memcpy(b + 0x34 + k * 2u, &ch, 2);
                if (ch == 0xFFFFu) {
                    break;
                }
            }
        } else {
            memcpy(b + 0x34, &k_who[w].value, 2);
        }
        (void)GAME_BEACON_ReceiveInfo(b);
    }
    fprintf(stderr, "eidos: debug beacons: %d passers-by handed to the Tag Log\n", count);
}

/*
 * Tests: EIDOS_DEBUG_CUTIN starts one of the game's field cut-ins (ov021
 * FLD3D_CI) the way its script commands do, once the field has run 90
 * frames with no event (after EIDOS_DEBUG_WARP's map change), or the frames
 * a third number gives ("item 621 300"):
 *   "item N"  a key item's (SCRCMD_StartFld3dCiByTable: the item's row of
 *             the 17-row table; the port is told the item as the patched
 *             command tells it)
 *   "seq N"   a sequence by its id (SCRCMD_StartFld3dCi)
 *   "mon P"   party member P's (SCRCMD_StartFld3dCiByVar: the field moves'
 *             cut-in, Cut and the others)
 */
extern void *ov021_FIELDMAP_GetFld3dCi(void *fieldMap) __attribute__((weak));
extern void *ov021_FLD3D_CI_StartSequence(void *gameSystem, void *ci, int sequenceId) __attribute__((weak));
extern void *ov021_FLD3D_CI_StartPartyMemberSequence(void *gameSystem, void *ci, int partyPos) __attribute__((weak));
extern void bw_ui_cutin_item(u32 item) __attribute__((weak));
/* ov021's 17-row key table, through the pointers the build gives overlay
 * data (rows of two u16: the item, then at +2 the sequence id) */
extern void *bw_dsref_ov021_gFld3dCiKeyTable __attribute__((weak));

static void debug_cutin(void)
{
    static int done, wait;
    const char *at = ui_getenv("EIDOS_DEBUG_CUTIN");
    char kind[8];
    unsigned n, quiet = 90;
    u8 *gs;
    void *ci, *ev = NULL;

    if (done || at == NULL || &bw_dsref__GameSystemGlobal == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || ov021_FIELDMAP_GetFld3dCi == NULL
        || ov021_FLD3D_CI_StartSequence == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (sscanf(at, "%7s %u %u", kind, &n, &quiet) < 2 || ++wait < (int)quiet) {
        return;
    }
    if (ui_getenv("EIDOS_DEBUG_WARP") != NULL && wait < 200) {
        return;                         /* the warp first, then a settled field */
    }
    done = 1;
    ci = ov021_FIELDMAP_GetFld3dCi(*(void **)(gs + 0x20));
    if (ci == NULL) {
        return;
    }
    if (strcmp(kind, "item") == 0 && &bw_dsref_ov021_gFld3dCiKeyTable != NULL
        && bw_dsref_ov021_gFld3dCiKeyTable != NULL) {
        const unsigned short *tab = (const unsigned short *)bw_dsref_ov021_gFld3dCiKeyTable;
        int i;

        for (i = 0; i < 17; i++) {
            if (tab[i * 2] == n) {
                ev = ov021_FLD3D_CI_StartSequence(gs, ci, (unsigned char)tab[i * 2 + 1]);
                if (ev != NULL && bw_ui_cutin_item != NULL) {
                    bw_ui_cutin_item(n);
                }
                break;
            }
        }
    } else if (strcmp(kind, "seq") == 0) {
        ev = ov021_FLD3D_CI_StartSequence(gs, ci, (int)(n & 0xFFu));
    } else if (strcmp(kind, "mon") == 0 && ov021_FLD3D_CI_StartPartyMemberSequence != NULL) {
        ev = ov021_FLD3D_CI_StartPartyMemberSequence(gs, ci, (int)(n & 0xFFu));
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
    }
    fprintf(stderr, "eidos: debug cut-in %s %u at input frame %u%s\n", kind, n,
            (unsigned)bw_input_frame_number(), ev != NULL ? "" : ": not started");
}

/* Tests: EIDOS_DEBUG_WHERE=1 logs the zone and the place the player stands
 * once the field has run 120 frames with no event, in the form
 * EIDOS_DEBUG_WARP takes, so a test can start from the same spot with any
 * save (GameData's player work: zone at +0, fx32 x y z at +4). */
static void debug_where(void)
{
    static int done, wait;
    u8 *gs, *gd;
    const u8 *pw;
    const s32 *p;

    if (done || ui_getenv("EIDOS_DEBUG_WHERE") == NULL || &bw_dsref__GameSystemGlobal == NULL
        || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < 120) {
        return;
    }
    done = 1;
    gd = *(u8 **)(gs + 0x1C);
    pw = gd + 4 + 4 * 0x44;
    p = (const s32 *)(pw + 4);
    fprintf(stderr, "eidos: debug where: EIDOS_DEBUG_WARP=\"%u %.0f %.0f %.0f 1\"\n",
            (unsigned)(pw[0] | (pw[1] << 8)), p[0] / 4096.0, p[1] / 4096.0, p[2] / 4096.0);
}

/* Tests: EIDOS_EVENT_LOG=1 logs the running game event's chain (each
 * event's function, innermost first) whenever it changes, as offsets from
 * GAMESYSTEM_GetEvent: `nm` on the program gives that function's address,
 * and the sum names the event's.  To find which code runs a scene. */
static void event_log(void)
{
    static uintptr_t last[4];
    uintptr_t now[4] = { 0, 0, 0, 0 };
    const u8 *gs, *ev;
    int i;

    if (ui_getenv("EIDOS_EVENT_LOG") == NULL || &bw_dsref__GameSystemGlobal == NULL
        || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = *(const u8 **)bw_dsref__GameSystemGlobal;
    ev = gs != NULL ? (const u8 *)GAMESYSTEM_GetEvent(gs) : NULL;
    for (i = 0; i < 4 && ev != NULL; i++) {
        now[i] = *(const uintptr_t *)(ev + sizeof(void *));      /* GameEvent func */
        ev = *(const u8 * const *)ev;                            /* parent */
    }
    if (memcmp(now, last, sizeof now) != 0) {
        memcpy(last, now, sizeof now);
        fprintf(stderr, "eidos: event at frame %u:", (unsigned)bw_input_frame_number());
        for (i = 0; i < 4 && now[i] != 0; i++) {
            fprintf(stderr, " %+ld", (long)(now[i] - (uintptr_t)GAMESYSTEM_GetEvent));
        }
        fprintf(stderr, "\n");
    }
}

/* Tests: EIDOS_DEBUG_SCRIPT="ID" runs the game's script ID (a global
 * script: the vending machine's 10400, the shared ones from 2000) as the
 * game starts a script, its work values first set from the "VAR=VALUE"
 * pairs after the ID (hex: "2801 8000=11 8001=1" gives a Potion through the
 * shared item script), once the field has run 90 frames with no event
 * (after EIDOS_DEBUG_WARP's arrival when both are set), so a test reaches
 * a screen the story puts far away. */
extern void *ov010_SCRIPT_SYS_CreateScriptEventSimple(void *gsys, u16 scriptId, void *target, int reserved)
    __attribute__((weak));
extern void *ov010_SCRIPT_SYS_GetEventScriptWork(void *event) __attribute__((weak));
extern int ov010_SCRIPT_WORK_SetWorkValue(void *work, u32 id, int value) __attribute__((weak));

static void debug_script(void)
{
    static int done, wait;
    const char *what = ui_getenv("EIDOS_DEBUG_SCRIPT");
    u8 *gs;
    void *ev;

    if (done || what == NULL || &bw_dsref__GameSystemGlobal == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || ov010_SCRIPT_SYS_CreateScriptEventSimple == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 330 : 90)) {
        return;
    }
    done = 1;
    ev = ov010_SCRIPT_SYS_CreateScriptEventSimple(gs, (u16)atoi(what), NULL, 0);
    if (ev != NULL && ov010_SCRIPT_SYS_GetEventScriptWork != NULL && ov010_SCRIPT_WORK_SetWorkValue != NULL) {
        const char *p = strchr(what, ' ');
        void *sw = ov010_SCRIPT_SYS_GetEventScriptWork(ev);
        unsigned var, val;
        int n;

        while (p != NULL && sw != NULL && sscanf(p, " %x=%x%n", &var, &val, &n) == 2) {
            ov010_SCRIPT_WORK_SetWorkValue(sw, var, (int)val);
            p += n;
        }
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        fprintf(stderr, "eidos: debug script %s\n", what);
    }
}

/* Tests: EIDOS_DEBUG_OPEN opens a screen the story puts far away, through
 * the game's own events, once the field has run 90 frames with no event:
 *   "clear N"     the game clear (EVENT_GAMECLEAR_Create): the Hall of
 *                 Fame, the staff roll and the save after them
 *   "hof N"       the Hall of Fame viewer (SCRCMD_CreateSubProcEvent):
 *                 0 the first entry, 1 the later ones
 *   "trade N S"   in-game trade N for party slot S (FLD_TRADE_CreateEvent)
 *   "relearn S"   the move relearner for party slot S (as
 *                 SCRCMD_PROC_CallMoveRelearn opens it)
 *   "tvt N"       Xtransceiver story call N (as SCRCMD_PROC_CallValueScreen)
 *   "makeegg S"   party slot S becomes an Egg (for a Spin Trade)
 *   "egg S"       party slot S becomes an Egg and hatches (the hatching the
 *                 field's step check starts, SYMBOL_MAP_CreatePokeEventTask)
 *   "box M"       the PC's boxes in mode M (as the PC's script command opens
 *                 them: 0 organize, 1 withdraw, 2 deposit, ...)
 *   "pokesel"     the party list a script opens to take a Pokemon (list
 *                 mode 3, an in-game trade's: EVENT_POKE_STATUS_CreatePokeSelectEvent)
 *   "dowsing"     the Dowsing Machine on the lower screen, as using the
 *                 item does (FIELD_SUBSCREEN_RequestMode, mode 6)
 *   "union"       into the Union Room, as its receptionist's script does
 *                 (EVENT_MAPCHANGE_CreateFixedZoneEvent: the room and its
 *                 link; the C-Gear's wireless must be on)
 *   "card"        the Trainer Card, as the field menu opens it (Black)
 *   "psel"        the starter screen, as the story's script opens it
 *                 (Black; the choice is not given)
 *   "pms N"       the easy chat input in mode N (0 one word, 1 two words,
 *                 2 a sentence), as the field's interview scripts start it
 *                 (Black)
 *   "ltrade"      the Union Room's link trade with no partner (its own
 *                 offline path: the game takes the first offer as the
 *                 partner's), for the trade screen's tests
 * The save these run on is a test copy: the game clear saves. */
extern void *ov010_EVENT_GAMECLEAR_Create(void *gsys, u32 mode) __attribute__((weak));
extern void *ov010_EVENT_POKE_STATUS_CreatePokeSelectEvent(void *gsys, u16 *retDecided, u16 *retSlot)
    __attribute__((weak));
extern void *ov021_SCRCMD_CreateSubProcEvent(void *gsys, u32 procId, u16 *result) __attribute__((weak));
extern int ov021_FIELD_SUBSCREEN_RequestMode(void *subscreen, u32 mode) __attribute__((weak));
extern void *ov021_FLD_TRADE_CreateEvent(void *gsys, u32 tradeId, u32 partyIndex) __attribute__((weak));
extern void *ov021_EVENT_NAMEIN_Create(void *gsys, void *fieldMap, void *parent, u32 mode, u16 *result)
    __attribute__((weak));
extern void *ov010_WAZA_OSHIE_CreateMoveList(void *mon, u32 heapId) __attribute__((weak));
extern void *ov010_WAZA_OSHIE_Create(u32 heapId) __attribute__((weak));
extern void *FIELD_STATUS_CreateSubProcCallbackEvent(void *gsys, void *fieldMap, u32 overlayId, void *procData,
                                                     void *procWork, void (*callback)(void *), void *callbackWork)
    __attribute__((weak));
extern void *ov010_SYMBOL_MAP_CreatePokeEventTask(void *gsys, void *fieldMap, void *poke) __attribute__((weak));
extern void *bw_dsref_ov010_gMoveRelearnProcData __attribute__((weak));
extern void *bw_dsref_ov010_gDemo3dProcData __attribute__((weak));
extern void *bw_dsref_ov021_d_021EF78C __attribute__((weak));        /* ov170's ProcData */
extern void *FIELD_STATUS_CreateSubProcNoFadeCallbackEvent(void *gsys, void *fieldMap, u32 overlayId, void *procData,
                                                           void *procWork, void (*callback)(void *), void *callbackWork)
    __attribute__((weak));
extern void *GAME_DATA_GetBoxManager(void *gd) __attribute__((weak));
extern void *GFL_HEAP_Alloc(u32 heapId, u32 size, int clear, const char *site, u16 tag) __attribute__((weak));
extern void *GAME_DATA_GetSaveControl(void *gd) __attribute__((weak));
extern void *SYSTEM_DATA_GetConfig(void *save) __attribute__((weak));
extern unsigned int CONFIG_GetBattleScene(const void *config) __attribute__((weak));
extern void CONFIG_SetBattleScene(void *config, unsigned int value) __attribute__((weak));
extern void *ZUKAN_SAVE_GetFromGameData(void *gd) __attribute__((weak));
extern u32 ZUKAN_SAVE_IsNationalDexEnabled(void *zukan) __attribute__((weak));
extern void *bw_dsref_ov010_gLocalTvtSysProcData __attribute__((weak));
extern void *PMSI_PARAM_Create(u32 inputMode, u32 unused, void *initialSentence, u32 optionFlag, void *saveControl,
                               u32 heapId) __attribute__((weak));
extern void *POKEPARTY_Create(u32 heap) __attribute__((weak));
extern void *ov020_EVENT_MAPCHANGE_CreateFixedZoneEvent(void *gsys, void *fieldMap) __attribute__((weak));
extern void *ov010_TRCARD_SYS_CreateViewWork(void *gameData, u32 heapId, void *canFly) __attribute__((weak));

static void debug_open_done(void *arg)
{
    (void)arg;
}

extern int bw_link_wireless_on(void) __attribute__((weak));        /* sdk/link.h */
extern void *GAME_DATA_GetMyPlayerWork(void *gameData) __attribute__((weak));
extern void *GAME_DATA_GetPlayerPosition(void *playerWork) __attribute__((weak));
extern u16 GAME_DATA_GetPlayerZoneId(const void *playerWork) __attribute__((weak));
extern u32 GAME_DATA_GetPlayerDirectionType(const void *playerWork) __attribute__((weak));
extern void ZONEDATA_SetDirectLocation(void *loc, s32 zoneId, s16 dir, u32 x, u32 y, u32 z) __attribute__((weak));
extern void GAME_DATA_SetSpecialLocation(void *gameData, const void *location) __attribute__((weak));

static void debug_open(void)
{
    static int done, wait;
    static struct { u16 value; u16 pad; void *gameData; } tvt;
    struct BoxParamDbg {
        void *gameData, *boxSave, *party, *myItem, *myStatus;
        int linkMode;
        void *config;
        u32 natDex;
        void *picker;
        int mode;
        u16 result;
        u8 box, slot;
    } *boxp;                            /* BoxParam (ov170/box2_param_types.h) */
    const char *what = ui_getenv("EIDOS_DEBUG_OPEN");
    unsigned a = 0, b2 = 0;
    u8 *gs, *fm, *gd;
    void *ev = NULL;

    if (done || what == NULL || &bw_dsref__GameSystemGlobal == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 330 : 90)) {
        return;
    }
    if (strcmp(what, "union") == 0 && (bw_link_wireless_on == NULL || !bw_link_wireless_on())) {
        /* the receptionist's script asks first whether the console has
         * wireless (APP_ENV_IsWirelessAvailable, which puts the radio on
         * its air); without that the radio's WM_Init fails and the room's
         * pipe (NET_WHPIPE_Create) is left without its beacon work */
        fprintf(stderr, "eidos: debug open union: no wireless (no relay, or EIDOS_NO_LINK)\n");
        done = 1;
        return;
    }
    done = 1;
    gd = *(u8 **)(gs + 0x1C);
    if (sscanf(what, "demo %u", &a) == 1 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
        && &bw_dsref_ov010_gDemo3dProcData != NULL) {
        /* the field closed first (its overlays share the demo's memory: a
         * script closes it before EVENT_FIELD_PROCLINK_CreateCommExitEvent),
         * then the demo with CommProcParam (ov010/event_field_proclink.c):
         * gameSystem 0x00, kind 0x04 (the demo, 1..18), noon */
        static u8 demo_param[0x18];

        memset(demo_param, 0, sizeof demo_param);
        *(void **)(demo_param + 0x00) = gs;
        *(u32 *)(demo_param + 0x04) = a;
        demo_param[0x0D] = 12;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 203, bw_dsref_ov010_gDemo3dProcData, demo_param,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "clear %u", &a) == 1 && ov010_EVENT_GAMECLEAR_Create != NULL) {
        ev = ov010_EVENT_GAMECLEAR_Create(gs, a);
    } else if (sscanf(what, "hof %u", &a) == 1 && ov021_SCRCMD_CreateSubProcEvent != NULL) {
        /* the Hall of Fame viewer (overlay 171), as the script command
         * opens it: DendouViewParams.source 0 the first entry (save block
         * 42), 1 the ring of extra save 8 */
        static u16 hof_result;

        ev = ov021_SCRCMD_CreateSubProcEvent(gs, a, &hof_result);
    } else if (sscanf(what, "trade %u %u", &a, &b2) == 2 && ov021_FLD_TRADE_CreateEvent != NULL) {
        ev = ov021_FLD_TRADE_CreateEvent(gs, a, b2);
    } else if (sscanf(what, "relearn %u", &a) == 1 && ov010_WAZA_OSHIE_CreateMoveList != NULL
               && ov010_WAZA_OSHIE_Create != NULL && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && GAME_DATA_GetMyParty != NULL && POKEPARTY_GetMember != NULL
               && &bw_dsref_ov010_gMoveRelearnProcData != NULL) {
        void *mon = POKEPARTY_GetMember(GAME_DATA_GetMyParty(gd), a);
        u8 *param = (u8 *)ov010_WAZA_OSHIE_Create(4);

        /* MoveRelearnParam: mon 0x00, myStatus 0x04, flags 0x08,
         * gameSystem 0x0C, relearnMoves 0x10, enabled 0x19 */
        *(void **)(param + 0x00) = mon;
        *(void **)(param + 0x04) = GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;
        *(u32 *)(param + 0x08) = 0;
        *(void **)(param + 0x0C) = gs;
        *(void **)(param + 0x10) = ov010_WAZA_OSHIE_CreateMoveList(mon, 4);
        param[0x19] = 1;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 173, bw_dsref_ov010_gMoveRelearnProcData, param,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "tvt %u", &a) == 1 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && &bw_dsref_ov010_gLocalTvtSysProcData != NULL) {
        tvt.value = (u16)a;
        tvt.gameData = gd;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 174, bw_dsref_ov010_gLocalTvtSysProcData, &tvt,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "box %u", &a) == 1 && FIELD_STATUS_CreateSubProcNoFadeCallbackEvent != NULL
               && &bw_dsref_ov021_d_021EF78C != NULL && GAME_DATA_GetBoxManager != NULL && GAME_DATA_GetMyItem != NULL
               && GAME_DATA_GetSaveControl != NULL && SYSTEM_DATA_GetConfig != NULL && GFL_HEAP_Alloc != NULL) {
        /* on the game's heap, as the PC's script command puts it (the
         * recipes read it as a game pointer) */
        boxp = (struct BoxParamDbg *)GFL_HEAP_Alloc(4, sizeof(*boxp), 1, "debug_open", 0);
        boxp->gameData = gd;
        boxp->boxSave = GAME_DATA_GetBoxManager(gd);
        boxp->party = GAME_DATA_GetMyParty(gd);
        boxp->myItem = GAME_DATA_GetMyItem(gd);
        boxp->myStatus = GAME_DATA_GetMyStatus(gd);
        boxp->config = SYSTEM_DATA_GetConfig(GAME_DATA_GetSaveControl(gd));
        boxp->natDex = ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_IsNationalDexEnabled != NULL
                       ? ZUKAN_SAVE_IsNationalDexEnabled(ZUKAN_SAVE_GetFromGameData(gd)) : 0;
        boxp->mode = (int)a;
        ev = FIELD_STATUS_CreateSubProcNoFadeCallbackEvent(gs, fm, 170, bw_dsref_ov021_d_021EF78C, boxp,
                                                           debug_open_done, NULL);
    } else if (strcmp(what, "pokesel") == 0 && ov010_EVENT_POKE_STATUS_CreatePokeSelectEvent != NULL) {
        /* the party list a script opens to take a Pokemon (an in-game
         * trade's, #77: scrcmd_pokemon_fld.c, list mode 3) */
        static u16 decided, slot;

        ev = ov010_EVENT_POKE_STATUS_CreatePokeSelectEvent(gs, &decided, &slot);
    } else if (strcmp(what, "card") == 0 && ov010_TRCARD_SYS_CreateViewWork != NULL
               && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* the Trainer Card, as the field menu's entry opens it (the menu's
         * table in ov010 at 0x021712E0: overlay 111, the card's ProcData at
         * 0x02172614 in Black, EVENT_FIELD_PROCLINK_CreateTrainerCardView's
         * view work: TRCARD_SYS_CreateViewWork(gameData, 4, can fly)) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 111, (void *)(uintptr_t)0x02172614u,
                                                     ov010_TRCARD_SYS_CreateViewWork(gd, 4, (void *)1),
                                                     debug_open_done, NULL);
    } else if (strcmp(what, "psel") == 0 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* the starter screen, as the story's script command opens it (ov010 SCRCMD_PROC_CallWordScreen: overlay
         * 223, gPselProcData at 0x021BC8C4 in Black).  Its record is a pointer to the answer's work; PSEL_Exit
         * also writes the choice in the word after it, past the script's 4-byte record, so this one has 8. */
        static u16 answer;
        static u32 cfg[2];

        cfg[0] = (u32)(uintptr_t)&answer;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 223, (void *)(uintptr_t)0x021BC8C4u, cfg,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "pms %u", &a) == 1 && a <= 2u && PMSI_PARAM_Create != NULL
               && GAME_DATA_GetSaveControl != NULL && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* the easy chat input (ov110) in mode N (0 one word, 1 two words, 2 a sentence), as the field's own
         * interview and greeting scripts start it (ov010 symbol_map.c: PMSI_PARAM_Create on heap 1, the input's
         * ProcData at 0x021C39B8 in Black; gPmsInputProcData, 0x021C39D4, is the Trainer Card's word screen,
         * which takes another record) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 110, (void *)(uintptr_t)0x021C39B8u,
                                                     PMSI_PARAM_Create(a, 0, NULL, 0, GAME_DATA_GetSaveControl(gd), 1),
                                                     debug_open_done, NULL);
    } else if (strcmp(what, "namein") == 0 && ov021_EVENT_NAMEIN_Create != NULL) {
        /* the game's free-text name entry (the beacon message, mode 7) */
        static u16 result;

        ev = ov021_EVENT_NAMEIN_Create(gs, fm, NULL, 7, &result);
    } else if (strcmp(what, "dowsing") == 0 && ov021_FIELD_SUBSCREEN_RequestMode != NULL) {
        void *sub = *(void **)(fm + 0x24);

        if (sub != NULL) {
            (void)ov021_FIELD_SUBSCREEN_RequestMode(sub, 6);
        }
        fprintf(stderr, "eidos: debug open %s\n", what);
        return;
    } else if (strcmp(what, "union") == 0 && ov020_EVENT_MAPCHANGE_CreateFixedZoneEvent != NULL) {
        /* as the receptionist's script does: the place to come back to
         * (SCRCMD_WORK_CmdSetSpecialLocationHere) and flag 0x966, which a
         * continued game reads to start there and not in the room
         * (EVENT_MAPCHANGE_CreateContinueEvent): a save made in the room (a
         * trade's) then loads in the field */
        if (GAME_DATA_GetMyPlayerWork != NULL && GAME_DATA_GetPlayerPosition != NULL
            && GAME_DATA_GetPlayerZoneId != NULL && GAME_DATA_GetPlayerDirectionType != NULL
            && ZONEDATA_SetDirectLocation != NULL && GAME_DATA_SetSpecialLocation != NULL
            && ZONEDATA_SetEventFlag != NULL && GAME_DATA_GetEventWork != NULL) {
            u32 here[16];               /* Location (arm9/zonedata_types.h), 0x1C bytes */
            void *pw = GAME_DATA_GetMyPlayerWork(gd);
            const s32 *pos = (const s32 *)GAME_DATA_GetPlayerPosition(pw);

            memset(here, 0, sizeof here);
            ZONEDATA_SetDirectLocation(here, GAME_DATA_GetPlayerZoneId(pw), (s16)GAME_DATA_GetPlayerDirectionType(pw),
                                       pos[0], pos[1], pos[2]);
            GAME_DATA_SetSpecialLocation(gd, here);
            ZONEDATA_SetEventFlag(GAME_DATA_GetEventWork(gd), 0x966);
        }
        ev = ov020_EVENT_MAPCHANGE_CreateFixedZoneEvent(gs, fm);
    } else if (strcmp(what, "ltrade") == 0 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && GFL_HEAP_Alloc != NULL
               && POKEPARTY_Create != NULL) {
        /* ClubTradeParam (ov006/event_wificlub_types.h): gameData 0x14,
         * party 0x1C; the trade reads up to 0x40 of it */
        u8 *param = (u8 *)GFL_HEAP_Alloc(4, 0x40, 1, "debug_open", 0);

        *(void **)(param + 0x14) = gd;
        *(void **)(param + 0x1C) = POKEPARTY_Create(4);
        /* gPokemonTradeProcData (ov119 0x021E7608, the Union Room's ProcData:
         * ov012 binds its own name for it only while ov012 is loaded) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 119, (void *)(uintptr_t)0x021E7608u, param,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "makeegg %u", &a) == 1 && GAME_DATA_GetMyParty != NULL && POKEPARTY_GetMember != NULL
               && POKE_TOOL_SetPartyValue != NULL) {
        /* party slot S becomes an Egg, nothing more (a Spin Trade needs one) */
        POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(GAME_DATA_GetMyParty(gd), a), 0x4C, 1);
        fprintf(stderr, "eidos: debug open %s\n", what);
        return;
    } else if (sscanf(what, "egg %u", &a) == 1 && ov010_SYMBOL_MAP_CreatePokeEventTask != NULL
               && GAME_DATA_GetMyParty != NULL && POKEPARTY_GetMember != NULL && POKE_TOOL_SetPartyValue != NULL) {
        void *mon = POKEPARTY_GetMember(GAME_DATA_GetMyParty(gd), a);
        POKE_TOOL_SetPartyValue(mon, 0x4C, 1);          /* an Egg */
        ev = ov010_SYMBOL_MAP_CreatePokeEventTask(gs, fm, mon);
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        fprintf(stderr, "eidos: debug open %s\n", what);
    } else {
        fprintf(stderr, "eidos: debug open %s: not available\n", what);
    }
}

/* Tests: "ltrade" runs the trade's offline path, which the retail game
 * never takes for the Union Room (state 1): it skips the step that loads
 * the box icons' graphics (StepLoadBoxIconGfx, on the linked path only),
 * so the test loads them as that step would before the boxes are drawn.
 * TradeWork: stepFunc 0x5EC, vramBuf 0x1184. */
extern void ov119_POKETRADE_PROC_StepSendBoxInfo(void *p) __attribute__((weak));
extern void ov119_POKETRADE_2D_LoadBoxIconGfx(void *p, int box) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepSendAddOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepAddSelectedOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepSendApplyAddOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepApplyAddOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepWipeToBrowse(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepResolveConfirm(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepOpenConfirmMenu(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepResolveReplies(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepWaitCursorSync(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StoreRemoteOffer(void *p, int i, void *src) __attribute__((weak));

static void debug_ltrade(void)
{
    const char *what = ui_getenv("EIDOS_DEBUG_OPEN");
    u8 *gs, *ps, *cur, *w;
    int b;

    if (what == NULL || strcmp(what, "ltrade") != 0 || &bw_dsref__GameSystemGlobal == NULL
        || ov119_POKETRADE_PROC_StepSendBoxInfo == NULL || ov119_POKETRADE_2D_LoadBoxIconGfx == NULL
        || !bw_overlay_is_loaded(119)) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    ps = gs != NULL ? *(u8 **)(gs + 0x08) : NULL;
    cur = ps != NULL ? *(u8 **)(ps + 0x08) : NULL;
    if (cur == NULL || *(u32 *)(cur + 0x04) != 119u || (w = *(u8 **)(cur + 0x14)) == NULL) {
        return;
    }
    /* no partner: its name is the player's, its offers the player's own */
    *(void **)(w + 0x834) = *(void **)(w + 0x830);
    if (ov119_POKETRADE_NEGO_StoreRemoteOffer != NULL
        && *(uintptr_t *)(w + 0x5EC) == (uintptr_t)ov119_POKETRADE_NEGO_StepWipeToBrowse) {
        for (b = 0; b < 3; b++) {
            void *own = *(void **)(w + 0xFD8 + 4u * (u32)b), *peer = *(void **)(w + 0xFD8 + 12u + 4u * (u32)b);

            if (own != NULL && peer == NULL && *(int *)(w + 0xFA4 + 4u * (u32)b) != -1) {
                ov119_POKETRADE_NEGO_StoreRemoteOffer(w, b, own);
            }
        }
    }
    /* the steps that send to the partner wait for the link; offline they
     * go on as a sent message would */
    {
        static void (*const pairs[][2])(void *) = {
            { ov119_POKETRADE_PROC_StepSendAddOffer, ov119_POKETRADE_PROC_StepAddSelectedOffer },
            { ov119_POKETRADE_PROC_StepSendApplyAddOffer, ov119_POKETRADE_PROC_StepApplyAddOffer },
            /* both chose (offline the link's id is not 0 or 1) */
            { ov119_POKETRADE_NEGO_StepResolveConfirm, ov119_POKETRADE_NEGO_StepOpenConfirmMenu },
        };
        u32 i;

        for (i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
            if (pairs[i][0] != NULL && *(uintptr_t *)(w + 0x5EC) == (uintptr_t)pairs[i][0]) {
                *(uintptr_t *)(w + 0x5EC) = (uintptr_t)pairs[i][1];
            }
        }
    }
    /* both agreed to trade (choice[] 0x11E0: 13 each) */
    if (ov119_POKETRADE_NEGO_StepResolveReplies != NULL && ov119_POKETRADE_PROC_StepWaitCursorSync != NULL
        && *(uintptr_t *)(w + 0x5EC) == (uintptr_t)ov119_POKETRADE_NEGO_StepResolveReplies && w[0x11E0] == 13) {
        *(uintptr_t *)(w + 0x5EC) = (uintptr_t)ov119_POKETRADE_PROC_StepWaitCursorSync;
    }
    if (*(uintptr_t *)(w + 0x5EC) == (uintptr_t)ov119_POKETRADE_PROC_StepSendBoxInfo && *(void **)(w + 0x1184) == NULL) {
        for (b = 0; b <= 24; b++) {
            ov119_POKETRADE_2D_LoadBoxIconGfx(w, b);
        }
    }
}

/* Tests: EIDOS_DEBUG_SEEK=FRAME walks the player, from that frame on, to
 * the nearest other person on the map and talks to them (A), as a player
 * would: one step every few frames toward them, then a turn and A when next
 * to them.  It stops once an event runs (the talk started).  For link
 * tests in the Union Room, where the other players wander. */
extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) __attribute__((weak));
extern int ov010_FLDMMDL_SysSearchUseMmdl(const void *sys, void **out, u32 *iter) __attribute__((weak));
extern void *ov010_FLDMMDL_SysSearchPlayer(void *sys) __attribute__((weak));
extern void ov010_FLDMMDL_GetGridNowPos(const void *mmdl, s16 *out) __attribute__((weak));

/* EIDOS_LIVE_LOG=1: the field's moving objects (their id, object code and place), once in each zone, a few
 * seconds after it is entered.  For finding the object behind something the field shows. */
extern u16 ov010_FLDMMDL_GetObjId(void *mmdl) __attribute__((weak));
extern u16 ov010_FLDMMDL_GetObjCode(void *mmdl) __attribute__((weak));
extern void ov010_FLDMMDL_GetPos(const void *mmdl, s32 *out) __attribute__((weak));

static void live_objects_log(void)
{
    static unsigned last_zone = 0xFFFFu;
    static int seen, said;
    unsigned zone;
    u8 *gs, *fm, *gd;
    const u8 *pw;
    void *sys, *o;
    u32 iter = 0;

    if (ui_getenv("EIDOS_LIVE_LOG") == NULL || ov021_FIELDMAP_GetMmdlSys == NULL || ov010_FLDMMDL_SysSearchUseMmdl == NULL
        || ov010_FLDMMDL_GetObjId == NULL || ov010_FLDMMDL_GetObjCode == NULL || ov010_FLDMMDL_GetPos == NULL
        || &bw_dsref__GameSystemGlobal == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || (sys = ov021_FIELDMAP_GetMmdlSys(fm)) == NULL) {
        return;                         /* not in the field */
    }
    gd = *(u8 **)(gs + 0x1C);
    pw = gd + 4 + 4 * 0x44;
    zone = (unsigned)(pw[0] | (pw[1] << 8));
    if (zone != last_zone) {
        last_zone = zone;
        seen = 0;
        said = 0;
    }
    if (said || ++seen <= 200) {
        return;
    }
    said = 1;
    while (ov010_FLDMMDL_SysSearchUseMmdl(sys, &o, &iter)) {
        s32 q[3] = { 0, 0, 0 };

        ov010_FLDMMDL_GetPos(o, q);
        fprintf(stderr, "eidos: field object id %u code %u at (%.0f, %.0f, %.0f) zone %u\n", (unsigned)ov010_FLDMMDL_GetObjId(o),
                (unsigned)ov010_FLDMMDL_GetObjCode(o), q[0] / 4096.0, q[1] / 4096.0, q[2] / 4096.0, zone);
    }
}

static void debug_seek(u32 frame)
{
    static u32 next;
    static int done;
    const char *at = ui_getenv("EIDOS_DEBUG_SEEK");
    u8 *gs, *fm;
    void *sys, *me, *o, *best = NULL;
    u32 iter = 0;
    s16 p[3], q[3], b[3] = { 0, 0, 0 };
    int bd = 1 << 30, dx, dz;

    if (done || at == NULL || frame < (u32)atoi(at) || frame < next || ov021_FIELDMAP_GetMmdlSys == NULL
        || ov010_FLDMMDL_SysSearchUseMmdl == NULL || ov010_FLDMMDL_SysSearchPlayer == NULL
        || ov010_FLDMMDL_GetGridNowPos == NULL || &bw_dsref__GameSystemGlobal == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || (sys = ov021_FIELDMAP_GetMmdlSys(fm)) == NULL || (me = ov010_FLDMMDL_SysSearchPlayer(sys)) == NULL) {
        return;
    }
    if (GAMESYSTEM_GetEvent != NULL && GAMESYSTEM_GetEvent(gs) != NULL) {
        if (next != 0) {
            done = 1;               /* the talk started */
            fprintf(stderr, "eidos: debug seek: talking\n");
        }
        return;
    }
    ov010_FLDMMDL_GetGridNowPos(me, p);
    while (ov010_FLDMMDL_SysSearchUseMmdl(sys, &o, &iter)) {
        int d;

        if (o == me) {
            continue;
        }
        ov010_FLDMMDL_GetGridNowPos(o, q);
        d = abs(q[0] - p[0]) + abs(q[2] - p[2]);
        if (d < bd) {
            bd = d;
            best = o;
            b[0] = q[0];
            b[2] = q[2];
        }
    }
    if (best == NULL) {
        return;
    }
    dx = b[0] - p[0];
    dz = b[2] - p[2];
    if (bd == 1) {
        u32 dir = dx > 0 ? BW_KEY_RIGHT : dx < 0 ? BW_KEY_LEFT : dz > 0 ? BW_KEY_DOWN : BW_KEY_UP;

        eidos_ui_press(dir, 2);     /* face them */
        next = frame + 8;
        done = 0;
        {
            static int turned;

            if (ui_textbox_field_active(fm)) {
                done = 1;           /* the talk is up: its menus follow */
                fprintf(stderr, "eidos: debug seek: talking\n");
                return;
            }
            if (turned++ > 0) {
                eidos_ui_press(BW_KEY_A, 3);
                next = frame + 30;
            }
        }
        return;
    }
    eidos_ui_press(abs(dx) >= abs(dz) ? (dx > 0 ? BW_KEY_RIGHT : BW_KEY_LEFT) : (dz > 0 ? BW_KEY_DOWN : BW_KEY_UP), 8);
    next = frame + 14;
}

/* Tests: EIDOS_DEBUG_MOVE moves the player by the game's own buttons, a
 * comma-separated list of steps run in order, each from its frame on and
 * not before the one before it is done:
 *   "F:face:D"      turn to D (up, down, left, right) without a step
 *   "F:walk:D:N"    walk N tiles toward D
 *   "F:tile:X:Z"    walk to tile (X, Z), the longer axis first
 *   "F:a"           press A (talk to who is in front, read a sign)
 * F 0 means as soon as the step before is done.  Each step logs where the
 * player stands when it ends; a walk the player cannot finish (a wall, a
 * person, an event) stops after 60 frames without a step and says so. */
extern u16 ov010_FLDMMDL_GetDirDisp(const void *mmdl) __attribute__((weak));

typedef struct DebugMove { u32 frame; int kind, dir, n, x, z; } DebugMove;
enum { DM_FACE, DM_WALK, DM_TILE, DM_A };

/* A direction: the word (up, down, left, right) or its letter (U D L R). */
static int dm_dir(const char *s)
{
    if (strncmp(s, "up", 2) == 0 || strncmp(s, "down", 4) == 0 || strncmp(s, "left", 4) == 0 ||
        strncmp(s, "right", 5) == 0) {
        return s[0] == 'u' ? 0 : s[0] == 'd' ? 1 : s[0] == 'l' ? 2 : 3;
    }
    if ((s[0] == 'U' || s[0] == 'D' || s[0] == 'L' || s[0] == 'R') && (s[1] == '\0' || s[1] == ':')) {
        return s[0] == 'U' ? 0 : s[0] == 'D' ? 1 : s[0] == 'L' ? 2 : 3;
    }
    return -1;
}

static void debug_move(u32 frame)
{
    static DebugMove steps[64];
    static int nsteps = -1, cur, started, tx, tz, stuck_since;
    static s16 last[3];
    static const u32 keys[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
    static const int ddx[4] = { 0, 0, -1, 1 }, ddz[4] = { -1, 1, 0, 0 };
    const char *s = ui_getenv("EIDOS_DEBUG_MOVE");
    u8 *gs, *fm;
    void *sys, *me;
    s16 p[3];
    DebugMove *m;

    if (s == NULL || ov021_FIELDMAP_GetMmdlSys == NULL || ov010_FLDMMDL_SysSearchPlayer == NULL
        || ov010_FLDMMDL_GetGridNowPos == NULL || ov010_FLDMMDL_GetDirDisp == NULL
        || &bw_dsref__GameSystemGlobal == NULL) {
        return;
    }
    if (nsteps < 0) {
        char buf[32];

        nsteps = 0;
        while (*s != '\0' && nsteps < 64) {
            const char *e = strchr(s, ',');
            size_t len = e != NULL ? (size_t)(e - s) : strlen(s);
            unsigned f = 0;
            int a = 0, b = 0;

            if (len >= sizeof buf) {
                len = sizeof buf - 1;
            }
            memcpy(buf, s, len);
            buf[len] = '\0';
            m = &steps[nsteps];
            memset(m, 0, sizeof *m);
            if (sscanf(buf, "%u:face:%*s", &f) == 1 && strstr(buf, ":face:") != NULL) {
                m->kind = DM_FACE;
                m->dir = dm_dir(strstr(buf, ":face:") + 6);
            } else if (sscanf(buf, "%u:tile:%d:%d", &f, &a, &b) == 3) {
                m->kind = DM_TILE;
                m->x = a;
                m->z = b;
            } else if (strstr(buf, ":walk:") != NULL && sscanf(buf, "%u", &f) == 1) {
                const char *d = strstr(buf, ":walk:") + 6, *c = strchr(d, ':');

                m->kind = DM_WALK;
                m->dir = dm_dir(d);
                m->n = c != NULL ? atoi(c + 1) : 1;
            } else if (sscanf(buf, "%u:a", &f) == 1 && strstr(buf, ":a") != NULL) {
                m->kind = DM_A;
            } else {
                fprintf(stderr, "eidos: debug move: cannot read '%s'\n", buf);
                f = 0xFFFFFFFFu;
            }
            m->frame = f;
            if (f != 0xFFFFFFFFu && (m->kind == DM_A || m->kind == DM_TILE || m->dir >= 0)) {
                nsteps++;
            } else if (f != 0xFFFFFFFFu) {
                fprintf(stderr, "eidos: debug move: no direction in '%s' (up, down, left, right or U D L R)\n", buf);
            }
            s += len;
            if (*s == ',') {
                s++;
            }
        }
    }
    if (ui_getenv("EIDOS_DEBUG_MOVE_TRACE") != NULL && frame % 500u == 0u) {
        fprintf(stderr, "eidos: debug move trace: input frame %u, step %d of %d (at %u)\n", (unsigned)frame, cur,
                nsteps, cur < nsteps ? (unsigned)steps[cur].frame : 0u);
    }
    /* EIDOS_DEBUG_MOVE_WHEN: the steps' frames count from when it opens */
    if (ui_getenv("EIDOS_DEBUG_MOVE_WHEN") != NULL) {
        static int open;
        static u32 base;

        if (!open) {
            if (!debug_when("EIDOS_DEBUG_MOVE_WHEN")) {
                return;
            }
            open = 1;
            base = frame;
            fprintf(stderr, "eidos: debug move: %s at frame %u\n", ui_getenv("EIDOS_DEBUG_MOVE_WHEN"), (unsigned)frame);
        }
        frame -= base;
    }
    if (cur >= nsteps || frame < steps[cur].frame) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || (sys = ov021_FIELDMAP_GetMmdlSys(fm)) == NULL || (me = ov010_FLDMMDL_SysSearchPlayer(sys)) == NULL) {
        return;
    }
    m = &steps[cur];
    ov010_FLDMMDL_GetGridNowPos(me, p);
    if (!started) {
        started = 1;
        stuck_since = (int)frame;
        last[0] = p[0];
        last[2] = p[2];
        if (m->kind == DM_WALK) {
            tx = p[0] + ddx[m->dir] * m->n;
            tz = p[2] + ddz[m->dir] * m->n;
        } else {
            tx = m->x;
            tz = m->z;
        }
    }
    if (p[0] != last[0] || p[2] != last[2]) {
        last[0] = p[0];
        last[2] = p[2];
        stuck_since = (int)frame;
    }
    switch (m->kind) {
    case DM_A:
        eidos_ui_press(BW_KEY_A, 3);
        break;
    case DM_FACE:
        if ((int)ov010_FLDMMDL_GetDirDisp(me) != m->dir) {
            if ((int)frame - stuck_since > 60) {
                break;
            }
            if (((int)frame - stuck_since) % 8 == 0) {
                eidos_ui_press(keys[m->dir], 2);    /* a tap turns in place */
            }
            return;
        }
        break;
    default: {
        int dx = tx - p[0], dz = tz - p[2], d;

        if ((dx != 0 || dz != 0) && (int)frame - stuck_since <= 60) {
            d = abs(dx) >= abs(dz) ? (dx > 0 ? 3 : 2) : (dz > 0 ? 1 : 0);
            eidos_ui_press(keys[d], 2);
            return;
        }
        break;
    }
    }
    {
        /* the player's own place in the world (a rail map keeps no tile) */
        s32 wp[3] = { 0, 0, 0 };

        if (ov010_FLDMMDL_GetPos != NULL) {
            ov010_FLDMMDL_GetPos(me, wp);
            fprintf(stderr, "eidos: debug move place (%.1f, %.1f, %.1f)\n", wp[0] / 4096.0, wp[1] / 4096.0, wp[2] / 4096.0);
        }
    }
    fprintf(stderr, "eidos: debug move %d at %u: tile (%d, %d) facing %d%s\n", cur, (unsigned)frame, p[0], p[2],
            (int)ov010_FLDMMDL_GetDirDisp(me),
            (m->kind == DM_WALK || m->kind == DM_TILE) && (p[0] != tx || p[2] != tz) ? ", blocked"
            : m->kind == DM_FACE && (int)ov010_FLDMMDL_GetDirDisp(me) != m->dir ? ", could not turn" : "");
    cur++;
    started = 0;
}

/* EIDOS_DEBUG_BATTLE="wild SPECIES LEVEL" or "trainer ID" (the spot
 * editor's Preview in game, tools/spot-editor; EIDOS_DEBUG_FOES replaces
 * the trainer's team, as EIDOS_DEBUG_PARTY the player's): starts that battle through
 * the game's own functions once the field has run 90 frames with no event
 * (after EIDOS_DEBUG_WARP's arrival when both are set). */
extern void *ov021_FIELDMAP_GetEncount(void *fieldMap) __attribute__((weak));
extern void *ov021_FIELD_ENCOUNT_StartScriptedWild(void *encount, u16 species, u8 level, u32 flags) __attribute__((weak));
extern void *ov021_EVENT_FIELDMAP_CONTROL_StartFadeIn(void *gsys, void *fieldMap, int effect, int skipWait, int restoreBg,
                                                      u8 seasonShown, u8 seasonTarget) __attribute__((weak));
extern void ov021_FIELD_ENCOUNT_SetupTrainerBattle(void *encount, void *btlSetup, u32 rule, u32 partnerId, u32 trainerId1,
                                                   u32 trainerId2, u16 heapId) __attribute__((weak));
extern void *BTL_SETUP_Create(u32 heapId) __attribute__((weak));
extern void *ov010_EVENT_BATTLE_CreateScriptedBattle(void *gsys, void *fieldMap, void *btlSetup, int returnImmediately,
                                                     int effectId) __attribute__((weak));
extern int ov010_EVENT_TRAINER_IsDoubleBattle(int trainerId) __attribute__((weak));
extern int ov010_EVENT_TRAINER_GetBattleType(int trainerId) __attribute__((weak));

/* A trainer's battle rule, as the scripts pass it (EVENT_TRAINER_
 * GetBattleType: 0 single, 1 double, 2 triple, 3 rotation). */
static int debug_trainer_rule(unsigned id)
{
    if (ov010_EVENT_TRAINER_GetBattleType != NULL) {
        int t = ov010_EVENT_TRAINER_GetBattleType((int)id);

        return t >= 0 && t <= 3 ? t : 0;
    }
    return ov010_EVENT_TRAINER_IsDoubleBattle != NULL && ov010_EVENT_TRAINER_IsDoubleBattle((int)id);
}
extern void *GAME_EVENT_GetWork(void *event) __attribute__((weak));
extern void *ov010_EVENT_BATTLE_CreateEncounterTask(void *gsys, void *fieldMap, int rule, int partnerId,
                                                    int trainerId1, int trainerId2, int options)
    __attribute__((weak));

static int g_debug_battle_started;

int eidos_ui_debug_battle_started(void)
{
    return g_debug_battle_started;
}

/* eidos --preview-move ID (sdk/move_anims.h): once the preview's battle
 * is at its command screen, the move's animation from the first Pokemon
 * on the second, played again each time the battle view is idle for 45
 * frames, until the window closes.  The request is the battle view's own
 * (ov094 BTLV_EFFECT_StartEffectWithRequest, the layout of
 * BtlvEffScriptRequest), so no turn runs: nobody takes damage. */
extern void ov094_BTLV_EFFECT_StartEffectWithRequest(const void *request) __attribute__((weak));
extern int ov094_BTLV_EFFECT_IsBusy(void) __attribute__((weak));

static void debug_preview(void)
{
    static u32 idle;
    struct {
        u16 scriptId;
        u8 pad[2];
        int attackerPos, defenderPos;
        u8 variant, option, pad2[2];
        int kind;
    } req;
    u32 move = bw_preview_move();

    if (move == 0 || strcmp(g_scene, "battle_action") != 0 || ov094_BTLV_EFFECT_StartEffectWithRequest == NULL
        || ov094_BTLV_EFFECT_IsBusy == NULL || ov094_BTLV_EFFECT_IsBusy()) {
        idle = 0;
        return;
    }
    if (++idle < 45) {
        return;
    }
    idle = 0;
    memset(&req, 0, sizeof req);
    req.scriptId = (u16)bw_move_anim_request(move);
    req.attackerPos = 0;
    req.defenderPos = 1;
    ov094_BTLV_EFFECT_StartEffectWithRequest(&req);
}

static void debug_battle(void)
{
    static int done, wait, fade_back;
    const char *what = ui_getenv("EIDOS_DEBUG_BATTLE");
    unsigned a1 = 0, a2 = 5;
    u8 *gs;
    void *fm, *enc, *ev = NULL;

    /* the style chooser's preview: the same start, asked for by its way to
     * the battle screen (again each time; not once the way is over) */
    if (g_try == 0) {
        g_try_what = NULL;
    } else if (g_try_battle) {
        g_try_battle = 0;
        g_try_what = "trainer 33";
        done = 0;
        fade_back = 0;
        wait = 80;
    } else if (g_try_what != NULL && (!g_try_moving || g_try_goal != TRY_BATTLE)) {
        done = 1;
    }
    if (g_try_what != NULL) {
        what = g_try_what;
    }

    /* A scripted wild battle leaves the screen black: the script that
     * starts one fades the field back in itself.  Without a script, once the
     * battle's events are over, the field fades in the way the game's own
     * battle end does (EVENT_BATTLE_ProcScriptedBattle). */
    if (done && fade_back && ov021_EVENT_FIELDMAP_CONTROL_StartFadeIn != NULL) {
        gs = *(u8 **)bw_dsref__GameSystemGlobal;
        fm = gs != NULL ? *(void **)(gs + 0x20) : NULL;
        if (fm != NULL && GAMESYSTEM_GetEvent(gs) == NULL) {
            fade_back = 0;
            ev = ov021_EVENT_FIELDMAP_CONTROL_StartFadeIn(gs, fm, 0, 0, 1, 0, 0);
            if (ev != NULL) {
                GAMESYSTEM_SetEvent(gs, ev);
            }
        }
        return;
    }
    {
        /* EIDOS_DEBUG_BATTLE_AGAIN=N (tests): the battle starts N more times, each once the field is quiet again
         * after the one before (a second battle in one session, in the same place) */
        static int again = -1;

        if (again < 0) {
            const char *e = ui_getenv("EIDOS_DEBUG_BATTLE_AGAIN");

            again = e != NULL ? atoi(e) : 0;
        }
        if (done && again > 0 && g_try_what == NULL) {
            again--;
            done = 0;
            wait = 0;
        }
    }

    if (done || what == NULL || &bw_dsref__GameSystemGlobal == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || ov021_FIELDMAP_GetEncount == NULL) {
        return;
    }
    gs = *(u8 **)bw_dsref__GameSystemGlobal;
    fm = gs != NULL ? *(void **)(gs + 0x20) : NULL;
    {
        /* EIDOS_DEBUG_BATTLE_SCENE=N: the game's own Battle Scene option
         * (the save's; with it off a battle shows no move animations) */
        static int scene_done;
        const char *sc = ui_getenv("EIDOS_DEBUG_BATTLE_SCENE");

        if (!scene_done && sc != NULL && gs != NULL && *(u8 **)(gs + 0x1C) != NULL
            && GAME_DATA_GetSaveControl != NULL && SYSTEM_DATA_GetConfig != NULL
            && CONFIG_SetBattleScene != NULL && CONFIG_GetBattleScene != NULL) {
            void *cfg = SYSTEM_DATA_GetConfig(GAME_DATA_GetSaveControl(*(u8 **)(gs + 0x1C)));

            scene_done = 1;
            fprintf(stderr, "eidos: debug battle scene: was %u, set %d\n", CONFIG_GetBattleScene(cfg), atoi(sc));
            CONFIG_SetBattleScene(cfg, (unsigned)atoi(sc));
        }
    }
    if (fm == NULL || GAMESYSTEM_GetEvent(gs) != NULL || !debug_when("EIDOS_DEBUG_WHEN")) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 330 : 90)) {
        return;
    }
    done = 1;
    enc = ov021_FIELDMAP_GetEncount(fm);
    if (enc == NULL) {
        return;
    }
    if (sscanf(what, "wild %u", &a1) == 1 && ov021_FIELD_ENCOUNT_StartScriptedWild != NULL) {
        unsigned wform = 0;
        int wshiny = 0;
        const char *p = what + 4;

        /* "wild SPECIES[.FORM][s] LEVEL": the wild Pokemon in that form,
         * shiny with an "s" */
        a1 = (unsigned)strtoul(p, (char **)&p, 10);
        if (*p == '.') {
            wform = (unsigned)strtoul(p + 1, (char **)&p, 10);
        }
        if (*p == 's') {
            wshiny = 1;
            p++;
        }
        a2 = (unsigned)strtoul(p, (char **)&p, 10);
        ev = ov021_FIELD_ENCOUNT_StartScriptedWild(enc, (u16)a1, (u8)a2, 0);
        fade_back = ev != NULL;
        if (ev != NULL && ui_getenv("EIDOS_DEBUG_FOE_MOVES") != NULL && GAME_EVENT_GetWork != NULL
            && POKEPARTY_GetMember != NULL && POKE_TOOL_SetMoveSlot != NULL) {
            /* EIDOS_DEBUG_FOE_MOVES="move,move,move,move": the wild Pokemon's moves, slot by slot (0 keeps a
             * slot's move), each with its full PP, as EIDOS_DEBUG_MOVES does for the party's first member */
            void *bs = *(void **)((u8 *)GAME_EVENT_GetWork(ev) + 0x04);
            void *party = bs != NULL ? *(void **)((u8 *)bs + 0x28) : NULL;
            const char *m = ui_getenv("EIDOS_DEBUG_FOE_MOVES");
            u32 slot;

            for (slot = 0; party != NULL && slot < 4 && *m != '\0'; slot++) {
                u32 move = (u32)strtoul(m, (char **)&m, 10);

                if (move != 0u) {
                    POKE_TOOL_SetMoveSlot(POKEPARTY_GetMember(party, 0), (u16)move, slot);
                    fprintf(stderr, "eidos: debug foe move slot %u = move %u\n", (unsigned)slot, (unsigned)move);
                }
                while (*m == ',' || *m == ' ') {
                    m++;
                }
            }
        }
        if (ev != NULL && (wform != 0 || wshiny) && GAME_EVENT_GetWork != NULL && POKEPARTY_GetMember != NULL
            && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
            /* ScriptedBattleArgs.btlSetup (+0x04, ov010 event_battle.c), its
             * foes' party (BattleSetupParam.party[1], +0x28) */
            void *bs = *(void **)((u8 *)GAME_EVENT_GetWork(ev) + 0x04);
            void *party = bs != NULL ? *(void **)((u8 *)bs + 0x28) : NULL;

            if (party != NULL) {
                void *mon = POKEPARTY_GetMember(party, 0);

                if (wshiny && POKE_TOOL_GetPartyValue != NULL) {
                    /* made again with a shiny personality for its own trainer id */
                    debug_setup_mon(mon, (u16)a1, (u16)a2, (u32)POKE_TOOL_GetPartyValue(mon, 7u, 0), 1);
                }
                if (wform != 0) {
                    POKE_TOOL_SetPartyValue(mon, DEBUG_PARAM_FORM, (uintptr_t)wform);
                }
                POKE_TOOL_CalcParam(mon);
            }
        }
    } else if (sscanf(what, "trainer %u", &a1) == 1 && ui_getenv("EIDOS_DEBUG_FOES") == NULL &&
               ov010_EVENT_BATTLE_CreateEncounterTask != NULL) {
        /* as a trainer's own battle: the trainer's encounter effect and
         * music (EVENT_BATTLE_CreateEncounterTask), with its own rule:
         * single, double, triple or rotation (its record's type) */
        ev = ov010_EVENT_BATTLE_CreateEncounterTask(gs, fm, debug_trainer_rule(a1), 0, (int)a1, 0, 0);
        /* The encounter task is a script's (BattleTask.isScripted, +0x14,
         * src/game/ov010/event_battle.c): on a loss it hands back to the
         * trainer's script, which blacks the player out.  Started here with
         * no script, a loss would leave no event and no field and the game
         * ends (GAMESYSTEM_ProcEnd resets to the title).  As a wild
         * encounter's task, it runs the whiteout itself. */
        if (ev != NULL && GAME_EVENT_GetWork != NULL) {
            *(u32 *)((u8 *)GAME_EVENT_GetWork(ev) + 0x14) = 0u;
        }
    } else if (sscanf(what, "trainer %u", &a1) == 1 && BTL_SETUP_Create != NULL
               && ov021_FIELD_ENCOUNT_SetupTrainerBattle != NULL && ov010_EVENT_BATTLE_CreateScriptedBattle != NULL) {
        void *bs = BTL_SETUP_Create(4);

        ov021_FIELD_ENCOUNT_SetupTrainerBattle(enc, bs, (u32)debug_trainer_rule(a1), 0, a1, 0, 4);
        /* EIDOS_DEBUG_FOES="species,species,...": the trainer's team becomes
         * fresh Pokemon of those species (BattleSetupParam.party[1], +0x28);
         * "species.form" gives a form */
        if (ui_getenv("EIDOS_DEBUG_FOES") != NULL && POKE_TOOL_SetupPartyParam != NULL &&
            POKEPARTY_GetMember != NULL && POKEPARTY_GetCount != NULL) {
            const char *list = ui_getenv("EIDOS_DEBUG_FOES");
            void *party = *(void **)((u8 *)bs + 0x28);
            u16 lv = (u16)(ui_getenv("EIDOS_DEBUG_LEVEL") ? atoi(ui_getenv("EIDOS_DEBUG_LEVEL")) : 50);
            u32 i, n = party != NULL ? POKEPARTY_GetCount(party) : 0;

            for (i = 0; i < n && *list != '\0'; i++) {
                u16 sp = (u16)strtoul(list, (char **)&list, 10);
                u32 form = 0;
                int shiny = 0;

                if (*list == '.') {
                    form = (u32)strtoul(list + 1, (char **)&list, 10);     /* "species.form" */
                }
                if (*list == 's') {
                    shiny = 1;                                              /* "species[.form]s" */
                    list++;
                }
                if (sp != 0) {
                    debug_setup_mon(POKEPARTY_GetMember(party, i), sp, lv, 0, shiny);
                    if (form != 0 && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
                        POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(party, i), DEBUG_PARAM_FORM, (uintptr_t)form);
                        POKE_TOOL_CalcParam(POKEPARTY_GetMember(party, i));
                    }
                }
                while (*list == ',' || *list == ' ') {
                    list++;
                }
            }
        }
        ev = ov010_EVENT_BATTLE_CreateScriptedBattle(gs, fm, bs, 0, 0);
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        g_debug_battle_started = 1;
        fprintf(stderr, "eidos: debug battle: %s (input frame %u)\n", what, (unsigned)bw_input_frame_number());
    }
}

/*
 * EIDOS_BATTLE_ONLY (the spot editor's Preview): no logos, no title, no
 * save, no field: on the first frame a battle is built in memory and the
 * battle module runs on top of everything else, the way an encounter starts
 * it (GAME_EVENT_CallProc of ov093 with a battle setup).  The player is
 * fresh game data with the party EIDOS_DEBUG_PARTY names (at
 * EIDOS_DEBUG_LEVEL); EIDOS_DEBUG_BATTLE is "trainer N" (single or double
 * as the trainer is) or "wild SPECIES LEVEL"; EIDOS_DEBUG_BMAP_AT gives the
 * place (its zone, season and hour go to the battle's situation).
 */
struct BoSituation {                    /* src/game/arm9/btl_setup_types.h's FieldSituation */
    int bgType, bgAttr;
    u8 weather, season;
    u16 zoneId;
    u8 hour, minute;
};
extern void GFL_HEAP_CreateChildHeap(u32 parent, u32 heapId, u32 size) __attribute__((weak));
extern void *GAME_DATA_Create(u16 heapId) __attribute__((weak));
extern void ZONEDATA_Init(u16 heapId) __attribute__((weak));
extern void *POKE_TOOL_Create(u16 species, u16 level, u64 otId, u16 heapId) __attribute__((weak));
extern void *POKEPARTY_Create(u32 heapId) __attribute__((weak));
extern void POKEPARTY_Init(void *party) __attribute__((weak));
extern u32 POKEPARTY_Add(void *party, const void *member) __attribute__((weak));
extern void BTL_SETUP_InitFieldSituation(struct BoSituation *sit) __attribute__((weak));
extern void BTL_SETUP_SetupTrainerSingle(void *bs, void *gd, const struct BoSituation *sit, u32 trainerId,
                                         u16 heapId) __attribute__((weak));
extern void BTL_SETUP_SetupTrainerDouble(void *bs, void *gd, const struct BoSituation *sit, u32 trainerId,
                                         u16 heapId) __attribute__((weak));
extern void BTL_SETUP_SetupWild(void *bs, void *gd, void *wildParty, const struct BoSituation *sit, u32 rule,
                                u16 heapId) __attribute__((weak));
extern void PROCSYS_PushGlobal(u32 overlayId, const void *procData, void *param) __attribute__((weak));
extern void *bw_dsref_ov010_d_021EFDAC __attribute__((weak));   /* the battle's ProcData (ov093) */
extern void *bw_dsref_ov010_ov093_id __attribute__((weak));     /* its overlay */

static int g_battle_only_done;

/* The proc on show (the global ProcSys's current one, +0x08): its overlay. */
extern void *g_ProcSys __attribute__((weak));
extern void *bw_dsref_g_ProcSys __attribute__((weak));

static int current_overlay(void)
{
    void *sys = &g_ProcSys != NULL ? g_ProcSys
              : &bw_dsref_g_ProcSys != NULL && bw_dsref_g_ProcSys != NULL ? *(void **)bw_dsref_g_ProcSys : NULL;
    const u8 *proc;

    if (sys == NULL || (proc = *(const u8 *const *)((const u8 *)sys + 0x08)) == NULL) {
        return -1;
    }
    return (int)*(const u32 *)(proc + sizeof(void *));
}

/* Battle only: the battle is over when its module gives the screen back;
 * the game ends there (the logos under it are not wanted). */
static void battle_only_watch(void)
{
    static int seen;
    int ov;

    if (!g_battle_only_done || !g_debug_battle_started) {
        return;
    }
    ov = current_overlay();
    if (ov == 93) {
        seen = 1;
    } else if (seen && ov >= 0) {
        fprintf(stderr, "eidos: battle only: the battle is over\n");
        fflush(stderr);
        exit(0);
    }
}

int eidos_ui_battle_only(void)
{
    const char *v = ui_getenv("EIDOS_BATTLE_ONLY");

    return v != NULL && *v != '\0' && strcmp(v, "0") != 0;
}

static void battle_only(void)
{
    const char *what = ui_getenv("EIDOS_DEBUG_BATTLE"), *list = ui_getenv("EIDOS_DEBUG_PARTY");
    const char *at = ui_getenv("EIDOS_DEBUG_BMAP_AT");
    u16 lv = (u16)(ui_getenv("EIDOS_DEBUG_LEVEL") ? atoi(ui_getenv("EIDOS_DEBUG_LEVEL")) : 50);
    struct BoSituation sit;
    unsigned a1 = 0, a2 = 5, zone, season, hour;
    float x, z;
    void *gd, *party, *bs;

    if (g_battle_only_done || !eidos_ui_battle_only() || what == NULL) {
        return;
    }
    g_battle_only_done = 1;
    if (GFL_HEAP_CreateChildHeap == NULL || GAME_DATA_Create == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_Create == NULL || POKEPARTY_Add == NULL || BTL_SETUP_Create == NULL
        || BTL_SETUP_InitFieldSituation == NULL || PROCSYS_PushGlobal == NULL
        || &bw_dsref_ov010_d_021EFDAC == NULL || bw_dsref_ov010_d_021EFDAC == NULL) {
        fprintf(stderr, "eidos: battle only: the battle calls are not in this build\n");
        return;
    }
    /* the game system's own heaps (GAMESYSTEM_ProcInit makes them the same way) */
    GFL_HEAP_CreateChildHeap(1, 3, 0xa << 12);
    GFL_HEAP_CreateChildHeap(1, 4, 4 << 14);
    gd = GAME_DATA_Create(3);
    if (ZONEDATA_Init != NULL) {
        ZONEDATA_Init(3);               /* the zone table (the battle's lights read it) */
    }
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    /* the player's party: the species named, at the level asked (the game
     * data starts from the save's: emptied first) */
    if (POKEPARTY_Init != NULL) {
        POKEPARTY_Init(party);
    }
    while (list != NULL && *list != '\0' && (POKEPARTY_GetCount == NULL || POKEPARTY_GetCount(party) < 6)) {
        u16 sp = (u16)strtoul(list, (char **)&list, 10);

        if (sp != 0) {
            (void)POKEPARTY_Add(party, POKE_TOOL_Create(sp, lv, 0, 4));
        }
        /* (to the next member: a ":level" the other switch's form has is passed over, not read; the loop stood
         * still on it for ever) */
        while (*list != '\0' && *list != ',') {
            list++;
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
    if (POKEPARTY_GetCount != NULL && POKEPARTY_GetCount(party) == 0) {
        (void)POKEPARTY_Add(party, POKE_TOOL_Create(500, lv, 0, 4));
    }
    /* EIDOS_DEBUG_UNLOCK (the spot editor's Preview sets it): the eight badges, so a Pokemon of any level obeys
     * and the trainer card's rules are a finished game's (debug_party gives them when the field runs, and a
     * battle-only start has no field) */
    if (ui_getenv("EIDOS_DEBUG_UNLOCK") != NULL && MISC_SetBadge != NULL && GAME_DATA_GetMiscSave != NULL) {
        unsigned bi;

        for (bi = 0; bi < 8u; bi++) {
            MISC_SetBadge(GAME_DATA_GetMiscSave(gd), bi);
        }
        fprintf(stderr, "eidos: battle only: the eight badges\n");
    }
    memset(&sit, 0, sizeof sit);
    BTL_SETUP_InitFieldSituation(&sit);
    if (at != NULL && sscanf(at, "%u %f %f %*u %u %u", &zone, &x, &z, &season, &hour) == 5) {
        sit.zoneId = (u16)zone;
        sit.season = (u8)season;
        sit.hour = (u8)hour;
    }
    bs = BTL_SETUP_Create(4);
    if (bs == NULL) {
        return;
    }
    if (sscanf(what, "trainer %u", &a1) == 1) {
        int dbl = ov010_EVENT_TRAINER_IsDoubleBattle != NULL && ov010_EVENT_TRAINER_IsDoubleBattle((int)a1);

        if (dbl && BTL_SETUP_SetupTrainerDouble != NULL) {
            BTL_SETUP_SetupTrainerDouble(bs, gd, &sit, a1, 4);
        } else if (BTL_SETUP_SetupTrainerSingle != NULL) {
            BTL_SETUP_SetupTrainerSingle(bs, gd, &sit, a1, 4);
        }
    } else if (sscanf(what, "wild %u %u", &a1, &a2) >= 1 && BTL_SETUP_SetupWild != NULL && POKEPARTY_Create != NULL) {
        /* "wild SPECIES LEVEL 2": a double, two of the species (dark grass,
         * FIELD_ENCOUNT_InitParam's rule) */
        void *wild = POKEPARTY_Create(4);
        unsigned count = 1;

        (void)sscanf(what, "wild %*u %*u %u", &count);
        (void)POKEPARTY_Add(wild, POKE_TOOL_Create((u16)a1, (u16)a2, 0, 4));
        if (count == 2u) {
            (void)POKEPARTY_Add(wild, POKE_TOOL_Create((u16)a1, (u16)a2, 0, 4));
        }
        BTL_SETUP_SetupWild(bs, gd, wild, &sit, count == 2u ? 1u : 0u, 4);
    } else {
        return;
    }
    PROCSYS_PushGlobal(&bw_dsref_ov010_ov093_id != NULL && bw_dsref_ov010_ov093_id != NULL
                           ? (u32)(uintptr_t)bw_dsref_ov010_ov093_id : 93u,
                       bw_dsref_ov010_d_021EFDAC, bs);
    g_debug_battle_started = 1;
    fprintf(stderr, "eidos: battle only: %s\n", what);
}

/* The game-thread calls: one producer (the frame thread), one consumer (the
 * game's thread), so two indexes are enough. */
#define GAME_CALLS 16
static struct { void (*fn)(void *); void *arg; } g_calls[GAME_CALLS];
static volatile u32 g_call_head, g_call_tail;

int eidos_ui_game_call(void (*fn)(void *arg), void *arg)
{
    u32 t = g_call_tail;

    if (fn == NULL || t - g_call_head >= GAME_CALLS) {
        return 0;
    }
    g_calls[t % GAME_CALLS].fn = fn;
    g_calls[t % GAME_CALLS].arg = arg;
    g_call_tail = t + 1;
    return 1;
}

/* ---- EIDOS_UI_SCRIPT: a test's steps (ui.h) ---- */

static struct {
    int loaded;
    char *text;
    const char *pc;             /* the next step */
    int line;
    int waiting;                /* 1 a scene, 2 frames, 3 a picture, 4 a scene with presses */
    char scene[40];
    u32 mash_keys, mash_every;
    u32 need, have, spent;
    char shot[80];
    int shot_due, draw;
    char rec_name[60];          /* "rec": a picture of every frame */
    u32 rec_left, rec_n;
    int quit;
} g_us;
static int g_us_play;           /* a `play` step ran: the script's end does not quit */
static int g_us_freeze;         /* a `freeze` step ran: the game's steps stop */

int eidos_ui_script_frozen(void)
{
    return g_us_freeze;
}
static char g_us_type[128];         /* a `type` step's text for the next frame */

static u32 us_button(const char *s, int n)
{
    static const struct { const char *name; u32 bit; } k[] = {
        { "A", BW_KEY_A }, { "B", BW_KEY_B }, { "X", BW_KEY_X }, { "Y", BW_KEY_Y }, { "L", BW_KEY_L },
        { "R", BW_KEY_R }, { "START", BW_KEY_START }, { "SELECT", BW_KEY_SELECT }, { "UP", BW_KEY_UP },
        { "DOWN", BW_KEY_DOWN }, { "LEFT", BW_KEY_LEFT }, { "RIGHT", BW_KEY_RIGHT },
    };
    unsigned i;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if ((int)strlen(k[i].name) == n && strncmp(k[i].name, s, (size_t)n) == 0) {
            return k[i].bit;
        }
    }
    return 0;
}

/* The scene's name is `want` (its spaces as underscores; "*": any). */
extern int bw_battle_view_ready(void) __attribute__((weak));   /* sdk/battle_view.c, eidos_boot only */

static int us_scene_is(const char *want)
{
    const char *a = want, *b = g_scene;

    if (strcmp(want, "*") == 0) {
        return 1;
    }
    if (strcmp(want, "battle_map") == 0) {
        /* the battle's real map built, placed and shown: a capture never takes the battle before its map */
        return bw_battle_view_ready != NULL && bw_battle_view_ready();
    }
    while (*a != '\0' && *b != '\0' && (*a == *b || (*a == '_' && *b == ' '))) {
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static u32 us_mask(const char *t)
{
    u32 mask = 0;

    while (*t != '\0') {
        const char *u = t;
        u32 b;

        while (*u != '\0' && *u != '+') {
            u++;
        }
        b = us_button(t, (int)(u - t));
        if (b == 0) {
            return 0;
        }
        mask |= b;
        t = *u == '+' ? u + 1 : u;
    }
    return mask;
}

/* The scripted mouse (below): an event for the test driver's steps. */
static void us_mouse(int x, int y, int kind);

static void us_fail(const char *why)
{
    fprintf(stderr, "eidos: ui script: line %d: %s (scene %s, input frame %u)\n", g_us.line, why, g_scene,
            (unsigned)bw_input_frame_number());
    fflush(stderr);
    g_us.quit = 2;
}

static void ui_script_step(void)
{
    if (!g_us.loaded) {
        const char *path = ui_getenv("EIDOS_UI_SCRIPT");
        FILE *f;
        long size;

        g_us.loaded = 1;
        if (path == NULL || (f = fopen(path, "rb")) == NULL) {
            return;
        }
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        fseek(f, 0, SEEK_SET);
        g_us.text = (char *)calloc(1, (size_t)size + 2u);
        if (g_us.text != NULL && fread(g_us.text, 1, (size_t)size, f) == (size_t)size) {
            g_us.pc = g_us.text;
        }
        fclose(f);
    }
    if (g_us.pc == NULL || g_us.quit) {
        return;
    }
    if (g_us.draw > 0) {
        g_us.draw--;
    }
    if (g_us.rec_left > 0u) {
        /* a recording: this frame's picture, whatever step is running */
        snprintf(g_us.shot, sizeof g_us.shot, "%s_%04u", g_us.rec_name, (unsigned)g_us.rec_n++);
        g_us.shot_due = 1;
        g_us.draw = 2;
        g_us.rec_left--;
        fprintf(stderr, "eidos: ui script: rec %s (scene %s, input frame %u)\n", g_us.shot, g_scene,
                (unsigned)bw_input_frame_number());
    }
    for (;;) {
        char line[160], cmd[16] = "", a1[80] = "", a2[40] = "", a3[40] = "";
        const char *e;
        int n;

        if (g_us.waiting == 1 || g_us.waiting == 4) {
            g_us.have = us_scene_is(g_us.scene) ? g_us.have + 1u : 0u;
            if (g_us.have < g_us.need) {
                if (g_us.waiting == 4 && g_us.have == 0u && g_us.spent % g_us.mash_every == 0u) {
                    (void)bw_input_script_press(bw_input_frame_number() + 1u, g_us.mash_keys, 2);
                    if (ui_getenv("EIDOS_UI_KEY_LOG") != NULL) {
                        fprintf(stderr, "eidos: ui key: %s down at input frame %u\n",
                                g_us.mash_keys == BW_KEY_A ? "A" : g_us.mash_keys == BW_KEY_B ? "B" : "keys",
                                (unsigned)(bw_input_frame_number() + 1u));
                    }
                }
                if (++g_us.spent > 6000u) {
                    us_fail("the wait timed out");
                }
                return;
            }
            g_us.waiting = 0;
        } else if (g_us.waiting == 2) {
            if (++g_us.have < g_us.need) {
                return;
            }
            g_us.waiting = 0;
        } else if (g_us.waiting == 3) {
            /* two frames shown, then the picture, then one more frame */
            g_us.have++;
            if (g_us.have == 3u) {
                g_us.shot_due = 1;
            }
            if (g_us.have < 5u) {
                g_us.draw = 2;
                return;
            }
            g_us.waiting = 0;
        }
        if (*g_us.pc == '\0') {
            if (!g_us_play) {
                g_us.quit = g_us.quit ? g_us.quit : 1;
            }
            return;
        }
        e = g_us.pc;
        while (*e != '\0' && *e != '\n') {
            e++;
        }
        n = (int)(e - g_us.pc);
        n = n > (int)sizeof line - 1 ? (int)sizeof line - 1 : n;
        memcpy(line, g_us.pc, (size_t)n);
        line[n] = '\0';
        g_us.pc = *e == '\n' ? e + 1 : e;
        g_us.line++;
        if (sscanf(line, "%15s %79s %39s %39s", cmd, a1, a2, a3) < 1 || cmd[0] == '#') {
            continue;
        }
        if (strcmp(cmd, "wait") == 0) {
            snprintf(g_us.scene, sizeof g_us.scene, "%.39s", a1);
            g_us.need = a2[0] != '\0' ? (u32)atoi(a2) : 20u;
            g_us.have = 0;
            g_us.spent = 0;
            g_us.waiting = 1;
        } else if (strcmp(cmd, "frames") == 0) {
            g_us.need = (u32)atoi(a1);
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "mash") == 0) {
            snprintf(g_us.scene, sizeof g_us.scene, "%s", a1);
            g_us.mash_keys = us_mask(a2);
            g_us.mash_every = a3[0] != '\0' && atoi(a3) > 0 ? (u32)atoi(a3) : 40u;
            if (g_us.mash_keys == 0) {
                us_fail("an unknown button");
                return;
            }
            g_us.need = 10;
            g_us.have = 0;
            g_us.spent = 0;
            g_us.waiting = 4;
        } else if (strcmp(cmd, "key") == 0) {
            u32 mask = us_mask(a1);

            if (mask == 0) {
                us_fail("an unknown button");
                return;
            }
            (void)bw_input_script_press(bw_input_frame_number() + 1u, mask, a2[0] != '\0' ? (u32)atoi(a2) : 2u);
            if (ui_getenv("EIDOS_UI_KEY_LOG") != NULL) {
                /* (research: when a script's key goes down, for a recording's overlay) */
                fprintf(stderr, "eidos: ui key: %s down at input frame %u\n", a1, (unsigned)(bw_input_frame_number() + 1u));
            }
            g_us.need = 4;
            g_us.have = 0;
            g_us.waiting = 2;           /* the press is taken before the next step */
        } else if (strcmp(cmd, "pckey") == 0) {
            /* `pckey NAME`: a key of the PC's keyboard itself (an SDL scancode name), for what reads the
             * keyboard and not the game's buttons: a rebind's "press a key". */
            if (eidos_settings_test_key(a1) != 0) {
                us_fail("pckey: an unknown key");
                return;
            }
            g_us.need = 4;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "type") == 0) {
            /* `type TEXT` (one word), or `type $NAME`: the text of the
             * environment variable NAME, so a test's password is never in
             * the script's file.  Typed on the next frame, as if from the
             * PC's keyboard. */
            const char *t = a1[0] == '$' ? getenv(a1 + 1) : a1;

            if (t == NULL) {
                us_fail("type: no such variable");
                return;
            }
            snprintf(g_us_type, sizeof g_us_type, "%s", t);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "tap") == 0) {
            (void)bw_input_script_touch(bw_input_frame_number() + 1u, atoi(a1), atoi(a2), a3[0] != '\0' ? (u32)atoi(a3) : 3u);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "drag") == 0) {
            /* the stylus down at (X0, Y0), moved to (X1, Y1) and lifted (eidos_ui_drag: about 24 frames) */
            char a4[16] = "";
            const char *p = line;
            int skip;

            for (skip = 0; skip < 4 && *p != '\0'; skip++) {       /* the fourth argument */
                while (*p != '\0' && *p != ' ') p++;
                while (*p == ' ') p++;
            }
            snprintf(a4, sizeof a4, "%s", p);
            eidos_ui_drag(atoi(a1), atoi(a2), atoi(a3), atoi(a4));
            g_us.need = 26;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "cmouse") == 0 || strcmp(cmd, "cclick") == 0) {
            /* the same in the interface's own pixels, X from the canvas's middle */
            us_mouse((g_canvas.w / 2 + atoi(a1)) * g_canvas.k, atoi(a2) * g_canvas.k, cmd[1] == 'm' ? 1 : 0);
            g_us.need = 6;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "cdown") == 0 || strcmp(cmd, "cmove") == 0 || strcmp(cmd, "cup") == 0) {
            /* a held press, a move while held, its release (a drag: the touch scrolling's tests) */
            us_mouse((g_canvas.w / 2 + atoi(a1)) * g_canvas.k, atoi(a2) * g_canvas.k,
                     cmd[1] == 'd' ? 4 : cmd[1] == 'm' ? 1 : 5);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "mouse") == 0 || strcmp(cmd, "click") == 0) {
            us_mouse(atoi(a1), atoi(a2), cmd[0] == 'm' ? 1 : 0);
            g_us.need = 6;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "shot") == 0) {
            snprintf(g_us.shot, sizeof g_us.shot, "%s", a1);
            g_us.have = 0;
            g_us.draw = 2;
            g_us.waiting = 3;
        } else if (strcmp(cmd, "rec") == 0) {
            snprintf(g_us.rec_name, sizeof g_us.rec_name, "%s", a1);
            g_us.rec_left = a2[0] != '\0' ? (u32)atoi(a2) : 60u;
            g_us.rec_n = 0;
        } else if (strcmp(cmd, "theme") == 0) {
            ui_theme_select(a1);
        } else if (strcmp(cmd, "log") == 0) {
            fprintf(stderr, "eidos: ui script: %s (scene %s, input frame %u)\n", line + 4, g_scene,
                    (unsigned)bw_input_frame_number());
        } else if (strcmp(cmd, "play") == 0) {
            g_us_play = 1;              /* the script's end hands the game to the player */
        } else if (strcmp(cmd, "freeze") == 0) {
            g_us_play = 1;              /* the game stops where it is; the interface and */
            g_us_freeze = 1;            /* the window go on (the theme review app) */
        } else if (strcmp(cmd, "quit") == 0) {
            g_us.quit = 1;
            return;
        } else {
            us_fail("an unknown step");
            return;
        }
    }
}

int eidos_ui_script_draw(void)
{
    return g_us.draw > 0;
}

int eidos_ui_script_shot(char *name, int cap)
{
    if (!g_us.shot_due) {
        return 0;
    }
    g_us.shot_due = 0;
    snprintf(name, (size_t)cap, "%s", g_us.shot);
    return 1;
}

int eidos_ui_script_quit(void)
{
    return g_us.quit;
}

extern void bw_battle_view_game_frame(void) __attribute__((weak));     /* sdk/battle_view.c, eidos_boot only */

/* With the two DS screens shown, eidos_ui_frame does not run and g_scene would stay "fallback".  A test script and
 * --preview-move go by the scene's name there too: the recipes' own matches read the game's state, and nothing is
 * drawn. */
static void scene_without_interface(void)
{
    u32 i, j;

    g_scene = "fallback";
    for (i = 0; i < eidos_ui_group_count; i++) {
        const EidosUiRecipeGroup *g = &eidos_ui_groups[i];

        for (j = 0; j < *g->count; j++) {
            if (g->recipes[j]->match != NULL && g->recipes[j]->match()) {
                g_scene = g->recipes[j]->name;
                return;
            }
        }
    }
}

void eidos_ui_game_frame(void)
{
    g_try_game_frames++;
    if (bw_battle_view_game_frame != NULL) {
        bw_battle_view_game_frame();
    }
    int i, n = g_sound_n;

    while (g_call_head != g_call_tail) {
        u32 h = g_call_head;

        g_calls[h % GAME_CALLS].fn(g_calls[h % GAME_CALLS].arg);
        g_call_head = h + 1;
    }
    battle_only();
    battle_only_watch();
    if (!g_enabled && (bw_preview_move() != 0 || ui_getenv("EIDOS_UI_SCRIPT") != NULL)) {
        scene_without_interface();
    }
    if (!eidos_ui_battle_only()) {
        debug_party();
        debug_held();
        debug_warp();
        debug_beacons();
        debug_cutin();
        debug_where();
        live_objects_log();
        event_log();
        debug_battle();
        debug_preview();
        debug_script();
        debug_open();
        debug_ltrade();
        debug_seek(bw_input_frame_number());
        debug_move(bw_input_frame_number());
        debug_a_until(bw_input_frame_number());
    }
    ui_script_step();

    for (i = 0; i < n; i++) {
        if (GFL_USE_PlaySeDefaultVolume != NULL) {
            GFL_USE_PlaySeDefaultVolume(g_sound[i]);
        }
        if (ui_getenv("EIDOS_UI_SOUND_LOG") != NULL) {
            fprintf(stderr, "eidos: ui sound 0x%X (%s)\n", (unsigned)g_sound[i],
                    GFL_USE_PlaySeDefaultVolume != NULL ? "played" : "no sound system");
        }
    }
    g_sound_n = 0;
    if (g_cry != 0) {
        if (PM_VOICE_Play != NULL) {
            PM_VOICE_Play(g_cry, 0, 64, 0, 0, 0, 0, NULL);
        }
        g_cry = 0;
    }
}

#if defined(EIDOS_WRAP_PMVOICE)
/* The game's frame loop calls this once a frame on its main thread
 * (CMakeLists.txt, --wrap=PM_VOICE_StopFinished). */
extern void __real_PM_VOICE_StopFinished(void);
void __wrap_PM_VOICE_StopFinished(void);

void __wrap_PM_VOICE_StopFinished(void)
{

    eidos_ui_game_frame();
    __real_PM_VOICE_StopFinished();
}
#endif
#define MODAL_FADE_FRAMES 90
static u32 g_modal_age = MODAL_FADE_FRAMES;
static int g_kept_zone = -1;            /* the map the platform's kept world picture shows */
extern int eidos_ui_field_zone(void) __attribute__((weak));     /* recipe_field.c */
static EidosUiView g_last_view;
static int g_last_view_ok;
static int g_gap;
static int g_hide_tail;          /* frames the game's 2D stays hidden after */

u32 eidos_ui_scene_age(void)
{
    return g_scene_frames;
}

/* A kept picture resampled to w x h (nearest): the same window area at
 * another canvas scale. */
static void refit(u8 **px, int *pw, int *ph, int w, int h)
{
    u8 *n;
    int x, y;

    if (*px == NULL || *pw <= 0 || *ph <= 0 || (*pw == w && *ph == h)) {
        return;
    }
    n = (u8 *)malloc((size_t)w * (size_t)h * 4);
    if (n == NULL) {
        return;
    }
    /* each new pixel the mean of the old pixels it covers (at least one):
     * a picture made smaller keeps its letters as a blur, where one pixel
     * picked from each block dropped whole rows and columns of them */
    for (y = 0; y < h; y++) {
        int y0 = y * *ph / h, y1 = (y + 1) * *ph / h;

        if (y1 <= y0) {
            y1 = y0 + 1;
        }
        for (x = 0; x < w; x++) {
            int x0 = x * *pw / w, x1 = (x + 1) * *pw / w, sx, sy, k;
            u32 sum[4] = { 0, 0, 0, 0 }, cnt = 0;

            if (x1 <= x0) {
                x1 = x0 + 1;
            }
            for (sy = y0; sy < y1; sy++) {
                for (sx = x0; sx < x1; sx++) {
                    const u8 *s = *px + ((size_t)sy * *pw + sx) * 4;

                    for (k = 0; k < 4; k++) {
                        sum[k] += s[k];
                    }
                    cnt++;
                }
            }
            for (k = 0; k < 4; k++) {
                n[((size_t)y * w + x) * 4 + k] = (u8)(sum[k] / cnt);
            }
        }
    }
    free(*px);
    *px = n;
    *pw = w;
    *ph = h;
}

/* The scene on show changes from g_shown to r: back to a scene under it (the
 * ones above it are closed), or a new one over it (g_shown's last picture,
 * g_prev, kept as it was drawn).  Called before g_prev is fitted to r's
 * canvas. */
static void history_step(const void *r)
{
    int i;

    for (i = 0; i < g_nhist && g_hist[i].scene != r; i++) {
    }
    if (i < g_nhist) {
        while (g_nhist > i) {
            free(g_hist[--g_nhist].px);
        }
    } else if (g_shown != NULL && g_prev != NULL && g_prev_w > 0 && g_prev_h > 0) {
        size_t n = (size_t)g_prev_w * (size_t)g_prev_h * 4;
        u8 *px = (u8 *)malloc(n);

        if (px != NULL) {
            if (g_nhist == HIST_MAX) {
                free(g_hist[0].px);
                memmove(&g_hist[0], &g_hist[1], sizeof g_hist[0] * (HIST_MAX - 1));
                g_nhist--;
            }
            memcpy(px, g_prev, n);
            g_hist[g_nhist].scene = g_shown;
            g_hist[g_nhist].px = px;
            g_hist[g_nhist].w = g_prev_w;
            g_hist[g_nhist].h = g_prev_h;
            g_hist[g_nhist].k = g_prev_k;
            g_nhist++;
        }
    }
    g_before = g_nhist > 0 ? g_hist[g_nhist - 1].px : NULL;
    g_before_w = g_nhist > 0 ? g_hist[g_nhist - 1].w : 0;
    g_before_h = g_nhist > 0 ? g_hist[g_nhist - 1].h : 0;
    g_before_k = g_nhist > 0 ? g_hist[g_nhist - 1].k : 0;
}

static void fade_start(void)
{
    size_t n;

    if (g_prev == NULL || g_prev_w <= 0) {
        return;
    }
    n = (size_t)g_prev_w * (size_t)g_prev_h * 4;
    if (g_fade_from == NULL || g_fade_w * g_fade_h != g_prev_w * g_prev_h) {
        free(g_fade_from);
        g_fade_from = (u8 *)malloc(n);
        if (g_fade_from == NULL) {
            return;
        }
    }
    memcpy(g_fade_from, g_prev, n);
    g_fade_w = g_prev_w;
    g_fade_h = g_prev_h;
    g_fade_left = FADE_FRAMES;
}

/* t in 0..256: the share of the new picture, eased out. */
static int ease(int left, int total)
{
    int t = (total - left) * 256 / total;

    return 256 - (256 - t) * (256 - t) / 256;
}

/* The canvas laid on black (EidosUiView.black_world): what is see-through while it fades in shows no game. */
static void black_under(EidosUiCanvas *cv)
{
    u8 *p = cv->rgba, *end = p + (size_t)cv->w * (size_t)cv->h * 4u;
    int changed = 0;

    for (; p < end; p += 4) {
        if (p[3] != 255u) {
            p[0] = (u8)(p[0] * p[3] / 255u);
            p[1] = (u8)(p[1] * p[3] / 255u);
            p[2] = (u8)(p[2] * p[3] / 255u);
            p[3] = 255u;
            changed = 1;
        }
    }
    cv->generation += (u32)changed;
}

static void fade_apply(EidosUiCanvas *cv)
{
    int t, slide, x, y;
    u8 *d = cv->rgba;

    if (g_fade_left <= 0) {
        return;
    }
    t = ease(g_fade_left, FADE_FRAMES);
    slide = SLIDE_PIXELS * (256 - t) / 256;
    if (slide > 0) {
        /* the new picture settles from below: move it down slide rows */
        memmove(d + (size_t)slide * cv->w * 4, d, (size_t)(cv->h - slide) * cv->w * 4);
        memset(d, 0, (size_t)slide * cv->w * 4);
    }
    for (y = 0; y < cv->h; y++) {
        for (x = 0; x < cv->w; x++) {
            u8 *n = d + ((size_t)y * cv->w + x) * 4;
            int na = n[3] * t / 256, oa = 0, a, k;
            const u8 *o = NULL;

            if (g_fade_from != NULL && x < g_fade_w && y < g_fade_h) {
                o = g_fade_from + ((size_t)y * g_fade_w + x) * 4;
                oa = o[3] * (256 - t) / 256;
            }
            /* One side alone (most pixels): the weighted mean below is
             * that side's own colour exactly, with its weight as alpha,
             * so the three divisions are left out. */
            if (oa == 0) {
                n[3] = (u8)na;
                continue;
            }
            if (na == 0) {
                n[0] = o[0];
                n[1] = o[1];
                n[2] = o[2];
                n[3] = (u8)oa;
                continue;
            }
            a = na + oa;
            if (a <= 0) {
                n[3] = 0;
                continue;
            }
            for (k = 0; k < 3; k++) {
                n[k] = (u8)((n[k] * na + (o != NULL ? o[k] * oa : 0)) / a);
            }
            n[3] = (u8)(a > 255 ? 255 : a);
        }
    }
    g_fade_left--;
    cv->generation++;
}

static void ring_apply(EidosUiCtx *c)
{
    int r, a;

    if (g_pressed && g_mx >= 0) {
        g_ring_x = g_mx;
        g_ring_y = g_my;
        g_ring_age = 0;
    }
    if (g_ring_x < 0 || g_ring_age >= RING_FRAMES) {
        return;
    }
    r = 2 + g_ring_age;
    a = 200 * (RING_FRAMES - g_ring_age) / RING_FRAMES;
    {
        int ox = c->ox, oy = c->oy;

        c->ox = c->oy = 0;
        ui_ellipse(c, g_ring_x - r, g_ring_y - r, 2 * r + 1, 2 * r + 1, UI_NONE, UI_WHITE, a);
        c->ox = ox;
        c->oy = oy;
    }
    g_ring_age++;
}

/* The frame's picture is kept for the next frame (the held pictures, the
 * crossfades).  A frame that drew the same picture as the one before (a
 * menu at rest) keeps the last frame's generation, so the platform does not
 * send it to the GPU again (engine/platform's set_ui_canvas), and the copy
 * is left out. */
static void keep_prev(EidosUiCanvas *cv)
{
    static u32 shown_gen;
    static int shown_ok;
    size_t n = (size_t)cv->w * (size_t)cv->h * 4;

    if (g_prev == NULL || g_prev_w != cv->w || g_prev_h != cv->h) {
        free(g_prev);
        g_prev = (u8 *)malloc(n);
        g_prev_w = g_prev != NULL ? cv->w : 0;
        g_prev_h = g_prev != NULL ? cv->h : 0;
        shown_ok = 0;
    }
    g_prev_k = g_k;
    if (g_prev == NULL) {
        return;
    }
    if (shown_ok) {
        /* The first and the last rows that differ: the rows around them
         * are the same in both, so only the band between is copied (most
         * frames change a small part of the interface). */
        size_t row = (size_t)cv->w * 4, first, last, h = (size_t)cv->h;

        for (first = 0; first < h && memcmp(g_prev + first * row, cv->rgba + first * row, row) == 0; first++) {
        }
        if (first == h) {
            cv->generation = shown_gen;
            return;
        }
        for (last = h; last > first + 1 && memcmp(g_prev + (last - 1) * row, cv->rgba + (last - 1) * row, row) == 0;
             last--) {
        }
        memcpy(g_prev + first * row, cv->rgba + first * row, (last - first) * row);
    } else {
        memcpy(g_prev, cv->rgba, n);
    }
    shown_gen = cv->generation;
    shown_ok = 1;
}

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

/* Which DS screen shows the main engine, the one that carries the 3D:
 * POWCNT1 bit 15 set puts it on the top (engine/g2d/hwcompose.c). */
/* A DS screen that is all white by the game's own settings: the display off
 * or blanked, the master brightness all the way up, or the brightness effect
 * all the way up over every layer shown and the backdrop. */
static u32 screen_regs(int screen)
{
    return (screen & 1) == ((bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1) ? 0x04000000u : 0x04001000u;
}

static int screen_white(int screen)
{
    u32 base = screen_regs(screen), dc = bw_io_read32(base), mb = bw_io_read16(base + 0x6Cu), bld = bw_io_read16(base + 0x50u);

    if (((dc >> 16) & 3u) == 0u || (dc & 0x80u) != 0u) {
        return 1;
    }
    if (((mb >> 14) & 3u) == 1u && (mb & 0x1Fu) >= 16u) {
        return 1;
    }
    return ((bld >> 6) & 3u) == 2u && (bw_io_read16(base + 0x54u) & 0x1Fu) >= 16u
        && ((((dc >> 8) & 0x1Fu) | 0x20u) & ~bld) == 0u;
}

static int screen_with_3d(void)
{
    return (bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1;
}

/*
 * For checks only: EIDOS_UI_MOUSE scripts the mouse in window pixels, a
 * comma-separated list of events "frame:x:y" (move there and click: down
 * that frame, up two frames later), "frame:x:y:m" (move only, a hover, or
 * a drag while held), "frame:x:y:d" / "frame:x:y:u" (down and held, up) and
 * "frame:x:y:w+N" / "w-N" (wheel steps).  The real mouse is ignored while
 * the script has events left.
 */
typedef struct ScriptedMouse { u32 frame; int x, y, kind, wheel; } ScriptedMouse;
static ScriptedMouse g_script[256];
static int g_script_n = -1;
static int g_sx = -1, g_sy = -1;
static u32 g_release_at;
static int g_held;              /* down by a "d" event, until its "u" */

static void script_load(void)
{
    const char *s = ui_getenv("EIDOS_UI_MOUSE");

    g_script_n = 0;
    while (s != NULL && *s != '\0' && g_script_n < 256) {
        ScriptedMouse e;
        char *end;

        memset(&e, 0, sizeof(e));
        e.frame = (u32)strtoul(s, &end, 10);
        if (*end != ':') break;
        e.x = (int)strtol(end + 1, &end, 10);
        if (*end != ':') break;
        e.y = (int)strtol(end + 1, &end, 10);
        if (*end == ':') {
            if (end[1] == 'm') {
                e.kind = 1;
                end += 2;
            } else if (end[1] == 'r') {
                e.kind = 3;
                end += 2;
            } else if (end[1] == 'd') {
                e.kind = 4;
                end += 2;
            } else if (end[1] == 'u') {
                e.kind = 5;
                end += 2;
            } else if (end[1] == 'w') {
                e.kind = 2;
                e.wheel = (int)strtol(end + 2, &end, 10);
            }
        }
        g_script[g_script_n++] = e;
        s = (*end == ',') ? end + 1 : end;
        if (*s != '\0' && *s != ',' && (*s < '0' || *s > '9')) break;
    }
}

static u32 g_script_frame;       /* the frame the interface last read the mouse at */

static void us_mouse(int x, int y, int kind)
{
    if (g_script_n < 0) {
        script_load();
    }
    if (g_script_n < 256) {
        ScriptedMouse e;

        memset(&e, 0, sizeof(e));
        e.frame = g_script_frame + 2u;
        e.x = x;
        e.y = y;
        e.kind = kind;
        g_script[g_script_n++] = e;
    }
}

static int script_mouse(u32 frame, EidosUiMouse *m)
{
    /* the answer for a frame is kept: a scene that rebuilds the canvas reads
     * the pointer again, and the press and the release are told once */
    static u32 kept_frame = 0xFFFFFFFFu;
    static EidosUiMouse kept;
    static int kept_any;
    int i, any = 0;

    if (frame == kept_frame) {
        *m = kept;
        return kept_any;
    }
    g_script_frame = frame;
    if (g_script_n < 0) {
        script_load();
    }
    if (g_script_n == 0) {
        return 0;
    }
    kept_frame = frame;
    memset(m, 0, sizeof(*m));
    m->x = g_sx;
    m->y = g_sy;
    if (g_release_at != 0 && frame >= g_release_at) {
        m->released = 1;
        g_release_at = 0;
    } else if (g_release_at != 0 || g_held) {
        m->down = 1;
    }
    for (i = 0; i < g_script_n; i++) {
        if (g_script[i].frame == frame) {
            m->x = g_sx = g_script[i].x;
            m->y = g_sy = g_script[i].y;
            if (g_script[i].kind == 0) {
                m->pressed = m->down = 1;
                g_release_at = frame + 2;
            } else if (g_script[i].kind == 2) {
                m->wheel += g_script[i].wheel;
            } else if (g_script[i].kind == 3) {
                m->right_pressed = 1;
            } else if (g_script[i].kind == 4) {
                m->pressed = m->down = 1;
                g_held = 1;
            } else if (g_script[i].kind == 5) {
                m->down = 0;
                m->released = 1;
                g_held = 0;
            }
        }
        if (g_script[i].frame >= frame) {
            any = 1;
        }
    }
    kept = *m;
    kept_any = (any || g_release_at != 0 || g_held || g_sx >= 0);
    return kept_any;
}

static void read_mouse(const EidosUiFrame *in)
{
    EidosUiMouse scripted;
    const EidosUiMouse *m = &in->mouse;

    if (script_mouse(in->frame, &scripted)) {
        m = &scripted;
    }
    if (m->x < 0 || m->y < 0) {
        g_mx = g_my = g_wx = g_wy = -1;
    } else {
        g_wx = m->x;
        g_wy = m->y;
        g_mx = m->x / g_k;
        g_my = m->y / g_k;
    }
    g_down = m->down;
    g_pressed = m->pressed;
    g_released = m->released;
    g_touch = m->touch;
    g_wheel = m->wheel;
    g_right = m->right_pressed;
    /* Where the button went down is kept in window pixels and given in this
     * canvas's pixels at every read: a scene at another scale (the DS's:
     * eidos_ui_want_ds_scale) reads the pointer again after the canvas is
     * rebuilt, and next frame's first read is at the plain scale again.
     * The place was kept in the pixels of the last read, so the drag check
     * (touch_scroll_update, at the plain scale) took the change of scale
     * for a move: a press held for a frame, as every real click is, counted
     * as a drag and was no click in any such scene (#50's work found it:
     * the Musical's props; the same for a click on the field's text) */
    if (g_pressed) {
        g_down_wx = m->x;
        g_down_wy = m->y;
    }
    g_down_x = g_down_wx < 0 ? -1 : g_down_wx / g_k;
    g_down_y = g_down_wy < 0 ? -1 : g_down_wy / g_k;
}

static const EidosUiFrame *g_in;

/* Set by a recipe's match for this frame: the canvas takes the DS scale. */
static int g_ds_scale_req, g_ds_scale_rows = 192, g_ds_scale_cols = 256;

void eidos_ui_want_ds_scale_size(int rows, int cols)
{
    g_ds_scale_req = 1;
    if (rows > g_ds_scale_rows) {
        g_ds_scale_rows = rows;
    }
    if (cols > g_ds_scale_cols) {
        g_ds_scale_cols = cols;
    }
}

void eidos_ui_want_ds_scale(void)
{
    g_ds_scale_req = 1;
}

void eidos_ui_want_ds_scale_rows(int rows)
{
    g_ds_scale_req = 1;
    if (rows > g_ds_scale_rows) {
        g_ds_scale_rows = rows;
    }
}

const EidosUiFrame *eidos_ui_frame_in(void)
{
    return g_in;
}

/* What the system covers on each side, in canvas pixels (rounded up, so
 * nothing to read or touch reaches under it). */
static void set_safe(const EidosUiFrame *in)
{
    g_ctx.safe_l = in->safe_l > 0 ? (in->safe_l + g_k - 1) / g_k : 0;
    g_ctx.safe_t = in->safe_t > 0 ? (in->safe_t + g_k - 1) / g_k : 0;
    g_ctx.safe_r = in->safe_r > 0 ? (in->safe_r + g_k - 1) / g_k : 0;
    g_ctx.safe_b = in->safe_b > 0 ? (in->safe_b + g_k - 1) / g_k : 0;
    g_ctx.bar_top = -1;
}

void eidos_ui_frame(const EidosUiFrame *in, EidosUiView *view,
                    const EidosUiCanvas **canvas)
{
    const EidosUiRecipe *r = NULL;
    int w, h;
    u32 i;

    g_in = in;

    {
        /* the built-in themes, and EIDOS_UI_THEME's choice (engine/ui/theme.h) */
        static int themes_ready;

        if (!themes_ready) {
            extern const UiThemeOps ui_theme_debug_outline, ui_theme_plasma, ui_theme_harmonia;

            themes_ready = 1;
            (void)ui_theme_add(&ui_theme_plasma);
            (void)ui_theme_add(&ui_theme_harmonia);
            (void)ui_theme_add(&ui_theme_debug_outline);
            if (ui_getenv("EIDOS_UI_THEME") != NULL) {
                ui_theme_select(ui_getenv("EIDOS_UI_THEME"));
            }
        }
        if (ui_getenv("EIDOS_UI_THEME") == NULL) {
            /* the player's choice (settings.h's EIDOS_OPT_UI_THEME) */
            static const char *const ids[3] = { "kosmos", "plasma", "harmonia" };
            static int shown = -1;
            int want = eidos_settings_get(EIDOS_OPT_UI_THEME);

            if (want != shown && want >= 0 && want < 3) {
                shown = want;
                ui_theme_select(ids[want]);
            }
        }
    }
    eidos_ui_mark_active();          /* settings.h: for game-side patches */
    g_k = eidos_ui_scale(in->win_w, in->win_h);
    /* rounded up: the canvas reaches the window's right and bottom edges
     * (a bar along the bottom sits on the edge, not k - 1 pixels above it) */
    w = (in->win_w + g_k - 1) / g_k;
    h = (in->win_h + g_k - 1) / g_k;
    ui_touchpad_restore(&g_canvas);  /* the canvas's own generation back */
    ui_begin(&g_ctx, &g_canvas, w, h, g_k);
    ui_hints_frame();
    set_safe(in);
    read_mouse(in);
    touch_scroll_update();
    g_want_text = 0;
    g_want_objs = 0;
    g_want_3d = 0;
    g_keys_now = bw_input_player_buttons();
    g_keys_edge = (g_keys_now & ~g_keys_prev) | g_tap_keys;     /* (with the hints tapped last frame) */
    g_tap_keys = 0;
    if (g_keys_edge & BW_KEY_B) {
        g_b_frame = bw_input_frame_number();
    }
    if (g_mx != g_last_mx || g_my != g_last_my) {
        /* a move (not the first sighting of the pointer) */
        if (g_last_mx >= 0 && g_mx >= 0) {
            g_mouse_live = 1;
        }
        g_last_mx = g_mx;
        g_last_my = g_my;
    }
    if (g_pressed || g_down || g_wheel != 0 || g_right) {
        g_mouse_live = 1;
    }
    if (g_keys_edge != 0) {
        g_mouse_live = 0;
    }
    {
        /* the arrows repeat while held, as the game's own lists do: after
         * KEY_REPEAT_WAIT frames, one step every KEY_REPEAT_STEP */
        static u32 held_frames;
        u32 arrows = g_keys_now & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);

        if (arrows != 0 && arrows == (g_keys_prev & arrows) && (g_keys_edge & arrows) == 0) {
            held_frames++;
            if (held_frames >= KEY_REPEAT_WAIT
                && (held_frames - KEY_REPEAT_WAIT) % KEY_REPEAT_STEP == 0) {
                g_keys_edge |= arrows;
            }
        } else {
            held_frames = 0;
        }
    }
    g_keys_prev = g_keys_now;
    g_take_last = g_take;
    g_take = 0;

    memset(view, 0, sizeof(*view));
    view->mode = EIDOS_VIEW_FALLBACK;
    view->world_screen = screen_with_3d();
    view->zoom = 1.0f;

    for (i = 0; i < eidos_ui_group_count && r == NULL; i++) {
        const EidosUiRecipeGroup *g = &eidos_ui_groups[i];
        u32 j;

        for (j = 0; j < *g->count; j++) {
            /* For checks only: EIDOS_UI_SKIP="name,name" leaves recipes out. */
            const char *skip = ui_getenv("EIDOS_UI_SKIP");

            if (skip != NULL && strstr(skip, g->recipes[j]->name) != NULL) {
                continue;
            }
            if (g->recipes[j]->match != NULL && g->recipes[j]->match()) {
                r = g->recipes[j];
                break;
            }
        }
    }
    if (r != NULL && (r->round_scale || g_ds_scale_req)) {
        /* round_scale: the window's height over 270, rounded; a scene that
         * shows the game's text (eidos_ui_want_ds_scale): the DS screen's
         * own scale, so the letters are as big as the game's; neither
         * wider than the window (the DS screen's 256 columns, the 360 of
         * eidos_ui_scale) */
        int k = g_ds_scale_req ? in->win_h / g_ds_scale_rows : (in->win_h + 135) / 270;
        int kw = g_ds_scale_req ? in->win_w / g_ds_scale_cols : (in->win_w + 180) / 360;

        if (kw < k) {
            k = kw;
        }

        if (k > g_k) {
            g_k = k;
            w = (in->win_w + g_k - 1) / g_k;
            h = (in->win_h + g_k - 1) / g_k;
            ui_begin(&g_ctx, &g_canvas, w, h, g_k);
            set_safe(in);
            read_mouse(in);
        }
    }
    g_ds_scale_req = 0;
    g_ds_scale_rows = 192;
    g_ds_scale_cols = 256;
    /* a recipe that draws the game's text windows itself leaves them out
     * of the screen again this frame (engine/ui/textbox.c) */
    if (g2d_hw_hide_main_bgs != NULL) {
        g2d_hw_hide_main_bgs(0);
    }
    if (r == NULL && g_last_view_ok && g_gap < GAP_FRAMES && g_leaving && before_due() && g_before_k > 0
        && g_before_k != g_k) {
        /* an app closing back to the scene before (leave_picture): the
         * canvas at that scene's scale, so its picture is copied as it was */
        g_k = g_before_k;
        w = (in->win_w + g_k - 1) / g_k;
        h = (in->win_h + g_k - 1) / g_k;
        ui_begin(&g_ctx, &g_canvas, w, h, g_k);
        set_safe(in);
        read_mouse(in);
    }
    if (r != NULL && r != g_shown) {
        /* the scenes before this one: an app closing goes back to the last,
         * and shows it at once while the game fades and loads */
        history_step(r);
        g_shown = r;
    }
    /* the pictures kept from earlier frames, at this canvas's size (the
     * scale changed with the scene): the crossfades still find them */
    refit(&g_prev, &g_prev_w, &g_prev_h, w, h);
    refit(&g_fade_from, &g_fade_w, &g_fade_h, w, h);
    if (r != g_last) {
        if (r != NULL) {
            g_leaving = 0;      /* a gap keeps it: the app is still closing */
        }
        /* a new scene: a press that began in the old one is not a click */
        g_down_x = g_down_y = g_down_wx = g_down_wy = -1;
        g_last = r;
        g_scene_frames = 0;
        if (r != NULL || !g_leaving) {
            fade_start();       /* (a closing app's crossfade runs on) */
        }
    } else {
        g_scene_frames++;
    }
    if (g_intent_left > 0) {
        g_intent_left--;
    }
    if (g_tap_end != 0 && in->frame >= g_tap_end) {
        g_tap_end = 0;
        if (UI_GetInputMode != NULL && UI_SetInputMode != NULL && UI_GetInputMode() != 0) {
            UI_SetInputMode(0);
        }
    }
    if (r != NULL) {
        g_scene = r->name;
        /* the phone's controller: on or off for the battle and the rest apart */
        ui_touchpad_scene(strncmp(g_scene, "battle", 6) == 0);
        EidosUiFrame f = *in;
        const char *typed = ui_getenv("EIDOS_UI_TEXT");

        /* For checks only: EIDOS_UI_TEXT="frame:text" types text at that
         * frame, as if from the PC keyboard ("\" before n or b gives Return
         * or Backspace). */
        if (typed != NULL && (u32)strtoul(typed, NULL, 10) == in->frame) {
            static char buf[128];
            const char *s = strchr(typed, ':');
            int o = 0;

            for (s = s != NULL ? s + 1 : ""; *s != '\0' && o < 126; s++) {
                if (s[0] == '\\' && (s[1] == 'n' || s[1] == 'b')) {
                    buf[o++] = s[1] == 'n' ? '\n' : '\b';
                    s++;
                } else {
                    buf[o++] = *s;
                }
            }
            buf[o] = '\0';
            f.text = buf;
        }
        if (g_us_type[0] != '\0') {
            /* a script's `type` step (the text then goes: a password is
             * not kept) */
            static char tbuf[sizeof g_us_type];

            memcpy(tbuf, g_us_type, sizeof tbuf);
            memset(g_us_type, 0, sizeof g_us_type);
            f.text = tbuf;
        }
        if (ui_getenv("EIDOS_UI_TRACE") != NULL) {
            fprintf(stderr, "eidos: ui trace %u run %s\n", (unsigned)in->frame, r->name);
            fflush(stderr);
        }
        r->run(&g_ctx, view, &f);
        try_overlay(&g_ctx);
        save_failing_notice(&g_ctx);
        speed_badge(&g_ctx, r->name, in);
        /* a mod's pop-up, under the speed badge (engine/ui/popup.c) */
        /* (not over the title screens, whose cards reach the top right in
         * some styles: the pop-ups wait for the game) */
        if (strncmp(r->name, "title", 5) != 0 && strcmp(r->name, "boot") != 0) {
            const int battle = strncmp(r->name, "battle", 6) == 0;

            int top = g_speed > 1 ? 44 : 22;

            if (battle) {
                /* the top right, or under the foes' plates when they stand
                 * there (Harmonia); the speed badge is at the top's middle */
                const int under = eidos_ui_battle_right_free_y();

                top = under > 0 ? under + 4 : 6;
            }
            eidos_ui_popup_draw(&g_ctx, in->frame, top, 0);
        }
        if (ui_getenv("EIDOS_UI_TRACE") != NULL) {
            fprintf(stderr, "eidos: ui trace %u done\n", (unsigned)in->frame);
            fflush(stderr);
        }
        leave_check(view);
        g_own_reveal = 0;
        g_no_hold = 0;
        if (ui_getenv("EIDOS_UI_BARE") != NULL) {
            /* For mock-ups only: the world alone, no interface and none of
             * the game's 2D, as a background to draw designs over. */
            memset(g_canvas.rgba, 0, (size_t)g_canvas.w * (size_t)g_canvas.h * 4);
            view->hide_2d = 1;
        }
        if (view->hide_2d) {
            g_hide_tail = HIDE_TAIL_FRAMES;
        } else if (g_hide_tail > 0) {
            g_hide_tail--;
            if (view->mode == EIDOS_VIEW_WORLD) {
                view->hide_2d = 1;
            }
        }
        g_last_view = *view;
        g_last_view_ok = 1;
        g_gap = 0;
        g_fallback_run = 0;
    } else {
        g_scene = "fallback";
        /* Between two scenes the game fades and loads (a menu closing, an
         * app opening): no recipe matches for a moment.  The last view
         * holds through that gap, so the window does not jump to the two
         * DS screens and back; a scene with no recipe gets the fallback
         * once the gap is over. */
        if (g_last_view_ok && g_gap < GAP_FRAMES) {
            *view = g_last_view;
            g_gap++;
            /* the last picture of the interface too: an empty canvas would
             * show the game's own DS screen under it for those frames */
            if (g_prev != NULL && g_prev_w == g_canvas.w && g_prev_h == g_canvas.h) {
                memcpy(g_canvas.rgba, g_prev, (size_t)g_prev_w * (size_t)g_prev_h * 4);
            }
            /* the game faded its screen to white (the flash before a
             * battle): the whole window takes it, not a DS-sized box of it
             * (a fade to black keeps the held picture: an app opening
             * over the world does not take the game's fades) */
            if (screen_white(view->world_screen & 1)) {
                ui_fill(&g_ctx, 0, 0, g_canvas.w, g_canvas.h, 0xFFFFFFu, 255);
                g_fade_left = 0;        /* nothing to blend from: it is all white */
            }
            /* an app closed (its proc is ending or gone, its recipe let
             * go): the scene it goes back to (the menu) shows at once, and
             * stays while the game rebuilds the field, over a sharp world */
            if (((g_last_view.blur && app_ending()) || g_leaving) && g_before != NULL &&
                g_before_w == g_canvas.w && g_before_h == g_canvas.h) {
                if (!g_leaving) {
                    g_leaving = 1;
                    g_leave_frame = bw_input_frame_number();
                    g_before_shown = 0;
                }
                (void)leave_picture(view);
                view->hold_world = 1;
                view->hide_2d = 1;
                view->no_fade = 1;
            }
        } else {
            g_last_view_ok = 0;
            fallback_note();
        }
        if (ui_getenv("EIDOS_UI_FORCE_WORLD") != NULL) {
            view->mode = EIDOS_VIEW_WORLD;
        }
    }
    /* An app opens from a modal (the start menu, a blurred modal) with the
     * game's fade to black, and closes the same way back to the field.  The
     * one-screen world does not take those fades: the modal moves over the
     * world, which stays as it was, for a while after a modal too (the
     * field fading back in).  A full-screen app (the PC boxes) counts as a
     * modal too: the field it closes to fades in under its last picture,
     * and showed a frame of that fade between the picture and the field. */
    const int field_zone = eidos_ui_field_zone != NULL ? eidos_ui_field_zone() : -1;

    if (view->blur || view->no_fade) {
        g_modal_age = 0;
    } else if (view->mode == EIDOS_VIEW_WORLD) {
        if (g_modal_age < MODAL_FADE_FRAMES) {
            g_modal_age++;
            view->no_fade = 1;
            if (game_darkness() != 0u && field_zone >= 0 && field_zone == g_kept_zone) {
                /* the field still fading in: its kept picture covers it
                 * until the fade is over (no_fade leaves out the master
                 * brightness, not the darken blend in the field's own
                 * screen, which showed a dark frame after the PC boxes).
                 * Laid over the live world, not held in its place: a held
                 * world is not drawn, and came back black for two frames
                 * and then from an old camera. */
                view->cap_mix = 16;
            }
        }
    }
    if (view->mode == EIDOS_VIEW_WORLD && !view->blur && view->cap_mix == 0 && field_zone >= 0) {
        /* (the platform keeps the live world's picture on such frames: it
         * shows this map; after Fly or an Escape Rope the field fades in on
         * another, and is not covered with the old one) */
        g_kept_zone = field_zone;
    }
    if (ui_getenv("EIDOS_UI_FADE_LOG") != NULL && (g_modal_age < MODAL_FADE_FRAMES || view->no_fade)) {
        fprintf(stderr, "eidos: ui view: frame %u mode %d blur %d no_fade %d hold_world %d modal age %u\n",
                (unsigned)bw_input_frame_number(), (int)view->mode, view->blur, view->no_fade, view->hold_world,
                (unsigned)g_modal_age);
    }
    {
        /* the blur behind a modal eases in and out (eight frames) instead
         * of snapping on and off: view->blur becomes its strength, 1..16 */
        static int amount;
        int target = (view->blur && view->mode == EIDOS_VIEW_WORLD) ? 16 : 0;

        if (amount < target) {
            amount = amount + 2 < target ? amount + 2 : target;
        } else if (amount > target) {
            amount = amount - 2 > target ? amount - 2 : target;
        }
        if (view->mode == EIDOS_VIEW_WORLD) {
            view->blur = amount;
        } else {
            amount = 0;
        }
    }
    if (g_released) {
        g_down_x = g_down_y = g_down_wx = g_down_wy = -1;
    }
    screens_done(view);
    g_text_wanted = g_want_text;
    g_objs_wanted = g_want_objs;
    g_3d_wanted = g_want_3d;
    bw_input_set_host_mask(g_take);
    /* a phone's taller hint bar lies over the world, as on a computer: the
     * world keeps the whole window, so it does not move as bars come and
     * go (view->bottom stays 0, as the frame's start left it).  A recipe
     * that shows the game's screen in its own box sets it (the Musical's
     * dress-up, #50: it was zeroed here, so the stage's 3D was drawn at the
     * window's size behind a stage-sized box and a click landed elsewhere) */
    try_frame(&g_ctx);
    ring_apply(&g_ctx);
    fade_apply(&g_canvas);
    if (view->black_world) {
        black_under(&g_canvas);
    }
    keep_prev(&g_canvas);
    /* the phone's controller over all of it, never in the kept picture */
    ui_touchpad_draw(&g_ctx, in, &g_canvas);
    *canvas = &g_canvas;
}
