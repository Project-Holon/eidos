/*
 * A thread started beside the game (sdk/plat_thread.h, bw_thread_start_beside)
 * has a low priority.  When the game waits for it, it must get a normal one:
 * on a busy PC a low thread gets no turn, and a battle stood still while its
 * map was built.
 */
#include <stdio.h>

#include "../sdk/plat_thread.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static volatile LONG g_low, g_raised;

/* Works until its priority was low and is normal again, a minute at most (a busy PC gives a low thread few turns). */
static void work(void *arg)
{
    const ULONGLONG end = GetTickCount64() + 60000u;

    (void)arg;
    while (GetTickCount64() < end) {
        const int now = GetThreadPriority(GetCurrentThread());

        if (now < THREAD_PRIORITY_NORMAL) {
            g_low = 1;
        } else if (g_low) {
            g_raised = 1;
            return;
        }
        Sleep(1);
    }
}

int main(void)
{
    BwThread *t = bw_thread_start_beside(work, NULL);

    int i;

    for (i = 0; i < 3000 && !g_low; i++) {
        Sleep(10);          /* until it had its first turn */
    }
    Sleep(100);             /* it runs beside the game for a while, still low */
    if (!g_low || g_raised) {
        printf("FAIL: the thread was not low before anybody waited\n");
        return 1;
    }
    bw_thread_join(t);
    if (!g_raised) {
        printf("FAIL: the thread stayed low while it was waited for\n");
        return 1;
    }
    printf("ok\n");
    return 0;
}
#else
int main(void)
{
    printf("nothing to check: no low priority here\n");
    return 0;
}
#endif
