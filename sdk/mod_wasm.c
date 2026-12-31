/*
 * sdk/mod_wasm.c -- code mods built for WebAssembly (mod_wasm.h,
 * docs/mod-code-wasm.md).
 *
 * The runtime is WAMR's interpreter (tools/fetch_wamr.py, cmake/wamr/).  One
 * runtime serves every mod; each mod is one module instance with its own
 * linear memory and its own 64 KiB stack.  The port grows the module's memory
 * by one page right after instantiation and copies payloads there: the
 * pages the module declared and the pages it grows later stay its own.
 *
 * What crosses the boundary is values, never host pointers
 * (docs/mod-code-wasm.md, "Seams"): an event payload is copied into the
 * module's memory, the handler runs on the copy, and the copy comes back
 * (the event layer applies only the fields an event marks writable).  A
 * game address is a DS address, read and written through the bounds-checked
 * memory imports.
 *
 * A hook on a function of the game (`override`) is an entry of the module's
 * table too.  It gets the function's arguments as numbers and goes inward
 * with `original` (sdk/mod_slot.h, "Hooks that take their arguments as
 * numbers").
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_wasm.h"

#if defined(EIDOS_HAVE_WAMR)

#include "wasm_export.h"

#include "dsmem.h"
#include "armdata.h"
#include "mod_frame.h"
#include "mod_hook_names.h"
#include "mod_slot.h"
#include "mod_state.h"
#include "mod_script_cmd.h"
#include "overlay_image.h"
#include "plat_thread.h"

extern const char *bw_mod_savedata_namespace(void) __attribute__((weak));
/* sdk/mod_hook_names.c: the programs of Black 2 and White 2 have it */
extern int bw_mod_hook_place(unsigned int *region, unsigned int *addr, const char **name, const char **why)
    __attribute__((weak));

/* The stack of one instance, and the pages the port adds to its memory for
 * payload copies.  WAMR's own app heap is not used: WAMR places it at the
 * module's __heap_base, inside the memory the module's allocator owns. */
#define BW_WASM_STACK  (64u * 1024u)
#define BW_WASM_PAGE   65536u
#define BW_WASM_SCRATCH_PAGES 1u

/* The event kinds a handler index is kept for (the ids are below 256). */
#define BW_WASM_KINDS  256u

/* The script handlers one mod may bind. */
#define BW_WASM_SCRIPTS 64u

/* The mods that may hold a frame handler at once. */
#define BW_WASM_FRAME_SLOTS 16u

typedef struct BwWasmScript {
    u32 vm;
    u16 opcode;
    u32 index;
} BwWasmScript;

/* The script commands of its own one mod may bind (sdk/mod_script_cmd.c). */
#define BW_WASM_COMMANDS 64u

typedef struct BwWasmCommand {
    u32 key;
    u32 index;
} BwWasmCommand;

/* One hook of the mod that is running: the innermost first. */
typedef struct BwWasmHook {
    BwModSlotFrame    *frame;
    struct BwWasmHook *outer;
} BwWasmHook;

/* A pointer a hook gets that is no address of the DS (a record on the
 * caller's stack): how much of what lies there the mod may read and write. */
#define BW_WASM_POINTER_ROOM 4096u

typedef struct BwWasmMod {
    char                label[96];
    BwWasmHook         *hook;           /* the hooks that run now, or NULL */
    unsigned long long  hook_thread;    /* ... and on which thread */
    int                 hook_failed;    /* a trap in a hook has been told */
    char                hooks_off[160]; /* the functions it could not hook, by name */
    int                 hook_busy;      /* a call from another thread has been told */
    int                 closing;        /* closed while a hook of it runs: freed after */
    BwWasmCommand       commands[BW_WASM_COMMANDS];
    u32                 command_count;
    u8                 *bytes;          /* the module file: WAMR keeps it */
    wasm_module_t       module;
    wasm_module_inst_t  inst;
    wasm_exec_env_t     env;
    const BwModHost    *host;
    s32                 handler[BW_WASM_KINDS];   /* table index, -1 none */
    BwWasmScript        scripts[BW_WASM_SCRIPTS];
    u32                 script_count;
    s32                 frame_slot;     /* the frame trampoline, -1 none */
    u32                 frame_index;
    u32                 session_index;
    u32                 command_index;
    int                 said_original;  /* `original` outside a hook has been told */
    u32                 save_index;     /* the handler of a received save ... */
    u32                 save_base;      /* ... and the pages it is copied to */
    u32                 save_pages;
    u32                 scratch_base;   /* the port's page: payload copies */
    u32                 scratch_size;
    u32                 scratch_used;
} BwWasmMod;

static int g_runtime_ready;

int bw_mod_wasm_available(void)
{
    return 1;
}

static BwWasmMod *wasm_mod_of(wasm_exec_env_t env)
{
    return env != NULL ? (BwWasmMod *)wasm_runtime_get_user_data(env) : NULL;
}

/* A thread the port runs game code on that has not called into WAMR yet
 * gets WAMR's per-thread setup first. */
static void wasm_thread_ready(void)
{
    if (!wasm_runtime_thread_env_inited()) {
        (void)wasm_runtime_init_thread_env();
    }
}

/* ------------------------------------------------------------------ */
/* Calls into the module                                               */
/* ------------------------------------------------------------------ */

/* Call the function at table `index` with one argument (an address in
 * the module's memory).  The i32 it answers, or -1 when it trapped. */
static s32 wasm_call_index(BwWasmMod *w, u32 index, u32 arg)
{
    uint32_t argv[1];

    wasm_thread_ready();
    argv[0] = arg;
    if (!wasm_runtime_call_indirect(w->env, index, 1, argv)) {
        fprintf(stderr, "eidos: mod %s: %s\n", w->label,
                wasm_runtime_get_exception(w->inst));
        wasm_runtime_clear_exception(w->inst);
        return -1;
    }
    return (s32)argv[0];
}

/* Copy `size` bytes into the port's page, call the handler at `index` on
 * the copy, and copy the bytes back.  The handler's answer, or -1.  The
 * page is a stack: a handler that calls a service that fires an event back
 * into the same mod gets the next copy above its own. */
