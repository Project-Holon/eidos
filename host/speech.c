/*
 * host/speech.c -- speech through Prism (https://github.com/ethindp/prism),
 * which talks to the screen reader that is running.  The module asks through
 * sdk/wasm_host.h's speech_* imports.
 *
 * Prism is loaded when the game first asks to speak: the file EIDOS_PRISM
 * names, else the library in the program's own folder, else beside the
 * AppImage the program came in.  eidos builds and plays without it.  Prism
 * 0.17 or newer: before, its settings record came back in a register.  Its
 * calls can wait on the screen reader, so they run on a thread of their own,
 * and a line that cuts in drops the lines waiting.
 *
 * Whether a screen reader runs is asked of the system, without Prism: a
 * library that came with the program is not even loaded for a player who has
 * no use for it.
 */
#include "host.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

/* Prism is made for the three desktop systems; elsewhere the game is silent. */
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__)) || (defined(__APPLE__) && !TARGET_OS_IPHONE)
#define HOST_PRISM 1
#endif

#if defined(HOST_PRISM)

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#endif

#if defined(_WIN32)
#define PRISM_FILE "prism.dll"
#define PRISM_CALL __cdecl
#elif defined(__APPLE__)
#define PRISM_FILE "libprism.dylib"
#define PRISM_CALL
#else
#define PRISM_FILE "libprism.so"
#define PRISM_CALL
#endif

/* Prism's settings record.  It has grown between versions and comes back by
 * value, so it is taken as plain bytes with room to spare, and handed back
 * as it came: the defaults. */
typedef struct PrismConfigBytes {
    uint64_t bytes[32];
} PrismConfigBytes;

#define LINES 32
#define LINE_BYTES 1024

static struct {
    SDL_SharedObject *lib;
    PrismConfigBytes (PRISM_CALL *config_init)(void);
    void *(PRISM_CALL *init)(void *cfg);
    void *(PRISM_CALL *create_best)(void *ctx);
    const char *(PRISM_CALL *name)(void *backend);
    int (PRISM_CALL *output)(void *backend, const char *text, bool interrupt);
    int (PRISM_CALL *speak)(void *backend, const char *text, bool interrupt);
    int (PRISM_CALL *stop)(void *backend);
    const char *(PRISM_CALL *version)(void);        /* not called: 0.17 brought it */
    PrismConfigBytes config;
    SDL_Mutex *lock;
    SDL_Condition *more, *ready;
    char line[LINES][LINE_BYTES];
    int now[LINES];
    int head, count, hush;
    int state;                  /* 0 not tried, 1 opening, 2 speaking, 3 none */
} g_sp;

/* The library's calls all come from this thread. */
static int SDLCALL speech_thread(void *unused)
{
    void *ctx, *backend = NULL;
    char text[LINE_BYTES];
    int now, hush;

    (void)unused;
#if defined(_WIN32)
    (void)CoInitializeEx(NULL, COINIT_MULTITHREADED);   /* the way to JAWS and others is COM */
#endif
    g_sp.config = g_sp.config_init();
    ctx = g_sp.init(&g_sp.config);
    if (ctx != NULL) {
        backend = g_sp.create_best(ctx);
    }
    if (backend != NULL) {
        const char *name = g_sp.name(backend);

        host_say("eidos: speech through %s\n", name != NULL ? name : "Prism");
    } else {
        host_say("eidos: no screen reader or voice for speech\n");
    }
    SDL_LockMutex(g_sp.lock);
    g_sp.state = backend != NULL ? 2 : 3;
    SDL_BroadcastCondition(g_sp.ready);
    while (backend != NULL) {
        while (g_sp.count == 0 && !g_sp.hush) {
            SDL_WaitCondition(g_sp.more, g_sp.lock);
        }
        hush = g_sp.hush;
        g_sp.hush = 0;
        now = 0;
        text[0] = '\0';
        if (g_sp.count > 0) {
            memcpy(text, g_sp.line[g_sp.head], sizeof text);
            now = g_sp.now[g_sp.head];
            g_sp.head = (g_sp.head + 1) % LINES;
            g_sp.count--;
        }
        SDL_UnlockMutex(g_sp.lock);
        if (hush) {
            (void)g_sp.stop(backend);
        }
        /* output is speech and braille; a backend without it can still speak */
        if (text[0] != '\0' && g_sp.output(backend, text, now != 0) != 0) {
            (void)g_sp.speak(backend, text, now != 0);
        }
        SDL_LockMutex(g_sp.lock);
    }
    SDL_UnlockMutex(g_sp.lock);
    return 0;
}

