/*
 * sdk/plat_crew.c -- the crew (sdk/plat_crew.h).
 */

#include <stdint.h>
#include <stdlib.h>

#include "plat_crew.h"
#include "plat_thread.h"

#if defined(__wasm__)

#include "wasm_host.h"

static void crew_task(void *ctx, unsigned index)
{
    BwCrewJob *job = (BwCrewJob *)ctx;

    (void)index;
    job->fn(job->arg);
    bw_shared_lock();               /* (what fn wrote is out before done is) */
    job->done = 1;
    bw_shared_unlock();
}

int bw_crew_give(unsigned i, BwCrewJob *job, int soon)
{
    if (i >= BW_CREW_MAX || !bw_thread_beside()) {
        return 0;
    }
    job->done = 0;
    return bw_host_crew_give(i, (unsigned)(uintptr_t)crew_task, job, soon) != 0;
}

unsigned bw_crew_size(void)
{
    const unsigned n = bw_host_cores();

    return n <= 2u ? 1u : n - 1u < BW_CREW_MAX ? n - 1u : BW_CREW_MAX;
}

#else

/* A thread for each job: starting one costs next to nothing beside the job. */
typedef struct Hand {
    BwThread *thread;
    BwCrewJob *job;
    volatile int over;
} Hand;
static Hand g_hand[BW_CREW_MAX];

static void crew_main(void *arg)
{
    Hand *h = (Hand *)arg;

    h->job->fn(h->job->arg);
    bw_shared_lock();               /* (what fn wrote is out before done is) */
    h->job->done = 1;               /* (from here on the job is its owner's again) */
    h->over = 1;
    bw_shared_unlock();
}

int bw_crew_give(unsigned i, BwCrewJob *job, int soon)
{
    Hand *h = &g_hand[i < BW_CREW_MAX ? i : 0u];

    if (i >= BW_CREW_MAX || (h->thread != NULL && !h->over)) {
        return 0;
    }
    bw_thread_join(h->thread);      /* (the last job's; NULL: nothing) */
    job->done = 0;
    h->job = job;
    h->over = 0;
    h->thread = soon ? bw_thread_start(crew_main, h) : bw_thread_start_beside(crew_main, h);
    return 1;
}

unsigned bw_crew_size(void)
{
    const unsigned n = bw_cpu_count();

    return n <= 2u ? 1u : n - 1u < BW_CREW_MAX ? n - 1u : BW_CREW_MAX;
}

#endif

int bw_crew_carried(void)
{
#if defined(__wasm__)
    return bw_host_carried();
#elif defined(__vita__) || defined(__SWITCH__) || defined(__ANDROID__)
    return 1;
#else
    return 0;
#endif
}

int bw_crew_done(const BwCrewJob *job)
{
    if (!job->done) {
        return 0;
    }
    bw_shared_lock();
    bw_shared_unlock();
    return 1;
}