static s32 wasm_call_on_copy(BwWasmMod *w, u32 index, void *data, u32 size)
{
    u32 need = (size + 7u) & ~7u;
    u32 app;
    void *native;
    s32 rc;

    if (need > w->scratch_size - w->scratch_used) {
        fprintf(stderr, "eidos: mod %s: payloads nested too deep for the "
                "port's page\n", w->label);
        return -1;
    }
    app = w->scratch_base + w->scratch_used;
    native = wasm_runtime_addr_app_to_native(w->inst, app);
    if (native == NULL) {
        return -1;
    }
    memcpy(native, data, size);
    w->scratch_used += need;
    rc = wasm_call_index(w, index, app);
    w->scratch_used -= need;
    /* The memory may have moved if the module grew it. */
    native = wasm_runtime_addr_app_to_native(w->inst, app);
    if (native != NULL) {
        memcpy(data, native, size);
    }
    return rc;
}

/* The handler the event layer runs for every event a wasm mod bound. */
static int wasm_event(void *state, BwEvent *event)
{
    BwWasmMod *w = (BwWasmMod *)state;
    s32 rc;

    if (w == NULL || event == NULL || event->kind >= BW_WASM_KINDS ||
        w->handler[event->kind] < 0) {
        return BW_EVENT_CONTINUE;
    }
    rc = wasm_call_on_copy(w, (u32)w->handler[event->kind], event, event->size);
    return rc == BW_EVENT_REFUSE ? BW_EVENT_REFUSE : BW_EVENT_CONTINUE;
}

/* The handler the script registry runs for a command a wasm mod bound. */
static int wasm_script_of(void *state, BwScriptCommand *cmd, u32 vm)
{
    BwWasmMod *w = (BwWasmMod *)state;
    u32 i;

    if (w == NULL || cmd == NULL) {
        return BW_SCRIPT_CONTINUE;
    }
    for (i = 0; i < w->script_count; i++) {
        if (w->scripts[i].vm == vm && w->scripts[i].opcode == cmd->opcode) {
            s32 rc = wasm_call_on_copy(w, w->scripts[i].index, cmd,
                                       (u32)sizeof(*cmd));

            return rc == BW_SCRIPT_REPLACE ? BW_SCRIPT_REPLACE : BW_SCRIPT_CONTINUE;
        }
    }
    return BW_SCRIPT_CONTINUE;
}

/* (the command does not say its machine, so each machine has its handler) */
static int wasm_script_field(void *state, BwScriptCommand *cmd)
{
    return wasm_script_of(state, cmd, BW_SCRIPT_VM_FIELD);
}

static int wasm_script_battle(void *state, BwScriptCommand *cmd)
{
    return wasm_script_of(state, cmd, BW_SCRIPT_VM_BATTLE);
}

/* The handler the port runs for a script command of the mod's own. */
static int wasm_script_command(void *state, BwScriptCmd *cmd)
{
    BwWasmMod *w = (BwWasmMod *)state;
    u32 i;

    for (i = 0; w != NULL && cmd != NULL && i < w->command_count; i++) {
        if (w->commands[i].key == cmd->key) {
            const s32 rc = wasm_call_on_copy(w, w->commands[i].index, cmd, (u32)sizeof(*cmd));

            return rc == BW_SCRIPT_CMD_YIELD || rc == BW_SCRIPT_CMD_WAIT ? rc : BW_SCRIPT_CMD_DONE;
        }
    }
    return BW_SCRIPT_CMD_DONE;
}

/* services.script_command from a wasm mod: the handler is a table index,
 * kept by the command's key; the namespace is the one in force (the mod's
 * own, the loader sets it around the start). */
