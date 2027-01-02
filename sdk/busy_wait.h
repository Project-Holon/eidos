/*
 * sdk/busy_wait.h -- the game's waits that turn round without ever sleeping
 * (sdk/busy_wait.c).
 */
#ifndef EIDOS_BUSY_WAIT_H
#define EIDOS_BUSY_WAIT_H

#ifdef __cplusplus
extern "C" {
#endif

/* What the game waits for in such a loop at this moment: */
#define BW_BUSY_NO     0
#define BW_BUSY_NET    1        /* A or B on a connection's error screen */
#define BW_BUSY_HALT   2        /* nothing: the game has stopped for good, and shows its error picture */
int bw_busy_waiting(void);

#ifdef __cplusplus
}
#endif
#endif
