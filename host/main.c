/*
 * host/main.c -- eidos's 64-bit program for the wasm32 build: set up the
 * module's world (host/wasi.c, host/fiber.c), instantiate it and run its
 * main on this thread, which is the module's fiber 0.
 *
 * A trap (an access outside the module's memory, a call through a pointer
 * of the wrong type, an `unreachable`) ends the program with its kind and
 * exit code 3.  The module's own exit is WASI's proc_exit.
 *
 * On Android and iOS SDL owns the process's entry (SDL_main.h turns main
 * into SDL_main) and there is no command line: the arguments are made from
 * the app's own folder (mobile_args).
 */

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <execinfo.h>
#endif

#include <SDL3/SDL.h>
#if defined(__ANDROID__)
#include <pthread.h>
#include <sys/mman.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
/* The Switch takes the phones' way too: no command line, a folder of its
 * own (sdmc:/switch/eidos/), OpenGL ES and one screen (docs/consoles.md). */
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE) || defined(__SWITCH__)
#define HOST_MOBILE 1
#include <SDL3/SDL_main.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#include "sun_words.h"
#include "host.h"

#if defined(__SWITCH__)
unsigned host_memory_budget_mb(void);       /* host/switch/vmem.c */
#endif
#include "crash_log.h"
#include "discord_ipc.h"
#include "picker.h"
#include "plat_save.h"
#include "setup.h"
#include "wasm-rt-exceptions.h"
#include "wasm-rt-impl.h"

HostInst g_game;
struct w2c_wasi__snapshot__preview1 g_wasi;
struct w2c_eidos g_eidos;
struct w2c_env g_env;

/* clock(): the process's processor time, which WASI does not have; the
 * module only times its own work with it.  In the module's units:
 * wasi-libc's CLOCKS_PER_SEC is 1000000000 (a 64-bit clock_t), so the
 * host's ticks become nanoseconds (in microseconds every timing the module
 * logged read 1000 times too small: "0 ms"). */
u64 w2c_env_clock(struct w2c_env *e)
{
    (void)e;
    return (u64)clock() * (u64)(1000000000u / CLOCKS_PER_SEC);
}

/* The ROM dialog (install/picker.h), the platform's own. */
u32 w2c_eidos_pick_rom(struct w2c_eidos *e, u32 title, u32 out, u32 n)
{
    char buf[1024];
    int rc;

    (void)e;
    buf[0] = 0;
#if defined(HOST_MOBILE)
    rc = host_pick_rom((const char *)host_ptr(title, 0), buf, sizeof buf);
#else
    rc = bw_pick_rom(NULL, (const char *)host_ptr(title, 0), buf, sizeof buf);
#endif
    if (n > 0) {
        size_t len = strlen(buf);

        if (len >= n) {
            len = n - 1;
        }
        memcpy(host_ptr(out, n), buf, len);
        ((char *)host_ptr(out, n))[len] = 0;
    }
    return (u32)rc;
}

#if defined(__PS4__)
int ps4_pick_save(int what, const char *src, const char *name, char *out, size_t n);     /* host/ps4/usb.c */
#endif
/* The SAVES window's dialogs (install/picker.h, bw_pick_save), the
 * platform's own: the phones' and the Switch's are the host's. */
u32 w2c_eidos_pick_save(struct w2c_eidos *e, u32 what, u32 title, u32 src, u32 name, u32 out, u32 n)
{
    char buf[2048];
    int rc;

    (void)e;
    buf[0] = 0;
#if defined(HOST_MOBILE)
    rc = host_pick_save((int)what, (const char *)host_ptr(title, 0), (const char *)host_ptr(src, 0),
                        (const char *)host_ptr(name, 0), buf, sizeof buf);
#elif defined(__PS4__)
    rc = ps4_pick_save((int)what, (const char *)host_ptr(src, 0), (const char *)host_ptr(name, 0), buf, sizeof buf);
#else
    rc = bw_pick_save(NULL, (int)what, (const char *)host_ptr(title, 0), (const char *)host_ptr(src, 0),
                      (const char *)host_ptr(name, 0), buf, sizeof buf);
#endif
    if (n > 0) {
        size_t len = strlen(buf);

        if (len >= n) {
            len = n - 1;
        }
        memcpy(host_ptr(out, n), buf, len);
        ((char *)host_ptr(out, n))[len] = 0;
    }
    return (u32)rc;
}

/* A console for the program's messages (sdk/plat_crash.h,
 * bw_plat_console_open): a release build on Windows is a windowed program
 * and has none until `eidos --console` asks. */
void w2c_eidos_console_open(struct w2c_eidos *e)
{
    (void)e;
#if defined(_WIN32)
    if (GetConsoleWindow() != NULL) {
        return;                         /* started from a terminal */
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS) && !AllocConsole()) {
        return;
    }
    (void)freopen("CONOUT$", "w", stdout);
    (void)freopen("CONOUT$", "w", stderr);
