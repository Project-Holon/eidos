/*
 * host/switch/touch_mouse.c -- the mouse events SDL3 makes of a finger.
 *
 * On every other platform SDL3 also sends the first finger down as the
 * mouse SDL_TOUCH_MOUSEID (SDL_HINT_TOUCH_MOUSE_EVENTS, src/events/SDL_touch.c),
 * and the interface and the DS's touch panel are driven by that mouse.  The
 * Switch's SDL2 sends fingers only, so the same events are made here.
 */

#include <string.h>

#include "touch_mouse.h"

static struct {
    int down, seen;
    SDL_TouchID touch;
    SDL_FingerID finger;
    float x, y;
} g_mouse;

static float clamp_to(float at, int size)
{
    const float last = size > 0 ? (float)(size - 1) : 0.0f;

    return at < 0.0f ? 0.0f : at > last ? last : at;
}

static void put_motion(const SDL_Event *ev, int w, int h, SDL_Event *out)
{
    const float x = clamp_to(ev->tfinger.x * (float)w, w), y = clamp_to(ev->tfinger.y * (float)h, h);

    memset(out, 0, sizeof *out);
    out->type = SDL_EVENT_MOUSE_MOTION;
    out->common.timestamp = ev->common.timestamp;
    out->motion.windowID = ev->tfinger.windowID;
    out->motion.which = SDL_TOUCH_MOUSEID;
    out->motion.state = g_mouse.down ? SDL_BUTTON_LMASK : 0;
    out->motion.x = x;
    out->motion.y = y;
    out->motion.xrel = g_mouse.seen ? x - g_mouse.x : 0.0f;
    out->motion.yrel = g_mouse.seen ? y - g_mouse.y : 0.0f;
    g_mouse.x = x;
    g_mouse.y = y;
    g_mouse.seen = 1;
}

static void put_button(const SDL_Event *ev, int down, SDL_Event *out)
{
    memset(out, 0, sizeof *out);
    out->type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    out->common.timestamp = ev->common.timestamp;
    out->button.windowID = ev->tfinger.windowID;
    out->button.which = SDL_TOUCH_MOUSEID;
    out->button.button = SDL_BUTTON_LEFT;
    out->button.down = down != 0;
    out->button.clicks = 1;
    out->button.x = g_mouse.x;
    out->button.y = g_mouse.y;
}

int switch_touch_mouse(const SDL_Event *ev, int w, int h, SDL_Event out[SWITCH_TOUCH_MOUSE_MAX])
{
    const int followed = g_mouse.down && g_mouse.touch == ev->tfinger.touchID && g_mouse.finger == ev->tfinger.fingerID;

    if (ev->type == SDL_EVENT_FINGER_DOWN && !g_mouse.down) {
        put_motion(ev, w, h, &out[0]);
        g_mouse.down = 1;
        g_mouse.touch = ev->tfinger.touchID;
        g_mouse.finger = ev->tfinger.fingerID;
        put_button(ev, 1, &out[1]);
        return 2;
    }
    if (!followed) {
        return 0;
    }
    if (ev->type == SDL_EVENT_FINGER_MOTION) {
        put_motion(ev, w, h, &out[0]);
        return 1;
    }
    if (ev->type == SDL_EVENT_FINGER_UP || ev->type == SDL_EVENT_FINGER_CANCELED) {
        g_mouse.down = 0;
        put_button(ev, 0, &out[0]);
        return 1;
    }
    return 0;
}

int switch_touch_mouse_state(float *x, float *y, SDL_MouseButtonFlags *buttons)
{
    if (!g_mouse.seen) {
        return 0;
    }
    *x = g_mouse.x;
    *y = g_mouse.y;
    *buttons = g_mouse.down ? SDL_BUTTON_LMASK : 0;
    return 1;
}

void switch_touch_mouse_moved(void)
{
    if (!g_mouse.down) {
        g_mouse.seen = 0;
    }
}