static int wasm_bind_script_command(BwWasmMod *w, const char *name, int32_t index, s32 argc)
{
    const char *ns = bw_mod_savedata_namespace != NULL ? bw_mod_savedata_namespace() : NULL;
    u32 key, i;

    if (w == NULL || name == NULL || ns == NULL) {
        return -1;
    }
    key = bw_mod_script_cmd_key(ns, name);
    for (i = 0; i < w->command_count && w->commands[i].key != key; i++) {
    }
    if (i == BW_WASM_COMMANDS) {
        return -1;
    }
    if (bw_mod_script_cmd_bind_as(ns, name, wasm_script_command, w, 1, argc) != 0) {
        return -1;
    }
    w->commands[i].key = key;
    w->commands[i].index = (u32)index;
    if (i == w->command_count) {
        w->command_count++;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The frame handlers: a fixed pool of trampolines                      */
/* ------------------------------------------------------------------ */

static BwWasmMod *g_frame_mod[BW_WASM_FRAME_SLOTS];

static void wasm_frame_run(u32 slot)
{
    BwWasmMod *w = g_frame_mod[slot];
    uint32_t argv[1];

    if (w == NULL) {
        return;
    }
    wasm_thread_ready();
    argv[0] = 0;
    if (!wasm_runtime_call_indirect(w->env, w->frame_index, 0, argv)) {
        fprintf(stderr, "eidos: mod %s: %s\n", w->label,
                wasm_runtime_get_exception(w->inst));
        wasm_runtime_clear_exception(w->inst);
    }
}

#define BW_WASM_FRAME(n) static void wasm_frame_##n(void) { wasm_frame_run(n); }
BW_WASM_FRAME(0) BW_WASM_FRAME(1) BW_WASM_FRAME(2) BW_WASM_FRAME(3)
BW_WASM_FRAME(4) BW_WASM_FRAME(5) BW_WASM_FRAME(6) BW_WASM_FRAME(7)
BW_WASM_FRAME(8) BW_WASM_FRAME(9) BW_WASM_FRAME(10) BW_WASM_FRAME(11)
BW_WASM_FRAME(12) BW_WASM_FRAME(13) BW_WASM_FRAME(14) BW_WASM_FRAME(15)
#undef BW_WASM_FRAME

static const BwFrameHandler g_frame_fn[BW_WASM_FRAME_SLOTS] = {
    wasm_frame_0, wasm_frame_1, wasm_frame_2, wasm_frame_3,
    wasm_frame_4, wasm_frame_5, wasm_frame_6, wasm_frame_7,
    wasm_frame_8, wasm_frame_9, wasm_frame_10, wasm_frame_11,
    wasm_frame_12, wasm_frame_13, wasm_frame_14, wasm_frame_15
};

/* services.on_frame from a wasm mod: one trampoline per mod. */
static void wasm_bind_on_frame(BwWasmMod *w, int32_t index)
{
    u32 i;

    if (w == NULL || w->host == NULL || w->host->services == NULL ||
        w->host->services->on_frame == NULL) {
        return;
    }
    if (w->frame_slot < 0) {
        for (i = 0; i < BW_WASM_FRAME_SLOTS; i++) {
            if (g_frame_mod[i] == NULL) {
                g_frame_mod[i] = w;
                w->frame_slot = (s32)i;
                break;
            }
        }
        if (w->frame_slot < 0) {
            fprintf(stderr, "eidos: mod %s: too many wasm mods hold a frame "
                    "handler\n", w->label);
            return;
        }
    }
    w->frame_index = (u32)index;
    w->host->services->on_frame(g_frame_fn[w->frame_slot]);
}

/* ------------------------------------------------------------------ */
/* The session and command handlers: the same kind of pool              */
/* ------------------------------------------------------------------ */

/* Call the function at table `index` with `argc` i32 arguments, `bytes`
 * copied into the port's page first (its address goes in argv[ptr_arg]). */
static void wasm_call_with_bytes(BwWasmMod *w, u32 index, uint32_t *argv,
                                 u32 argc, u32 ptr_arg, const void *bytes,
                                 u32 size)
{
    u32 need = (size + 8u) & ~7u;      /* one byte more: a text's NUL */
    u32 app = 0;

    if (size > 0 || bytes != NULL) {
        void *native;

        if (need > w->scratch_size - w->scratch_used) {
            fprintf(stderr, "eidos: mod %s: %u bytes do not fit the port's "
                    "page\n", w->label, (unsigned)size);
            return;
        }
        app = w->scratch_base + w->scratch_used;
        native = wasm_runtime_addr_app_to_native(w->inst, app);
        if (native == NULL) {
            return;
        }
        if (size > 0) {
            memcpy(native, bytes, size);
        }
        ((u8 *)native)[size] = 0;
        w->scratch_used += need;
    }
    argv[ptr_arg] = app;
    wasm_thread_ready();
    if (!wasm_runtime_call_indirect(w->env, index, argc, argv)) {
        fprintf(stderr, "eidos: mod %s: %s\n", w->label,
                wasm_runtime_get_exception(w->inst));
        wasm_runtime_clear_exception(w->inst);
    }
    if (app != 0) {
        w->scratch_used -= need;
    }
}

static BwWasmMod *g_session_mod[BW_WASM_FRAME_SLOTS];
static BwWasmMod *g_command_mod[BW_WASM_FRAME_SLOTS];
static BwWasmMod *g_save_mod[BW_WASM_FRAME_SLOTS];

/* A save another player sent: (peer, bytes, size) for the module.  A save is
 * larger than the port's page, so the first one gets pages of its own above
 * the module's memory, and the next ones the same. */
static void wasm_save_run(u32 slot, u32 peer, const void *buf, u32 size)
{
    BwWasmMod *w = g_save_mod[slot];
    const u32 pages = size / BW_WASM_PAGE + 1u;
    uint32_t argv[3];
    void *native;

    if (w == NULL) {
        return;
    }
    if (w->save_pages < pages) {
        wasm_memory_inst_t mem = wasm_runtime_get_default_memory(w->inst);
        const uint64_t have = wasm_memory_get_cur_page_count(mem);

        if (have + pages > wasm_memory_get_max_page_count(mem) || !wasm_runtime_enlarge_memory(w->inst, pages)) {
            fprintf(stderr, "eidos: mod %s: its memory cannot grow by the %u pages of a received save\n", w->label,
                    (unsigned)pages);
            return;
        }
        w->save_base = (u32)(have * BW_WASM_PAGE);
        w->save_pages = pages;
    }
    native = wasm_runtime_addr_app_to_native(w->inst, w->save_base);
    if (native == NULL) {
        return;
    }
    memcpy(native, buf, size);
    argv[0] = peer;
    argv[1] = w->save_base;
    argv[2] = size;
    wasm_thread_ready();
    if (!wasm_runtime_call_indirect(w->env, w->save_index, 3, argv)) {
        fprintf(stderr, "eidos: mod %s: %s\n", w->label, wasm_runtime_get_exception(w->inst));
        wasm_runtime_clear_exception(w->inst);
    }
}

/* A session event: (peer, kind, bytes, size) for the module. */
static void wasm_session_run(u32 slot, u32 peer, int kind, const void *buf,
                             u32 size)
{
    BwWasmMod *w = g_session_mod[slot];
    uint32_t argv[4];

    if (w == NULL) {
        return;
    }
    argv[0] = peer;
    argv[1] = (uint32_t)kind;
    argv[3] = size;
    wasm_call_with_bytes(w, w->session_index, argv, 4, 2, buf, size);
}

/* A command line: (text, length) for the module; the text ends in a NUL. */
static void wasm_command_run(u32 slot, const char *line)
{
    BwWasmMod *w = g_command_mod[slot];
    uint32_t argv[2];
    u32 len = line != NULL ? (u32)strlen(line) : 0u;

    if (w == NULL) {
        return;
    }
    argv[1] = len;
    wasm_call_with_bytes(w, w->command_index, argv, 2, 0,
                         line != NULL ? line : "", len);
}

#define BW_WASM_SESSION(n) \
    static void wasm_session_##n(u32 peer, int kind, const void *buf, u32 size) \
    { wasm_session_run(n, peer, kind, buf, size); } \
    static void wasm_command_##n(const char *line) { wasm_command_run(n, line); } \
    static void wasm_save_##n(u32 peer, const void *buf, u32 size) { wasm_save_run(n, peer, buf, size); }
BW_WASM_SESSION(0) BW_WASM_SESSION(1) BW_WASM_SESSION(2) BW_WASM_SESSION(3)
BW_WASM_SESSION(4) BW_WASM_SESSION(5) BW_WASM_SESSION(6) BW_WASM_SESSION(7)
BW_WASM_SESSION(8) BW_WASM_SESSION(9) BW_WASM_SESSION(10) BW_WASM_SESSION(11)
BW_WASM_SESSION(12) BW_WASM_SESSION(13) BW_WASM_SESSION(14) BW_WASM_SESSION(15)
#undef BW_WASM_SESSION

static const BwSessionHandler g_session_fn[BW_WASM_FRAME_SLOTS] = {
    wasm_session_0, wasm_session_1, wasm_session_2, wasm_session_3,
    wasm_session_4, wasm_session_5, wasm_session_6, wasm_session_7,
    wasm_session_8, wasm_session_9, wasm_session_10, wasm_session_11,
    wasm_session_12, wasm_session_13, wasm_session_14, wasm_session_15
};

static const BwCommandHandler g_command_fn[BW_WASM_FRAME_SLOTS] = {
    wasm_command_0, wasm_command_1, wasm_command_2, wasm_command_3,
    wasm_command_4, wasm_command_5, wasm_command_6, wasm_command_7,
    wasm_command_8, wasm_command_9, wasm_command_10, wasm_command_11,
    wasm_command_12, wasm_command_13, wasm_command_14, wasm_command_15
};

static const BwSaveHandler g_save_fn[BW_WASM_FRAME_SLOTS] = {
    wasm_save_0, wasm_save_1, wasm_save_2, wasm_save_3,
    wasm_save_4, wasm_save_5, wasm_save_6, wasm_save_7,
    wasm_save_8, wasm_save_9, wasm_save_10, wasm_save_11,
    wasm_save_12, wasm_save_13, wasm_save_14, wasm_save_15
};

/* A slot of `pool` for `w`: the one it holds, or a free one; -1 when the
 * pool is full. */
static s32 pool_slot(BwWasmMod **pool, BwWasmMod *w)
{
    u32 i;

    for (i = 0; i < BW_WASM_FRAME_SLOTS; i++) {
        if (pool[i] == w) {
            return (s32)i;
        }
    }
    for (i = 0; i < BW_WASM_FRAME_SLOTS; i++) {
        if (pool[i] == NULL) {
            pool[i] = w;
            return (s32)i;
        }
    }
    return -1;
}

/* services.on_session from a wasm mod.  The handler is the module's table
 * entry (peer, kind, bytes, size); the bytes are a copy in the port's page. */
static void wasm_bind_on_session(BwWasmMod *w, int32_t index)
{
    s32 slot;

    if (w == NULL || w->host == NULL || w->host->services == NULL ||
        w->host->services->on_session == NULL) {
        return;
    }
    slot = pool_slot(g_session_mod, w);
    if (slot < 0) {
        fprintf(stderr, "eidos: mod %s: too many wasm mods hold a session "
                "handler\n", w->label);
        return;
    }
    w->session_index = (u32)index;
    w->host->services->on_session(g_session_fn[slot]);
}

/* services.on_command from a wasm mod.  The handler is the module's table
 * entry (text, length); the text is a copy in the port's page, NUL-ended. */
static void wasm_bind_on_command(BwWasmMod *w, int32_t index)
{
    s32 slot;

    if (w == NULL || w->host == NULL || w->host->services == NULL ||
        w->host->services->on_command == NULL) {
        return;
    }
    slot = pool_slot(g_command_mod, w);
    if (slot < 0) {
        fprintf(stderr, "eidos: mod %s: too many wasm mods hold a command "
                "handler\n", w->label);
        return;
    }
    w->command_index = (u32)index;
    w->host->services->on_command(g_command_fn[slot]);
}

static void wasm_bind_on_save_received(BwWasmMod *w, int32_t index)
{
    s32 slot;

    if (w == NULL || w->host == NULL || w->host->services == NULL ||
        w->host->services->on_save_received == NULL) {
        return;
    }
    slot = pool_slot(g_save_mod, w);
    if (slot < 0) {
        fprintf(stderr, "eidos: mod %s: too many wasm mods hold a save "
                "handler\n", w->label);
        return;
    }
    w->save_index = (u32)index;
    w->host->services->on_save_received(g_save_fn[slot]);
}

/* ------------------------------------------------------------------ */
/* The core imports (sdk/api/v5/core.json)                              */
/* ------------------------------------------------------------------ */

static void (*g_log_tap)(const char *label, const char *text, int len);

static void wc_log(wasm_exec_env_t env, const char *text, int32_t len)
{
    BwWasmMod *w = wasm_mod_of(env);

    fprintf(stderr, "mod %s: %.*s\n", w != NULL ? w->label : "?", (int)len, text);
    if (g_log_tap != NULL) {
        g_log_tap(w != NULL ? w->label : "?", text, (int)len);
    }
}

static int32_t wc_on(wasm_exec_env_t env, int32_t kind, int32_t index)
{
    BwWasmMod *w = wasm_mod_of(env);

    if (w == NULL || w->host == NULL || w->host->on == NULL ||
        kind <= 0 || (u32)kind >= BW_WASM_KINDS) {
        return -1;
    }
    w->handler[kind] = index;
    return w->host->on((u32)kind, wasm_event);
}

static int32_t wc_script(wasm_exec_env_t env, int32_t vm, int32_t opcode,
                         int32_t index)
{
    BwWasmMod *w = wasm_mod_of(env);
    BwWasmScript *s;

    if (w == NULL || w->host == NULL || w->host->script == NULL ||
        w->script_count >= BW_WASM_SCRIPTS) {
        return -1;
    }
    s = &w->scripts[w->script_count];
    s->vm = (u32)vm;
    s->opcode = (u16)opcode;
    s->index = (u32)index;
    if (w->host->script((u32)vm, (u16)opcode,
                        vm == BW_SCRIPT_VM_BATTLE ? wasm_script_battle : wasm_script_field) != 0) {
        return -1;
    }
    w->script_count++;
    return 0;
}

/* ------------------------------------------------------------------ */
/* The hooks on functions of the game                                  */
/* ------------------------------------------------------------------ */

static void wasm_free(BwWasmMod *w);

/* Runs a hook of the module (mod_slot.h, BwModSlotRun). */
static int wasm_run_hook(BwModSlotFrame *frame, long long *out)
{
    BwWasmMod *w = (BwWasmMod *)frame->state;
    const unsigned long long self = bw_thread_self_id();
    BwWasmHook here, *h;
    uint32_t argv[BW_MOD_SLOT_WORDS_MAX + 2u] = { 0 };
    int ok;

    if (w == NULL || w->env == NULL || w->closing) {
        return BW_MOD_SLOT_SKIPPED;
    }
    /* The module has one stack.  A call that comes on another thread while a
     * hook runs would break it, so the game's function runs alone then. */
    if (w->hook != NULL && w->hook_thread != self) {
        if (!w->hook_busy) {
            w->hook_busy = 1;
            fprintf(stderr, "eidos: mod %s: a hooked function was called on another thread while a hook runs: that call "
                    "goes on without the hook (told once)\n", w->label);
        }
        return BW_MOD_SLOT_SKIPPED;
    }
    /* What the hook itself does may call the function it hooks (a state call
     * reads the save).  That call is not the game's: it goes to the next link.
     * A call the function makes to itself is the game's, and comes here. */
    for (h = w->hook; h != NULL; h = h->outer) {
        if (h->frame->slot == frame->slot && h->frame->inward == 0) {
            return BW_MOD_SLOT_SKIPPED;
        }
    }
    here.frame = frame;
    here.outer = w->hook;
    w->hook = &here;
    w->hook_thread = self;
    memcpy(argv, frame->words, frame->count * sizeof argv[0]);
    wasm_thread_ready();
    ok = wasm_runtime_call_indirect(w->env, frame->index, frame->count, argv);
    if (!ok) {
        if (!w->hook_failed) {
            w->hook_failed = 1;
            fprintf(stderr, "eidos: mod %s: a hook stopped: %s.  The game goes on with its own function (told once)\n",
                    w->label, wasm_runtime_get_exception(w->inst));
        }
        wasm_runtime_clear_exception(w->inst);
    }
    w->hook = here.outer;
    /* (a hook of a 64-bit result has it in two words: hook_fits saw to it) */
    *out = frame->sig[0] == 'l' ? (long long)(argv[0] | (unsigned long long)argv[1] << 32)
           : frame->sig[0] == 'v' ? 0 : (long long)(s32)argv[0];
    if (w->closing && w->hook == NULL) {
        wasm_free(w);
    }
    return ok ? BW_MOD_SLOT_RAN : BW_MOD_SLOT_FAILED;
}

/* Whether the table entry `index` takes the function's words and gives its
 * result.  0, or -1 with the reason in `why`. */
static int hook_fits(BwWasmMod *w, u32 index, const char *sig, char *why, size_t size)
{
    wasm_table_inst_t table;
    wasm_function_inst_t fn = NULL;
    wasm_valkind_t kinds[BW_MOD_SLOT_WORDS_MAX + 1u];
    u32 n, i, cells = 0, want = 0;
    const char *k;

    if (!wasm_runtime_get_export_table_inst(w->inst, "__indirect_function_table", &table)) {
        return 0;       /* (a table under another name cannot be asked: a call that does not fit stops) */
    }
    if (index < table.cur_size) {
        fn = wasm_table_get_func_inst(w->inst, &table, index);
    }
    if (fn == NULL) {
        snprintf(why, size, "%u is no function of the module's table", (unsigned)index);
        return -1;
    }
    for (k = sig + 1; *k != '\0'; k++) {
        want += *k == 'l' ? 2u : 1u;
    }
    n = wasm_func_get_param_count(fn, w->inst);
    if (n <= BW_MOD_SLOT_WORDS_MAX) {
        wasm_func_get_param_types(fn, w->inst, kinds);
        for (i = 0; i < n; i++) {
            cells += kinds[i] == WASM_I64 || kinds[i] == WASM_F64 ? 2u : 1u;
        }
    }
    if (n > BW_MOD_SLOT_WORDS_MAX || cells != want) {
        snprintf(why, size, "the hook takes %u words of arguments and the function %u", (unsigned)cells, (unsigned)want);
        return -1;
    }
    n = wasm_func_get_result_count(fn, w->inst);
    kinds[0] = WASM_I32;
    if (n == 1u) {
        wasm_func_get_result_types(fn, w->inst, kinds);
    }
    if (n != (sig[0] == 'v' ? 0u : 1u) || (n == 1u && kinds[0] != (sig[0] == 'l' ? WASM_I64 : WASM_I32))) {
        snprintf(why, size, "the hook has to give back %s", sig[0] == 'v' ? "nothing" : sig[0] == 'l' ? "an i64" : "an i32");
        return -1;
    }
    return 0;
}

/* A function the mod could not hook, for the settings page (the Mods tab). */
static void hook_off(BwWasmMod *w, const char *name, u32 addr)
{
    const size_t have = strlen(w->hooks_off);
    char what[96];

    if (name != NULL) {
        snprintf(what, sizeof what, "%s", name);
    } else {
        snprintf(what, sizeof what, "0x%08X", (unsigned)addr);
    }
    if (strstr(w->hooks_off, what) == NULL) {
        snprintf(w->hooks_off + have, sizeof w->hooks_off - have, "%s%s", have != 0u ? ", " : "", what);
    }
}

const char *bw_mod_wasm_hooks_off(const void *wasm)
{
    return wasm != NULL ? ((const BwWasmMod *)wasm)->hooks_off : "";
}

static int32_t wc_override(wasm_exec_env_t env, int32_t region, int32_t addr,
                           int32_t index)
{
    BwWasmMod *w = wasm_mod_of(env);
    unsigned int in = (u32)region, at = (u32)addr & ~1u;
    char why[200] = "";
    const char *sig, *name = NULL, *no = NULL;

    if (w == NULL) {
        return -1;
    }
    /* (Black 2 and White 2: the pair is Black's, and stands for the name) */
    if (bw_mod_hook_place != NULL && bw_mod_hook_place(&in, &at, &name, &no) != 0) {
        snprintf(why, sizeof why, "%s", no);
    }
    sig = bw_mod_slot_words_sig(in, at);
    if (name == NULL) {
        name = bw_mod_slot_row_name(in, at);
    }
    if (why[0] != '\0') {
        /* (told below) */
    } else if (!bw_mod_slot_declared(in, at)) {
        snprintf(why, sizeof why, "it is not on the list of functions a mod can hook (hooks.json)");
    } else if (sig == NULL) {
        snprintf(why, sizeof why, "this function cannot be hooked by a .wasm mod in this build");
    } else if (hook_fits(w, (u32)index, sig, why, sizeof why) == 0
               && bw_mod_slot_install_words(in, at, wasm_run_hook, w, (u32)index, w->label) != 0) {
        snprintf(why, sizeof why, "too many mods hook it");
    }
    if (why[0] != '\0') {
        fprintf(stderr, "eidos: mod %s: override %s%s0x%08X (region %d): %s\n", w->label, name != NULL ? name : "",
                name != NULL ? ", " : "", (unsigned)addr, (int)region, why);
        hook_off(w, name, (u32)addr);
        return -1;
    }
    /* the code pointers the game keeps in its data reach the hook too */
    bw_arm9_resolve_code_pointers();
    bw_ovl_resolve_code_pointers();
    return 0;
}

static int64_t wc_original(wasm_exec_env_t env, void *args, int32_t nargs)
{
    BwWasmMod *w = wasm_mod_of(env);
    unsigned int words[BW_MOD_SLOT_WORDS_MAX] = { 0 };
    BwModSlotFrame *f;

    if (w == NULL || w->hook == NULL) {
        if (w != NULL && !w->said_original) {
            w->said_original = 1;
            fprintf(stderr, "eidos: mod %s: original is called outside a hook\n", w->label);
        }
        return -1;
    }
    f = w->hook->frame;
    memcpy(words, f->words, f->count * sizeof words[0]);
    if (nargs > 0) {        /* (fewer than the function takes: the rest as it was called) */
        memcpy(words, args, ((u32)nargs < f->count ? (u32)nargs : f->count) * sizeof words[0]);
    }
    return bw_mod_slot_inward(f, words);
}

/* The mod's hooks go out of the chains (the loader, before the stop). */
void bw_mod_wasm_unhook(void *wasm)
{
    if (wasm != NULL) {
        (void)bw_mod_slot_remove_state(wasm);
    }
}

/* `len` bytes at `addr` when a hook that runs got a pointer there, or NULL. */
static void *hook_range(const BwWasmMod *w, u32 addr, u32 len)
{
    const BwWasmHook *h;

    for (h = w != NULL ? w->hook : NULL; h != NULL; h = h->outer) {
        const BwModSlotFrame *f = h->frame;
        u32 at = 0;
        const char *k;

        for (k = f->sig; *k != '\0'; k++) {
            /* (the result of the way inward first, then the arguments) */
            const u32 p = k == f->sig ? (f->went ? (u32)f->result : 0u) : f->words[at];

            if (*k == 'p' && p != 0u && addr >= p && addr - p < BW_WASM_POINTER_ROOM
                && len <= BW_WASM_POINTER_ROOM - (addr - p) && bw_ds_try_ptr(p) == NULL && bw_mod_slot_room(addr) >= len) {
                return (void *)(uintptr_t)addr;
            }
            if (k != f->sig) {
                at += *k == 'l' ? 2u : 1u;
            }
        }
    }
    return NULL;
}

/* A host pointer to `len` bytes at DS address `addr`, or NULL when any of
 * them is outside a backed region or the bytes are not contiguous. */
static void *ds_range(u32 addr, u32 len)
{
    u8 *first, *last;

    if (len == 0 || addr + len < addr) {
        return NULL;
    }
    first = (u8 *)bw_ds_try_ptr(addr);
    last = (u8 *)bw_ds_try_ptr(addr + len - 1u);
    if (first == NULL || last == NULL || last - first != (ptrdiff_t)(len - 1u)) {
        return NULL;
    }
    return first;
}

/* The bytes a memory import means: the DS's, or what a running hook's
 * pointer points at. */
static void *mod_range(wasm_exec_env_t env, u32 addr, u32 len)
{
    void *p = ds_range(addr, len);

    return p != NULL || len == 0u ? p : hook_range(wasm_mod_of(env), addr, len);
}

static uint32_t wc_rd8(wasm_exec_env_t env, int32_t addr)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, 1u);

    return p != NULL ? *p : 0u;
}