#endif
}

/* The player's status in Discord (sdk/discord_ipc.c). */
uint32_t w2c_eidos_discord_available(struct w2c_eidos *e)
{
    (void)e;
    return (uint32_t)bw_discord_available();
}

void w2c_eidos_discord_set(struct w2c_eidos *e, uint32_t activity)
{
    (void)e;
    bw_discord_set((const char *)host_ptr(activity, 0));
}

void w2c_eidos_discord_stop(struct w2c_eidos *e)
{
    (void)e;
    bw_discord_stop();
}

/* The heap's lock (sdk/wasm_heap.c): one recursive mutex for the module's
 * malloc, from the module's threads and the host's alike.  malloc is the
 * only code that grows the memory, so the lock also keeps a worker's copy
 * of the memory's size (host/par.c) in step: the copy takes the shared
 * size on the way in and hands a grown one back on the way out. */
static SDL_Mutex *g_heap;

void w2c_eidos_heap_lock(struct w2c_eidos *e)
{
    HostInst *inst = host_instance();

    (void)e;
    SDL_LockMutex(g_heap);
    if (inst != &g_game) {
        inst->w2c_memory = g_game.w2c_memory;
    }
}

void w2c_eidos_heap_unlock(struct w2c_eidos *e)
{
    HostInst *inst = host_instance();

    (void)e;
    if (inst != &g_game && inst->w2c_memory.pages > g_game.w2c_memory.pages) {
        g_game.w2c_memory = inst->w2c_memory;
    }
    SDL_UnlockMutex(g_heap);
}

/* The module's own malloc and free, which take the lock themselves
 * (sdk/wasm_heap.c, exported as __wrap_malloc and __wrap_free). */
u32 host_malloc(u32 n)
{
    return g_mod->mem_alloc(&g_game, n);
}

void host_free(u32 a)
{
    g_mod->mem_free(&g_game, a);
}

#if defined(__PS4__)
extern int ps4_tz_seconds;       /* the console's setting (host/ps4/main.c); the C library knows none */
#endif
/* The time zone (sdk/wasm_host.h's tz_offset): local time minus UTC at
 * `t`, by the platform's own rules, daylight saving included. */
u64 w2c_eidos_tz_offset(struct w2c_eidos *e, u64 t)
{
#if defined(__PS4__)
    (void)e;
    (void)t;
    return (u64)(long long)ps4_tz_seconds;
#endif
    time_t tt = (time_t)(long long)t;
    struct tm lt;

    (void)e;
#if defined(_WIN32)
    if (localtime_s(&lt, &tt) != 0) {
        return 0;
    }
    return (u64)(long long)(_mkgmtime(&lt) - tt);
#else
    if (localtime_r(&tt, &lt) == NULL) {
        return 0;
    }
#if defined(__SWITCH__)
    {
        /* newlib has no timegm: the local fields counted as UTC by hand
         * (days from 1970 by the civil calendar) */
        long long y = lt.tm_year + 1900LL, m = lt.tm_mon + 1, era, yoe, doy, doe, days;

        y -= m <= 2;
        era = (y >= 0 ? y : y - 399) / 400;
        yoe = y - era * 400;
        doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + lt.tm_mday - 1;
        doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        days = era * 146097 + doe - 719468;
        return (u64)(days * 86400 + lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec
                     - (long long)tt);
    }
#else
    return (u64)(long long)(timegm(&lt) - tt);
#endif
#endif
}

#if defined(HOST_INDIRECT_LOG)
/* The diagnostic build's report of a call through a pointer of another
 * type (tools/wasm2c_patch.py): the caller's name and the target's address
 * in this executable, for addr2line; each pair once. */
void host_indirect_mismatch(const char *caller, void *target)
{
    static struct { const char *caller; void *target; } seen[4096];
    static int n;
    int i;

    for (i = 0; i < n; i++) {
        if (seen[i].caller == caller && seen[i].target == target) {
            return;
        }
    }
    if (n < 4096) {
        seen[n].caller = caller;
        seen[n].target = target;
        n++;
    }
#if defined(_WIN32)
    fprintf(stderr, "indirect: %s -> exe+0x%llx\n", caller,
            (unsigned long long)((char *)target - (char *)GetModuleHandleW(NULL)));
#else
    fprintf(stderr, "indirect: %s -> %p\n", caller, target);
#endif
}
#endif

/* A call through a DS code address (tools/wasm2c_patch.py): the module
 * knows which function the build compiled for it.  The lookup runs on the
 * calling thread's own instance and stack, and under the heap's lock, as
 * it keeps a table of the addresses it has reported. */
u32 host_code_index(u32 x)
{
    u32 r;

    SDL_LockMutex(g_heap);
    r = g_mod->code_index(host_instance(), x);
    SDL_UnlockMutex(g_heap);
    return r;
}

/* The platform's folders (sdk/wasm_host.h's os_path): the same functions
 * a native build calls, compiled here for the platform. */
