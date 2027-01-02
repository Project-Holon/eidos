/*
 * sdk/plat_thread.c -- mutex, condition variable and thread start, for
 * Win32 and for POSIX.
 *
 * The one platform file of the OS layer (sdk/plat_thread.h says why it
 * exists).  Win32 uses CRITICAL_SECTION and CONDITION_VARIABLE (Vista and
 * later) and CreateThread; everything else uses pthreads.  C11 <threads.h>
 * would cover both, but MSVC and older macOS SDKs do not ship it, so the two
 * native APIs are the portable choice.
 */

#include <stdint.h>
#include <stdlib.h>

#include "plat_thread.h"
#include "port.h"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

struct BwMutex  { CRITICAL_SECTION cs; };
struct BwCond   { CONDITION_VARIABLE cv; };
struct BwThread { HANDLE h; void (*fn)(void *); void *arg; };

BwMutex *bw_mutex_create(void)
{
    BwMutex *m = (BwMutex *)malloc(sizeof(*m));
    if (m == NULL) {
        bw_panic("bw_mutex_create", 0, "out of memory");
    }
    InitializeCriticalSection(&m->cs);
    return m;
}

void bw_mutex_destroy(BwMutex *m)
{
    if (m != NULL) {
        DeleteCriticalSection(&m->cs);
        free(m);
    }
}

void bw_mutex_lock(BwMutex *m)   { EnterCriticalSection(&m->cs); }
void bw_mutex_unlock(BwMutex *m) { LeaveCriticalSection(&m->cs); }

BwCond *bw_cond_create(void)
{
    BwCond *c = (BwCond *)malloc(sizeof(*c));
    if (c == NULL) {
        bw_panic("bw_cond_create", 0, "out of memory");
    }
    InitializeConditionVariable(&c->cv);
    return c;
}

void bw_cond_destroy(BwCond *c)
{
    free(c);   /* a Win32 condition variable owns no resources */
}

void bw_cond_wait(BwCond *c, BwMutex *m)
{
    SleepConditionVariableCS(&c->cv, &m->cs, INFINITE);
}

void bw_cond_broadcast(BwCond *c)
{
    WakeAllConditionVariable(&c->cv);
}

static DWORD WINAPI bw_thread_entry(LPVOID p)
{
    BwThread *t = (BwThread *)p;
    ULONG guarantee = 64 * 1024;    /* the crash report's room on an overflow */

    SetThreadStackGuarantee(&guarantee);
    t->fn(t->arg);
    return 0;
}

BwThread *bw_thread_try(void (*fn)(void *arg), void *arg, int core, int prio)
{
    BwThread *t = (BwThread *)malloc(sizeof(*t));

    (void)core;
    (void)prio;
    if (t == NULL) {
        return NULL;
    }
    t->fn = fn;
    t->arg = arg;
    t->h = CreateThread(NULL, 0, bw_thread_entry, t, 0, NULL);
    if (t->h == NULL) {
        free(t);
        return NULL;
    }
    return t;
}

BwThread *bw_thread_start(void (*fn)(void *arg), void *arg)
{
    BwThread *t = bw_thread_try(fn, arg, -1, 0);

    if (t == NULL) {
        bw_panic("bw_thread_start", 0, "CreateThread failed");
    }
    return t;
}

BwThread *bw_thread_start_beside(void (*fn)(void *arg), void *arg)
{
    return bw_thread_start(fn, arg);
}

int bw_thread_beside(void)
{
    return 1;
}

static CRITICAL_SECTION g_shared;
static INIT_ONCE g_shared_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK shared_init(PINIT_ONCE once, PVOID arg, PVOID *ctx)
{
    (void)once;
    (void)arg;
    (void)ctx;
    InitializeCriticalSection(&g_shared);
    return TRUE;
}

void bw_shared_lock(void)
{
    InitOnceExecuteOnce(&g_shared_once, shared_init, NULL, NULL);
    EnterCriticalSection(&g_shared);
}

