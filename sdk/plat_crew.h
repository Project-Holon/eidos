/*
 * sdk/plat_crew.h -- threads for many small jobs beside the game.
 *
 * bw_thread_start_beside (sdk/plat_thread.h) is for one long job at a time: the battle's map.  This is for jobs of a part
 * of a second each, several at once when nothing else needs the machine: the shading of the battle's sprites
 * (sdk/battle_shade.c).  A job must keep to what holds between real threads (the comment at beside_task in
 * sdk/plat_thread.c): the heap, files, bw_shared_lock.
 */
#ifndef BW_PORT_PLAT_CREW_H
#define BW_PORT_PLAT_CREW_H

#define BW_CREW_MAX 8u

typedef struct BwCrewJob {
    void (*fn)(void *arg);
    void *arg;
    volatile int done;              /* read it through bw_crew_done */
} BwCrewJob;

/* `job` to thread `i` (below BW_CREW_MAX).  1: it was taken, and stays the crew's until bw_crew_done.  0: that thread is
 * still busy, or there is none (a host whose threads take turns).  soon: the game will want the result in a moment, so
 * not at the low priority of work done ahead. */
int bw_crew_give(unsigned i, BwCrewJob *job, int soon);

/* 1 when the job's fn has returned: what it made may be read, and the job given again. */
int bw_crew_done(const BwCrewJob *job);

/* How many threads the crew may use at once on this machine, one core left for the game. */
unsigned bw_crew_size(void);

/* 1 on a phone or the Switch: no long work that nobody asked for (the battery). */
int bw_crew_carried(void);

#endif
