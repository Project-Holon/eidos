/*
 * sdk/wasm_host.h -- what the wasm32 build of eidos asks of the program
 * that runs it (docs/lp64.md, "The wasm32 configuration's architecture").
 *
 * In the wasm32 configuration the game, the port and the engine are one
 * WebAssembly module, translated to C by wasm2c and run inside a native
 * 64-bit program (host/).  Everything the module cannot do by itself is a
 * function the host provides, declared here: the module's imports from
 * the "eidos" module.  The C library's own (files, the clock, the
 * environment) are WASI's, which the host provides too.
 *
 * Fibers.  The module runs on one host thread.  Each of its threads
 * (sdk/plat_thread.c, the wasm32 part) is a fiber of the host: its own
 * native stack for the translated code, and its own part of linear memory
 * for the module's stack.  A switch is a call that returns when the fiber
 * that made it is switched to again; the host keeps each fiber's module
 * stack pointer (__stack_pointer) and puts the next one's in place.  A new
 * fiber starts in the module's export bw_fiber_main(id).
 *
 * Only for the wasm32 build: nothing includes this file elsewhere.
 */

#ifndef BW_PORT_WASM_HOST_H
#define BW_PORT_WASM_HOST_H

#if defined(__wasm__)

#define BW_WASM_IMPORT(name) __attribute__((import_module("eidos"), import_name(#name)))

/* A new fiber `id`, its module stack starting at `stack_top` (the address
 * just past its stack; it grows down).  It runs nothing until switched to. */
BW_WASM_IMPORT(fiber_create) void bw_host_fiber_create(int id, unsigned stack_top);
/* Run fiber `id`; returns when this fiber is switched to again. */
BW_WASM_IMPORT(fiber_switch) void bw_host_fiber_switch(int id);
/* Run fiber `id` and never come back: this fiber is over, the host frees
 * it once it has left it. */
BW_WASM_IMPORT(fiber_exit) void bw_host_fiber_exit(int id);
/* Sleep the whole program (every fiber is blocked, or one asked to wait). */
BW_WASM_IMPORT(sleep_ns) void bw_host_sleep_ns(unsigned long long ns);
/* The host's processor count, for what parallel work it can do itself. */
BW_WASM_IMPORT(cpu_count) unsigned bw_host_cpu_count(void);
/* The platform's "open file" dialog for the ROM (install/picker.h): the
 * same answer as bw_pick_rom, `out` holding the path or the reason. */
BW_WASM_IMPORT(pick_rom) int bw_host_pick_rom(const char *title, char *out, unsigned n);
/* The SAVES window's dialogs (install/picker.h, bw_pick_save): the same
 * answers, `out` holding a path, a folder or the reason. */
BW_WASM_IMPORT(pick_save) int bw_host_pick_save(int what, const char *title, const char *src, const char *name,
                                                char *out, unsigned n);
/* The platform's folders, by the host's own rules (install/location.c,
 * sdk/plat_save.c compiled for the platform): 0 when `out` holds one. */
#define BW_HOST_PATH_APP_HOME 0         /* bw_os_app_home              */
#define BW_HOST_PATH_EXE_DIR  1         /* bw_os_exe_dir               */
#define BW_HOST_PATH_SAVE_DIR 2         /* bw_plat_default_save_dir    */
BW_WASM_IMPORT(os_path) int bw_host_os_path(int kind, char *out, unsigned n);
/* n bytes of assets/battle-sun.dat from `at` on (sdk/sun_data.h): 0, or -1. */
BW_WASM_IMPORT(sun_data) int bw_host_sun_data(unsigned at, void *out, unsigned n);
/* The system clipboard's text, cut to fit `out`: 0, or -1 when it holds
 * no text (SDL hands the text back in memory of its own, which the module
 * cannot read). */
BW_WASM_IMPORT(clipboard_get) int bw_host_clipboard_get(char *out, unsigned n);
/* Speech for players who cannot see the screen (host/speech.c): 1 when the
 * speech library lies beside the program, with nothing opened; 1 when a
 * screen reader runs or EIDOS_PRISM names the library, without the library;
 * 1 when, asked through it, a screen reader or a voice is there; a line of UTF-8, `now` cutting off what
 * is being said; and silence. */