void bw_shared_unlock(void)
{
    LeaveCriticalSection(&g_shared);
}

void bw_thread_join(BwThread *t)
{
    if (t != NULL) {
        WaitForSingleObject(t->h, INFINITE);
        CloseHandle(t->h);
        free(t);
    }
}

unsigned long long bw_thread_self_id(void)
{
    return (unsigned long long)GetCurrentThreadId() + 1ull;
}

void bw_beside_nap(unsigned ms)
{
    Sleep(ms);
}

unsigned bw_cpu_count(void)
{
    SYSTEM_INFO si;

    GetSystemInfo(&si);
    return si.dwNumberOfProcessors > 0 ? (unsigned)si.dwNumberOfProcessors : 1u;
}

unsigned long long bw_clock_ns(void)
{
    LARGE_INTEGER f, c;

    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (unsigned long long)(c.QuadPart / f.QuadPart) * 1000000000ull
           + (unsigned long long)(c.QuadPart % f.QuadPart) * 1000000000ull
                 / (unsigned long long)f.QuadPart;
}

#elif defined(__wasm__)

/*
 * The wasm32 build (sdk/wasm_host.h): threads are fibers of the host and
 * take turns.  A thread runs until it blocks (a lock held by another, a
 * wait, a join, a sleep), then the next one that can run runs.  The lock
 * and the condition need no atomics: nothing runs in between.  This is the
 * run token's own model (sdk/os_thread.c), so the game's threads behave as
 * they do on the native builds; the port's helper threads (the battle map,
 * the 2D workers) run when the others wait.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "wasm_host.h"

#define FIBERS_MAX    64
#define FIBER_STACK   (512u * 1024u)    /* the module stack of a thread */

enum { F_FREE, F_READY, F_BLOCKED, F_DONE };

struct BwMutex  { int locked; };
struct BwCond   { unsigned gen; };
struct BwThread { int id; void (*fn)(void *); void *arg; };   /* id < 0: the host's job thread runs it */

typedef struct Fiber {
    int state;
    const void *wait;               /* what a blocked fiber waits for       */
    unsigned gen;                   /* the condition's generation it saw    */
    unsigned long long until;       /* a sleeping fiber: when it wakes (ns) */
    void (*fn)(void *);
    void *arg;
    unsigned char *stack;
    int joined;                     /* the handle was joined: free it all   */
} Fiber;

static Fiber g_f[FIBERS_MAX];
static int g_cur;                   /* fiber 0 is the program's own thread  */
static int g_inited;

static void fibers_init(void)
{
    if (!g_inited) {
        g_inited = 1;
        g_f[0].state = F_READY;
    }
}

/* Whether fiber i can run now. */
static int fiber_ready(int i)
{
    const Fiber *f = &g_f[i];

    if (f->state == F_READY) {
        return 1;
    }
    if (f->state != F_BLOCKED) {
        return 0;
    }
    if (f->until != 0) {
        return bw_clock_ns() >= f->until;
    }
    return 0;
}

/* Wake every fiber blocked on `what`. */
static void fiber_wake(const void *what)
{
    int i;

    for (i = 0; i < FIBERS_MAX; i++) {
        if (g_f[i].state == F_BLOCKED && g_f[i].wait == what && g_f[i].until == 0) {
            g_f[i].state = F_READY;
            g_f[i].wait = NULL;
        }
    }
}

/* The current fiber has blocked (or yields): run the next one that can.
 * Returns when this fiber runs again. */