static uint32_t wc_rd16(wasm_exec_env_t env, int32_t addr)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, 2u);
    u16 v = 0;

    if (p != NULL) {
        memcpy(&v, p, 2);
    }
    return v;
}

static uint32_t wc_rd32(wasm_exec_env_t env, int32_t addr)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, 4u);
    u32 v = 0;

    if (p != NULL) {
        memcpy(&v, p, 4);
    }
    return v;
}

static void wc_wr8(wasm_exec_env_t env, int32_t addr, int32_t value)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, 1u);

    if (p != NULL) {
        *p = (u8)value;
    }
}

static void wc_wr16(wasm_exec_env_t env, int32_t addr, int32_t value)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, 2u);
    u16 v = (u16)value;

    if (p != NULL) {
        memcpy(p, &v, 2);
    }
}

static void wc_wr32(wasm_exec_env_t env, int32_t addr, int32_t value)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, 4u);
    u32 v = (u32)value;

    if (p != NULL) {
        memcpy(p, &v, 4);
    }
}

static int32_t wc_read(wasm_exec_env_t env, int32_t addr, void *dst, int32_t len)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, (u32)len);

    if (p == NULL) {
        return -1;
    }
    memcpy(dst, p, (size_t)len);
    return 0;
}

static int32_t wc_write(wasm_exec_env_t env, int32_t addr, void *src, int32_t len)
{
    u8 *p = (u8 *)mod_range(env, (u32)addr, (u32)len);

    if (p == NULL) {
        return -1;
    }
    memcpy(p, src, (size_t)len);
    return 0;
}

