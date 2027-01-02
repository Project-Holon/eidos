/*
 * host/switch/sdl2_side.c -- the SDL2 half of the Switch build's SDL
 * (host/switch/sw2.h says why there are two).  This file alone sees SDL2's
 * headers; host/switch/build.sh compiles it with SDL2's names renamed to
 * S2_SDL_*, as its library is.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>
#include <switch.h>

#include "nx_audio.h"
#include "sw2.h"

#ifndef __SWITCH2__
/* Optional SaltyNX FPS telemetry, independent of the game and of its layout.
 * Protocol reference: masagrator/SaltyNX and Status-Monitor-Overlay;
 * homebrew integration notes: StevensND/nfsmw-nx/docs/console-overlays.md.
 * Only FPS reporting is implemented; no FPS locks, clock or ReverseNX changes.
 */
typedef struct __attribute__((packed)) {
    uint16_t width, height, calls;
} NxResolution;
typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t fps;
    float average;
    uint8_t active, locked, mode, zero_sync, patch, api;
    uint32_t ticks[10];
    uint8_t buffers, set_buffers, active_buffers, set_active_buffers, display_sync;
    NxResolution render[8], viewport[8];
    uint8_t original_refresh, no_force60, force_suspend, refresh;
    float read_speed;
    uint8_t locked_docked;
    uint64_t frame_number;
    int8_t expected_buffers;
} NxFpsBlock;
_Static_assert(sizeof(NxFpsBlock) == 174, "NX-FPS shared block ABI");

static SharedMemory perf_mem;
static unsigned char *perf_page;
static volatile NxFpsBlock *perf_block;
static SDL_Thread *perf_thread;
static int perf_stop, perf_attempted;
static uint64_t perf_frames, perf_last, perf_swap_sum;
static uint32_t perf_ticks[10], perf_size;
static Result perf_error, perf_sm_restore, perf_limit_error;
static const char *perf_stage = "not-started";
static int64_t perf_sessions_used = -1, perf_sessions_limit = -1;

/* Query only this process resources; never change clocks or system settings. */
static Handle perf_session_info(void)
{
    uint64_t raw = 0;
    perf_sessions_used = perf_sessions_limit = -1;
    Result rc = svcGetInfo(&raw, InfoType_ResourceLimit, INVALID_HANDLE, 0);
    if (R_FAILED(rc)) rc = svcGetInfo(&raw, InfoType_ResourceLimit, CUR_PROCESS_HANDLE, 0);
    if (R_FAILED(rc)) return INVALID_HANDLE;
    Handle limit = (Handle)raw;
    (void)svcGetResourceLimitCurrentValue(&perf_sessions_used, limit, LimitableResource_Sessions);
    (void)svcGetResourceLimitLimitValue(&perf_sessions_limit, limit, LimitableResource_Sessions);
    return limit;
}

static volatile NxFpsBlock *perf_find(void)
{
    if (!perf_page) return NULL;
    for (size_t i = 0; i + sizeof(NxFpsBlock) <= 0x1000; i += 4) {
        uint32_t magic;
        memcpy(&magic, perf_page + i, sizeof magic);
        if (magic == 0x465053) return (volatile NxFpsBlock *)(perf_page + i);
    }
    return NULL;
}