u32 w2c_eidos_os_path(struct w2c_eidos *e, u32 kind, u32 out, u32 n)
{
    char buf[4096];
    size_t len;
    int rc;

    (void)e;
    switch (kind) {
    case 0:  rc = bw_os_app_home(buf, sizeof buf); break;
    case 1:  rc = bw_os_exe_dir(buf, sizeof buf); break;
    case 2:  rc = bw_plat_default_save_dir(buf, sizeof buf); break;
    default: rc = -1; break;
    }
    len = strlen(buf);
    if (rc != 0 || n == 0 || len >= n) {
        return (u32)-1;
    }
    memcpy(host_ptr(out, n), buf, len + 1);
    return 0;
}

/* The numbers for the light on the battle's Pokemon, once for all games
 * (sdk/sun_data.h). */
u32 w2c_eidos_sun_data(struct w2c_eidos *e, u32 at, u32 out, u32 n)
{
    (void)e;
    if (at > eidos_sun_size || n > eidos_sun_size - at) {
        return (u32)-1;
    }
    memcpy(host_ptr(out, n), (const unsigned char *)eidos_sun_words + at, n);
    return 0;
}

/* Where a crash's report goes (sdk/crash_log.h, bw_plat_crash_folder in the
 * game): the folder and the header the game gives, the platform added. */
void w2c_eidos_crash_folder(struct w2c_eidos *e, u32 dir, u32 about)
{
    const char *d = dir != 0 ? (const char *)host_ptr(dir, 1) : NULL;
    const char *a = about != 0 ? (const char *)host_ptr(about, 1) : NULL;
    char head[2048];

    (void)e;
    if (d != NULL && d[0] == '/' && d[1] != '\0' && d[2] == ':') {
        d++;                            /* ("/C:/...": a Windows path) */
    }
    if (a != NULL) {
        snprintf(head, sizeof head, "%s\nplatform: %s, the 64-bit program", a, SDL_GetPlatform());
        a = head;
    }
    bw_crash_log_folder(d, a);
}

/* A report's end: the native frames, as the executable's own addresses,
 * for addr2line (the translated functions carry the module's names), to
 * stderr and the report's file.  `what` is its first line. */
static void host_stop(const char *what)
{
    fprintf(stderr, "%s\n", what);
    (void)bw_crash_log_begin(what);
#if defined(_WIN32)
    {
        void *frames[48];
        unsigned short n = CaptureStackBackTrace(0, 48, frames, NULL);
        HMODULE self = GetModuleHandleW(NULL);
        unsigned short i;

        for (i = 0; i < n; i++) {
            bw_crash_log_say("  frame %2u  exe+0x%llx\n", i,
                             (unsigned long long)((char *)frames[i] - (char *)self));
        }
    }
#elif defined(__linux__) && !defined(__ANDROID__)
    {
        /* (a trap can come from the runtime's signal handler: nothing that
         * allocates; the names to stderr, the addresses to both) */
        void *frames[64];
        int n = backtrace(frames, 64);
        int i;

        backtrace_symbols_fd(frames, n, 2);
        for (i = 0; i < n; i++) {
            bw_crash_log_say("  frame %2d  %p\n", i, frames[i]);
        }
    }
#endif
    bw_crash_log_end();
    exit(3);
}

/* A trap (an access outside the module's memory, a call through a pointer
 * of the wrong type, an `unreachable`: the game's abort). */
void host_trap(wasm_rt_trap_t code)
{
    char what[160];

    snprintf(what, sizeof what, "eidos: the game stopped (wasm trap: %s)", wasm_rt_strerror(code));
    host_stop(what);
}

#if defined(_WIN32)
/* A fault outside a wasm trap (the host's own code, a driver): where it
 * happened and the native frames, the way host_trap reports. */
static LONG WINAPI host_fault(EXCEPTION_POINTERS *ep)
{
    HMODULE self = GetModuleHandleW(NULL);
    char what[320];
    int n;

    n = snprintf(what, sizeof what, "eidos: the program stopped (exception 0x%08lX at exe+0x%llx)",
                 (unsigned long)ep->ExceptionRecord->ExceptionCode,
                 (unsigned long long)((char *)ep->ExceptionRecord->ExceptionAddress - (char *)self));
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION
            && ep->ExceptionRecord->NumberParameters >= 2 && n > 0 && (size_t)n < sizeof what) {
        uintptr_t a = (uintptr_t)ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t base = (uintptr_t)g_game.w2c_memory.data;

        snprintf(what + n, sizeof what - (size_t)n, "\neidos: %s 0x%llx (module address 0x%llx)",
                 ep->ExceptionRecord->ExceptionInformation[0] ? "write to" : "read of",
                 (unsigned long long)a, (unsigned long long)(a - base));
    }
    host_stop(what);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

#if defined(_WIN32)
#include <dbghelp.h>

