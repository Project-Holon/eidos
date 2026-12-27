/*
 * sdk/plat_crash.c -- a host crash reported on stderr (sdk/plat_crash.h).
 *
 * Win32: an unhandled-exception filter.  It prints the exception code, for
 * an access violation the data address and whether it was a read or a write,
 * then the faulting instruction and the frame-pointer chain's return
 * addresses, each as the executable's preferred address (ImageBase +
 * offset, what addr2line and the map file use) whatever ASLR did.
 *
 * POSIX: a SA_SIGINFO handler for SIGSEGV, SIGBUS, SIGILL and SIGFPE that
 * prints the signal and the faulting address.  The interrupted context's
 * registers are machine-specific there, so no frame walk.
 *
 * Both exit with status 3 and never return into the faulting code.
 */

#if !defined(_WIN32) && !defined(__wasm__) && !defined(__vita__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L   /* sigaction, siginfo_t */
#endif

#include "plat_crash.h"

static void (*bw_crash_context_fn)(void);

void bw_plat_crash_context(void (*fn)(void))
{
    bw_crash_context_fn = fn;
}

void bw_plat_crash_context_run(void)
{
    if (bw_crash_context_fn != 0) {
        bw_crash_context_fn();
    }
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crash_log.h"

#if defined(__wasm__)
#include "wasm_host.h"
#endif

void bw_plat_crash_folder(const char *dir, const char *about)
{
#if defined(__wasm__)
    bw_host_crash_folder(dir, about);
#else
    bw_crash_log_folder(dir, about);
#endif
}

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>

#include <stdint.h>

static int bw_crash_readable(uintptr_t addr, size_t len)
{
    MEMORY_BASIC_INFORMATION mbi;

    if (addr == 0 || VirtualQuery((LPCVOID)addr, &mbi, sizeof mbi) == 0) {
        return 0;
    }
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
        return 0;
    }
    return addr + len <= (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
}

/* An address inside the executable as its preferred address, else as is. */
static void bw_crash_print_addr(const char *what, uintptr_t addr)
{
    uintptr_t base = (uintptr_t)GetModuleHandleA(NULL);
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + (uintptr_t)dos->e_lfanew);
    uintptr_t size = nt->OptionalHeader.SizeOfImage;

    if (addr >= base && addr < base + size) {
        bw_crash_log_say("  %-6s 0x%08llX  (exe+0x%llX)\n", what,
                (unsigned long long)((uintptr_t)nt->OptionalHeader.ImageBase + (addr - base)),
                (unsigned long long)(addr - base));
    } else if (addr >= 0x02000000u && addr < 0x08000000u) {
        /* The DS's own address range (identity-mapped in an ILP32 boot):
         * as a pc, a DS code address the data held that nothing relocated
         * to a host function. */
        bw_crash_log_say("  %-6s 0x%08llX  (a DS address)\n", what,
                (unsigned long long)addr);
    } else {
        /* In a library (the system's, the graphics driver's, SDL's): its
         * name and the offset in it, since a library's address changes
         * from one run to the next. */
        HMODULE mod = NULL;
        char path[MAX_PATH];
        const char *name = path, *s;

        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)addr, &mod)
            && mod != NULL && GetModuleFileNameA(mod, path, (DWORD)sizeof path) != 0) {
            path[sizeof path - 1] = '\0';
            for (s = path; *s != '\0'; s++) {
                if (*s == '\\' || *s == '/') {
                    name = s + 1;
                }
            }
            bw_crash_log_say("  %-6s 0x%08llX  (%s+0x%llX)\n", what, (unsigned long long)addr, name,
                    (unsigned long long)(addr - (uintptr_t)mod));
        } else {
            bw_crash_log_say("  %-6s 0x%08llX  (outside the executable)\n", what,
                    (unsigned long long)addr);
        }
    }
}

/* The frame pointer and the pc of a captured context. */
static void bw_crash_context(const CONTEXT *c, uintptr_t *pc, uintptr_t *fp)
{
#if defined(_M_IX86) || defined(__i386__)
    *pc = (uintptr_t)c->Eip;
    *fp = (uintptr_t)c->Ebp;
#elif defined(_M_X64) || defined(__x86_64__)
    *pc = (uintptr_t)c->Rip;
    *fp = (uintptr_t)c->Rbp;
#elif defined(_M_ARM64) || defined(__aarch64__)
    *pc = (uintptr_t)c->Pc;
    *fp = (uintptr_t)c->Fp;
#else
    (void)c;
    *pc = 0;
    *fp = 0;
#endif
}

/* The return addresses of the frame-pointer chain from `fp`. */
static void bw_crash_walk(uintptr_t fp)
{
    int i;

    for (i = 0; i < 48 && bw_crash_readable(fp, 2 * sizeof(uintptr_t)); i++) {
        const uintptr_t *frame = (const uintptr_t *)fp;
        bw_crash_print_addr("called", frame[1]);
        if (frame[0] <= fp) {
            break;
        }
        fp = frame[0];
    }
}

