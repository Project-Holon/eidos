/*
 * engine/boot/beside.c -- what the frame loop leaves to other cores: the
 * sound, and the drawing of a picture.
 *
 * Both are for a machine whose one core is not enough for the game's step,
 * its sound and its drawing in a sixtieth of a second: on for the Vita (three
 * cores, docs/consoles.md), off elsewhere.  EIDOS_SOUND_THREAD and
 * EIDOS_GL_THREAD, 1 or 0, turn either on or off in a native program; the
 * wasm32 build's threads take turns, so there neither is ever on.  Where the
 * system gives no thread the frame loop does the work, as with the switch off.
 *
 * EIDOS_BESIDE_TEST=none: no thread is given; =MS: each piece of work takes MS
 * milliseconds longer.
 */

#include "beside.h"
#include "plat_g3d.h"
#include "plat_gl.h"
#include "plat_thread.h"
#include "vita_step.h"

#if defined(__vita__)
#include <psp2/kernel/threadmgr.h>
#elif defined(_WIN32)
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#elif !defined(__wasm__)
#include <time.h>
#endif

static int beside_on(const char *name)
{
    const char *e = getenv(name);

    if (e != NULL && *e != '\0') {
        return e[0] != '0';
    }
#if defined(__vita__)
    return 1;
#else
    return 0;
#endif
}

static int g_slow_ms;

/* 1 when `fn` runs on a thread of its own; `what` for the Vita's log */
static int beside_start(const char *what, void (*fn)(void *arg), int core, int prio)
{
    const char *e = getenv("EIDOS_BESIDE_TEST");
    int ok;

    (void)what;
    VITA_STEP("game: %s, on its own thread", what);

    if (e != NULL) {
        g_slow_ms = atoi(e);
        if (strcmp(e, "none") == 0) {
            VITA_STEP("game: no thread for %s (EIDOS_BESIDE_TEST)", what);
            return 0;
        }
    }
    ok = bw_thread_try(fn, NULL, core, prio) != NULL;
    if (!ok) {
        VITA_STEP("game: no thread for %s, the frame loop does it", what);
    }
    return ok;
}

static void sleep_ms(int ms)
{
#if defined(__vita__)
    (void)sceKernelDelayThread((unsigned)ms * 1000u);
#elif defined(_WIN32)
    Sleep((unsigned long)ms);
#elif defined(__wasm__)
    (void)ms;
#else
    struct timespec t;

    t.tv_sec = ms / 1000;
    t.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&t, NULL);
#endif
}

/* ------------------------------------------------------------------ */
/* The sound                                                           */
/* ------------------------------------------------------------------ */

/*
 * The driver stands for the DS's second processor, which ran beside the game:
 * bw_snd_render holds the driver's own lock, and what an alarm brings the game
 * waits for the game's thread (sdk/arm7/snd_driver.c).  So its clock may run on
 * another core, and the music plays on while a step takes long.
 */
static BwMutex *g_snd_mx;
static BootRun *g_snd_run;              /* under g_snd_mx; NULL: off */
static unsigned long g_snd_n;           /* the sound thread's turns */
static volatile int g_snd_over;         /* the program ends: 1 asked, 2 the thread has returned */

static void sound_main(void *arg)
{
    (void)arg;
    while (!g_snd_over) {
        bw_mutex_lock(g_snd_mx);
        if (g_snd_run != NULL) {
            boot_audio_push(g_snd_run);
            g_snd_n++;
        }
        bw_mutex_unlock(g_snd_mx);
        sleep_ms(5 + g_slow_ms);
    }
    g_snd_over = 2;
}

int boot_sound_beside(BootRun *run)
{
    static int on = -1;
    static BootRun *now;                /* the frame thread's own copy */

    if (on < 0) {
        if (run == NULL) {
            return 0;
        }
        on = beside_on("EIDOS_SOUND_THREAD");
        if (on) {
            g_snd_mx = bw_mutex_create();
            on = beside_start("sound", sound_main, 2, 10);
        }
    }
    if (on && now != run) {
        bw_mutex_lock(g_snd_mx);
        g_snd_run = run;
        bw_mutex_unlock(g_snd_mx);
        now = run;
    }
    return on;
}

/* ------------------------------------------------------------------ */
/* The drawing                                                         */
/* ------------------------------------------------------------------ */

/*
 * A picture's 3D and its presenting are OpenGL calls and waits for the GPU.
 * In a frame that is behind time they are left to the drawing thread, which
 * starts at the frame function's end; the game's next step runs beside it, and
 * the next frame function waits for it before anything else.  So one thread at
 * a time calls the platform layer and the interface, and the picture shown is
 * the one that would have been, no later.
 *
 * What the game's step can touch of what is drawn is the 3D snapshot alone (its
 * own copies of the vertices and the textures, engine/g3d/hw3d.h): the hook
 * below holds the next one until the 3D is drawn, and the freeing of a map a
 * snapshot names.
 *
 * A frame that keeps time is drawn by the frame loop: started after the wait
 * for the next frame, its picture would be late.
 */
enum { DRAW_IDLE, DRAW_SHOWS, DRAW_3D };