static void fiber_schedule(void)
{
    int k, me = g_cur;

    for (;;) {
        unsigned long long now = 0, soonest = 0;

        for (k = 1; k <= FIBERS_MAX; k++) {
            int i = (me + k) % FIBERS_MAX;

            if (fiber_ready(i)) {
                g_f[i].state = F_READY;
                g_f[i].until = 0;
                if (i == me) {
                    return;
                }
                g_cur = i;
                if (g_f[me].state == F_DONE) {
                    bw_host_fiber_exit(i);
                } else {
                    bw_host_fiber_switch(i);
                }
                return;
            }
        }
        /* nothing can run: sleep until the first sleeper wakes */
        for (k = 0; k < FIBERS_MAX; k++) {
            if (g_f[k].state == F_BLOCKED && g_f[k].until != 0 &&
                (soonest == 0 || g_f[k].until < soonest)) {
                soonest = g_f[k].until;
            }
        }
        if (soonest == 0) {
            bw_panic("bw_thread", 0, "every thread waits for another: deadlock");
        }
        now = bw_clock_ns();
        if (soonest > now) {
            bw_host_sleep_ns(soonest - now);
        }
    }
}

/* The module's entry for a new fiber (sdk/wasm_host.h). */
__attribute__((export_name("bw_fiber_main"))) void bw_fiber_main(int id);
void bw_fiber_main(int id)
{
    Fiber *f = &g_f[id];

    f->fn(f->arg);
    f->state = F_DONE;
    fiber_wake(f);
    fiber_schedule();               /* never returns */
}

BwMutex *bw_mutex_create(void)
{
    BwMutex *m = (BwMutex *)calloc(1, sizeof(*m));
    if (m == NULL) {
        bw_panic("bw_mutex_create", 0, "out of memory");
    }
    return m;
}

void bw_mutex_destroy(BwMutex *m)
{
    free(m);
}

void bw_mutex_lock(BwMutex *m)
{
    fibers_init();
    while (m->locked) {
        g_f[g_cur].state = F_BLOCKED;
        g_f[g_cur].wait = m;
        fiber_schedule();
    }
    m->locked = 1;
}

void bw_mutex_unlock(BwMutex *m)
{
    m->locked = 0;
    fiber_wake(m);
}

BwCond *bw_cond_create(void)
{
    BwCond *c = (BwCond *)calloc(1, sizeof(*c));
    if (c == NULL) {
        bw_panic("bw_cond_create", 0, "out of memory");
    }
    return c;
}

void bw_cond_destroy(BwCond *c)
{
    free(c);
}

void bw_cond_wait(BwCond *c, BwMutex *m)
{
    fibers_init();
    bw_mutex_unlock(m);
    g_f[g_cur].state = F_BLOCKED;
    g_f[g_cur].wait = c;
    fiber_schedule();
    bw_mutex_lock(m);
}

void bw_cond_broadcast(BwCond *c)
{
    c->gen++;
    fiber_wake(c);
}

BwThread *bw_thread_try(void (*fn)(void *arg), void *arg, int core, int prio)
{
    (void)fn;
    (void)arg;
    (void)core;
    (void)prio;
    return NULL;                /* (a fiber would run instead of the caller, not beside it) */
}

BwThread *bw_thread_start(void (*fn)(void *arg), void *arg)
{
    BwThread *t = (BwThread *)malloc(sizeof(*t));
    int i;

    fibers_init();
    for (i = 1; i < FIBERS_MAX && g_f[i].state != F_FREE; i++) {
    }
    if (t == NULL || i >= FIBERS_MAX) {
        bw_panic("bw_thread_start", 0, "no fiber left");
    }
    memset(&g_f[i], 0, sizeof(g_f[i]));
    g_f[i].stack = (unsigned char *)malloc(FIBER_STACK);
    if (g_f[i].stack == NULL) {
        bw_panic("bw_thread_start", 0, "out of memory");
    }
    g_f[i].fn = fn;
    g_f[i].arg = arg;
    g_f[i].state = F_READY;
    bw_host_fiber_create(i, (unsigned)(unsigned long)(g_f[i].stack + FIBER_STACK) & ~15u);
    t->id = i;
    return t;
}