static LONG WINAPI bw_crash_filter(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *er = ep->ExceptionRecord;
    uintptr_t pc;
    uintptr_t fp;

    bw_crash_context(ep->ContextRecord, &pc, &fp);
    pc = (uintptr_t)er->ExceptionAddress;

    {
        /* (a double-clicked run has no console: the profile's crashes/
         * holds the report too, sdk/crash_log.h) */
        char what[160];
        int n = snprintf(what, sizeof what, "CRASH: exception 0x%08lX", (unsigned long)er->ExceptionCode);

        if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2 && n > 0) {
            snprintf(what + n, sizeof what - (size_t)n, ", %s of host address 0x%08llX",
                     er->ExceptionInformation[0] == 1 ? "write" :
                     er->ExceptionInformation[0] == 8 ? "execute" : "read",
                     (unsigned long long)er->ExceptionInformation[1]);
        }
        fprintf(stderr, "%s\n", what);
        (void)bw_crash_log_begin(what);
    }
    bw_plat_crash_context_run();
    bw_crash_print_addr("pc", pc);
    bw_crash_walk(fp);
    bw_crash_log_end();
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_EXECUTE_HANDLER;
}

static int bw_crash_on;
static BwCodeResolver bw_code_resolver;

/* The DS address space eidos maps at the same host addresses (sdk/dsmem.h):
 * an execute fault inside it is a call to a DS code address. */
#define BW_DS_CODE_LO 0x01FF8000u
#define BW_DS_CODE_HI 0x02800000u

static LONG WINAPI bw_ds_call_handler(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *er = ep->ExceptionRecord;
    uintptr_t at;
    const char *name = NULL;
    void *fn;
    static unsigned int reported[256];
    static unsigned int nreported;
    unsigned int i;

    if (bw_code_resolver == NULL || er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION
            || er->NumberParameters < 2 || er->ExceptionInformation[0] != 8) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    at = (uintptr_t)er->ExceptionInformation[1];
    if (at < BW_DS_CODE_LO || at >= BW_DS_CODE_HI) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    fn = bw_code_resolver((unsigned int)at, &name);
    if (fn == NULL) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    for (i = 0; i < nreported && reported[i] != (unsigned int)at; i++) {
    }
    if (i == nreported && nreported < 256) {
        reported[nreported++] = (unsigned int)at;
        fprintf(stderr, "ds call: 0x%08X -> %s\n", (unsigned int)at, name ? name : "?");
#if defined(_M_IX86) || defined(__i386__)
        /* who called: the call just pushed its return address, so [esp]
         * names the call site (the map file then names its function); a
         * system without this redirect (the Vita) needs that pointer
         * relocated where it is stored (docs/consoles.md) */
        if (bw_crash_readable((uintptr_t)ep->ContextRecord->Esp, sizeof(uintptr_t))) {
            bw_crash_print_addr("from", *(const uintptr_t *)(uintptr_t)ep->ContextRecord->Esp);
        }
#endif
    }
#if defined(_M_X64) || defined(__x86_64__)
    ep->ContextRecord->Rip = (DWORD64)(uintptr_t)fn;
#elif defined(_M_IX86) || defined(__i386__)
    ep->ContextRecord->Eip = (DWORD)(uintptr_t)fn;
#else
    return EXCEPTION_CONTINUE_SEARCH;
#endif
    return EXCEPTION_CONTINUE_EXECUTION;
}

void bw_plat_crash_code_resolver(BwCodeResolver resolve)
{
    static int added;

    bw_code_resolver = resolve;
    if (resolve != NULL && !added) {
        AddVectoredExceptionHandler(1, bw_ds_call_handler);
        added = 1;
    }
}

void bw_plat_console_open(void)
{
    if (GetConsoleWindow() != NULL) {
        return;                         /* started from a terminal */
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS) && !AllocConsole()) {
        return;
    }
    (void)freopen("CONOUT$", "w", stdout);
    (void)freopen("CONOUT$", "w", stderr);
}

void bw_plat_crash_install(void)
{
    /* Room for the report on a stack overflow, which otherwise kills the
     * process before the filter can run (the stack is gone). */
    ULONG guarantee = 64 * 1024;

    SetThreadStackGuarantee(&guarantee);
    SetUnhandledExceptionFilter(bw_crash_filter);
    bw_crash_on = 1;
}

int bw_plat_crash_installed(void)
{
    return bw_crash_on;
}

/* Every other thread of the process: suspended, its pc and frame chain. */
static void bw_crash_dump_threads(void)
{
    DWORD self = GetCurrentThreadId();
    DWORD pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;

    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te)) {
        do {
            HANDLE h;
            CONTEXT c;
            uintptr_t pc;
            uintptr_t fp;

            if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) {
                continue;
            }
            h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT
                           | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
            if (h == NULL) {
                continue;
            }
            if (SuspendThread(h) != (DWORD)-1) {
                memset(&c, 0, sizeof c);
                c.ContextFlags = CONTEXT_FULL;
                if (GetThreadContext(h, &c)) {
                    bw_crash_context(&c, &pc, &fp);
                    bw_crash_log_say("thread %lu:\n", (unsigned long)te.th32ThreadID);
                    bw_crash_print_addr("pc", pc);
                    bw_crash_walk(fp);
                }
            }
            CloseHandle(h);
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    fflush(stderr);
}