/* EIDOS_HOST_STALL=<seconds>: after that long, the frames the main thread
 * stands in, the way host_trap prints them, and the program ends.  For a
 * run that hangs (a wait no fiber ever ends). */
static HANDLE g_main_thread;

static DWORD WINAPI stall_watch(LPVOID arg)
{
    HMODULE self = GetModuleHandleW(NULL);
    CONTEXT ctx;
    STACKFRAME64 f;
    int i;

    Sleep((DWORD)(uintptr_t)arg * 1000u);
    SuspendThread(g_main_thread);
    memset(&ctx, 0, sizeof ctx);
    ctx.ContextFlags = CONTEXT_FULL;
    GetThreadContext(g_main_thread, &ctx);
    memset(&f, 0, sizeof f);
    f.AddrPC.Offset = ctx.Rip;
    f.AddrPC.Mode = AddrModeFlat;
    f.AddrStack.Offset = ctx.Rsp;
    f.AddrStack.Mode = AddrModeFlat;
    f.AddrFrame.Offset = ctx.Rbp;
    f.AddrFrame.Mode = AddrModeFlat;
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    fprintf(stderr, "eidos: the main thread after %u s:\n", (unsigned)(uintptr_t)arg);
    for (i = 0; i < 48 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, GetCurrentProcess(),
                                       g_main_thread, &f, &ctx, NULL,
                                       SymFunctionTableAccess64, SymGetModuleBase64, NULL); i++) {
        fprintf(stderr, "  frame %2d  exe+0x%llx\n", i,
                (unsigned long long)(f.AddrPC.Offset - (DWORD64)(uintptr_t)self));
    }
    fflush(stderr);
    ExitProcess(4);
    return 0;
}
#endif

#if defined(HOST_MOBILE)
#if !defined(__SWITCH__)
/*
 * The player's folder on a phone (not the Switch, whose sdmc:/switch/eidos
 * is already a folder the player opens, and whose SDL has none of the
 * folder calls below): where profiles/ (Black and White: saves,
 * settings, mods) is kept, in a place the player can open.
 *
 *   iOS       the app's Documents folder, which the Files app shows as
 *             On My iPhone > eidos (Info.plist: UIFileSharingEnabled,
 *             LSSupportsOpeningDocumentsInPlace)
 *   Android   Documents/eidos on the shared storage, when the player gave
 *             the app access to all files (EidosActivity asks once and names
 *             the folder in EIDOS_PUBLIC_DIR)
 *
 * NULL when there is none, or it cannot be written: the app's own folder
 * then stays the player's folder, as before.  The extracted game data and
 * config.txt stay in the app's own folder either way.
 */
static const char *public_user_dir(void)
{
    static char dir[1024];
    char probe[1100];
    const char *base;
    size_t len;
    SDL_IOStream *t;

#if defined(__ANDROID__)
    base = getenv("EIDOS_PUBLIC_DIR");
#else
    base = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
#endif
    if (base == NULL || base[0] == '\0' || strlen(base) >= sizeof dir) {
        return NULL;
    }
    snprintf(dir, sizeof dir, "%s", base);
    len = strlen(dir);
    while (len > 1 && dir[len - 1] == '/') {
        dir[--len] = '\0';
    }
    /* one level at a time (iOS refuses the walk up its sandbox's parents),
     * then a file written and removed: a folder that is there but closed to
     * the app (access taken back on Android) is no folder for the saves */
    if (!SDL_CreateDirectory(dir)) {
        return NULL;
    }
    snprintf(probe, sizeof probe, "%s/.eidos-write-test", dir);
    t = SDL_IOFromFile(probe, "wb");
    if (t == NULL) {
        return NULL;
    }
    SDL_CloseIO(t);
    (void)SDL_RemovePath(probe);
    return dir;
}

/* A folder and everything in it copied to `to`, which is made.  0 on
 * success. */
typedef struct CopyTree {
    const char *from, *to;
    int failed;
} CopyTree;

static int copy_tree(const char *from, const char *to);

static SDL_EnumerationResult SDLCALL copy_entry(void *ud, const char *dir, const char *name)
{
    CopyTree *c = (CopyTree *)ud;
    char src[1100], dst[1100];
    SDL_PathInfo info;

    (void)dir;
    if ((size_t)snprintf(src, sizeof src, "%s/%s", c->from, name) >= sizeof src
        || (size_t)snprintf(dst, sizeof dst, "%s/%s", c->to, name) >= sizeof dst
        || !SDL_GetPathInfo(src, &info)) {
        c->failed = 1;
        return SDL_ENUM_FAILURE;
    }
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        if (copy_tree(src, dst) != 0) {
            c->failed = 1;
            return SDL_ENUM_FAILURE;
        }
    } else if (info.type == SDL_PATHTYPE_FILE && !SDL_CopyFile(src, dst)) {
        c->failed = 1;
        return SDL_ENUM_FAILURE;
    }
    return SDL_ENUM_CONTINUE;
}