static BwMutex *g_draw_mx;
static BwCond *g_draw_cv;
static volatile int g_draw_state;
static BootRun *g_draw_run;
static BootDraw3d g_draw;
static int g_draw_kept, g_draw_show, g_draw_bad;
static unsigned long long g_draw_id;    /* the drawing thread */
static unsigned long g_draw_n;          /* pictures it drew */

static int draw_now(BootRun *run, const BootDraw3d *d)
{
    return d->behind != NULL
        ? eidos_platform_set_3d(run->plat, d->screen, d->behind, d->snap, d->scale, d->bmode, d->bfac, d->dilate)
        : eidos_platform_set_3d_from2d(run->plat, d->screen, d->snap, d->scale, d->bmode, d->bfac, d->only);
}

static void draw_state(int state)
{
    bw_mutex_lock(g_draw_mx);
    g_draw_state = state;
    bw_cond_broadcast(g_draw_cv);
    bw_mutex_unlock(g_draw_mx);
}

static void draw_main(void *arg)
{
    (void)arg;
    g_draw_id = bw_thread_self_id();
    for (;;) {
        bw_mutex_lock(g_draw_mx);
        while (g_draw_state != DRAW_3D) {
            bw_cond_wait(g_draw_cv, g_draw_mx);
        }
        bw_mutex_unlock(g_draw_mx);
        eidos_gl_thread(1);
        if (g_slow_ms > 0) {
            sleep_ms(g_slow_ms);
        }
        g_draw_bad = draw_now(g_draw_run, &g_draw) != 0;
        draw_state(DRAW_SHOWS);
        boot_present(g_draw_run);
        g_draw_n++;
        eidos_gl_thread(0);
        draw_state(DRAW_IDLE);
    }
}

/* Until the drawing thread is at `state` or past it. */
static void draw_wait(int state)
{
    if (g_draw_mx == NULL || g_draw_id == bw_thread_self_id()) {
        return;
    }
    bw_mutex_lock(g_draw_mx);
    while (g_draw_state > state) {
        bw_cond_wait(g_draw_cv, g_draw_mx);
    }
    bw_mutex_unlock(g_draw_mx);
}

static void draw_wait_3d(void)
{
    draw_wait(DRAW_SHOWS);
}

static int draw_on(void)
{
    static int on = -1;

    if (on < 0) {
        on = beside_on("EIDOS_GL_THREAD") && eidos_gl_thread(-1);
        if (on) {
            g_draw_mx = bw_mutex_create();
            g_draw_cv = bw_cond_create();
            on = beside_start("drawing", draw_main, 1, 5);
        }
        if (on) {
            g3d_hw_set_snapshot_wait(draw_wait_3d);
        }
    }
    return on;
}

int boot_draw_3d(BootRun *run, const BootDraw3d *d)
{
    static int always = -1;             /* EIDOS_GL_THREAD=2 (tests): every picture that can be */

    if (always < 0) {
        const char *e = getenv("EIDOS_GL_THREAD");

        always = e != NULL && e[0] == '2';
    }
    g_draw_kept = g_draw_show = 0;
    if ((!always && eidos_platform_lag_frames(run->plat) == 0u) || !d->was_ok || run->must_show || run->refresh
        || run->gpu2d || run->gpu_real || run->nocap || eidos_ui_quiet() || eidos_ui_script_frozen()
        || eidos_platform_fast_forward(run->plat) > 1
        || (bw_io_read32(0x04000064u) & 0x80000000u) != 0u || !draw_on()) {
        return draw_now(run, d);
    }
    g_draw = *d;
    g_draw_kept = 1;
    return 0;
}

int boot_draw_kept(void)
{
    return g_draw_kept;
}

void boot_draw_drop(void)
{
    g_draw_kept = g_draw_show = 0;
}

void boot_draw_show(void)
{
    g_draw_show = 1;
}

void boot_draw_go(BootRun *run)
{
    if (g_draw_kept && g_draw_show) {
        g_draw_run = run;
        eidos_gl_thread(0);
        draw_state(DRAW_3D);
    }
    g_draw_kept = g_draw_show = 0;
}

void boot_draw_wait(void)
{
    if (g_draw_run == NULL || g_draw_id == bw_thread_self_id()) {
        return;
    }
    draw_wait(DRAW_IDLE);
    eidos_gl_thread(1);
    if (g_draw_bad) {
        g_draw_run->gpu3d_ok = 0;       /* (the next frame has the software rasteriser's, as ever) */
    }
    g_draw_run = NULL;
    g_draw_bad = 0;
}

/* After both are off (boot_finish). */
void boot_beside_report(void)
{
    int i;

    /* the sound's thread returns before the program does: Vita3K took its
     * memory away while it still slept between two turns */
    if (g_snd_mx != NULL && g_snd_over == 0) {
        g_snd_over = 1;
        for (i = 0; i < 100 && g_snd_over != 2; i++) {
            sleep_ms(2);
        }
    }
    if (getenv("EIDOS_RENDERER_REPORT") != NULL && (g_draw_n != 0u || g_snd_n != 0u)) {
        fprintf(stderr, "eidos: beside the game: %lu pictures drawn, %lu turns of the sound\n", g_draw_n, g_snd_n);
    }
}
