/*
 * tests/test_switch_touch_mouse.c -- the mouse events made of a finger on the
 * Switch (host/switch/touch_mouse.c), against what SDL3's SDL_touch.c sends.
 * No SDL library.
 */

#include <string.h>

#include "port_test.h"
#include "touch_mouse.h"

#define W 1280
#define H 720

static SDL_Event g_out[SWITCH_TOUCH_MOUSE_MAX];

static int finger(Uint32 type, SDL_FingerID id, float x, float y)
{
    SDL_Event ev;

    memset(&ev, 0, sizeof ev);
    memset(g_out, 0, sizeof g_out);
    ev.type = type;
    ev.tfinger.touchID = 1;
    ev.tfinger.fingerID = id;
    ev.tfinger.x = x;
    ev.tfinger.y = y;
    return switch_touch_mouse(&ev, W, H, g_out);
}

static int held(void)
{
    float x, y;
    SDL_MouseButtonFlags buttons = 0;

    return switch_touch_mouse_state(&x, &y, &buttons) && (buttons & SDL_BUTTON_LMASK) != 0;
}

static void test_tap(void)
{
    float x = 0.0f, y = 0.0f;
    SDL_MouseButtonFlags buttons;

    BW_CHECK_EQ("no finger yet: the real mouse", switch_touch_mouse_state(&x, &y, &buttons), 0);
    BW_CHECK_EQ("down: a move and a press", finger(SDL_EVENT_FINGER_DOWN, 0, 0.5f, 0.25f), 2);
    BW_CHECK_EQ("the move is first", g_out[0].type, SDL_EVENT_MOUSE_MOTION);
    BW_CHECK_EQ("then the press", g_out[1].type, SDL_EVENT_MOUSE_BUTTON_DOWN);
    BW_CHECK_EQ("of the touch mouse", g_out[1].button.which == SDL_TOUCH_MOUSEID, 1);
    BW_CHECK_EQ("its left button", g_out[1].button.button, SDL_BUTTON_LEFT);
    BW_CHECK_EQ("at the finger, x", g_out[1].button.x, 640);
    BW_CHECK_EQ("at the finger, y", g_out[1].button.y, 180);
    BW_CHECK_EQ("held", held(), 1);
    BW_CHECK_EQ("up: a release", finger(SDL_EVENT_FINGER_UP, 0, 0.9f, 0.9f), 1);
    BW_CHECK_EQ("which it is", g_out[0].type, SDL_EVENT_MOUSE_BUTTON_UP);
    BW_CHECK_EQ("where the finger last was", g_out[0].button.x, 640);
    BW_CHECK_EQ("let go", held(), 0);
    BW_CHECK_EQ("the place stays", switch_touch_mouse_state(&x, &y, &buttons) && (int)x == 640 && (int)y == 180, 1);
}

static void test_second_finger(void)
{
    finger(SDL_EVENT_FINGER_DOWN, 0, 0.1f, 0.1f);
    BW_CHECK_EQ("a second finger is no mouse", finger(SDL_EVENT_FINGER_DOWN, 1, 0.8f, 0.8f), 0);
    BW_CHECK_EQ("nor its move", finger(SDL_EVENT_FINGER_MOTION, 1, 0.7f, 0.7f), 0);
    BW_CHECK_EQ("nor its lift", finger(SDL_EVENT_FINGER_UP, 1, 0.7f, 0.7f), 0);
    BW_CHECK_EQ("the first is still held", held(), 1);
    BW_CHECK_EQ("and moves the mouse", finger(SDL_EVENT_FINGER_MOTION, 0, 0.2f, 0.1f), 1);
    BW_CHECK_EQ("by this much", g_out[0].motion.xrel, 128);
    BW_CHECK_EQ("the system takes it: a release", finger(SDL_EVENT_FINGER_CANCELED, 0, 0.2f, 0.1f), 1);
    BW_CHECK_EQ("let go", held(), 0);
}

static void test_edges(void)
{
    finger(SDL_EVENT_FINGER_DOWN, 3, 1.0f, -0.1f);
    BW_CHECK_EQ("kept in the window, x", g_out[0].motion.x, W - 1);
    BW_CHECK_EQ("kept in the window, y", g_out[0].motion.y, 0);
    finger(SDL_EVENT_FINGER_UP, 3, 1.0f, 0.0f);
}

static void test_real_mouse(void)
{
    float x, y;
    SDL_MouseButtonFlags buttons;

    finger(SDL_EVENT_FINGER_DOWN, 0, 0.5f, 0.5f);
    switch_touch_mouse_moved();
    BW_CHECK_EQ("a held finger is not dropped", held(), 1);
    finger(SDL_EVENT_FINGER_UP, 0, 0.5f, 0.5f);
    switch_touch_mouse_moved();
    BW_CHECK_EQ("a real mouse counts again", switch_touch_mouse_state(&x, &y, &buttons), 0);
}

int main(void)
{
    test_tap();
    test_second_finger();
    test_edges();
    test_real_mouse();
    BW_REPORT("test_switch_touch_mouse");
}