static int copy_tree(const char *from, const char *to)
{
    CopyTree c;

    c.from = from;
    c.to = to;
    c.failed = 0;
    if (!SDL_CreateDirectory(to) || !SDL_EnumerateDirectory(from, copy_entry, &c)) {
        return -1;
    }
    return c.failed ? -1 : 0;
}

/*
 * The profiles of before, in the app's own folder (<old>/profiles/Black and
 * White), copied once into the player's new folder.  Each game's profile is
 * copied whole, to a folder of its own name only when the copy finished
 * (<name>.partial first), and only when the new folder has none of that game
 * yet: a profile already there is the player's and is never written over.
 * The old profiles stay where they are, with a note saying where they went,
 * so nothing is lost if the copy stops half way (the next start copies
 * again).  The one-folder profile/ of before the two profiles is copied by
 * the game itself (EIDOS_OLD_PROFILE, install/profiles.h).
 */
static void migrate_profiles(const char *old_dir, const char *new_dir)
{
    static const char *const games[] = { "Black", "White" };
    char from[1100], to[1100], part[1100], note[1100];
    SDL_PathInfo info;
    int i, copied = 0;

    for (i = 0; i < 2; i++) {
        snprintf(from, sizeof from, "%s/profiles/%s", old_dir, games[i]);
        snprintf(to, sizeof to, "%s/profiles/%s", new_dir, games[i]);
        snprintf(part, sizeof part, "%s.partial", to);
        if (!SDL_GetPathInfo(from, &info) || info.type != SDL_PATHTYPE_DIRECTORY
            || SDL_GetPathInfo(to, NULL)) {
            continue;
        }
        snprintf(note, sizeof note, "%s/profiles", new_dir);
        (void)SDL_CreateDirectory(note);
        /* (a .partial from a copy that stopped is copied over again: each file is written whole) */
        if (copy_tree(from, part) != 0 || !SDL_RenamePath(part, to)) {
            host_say("eidos: the profile in %s could not be copied to %s: %s; it is used from where it is\n",
                    from, to, SDL_GetError());
            continue;
        }
        host_say("eidos: the profile in %s was copied to %s\n", from, to);
        copied = 1;
    }
    if (copied) {
        FILE *f;

        snprintf(note, sizeof note, "%s/profiles/MOVED.txt", old_dir);
        if ((f = fopen(note, "w")) != NULL) {
            fprintf(f, "These profiles were copied to %s/profiles and are no longer read.\n"
                       "The game plays from there now. This copy is kept in case anything went wrong.\n", new_dir);
            fclose(f);
        }
    }
}
#endif /* !__SWITCH__ */

/* The game's arguments on a phone: its data in the app's own folder
 * (SDL_GetPrefPath: Android's internal files, iOS's sandbox) and its
 * profiles in the player's folder (public_user_dir; the app's own folder
 * when there is none),
 *
 *   <folder>/extract/            the extracted game data (docs/installer.md)
 *   <player's folder>/profiles/  Black and White: settings, saves and mods
 *   <folder>/profile/            the one profile of before the two: copied once, left there
 *
 * and the one-screen layout in the game's window.  Without game data the
 * first-run window asks for the ROM through the system's file list
 * (host/pick_mobile.c) and extracts it there.  Lines of <folder>/args.txt are added after these, and <folder>/env.txt's
 * NAME=value lines set the environment (the EIDOS_* switches), since
 * neither system gives an app a command line.  The program's messages go
 * to <folder>/stderr.txt (to the console with EIDOS_MOBILE_CONSOLE set,
 * as `xcrun simctl launch --console` can). */