/* The library's file; 0 when there is none. */
static int speech_path(char *out, size_t n)
{
    const char *path = getenv("EIDOS_PRISM"), *base = SDL_GetBasePath();

    if (path != NULL && path[0] != '\0') {
        snprintf(out, n, "%s", path);
        return SDL_GetPathInfo(out, NULL);
    }
    snprintf(out, n, "%s%s", base != NULL ? base : "", PRISM_FILE);
    if (base != NULL && SDL_GetPathInfo(out, NULL)) {
        return 1;
    }
#if defined(__linux__)
    /* the one an AppImage brings (tools/package_release.py) */
    snprintf(out, n, "%s../share/eidos/%s", base != NULL ? base : "", PRISM_FILE);
    if (base != NULL && SDL_GetPathInfo(out, NULL)) {
        return 1;
    }
    /* beside the AppImage: its own folder cannot be written to */
    path = getenv("APPIMAGE");
    if (path != NULL && strrchr(path, '/') != NULL) {
        snprintf(out, n, "%.*s/%s", (int)(strrchr(path, '/') - path), path, PRISM_FILE);
        return SDL_GetPathInfo(out, NULL);
    }
#endif
    return 0;
}

static int speech_there(void)
{
    char at[1024];

    return speech_path(at, sizeof at);
}

/* ------------------------------------------------------------------ */
/* Does a screen reader run?                                           */
/* ------------------------------------------------------------------ */

#if defined(_WIN32)
/* The flag screen readers set for the programs around them. */
static int reader_runs(void)
{
    BOOL on = FALSE;

    return SystemParametersInfoW(SPI_GETSCREENREADER, 0, &on, 0) && on;
}
#elif defined(__linux__)
/* The desktop's word, org.a11y.Status ScreenReaderEnabled.  Newer versions of
 * at-spi2-core have it no more, and a reader the desktop did not start never
 * set it: then, whether one program listens both to the text caret and to
 * state changes or the focus everywhere, as a screen reader does (the launcher
 * asks the same, launcher/src-tauri/src/speech.rs).  libdbus is opened if it
 * is there; nothing is started by asking, and each answer has 200 ms. */
#define DBUS_WAIT 200
#define DBUS_ITER uint64_t      /* DBusMessageIter, with room to spare */

static struct {
    void *(*bus_private)(int type, void *error);
    void *(*open_private)(const char *address, void *error);
    unsigned (*bus_register)(void *connection, void *error);
    void (*exit_on_disconnect)(void *connection, unsigned on);
    void (*close)(void *connection);
    void (*unref)(void *connection);
    void *(*call)(const char *to, const char *path, const char *iface, const char *method);
    unsigned (*append)(void *message, int first, ...);
    void (*auto_start)(void *message, unsigned on);
    void *(*send)(void *connection, void *message, int ms, void *error);
    void (*message_unref)(void *message);
    unsigned (*iter_init)(void *message, DBUS_ITER *iter);
    int (*iter_type)(DBUS_ITER *iter);
    void (*iter_into)(DBUS_ITER *iter, DBUS_ITER *sub);
    void (*iter_get)(DBUS_ITER *iter, void *value);
    unsigned (*iter_next)(DBUS_ITER *iter);
} g_bus;