/*
 * A thread beside the game.  The fibers take turns, so a fiber that builds
 * a battle's map stops the game for as long as it works.  The host has one
 * thread for such work (host/par.c, the job thread): it runs the module's
 * code on an instance of its own, as the compositors' workers do, while the
 * fibers go on.  What runs there must keep to what holds between real
 * threads: the heap (sdk/wasm_heap.c), the C library's file list and
 * formatted output (the same file), bw_shared_lock; never the fibers' own
 * mutexes and conditions.  One job at a time: with the thread busy, or
 * with none (EIDOS_NO_BESIDE=1, a host that could not start one), the work
 * runs on a fiber as before.
 */
static void beside_task(void *ctx, unsigned index)
{
    BwThread *t = (BwThread *)ctx;

    (void)index;
    t->fn(t->arg);
}

int bw_thread_beside(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_NO_BESIDE") == NULL && bw_host_job_ready() != 0;
    }
    return on;
}

BwThread *bw_thread_start_beside(void (*fn)(void *arg), void *arg)
{
    BwThread *t;

    if (!bw_thread_beside()) {
        return bw_thread_start(fn, arg);
    }
    t = (BwThread *)malloc(sizeof(*t));
    if (t == NULL) {
        bw_panic("bw_thread_start_beside", 0, "out of memory");
    }
    t->id = -1;
    t->fn = fn;
    t->arg = arg;
    if (!bw_host_job_start((unsigned)(uintptr_t)beside_task, t)) {
        /* (the callers run one job at a time, so this is not expected: said, because the game then stops for
         * as long as the job works) */
        fprintf(stderr, "eidos: the host's job thread is busy: the work runs on the game's own thread\n");
        free(t);
        return bw_thread_start(fn, arg);
    }
    return t;
}

void bw_shared_lock(void)
{
    bw_host_heap_lock();
}

void bw_shared_unlock(void)
{
    bw_host_heap_unlock();
}

void bw_thread_join(BwThread *t)
{
    Fiber *f;

    if (t == NULL) {
        return;
    }
    if (t->id < 0) {
        bw_host_job_join();             /* (the host thread waits: every fiber with it) */
        free(t);
        return;
    }
    f = &g_f[t->id];
    while (f->state != F_DONE) {
        g_f[g_cur].state = F_BLOCKED;
        g_f[g_cur].wait = f;
        fiber_schedule();
    }
    /* its host fiber was freed when it was left; the module stack now */
    free(f->stack);
    memset(f, 0, sizeof(*f));
    free(t);
}

unsigned long long bw_thread_self_id(void)
{
    fibers_init();
    return (unsigned long long)g_cur + 1ull;    /* the fiber */
}

void bw_thread_exit(void)
{
    fibers_init();
    g_f[g_cur].state = F_DONE;
    fiber_wake(&g_f[g_cur]);
    fiber_schedule();
    __builtin_unreachable();
}

/* Sleep this thread: the others run meanwhile (sdk/plat_thread.h). */
void bw_thread_sleep_ns(unsigned long long ns)
{
    fibers_init();
    g_f[g_cur].state = F_BLOCKED;
    g_f[g_cur].wait = NULL;
    g_f[g_cur].until = bw_clock_ns() + (ns > 0 ? ns : 1);
    fiber_schedule();
}

void bw_beside_nap(unsigned ms)
{
    bw_host_sleep_ns((unsigned long long)ms * 1000000ull);      /* (the job thread's own: not a fiber's wait) */
}

unsigned bw_cpu_count(void)
{
    return 1u;                      /* the fibers take turns on one thread */
}

unsigned long long bw_clock_ns(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000000ull
           + (unsigned long long)ts.tv_nsec;
}

#else /* POSIX */

#include <pthread.h>
#include <unistd.h>
#include <time.h>

#if defined(__vita__)
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
/* The Vita's own mutex and condition, not the C library's pthread ones.  VitaSDK's pthread waits by polling (a
 * semaphore wait with a 500 us time-out, again and again, so that a wait can be cancelled): every waiting thread
 * wakes two thousand times a second, and in Vita3K a wake-up that came as a poll ended was lost (the game's
 * threads all waited for the token, the idle thread among them while it held it).  The system's condition waits
 * in the kernel.  It is bound to one mutex when it is made, so it is made at its first wait, with the mutex that
 * wait holds; every wait on it must hold that same mutex, as every use in the port does. */