typedef struct BwWatchdog {
    unsigned seconds;
    unsigned long long (*progress)(void);
} BwWatchdog;

static BwWatchdog g_watchdog;

static DWORD WINAPI bw_watchdog_main(LPVOID arg)
{
    unsigned long long last = g_watchdog.progress();
    unsigned still = 0;

    (void)arg;
    while (still < g_watchdog.seconds) {
        unsigned long long now;

        Sleep(1000);
        now = g_watchdog.progress();
        if (now != last) {
            last = now;
            still = 0;
        } else {
            still++;
        }
    }
    {
        char what[96];

        snprintf(what, sizeof what, "WATCHDOG: no progress for %u s (at %llu)", g_watchdog.seconds, last);
        fprintf(stderr, "%s\n", what);
        (void)bw_crash_log_begin(what);
    }
    bw_plat_crash_context_run();
    bw_crash_dump_threads();
    bw_crash_log_end();
    TerminateProcess(GetCurrentProcess(), 3);
    return 0;
}

void bw_plat_watchdog(unsigned seconds, unsigned long long (*progress)(void))
{
    HANDLE h;

    g_watchdog.seconds = seconds;
    g_watchdog.progress = progress;
    h = CreateThread(NULL, 0, bw_watchdog_main, NULL, 0, NULL);
    if (h != NULL) {
        CloseHandle(h);
    }
}

/* The sampling profiler (plat_crash.h). */
static FILE *g_sample_out;

static DWORD WINAPI bw_sampler_main(LPVOID arg)
{
    DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    HANDLE th[64];
    DWORD tid[64];
    int nth = 0, k, tick = 0;

    (void)arg;
    fprintf(g_sample_out, "base %p\n", (void *)GetModuleHandleA(NULL));
    for (;;) {
        if (tick++ % 500 == 0) {
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            THREADENTRY32 te;

            for (k = 0; k < nth; k++) {
                CloseHandle(th[k]);
            }
            nth = 0;
            te.dwSize = sizeof te;
            if (snap != INVALID_HANDLE_VALUE && Thread32First(snap, &te)) {
                do {
                    if (te.th32OwnerProcessID == pid && te.th32ThreadID != self && nth < 64) {
                        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT
                                              | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
                        if (h != NULL) {
                            tid[nth] = te.th32ThreadID;
                            th[nth++] = h;
                        }
                    }
                } while (Thread32Next(snap, &te));
            }
            if (snap != INVALID_HANDLE_VALUE) {
                CloseHandle(snap);
            }
        }
        for (k = 0; k < nth; k++) {
            CONTEXT c;
            uintptr_t pc, fp;
            int d;

            if (SuspendThread(th[k]) == (DWORD)-1) {
                continue;
            }
            memset(&c, 0, sizeof c);
            c.ContextFlags = CONTEXT_FULL;
            if (GetThreadContext(th[k], &c)) {
                bw_crash_context(&c, &pc, &fp);
                fprintf(g_sample_out, "%lu %lx", (unsigned long)tid[k], (unsigned long)pc);
                for (d = 0; d < 12 && fp != 0; d++) {
                    uintptr_t fr[2];
                    SIZE_T got = 0;

                    if (!ReadProcessMemory(GetCurrentProcess(), (void *)fp, fr, sizeof fr, &got)
                        || got != sizeof fr || fr[0] <= fp) {
                        break;
                    }
                    fprintf(g_sample_out, " %lx", (unsigned long)fr[1]);
                    fp = fr[0];
                }
                fputc('\n', g_sample_out);
            }
            ResumeThread(th[k]);
        }
        Sleep(1);
    }
    return 0;
}

static void bw_sampler_flush(void)
{
    if (g_sample_out != NULL) {
        fflush(g_sample_out);
    }
}

void bw_plat_sampler_start(void)
{
    const char *path = getenv("EIDOS_SAMPLE");
    HANDLE h;

    if (path == NULL || g_sample_out != NULL) {
        return;
    }
    g_sample_out = fopen(path, "w");
    if (g_sample_out == NULL) {
        return;
    }
    setvbuf(g_sample_out, NULL, _IOFBF, 1 << 20);
    atexit(bw_sampler_flush);
    h = CreateThread(NULL, 0, bw_sampler_main, NULL, 0, NULL);
    if (h != NULL) {
        SetThreadPriority(h, THREAD_PRIORITY_TIME_CRITICAL);
        CloseHandle(h);
    }
}

void bw_plat_backtrace(void)
{
    void *frames[48];
    USHORT n = CaptureStackBackTrace(1, 48, frames, NULL);
    USHORT i;

    for (i = 0; i < n; i++) {
        bw_crash_print_addr("called", (uintptr_t)frames[i]);
    }
    fflush(stderr);
}

