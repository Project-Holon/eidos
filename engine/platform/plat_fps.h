/*
 * engine/platform/plat_fps.h -- the pictures shown a second (the setting
 * Display > FPS counter).  Pictures, not the game's steps: a slow game skips
 * pictures to keep its speed, and a fast display gets pictures between steps.
 */
#ifndef EIDOS_PLAT_FPS_H
#define EIDOS_PLAT_FPS_H

/* Each presenter calls it where it shows a picture, on the thread that does. */
void eidos_fps_frame(void);
/* Of the last half second; 0 before the first. */
int eidos_shown_fps(void);

#endif