struct BwMutex  { SceUID id; };
struct BwCond   { SceUID id; SceUID mutex; };
#else
struct BwMutex  { pthread_mutex_t mx; };
struct BwCond   { pthread_cond_t cv; };
#endif
struct BwThread { pthread_t th; void (*fn)(void *); void *arg; int core, prio; };   /* (core: the Vita's, below) */

/* every started thread's stack (bw_thread_start) */
#define BW_THREAD_STACK (1024u * 1024u)

#if defined(__vita__)

BwMutex *bw_mutex_create(void)
{
    BwMutex *m = (BwMutex *)malloc(sizeof(*m));

    if (m == NULL || (m->id = sceKernelCreateMutex("eidos", 0, 0, NULL)) < 0) {
        bw_panic("bw_mutex_create", 0, "sceKernelCreateMutex failed");
    }
    return m;
}

void bw_mutex_destroy(BwMutex *m)
{
    if (m != NULL) {
        (void)sceKernelDeleteMutex(m->id);
        free(m);
    }
}

void bw_mutex_lock(BwMutex *m)   { (void)sceKernelLockMutex(m->id, 1, NULL); }
void bw_mutex_unlock(BwMutex *m) { (void)sceKernelUnlockMutex(m->id, 1); }

BwCond *bw_cond_create(void)
{
    BwCond *c = (BwCond *)malloc(sizeof(*c));

    if (c == NULL) {
        bw_panic("bw_cond_create", 0, "out of memory");
    }
    c->id = -1;                 /* made at the first wait, with that wait's mutex */
    c->mutex = -1;
    return c;
}

void bw_cond_destroy(BwCond *c)
{
    if (c != NULL) {
        if (c->id >= 0) {
            (void)sceKernelDeleteCond(c->id);
        }
        free(c);
    }
}

void bw_cond_wait(BwCond *c, BwMutex *m)
{
    if (c->id < 0) {
        /* (the caller holds m, so two first waits cannot meet here) */
        c->id = sceKernelCreateCond("eidos", 0, m->id, NULL);
        c->mutex = m->id;
        if (c->id < 0) {
            bw_panic("bw_cond_wait", 0, "sceKernelCreateCond failed");
        }
    }
    if (c->mutex != m->id) {
        bw_panic("bw_cond_wait", 0, "a condition waited on with two mutexes");
    }
    {
        /* EIDOS_VITA_COND_POLL=<microseconds> (a test's): the wait also ends after that long, so its caller
         * looks at what it waits for again without a wake-up (every caller waits in a loop).  It tells a lost
         * wake-up from a wait for something that never comes. */
        static int poll = -1;

        if (poll < 0) {
            const char *v = getenv("EIDOS_VITA_COND_POLL");

            poll = v != NULL ? atoi(v) : 0;
        }
        if (poll > 0) {
            unsigned int us = (unsigned int)poll;

            (void)sceKernelWaitCond(c->id, &us);
        } else {
            (void)sceKernelWaitCond(c->id, NULL);
        }
    }
}

void bw_cond_broadcast(BwCond *c)
{
    if (c->id >= 0) {           /* (never waited on: nobody to wake) */
        (void)sceKernelSignalCondAll(c->id);
    }
}

#else

BwMutex *bw_mutex_create(void)
{
    BwMutex *m = (BwMutex *)malloc(sizeof(*m));
    if (m == NULL || pthread_mutex_init(&m->mx, NULL) != 0) {
        bw_panic("bw_mutex_create", 0, "pthread_mutex_init failed");
    }
    return m;
}

void bw_mutex_destroy(BwMutex *m)
{
    if (m != NULL) {
        pthread_mutex_destroy(&m->mx);
        free(m);
    }
}