#elif defined(__wasm__)

#include <stdint.h>

#include "wasm_host.h"

/* The wasm32 build: a fault is a trap, which the host program reports
 * (host/main.c), and there is no second thread for a watchdog. */

int bw_plat_crash_installed(void)
{
    return 0;
}

void bw_plat_backtrace(void)
{
}

void bw_plat_watchdog(unsigned seconds, unsigned long long (*progress)(void))
{
    (void)seconds;
    (void)progress;
}

void bw_plat_sampler_start(void)
{
}

void bw_plat_console_open(void)
{
    bw_host_console_open();
}

void bw_plat_crash_install(void)
{
}

static BwCodeResolver bw_code_resolver;

void bw_plat_crash_code_resolver(BwCodeResolver resolve)
{
    bw_code_resolver = resolve;
}

/* A call to a DS code address, the wasm32 way: a function pointer is a
 * table index, and the host program sends every indirect call whose index
 * lies in the DS address space here first (host/CMakeLists.txt).  The
 * answer is the index of the function the build compiled for it, or the
 * address back when there is none (the call then traps, as before).  The
 * first call through each address is reported once, as on Win32. */
__attribute__((export_name("bw_code_index")))
unsigned int bw_code_index(unsigned int at)
{
    static unsigned int reported[256];
    static unsigned int nreported;
    const char *name = NULL;
    void *fn;
    unsigned int i;

    if (bw_code_resolver == NULL) {
        return at;
    }
    fn = bw_code_resolver(at, &name);
    if (fn == NULL) {
        return at;
    }
    for (i = 0; i < nreported && reported[i] != at; i++) {
    }
    if (i == nreported && nreported < 256) {
        reported[nreported++] = at;
        fprintf(stderr, "ds call: 0x%08X -> %s\n", at, name ? name : "?");
    }
    return (unsigned int)(uintptr_t)fn;
}

#elif defined(__vita__)

/* The Vita: no signals reach an application, so no crash report (the
 * system's own crash dump stands), no watchdog and no sampler.
 *
 * A call to a DS code address is caught as on Win32, through kubridge (the
 * kernel plugin Vita ports use for this; Vita3K has it too): the jump to
 * the address faults in the prefetch, and the handler sends it on to the
 * function the build compiled for it.  Such an address reaches a call when
 * a table in one overlay names a function of another overlay that was not
 * loaded yet, and the game copied the pointer before it was (a process's
 * init, a field gimmick's callbacks): overlays share their addresses, so
 * only the call itself can say which function it means. */

#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <kubridge.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/vshbridge.h>

#include "vita_step.h"

static BwCodeResolver bw_code_resolver;
static KuKernelExceptionHandler g_old_prefetch;
static KuKernelExceptionHandler g_old_dabort;

/* (newlib hides it from a strict C99 build) */
extern int fileno(FILE *f);

void bw_vita_step(const char *fmt, ...)
{
    char line[256];
    const unsigned ms = (unsigned)(sceKernelGetProcessTimeWide() / 1000u);
    int n = snprintf(line, sizeof line, "eidos: start %u.%03u: ", ms / 1000u, ms % 1000u);
    va_list ap;

    va_start(ap, fmt);
    (void)vsnprintf(line + n, sizeof line - (size_t)n, fmt, ap);
    va_end(ap);
    fprintf(stderr, "%s\n", line);
    (void)fsync(fileno(stderr));        /* (on the card, not in the system's cache) */
}

/* A fault that is no access or call at a DS address.  kubridge gives NULL
 * as the handler before ours when there was none, and it runs the faulting
 * instruction again when ours returns: returning alone made such a fault
 * run for ever, a frozen console with no report.  The handler is taken out
 * first, so the instruction faults once more and the system ends the
 * program and writes its crash dump (psp2core).  One line says where, in
 * code addresses of this build's eidos_boot.elf ("start" is its _start),
 * written without the C library's printing, which may be what faulted. */
static void vita_fault_unhandled(KuKernelExceptionContext *ctx, SceUInt32 type, KuKernelExceptionHandler old,
                                 const char *what)
{
    extern char _start[];
    static const char *const label[5] = { " address ", " pc ", " lr ", " status ", " start " };
    unsigned int v[5];
    char line[160];
    size_t n = 0;
    int i, q;

    if (old != NULL) {
        old(ctx);
        return;
    }
    v[0] = ctx->FAR;
    v[1] = ctx->pc;
    v[2] = ctx->lr;
    v[3] = ctx->FSR;
    v[4] = (unsigned int)(uintptr_t)_start;
    for (; *what != 0; what++) {
        line[n++] = *what;
    }
    for (i = 0; i < 5; i++) {
        const char *s;

        for (s = label[i]; *s != 0; s++) {
            line[n++] = *s;
        }
        for (q = 28; q >= 0; q -= 4) {
            line[n++] = "0123456789abcdef"[(v[i] >> q) & 15u];
        }
    }
    line[n++] = '\n';
    (void)write(fileno(stderr), line, n);
    (void)fsync(fileno(stderr));
    kuKernelReleaseExceptionHandler(type);
}