static Result perf_connect(int early)
{
    Handle port = INVALID_HANDLE, memory = INVALID_HANDLE;
    int released_sm = 0;
    perf_stage = "port";
    Result rc = svcConnectToNamedPort(&port, "SaltySD");
    if (R_FAILED(rc)) {
        Handle limit = perf_session_info();
        if (rc == 0x10801 && limit != INVALID_HANDLE &&
            perf_sessions_limit > 0 && perf_sessions_used >= perf_sessions_limit) {
            /* An installed title is told every call is there, and one its NPDM
             * does not list stops the program: only a .nro may ask. */
            if (!envIsNso() && envIsSyscallHinted(0x7E)) {
                perf_limit_error = svcSetResourceLimitLimitValue(limit, LimitableResource_Sessions,
                                                                 perf_sessions_limit + 1);
                if (R_SUCCEEDED(perf_limit_error)) rc = svcConnectToNamedPort(&port, "SaltySD");
            }
            /* Release the SM session only during initial startup, before SDL and
             * networking threads exist, then restore it on every exit path. */
            if (R_FAILED(rc) && early && perf_sessions_limit == 1) {
                smExit();
                released_sm = 1;
                rc = svcConnectToNamedPort(&port, "SaltySD");
            }
        }
        if (limit != INVALID_HANDLE) svcCloseHandle(limit);
    }
    if (R_FAILED(rc)) goto done;
    Service s = {0};
    s.session = port;
    if (!perf_page) {
        perf_stage = "get-shared-handle";
        rc = serviceDispatch(&s, 7, .in_send_pid = true,
                             .out_handle_attrs = {SfOutHandleAttr_HipcCopy}, .out_handles = &memory);
        if (R_SUCCEEDED(rc)) {
            perf_stage = "map-shared-page";
            shmemLoadRemote(&perf_mem, memory, 0x1000, Perm_Rw);
            rc = shmemMap(&perf_mem);
            if (R_SUCCEEDED(rc)) perf_page = shmemGetAddr(&perf_mem);
            else shmemClose(&perf_mem);
        }
    }
    if (perf_page) {
        perf_block = perf_find();
        if (!perf_block) {
            perf_stage = "allocate-fps-block";
            uint64_t bytes = (sizeof(NxFpsBlock) + 6u) & ~3u, offset = 0;
            rc = serviceDispatchInOut(&s, 6, bytes, offset, .in_send_pid = true);
            if (offset <= 0x1000) offset = (offset + 3u) & ~3u;
            if (R_SUCCEEDED(rc) && offset <= 0x1000 - sizeof(NxFpsBlock)) {
                NxFpsBlock *b = (NxFpsBlock *)(perf_page + offset);
                memset(b, 0, sizeof *b);
                b->api = 2;
                b->magic = 0x465053;
                perf_block = b;
            }
        }
    }
    uint64_t zero = 0;
    (void)serviceDispatchIn(&s, 0, zero, .in_send_pid = true);
    svcCloseHandle(port);
    if (perf_block) { perf_stage = "connected"; rc = 0; }
    else if (R_SUCCEEDED(rc)) perf_stage = "missing-fps-block";
done:
    if (released_sm) perf_sm_restore = smInitialize();
    perf_error = rc;
    return rc;
}

/* A low-frequency worker keeps the overlay alive even below 10 FPS. The
 * numbers come exclusively from successful presentation calls, not the worker.
 * Periodic CSV lines expose present rate and time spent in swap/present. */
static int perf_worker(void *unused)
{
    (void)unused;
    const uint64_t freq = armGetSystemTickFreq();
    uint64_t sample = armGetSystemTick(), retry = 0, old_frames = 0, old_swap = 0;
    unsigned log_count = 0;
    uint8_t fps = 0;
    FILE *log = fopen("sdmc:/switch/eidos/eidos_perf.csv", "w");
    if (log) fputs("seconds,present_fps,recent_frame_ms,swap_ms,saltynx_connected,width,height,saltynx_stage,saltynx_result,sessions_used,sessions_limit,limit_result,sm_restore_result\n", log);
    const uint64_t start = sample;
    while (!__atomic_load_n(&perf_stop, __ATOMIC_ACQUIRE)) {
        uint64_t now = armGetSystemTick();
        if ((!perf_block || perf_block->magic != 0x465053) && now >= retry) {
            perf_block = perf_find();
            if (!perf_block) (void)perf_connect(0);
            retry = now + freq;
        }
        uint64_t frames = __atomic_load_n(&perf_frames, __ATOMIC_ACQUIRE);
        uint64_t last = __atomic_load_n(&perf_last, __ATOMIC_RELAXED);
        uint32_t size = __atomic_load_n(&perf_size, __ATOMIC_RELAXED);
        uint32_t ticks[10], count = 0;
        uint64_t total = 0;
        for (unsigned i = 0; i < 10; ++i) {
            ticks[i] = __atomic_load_n(&perf_ticks[i], __ATOMIC_RELAXED);
            if (ticks[i]) { total += ticks[i]; ++count; }
        }
        float average = total ? (float)((double)freq * count / total) : 0.0f;
        if (now - sample >= freq) {
            uint64_t swap = __atomic_load_n(&perf_swap_sum, __ATOMIC_RELAXED);
            uint64_t n = frames - old_frames;
            double rate = (double)n * freq / (now - sample);
            fps = (uint8_t)(rate > 255 ? 255 : rate + 0.5);
            if (log && (++log_count % 5 == 0)) {
                fprintf(log, "%.2f,%.2f,%.3f,%.3f,%d,%u,%u,%s,0x%08x,%lld,%lld,0x%08x,0x%08x\n",
                        (double)(now-start)/freq, rate,
                        count ? (double)total*1000.0/(freq*(double)count) : 0.0,
                        n ? (double)(swap-old_swap)*1000.0/(freq*(double)n) : 0.0,
                        perf_block && perf_block->magic == 0x465053,
                        size >> 16, size & 0xffffu, perf_stage, (unsigned)perf_error,
                        (long long)perf_sessions_used, (long long)perf_sessions_limit,
                        (unsigned)perf_limit_error, (unsigned)perf_sm_restore);
                fflush(log);
            }
            old_frames = frames; old_swap = swap; sample = now;
        }
        if (perf_block && perf_block->magic == 0x465053) {
            perf_block->active = last && now >= last && now - last < 2 * freq;
            perf_block->api = 2; /* EGL/OpenGL */
            perf_block->fps = fps;
            perf_block->average = average;
            perf_block->frame_number = frames;
            if (count) {
                uint32_t fill = (uint32_t)(total / count);
                for (unsigned i = 0; i < 10; ++i) perf_block->ticks[i] = ticks[i] ? ticks[i] : fill;
            }
            NxResolution r = {(uint16_t)(size >> 16), (uint16_t)size, fps ? fps : 1};
            if (r.width && r.height) {
                perf_block->render[0] = r;
                perf_block->viewport[0] = r;
            }
        }
        svcSleepThread(25 * 1000 * 1000LL);
    }
    if (perf_block && perf_block->magic == 0x465053) perf_block->active = 0;
    if (perf_page) shmemClose(&perf_mem);
    perf_page = NULL; perf_block = NULL;
    if (log) fclose(log);
    return 0;
}

