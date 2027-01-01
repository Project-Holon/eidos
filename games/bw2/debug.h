/* games/bw2/debug.h -- steps that put the game in a state (tests). */
#ifndef EIDOS_GAMES_BW2_DEBUG_H
#define EIDOS_GAMES_BW2_DEBUG_H

/* 1: the line was one of these steps. */
int bw2_debug_line(const char *line);
/* Before a frame's input: 1 while a `quiet` step still waits. */
int bw2_debug_waiting(void);
void bw2_debug_frame(void);             /* once a frame of a scripted run */
/* EIDOS_DEBUG_PARTY, EIDOS_DEBUG_WARP and EIDOS_DEBUG_BATTLE, each once the
 * field is quiet (docs/test-switches.md). */
void bw2_debug_env(void);

/* What `until` waits for: 'z' the field of a zone runs, 'o' an overlay is loaded, 'g' it is gone. */
int bw2_debug_reached(char what, unsigned number);

#endif