BW_WASM_IMPORT(speech_there) int bw_host_speech_there(void);
BW_WASM_IMPORT(speech_asked) int bw_host_speech_asked(void);
BW_WASM_IMPORT(speech_open) int bw_host_speech_open(void);
BW_WASM_IMPORT(speech_say) void bw_host_speech_say(const char *utf8, int now);
BW_WASM_IMPORT(speech_hush) void bw_host_speech_hush(void);
/* --preview-serve (host/preview.c, docs/preview-serve.md): the shared memory
 * of this name is made and stdout is kept for the events: 0, or -1; the next
 * command's length with its line in `out`, 0 for none, -1 when stdin is
 * closed, and its length alone when `cap` is too small; one event; and a
 * picture of w * h * 3 bytes with the animation's frame it shows. */
BW_WASM_IMPORT(preview_start) int bw_host_preview_start(const char *name);
BW_WASM_IMPORT(preview_take) int bw_host_preview_take(char *out, unsigned cap);
BW_WASM_IMPORT(preview_say) void bw_host_preview_say(const char *line);
BW_WASM_IMPORT(preview_picture) void bw_host_preview_picture(const unsigned char *rgb, unsigned w, unsigned h, unsigned frame);
/* A test script's gamepad, made up by SDL (host/sdl.c, docs/test-switches.md): 0, or -1. */
BW_WASM_IMPORT(test_pad) int bw_host_test_pad(const char *step);
/* A controller SDL has no mapping for (host/sdl.c, engine/access/pad_learn.c):
 *   LOOK     0: none; 1: one is there, its name in `buf`; 2: and a button is down
 *   REST     1: no button is down, and where its sticks are now is their rest
 *   FREE     1: nothing is pressed
 *   PRESSED  1: something is, in `buf` as SDL's mappings have it: "b3", "h0.1", "+a2"
 *   ADD      `buf`, "a:b0,b:b1,": becomes its mapping, whole in `buf`; 1: a gamepad now
 *   KNOWN    the same for a whole mapping kept from before */
#define BW_PAD_LEARN_LOOK    0
#define BW_PAD_LEARN_REST    1
#define BW_PAD_LEARN_FREE    2
#define BW_PAD_LEARN_PRESSED 3
#define BW_PAD_LEARN_ADD     4
#define BW_PAD_LEARN_KNOWN   5
BW_WASM_IMPORT(pad_learn) int bw_host_pad_learn(int what, char *buf, unsigned n);
/* The player's time zone: local time minus UTC at time `t`, in seconds
 * (daylight saving time included). */
BW_WASM_IMPORT(tz_offset) long long bw_host_tz_offset(long long t);
/* The host's worker threads for the compositors (engine/g2d/par.c): how
 * many there are besides the caller, and a run of `fn(ctx, i)` for i in
 * [0, n) across them, returning when every task is done.  `fn` is a
 * function pointer of the module; each task comes back in through the
 * export bw_par_task(fn, ctx, i), on a thread of its own with its own
 * stack. */
BW_WASM_IMPORT(par_workers) unsigned bw_host_par_workers(void);
BW_WASM_IMPORT(par_run) void bw_host_par_run(unsigned fn, void *ctx, unsigned n);
/* The host's job thread (sdk/plat_thread.h, bw_thread_start_beside): one
 * long task at a time beside the game.  job_ready: 1
 * when the host has the thread.  job_start: `fn(ctx, 0)` given to it, in
 * through bw_par_task as a compositor's task; 0 when it is busy or absent.
 * job_join: wait until the job given is done. */
/* The read-ahead (host/par.c): every file under `dir` read once on a host
 * thread of its own, so the system keeps them in memory and a screen's
 * first visit does not wait on the disk.  A new folder stops the old walk;
 * NULL only stops it. */
BW_WASM_IMPORT(read_ahead) void bw_host_read_ahead(const char *dir);
BW_WASM_IMPORT(job_ready) int bw_host_job_ready(void);
BW_WASM_IMPORT(job_start) int bw_host_job_start(unsigned fn, void *ctx);
BW_WASM_IMPORT(job_join) void bw_host_job_join(void);
/* The host's crew (sdk/plat_crew.h): threads for many small jobs beside the
 * game, as the job thread, each started when it is first given one.
 * crew_give: `fn(ctx, 0)` to thread i (below 8); 0 when it is busy or
 * there is none.  soon: not at the low priority. */
