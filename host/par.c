/*
 * host/par.c -- the compositors' worker threads for the wasm32 build
 * (sdk/wasm_host.h, par_workers and par_run; engine/g2d/par.c).
 *
 * The module's own threads are fibers of one host thread, so it cannot run
 * work in parallel by itself.  These threads can: each runs the module's
 * code on an instance of its own that shares the module's memory.  A
 * wasm2c instance is the memory, the function table and the one mutable
 * global, __stack_pointer.  A worker copies the instance, gives the copy a
 * stack of its own in module memory, and a copy of the table whose entries
 * name the copy (an indirect call passes the table entry's instance, so
 * the original table would send the callee back to the shared one).  The
 * memory never moves (guard pages, host/CMakeLists.txt), so the copy's
 * view of it stays right.  Only malloc grows it, under the heap's lock, and
 * the lock carries the size both ways (host/main.c, heap_lock): a copy
 * takes the shared size when it locks and hands a grown one back when it
 * unlocks.
 *
 * The queue is the native pool's (engine/g2d/par.c): par_run queues its
 * tasks, wakes the workers and runs tasks itself until its own are done.
 * A task may call par_run again (the screens' tasks split into bands), on
 * the module's thread or on a worker; the caller helps drain the queue
 * while it waits, so nothing deadlocks.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#if defined(_WIN32)
#include <windows.h>    /* (the read-ahead's background disk priority) */
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <pthread/qos.h>
#endif

#include "host.h"
#include "wasm-rt.h"

#define PAR_MAX_WORKERS 7
#define PAR_QUEUE      256u
#define PAR_STACK      (1u * 1024u * 1024u)        /* module stack per worker */
#define PAR_NATIVE     (16u * 1024u * 1024u)       /* native stack per worker */

typedef struct Worker {
    SDL_Thread *thread;
    HostInst inst;                  /* the copy this worker runs on        */
    wasm_rt_funcref_t *table;       /* its table, naming `inst`            */
} Worker;

typedef struct Task {
    u32 fn, ctx, index;
    u32 *pending;                   /* the caller's count of open tasks    */
} Task;

static Worker g_w[PAR_MAX_WORKERS];
static int g_nw = -1;               /* -1: not started                     */
static SDL_Mutex *g_m;
static SDL_Condition *g_work;       /* a task was queued                   */
static SDL_Condition *g_done;       /* a task finished                     */
static Task g_q[PAR_QUEUE];
static u32 g_head, g_count;
static SDL_TLSID g_self;            /* the worker a thread is, if any      */
static SDL_AtomicInt g_par_end;     /* host_par_leave: every thread returns */

static int pop(Task *out)
{
    if (g_count == 0) {
        return 0;
    }
    *out = g_q[g_head];
    g_head = (g_head + 1u) % PAR_QUEUE;
    g_count--;
    return 1;
}

/* One task on `inst`; the mutex is not held. */
static void run_task(HostInst *inst, const Task *t)
{
    g_mod->par_task(inst, t->fn, t->ctx, t->index);
    SDL_LockMutex(g_m);
    (*t->pending)--;
    SDL_BroadcastCondition(g_done);
    SDL_UnlockMutex(g_m);
}

static int SDLCALL worker_main(void *arg)
{
    Worker *w = (Worker *)arg;

    SDL_SetTLS(&g_self, w, NULL);
    wasm_rt_init_thread();
#if defined(__APPLE__)
    /* The frame waits for every band a worker takes, so the workers run in
     * the main thread's class (user-interactive): Apple's scheduler then
     * prefers the performance cores for them, as for the main thread.  A
     * band's pixels do not depend on the core that draws them. */
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    for (;;) {
        Task t;

        SDL_LockMutex(g_m);
        while (!pop(&t)) {
            if (SDL_GetAtomicInt(&g_par_end)) {
                SDL_UnlockMutex(g_m);
                return 0;
            }
            SDL_WaitCondition(g_work, g_m);
        }
        SDL_UnlockMutex(g_m);
        run_task(&w->inst, &t);
    }
}

/* A thread that runs the module's code on an instance of its own (the comment at the top): the copy, its stack
 * in module memory, its table, the thread.  0 when it runs. */
