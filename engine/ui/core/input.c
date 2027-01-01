/*
 * engine/ui/core/input.c -- the pointer, the touch and the keys a recipe reads, and
 * the taps and presses it gives the game.
 */

#include <stdlib.h>
#include <stdio.h>
#include "core.h"

u32 g_ui_tap_end;

void eidos_ui_tap(int x, int y, u32 frames)
{
    if (x < 0 || y < 0 || x >= BW_TOUCH_WIDTH || y >= BW_TOUCH_HEIGHT) {
        return;
    }
    g_ui_tap_end = bw_input_frame_number() + (frames == 0 ? 1 : frames) + 2;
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
    g_ui_tap_end = f + 2 + steps * 2 + 6;
}

u32 g_ui_b_frame = 0x80000000u;     /* the input frame of the last B (the player's or a recipe's) */

/* The input frame of the last B, the player's or one a recipe pressed (a
 * hint, a right click). */
u32 eidos_ui_b_frame(void)
{
    return g_ui_b_frame;
}

void eidos_ui_press(u32 keys, u32 frames)
{
    if (keys & BW_KEY_B) {
        g_ui_b_frame = bw_input_frame_number();
    }
    (void)bw_input_inject(keys & BW_KEY_GAME, frames == 0 ? 1 : frames);
}

void eidos_ui_hint_press(u32 keys)
{
    u32 mine = keys & (g_ui_take | g_ui_take_last) & BW_KEY_GAME;

    g_ui_tap_keys |= mine;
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
#define DRAG_STEP  16
#define DRAG_STEP_TOUCH 24          /* a finger's: it moves further than a mouse for the same meaning */
#define DRAG_SLOP  6
#define DRAG_SLOP_TOUCH 12
#define SB_MAX     8
#define SB_GRIP    7               /* canvas pixels round a bar a finger takes */

typedef struct ScrollBarSeen {
    EidosUiRect r;                  /* the track, canvas pixels             */
    int first, shown, total;
    int k;                          /* the canvas's scale it was drawn at   */
} ScrollBarSeen;

int g_ui_wx = -1, g_ui_wy = -1;    /* the pointer in window pixels (ui_read_mouse) */

static ScrollBarSeen g_sb_seen[2][SB_MAX];     /* [0] this frame's, [1] the last frame's */
static int g_sb_n[2];
static int g_sb_press = -1;        /* the bar (of the last frame's) the press went down on */
static int g_sb_to = -1;           /* ... the place last asked for: each frame asks only for the change since,
                                      so a list that takes its steps over several frames (the Bag) does not
                                      overshoot */
static int g_drag_y, g_drag_acc, g_dragged, g_drag_steps;
static int g_drag_dy;              /* this frame's part of the drag, canvas pixels (eidos_ui_scroll_px) */
static int g_hover_off, g_hover_mx = -1, g_hover_my = -1;   /* no hover while a drag runs, nor after it lifts
                                                                until the pointer moves (a list whose rows take
                                                                the cursor on hover would follow the finger) */
int g_ui_touch;                 /* the pointer is a finger: after any lift too (a finger that is up points at
                                       nothing; SDL keeps its last place, which would stay lit) */

void eidos_ui_note_scrollbar(int x, int y, int w, int h, int first, int shown, int total)
{
    ScrollBarSeen *b;

    if (g_sb_n[0] >= SB_MAX || total <= shown || h <= 0) {
        return;
    }
    b = &g_sb_seen[0][g_sb_n[0]++];
    b->r.x = x + g_ui_ctx.ox;
    b->r.y = y + g_ui_ctx.oy;
    b->r.w = w;
    b->r.h = h;
    b->first = first;
    b->shown = shown;
    b->total = total;
    b->k = g_ui_k;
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
        if (g_ui_wx >= 0 && inside(r, g_ui_wx / k, g_ui_wy / k)) {
            return i;
        }
    }
    return -1;
}

/* EIDOS_TOUCH_LOG=1: what a press and a release are to the interface, to see why a tap was no click. */
static void touch_log(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_TOUCH_LOG") != NULL;
    }
    if (on && (g_ui_pressed || g_ui_released)) {
        fprintf(stderr, "ui: pressed %d released %d down %d at %d %d, went down at %d %d, dragged %d, bar %d, touch %d\n",
                g_ui_pressed, g_ui_released, g_ui_down, g_ui_mx, g_ui_my, g_ui_down_x, g_ui_down_y,
                g_dragged, g_sb_press, g_ui_touch);
    }
}

