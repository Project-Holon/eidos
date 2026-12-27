/*
 * games/bw2/norate.c -- the record of a field run (sdk/rate_log.c), which this
 * program does not have: it tests the frame rate setting, and Black 2 keeps
 * the DS's 30 pictures a second in the field so far.  Every answer is the one
 * the recorder gives while no record runs.
 */

#include "rate_log.h"

void eidos_rate_log_refresh(unsigned long long left_ns);
void eidos_rate_log_shown(double part, double player, const s32 *body, const s32 *board, const s32 *eye,
                          const s32 *ride, const s32 *frame);
void eidos_rate_log_moved(const s32 *at, s32 from, s32 to, s32 end, double part);
void eidos_rate_log_update(u32 trg, u32 cont, unsigned long long ahead_ns);
void eidos_rate_log_step(unsigned long long due_ns, int early);

void eidos_rate_log_refresh(unsigned long long left_ns) { (void)left_ns; }

void eidos_rate_log_shown(double part, double player, const s32 *body, const s32 *board, const s32 *eye,
                          const s32 *ride, const s32 *frame)
{
    (void)part; (void)player; (void)body; (void)board; (void)eye; (void)ride; (void)frame;
}

void eidos_rate_log_moved(const s32 *at, s32 from, s32 to, s32 end, double part)
{
    (void)at; (void)from; (void)to; (void)end; (void)part;
}

void eidos_rate_log_update(u32 trg, u32 cont, unsigned long long ahead_ns) { (void)trg; (void)cont; (void)ahead_ns; }
void eidos_rate_log_step(unsigned long long due_ns, int early) { (void)due_ns; (void)early; }