static int worker_start(Worker *w, SDL_ThreadFunction fn, const char *name)
{
    u32 stack = host_malloc(PAR_STACK), k;
    SDL_PropertiesID props;

    if (stack == 0) {
        return -1;
    }
    w->inst = g_game;
    w->table = (wasm_rt_funcref_t *)malloc(sizeof(*w->table) * g_game.w2c_T0.size);
    if (w->table == NULL) {
        return -1;
    }
    for (k = 0; k < g_game.w2c_T0.size; k++) {
        w->table[k] = g_game.w2c_T0.data[k];
        if (w->table[k].module_instance == (void *)&g_game) {
            w->table[k].module_instance = &w->inst;
        }
    }
    w->inst.w2c_T0.data = w->table;
    w->inst.w2c_0x5F_stack_pointer = (stack + PAR_STACK) & ~15u;
    props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)fn);
    SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, name);
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, w);
    SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, PAR_NATIVE);
    w->thread = SDL_CreateThreadWithProperties(props);
    SDL_DestroyProperties(props);
    return w->thread != NULL ? 0 : -1;
}

static void start(void)
{
    int cpus = SDL_GetNumLogicalCPUCores();
    int n = cpus > 1 ? cpus - 1 : 0, i;

    if (getenv("EIDOS_PAR_WORKERS") != NULL) {
        n = atoi(getenv("EIDOS_PAR_WORKERS"));
    }
    if (n > PAR_MAX_WORKERS) {
        n = PAR_MAX_WORKERS;
    }
    g_nw = 0;
    if (n <= 0) {
        return;
    }
    g_m = SDL_CreateMutex();
    g_work = SDL_CreateCondition();
    g_done = SDL_CreateCondition();
    for (i = 0; i < n; i++) {
        if (worker_start(&g_w[i], worker_main, "eidos-par") != 0) {
            break;
        }
        g_nw++;
    }
}

/*
 * The job thread (sdk/plat_thread.h, bw_thread_start_beside): one long task
 * at a time beside the game: the battle map's builder.  A thread of its
 * own, not one of the pool's, so the compositors keep every worker; and at
 * a low priority, so with few cores the frame's own work comes first.  It
 * runs the module's code as a pool worker does, on an instance of its own.
 */
static Worker g_jw;
static int g_job_on = -1;           /* -1: not tried yet; 1: the thread runs  */
static SDL_Mutex *g_jm;
static SDL_Condition *g_jc;
static u32 g_job_fn, g_job_ctx;
static int g_job_state;             /* 0 none, 1 given or running, 2 done     */
static int g_job_waited;            /* the game stands still until it is done, or somebody looks at what it makes */

/* The low priority is for beside the game.  Once the game waits for the job it goes to normal: on a busy PC a low thread
 * got no turn, and the battle stood still until the watchdog ended the program.  SDL sets only the priority of the thread
 * that asks, so the raise is for Windows, where the low one was seen to starve. */
static void thread_raise(SDL_Thread *t)
{
#if defined(_WIN32)
    HANDLE h = t != NULL ? OpenThread(THREAD_SET_INFORMATION, FALSE, (DWORD)SDL_GetThreadID(t)) : NULL;

    if (h != NULL) {
        SetThreadPriority(h, THREAD_PRIORITY_NORMAL);
        CloseHandle(h);
    }
#else
    (void)t;
#endif
}

static void job_raise(void)
{
    thread_raise(g_jw.thread);
}

static int SDLCALL job_main(void *arg)
{
    Worker *w = (Worker *)arg;

    SDL_SetTLS(&g_self, w, NULL);
    wasm_rt_init_thread();
    for (;;) {
        u32 fn, ctx;

        SDL_LockMutex(g_jm);
        while (g_job_state != 1) {
            if (SDL_GetAtomicInt(&g_par_end)) {
                SDL_UnlockMutex(g_jm);
                return 0;
            }
            SDL_WaitCondition(g_jc, g_jm);
        }
        fn = g_job_fn;
        ctx = g_job_ctx;
#if !defined(__SWITCH__)            /* (its SDL3-on-SDL2 layer has no such call: host/switch/sdl3_on_sdl2.c) */
        if (!g_job_waited) {
            SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
        }
#endif
        SDL_UnlockMutex(g_jm);
        g_mod->par_task(&w->inst, fn, ctx, 0);
        SDL_LockMutex(g_jm);
        g_job_state = 2;
        SDL_BroadcastCondition(g_jc);
        SDL_UnlockMutex(g_jm);
    }
}