/* Once a frame, after the pointer is read: the drag's steps, the bars. */
void ui_touch_scroll_update(void)
{
    touch_log();
    memcpy(g_sb_seen[1], g_sb_seen[0], sizeof g_sb_seen[0]);
    g_sb_n[1] = g_sb_n[0];
    g_sb_n[0] = 0;
    g_drag_steps = 0;
    g_drag_dy = 0;
    if (g_ui_released && (g_dragged || g_sb_press >= 0 || g_ui_touch)) {
        g_hover_off = 1;
        g_hover_mx = g_ui_mx;
        g_hover_my = g_ui_my;
    } else if (g_hover_off && !g_ui_down && (g_ui_mx != g_hover_mx || g_ui_my != g_hover_my)) {
        g_hover_off = 0;
    }
    if (g_ui_pressed && g_ui_my >= 0) {
        g_hover_off = 0;
        g_drag_y = g_ui_my;
        g_drag_acc = 0;
        g_dragged = 0;
        g_sb_press = bar_under();
        g_sb_to = g_sb_press >= 0 ? g_sb_seen[1][g_sb_press].first : -1;
        return;
    }
    if (!g_ui_down || g_ui_my < 0 || g_sb_press >= 0) {
        return;
    }
    {
        const int slop = g_ui_touch ? DRAG_SLOP_TOUCH : DRAG_SLOP, step = g_ui_touch ? DRAG_STEP_TOUCH : DRAG_STEP;

        g_drag_dy = g_ui_my - g_drag_y;
        g_drag_acc += g_drag_dy;
        g_drag_y = g_ui_my;
        if (!g_dragged) {
            if (g_ui_my - g_ui_down_y <= slop && g_ui_down_y - g_ui_my <= slop) {
                g_drag_dy = 0;
                return;
            }
            g_dragged = 1;
            g_drag_dy = 0;          /* (a list that follows the pixels starts from here: no jump of the slop) */
        }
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
    r.x += g_ui_ctx.ox;
    r.y += g_ui_ctx.oy;
    ui_touchpad_note(r);            /* the phone's controller keeps clear of it in a battle */
    if (inside(r, g_ui_mx, g_ui_my)) {
        if (g_ui_mouse_live && !g_hover_off && !(g_ui_down && (g_dragged || g_sb_press >= 0))) {
            s |= EIDOS_UI_HOVER;
        }
        if (g_ui_released && inside(r, g_ui_down_x, g_ui_down_y) && !g_dragged && g_sb_press < 0) {
            s |= EIDOS_UI_CLICK;
        }
    }
    return s;
}

int eidos_ui_mouse_pos(int *x, int *y)
{
    if (x != NULL) *x = g_ui_mx < 0 ? -1 : g_ui_mx - g_ui_ctx.ox;
    if (y != NULL) *y = g_ui_my < 0 ? -1 : g_ui_my - g_ui_ctx.oy;
    return g_ui_mx >= 0;
}

void eidos_ui_want_text(int on)
{
    if (on) {
        g_ui_want_text = 1;
    }
}

int eidos_ui_text_wanted(void)
{
    return g_ui_text_wanted;
}

void eidos_ui_want_objs(int screen)
{
    if (screen == 0 || screen == 1) {
        g_ui_want_objs |= 1 << screen;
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
void ui_screens_done(const EidosUiView *view)
{
    static struct { char scene[48]; int key; } seen[256];
    static int n, on = -1;
    int key, i;

    g_screens_read = g_screens_now;
    g_screens_now = 0;
    if (on < 0) {
        on = ui_getenv("EIDOS_UI_SCREEN_LOG") != NULL;
    }
    if (!on || g_ui_scene == NULL) {
        return;
    }
    key = g_screens_read | (view->mode << 2) | ((view->hide_2d != 0) << 5) | ((view->world_screen & 1) << 6)
        | ((view->follow_3d != 0) << 7) | ((view->hold_world != 0) << 8) | ((view->blur != 0) << 9);
    for (i = 0; i < n; i++) {
        if (seen[i].key == key && strncmp(seen[i].scene, g_ui_scene, sizeof seen[i].scene - 1) == 0) {
            return;
        }
    }
    if (n < 256) {
        snprintf(seen[n].scene, sizeof seen[n].scene, "%s", g_ui_scene);
        seen[n++].key = key;
    }
    fprintf(stderr, "eidos: screens: %s reads %s%s%s, mode %d, 2D %s, world on the %s screen%s%s%s (input frame %u)\n", g_ui_scene,
            (g_screens_read & 1) ? "top " : "", (g_screens_read & 2) ? "bottom " : "", g_screens_read == 0 ? "none" : "", view->mode,
            view->hide_2d ? "hidden" : "shown", (view->world_screen & 1) ? "bottom" : "top", view->follow_3d ? ", follows the 3D" : "",
            view->hold_world ? ", held" : "", view->blur ? ", blurred" : "", bw_input_frame_number());
}

int eidos_ui_objs_wanted(void)
{
    return g_ui_objs_wanted;
}

void eidos_ui_want_3d(void)
{
    g_ui_want_3d = 1;
}

int eidos_ui_3d_wanted(void)
{
    return g_ui_3d_wanted;
}

int eidos_ui_keys_lit(void)
{
    return !g_ui_mouse_live;
}

int eidos_ui_hover_live(void)
{
    return g_ui_mouse_live && !g_hover_off;
}

/* The setting "Touch bar size": the bars at the top and bottom are taller. */
int eidos_ui_touch_bars(void)
{
    return eidos_settings_get(EIDOS_OPT_TOUCH_BARS) != 0;
}

int eidos_ui_is_touch(void)
{
    return g_ui_touch;
}

int eidos_ui_right_click(void)
{
    return g_ui_right;
}

int eidos_ui_pointer(int *x, int *y, int *pressed, int *released)
{
    *x = g_ui_mx;
    *y = g_ui_my;
    *pressed = g_ui_pressed;
    *released = g_ui_released;
    return g_ui_down;
}

int eidos_ui_held(void)
{
    return g_ui_down;
}

int eidos_ui_wheel(EidosUiRect r)
{
    int s = 0;

    r.x += g_ui_ctx.ox;
    r.y += g_ui_ctx.oy;
    if (inside(r, g_ui_mx, g_ui_my)) {
        s += g_ui_wheel;
    }
    if (g_drag_steps != 0 && inside(r, g_ui_down_x, g_ui_down_y)) {
        s += g_drag_steps;
    }
    if (g_sb_press >= 0 && g_ui_down && g_ui_my >= 0) {
        /* the list whose bar the press took (the bar inside it or just
         * right of it, beside its rows): to the place under the finger */
        const ScrollBarSeen *b = &g_sb_seen[1][g_sb_press];

        if (b->r.x >= r.x - 2 && b->r.x <= r.x + r.w + 16 && b->r.y < r.y + r.h && b->r.y + b->r.h > r.y) {
            int th = b->r.h * b->shown / b->total, span = b->r.h - th, to;

            th = th < 8 ? 8 : th;
            span = b->r.h - th;
            to = span > 0 ? (g_ui_my - b->r.y - th / 2) * (b->total - b->shown) / span : 0;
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

    if (max_px <= 0) {
        *scroll_px = 0;
        return 0;
    }
    r.x += g_ui_ctx.ox;
    r.y += g_ui_ctx.oy;
    if (g_ui_wheel != 0 && inside(r, g_ui_mx, g_ui_my)) {
        *scroll_px -= g_ui_wheel * row_pitch;
    }
    if (g_dragged && g_sb_press < 0 && inside(r, g_ui_down_x, g_ui_down_y)) {
        *scroll_px -= g_drag_dy;
        active = 1;
    }
    if (g_sb_press >= 0 && g_ui_down && g_ui_my >= 0) {
        /* the bar beside this list: to the place under the finger */
        const ScrollBarSeen *b = &g_sb_seen[1][g_sb_press];

        if (b->r.x >= r.x - 2 && b->r.x <= r.x + r.w + 16 && b->r.y < r.y + r.h && b->r.y + b->r.h > r.y) {
            const int th = ui_max(8, b->r.h * b->shown / b->total), span = b->r.h - th;

            *scroll_px = span > 0 ? (g_ui_my - b->r.y - th / 2) * max_px / span : 0;
            active = 1;
        }
    }
    *scroll_px = ui_clamp(*scroll_px, 0, max_px);
    return active;
}