static NativeSymbol k_wasm_core_natives[] = {
    { "log", (void *)wc_log, "(*~)", NULL },
    { "on", (void *)wc_on, "(ii)i", NULL },
    { "script", (void *)wc_script, "(iii)i", NULL },
    { "override", (void *)wc_override, "(iii)i", NULL },
    { "original", (void *)wc_original, "(*i)I", NULL },
    { "rd8", (void *)wc_rd8, "(i)i", NULL },
    { "rd16", (void *)wc_rd16, "(i)i", NULL },
    { "rd32", (void *)wc_rd32, "(i)i", NULL },
    { "wr8", (void *)wc_wr8, "(ii)", NULL },
    { "wr16", (void *)wc_wr16, "(ii)", NULL },
    { "wr32", (void *)wc_wr32, "(ii)", NULL },
    { "read", (void *)wc_read, "(i*~)i", NULL },
    { "write", (void *)wc_write, "(i*~)i", NULL },
};

/* 1 when the `size` bytes at native `p` are inside the module's memory.
 * WAMR checks one byte of a bare pointer argument; the object behind it is
 * checked whole before the port writes or reads it. */
static int wasm_object_ok(wasm_exec_env_t env, void *p, u32 size)
{
    wasm_module_inst_t inst = wasm_runtime_get_module_inst(env);

    return p != NULL && wasm_runtime_validate_native_addr(inst, p, size);
}