static char **mobile_args(int *argc)
{
    static char *argv[64];
    static char data[1024], prof[1024], file[1024], line[1024];
    const char *pref = SDL_GetPrefPath("eidos", "eidos");
    int n = 0;
    FILE *f;

    if (pref == NULL) {
        pref = "./";
    }
    snprintf(file, sizeof file, "%sstderr.txt", pref);
    if (getenv("EIDOS_MOBILE_CONSOLE") == NULL) {
        /* The output descriptors themselves, which the game's writes go to:
         * an app started by a tool (xcrun devicectl) has them on a pipe no
         * one reads, and a full pipe stopped the game in its next message.
         * The file, or nowhere.  The last run's file is kept beside it as
         * stderr.last.txt: a player whose game stopped opens the app again
         * before anyone asks for the file, and its last lines say why. */
        int fd;

        snprintf(line, sizeof line, "%sstderr.last.txt", pref);
        (void)rename(file, line);
        fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644);

        if (fd < 0) {
            fd = open("/dev/null", O_WRONLY);
        }
        if (fd >= 0) {
            fflush(stdout);
            fflush(stderr);
            dup2(fd, 1);
            dup2(fd, 2);
            if (fd > 2) {
                close(fd);
            }
        }
        setvbuf(stderr, NULL, _IONBF, 0);
    }
    /* The app's own folder is the eidos home (extract/, extract-white/, config.txt).  The user folder
     * (profiles/Black and profiles/White) is the player's folder (public_user_dir), where the profiles of the
     * app's own folder are copied once (migrate_profiles), or the app's own folder when there is none.  Before
     * the two profiles everything was in profile/: those saves, mods and settings are copied into their game's
     * profile once and left where they are (install/profiles.h). */
    snprintf(data, sizeof data, "%s", pref);
    if (data[0] != '\0' && data[strlen(data) - 1] == '/' && strlen(data) > 1) {
        data[strlen(data) - 1] = '\0';
    }
    snprintf(prof, sizeof prof, "%sprofile", pref);
    setenv("EIDOS_HOME", data, 1);
    {
#if defined(__SWITCH__)
        const char *user = NULL;
#else
        const char *user = public_user_dir();

        if (user != NULL && strcmp(user, data) != 0) {
            migrate_profiles(data, user);
            host_say("eidos: profiles in %s/profiles\n", user);
        } else
#endif
        {
            user = data;
#if defined(__ANDROID__)
            host_say("eidos: no access to the shared Documents folder: profiles in %s/profiles\n", data);
#endif
        }
        setenv("EIDOS_USER_DIR", user, 1);
    }
    setenv("EIDOS_OLD_PROFILE", prof, 1);
    /* the game data is the app folder's: a development build's own data
     * folder (a path of the machine it was built on) is never used here */
    setenv("EIDOS_NO_BUILT_DATA", "1", 1);
    argv[n++] = "eidos";
    argv[n++] = "--no-window";
    argv[n++] = "--layout";
    argv[n++] = "one";
    argv[n++] = "--window";
    argv[n++] = "--standalone";    /* no launcher here: the game's own mod manager */
    /* A phone draws with OpenGL ES and is played by touch: the hints show the DS's own button
     * letters (a connected pad still shows its own).  Android's curved
     * screens also get a margin of 2% a side inside the safe area. */
    setenv("EIDOS_TOUCH_DEVICE", "1", 1);
    /* the 3D renderer's choices for OpenGL ES (engine/platform/plat_gl3d.c) */
#if !defined(__SWITCH__)    /* the Switch tries desktop OpenGL first (host/sdl.c) */
    setenv("EIDOS_GL_ES", "1", 1);
#endif
#if defined(__ANDROID__)
    setenv("EIDOS_EDGE_MARGIN", "2", 1);
#endif
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
    /* a phone: the on-screen controller's button on the hint bar (engine/ui/touchpad.c) */
    setenv("EIDOS_PHONE", "1", 1);
#endif
#if defined(__SWITCH__)
    /* the first-run screen names the ROM's folder (host/pick_switch.c) */
    setenv("EIDOS_CONSOLE", "Switch", 1);
    setenv("EIDOS_ROM_FOLDER", "sdmc:/switch/eidos/", 1);
    /* SDL2 opens a 1920x1080 window even in handheld mode, and a 3D target of
     * that size drops to 12-24 fps on the title's 3D scenes; a 720-row cap
     * measured 33-58 fps (handheld). env.txt can still override it. */
    setenv("EIDOS_3D_ROWS", "720", 1);
    /* A battle on the real map stayed at 15-26 fps at 720 rows; 480 rows without
     * anti-aliasing measured 33-55 (docs/consoles.md). env.txt can still override
     * both (EIDOS_3D_ROWS=0 lifts the other scenes' cap only). */
    setenv("EIDOS_BACKDROP_ROWS", "480", 1);
    setenv("EIDOS_BACKDROP_AA", "0", 1);
    /* The sun's shadows take the field to 20 fps on the console's GPU, and the
     * game's own keep it at 30: they are the default (engine/platform/settings.c). */
    setenv("EIDOS_LIGHT_SHADOWS", "1", 1);
#if defined(__SWITCH2__)
    /* other default settings there (engine/platform/settings.c) */
    setenv("EIDOS_SWITCH2", "1", 1);