u32 w2c_eidos_job_ready(struct w2c_eidos *e)
{
    (void)e;
    if (g_job_on < 0) {
        g_job_on = 0;
        g_jm = SDL_CreateMutex();
        g_jc = SDL_CreateCondition();
        if (g_jm != NULL && g_jc != NULL && worker_start(&g_jw, job_main, "eidos-job") == 0) {
            g_job_on = 1;
        }
    }
    return (u32)g_job_on;
}

u32 w2c_eidos_job_start(struct w2c_eidos *e, u32 fn, u32 ctx)
{
    u32 ok = 0;

    if (!w2c_eidos_job_ready(e)) {
        return 0;
    }
    SDL_LockMutex(g_jm);
    if (g_job_state == 0) {
        g_job_fn = fn;
        g_job_ctx = ctx;
        g_job_state = 1;
        ok = 1;
        SDL_BroadcastCondition(g_jc);
    }
    SDL_UnlockMutex(g_jm);
    return ok;
}

void w2c_eidos_job_raise(struct w2c_eidos *e)
{
    (void)e;
    if (g_job_on != 1) {
        return;
    }
    SDL_LockMutex(g_jm);
    if (g_job_state == 1 && !g_job_waited) {
        g_job_waited = 1;
        job_raise();
    }
    SDL_UnlockMutex(g_jm);
}

void w2c_eidos_job_join(struct w2c_eidos *e)
{
    (void)e;
    if (g_job_on != 1) {
        return;
    }
    SDL_LockMutex(g_jm);
    if (g_job_state == 1) {
        g_job_waited = 1;
        job_raise();
    }
    while (g_job_state == 1) {
        SDL_WaitCondition(g_jc, g_jm);
    }
    g_job_waited = 0;
    g_job_state = 0;
    SDL_UnlockMutex(g_jm);
}

/*
 * The crew (sdk/plat_crew.h): small jobs beside the game (the shading of a
 * battle sprite, engine/world/shade).  Threads of their own: the job thread
 * is busy with the battle's map at the very moment the sprites are wanted,
 * and the compositors' workers are the frame's.  Each one starts with its
 * first job and sleeps between jobs.
 */
#define CREW_MAX 8
typedef struct Hand {
    Worker w;                       /* (first: g_self points at it)           */
    int on;                         /* 0 not tried yet, 1 it runs, -1 it could not start */
    int state;                      /* 0 idle, 1 given or running             */
    int soon;
    u32 fn, ctx;
} Hand;
static Hand g_hand[CREW_MAX];
static int g_crew_on;
static SDL_Mutex *g_cm;
static SDL_Condition *g_cc;

static int SDLCALL hand_main(void *arg)
{
    Hand *h = (Hand *)arg;
    int soon = -1;

    SDL_SetTLS(&g_self, &h->w, NULL);
    wasm_rt_init_thread();
    for (;;) {
        u32 fn, ctx;

        SDL_LockMutex(g_cm);
        while (h->state != 1) {
            if (SDL_GetAtomicInt(&g_par_end)) {
                SDL_UnlockMutex(g_cm);
                return 0;
            }
            SDL_WaitCondition(g_cc, g_cm);
        }
        fn = h->fn;
        ctx = h->ctx;
#if !defined(__SWITCH__)            /* (as job_main) */
        if (soon != h->soon) {
            soon = h->soon;
            SDL_SetCurrentThreadPriority(soon ? SDL_THREAD_PRIORITY_NORMAL : SDL_THREAD_PRIORITY_LOW);
        }
#endif
        SDL_UnlockMutex(g_cm);
        g_mod->par_task(&h->w.inst, fn, ctx, 0);
        SDL_LockMutex(g_cm);
        h->state = 0;
        SDL_UnlockMutex(g_cm);
    }
}

u32 w2c_eidos_crew_give(struct w2c_eidos *e, u32 i, u32 fn, u32 ctx, u32 soon)
{
    Hand *h;
    u32 ok = 0;

    (void)e;
    if (i >= CREW_MAX) {
        return 0;
    }
    if (!g_crew_on) {
        g_cm = SDL_CreateMutex();
        g_cc = SDL_CreateCondition();
        g_crew_on = g_cm != NULL && g_cc != NULL ? 1 : -1;
    }
    h = &g_hand[i];
    if (g_crew_on == 1 && h->on == 0) {
        h->on = worker_start(&h->w, hand_main, "eidos-crew") == 0 ? 1 : -1;
    }
    if (h->on != 1) {
        return 0;
    }
    SDL_LockMutex(g_cm);
    if (h->state == 0) {
        h->fn = fn;
        h->ctx = ctx;
        h->soon = soon != 0;
        h->state = 1;
        ok = 1;
        SDL_BroadcastCondition(g_cc);
    }
    SDL_UnlockMutex(g_cm);
    return ok;
}

