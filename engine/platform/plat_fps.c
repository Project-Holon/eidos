/* engine/platform/plat_fps.c -- the pictures shown a second (plat_fps.h). */

#include "plat_fps.h"

unsigned long long bw_clock_ns(void);        /* sdk/plat_thread.h */

static volatile int g_fps;

int eidos_shown_fps(void)
{
    return g_fps;
}

void eidos_fps_frame(void)
{
    static unsigned long long since;
    static unsigned n;
    const unsigned long long now = bw_clock_ns();

    n++;
    if (since == 0 || now - since >= 500000000u) {
        g_fps = since == 0 ? 0 : (int)((n * 1000000000ull + (now - since) / 2u) / (now - since));
        since = now;
        n = 0;
    }
}