#endif
#endif
    snprintf(file, sizeof file, "%senv.txt", pref);
    if ((f = fopen(file, "r")) != NULL) {
        while (fgets(line, sizeof line, f) != NULL) {
            char *eq = strchr(line, '=');

            line[strcspn(line, "\r\n")] = 0;
            if (eq != NULL && line[0] != '#') {
                *eq = 0;
                setenv(line, eq + 1, 1);
            }
        }
        fclose(f);
    }
    snprintf(file, sizeof file, "%sargs.txt", pref);
    if ((f = fopen(file, "r")) != NULL) {
        while (n < 63 && fgets(line, sizeof line, f) != NULL) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '@' && line[1] == '/') {
                /* "@/x": x in the app's folder, whose path a tool
                 * outside the phone cannot know */
                char *p = SDL_malloc(strlen(pref) + strlen(line));

                if (p != NULL) {
                    strcpy(p, pref);
                    strcat(p, line + 2);
                    argv[n++] = p;
                }
            } else if (line[0] != 0 && line[0] != '#') {
                argv[n++] = SDL_strdup(line);
            }
        }
        fclose(f);
    }
    argv[n] = NULL;
    *argc = n;
    {
        /* a profile folder named in args.txt (tests, tools/bench.py's
         * runs) is made by the app, as its own one is */
        int i;

        for (i = 1; i + 1 < n; i++) {
            if (strcmp(argv[i], "--profile-dir") == 0) {
                /* one level at a time: iOS refuses the walk up its
                 * sandbox's parents that a whole-path create makes */
                snprintf(line, sizeof line, "%s/saves", argv[i + 1]);
                if (!SDL_CreateDirectory(argv[i + 1]) || !SDL_CreateDirectory(line)) {
                    host_say("eidos: cannot make %s: %s\n", line, SDL_GetError());
                }
            }
        }
    }
    /* a phone plays landscape only; an iPad turns both ways (the
     * one-screen layout fits a tall window, ios/Info.plist.in) */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#if defined(__APPLE__)
    host_ios_view_setup();
    if (host_ios_is_pad()) {
        SDL_SetHint(SDL_HINT_ORIENTATIONS,
                    "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown");
    }
#endif
    return argv;
}
#endif

static int host_run(int argc, char **argv);

#if defined(__ANDROID__)
/* The game runs on a thread of its own whose stack holds every fiber's
 * (host/fiber.c says why). */
static int g_run_argc, g_run_rc;
static char **g_run_argv;

static void *game_thread(void *p)
{
    (void)p;
    /* Attached to the Java VM before any fiber has a stack: attaching
     * releases the pages of the thread's stack below where it runs, which
     * would empty the fibers' first frames. */
    SDL_GetAndroidJNIEnv();
    g_run_rc = host_run(g_run_argc, g_run_argv);
    return NULL;
}