u32 w2c_eidos_cores(struct w2c_eidos *e)
{
    int n = SDL_GetNumLogicalCPUCores();

    (void)e;
    return n > 0 ? (u32)n : 1u;
}

u32 w2c_eidos_carried(struct w2c_eidos *e)
{
    (void)e;
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE) || defined(__SWITCH__)
    return 1;
#else
    return 0;
#endif
}

HostInst *host_instance(void)
{
    Worker *self = g_nw > 0 || g_job_on == 1 || g_crew_on == 1 ? (Worker *)SDL_GetTLS(&g_self) : NULL;

    return self != NULL ? &self->inst : &g_game;
}

u32 w2c_eidos_par_workers(struct w2c_eidos *e)
{
    (void)e;
    if (g_nw < 0) {
        start();
    }
    return (u32)g_nw;
}

void w2c_eidos_par_run(struct w2c_eidos *e, u32 fn, u32 ctx, u32 n)
{
    Worker *self = (Worker *)SDL_GetTLS(&g_self);
    HostInst *inst = self != NULL ? &self->inst : &g_game;
    u32 pending = n, i, inline_from;

    (void)e;
    if (g_nw < 0) {
        start();
    }
    if (g_nw == 0 || n < 2) {
        for (i = 0; i < n; i++) {
            g_mod->par_task(inst, fn, ctx, i);
        }
        return;
    }
    SDL_LockMutex(g_m);
    for (i = 1; i < n && g_count < PAR_QUEUE; i++) {    /* task 0 stays here */
        Task *t = &g_q[(g_head + g_count) % PAR_QUEUE];

        t->fn = fn;
        t->ctx = ctx;
        t->index = i;
        t->pending = &pending;
        g_count++;
    }
    inline_from = i;
    SDL_BroadcastCondition(g_work);
    SDL_UnlockMutex(g_m);

    g_mod->par_task(inst, fn, ctx, 0);
    for (i = inline_from; i < n; i++) {
        g_mod->par_task(inst, fn, ctx, i);
    }
    SDL_LockMutex(g_m);
    pending -= 1u + (n - inline_from);
    for (;;) {
        Task t;

        if (pending == 0) {
            break;
        }
        if (pop(&t)) {
            SDL_UnlockMutex(g_m);
            run_task(inst, &t);
            SDL_LockMutex(g_m);
            continue;
        }
        SDL_WaitCondition(g_done, g_m);
    }
    SDL_UnlockMutex(g_m);
}

/*
 * The read-ahead (sdk/wasm_host.h, read_ahead): every file of the game's
 * data folder read once, on a thread of its own at a low priority, so the
 * system keeps them in memory.  The first time a screen opens, the game
 * reads its pictures and text from files; read from the disk that took up
 * to 40 ms (two dropped frames: field menu, Bag, Pokedex, trainer card),
 * read from memory under 10.  The thread runs no game code and holds one
 * file open at a time.  A new folder (the other game's, after VERSION)
 * stops the old walk first; NULL only stops it.  Nobody waits for the old
 * walk's thread: at its low priority it can be a second late, and a change of
 * the game stood still that long.  The Switch keeps no files
 * in memory for a program, so there the read would only cost card time.
 */
#if !defined(__SWITCH__)    /* (its SDL3-on-SDL2 layer has no folder walk: nothing to do there anyway) */
typedef struct Walk {
    SDL_AtomicInt stop;
    SDL_AtomicInt users;            /* its thread, and g_ra: the last one frees it */
    char *dir;
    char buf[256 * 1024];
} Walk;

static Walk *g_ra;

static void walk_leave(Walk *k)
{
    if (SDL_AddAtomicInt(&k->users, -1) == 1) {
        SDL_free(k->dir);
        SDL_free(k);
    }
}

