/* host/ps4/screen.c, main.c: the television, and what SDL's drivers (sdl_ps4.c) give it. */
#ifndef EIDOS_PS4_SCREEN_H
#define EIDOS_PS4_SCREEN_H
#include <stdint.h>

#define PS4_W 1920
#define PS4_H 1080

int ps4_screen_init(void);
/* The picture to draw on, and showing it (waits for the television). */
uint32_t *ps4_screen_back(void);
void ps4_screen_flip(void);

/* A frame of the game's (XRGB8888), from the game's thread: copied, and shown
 * by the entry's thread.  cx, cy: a cursor on it, or cx < 0. */
void ps4_game_frame(const void *pixels, int w, int h, int pitch, int cx, int cy);
/* The entry's thread: waits at most `ms` for a frame and draws it on the back
 * picture.  0: there was none. */
int ps4_game_frame_draw(int ms);

extern int ps4_pad;             /* scePadOpen's */
void ps4_screen_give(void);             /* the game's thread: the television is Vulkan's from here on */
int ps4_screen_given(void);             /* the entry's thread: whether it is */

#endif
