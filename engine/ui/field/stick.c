/*
 * engine/ui/field/stick.c -- walking with the stick.
 */

#include "field.h"

Stick g_field_stick;

/* A card over the world (the Union Room's, the Entralink's): the rectangle
 * it took last frame, where a press is the card's, not the stick's. */
EidosUiRect g_field_card;

extern int eidos_platform_touch_world_stick(int *ax, int *ay, int *cx, int *cy) __attribute__((weak));

#define TAP_NS     200000000ull     /* a finger's tap is shorter than this, a held one is B (real time: the
                                       same while fast forward runs) */
#define AWAY_FRAMES 60u             /* the field was not on screen for this long: no finger is remembered */

static int g_act;                   /* a finger holds the right half                    */
static u64 g_act_ns, g_left_ns;     /* when it, and the walking one, went down          */
static int g_walk_f;                /* the stick follows the platform's walking finger   */

static int on_card(int x, int y)
{
    return g_field_card.w > 0 && x >= g_field_card.x && x < g_field_card.x + g_field_card.w && y >= g_field_card.y
           && y < g_field_card.y + g_field_card.h;
}

static void stick_start(const EidosUiFrame *in, int wx, int wy)
{
    g_field_stick.on = 1;
    g_field_stick.ax = wx;
    g_field_stick.ay = wy;
    g_field_stick.moved = 0;
    g_field_stick.since = in->frame;
}

/* The held stick at canvas pixel (x, y): its keys, and the picture. */
static void stick_go(EidosUiCtx *c, int x, int y, int run, int edge_run)
{
    const int k = c->canvas->k, ax = g_field_stick.ax / k, ay = g_field_stick.ay / k;
    int dx = x - ax, dy = y - ay, adx, ady, kx, ky;
    const double dist = sqrt((double)dx * dx + (double)dy * dy);

    if (edge_run) {
        run |= dist >= STICK_R;
    }
    if (dist >= STICK_DEAD) {
        g_field_stick.moved = 1;
        adx = dx < 0 ? -dx : dx;
        ady = dy < 0 ? -dy : dy;
        eidos_ui_press((adx >= ady ? (dx > 0 ? BW_KEY_RIGHT : BW_KEY_LEFT) : (dy > 0 ? BW_KEY_DOWN : BW_KEY_UP))
                       | (run ? BW_KEY_B : 0u), 2);
    }
    /* the ring where it went down, the knob under the finger, kept on the
     * ring; the ring turns cyan while running */
    kx = dx;
    ky = dy;
    if (dist > STICK_R) {
        kx = (int)(dx * STICK_R / dist);
        ky = (int)(dy * STICK_R / dist);
    }
    ui_ellipse(c, ax - STICK_R, ay - STICK_R, 2 * STICK_R + 1, 2 * STICK_R + 1, UI_INK, UI_NONE, 90);
    ui_ellipse(c, ax - STICK_R, ay - STICK_R, 2 * STICK_R + 1, 2 * STICK_R + 1, UI_NONE, run ? UI_CYAN : UI_WHITE,
               run ? 220 : 120);
    ui_ellipse(c, ax + kx - STICK_KNOB, ay + ky - STICK_KNOB, 2 * STICK_KNOB + 1, 2 * STICK_KNOB + 1, UI_WHITE,
               UI_NONE, 150);
    ui_ellipse(c, ax + kx - STICK_KNOB, ay + ky - STICK_KNOB, 2 * STICK_KNOB + 1, 2 * STICK_KNOB + 1, UI_NONE,
               UI_WHITE, 230);
}

/* The mouse: hold and pull anywhere to walk, further to run; a short click is A. */
static void stick_mouse(EidosUiCtx *c, const EidosUiFrame *in, int top, int blocked)
{
    int x, y, pressed, released;
    const int down = eidos_ui_pointer(&x, &y, &pressed, &released), k = c->canvas->k;

    if (pressed && !blocked && x >= 0 && y > top && !on_card(x, y)) {
        stick_start(in, x * k, y * k);
    }
    if (!g_field_stick.on) {
        return;
    }
    if (!down || blocked) {
        if (released && !blocked && !g_field_stick.moved && in->frame - g_field_stick.since < STICK_TAP) {
            eidos_ui_press(BW_KEY_A, 4);
        }
        g_field_stick.on = 0;
        return;
    }
    stick_go(c, x, y, 0, 1);
}

/* Fingers: the left half is strictly dedicated to the analog walking stick,
 * and the right half is strictly dedicated to touch buttons (tap = A, hold = B),
 * both usable simultaneously and independently with two fingers. */
static void stick_touch(EidosUiCtx *c, const EidosUiFrame *in, int top, int blocked)
{
    static int was_down;
    static u32 last;
    const int k = c->canvas->k, half = c->canvas->w / 2;
    const u64 now = bw_clock_ns();
    int x, y, pressed, released, wax = 0, way = 0, wx = 0, wy = 0, start, b = 0, walk;
    const int down = eidos_ui_pointer(&x, &y, &pressed, &released);
    const int finger = eidos_platform_touch_world_stick != NULL
                       && eidos_platform_touch_world_stick(&wax, &way, &wx, &wy);

    if (in->frame - last > AWAY_FRAMES) {
        g_act = g_field_stick.on = g_walk_f = 0;
        was_down = down;                /* (a finger held since before the field came back starts nothing) */
    }
    last = in->frame;
    start = x >= 0 && y > top && (pressed || (down && !was_down)) && !on_card(x, y) && !blocked;
    was_down = down;

    /* Right half: touch buttons only (tap = A, hold = B). */
    if (start && x >= half) {
        g_act = 1;
        g_act_ns = now;
    }
    if (g_act) {
        if (down && (x < 0 || x >= half)) {
            b = !blocked && now - g_act_ns >= TAP_NS;
        } else {
            if (!blocked && now - g_act_ns < TAP_NS) {
                eidos_ui_press(BW_KEY_A, 4);
            }
            g_act = 0;
        }
    }

    /* Left half: analog stick only (never fires A/B on tap). */
    if (finger && !g_walk_f && !blocked && wax / k < half && way / k > top && !on_card(wax / k, way / k)) {
        stick_start(in, wax, way);
        g_left_ns = now;
        g_walk_f = 1;
    } else if (!finger && !g_walk_f && start && x < half) {
        /* (a platform with one finger, or a tap that went down and up between two frames) */
        stick_start(in, x * k, y * k);
        g_left_ns = now;
    }
    walk = g_field_stick.on && (g_walk_f ? finger : down);
    if (!walk) {
        g_field_stick.on = g_walk_f = 0;
    } else if (!blocked) {
        /* (in a talk the stick waits, and goes on after it if the finger is still there) */
        stick_go(c, g_walk_f ? wx / k : x, g_walk_f ? wy / k : y, b, 0);
    }
    if (b) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/* `top`: the world starts under it (the bar); `blocked`: a talk or a choice
 * is up.  Nothing while the on-screen controller is there: it has its own. */
void field_stick(EidosUiCtx *c, const EidosUiFrame *in, int top, int blocked)
{
    if (eidos_ui_touchpad_on()) {
        g_act = g_field_stick.on = g_walk_f = 0;
    } else if (eidos_ui_is_touch() || g_walk_f) {
        stick_touch(c, in, top, blocked);
    } else {
        g_act = 0;
        stick_mouse(c, in, top, blocked);
    }
}