static SDL_EnumerationResult SDLCALL ra_entry(void *ud, const char *dir, const char *name)
{
    Walk *k = (Walk *)ud;
    char path[4096];
    SDL_PathInfo info;

    if (SDL_GetAtomicInt(&k->stop)) {
        return SDL_ENUM_FAILURE;
    }
    if ((size_t)snprintf(path, sizeof path, "%s%s%s", dir,
                         dir[0] != '\0' && dir[strlen(dir) - 1] != '/' && dir[strlen(dir) - 1] != '\\' ? "/" : "",
                         name) >= sizeof path
        || !SDL_GetPathInfo(path, &info)) {
        return SDL_ENUM_CONTINUE;
    }
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        return SDL_EnumerateDirectory(path, ra_entry, k) || !SDL_GetAtomicInt(&k->stop)
                   ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
    }
    if (info.type == SDL_PATHTYPE_FILE) {
        SDL_IOStream *f = SDL_IOFromFile(path, "rb");

        if (f != NULL) {
            while (!SDL_GetAtomicInt(&k->stop) && SDL_ReadIO(f, k->buf, sizeof k->buf) == sizeof k->buf) {
            }
            SDL_CloseIO(f);
        }
    }
    return SDL_ENUM_CONTINUE;
}

static int SDLCALL ra_main(void *arg)
{
    Walk *k = (Walk *)arg;

    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
#if defined(_WIN32)
    /* (the disk's own queue too: the game's reads go first) */
    (void)SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
#endif
    (void)SDL_EnumerateDirectory(k->dir, ra_entry, k);
    walk_leave(k);
    return 0;
}

void w2c_eidos_read_ahead(struct w2c_eidos *e, u32 dir)
{
    const char *d = dir != 0 ? (const char *)host_ptr(dir, 1) : NULL;

    (void)e;
    if (g_ra != NULL) {
        SDL_SetAtomicInt(&g_ra->stop, 1);
        walk_leave(g_ra);
        g_ra = NULL;
    }
    if (d != NULL && d[0] != '\0') {
        Walk *k = (Walk *)SDL_calloc(1, sizeof *k);
        SDL_Thread *t = NULL;

        if (k == NULL) {
            return;
        }
        k->dir = SDL_strdup(d[0] == '/' && d[1] != '\0' && d[2] == ':' ? d + 1 : d);    /* ("/C:/...": a Windows path) */
        SDL_SetAtomicInt(&k->users, 2);
        if (k->dir != NULL) {
            t = SDL_CreateThread(ra_main, "eidos-read-ahead", k);
        }
        if (t != NULL) {
            SDL_DetachThread(t);
            g_ra = k;
        } else {
            walk_leave(k);
            walk_leave(k);
        }
    }
}
#else
void w2c_eidos_read_ahead(struct w2c_eidos *e, u32 dir)
{
    (void)e;
    (void)dir;
}
#endif

/*
 * The module ends and another one comes (host/main.c): each thread finishes
 * the task it is on, which still finds the module's memory, and returns; the
 * next module's first call starts them anew.
 */
static void end_thread(Worker *w, SDL_Mutex *m, SDL_Condition *c)
{
    if (w->thread != NULL) {
        thread_raise(w->thread);        /* (it may be on a task of the low priority: now it is waited for) */
        SDL_LockMutex(m);
        SDL_BroadcastCondition(c);
        SDL_UnlockMutex(m);
        SDL_WaitThread(w->thread, NULL);
    }
    free(w->table);
    memset(w, 0, sizeof *w);
}

void host_par_leave(void)
{
    int i;

    w2c_eidos_read_ahead(&g_eidos, 0);
    if (g_job_on == 1) {
        w2c_eidos_job_join(&g_eidos);
    }
    SDL_SetAtomicInt(&g_par_end, 1);
    for (i = 0; i < g_nw; i++) {
        end_thread(&g_w[i], g_m, g_work);
    }
    end_thread(&g_jw, g_jm, g_jc);
    for (i = 0; i < CREW_MAX; i++) {
        end_thread(&g_hand[i].w, g_cm, g_cc);
    }
    SDL_SetAtomicInt(&g_par_end, 0);
    memset(g_hand, 0, sizeof g_hand);
    SDL_DestroyCondition(g_work);
    SDL_DestroyCondition(g_done);
    SDL_DestroyMutex(g_m);
    g_work = g_done = NULL;
    g_m = NULL;
    g_nw = -1;
    g_head = g_count = 0;
    SDL_DestroyCondition(g_jc);
    SDL_DestroyMutex(g_jm);
    g_jc = NULL;
    g_jm = NULL;
    g_job_on = -1;
    g_job_state = g_job_waited = 0;
    SDL_DestroyCondition(g_cc);
    SDL_DestroyMutex(g_cm);
    g_cc = NULL;
    g_cm = NULL;
    g_crew_on = 0;
}