/* ------------------------------------------------------------------ */
/* Loads and stores at DS addresses (layer 2, docs/consoles.md)        */
/* ------------------------------------------------------------------ */

/*
 * The DS memory lives in movable host blocks on the Vita, and every DS
 * address lies in the kernel's half of the address space (below
 * 0x40000000), so a load or store through one the build did not translate
 * (a pointer from one overlay into another that the listing does not
 * annotate, a register address made at run time) faults.  The data-abort
 * handler does that access on bw_ds_ptr's byte and goes on after the
 * instruction.  It decodes the forms GCC emits for Thumb-2 code (VitaSDK
 * builds Thumb): the 16-bit and 32-bit single loads and stores of every
 * size, LDRD/STRD and LDM/STM.  Anything else keeps the old handler, so the
 * system's crash dump takes it.  Each site is reported once, so a frequent
 * one can be translated at build time instead (an exception per access is
 * slow).
 */

#include "dsmem.h"

static int ds_range(u32 a)
{
    return a >= 0x01FF8000u && a < 0x08000000u;
}

static int ds_load(u32 a, int size, int sign, u32 *out)
{
    u8 *p = (u8 *)bw_ds_try_ptr(a);

    if (p == NULL) {
        return 0;
    }
    switch (size) {
    case 1: *out = sign ? (u32)(s32)(s8)p[0] : p[0]; break;
    case 2: { u16 v; memcpy(&v, p, 2); *out = sign ? (u32)(s32)(s16)v : v; break; }
    default: memcpy(out, p, 4); break;
    }
    return 1;
}

static int ds_store(u32 a, int size, u32 v)
{
    u8 *p = (u8 *)bw_ds_try_ptr(a);

    if (p == NULL) {
        return 0;
    }
    switch (size) {
    case 1: p[0] = (u8)v; break;
    case 2: { u16 h = (u16)v; memcpy(p, &h, 2); break; }
    default: memcpy(p, &v, 4); break;
    }
    return 1;
}

/* One load or store of `size` bytes at `a` with register `t`. */
static int ds_access(SceUInt32 *r, int load, int size, int sign, u32 a, int t)
{
    u32 v;

    if (!ds_range(a)) {
        return 0;
    }
    if (load) {
        if (!ds_load(a, size, sign, &v)) {
            return 0;
        }
        r[t] = v;
        return 1;
    }
    return ds_store(a, size, r[t]);
}

/* LDM/STM of `list` from `base`, ascending. */
static int ds_multiple(SceUInt32 *r, int load, u32 base, u32 list)
{
    int i;

    for (i = 0; i < 16; i++) {
        if (list & (1u << i)) {
            if (!ds_access(r, load, 4, 0, base, i)) {
                return 0;
            }
            base += 4;
        }
    }
    return 1;
}

static int popcount16(u32 x)
{
    int n = 0;

    for (x &= 0xFFFFu; x != 0; x &= x - 1u) {
        n++;
    }
    return n;
}

