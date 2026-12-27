/* games/bw2/window.h -- the player's window of the Black 2/White 2 program. */
#ifndef EIDOS_GAMES_BW2_WINDOW_H
#define EIDOS_GAMES_BW2_WINDOW_H

#include "frame.h"

typedef struct Bw2WindowConfig {
    const char *layout;     /* "vertical" (NULL too) or "horizontal" */
    int outlines;           /* the 3D's outlines: 0 none, as for Black; 1 thin */
    int scale;              /* the 3D's resolution, 1 to 6; 0: what fits the window */
} Bw2WindowConfig;

/* On the thread that runs the frames.  0: the window is open. */
int bw2_window_open(const Bw2WindowConfig *cfg);
/* After the game's frame: draws, plays the sound, shows, waits, reads the
 * keys.  `shot` is a picture file of the window, or NULL.  0: the player
 * closed the window. */
int bw2_window_frame(const EidosFrameLoop *loop, const char *shot);
/* 1 when a sound device plays (the frame then renders the sound itself). */
int bw2_window_sound(void);
void bw2_window_close(void);

#endif
