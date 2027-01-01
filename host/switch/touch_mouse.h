/* host/switch/touch_mouse.h -- the mouse events SDL3 makes of a finger (touch_mouse.c). */
#ifndef EIDOS_SWITCH_TOUCH_MOUSE_H
#define EIDOS_SWITCH_TOUCH_MOUSE_H

#include <SDL3/SDL.h>

/* The most mouse events one finger event makes. */
#define SWITCH_TOUCH_MOUSE_MAX 2

/* Writes the mouse events that go before finger event `ev` in a window of w x h.  Returns how many. */
int switch_touch_mouse(const SDL_Event *ev, int w, int h, SDL_Event out[SWITCH_TOUCH_MOUSE_MAX]);

/* The mouse as the finger left it.  0: a real mouse moved since, or no finger was seen. */
int switch_touch_mouse_state(float *x, float *y, SDL_MouseButtonFlags *buttons);

/* A real mouse moved: its place counts again. */
void switch_touch_mouse_moved(void);

#endif
