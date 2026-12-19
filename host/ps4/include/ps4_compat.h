/* Before every source of the PS4 build: what OpenOrbis's headers get wrong
 * for its kernel. */
#ifndef EIDOS_PS4_COMPAT_H
#define EIDOS_PS4_COMPAT_H
#ifndef __ASSEMBLER__

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

/* Pointers here: the system's init functions write 8 bytes to them.  The
 * headers have musl's, of 4 bytes, so what lies beside one was overwritten. */
typedef struct { void *p; } pthread_mutexattr_t;
typedef struct { void *p; } pthread_condattr_t;
typedef struct { void *p; } pthread_barrierattr_t;
#define __DEFINED_pthread_mutexattr_t
#define __DEFINED_pthread_condattr_t
#define __DEFINED_pthread_barrierattr_t

#include <time.h>

/* The header has Linux's numbers; 1 is CLOCK_VIRTUAL here, the process's
 * processor time. */
#undef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
#undef CLOCK_MONOTONIC_RAW

#endif /* __ASSEMBLER__ */
#endif
