/* games/bw2/live.h -- --live FILE: a test played step by step. */
#ifndef EIDOS_GAMES_BW2_LIVE_H
#define EIDOS_GAMES_BW2_LIVE_H

int bw2_live_open(const char *path, const char *out_dir);
/* Before a frame's input.  0: the test asked for the end.  While the file has
 * no line left it waits, and calls `idle` so that the watchdog knows. */
int bw2_live_step(void (*idle)(void));
/* The name of the picture asked for with this frame, or NULL. */
const char *bw2_live_shot(void);

/* live_field.c: the steps where, go, walk, to and exit. */
int bw2_live_field(const char *line, const char *dir);
int bw2_live_walk(void);

/* The person with this number is on the map. */
int bw2_live_person(int id);
/* 1: an event runs, or the game is not on a map. */
int bw2_live_busy(void);

#endif