/* The Thumb instruction at r[15]; 1 when it was done (pc not moved yet). */
static int ds_thumb(SceUInt32 *r, int *len)
{
    const u16 *ip = (const u16 *)(uintptr_t)r[15];
    u32 h1 = ip[0], h2;

    if ((h1 >> 11) < 0x1Du) {                   /* 16-bit */
        int rt = (int)(h1 & 7u), rn = (int)((h1 >> 3) & 7u);

        *len = 2;
        if ((h1 >> 12) == 0x5u) {               /* LDR/STR (register) */
            static const signed char size[8] = { 4, 2, 1, 1, 4, 2, 1, 2 };
            static const signed char load[8] = { 0, 0, 0, 1, 1, 1, 1, 1 };
            static const signed char sign[8] = { 0, 0, 0, 1, 0, 0, 0, 1 };
            int op = (int)((h1 >> 9) & 7u), rm = (int)((h1 >> 6) & 7u);

            return ds_access(r, load[op], size[op], sign[op], r[rn] + r[rm], rt);
        }
        if ((h1 >> 13) == 0x3u) {               /* LDR/STR(B) (immediate) */
            int byte = (h1 >> 12) & 1u, load = (h1 >> 11) & 1u;
            u32 imm = (h1 >> 6) & 0x1Fu;

            return ds_access(r, load, byte ? 1 : 4, 0, r[rn] + (byte ? imm : imm * 4u), rt);
        }
        if ((h1 >> 12) == 0x8u) {               /* LDRH/STRH (immediate) */
            return ds_access(r, (h1 >> 11) & 1u, 2, 0, r[rn] + ((h1 >> 6) & 0x1Fu) * 2u, rt);
        }
        if ((h1 >> 12) == 0xCu) {               /* LDM/STM */
            int base = (int)((h1 >> 8) & 7u), load = (h1 >> 11) & 1u;
            u32 list = h1 & 0xFFu;

            if (!ds_multiple(r, load, r[base], list)) {
                return 0;
            }
            if (!load || !(list & (1u << base))) {
                r[base] += 4u * (u32)popcount16(list);
            }
            return 1;
        }
        return 0;
    }
    h2 = ip[1];
    *len = 4;
    if ((h1 & 0xFE00u) == 0xF800u) {            /* single load/store */
        int sign = (h1 >> 8) & 1u, imm12 = (h1 >> 7) & 1u, sz = (int)((h1 >> 5) & 3u);
        int load = (h1 >> 4) & 1u, rn = (int)(h1 & 0xFu), rt = (int)((h2 >> 12) & 0xFu);
        int size = sz == 0 ? 1 : sz == 1 ? 2 : 4;
        u32 a;

        if (sz == 3 || rn == 15 || rt == 15) {
            return 0;                           /* literal, PLD: not ours */
        }
        if (imm12) {
            return ds_access(r, load, size, sign, r[rn] + (h2 & 0xFFFu), rt);
        }
        if (h2 & 0x800u) {                      /* imm8: P U W */
            int p = (h2 >> 10) & 1u, u = (h2 >> 9) & 1u, w = (h2 >> 8) & 1u;
            u32 off = h2 & 0xFFu, next = u ? r[rn] + off : r[rn] - off;

            a = p ? next : r[rn];
            if (!ds_access(r, load, size, sign, a, rt)) {
                return 0;
            }
            if (w && !(load && rt == rn)) {
                r[rn] = next;
            }
            return 1;
        }
        if ((h2 & 0xFC0u) == 0) {               /* register, LSL #imm2 */
            a = r[rn] + (r[h2 & 0xFu] << ((h2 >> 4) & 3u));
            return ds_access(r, load, size, sign, a, rt);
        }
        return 0;
    }
    if ((h1 & 0xFE40u) == 0xE840u) {            /* LDRD/STRD (immediate) */
        int p = (h1 >> 8) & 1u, u = (h1 >> 7) & 1u, w = (h1 >> 5) & 1u, load = (h1 >> 4) & 1u;
        int rn = (int)(h1 & 0xFu), rt = (int)((h2 >> 12) & 0xFu), rt2 = (int)((h2 >> 8) & 0xFu);
        u32 off = (h2 & 0xFFu) * 4u, next = u ? r[rn] + off : r[rn] - off;
        u32 a = p ? next : r[rn];

        if (rn == 15 || !ds_access(r, load, 4, 0, a, rt) ||
            !ds_access(r, load, 4, 0, a + 4u, rt2)) {
            return 0;
        }
        if (w) {
            r[rn] = next;
        }
        return 1;
    }
    if ((h1 & 0xFE40u) == 0xE800u && ((h1 >> 7) & 3u) != 0 && ((h1 >> 7) & 3u) != 3) {
        int db = ((h1 >> 7) & 3u) == 2, w = (h1 >> 5) & 1u, load = (h1 >> 4) & 1u;
        int rn = (int)(h1 & 0xFu);
        u32 n = 4u * (u32)popcount16(h2), start = db ? r[rn] - n : r[rn];

        if (!ds_multiple(r, load, start, h2)) {  /* LDM/STM (IA, DB) */
            return 0;
        }
        if (w && !(load && (h2 & (1u << rn)))) {
            r[rn] = db ? r[rn] - n : r[rn] + n;
        }
        return 1;
    }
    return 0;
}

/* Past one instruction of an IT block: the ITSTATE in the saved PSR. */
static SceUInt32 it_advance(SceUInt32 psr)
{
    u32 it = ((psr >> 25) & 3u) | ((psr >> 8) & 0xFCu);

    if (it == 0) {
        return psr;
    }
    it = (it & 7u) == 0 ? 0 : ((it & 0xE0u) | ((it << 1) & 0x1Fu));
    psr &= ~((3u << 25) | (0x3Fu << 10));
    return psr | ((it & 3u) << 25) | ((it >> 2) << 10);
}

static void bw_ds_access_handler(KuKernelExceptionContext *ctx)
{
    static unsigned int reported[256];
    static unsigned int nreported;
    SceUInt32 *r = &ctx->r0;                    /* r0..r12, sp, lr, pc in order */
    int len = 0;
    unsigned int i;

    if (ds_range(ctx->FAR) && (ctx->SPSR & 0x20u) && ds_thumb(r, &len)) {
        for (i = 0; i < nreported && reported[i] != ctx->pc; i++) {
        }
        if (i == nreported && nreported < 256) {
            reported[nreported++] = ctx->pc;
            fprintf(stderr, "ds access: 0x%08X at pc 0x%08X\n", (unsigned int)ctx->FAR,
                    (unsigned int)ctx->pc);
        }
        ctx->pc += (SceUInt32)len;
        ctx->SPSR = it_advance(ctx->SPSR);
        return;
    }
    vita_fault_unhandled(ctx, KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT, g_old_dabort, "eidos: vita: crash: data abort,");
}

