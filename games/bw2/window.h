/* games/bw2/window.h -- the player's window of the Black 2/White 2 program. */
#ifndef EIDOS_GAMES_BW2_WINDOW_H
#define EIDOS_GAMES_BW2_WINDOW_H

#include "frame.h"

typedef struct Bw2WindowConfig {
    const char *layout;     /* "one", "vertical", "horizontal"; NULL: the settings' */
    const char *speech;     /* "on", "off"; NULL: the settings' */
    int outlines;           /* the 3D's outlines: 0 none, 1 thin; -1: the settings' */
    int scale;              /* the 3D's resolution, 1 to 6; 0: the settings' */
} Bw2WindowConfig;

/* On the thread that runs the frames.  0: the window is open. */
int bw2_window_open(const Bw2WindowConfig *cfg);
/* Before a frame.  1: it was a picture between two frames of the game
 * (engine/boot/refresh.c), and no frame runs now. */
int bw2_window_between(void);
/* After the game's frame: draws, plays the sound, shows, waits, reads the
 * keys.  `shot` is a picture file of the window, or NULL.  When the player
 * closes the window the program ends (boot_finish). */
void bw2_window_frame(const EidosFrameLoop *loop, const char *shot);
/* 1 when a sound device plays (the frame then renders the sound itself). */
int bw2_window_sound(void);
void bw2_window_close(void);
void boot_finish(int status, const char *why);      /* boot.c: the program's end */

#endif