static int run_on_fiber_stack(int argc, char **argv)
{
    size_t size = host_fiber_region_size();
    void *region = mmap(NULL, size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    pthread_attr_t attr;
    pthread_t t;

    if (region == MAP_FAILED) {
        host_say("eidos: no room for the fibers' stacks\n");
        return 1;
    }
    host_fiber_region(region);
    g_run_argc = argc;
    g_run_argv = argv;
    pthread_attr_init(&attr);
    pthread_attr_setstack(&attr, region, size);
    if (pthread_create(&t, &attr, game_thread, NULL) != 0) {
        host_say("eidos: no game thread\n");
        return 1;
    }
    pthread_join(t, NULL);
    return g_run_rc;
}
#endif

#if defined(_WIN32)
/* A laptop with two graphics chips: the drivers look for these exports and
 * run the program on the fast one (NVIDIA Optimus, AMD PowerXpress).  With
 * OpenGL nothing else asks for it. */
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#endif

int main(int argc, char **argv)
{
    host_stderr_seen = bw_crash_log_line;     /* for a crash's report (sdk/crash_log.h) */
#if defined(HOST_MOBILE)
    (void)argc;
    (void)argv;
    argv = mobile_args(&argc);
#endif
#if defined(__ANDROID__)
    return run_on_fiber_stack(argc, argv);
#else
    return host_run(argc, argv);
#endif
}

/*
 * The modules.  A program with both has Black and White in "game" and
 * Black 2 and White 2 in "bw2" (host/CMakeLists.txt, EIDOS_WASM_MODULE_BW2);
 * a program with one has that one, whatever it plays.
 *
 * Which one starts: the first.  A start that turns out to be for a game of
 * the other one (its ROM, the game played last, a data folder) says so
 * with game_next before anything of the game runs (engine/boot/start.c),
 * and so does the title menu's VERSION flag (engine/boot/profile.c).  The
 * module then ends as at the end of any run: its saves are written, its
 * sound, graphics and pads closed.  Its exit comes back here instead of
 * ending the program, everything the host kept for it is let go, and the
 * other module starts on a memory of its own.
 */
typedef struct HostGames {
    const HostModule *mod;
    u32 first, last;                /* install.h's BW_GAME_* */
} HostGames;

extern const HostModule host_module_game;
#if defined(HOST_TWO_MODULES)
extern const HostModule host_module_bw2;
#endif

static const HostGames g_games[] = {
#if defined(HOST_TWO_MODULES)
    { &host_module_game, 1, 2 },
    { &host_module_bw2, 3, 4 },
#else
    { &host_module_game, 1, 0 },    /* (nothing to go on with) */
#endif
};

const HostModule *g_mod;
int g_host_moving;
uint64_t host_first_picture;
static const HostModule *g_next_mod;
static u32 g_given;                 /* game_given's answer to the module that runs */
static u32 g_next_given;
static jmp_buf g_home;

/* sdk/wasm_host.h: the module's game ends here and `game` comes next. */
u32 w2c_eidos_game_next(struct w2c_eidos *e, u32 game, u32 menu)
{
    size_t i;

    (void)e;
    for (i = 0; i < sizeof g_games / sizeof g_games[0]; i++) {
        if (game >= g_games[i].first && game <= g_games[i].last && g_games[i].mod != g_mod) {
            g_next_mod = g_games[i].mod;
            g_next_given = game | (menu != 0 ? 0x100u : 0u);
            g_host_moving = 1;
            return 1;
        }
    }
    return 0;
}

u32 w2c_eidos_game_given(struct w2c_eidos *e)
{
    (void)e;
    return g_given;
}

void host_leave(void)
{
    host_fibers_home();
}

void host_left(void)
{
    longjmp(g_home, 1);
}

/* The module's memory and its main; 0 when it ran (and returned). */
static int module_run(void)
{
    g_mod->instantiate(&g_game);
#if defined(HOST_MEMORY_BUDGET_MB) && HOST_MEMORY_BUDGET_MB > 0
    {
        /* A console's fixed budget.  With explicit bounds checks
         * (EIDOS_HOST_BOUNDS_CHECKS) the memory is a heap block that a grow
         * may move, and the SDL surfaces made from module pixels
         * (host/sdl.c) must not move; with the Switch's guard pages
         * (host/switch/vmem.c) the heap blocks behind it are mapped once.
         * Either way it is grown to its whole budget here, before anything
         * points into it, so it never grows again (the module's malloc
         * fails past the budget). */
#if defined(__SWITCH__)
        const unsigned budget = host_memory_budget_mb();    /* host/switch/vmem.c */
#else
        const unsigned budget = HOST_MEMORY_BUDGET_MB;
#endif
        uint64_t want = (uint64_t)budget * 1024u * 1024u / 65536u;
#if defined(__SWITCH__)
        const uint64_t first = g_game.w2c_memory.pages;
#endif

        if (want > g_game.w2c_memory.pages &&
            wasm_rt_grow_memory(&g_game.w2c_memory, want - g_game.w2c_memory.pages) == (uint64_t)-1) {
            host_say("eidos: the module's memory cannot have %u MiB\n", budget);
            return 1;
        }
        g_game.w2c_memory.max_pages = g_game.w2c_memory.pages;
#if defined(__SWITCH__)
        /* The memory is there and stays where it is (host/switch/vmem.c): it
         * counts as its first size again, and the module's malloc grows into
         * the rest as on the desktop.  At its maximum from the start, each
         * grow failed, and the heap was the 256 MiB the module is linked
         * with: the real map of a large outdoor zone was not built. */
        if (first < g_game.w2c_memory.pages) {
            g_game.w2c_memory.pages = first;
            g_game.w2c_memory.size = first * 65536u;
        }
#endif
    }
#endif
    /* a trap ends the program in host_trap (host/CMakeLists.txt) */
    g_mod->start(&g_game);
    return 0;
}

/* Everything of the module that ended, and the next one in its place. */
static void module_leave(void)
{
    const Uint64 t = SDL_GetTicks();

    host_par_leave();
    host_fibers_leave();
    host_net_leave();
    host_sdl_gpu_leave();
    host_gl_leave();
    host_sdl_leave();
    host_wasi_leave();
    g_mod->release(&g_game);
    memset(&g_game, 0, sizeof g_game);
    g_mod = g_next_mod;
    g_given = g_next_given;
    g_host_moving = 0;
    host_say("eidos: the other game starts (the one before took %u ms to close)\n", (unsigned)(SDL_GetTicks() - t));
    host_first_picture = t;
}

/* (setjmp's own way out on Windows walks the stack's unwind tables, which a
 * plain jump back down one stack does not need) */
#if defined(_WIN32) && defined(__MINGW32__) && defined(__x86_64__)
#define HOME_SET() _setjmp(g_home, NULL)
#else
#define HOME_SET() setjmp(g_home)
#endif

static int host_run(int argc, char **argv)
{
#if defined(_WIN32)
    if (getenv("EIDOS_HOST_STALL") != NULL) {
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                        &g_main_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
        CreateThread(NULL, 0, stall_watch,
                     (LPVOID)(uintptr_t)atoi(getenv("EIDOS_HOST_STALL")), 0, NULL);
    }
#endif
#if defined(_WIN32)
    SetUnhandledExceptionFilter(host_fault);
#endif
    g_heap = SDL_CreateMutex();
    wasm_rt_init();
    host_wasi_init();
    host_fibers_init();
    g_wasi.argc = argc;
    g_wasi.argv = argv;
    g_mod = g_games[0].mod;
    for (;;) {
        if (HOME_SET() == 0) {
            const int rc = module_run();

            if (!g_host_moving) {
                if (rc == 0) {
                    g_mod->release(&g_game);
                    wasm_rt_free();
                }
                return rc;
            }
        }
        module_leave();
    }
}