static void bw_ds_call_handler(KuKernelExceptionContext *ctx)
{
    static unsigned int reported[256];
    static unsigned int nreported;
    const char *name = NULL;
    unsigned int at = ctx->pc;
    void *fn = NULL;
    unsigned int i;

    if (bw_code_resolver != NULL && at >= 0x01FF8000u && at < 0x02800000u) {
        /* a Thumb target ran with T set: the DS stored it with bit 0 */
        if (ctx->SPSR & 0x20u) {
            fn = bw_code_resolver(at | 1u, &name);
        }
        if (fn == NULL) {
            fn = bw_code_resolver(at, &name);
        }
    }
    if (fn == NULL) {
        vita_fault_unhandled(ctx, KU_KERNEL_EXCEPTION_TYPE_PREFETCH_ABORT, g_old_prefetch,
                             "eidos: vita: crash: prefetch abort,");
        return;
    }
    for (i = 0; i < nreported && reported[i] != at; i++) {
    }
    if (i == nreported && nreported < 256) {
        reported[nreported++] = at;
        fprintf(stderr, "ds call: 0x%08X -> %s (from 0x%08X)\n", at, name ? name : "?",
                (unsigned int)ctx->lr);
    }
    /* the host function, in its own instruction set (bit 0: Thumb) */
    ctx->pc = (SceUInt32)(uintptr_t)fn & ~1u;
    ctx->SPSR = (ctx->SPSR & ~0x20u) | (((SceUInt32)(uintptr_t)fn & 1u) << 5);
}

int bw_plat_crash_installed(void)
{
    return 0;
}

void bw_plat_backtrace(void)
{
}

void bw_plat_watchdog(unsigned seconds, unsigned long long (*progress)(void))
{
    (void)seconds;
    (void)progress;
}

void bw_plat_sampler_start(void)
{
}

void bw_plat_console_open(void)
{
}

void bw_plat_crash_install(void)
{
}

static int g_kubridge = BW_KUBRIDGE_READY;

int bw_vita_kubridge(void)
{
    return g_kubridge;
}

/* There while kubridge is called for the first time.  On a console without
 * the plugin, or with one too old to have the function, that call jumps to
 * address 0 and the system ends the program (a player's crash dumps of
 * 0.3.0), and the system has no call that tells a program beforehand
 * whether a kernel module has a function.  A start that finds the file
 * knows that the start before it ended in the call. */
#define VITA_KUBRIDGE_MARK "ux0:data/eidos/kubridge_check"

/* The size of a file in the log's words. */
static void vita_file_size(const char *path, char *out, size_t size)
{
    SceIoStat st;
    int r;

    memset(&st, 0, sizeof st);
    r = sceIoGetstat(path, &st);
    if (r < 0) {
        snprintf(out, size, "no such file (0x%08X)", (unsigned int)r);
    } else {
        snprintf(out, size, "%llu bytes", (unsigned long long)st.st_size);
    }
}

/* What a taiHEN config says of kubridge, for the log: whether the file is
 * there, each line that names kubridge with the section it stands in, and
 * the size of the file it names.  Nothing else of the file: players share
 * the log. */
static void vita_config_report(const char *path)
{
    static const char word[] = "kubridge";
    char line[256], section[24] = "no section", size[40];
    FILE *f = fopen(path, "r");
    int found = 0;

    if (f == NULL) {
        bw_vita_step("kubridge: %s: not there", path);
        return;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char *s = line + strspn(line, " \t");
        size_t i, k, n = strcspn(s, "\r\n");

        while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t')) {
            n--;
        }
        s[n] = '\0';
        for (i = 0; i < n; i++) {
            s[i] = s[i] >= ' ' && s[i] < 0x7F ? s[i] : '?';
        }
        if (s[0] == '*') {
            snprintf(section, sizeof section, "%.20s", s);
        }
        for (i = 0; i + sizeof word - 1 <= n; i++) {
            for (k = 0; k < sizeof word - 1 && (s[i + k] | 0x20) == word[k]; k++) {
            }
            if (k == sizeof word - 1) {
                found = 1;
                vita_file_size(s, size, sizeof size);
                bw_vita_step("kubridge: %s, %s: \"%.80s\": %s", path, section, s, size);
                break;
            }
        }
    }
    (void)fclose(f);
    if (!found) {
        bw_vita_step("kubridge: %s: there, no line names kubridge", path);
    }
}

/* 1 when the mark is on the card. */
static int vita_mark_write(void)
{
    FILE *f = fopen(VITA_KUBRIDGE_MARK, "w");
    int ok;

    if (f == NULL) {
        return 0;
    }
    ok = fputs("eidos is calling kubridge\n", f) >= 0 && fflush(f) == 0;
    (void)fsync(fileno(f));
    return fclose(f) == 0 && ok;
}