void bw_mutex_lock(BwMutex *m)   { pthread_mutex_lock(&m->mx); }
void bw_mutex_unlock(BwMutex *m) { pthread_mutex_unlock(&m->mx); }

BwCond *bw_cond_create(void)
{
    BwCond *c = (BwCond *)malloc(sizeof(*c));
    if (c == NULL || pthread_cond_init(&c->cv, NULL) != 0) {
        bw_panic("bw_cond_create", 0, "pthread_cond_init failed");
    }
    return c;
}

void bw_cond_destroy(BwCond *c)
{
    if (c != NULL) {
        pthread_cond_destroy(&c->cv);
        free(c);
    }
}

void bw_cond_wait(BwCond *c, BwMutex *m)
{
    pthread_cond_wait(&c->cv, &m->mx);
}

void bw_cond_broadcast(BwCond *c)
{
    pthread_cond_broadcast(&c->cv);
}

#endif

#if defined(__vita__)
#include <stdio.h>
#include <string.h>
/* The Vita's three cores an application has (SCE_KERNEL_CPU_MASK_USER_0..2).
 * A thread is made with affinity 0 (any core), so the game's thread and the
 * compositor's workers could share one core while another idles: the thread
 * that starts the first worker (the game's) keeps core 0, the workers and
 * the battle map's builder take cores 1 and 2 in turn.  EIDOS_VITA_PIN=0 in
 * env.txt leaves every thread on any core, for a comparison on a console:
 * nobody has measured which is faster for this program. */
static int vita_pin_on(void)
{
    const char *v = getenv("EIDOS_VITA_PIN");

    return v == NULL || v[0] != '0';
}

/* the calling thread on core `core` (0 to 2) */
static void vita_pin(int core)
{
    static const int mask[3] = { 0x10000, 0x20000, 0x40000 };

    if (vita_pin_on()) {
        (void)sceKernelChangeThreadCpuAffinityMask(0, mask[core]);
    }
}
#endif

static void *bw_thread_entry(void *p)
{
    BwThread *t = (BwThread *)p;
#if defined(__vita__)
    vita_pin(t->core);
    if (t->prio != 0) {
        (void)sceKernelChangeThreadPriority(0, sceKernelGetThreadCurrentPriority() - t->prio);
    }
#endif
    t->fn(t->arg);
    return NULL;
}

/* (core and prio: the Vita's; a core below 0 is the next of cores 1 and 2) */
BwThread *bw_thread_try(void (*fn)(void *arg), void *arg, int core, int prio)
{
    BwThread *t = (BwThread *)malloc(sizeof(*t));
    if (t == NULL) {
        return NULL;
    }
    t->fn = fn;
    t->arg = arg;
    t->core = 0;
    t->prio = prio;
    (void)core;
#if defined(__vita__)
    {
        /* (threads are started by the game's thread and, for the battle map's builder, one at a time) */
        static unsigned started, turn;

        if (started == 0u) {
            vita_pin(0);
            /* (sysconf's count, which the compositor's workers came from before bw_cpu_count said 3) */
            fprintf(stderr, "eidos: vita threads: %s (sysconf counts %ld)\n",
                    vita_pin_on() ? "the starting thread on core 0, the others on cores 1 and 2" : "on any core",
                    sysconf(_SC_NPROCESSORS_ONLN));
        }
        t->core = core >= 0 ? core : 1 + (int)(turn++ % 2u);
        started = 1;
    }
#endif
    {
        /* A stack of its own size, the same on every system: the default is each system's own (1 MiB on
         * Windows, 8 MiB on Linux, 512 KiB on macOS, far less on the Vita), and what runs on these threads (the
         * battle map's builder) was written against Windows's. */
        pthread_attr_t attr;
        int made = pthread_attr_init(&attr) == 0;

        if (made) {
            (void)pthread_attr_setstacksize(&attr, BW_THREAD_STACK);
        }
        if (pthread_create(&t->th, made ? &attr : NULL, bw_thread_entry, t) != 0) {
            free(t);
            t = NULL;
        }
        if (made) {
            (void)pthread_attr_destroy(&attr);
        }
    }
    return t;
}

