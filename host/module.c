/*
 * host/module.c -- one of the program's game modules, as host/ calls it
 * (host/module.h).  Compiled once for each module, with
 *
 *   HOST_MODULE         wasm2c's name of it (game, bw2)
 *   HOST_MODULE_HEADER  its generated header ("game.h", "bw2.h")
 *
 * wasm2c gives every module's functions and instance a name of their own.
 * The instance itself has the same members in the same places for all of
 * them (the three import modules, the stack pointer, the memory, the
 * function table), so the host keeps one HostInst and hands it over as the
 * module's own type; the checks below hold that to the generated header.
 */

#include "host.h"

#include HOST_MODULE_HEADER

#define PASTE3(a, b, c) a##b##c
#define NAME3(a, b, c) PASTE3(a, b, c)
#define INST NAME3(w2c_, HOST_MODULE, )
#define FN(name) NAME3(w2c_, HOST_MODULE, _##name)

_Static_assert(sizeof(HostInst) == sizeof(INST)
               && offsetof(HostInst, w2c_0x5F_stack_pointer) == offsetof(INST, w2c_0x5F_stack_pointer)
               && offsetof(HostInst, w2c_memory) == offsetof(INST, w2c_memory)
               && offsetof(HostInst, w2c_T0) == offsetof(INST, w2c_T0)
               && offsetof(HostInst, eidos) == offsetof(INST, w2c_eidos_instance)
               && offsetof(HostInst, env) == offsetof(INST, w2c_env_instance)
               && offsetof(HostInst, wasi) == offsetof(INST, w2c_wasi__snapshot__preview1_instance),
               "a module's instance is not laid out as host.h's HostInst (another wasm2c?)");

static void instantiate(HostInst *i)
{
    NAME3(wasm2c_, HOST_MODULE, _instantiate)((INST *)i, &g_eidos, &g_env, &g_wasi);
}

static void release(HostInst *i) { NAME3(wasm2c_, HOST_MODULE, _free)((INST *)i); }
static void start(HostInst *i) { FN(0x5Fstart)((INST *)i); }
static u32 mem_alloc(HostInst *i, u32 n) { return FN(0x5F_wrap_malloc)((INST *)i, n); }
static void mem_free(HostInst *i, u32 a) { FN(0x5F_wrap_free)((INST *)i, a); }
static void fiber_main(HostInst *i, u32 id) { FN(bw_fiber_main)((INST *)i, id); }
static u32 code_index(HostInst *i, u32 x) { return FN(bw_code_index)((INST *)i, x); }

static void par_task(HostInst *i, u32 fn, u32 ctx, u32 index)
{
    FN(bw_par_task)((INST *)i, fn, ctx, index);
}

const HostModule NAME3(host_module_, HOST_MODULE, ) = {
    instantiate, release, start, mem_alloc, mem_free, fiber_main, code_index, par_task
};
