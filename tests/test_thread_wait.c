/*
 * A thread started beside the game (sdk/plat_thread.h, bw_thread_start_beside)
 * has the normal priority from its start to its end: on a busy PC a low thread
 * gets no turn, and a battle stood still while its map was built.
 */
#include <stdio.h>

#include "../sdk/plat_thread.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static volatile LONG g_low, g_looks;

static void work(void *arg)
{
    int i;

    (void)arg;
    for (i = 0; i < 100; i++) {
        g_low |= GetThreadPriority(GetCurrentThread()) < THREAD_PRIORITY_NORMAL;
        g_looks++;
        Sleep(1);
    }
}

int main(void)
{
    BwThread *t = bw_thread_start_beside(work, NULL);

    Sleep(20);              /* it runs beside the game for a while, then somebody waits for it */
    bw_thread_join(t);
    if (g_low || g_looks != 100) {
        printf("FAIL: the thread had a low priority, or did not end its work (%ld looks)\n", (long)g_looks);
        return 1;
    }
    printf("ok\n");
    return 0;
}
#else
int main(void)
{
    printf("nothing to check: no priorities here\n");
    return 0;
}
#endif