static BwThread *thread_start_on(void (*fn)(void *arg), void *arg, int core, int prio)
{
    BwThread *t = bw_thread_try(fn, arg, core, prio);

    if (t == NULL) {
        bw_panic("bw_thread_start", 0, "pthread_create failed");
    }
    return t;
}

BwThread *bw_thread_start(void (*fn)(void *arg), void *arg)
{
    return thread_start_on(fn, arg, -1, 0);
}

#if defined(__vita__)
BwThread *bw_vita_thread_start(void (*fn)(void *arg), void *arg, int core, int prio)
{
    return thread_start_on(fn, arg, core, prio);
}
#endif

BwThread *bw_thread_start_beside(void (*fn)(void *arg), void *arg)
{
#if defined(__vita__)
    return bw_vita_thread_start(fn, arg, 2, -20);       /* (what it makes is for later) */
#else
    return bw_thread_start(fn, arg);    /* (no priority of its own here) */
#endif
}

int bw_thread_beside(void)
{
    return 1;
}

static pthread_mutex_t g_shared;
static pthread_once_t g_shared_once = PTHREAD_ONCE_INIT;

static void shared_init(void)
{
    pthread_mutexattr_t at;

    pthread_mutexattr_init(&at);
    pthread_mutexattr_settype(&at, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_shared, &at);
    pthread_mutexattr_destroy(&at);
}

void bw_shared_lock(void)
{
    pthread_once(&g_shared_once, shared_init);
    pthread_mutex_lock(&g_shared);
}

void bw_shared_unlock(void)
{
    pthread_mutex_unlock(&g_shared);
}

void bw_thread_join(BwThread *t)
{
    if (t != NULL) {
        pthread_join(t->th, NULL);
        free(t);
    }
}

unsigned long long bw_thread_self_id(void)
{
    /* pthread_t is an integer or a pointer on every POSIX host built */
    return (unsigned long long)(uintptr_t)pthread_self() | 1ull << 63;
}

void bw_beside_nap(unsigned ms)
{
    struct timespec ts;

    ts.tv_sec = (time_t)(ms / 1000u);
    ts.tv_nsec = (long)(ms % 1000u) * 1000000l;
    nanosleep(&ts, NULL);
}

unsigned bw_cpu_count(void)
{
#if defined(__vita__)
    /* the three cores an application has (the fourth is the system's); EIDOS_VITA_CORES=1 or 2 in env.txt
     * counts fewer, for a comparison (1: the screens are drawn by the game's thread alone) */
    const char *v = getenv("EIDOS_VITA_CORES");

    return v != NULL && (v[0] == '1' || v[0] == '2') ? (unsigned)(v[0] - '0') : 3u;
#else
    long n = sysconf(_SC_NPROCESSORS_ONLN);

    return n > 0 ? (unsigned)n : 1u;
#endif
}

unsigned long long bw_clock_ns(void)
{
#if defined(__vita__)
    /* (the C library's clock divides and multiplies 64-bit numbers for each answer) */
    return (unsigned long long)sceKernelGetProcessTimeWide() * 1000ull;
#else
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000000ull
           + (unsigned long long)ts.tv_nsec;
#endif
}

#endif

/* ------------------------------------------------------------------ */
/* Local time, every platform                                          */
/* ------------------------------------------------------------------ */

#include <time.h>
#if defined(__wasm__)
#include "wasm_host.h"
#endif

int bw_localtime(long long t, struct tm *out)
{
    time_t tt;
    struct tm *r;

#if defined(__wasm__)
    tt = (time_t)(t + bw_host_tz_offset(t));
    r = gmtime(&tt);
#else
    tt = (time_t)t;
    r = localtime(&tt);
#endif
    if (r == NULL) {
        return -1;
    }
    *out = *r;
    return 0;
}