/* The state calls and the services: generated from sdk/mod_state.h. */
#include "mod_wasm_natives.inc"

/* ------------------------------------------------------------------ */
/* The runtime                                                         */
/* ------------------------------------------------------------------ */

static int runtime_ready(void)
{
    RuntimeInitArgs args;

    if (g_runtime_ready) {
        return 1;
    }
    memset(&args, 0, sizeof args);
    args.mem_alloc_type = Alloc_With_System_Allocator;
    if (!wasm_runtime_full_init(&args)) {
        fprintf(stderr, "eidos: the wasm runtime did not start\n");
        return 0;
    }
    if (!wasm_runtime_register_natives("eidos", k_wasm_core_natives,
            (uint32_t)(sizeof k_wasm_core_natives / sizeof k_wasm_core_natives[0])) ||
        !wasm_runtime_register_natives("eidos", k_wasm_api_natives,
            (uint32_t)(sizeof k_wasm_api_natives / sizeof k_wasm_api_natives[0]))) {
        fprintf(stderr, "eidos: the wasm imports could not be registered\n");
        wasm_runtime_destroy();
        return 0;
    }
    g_runtime_ready = 1;
    return 1;
}

int bw_mod_wasm_is_module(const char *path)
{
    FILE *f;
    unsigned char magic[4];
    int ok;

    if (path == NULL || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    ok = fread(magic, 1, 4, f) == 4 && magic[0] == 0 && magic[1] == 'a' &&
         magic[2] == 's' && magic[3] == 'm';
    fclose(f);
    return ok;
}

static u8 *read_all(const char *path, u32 *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    u8 *buf;

    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || n > (64L << 20) ||
        fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (u8 *)malloc((size_t)n);
    if (buf != NULL && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *size = (u32)n;
    return buf;
}

void *bw_mod_wasm_open(const char *path, const char *label, char *err,
                       size_t err_size)
{
    BwWasmMod *w;
    u32 size = 0;
    char why[128];
    u32 i;

    if (err != NULL && err_size > 0) {
        err[0] = '\0';
    }
    if (!runtime_ready()) {
        snprintf(err, err_size, "the wasm runtime did not start");
        return NULL;
    }
    wasm_thread_ready();
    w = (BwWasmMod *)calloc(1, sizeof *w);
    if (w == NULL) {
        snprintf(err, err_size, "no memory");
        return NULL;
    }
    snprintf(w->label, sizeof w->label, "%s", label != NULL ? label : "?");
    for (i = 0; i < BW_WASM_KINDS; i++) {
        w->handler[i] = -1;
    }
    w->frame_slot = -1;
    w->bytes = read_all(path, &size);
    if (w->bytes == NULL) {
        snprintf(err, err_size, "the module %s could not be read", path);
        free(w);
        return NULL;
    }
    why[0] = '\0';
    w->module = wasm_runtime_load(w->bytes, size, why, sizeof why);
    if (w->module == NULL) {
        snprintf(err, err_size, "the module did not load: %s", why);
        bw_mod_wasm_close(w);
        return NULL;
    }
    /* Every import must be one of the port's functions, with the port's
     * signature.  WAMR loads a module whose import it cannot link and traps
     * only when the import is called; the port refuses it here instead. */
    {
        int32_t n = wasm_runtime_get_import_count(w->module);
        int32_t k;

        for (k = 0; k < n; k++) {
            wasm_import_t imp;

            memset(&imp, 0, sizeof imp);
            wasm_runtime_get_import_type(w->module, k, &imp);
            if (imp.kind != WASM_IMPORT_EXPORT_KIND_FUNC || !imp.linked) {
                snprintf(err, err_size, "the module imports %s.%s, which the "
                         "port does not provide with that signature",
                         imp.module_name != NULL ? imp.module_name : "?",
                         imp.name != NULL ? imp.name : "?");
                bw_mod_wasm_close(w);
                return NULL;
            }
        }
    }
    w->inst = wasm_runtime_instantiate(w->module, BW_WASM_STACK, 0u,
                                       why, sizeof why);
    if (w->inst == NULL) {
        snprintf(err, err_size, "the module did not start: %s", why);
        bw_mod_wasm_close(w);
        return NULL;
    }
    /* The port's page: added above the memory the module has now, so the
     * module's data, its heap and the pages it grows later never meet it. */
    {
        wasm_memory_inst_t mem = wasm_runtime_get_default_memory(w->inst);
        uint64_t pages = mem != NULL ? wasm_memory_get_cur_page_count(mem) : 0;
        uint64_t max = mem != NULL ? wasm_memory_get_max_page_count(mem) : 0;

        if (mem == NULL) {
            snprintf(err, err_size, "the module has no memory");
            bw_mod_wasm_close(w);
            return NULL;
        }
        /* WAMR folds the memory of a module that never grows it into one
         * page of its own size; tools/fetch_wamr.py turns that off, and a
         * runtime built without the change is caught here. */
        if (wasm_memory_get_bytes_per_page(mem) != BW_WASM_PAGE) {
            snprintf(err, err_size, "the wasm runtime fixed the module's "
                     "memory size (run tools/fetch_wamr.py again and rebuild)");
            bw_mod_wasm_close(w);
            return NULL;
        }
        if (pages + BW_WASM_SCRATCH_PAGES > max ||
            pages + BW_WASM_SCRATCH_PAGES > 65536u ||
            !wasm_runtime_enlarge_memory(w->inst, BW_WASM_SCRATCH_PAGES)) {
            snprintf(err, err_size, "the module's memory cannot grow by the "
                     "port's page (its maximum is %u pages)", (unsigned)max);
            bw_mod_wasm_close(w);
            return NULL;
        }
        w->scratch_base = (u32)(pages * BW_WASM_PAGE);
        w->scratch_size = BW_WASM_SCRATCH_PAGES * BW_WASM_PAGE;
    }
    w->env = wasm_runtime_create_exec_env(w->inst, BW_WASM_STACK);
    if (w->env == NULL) {
        snprintf(err, err_size, "no execution environment");
        bw_mod_wasm_close(w);
        return NULL;
    }
    wasm_runtime_set_user_data(w->env, w);
    if (wasm_runtime_lookup_function(w->inst, "eidos_mod_start") == NULL ||
        wasm_runtime_lookup_function(w->inst, "eidos_mod_stop") == NULL) {
        snprintf(err, err_size, "the module exports no eidos_mod_start or "
                 "eidos_mod_stop");
        bw_mod_wasm_close(w);
        return NULL;
    }
    return w;
}

int bw_mod_wasm_start(void *wasm, const BwModHost *host, void **state)
{
    BwWasmMod *w = (BwWasmMod *)wasm;
    wasm_function_inst_t fn;
    uint32_t argv[1];

    if (w == NULL) {
        return -1;
    }
    w->host = host;
    if (state != NULL) {
        *state = w;
    }
    wasm_thread_ready();
    fn = wasm_runtime_lookup_function(w->inst, "eidos_mod_start");
    argv[0] = 0;
    if (fn == NULL || !wasm_runtime_call_wasm(w->env, fn, 0, argv)) {
        fprintf(stderr, "eidos: mod %s: eidos_mod_start: %s\n", w->label,
                fn != NULL ? wasm_runtime_get_exception(w->inst) : "missing");
        wasm_runtime_clear_exception(w->inst);
        return -1;
    }
    return (int)(s32)argv[0];
}

void bw_mod_wasm_stop(void *wasm)
{
    BwWasmMod *w = (BwWasmMod *)wasm;
    wasm_function_inst_t fn;
    uint32_t argv[1];

    if (w == NULL || w->inst == NULL) {
        return;
    }
    wasm_thread_ready();
    fn = wasm_runtime_lookup_function(w->inst, "eidos_mod_stop");
    argv[0] = 0;
    if (fn != NULL && !wasm_runtime_call_wasm(w->env, fn, 0, argv)) {
        fprintf(stderr, "eidos: mod %s: eidos_mod_stop: %s\n", w->label,
                wasm_runtime_get_exception(w->inst));
        wasm_runtime_clear_exception(w->inst);
    }
}

void bw_mod_wasm_close(void *wasm)
{
    BwWasmMod *w = (BwWasmMod *)wasm;

    if (w == NULL) {
        return;
    }
    (void)bw_mod_slot_remove_state(w);
    if (w->frame_slot >= 0) {
        g_frame_mod[w->frame_slot] = NULL;
    }
    /* A trampoline the network service still holds finds no mod and does
     * nothing. */
    {
        u32 i;

        for (i = 0; i < BW_WASM_FRAME_SLOTS; i++) {
            if (g_session_mod[i] == w) {
                g_session_mod[i] = NULL;
            }
            if (g_save_mod[i] == w) {
                g_save_mod[i] = NULL;
            }
            if (g_command_mod[i] == w) {
                g_command_mod[i] = NULL;
            }
        }
    }
    if (w->hook != NULL) {
        w->closing = 1;         /* (the hook that runs frees it at its end) */
        return;
    }
    wasm_free(w);
}

static void wasm_free(BwWasmMod *w)
{
    if (w->env != NULL) {
        wasm_runtime_destroy_exec_env(w->env);
    }
    if (w->inst != NULL) {
        wasm_runtime_deinstantiate(w->inst);
    }
    if (w->module != NULL) {
        wasm_runtime_unload(w->module);
    }
    free(w->bytes);
    free(w);
}

void bw_mod_wasm_set_log_tap(void (*tap)(const char *label, const char *text, int len))
{
    g_log_tap = tap;
}

#else  /* !EIDOS_HAVE_WAMR */

int bw_mod_wasm_available(void)
{
    return 0;
}

int bw_mod_wasm_is_module(const char *path)
{
    FILE *f;
    unsigned char magic[4];
    int ok;

    if (path == NULL || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    ok = fread(magic, 1, 4, f) == 4 && magic[0] == 0 && magic[1] == 'a' &&
         magic[2] == 's' && magic[3] == 'm';
    fclose(f);
    return ok;
}

void *bw_mod_wasm_open(const char *path, const char *label, char *err,
                       size_t err_size)
{
    (void)path;
    (void)label;
    snprintf(err, err_size, "this build of eidos has no wasm runtime "
             "(run tools/fetch_wamr.py and configure again)");
    return NULL;
}

int bw_mod_wasm_start(void *wasm, const BwModHost *host, void **state)
{
    (void)wasm;
    (void)host;
    (void)state;
    return -1;
}

void bw_mod_wasm_stop(void *wasm)
{
    (void)wasm;
}

void bw_mod_wasm_close(void *wasm)
{
    (void)wasm;
}

void bw_mod_wasm_unhook(void *wasm)
{
    (void)wasm;
}

const char *bw_mod_wasm_hooks_off(const void *wasm)
{
    (void)wasm;
    return "";
}

void bw_mod_wasm_set_log_tap(void (*tap)(const char *label, const char *text, int len))
{
    (void)tap;
}

#endif /* EIDOS_HAVE_WAMR */