BW_WASM_IMPORT(crew_give) int bw_host_crew_give(unsigned i, unsigned fn, void *ctx, int soon);
/* The PC's logical cores, at least 1. */
BW_WASM_IMPORT(cores) unsigned bw_host_cores(void);
/* 1 on a device that is carried about (a phone, the Switch): no long work
 * there that nobody asked for. */
BW_WASM_IMPORT(carried) int bw_host_carried(void);
/* The heap's lock (sdk/wasm_heap.c): the C library's malloc has none, and
 * the host's threads run module code that allocates.  Recursive. */
BW_WASM_IMPORT(heap_lock) void bw_host_heap_lock(void);
BW_WASM_IMPORT(heap_unlock) void bw_host_heap_unlock(void);
/* A console window for the program's messages (sdk/plat_crash.h,
 * bw_plat_console_open), where the platform has such a thing. */
BW_WASM_IMPORT(console_open) void bw_host_console_open(void);
/* Where the host writes a crash's report and its header (sdk/crash_log.h,
 * bw_plat_crash_folder): a trap leaves nothing of the game's to run, so the
 * host keeps them from the start.  NULL keeps what it was. */
BW_WASM_IMPORT(crash_folder) void bw_host_crash_folder(const char *dir, const char *about);

/* The program's other game module (host/main.c, "The modules"): Black and
 * White are one module, Black 2 and White 2 the other, in one program.
 * game_next: 1 when the other module plays `game` (install.h's BW_GAME_*);
 * this module then ends as at any run's end (its files written, its window
 * and sound closed, exit), and that one starts, at the title menu when
 * `menu`.  0: this program has no module for it.  game_given: the game this
 * module was started for that way, + 0x100 for the title menu; 0 for the
 * program's own start. */
BW_WASM_IMPORT(game_next) int bw_host_game_next(int game, int menu);
BW_WASM_IMPORT(game_given) int bw_host_game_given(void);
/* The player's status in Discord (sdk/discord_ipc.h): the host's copy of
 * sdk/discord_ipc.c talks to Discord on a thread of the system's. */
BW_WASM_IMPORT(discord_available) int bw_host_discord_available(void);
BW_WASM_IMPORT(discord_set) void bw_host_discord_set(const char *activity);
BW_WASM_IMPORT(discord_stop) void bw_host_discord_stop(void);

/* TCP sockets for the relay (sdk/mod_net.c): the host's own, all
 * non-blocking, named by small numbers.  sock_connect: 0 connected, 1 in
 * progress, -1 failed; sock_poll (no wait): 1 ready, 0 not yet, -1 failed;
 * sock_send and sock_recv: the bytes moved, -2 when it would block, -1 on
 * an error (sock_recv's 0: the other end closed); sock_error is SO_ERROR.
 * Addresses are IPv4 in network order, ports in host order. */
BW_WASM_IMPORT(sock_open) int bw_host_sock_open(void);
BW_WASM_IMPORT(sock_connect) int bw_host_sock_connect(int s, unsigned addr, unsigned port);
BW_WASM_IMPORT(sock_poll) int bw_host_sock_poll(int s, int for_write);
BW_WASM_IMPORT(sock_error) int bw_host_sock_error(int s);
BW_WASM_IMPORT(sock_send) int bw_host_sock_send(int s, const void *buf, unsigned n);
BW_WASM_IMPORT(sock_recv) int bw_host_sock_recv(int s, void *buf, unsigned n);
BW_WASM_IMPORT(sock_close) void bw_host_sock_close(int s);
BW_WASM_IMPORT(sock_listen_loopback) int bw_host_sock_listen_loopback(int s, unsigned port);
BW_WASM_IMPORT(sock_accept) int bw_host_sock_accept(int s);
BW_WASM_IMPORT(sock_resolve) int bw_host_sock_resolve(const char *name, unsigned *addr);

#endif /* __wasm__ */

#endif /* BW_PORT_WASM_HOST_H */