static void perf_present(uint64_t before, int w, int h)
{
    uint64_t now = armGetSystemTick();
    uint64_t frame = __atomic_load_n(&perf_frames, __ATOMIC_RELAXED);
    uint64_t last = __atomic_load_n(&perf_last, __ATOMIC_RELAXED);
    if (last && now > last) {
        uint64_t delta = now - last;
        __atomic_store_n(&perf_ticks[frame % 10], delta > UINT32_MAX ? UINT32_MAX : (uint32_t)delta, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&perf_last, now, __ATOMIC_RELAXED);
    __atomic_fetch_add(&perf_swap_sum, now - before, __ATOMIC_RELAXED);
    __atomic_store_n(&perf_size, ((uint32_t)w << 16) | (uint16_t)h, __ATOMIC_RELAXED);
    __atomic_store_n(&perf_frames, frame + 1, __ATOMIC_RELEASE);
    if (!perf_attempted) {
        perf_attempted = 1;
        __atomic_store_n(&perf_stop, 0, __ATOMIC_RELEASE);
        perf_thread = SDL_CreateThreadWithStackSize(perf_worker, "eidos-perf", 64*1024, NULL);
    }
}

static void perf_shutdown(void)
{
    if (perf_thread) {
        __atomic_store_n(&perf_stop, 1, __ATOMIC_RELEASE);
        SDL_WaitThread(perf_thread, NULL);
        perf_thread = NULL;
    } else if (perf_page) {
        if (perf_block) perf_block->active = 0;
        shmemClose(&perf_mem);
        perf_page = NULL; perf_block = NULL;
    }
    perf_attempted = 0;
}
#else
/* SaltyNX is a Switch 1 tool: nothing of it runs on Switch 2 */
static int perf_connect(int early) { (void)early; return 0; }
static void perf_present(uint64_t before, int w, int h) { (void)before; (void)w; (void)h; }
static void perf_shutdown(void) {}
#endif

/* ------------------------------------------------------------------ */
/* The touch screen                                                    */
/* ------------------------------------------------------------------ */

/* SDL2's Switch driver looks at the newest sample once a frame: a short tap is
 * lost, a second tap between two looks is not reported, and a moving finger
 * gets another number. So the screen is read here, on a thread of its own, and
 * SDL2's finger events are not used.  EIDOS_TOUCH_LOG=1: presses in the log. */
#define TOUCH_QUEUE 64
#define TOUCH_HELD_MS 50u       /* a press lasts this long at least, for the menus to see it */

static Sw2Event touch_queue[TOUCH_QUEUE];
static unsigned touch_head, touch_count;
static SDL_mutex *touch_lock;
static SDL_Thread *touch_thread;
static SDL_atomic_t touch_stop;

static void touch_put(int type, uint32_t finger, float x, float y, float dx, float dy)
{
    SDL_LockMutex(touch_lock);
    /* (room is kept for presses and releases when the finger's moves pile up) */
    if (touch_count < (type == SW2_EV_FINGER_MOTION ? TOUCH_QUEUE - 32u : TOUCH_QUEUE)) {
        Sw2Event *ev = &touch_queue[(touch_head + touch_count) % TOUCH_QUEUE];

        memset(ev, 0, sizeof *ev);
        ev->type = type;
        ev->a = 1;
        ev->b = finger + 1u;    /* (0 is no finger to SDL3) */
        ev->x = x;
        ev->y = y;
        ev->dx = dx;
        ev->dy = dy;
        ev->pressure = 1.0f;
        touch_count++;
    }
    SDL_UnlockMutex(touch_lock);
}

static const HidTouchState *touch_find(const HidTouchScreenState *s, uint32_t finger)
{
    int i;

    for (i = 0; i < s->count; i++) {
        if (s->touches[i].finger_id == finger) {
            return &s->touches[i];
        }
    }
    return NULL;
}

/* What changed from one sample to the next, finger by finger. */
static void touch_compare(const HidTouchScreenState *was, const HidTouchScreenState *now)
{
    const float w = 1280.0f, h = 720.0f;     /* the screen's samples, as SDL2 takes them */
    int i;

    for (i = 0; i < was->count; i++) {
        const HidTouchState *t = &was->touches[i];

        if (touch_find(now, t->finger_id) == NULL) {
            touch_put(SW2_EV_FINGER_UP, t->finger_id, t->x / w, t->y / h, 0.0f, 0.0f);
        }
    }
    for (i = 0; i < now->count; i++) {
        const HidTouchState *t = &now->touches[i];
        const HidTouchState *o = touch_find(was, t->finger_id);

        if (o == NULL) {
            touch_put(SW2_EV_FINGER_DOWN, t->finger_id, t->x / w, t->y / h, 0.0f, 0.0f);
        } else if (o->x != t->x || o->y != t->y) {
            touch_put(SW2_EV_FINGER_MOTION, t->finger_id, t->x / w, t->y / h,
                      ((float)t->x - (float)o->x) / w, ((float)t->y - (float)o->y) / h);
        }
    }
}

static int touch_worker(void *unused)
{
    static HidTouchScreenState seen[16], was;
    uint64_t last = 0;
    int first = 1;

    (void)unused;
    while (!SDL_AtomicGet(&touch_stop)) {
        /* the samples since the last look, the newest first */
        size_t n = hidGetTouchScreenStates(seen, 16);

        if (n > 0 && (first || seen[0].sampling_number < last)) {
            was = seen[0];
            last = was.sampling_number;
            first = 0;
        }
        while (n-- > 0) {
            if (seen[n].sampling_number > last) {
                touch_compare(&was, &seen[n]);
                was = seen[n];
                last = was.sampling_number;
            }
        }
        SDL_Delay(4);
    }
    return 0;
}

/* The next finger event that is due.  0: none. */
static int touch_next(Sw2Event *out)
{
    static uint32_t pressed_at;
    static int log_on = -1;
    int got = 0;

    if (touch_thread == NULL) {
        if (touch_lock == NULL) {
            hidInitializeTouchScreen();
            touch_lock = SDL_CreateMutex();
        }
        if (touch_lock == NULL) {
            return 0;
        }
        SDL_AtomicSet(&touch_stop, 0);
        touch_thread = SDL_CreateThread(touch_worker, "eidos-touch", NULL);
        if (touch_thread == NULL) {
            return 0;
        }
    }
    SDL_LockMutex(touch_lock);
    if (touch_count > 0 && (touch_queue[touch_head].type != SW2_EV_FINGER_UP
                            || SDL_GetTicks() - pressed_at >= TOUCH_HELD_MS)) {
        *out = touch_queue[touch_head];
        touch_head = (touch_head + 1u) % TOUCH_QUEUE;
        touch_count--;
        got = 1;
    }
    SDL_UnlockMutex(touch_lock);
    if (got && out->type == SW2_EV_FINGER_DOWN) {
        pressed_at = SDL_GetTicks();
    }
    if (got && out->type != SW2_EV_FINGER_MOTION) {
        if (log_on < 0) {
            log_on = getenv("EIDOS_TOUCH_LOG") != NULL;
        }
        if (log_on) {
            fprintf(stderr, "touch: %s %u at %.3f %.3f, %u ms\n", out->type == SW2_EV_FINGER_DOWN ? "down" : "up",
                    (unsigned)out->b, out->x, out->y, (unsigned)SDL_GetTicks());
        }
    }
    return got;
}

static void touch_shutdown(void)
{
    if (touch_thread != NULL) {
        SDL_AtomicSet(&touch_stop, 1);
        SDL_WaitThread(touch_thread, NULL);
        touch_thread = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* Init, errors, time                                                  */
/* ------------------------------------------------------------------ */

static int pad_debug_on(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_PAD_DEBUG") != NULL;
    }
    return on;
}

static void pad_debug_log(const char *tag, SDL_JoystickID id, int btn, int down)
{
    SDL_GameController *gc = SDL_GameControllerFromInstanceID(id);
    SDL_Joystick *joy = gc != NULL ? SDL_GameControllerGetJoystick(gc) : SDL_JoystickFromInstanceID(id);
    uint32_t gc_mask = 0, joy_mask = 0;
    int i;

    if (gc != NULL) {
        for (i = 0; i < SDL_CONTROLLER_BUTTON_MAX && i < 32; i++) {
            if (SDL_GameControllerGetButton(gc, (SDL_GameControllerButton)i)) {
                gc_mask |= 1u << i;
            }
        }
    }
    if (joy != NULL) {
        for (i = 0; i < SDL_JoystickNumButtons(joy) && i < 32; i++) {
            if (SDL_JoystickGetButton(joy, i)) {
                joy_mask |= 1u << i;
            }
        }
    }
    fprintf(stderr, "pad_dbg %s id=%d btn=%d down=%d gc=[%x] joy=[%x]\n",
            tag, (int)id, btn, down, (unsigned)gc_mask, (unsigned)joy_mask);
}

int sw2_init(void)
{
    static int sockets;

    if (SDL_WasInit(SDL_INIT_VIDEO) != 0) {
        return 1;
    }
    if (!sockets) {
        /* Try once before SDL creates its worker threads. */
        (void)perf_connect(1);
        /* BSD sockets (host/net.c: multiplayer, Mystery Gift) need the
         * system's socket service started first */
        sockets = 1;
        socketInitializeDefault();
    }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");      /* (touch_mouse.c makes them) */
    {
        int ok = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER |
                          SDL_INIT_JOYSTICK | SDL_INIT_EVENTS | SDL_INIT_TIMER) == 0;

        if (pad_debug_on()) {
            int i, n = SDL_NumJoysticks();

            fprintf(stderr, "pad_dbg init ok=%d joysticks=%d\n", ok, n);
            for (i = 0; i < n; i++) {
                fprintf(stderr, "pad_dbg pad[%d] id=%d name='%s' is_gc=%d\n", i,
                        SDL_JoystickGetDeviceInstanceID(i),
                        SDL_JoystickNameForIndex(i) != NULL ? SDL_JoystickNameForIndex(i) : "?",
                        SDL_IsGameController(i));
            }
        }
        return ok;
    }
}

void sw2_quit(void) { touch_shutdown(); perf_shutdown(); SDL_Quit(); }
const char *sw2_error(void) { return SDL_GetError(); }
uint64_t sw2_counter(void) { return SDL_GetPerformanceCounter(); }
uint64_t sw2_frequency(void) { return SDL_GetPerformanceFrequency(); }
void sw2_delay(uint32_t ms) { SDL_Delay(ms); }

/* ------------------------------------------------------------------ */
/* The window and OpenGL (ES)                                          */
/* ------------------------------------------------------------------ */

int sw2_gl_attribute(int which, int value)
{
    static const SDL_GLattr k_attr[] = {
        SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_MAJOR_VERSION,
        SDL_GL_CONTEXT_MINOR_VERSION, SDL_GL_CONTEXT_FLAGS, SDL_GL_DEPTH_SIZE,
        SDL_GL_STENCIL_SIZE, SDL_GL_DOUBLEBUFFER,
    };

    if (which < 0 || which >= SW2_GL_OTHER) {
        return 1;                       /* not one the Switch needs */
    }
    return SDL_GL_SetAttribute(k_attr[which], value) == 0;
}

void sw2_display_size(int *w, int *h, int *refresh)
{
    SDL_DisplayMode m;

    if (SDL_GetDesktopDisplayMode(0, &m) != 0) {
        m.w = 1280;
        m.h = 720;
        m.refresh_rate = 60;
    }
#ifdef __SWITCH2__
    *w = m.w;
    *h = m.h;
#else
    /* Optional fixed 540p output. Remove the marker to restore 720p. */
    static int low = -1;
    if (low < 0) {
        FILE *flag = fopen("sdmc:/switch/eidos/render_540p.txt", "r");
        low = flag != NULL;
        if (flag) fclose(flag);
    }
    *w = low ? 960 : 1280;
    *h = low ? 540 : 720;
#endif
    *refresh = m.refresh_rate > 0 ? m.refresh_rate : 60;
}

void *sw2_window_create(const char *title, int w, int h)
{
    int rate;

    /* The devkitPro SDL2 Switch driver allocates its native EGL surface at
     * the requested window dimensions. Desktop fullscreen instead selects
     * the driver's 1920x1080 default, even on a handheld. A fixed window
     * covers the native layer without forcing the desktop display mode. */
    sw2_display_size(&w, &h, &rate);
    return SDL_CreateWindow(title, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, w, h,
                            SDL_WINDOW_OPENGL
#ifdef __SWITCH2__
                            | SDL_WINDOW_FULLSCREEN
#endif
                            );
}

void sw2_window_destroy(void *win) { SDL_DestroyWindow((SDL_Window *)win); }

void sw2_window_size(void *win, int *w, int *h)
{
    SDL_GetWindowSize((SDL_Window *)win, w, h);
}

void *sw2_gl_create(void *win) { return SDL_GL_CreateContext((SDL_Window *)win); }

int sw2_gl_make_current(void *win, void *ctx)
{
    return SDL_GL_MakeCurrent((SDL_Window *)win, (SDL_GLContext)ctx) == 0;
}

void sw2_gl_destroy(void *ctx) { SDL_GL_DeleteContext((SDL_GLContext)ctx); }
void sw2_gl_swap(void *win)
{
    int w, h;
    SDL_GL_GetDrawableSize((SDL_Window *)win, &w, &h);
    uint64_t before = armGetSystemTick();
    SDL_GL_SwapWindow((SDL_Window *)win);
    perf_present(before, w, h);
}
int sw2_gl_set_interval(int interval) { return SDL_GL_SetSwapInterval(interval) == 0; }
int sw2_gl_get_interval(void) { return SDL_GL_GetSwapInterval(); }
void *sw2_gl_proc(const char *name) { return SDL_GL_GetProcAddress(name); }

/* ------------------------------------------------------------------ */
/* The 2D renderer                                                     */
/* ------------------------------------------------------------------ */

void *sw2_renderer_create(void *win)
{
    return SDL_CreateRenderer((SDL_Window *)win, -1, SDL_RENDERER_ACCELERATED);
}

void sw2_renderer_destroy(void *r) { SDL_DestroyRenderer((SDL_Renderer *)r); }

void sw2_renderer_output(void *r, int *w, int *h)
{
    SDL_GetRendererOutputSize((SDL_Renderer *)r, w, h);
}

/* SDL2 and SDL3 number the pixel formats and texture accesses alike */
void *sw2_texture_create(void *r, uint32_t format, int access, int w, int h)
{
    return SDL_CreateTexture((SDL_Renderer *)r, format, access, w, h);
}

void sw2_texture_destroy(void *t) { SDL_DestroyTexture((SDL_Texture *)t); }

int sw2_texture_nearest(void *t, int nearest)
{
    return SDL_SetTextureScaleMode((SDL_Texture *)t,
                                   nearest ? SDL_ScaleModeNearest : SDL_ScaleModeLinear) == 0;
}

int sw2_texture_update(void *t, const int *rect, const void *pixels, int pitch)
{
    SDL_Rect r;

    if (rect != NULL) {
        r.x = rect[0];
        r.y = rect[1];
        r.w = rect[2];
        r.h = rect[3];
    }
    return SDL_UpdateTexture((SDL_Texture *)t, rect != NULL ? &r : NULL, pixels, pitch) == 0;
}

int sw2_render_target(void *r, void *t)
{
    return SDL_SetRenderTarget((SDL_Renderer *)r, (SDL_Texture *)t) == 0;
}

int sw2_render_color(void *r, int cr, int cg, int cb, int ca)
{
    return SDL_SetRenderDrawColor((SDL_Renderer *)r, (Uint8)cr, (Uint8)cg, (Uint8)cb,
                                  (Uint8)ca) == 0;
}

int sw2_render_clear(void *r) { return SDL_RenderClear((SDL_Renderer *)r) == 0; }

int sw2_render_copy(void *r, void *t, const float *src, const float *dst)
{
    SDL_Rect s;
    SDL_FRect d;

    if (src != NULL) {
        s.x = (int)src[0];
        s.y = (int)src[1];
        s.w = (int)src[2];
        s.h = (int)src[3];
    }
    if (dst != NULL) {
        d.x = dst[0];
        d.y = dst[1];
        d.w = dst[2];
        d.h = dst[3];
    }
    return SDL_RenderCopyF((SDL_Renderer *)r, (SDL_Texture *)t, src != NULL ? &s : NULL,
                           dst != NULL ? &d : NULL) == 0;
}

void sw2_render_present(void *r)
{
    int w = 0, h = 0;
    SDL_GetRendererOutputSize((SDL_Renderer *)r, &w, &h);
    uint64_t before = armGetSystemTick();
    SDL_RenderPresent((SDL_Renderer *)r);
    perf_present(before, w, h);
}

int sw2_save_bmp(int w, int h, uint32_t format, void *pixels, int pitch, const char *file)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(pixels, w, h, 32, pitch, format);
    int ok;

    if (s == NULL) {
        return 0;
    }
    ok = SDL_SaveBMP(s, file) == 0;
    SDL_FreeSurface(s);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Events                                                              */
/* ------------------------------------------------------------------ */

int sw2_poll(Sw2Event *out)
{
    SDL_Event e;

    if (touch_next(out)) {
        return 1;
    }
    while (SDL_PollEvent(&e)) {
        memset(out, 0, sizeof *out);
        switch (e.type) {
        case SDL_QUIT:
            out->type = SW2_EV_QUIT;
            return 1;
        case SDL_CONTROLLERDEVICEADDED:
            /* SDL2 names a new pad by its device index, SDL3 by its id */
            out->type = SW2_EV_PAD_ADDED;
            out->a = SDL_JoystickGetDeviceInstanceID(e.cdevice.which);
            if (pad_debug_on()) {
                fprintf(stderr, "pad_dbg added devidx=%d instance_id=%d is_gc=%d\n",
                        e.cdevice.which, (int)out->a, SDL_IsGameController(e.cdevice.which));
            }
            return 1;
        case SDL_CONTROLLERDEVICEREMOVED:
            out->type = SW2_EV_PAD_REMOVED;
            out->a = e.cdevice.which;
            return 1;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            if (pad_debug_on()) {
                pad_debug_log("cbtn", e.cbutton.which, e.cbutton.button, e.cbutton.state == SDL_PRESSED);
            }
            out->type = SW2_EV_PAD_BUTTON;
            out->a = e.cbutton.which;
            out->b = e.cbutton.button;
            out->c = e.cbutton.state == SDL_PRESSED;
            return 1;
        case SDL_JOYBUTTONDOWN:
        case SDL_JOYBUTTONUP:
            if (pad_debug_on()) {
                pad_debug_log("jbtn", e.jbutton.which, e.jbutton.button, e.jbutton.state == SDL_PRESSED);
            }
            break;
        case SDL_CONTROLLERAXISMOTION:
            out->type = SW2_EV_PAD_AXIS;
            out->a = e.caxis.which;
            out->b = e.caxis.axis;
            out->c = e.caxis.value;
            return 1;
        case SDL_KEYDOWN:
        case SDL_KEYUP:
            out->type = SW2_EV_KEY;
            out->a = e.key.keysym.scancode;
            out->b = e.key.keysym.sym;
            out->c = e.key.state == SDL_PRESSED;
            out->d = ((int64_t)e.key.repeat << 16) | e.key.keysym.mod;
            return 1;
        case SDL_MOUSEMOTION:
            out->type = SW2_EV_MOUSE_MOTION;
            out->a = e.motion.which;
            out->b = e.motion.state;
            out->x = (float)e.motion.x;
            out->y = (float)e.motion.y;
            out->dx = (float)e.motion.xrel;
            out->dy = (float)e.motion.yrel;
            return 1;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            out->type = SW2_EV_MOUSE_BUTTON;
            out->a = e.button.which;
            out->b = e.button.button;
            out->c = e.button.state == SDL_PRESSED;
            out->d = e.button.clicks;
            out->x = (float)e.button.x;
            out->y = (float)e.button.y;
            return 1;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                out->type = SW2_EV_RESIZED;
                out->a = e.window.data1;
                out->b = e.window.data2;
                return 1;
            }
            break;
        case SDL_APP_WILLENTERBACKGROUND:
            out->type = SW2_EV_BACKGROUND;
            return 1;
        case SDL_APP_DIDENTERFOREGROUND:
            out->type = SW2_EV_FOREGROUND;
            return 1;
        default:
            break;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Gamepads                                                            */
/* ------------------------------------------------------------------ */

static int index_of(int32_t id)
{
    int i, n = SDL_NumJoysticks();

    for (i = 0; i < n; i++) {
        if (SDL_JoystickGetDeviceInstanceID(i) == id) {
            return i;
        }
    }
    return -1;
}

/* The ids of the controllers that are there, at most `max`; how many. */
int sw2_pads(int32_t *id, int max)
{
    int i, n = SDL_NumJoysticks();

    n = n < 0 ? 0 : n < max ? n : max;
    for (i = 0; i < n; i++) {
        id[i] = SDL_JoystickGetDeviceInstanceID(i);
    }
    return n;
}

/* What waits in the queue is dropped, but for the system's own events. */
void sw2_flush(void) { SDL_FlushEvents(SDL_KEYDOWN, SDL_LASTEVENT); }

int sw2_pad_is_gamepad(int32_t id)
{
    int i = index_of(id);

    return i >= 0 && SDL_IsGameController(i);
}

void *sw2_pad_open(int32_t id)
{
    int i = index_of(id);
    void *p = i >= 0 ? SDL_GameControllerOpen(i) : NULL;

    if (pad_debug_on()) {
        fprintf(stderr, "pad_dbg open id=%d devidx=%d ok=%d\n", (int)id, i, p != NULL);
    }
    return p;
}

void sw2_pad_close(void *pad)
{
    if (pad_debug_on()) {
        fprintf(stderr, "pad_dbg close ok=%d\n", pad != NULL);
    }
    SDL_GameControllerClose((SDL_GameController *)pad);
}

int32_t sw2_pad_id(void *pad)
{
    return SDL_JoystickInstanceID(SDL_GameControllerGetJoystick((SDL_GameController *)pad));
}

/* SDL2 GameController button/axis numbers (which on Switch equal SDL3's) */
int sw2_pad_button(void *pad, int button)
{
    if (button < 0 || button >= SDL_CONTROLLER_BUTTON_MAX) {
        return 0;
    }
    return SDL_GameControllerGetButton((SDL_GameController *)pad,
                                       (SDL_GameControllerButton)button);
}

int sw2_pad_axis(void *pad, int axis)
{
    if (axis < 0 || axis >= SDL_CONTROLLER_AXIS_MAX) {
        return 0;
    }
    return SDL_GameControllerGetAxis((SDL_GameController *)pad, (SDL_GameControllerAxis)axis);
}

/* ------------------------------------------------------------------ */
/* Keyboard and mouse                                                  */
/* ------------------------------------------------------------------ */

const uint8_t *sw2_keys(int *n) { return SDL_GetKeyboardState(n); }
const char *sw2_scancode_name(int sc) { return SDL_GetScancodeName((SDL_Scancode)sc); }
int sw2_scancode_from_name(const char *name) { return SDL_GetScancodeFromName(name); }

uint32_t sw2_mouse(float *x, float *y)
{
    int ix = 0, iy = 0;
    uint32_t b = SDL_GetMouseState(&ix, &iy);

    if (x != NULL) {
        *x = (float)ix;
    }
    if (y != NULL) {
        *y = (float)iy;
    }
    return b;
}

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */

/*
 * The sound goes to the audio renderer by a thread of our own (nx_audio.c).
 * SDL2's queue, kept for a comparison (EIDOS_SWITCH_AUDIO=sdl): its thread
 * runs at the lowest priority and, once the game was busy all the time or a
 * stall had let it run dry, never took another sample.
 */
static uint32_t g_aud_sdl;             /* SDL2's device, 0 while nx_audio.c has the sound */

static int aud_sdl(void)
{
    static int on = -1;

    if (on < 0) {
        const char *e = getenv("EIDOS_SWITCH_AUDIO");

        on = e != NULL && strcmp(e, "sdl") == 0;
    }
    return on;
}

/* SDL2 and SDL3 number the sample formats alike (0x8010: 16-bit LE) */
uint32_t sw2_audio_open(int freq, int format, int channels)
{
    SDL_AudioSpec want, have;

    if (!aud_sdl() && format == 0x8010 && nx_audio_open(freq, channels)) {
        return 1u;
    }
    memset(&want, 0, sizeof want);
    want.freq = freq;
    want.format = (SDL_AudioFormat)format;
    want.channels = (Uint8)channels;
    want.samples = 1024;
    want.callback = NULL;               /* pushed to: SDL_QueueAudio */
    g_aud_sdl = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    return g_aud_sdl;
}

void sw2_audio_close(uint32_t dev)
{
    if (dev == 1u && g_aud_sdl != 1u) {
        nx_audio_close();
    } else {
        SDL_CloseAudioDevice(dev);
    }
}

int sw2_audio_put(uint32_t dev, const void *buf, int len)
{
    return dev == 1u && g_aud_sdl != 1u ? nx_audio_put(buf, len) : SDL_QueueAudio(dev, buf, (Uint32)len) == 0;
}

int sw2_audio_queued(uint32_t dev)
{
    return dev == 1u && g_aud_sdl != 1u ? nx_audio_queued() : (int)SDL_GetQueuedAudioSize(dev);
}

void sw2_audio_resume(uint32_t dev)
{
    if (dev == 1u && g_aud_sdl != 1u) {
        nx_audio_resume();
    } else {
        SDL_PauseAudioDevice(dev, 0);
    }
}

void sw2_audio_lock(uint32_t dev)
{
    if (dev == 1u && g_aud_sdl != 1u) {
        nx_audio_lock();
    } else {
        SDL_LockAudioDevice(dev);
    }
}

void sw2_audio_unlock(uint32_t dev)
{
    if (dev == 1u && g_aud_sdl != 1u) {
        nx_audio_unlock();
    } else {
        SDL_UnlockAudioDevice(dev);
    }
}

/* ------------------------------------------------------------------ */
/* Threads and locks                                                   */
/* ------------------------------------------------------------------ */

void *sw2_thread(int (*fn)(void *), const char *name, size_t stack, void *data)
{
    return SDL_CreateThreadWithStackSize(fn, name, stack, data);
}

void *sw2_mutex(void) { return SDL_CreateMutex(); }
void sw2_lock(void *m) { SDL_LockMutex((SDL_mutex *)m); }
void sw2_unlock(void *m) { SDL_UnlockMutex((SDL_mutex *)m); }
void *sw2_cond(void) { return SDL_CreateCond(); }
void sw2_cond_wait(void *c, void *m) { SDL_CondWait((SDL_cond *)c, (SDL_mutex *)m); }
void sw2_cond_broadcast(void *c) { SDL_CondBroadcast((SDL_cond *)c); }
void sw2_mutex_free(void *m) { SDL_DestroyMutex((SDL_mutex *)m); }
void sw2_cond_free(void *c) { SDL_DestroyCond((SDL_cond *)c); }
void sw2_thread_wait(void *t, int *status) { SDL_WaitThread((SDL_Thread *)t, status); }