static int bus_load(void)
{
    static const struct { const char *name; void *fn; } k[] = {
        { "dbus_bus_get_private", &g_bus.bus_private },
        { "dbus_connection_open_private", &g_bus.open_private },
        { "dbus_bus_register", &g_bus.bus_register },
        { "dbus_connection_set_exit_on_disconnect", &g_bus.exit_on_disconnect },
        { "dbus_connection_close", &g_bus.close },
        { "dbus_connection_unref", &g_bus.unref },
        { "dbus_message_new_method_call", &g_bus.call },
        { "dbus_message_append_args", &g_bus.append },
        { "dbus_message_set_auto_start", &g_bus.auto_start },
        { "dbus_connection_send_with_reply_and_block", &g_bus.send },
        { "dbus_message_unref", &g_bus.message_unref },
        { "dbus_message_iter_init", &g_bus.iter_init },
        { "dbus_message_iter_get_arg_type", &g_bus.iter_type },
        { "dbus_message_iter_recurse", &g_bus.iter_into },
        { "dbus_message_iter_get_basic", &g_bus.iter_get },
        { "dbus_message_iter_next", &g_bus.iter_next },
    };
    SDL_SharedObject *lib = SDL_LoadObject("libdbus-1.so.3");
    size_t i;

    for (i = 0; lib != NULL && i < SDL_arraysize(k); i++) {
        SDL_FunctionPointer fn = SDL_LoadFunction(lib, k[i].name);

        if (fn == NULL) {
            return 0;
        }
        memcpy(k[i].fn, &fn, sizeof fn);
    }
    return lib != NULL;
}

/* A method's answer (NULL: none), up to two strings given with it. */
static void *bus_ask(void *bus, const char *to, const char *path, const char *iface, const char *method, const char *a,
                     const char *b)
{
    void *m = g_bus.call(to, path, iface, method), *answer;

    if (m == NULL) {
        return NULL;
    }
    g_bus.auto_start(m, 0);
    if (a != NULL && !g_bus.append(m, 's', &a, 's', &b, 0)) {
        g_bus.message_unref(m);
        return NULL;
    }
    answer = g_bus.send(bus, m, DBUS_WAIT, NULL);
    g_bus.message_unref(m);
    return answer;
}

static void bus_end(void *bus)
{
    g_bus.close(bus);
    g_bus.unref(bus);
}

/* The answer to GetRegisteredEvents, an array of (program, event). */
static int one_listens_like_a_reader(void *answer)
{
    enum { PROGRAMS = 64 };
    char who[PROGRAMS][32];
    int has[PROGRAMS], n = 0, i;
    DBUS_ITER top[16], list[16], pair[16];

    if (!g_bus.iter_init(answer, top) || g_bus.iter_type(top) != 'a') {
        return 0;
    }
    for (g_bus.iter_into(top, list); g_bus.iter_type(list) == 'r'; (void)g_bus.iter_next(list)) {
        const char *program = NULL, *event = NULL;
        char e[64];
        size_t k = 0;

        g_bus.iter_into(list, pair);
        if (g_bus.iter_type(pair) != 's') {
            return 0;
        }
        g_bus.iter_get(pair, &program);
        if (!g_bus.iter_next(pair) || g_bus.iter_type(pair) != 's') {
            return 0;
        }
        g_bus.iter_get(pair, &event);
        for (; *event != '\0' && k + 1 < sizeof e; event++) {   /* "object:text-caret-moved" too */
            if (*event != '-') {
                e[k++] = (char)SDL_tolower((unsigned char)*event);
            }
        }
        e[k] = '\0';
        for (i = 0; i < n && strncmp(who[i], program, sizeof who[i] - 1) != 0; i++) {
        }
        if (i == PROGRAMS) {
            continue;
        }
        if (i == n) {
            snprintf(who[i], sizeof who[i], "%s", program);
            has[n++] = 0;
        }
        has[i] |= strncmp(e, "object:textcaretmoved", 21) == 0 ? 1 : 0;
        has[i] |= strncmp(e, "object:statechanged", 19) == 0 || strncmp(e, "focus:", 6) == 0 ? 2 : 0;
        if (has[i] == 3) {
            return 1;
        }
    }
    return 0;
}

