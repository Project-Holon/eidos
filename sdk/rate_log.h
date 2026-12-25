/* sdk/rate_log.h -- the record of a field run (rate_log.c); without
 * EIDOS_RATE_LOG each of these does nothing. */
#ifndef BW_PORT_RATE_LOG_H
#define BW_PORT_RATE_LOG_H

#include "types.h"

void eidos_rate_log_tick(void);                     /* after each step of the game */
void eidos_rate_log_present(void);                  /* a picture has gone to the window */
u32  eidos_rate_keys(void);                         /* the keys the test holds down now */
void eidos_rate_script(int vm, u32 op, u32 at);     /* a script command is about to run */
void eidos_rate_script_wait_end(int vm);
int  eidos_rate_script_wait_fault(void);
void eidos_rate_sequence(int player, u32 seq);      /* a sequence starts */
u32  eidos_rate_step_fault(u32 oldPhase, u32 phase);  /* the player's step phase as the game sees it */
int  eidos_rate_quit(void);                         /* the record is complete: end the run */

#endif