static int vita_handler_add(SceUInt32 type, KuKernelExceptionHandler fn, KuKernelExceptionHandler *old,
                            const char *what)
{
    int r;

    bw_vita_step("kubridge: the %s handler", what);
    r = kuKernelRegisterExceptionHandler(type, fn, old, NULL);
    bw_vita_step("kubridge: %s (0x%08X)", r >= 0 ? "accepted" : "refused", (unsigned int)r);
    return r >= 0;
}

void bw_plat_crash_code_resolver(BwCodeResolver resolve)
{
    static int tried;

    bw_code_resolver = resolve;
    if (resolve != NULL && !tried) {
        SceUInt32 work[2] = { 0, 0 };
        FILE *f;
        int id;

        tried = 1;
        /* (taiHEN reads the first of the two that is there, when the console starts) */
        vita_config_report("ux0:tai/config.txt");
        vita_config_report("ur0:tai/config.txt");
        bw_vita_step("kubridge: is it loaded");
        id = _vshKernelSearchModuleByName("kubridge", work);
        bw_vita_step("kubridge: %s (0x%08X)", id >= 0 ? "loaded" : "not in the module list", (unsigned int)id);
        /* (the list only chooses the message's words: Vita3K has the functions without the module) */
        if ((f = fopen(VITA_KUBRIDGE_MARK, "r")) != NULL) {
            (void)fclose(f);
            (void)remove(VITA_KUBRIDGE_MARK);       /* (the next start tries again) */
            bw_vita_step("kubridge: the last start ended in the call, so it is not called now");
            g_kubridge = id >= 0 ? BW_KUBRIDGE_OLD : BW_KUBRIDGE_MISSING;
            return;
        }
        if (!vita_mark_write()) {
            bw_vita_step("kubridge: the mark file cannot be written");
        }
        bw_vita_step("calling kubridge");
        if (!vita_handler_add(KU_KERNEL_EXCEPTION_TYPE_PREFETCH_ABORT, bw_ds_call_handler, &g_old_prefetch,
                              "prefetch abort")
            || !vita_handler_add(KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT, bw_ds_access_handler, &g_old_dabort,
                                 "data abort")) {
            g_kubridge = BW_KUBRIDGE_REFUSED;
        }
        (void)remove(VITA_KUBRIDGE_MARK);
    }
}

#else /* POSIX */

#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void bw_crash_handler(int sig, siginfo_t *si, void *uc)
{
    (void)uc;
    /* fprintf is not async-signal-safe; the process is ending anyway and the
     * report is the point. */
    {
        char what[128];

        snprintf(what, sizeof what, "CRASH: signal %d (%s) at address %p", sig,
                 sig == SIGSEGV ? "SIGSEGV" : sig == SIGBUS ? "SIGBUS" :
                 sig == SIGILL ? "SIGILL" : "SIGFPE", si ? si->si_addr : NULL);
        fprintf(stderr, "%s\n", what);
        (void)bw_crash_log_begin(what);
    }
    bw_plat_crash_context_run();
    bw_crash_log_end();
    _exit(3);
}

static int bw_crash_on;

int bw_plat_crash_installed(void)
{
    return bw_crash_on;
}

/* No portable way to walk the stack here; the panic message stands alone. */
void bw_plat_backtrace(void)
{
}

typedef struct BwWatchdog {
    unsigned seconds;
    unsigned long long (*progress)(void);
} BwWatchdog;

static BwWatchdog g_watchdog;

static void *bw_watchdog_main(void *arg)
{
    unsigned long long last = g_watchdog.progress();
    unsigned still = 0;

    (void)arg;
    while (still < g_watchdog.seconds) {
        struct timespec ts;
        unsigned long long now;

        ts.tv_sec = 1;
        ts.tv_nsec = 0;
        nanosleep(&ts, NULL);
        now = g_watchdog.progress();
        if (now != last) {
            last = now;
            still = 0;
        } else {
            still++;
        }
    }
    {
        char what[96];

        snprintf(what, sizeof what, "WATCHDOG: no progress for %u s (at %llu)", g_watchdog.seconds, last);
        fprintf(stderr, "%s\n", what);
        (void)bw_crash_log_begin(what);
    }
    bw_plat_crash_context_run();
    bw_crash_log_end();
    _exit(3);
    return NULL;
}

void bw_plat_watchdog(unsigned seconds, unsigned long long (*progress)(void))
{
    pthread_t t;

    g_watchdog.seconds = seconds;
    g_watchdog.progress = progress;
    if (pthread_create(&t, NULL, bw_watchdog_main, NULL) == 0) {
        pthread_detach(t);
    }
}

void bw_plat_sampler_start(void)
{
}

void bw_plat_console_open(void)
{
}

void bw_plat_crash_install(void)
{
    static const int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
    struct sigaction sa;
    size_t i;

    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = bw_crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof sigs / sizeof sigs[0]; i++) {
        sigaction(sigs[i], &sa, NULL);
    }
    bw_crash_on = 1;
}

void bw_plat_crash_code_resolver(BwCodeResolver resolve)
{
    (void)resolve;               /* Win32 only (sdk/plat_crash.h) */
}

#endif