static int ask_the_buses(void)
{
    void *bus = bus_load() ? g_bus.bus_private(0, NULL) : NULL, *answer, *a11y = NULL;
    DBUS_ITER top[16], in[16];
    unsigned on = 0;

    if (bus == NULL) {
        return 0;
    }
    g_bus.exit_on_disconnect(bus, 0);
    answer = bus_ask(bus, "org.a11y.Bus", "/org/a11y/bus", "org.freedesktop.DBus.Properties", "Get", "org.a11y.Status",
                     "ScreenReaderEnabled");
    if (answer != NULL) {
        if (g_bus.iter_init(answer, top) && g_bus.iter_type(top) == 'v') {
            g_bus.iter_into(top, in);
            if (g_bus.iter_type(in) == 'b') {
                g_bus.iter_get(in, &on);
            }
        }
        g_bus.message_unref(answer);
    }
    answer = on ? NULL : bus_ask(bus, "org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus", "GetAddress", NULL, NULL);
    if (answer != NULL) {
        const char *address = NULL;

        if (g_bus.iter_init(answer, top) && g_bus.iter_type(top) == 's') {
            g_bus.iter_get(top, &address);
            a11y = g_bus.open_private(address, NULL);
        }
        g_bus.message_unref(answer);
    }
    if (a11y != NULL) {
        g_bus.exit_on_disconnect(a11y, 0);
        answer = g_bus.bus_register(a11y, NULL)
                 ? bus_ask(a11y, "org.a11y.atspi.Registry", "/org/a11y/atspi/registry", "org.a11y.atspi.Registry",
                           "GetRegisteredEvents", NULL, NULL) : NULL;
        if (answer != NULL) {
            on = (unsigned)one_listens_like_a_reader(answer);
            g_bus.message_unref(answer);
        }
        bus_end(a11y);
    }
    bus_end(bus);
    return on != 0;
}

static SDL_AtomicInt g_reader;          /* 0 asked, 1 none, 2 one runs */

static int SDLCALL reader_thread(void *unused)
{
    (void)unused;
    SDL_SetAtomicInt(&g_reader, ask_the_buses() ? 2 : 1);
    return 0;
}

/* Joining a bus has no limit of its own (libdbus waits 25 s for a bus that hangs), so
 * a thread does it, and the game waits a second for it at most.  Without a session bus
 * nobody is asked: libdbus would start one. */
static int reader_runs(void)
{
    const char *bus = getenv("DBUS_SESSION_BUS_ADDRESS"), *run = getenv("XDG_RUNTIME_DIR");
    char at[1024];
    SDL_Thread *t;
    int i;

    if (bus == NULL || bus[0] == '\0') {
        SDL_PathInfo info;

        snprintf(at, sizeof at, "%s/bus", run != NULL ? run : "");
        if (run == NULL || !SDL_GetPathInfo(at, &info)) {
            return 0;
        }
    }
    t = SDL_CreateThread(reader_thread, "reader", NULL);
    if (t == NULL) {
        return 0;
    }
    SDL_DetachThread(t);
    for (i = 0; i < 200 && SDL_GetAtomicInt(&g_reader) == 0; i++) {
        SDL_Delay(5);
    }
    return SDL_GetAtomicInt(&g_reader) == 2;
}
#else
static int reader_runs(void) { return 0; }      /* macOS: not known */
#endif

/* Somebody wants speech, as far as can be told without them: the player named
 * the library's file, or a screen reader runs. */
static int speech_asked(void)
{
    const char *path = getenv("EIDOS_PRISM");

    return (path != NULL && path[0] != '\0') || reader_runs();
}

