/*
 * engine/access/nav_trace.c -- EIDOS_ACCESS_NAV=1: what the navigation does,
 * on stderr: each way that is looked for, how it ends, what the search cost.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "nav_int.h"

int nav_tracing(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_ACCESS_NAV") != NULL || getenv("EIDOS_ACCESS_TOUR") != NULL;
    }
    return on;
}

void nav_trace(const char *fmt, ...)
{
    va_list ap;

    if (!nav_tracing()) {
        return;
    }
    fprintf(stderr, "nav: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
}

double nav_ms(void)
{
    struct timespec t;

    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) {
        return 0.0;
    }
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}
