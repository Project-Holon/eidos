/*
 * host/host.h -- the native program that runs eidos's wasm32 build.
 *
 * The game, the port and the engine are one WebAssembly module (the wasm32
 * configuration, docs/lp64.md), translated to C by wasm2c.  A program has
 * one module or two: "game" plays Black and White, "bw2" Black 2 and
 * White 2 (host/module.c).  One of them runs at a time; when the player
 * goes to a game of the other one, the first ends and the second starts in
 * the same process and the same window (host/main.c, "The modules").  This
 * program is the 64-bit side: it instantiates the module, and answers its
 * imports:
 *
 *   wasi_snapshot_preview1   files, the clock, the environment, the
 *                            arguments (host/wasi.c)
 *   eidos                    fibers, sleeping (host/fiber.c) and the rest of
 *                            sdk/wasm_host.h
 *   env                      SDL3 and OpenGL (host/sdl.c, gl_imports.c)
 *
 * The module's memory is its own 32-bit address space; an address the
 * module hands over is an offset into it (host_ptr).
 */

#ifndef EIDOS_HOST_H
#define EIDOS_HOST_H

#include <stddef.h>
#include <stdint.h>

#include "wasm-rt.h"

/* The import modules' instances: wasm2c passes them to every import. */
struct w2c_wasi__snapshot__preview1 {
    int argc;
    char **argv;
};

struct w2c_eidos {
    int unused;
};

/* "env": what the module's own code calls by name and nobody in it defines:
 * SDL3 (host/sdl.c), OpenGL (gl_imports.c, tools/wasm_gl_imports.py) and a
 * few C library calls WASI does not cover (host/main.c). */
struct w2c_env {
    int unused;
};

/* The modules' generated headers, for the prototypes of the imports this
 * program answers (one of a module's own functions is called only by
 * host/module.c). */
#include "game.h"
#if defined(HOST_TWO_MODULES)
#include "bw2.h"
#endif

/* A module's instance, with wasm2c's own member names (host/module.c holds
 * it to the generated headers). */
typedef struct HostInst {
    struct w2c_eidos *eidos;
    struct w2c_env *env;
    struct w2c_wasi__snapshot__preview1 *wasi;
    u32 w2c_0x5F_stack_pointer;
    wasm_rt_memory_t w2c_memory;
    wasm_rt_funcref_table_t w2c_T0;
} HostInst;

/* What the host calls of a module. */
typedef struct HostModule {
    void (*instantiate)(HostInst *i);
    void (*release)(HostInst *i);
    void (*start)(HostInst *i);                             /* its main */
    u32 (*mem_alloc)(HostInst *i, u32 n);                   /* sdk/wasm_heap.c */
    void (*mem_free)(HostInst *i, u32 a);
    void (*fiber_main)(HostInst *i, u32 id);                /* sdk/plat_thread.c */
    u32 (*code_index)(HostInst *i, u32 x);                  /* sdk/plat_crash.c */
    void (*par_task)(HostInst *i, u32 fn, u32 ctx, u32 index);
} HostModule;

/* The module that runs, and its instance. */
extern const HostModule *g_mod;
extern HostInst g_game;
/* 1 from the moment the module has named the game that comes next and it is
 * the other module's, until that one runs: the window stays (host/sdl.c). */
extern int g_host_moving;
/* When the last module began to leave (SDL_GetTicks), until the next one
 * shows its first picture; 0 else.  For the log. */
extern uint64_t host_first_picture;
extern struct w2c_wasi__snapshot__preview1 g_wasi;
extern struct w2c_eidos g_eidos;
extern struct w2c_env g_env;

/* A module address as a host pointer; NULL when [addr, addr+len) is not
 * inside the module's memory. */
static inline void *host_ptr(uint32_t addr, uint32_t len)
{
    wasm_rt_memory_t *m = &g_game.w2c_memory;

    if ((uint64_t)addr + len > m->size) {
        return NULL;
    }
    return m->data + addr;
}

/* host/par.c: the instance the calling thread runs (a worker's copy, or
 * g_game on the module's own thread). */
HostInst *host_instance(void);

/* A module has ended and the other one comes: what each part of the host
 * kept for it is let go, in this order. */
void host_par_leave(void);          /* the threads that run its code (host/par.c) */
void host_fibers_leave(void);       /* host/fiber.c */
void host_net_leave(void);          /* its sockets (host/net.c) */
void host_wasi_leave(void);         /* its files (host/wasi.c) */
void host_sdl_gpu_leave(void);      /* host/sdl_gpu.c */
void host_gl_leave(void);           /* gl_imports.c */
void host_sdl_leave(void);          /* SDL's objects, but for the window (host/sdl.c) */
/* The module's end, from any of its fibers: back to host/main.c. */
void host_leave(void) __attribute__((noreturn));
/* The rest of the way there, on the first fiber (host/fiber.c). */
void host_left(void) __attribute__((noreturn));
/* The first fiber takes over for good, and calls host_left (host/fiber.c). */
void host_fibers_home(void) __attribute__((noreturn));

/* host/sdl.c: the OpenGL context is OpenGL ES (Android, iOS), which the
 * OpenGL imports translate for (tools/wasm_gl_imports.py). */
extern int host_gl_es;
/* its version as major * 10 + minor (30 for OpenGL ES 3.0) */
extern int host_gl_es_version;
/* Window framebuffer, normally 0. SDL's iOS view and a hidden Windows
 * window without a drawable use their own (host/sdl.c). */
extern unsigned host_gl_window_fbo;

/* The ROM dialog on phones (host/pick_mobile.c), as install/picker.h's
 * bw_pick_rom. */
int host_pick_rom(const char *title, char *out, size_t n);
/* The SAVES window's dialogs on phones and the Switch (host/pick_mobile.c,
 * host/pick_switch.c), as install/picker.h's bw_pick_save. */
int host_pick_save(int what, const char *title, const char *src, const char *name, char *out, size_t n);

#if defined(__APPLE__)
/* host/ios_view.m: the home indicator hidden, its swipe deferred (iOS). */
void host_ios_view_setup(void);
/* host/ios_view.m: whether the device is an iPad (1) or not (0). */
int host_ios_is_pad(void);
#endif

/* host/fiber.c, host/wasi.c */
void host_fibers_init(void);
#if defined(__ANDROID__)
size_t host_fiber_region_size(void);
void host_fiber_region(void *base);
#endif
void host_wasi_init(void);
/* What the module writes to stderr, as it goes, for a crash's report
 * (host/main.c sets it to bw_crash_log_line, sdk/crash_log.h); NULL: none. */
extern void (*host_stderr_seen)(const char *text, size_t n);
/* The host's own message on stderr, kept for a crash's report the same way
 * (host/wasi.c).  Not for traces that come every frame or every read. */
void host_say(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

/* host/main.c: the module's malloc and free under the heap's lock
 * (sdk/wasm_heap.c), for the host's own allocations in module memory. */
uint32_t host_malloc(uint32_t n);
void host_free(uint32_t addr);

/* host/sdl.c: SDL's objects as the small numbers the module holds (one
 * table for SDL and its GPU, host/sdl_gpu.c). */
uint32_t host_handle_of(void *p);
void *host_handle_ptr(uint32_t h);
void host_handle_drop(uint32_t h);

#endif /* EIDOS_HOST_H */