static int speech_load(void)
{
    char at[1024];

    g_sp.lib = speech_path(at, sizeof at) ? SDL_LoadObject(at) : NULL;
    if (g_sp.lib == NULL) {
        return 0;
    }
#define FN(member, symbol) \
    do { \
        SDL_FunctionPointer fp = SDL_LoadFunction(g_sp.lib, symbol); \
        if (fp == NULL) { \
            host_say("eidos: the speech library has no %s\n", symbol); \
            return 0; \
        } \
        memcpy(&g_sp.member, &fp, sizeof fp); \
    } while (0)
    FN(config_init, "prism_config_init");
    FN(init, "prism_init");
    FN(create_best, "prism_registry_create_best");
    FN(name, "prism_backend_name");
    FN(output, "prism_backend_output");
    FN(speak, "prism_backend_speak");
    FN(stop, "prism_backend_stop");
    FN(version, "prism_version_string");
#undef FN
    return 1;
}

static int speech_open(void)
{
    int on;

    if (g_sp.state == 0) {
        SDL_Thread *t = NULL;

        g_sp.state = 1;
        g_sp.lock = SDL_CreateMutex();
        g_sp.more = SDL_CreateCondition();
        g_sp.ready = SDL_CreateCondition();
        if (g_sp.lock != NULL && g_sp.more != NULL && g_sp.ready != NULL && speech_load()) {
            t = SDL_CreateThread(speech_thread, "speech", NULL);
        }
        if (t == NULL) {
            g_sp.state = 3;
        } else {
            SDL_DetachThread(t);
            SDL_LockMutex(g_sp.lock);
            /* a screen reader that never answers must not stop the game */
            while (g_sp.state == 1 && SDL_WaitConditionTimeout(g_sp.ready, g_sp.lock, 3000)) {
            }
            SDL_UnlockMutex(g_sp.lock);
        }
    }
    if (g_sp.state == 3) {
        return 0;
    }
    SDL_LockMutex(g_sp.lock);
    on = g_sp.state != 3;
    SDL_UnlockMutex(g_sp.lock);
    return on;
}

static void speech_say(const char *text, int now)
{
    int at;

    if (!speech_open()) {
        return;
    }
    SDL_LockMutex(g_sp.lock);
    if (now) {
        g_sp.count = 0;
    }
    if (g_sp.count == LINES) {          /* the oldest line gives way */
        g_sp.head = (g_sp.head + 1) % LINES;
        g_sp.count--;
    }
    at = (g_sp.head + g_sp.count) % LINES;
    SDL_strlcpy(g_sp.line[at], text, LINE_BYTES);       /* the module's lines are shorter */
    g_sp.now[at] = now;
    g_sp.count++;
    SDL_SignalCondition(g_sp.more);
    SDL_UnlockMutex(g_sp.lock);
}

static void speech_hush(void)
{
    if (!speech_open()) {
        return;
    }
    SDL_LockMutex(g_sp.lock);
    g_sp.count = 0;
    g_sp.hush = 1;
    SDL_SignalCondition(g_sp.more);
    SDL_UnlockMutex(g_sp.lock);
}

#else   /* no Prism here */
static int speech_there(void) { return 0; }
static int speech_asked(void) { return 0; }
static int speech_open(void) { return 0; }
static void speech_say(const char *text, int now) { (void)text; (void)now; }
static void speech_hush(void) { }
#endif

u32 w2c_eidos_speech_there(struct w2c_eidos *e)
{
    (void)e;
    return (u32)speech_there();
}

u32 w2c_eidos_speech_asked(struct w2c_eidos *e)
{
    (void)e;
    return (u32)speech_asked();
}

u32 w2c_eidos_speech_open(struct w2c_eidos *e)
{
    (void)e;
    return (u32)speech_open();
}

void w2c_eidos_speech_say(struct w2c_eidos *e, u32 text, u32 now)
{
    const char *s = (const char *)host_ptr(text, 1);

    (void)e;
    if (s != NULL) {
        speech_say(s, now != 0);
    }
}

void w2c_eidos_speech_hush(struct w2c_eidos *e)
{
    (void)e;
    speech_hush();
}
