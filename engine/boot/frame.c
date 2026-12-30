/*
 * engine/boot/frame.c -- the game's frame: the halt hook's work, in order.
 */

#include "boot.h"
#include "vita_step.h"
#include "../access/hooks.h"
#include "plat_g3d.h"
#include "../../sdk/field_time.h"

/* Frames passed, for the watchdog's thread (a 32-bit word: no tearing). */
static volatile u32 g_frames_seen;

unsigned long long boot_progress(void)
{
    return g_frames_seen;
}
int  bw_mod_restart_take(u32 *flags);

/* tests: the record of a field run (sdk/rate_log.h) */
void eidos_rate_log_tick(void);
void eidos_rate_log_present(void);
int  eidos_rate_quit(void);

/* The game's save control (weak: declared again below with the boot's
 * other game calls). */
extern void *SAVE_CONTROL_Get(void) __attribute__((weak));

static unsigned long long g_game_since;     /* the end of the last frame function (the profiler's clock) */

/*
 * The restart and the handoff's reload: both want the game to start
 * again, and neither can be done where the request was made (the
 * mod's handler is on the game's thread, and the reset clears the main
 * RAM the game is running in).  The request waits here and is carried
 * out now, at the frame loop's safe point.
 */
static void restart_step(BootRun *run)
{
    u32 flags = 0;

    {
        /* test switch EIDOS_GAME_SWITCH_AT=FRAME[,FRAME...]: the other
         * version of the game at those frames of the run
         * (docs/test-switches.md) */
        static const char *at;
        static int read;

        if (!read) {
            read = 1;
            at = getenv("EIDOS_GAME_SWITCH_AT");
        }
        if (at != NULL && *at != '\0'
            && eidos_frame_count(&run->loop) >= (u64)strtoull(at, NULL, 10)) {
            at = strchr(at, ',');
            at = at != NULL ? at + 1 : NULL;
            g_boot_game_switch_pending = 1;
        }
    }
    boot_game_add_step();
    if (g_boot_game_switch_pending) {
        g_boot_game_switch_pending = 0;
        g_boot_restart_pending = 0;
        boot_game_switch_now();
    } else
    if (g_boot_restart_pending) {
        g_boot_restart_pending = 0;
        boot_run_restart();
    } else if (bw_mod_restart_take(&flags) != 0) {
        /* A request that came in with no handler in place waits for the
         * port to take it, so that it is not lost. */
        g_boot_run_next = ((flags & BW_RESTART_NEW_GAME) != 0u)
                     ? BOOT_RUN_NEW_GAME : BOOT_RUN_TITLE;
        boot_run_restart();
    }
}

/* Fast forward (Tab): one frame in `speed` is composed and shown, the
 * rest neither, so the game's own work is most of what runs; composing a
 * frame costs more than running one, more so at higher resolutions.  The
 * 3D engine still works out every frame: a swap shows what was sent the
 * frame before, so a frame it skipped would show stale or empty.  A frame is
 * shown sooner when a display period (1/60 s) has passed, so the window
 * keeps its frame rate at any speed, unlimited (left Shift+Tab) included.  Not
 * while the display capture is on: it reads the drawn frame back into
 * VRAM for the game. */
static void ff_step(BootRun *run)
{
    int ff;
    u32 want;
    u64 limit_ns;

    /* No fast forward in a multiplayer session (host or joiner): the
     * other players run at the game's own speed. */
    eidos_platform_fast_forward_lock(bw_mp_state() != BW_MP_OFF &&
                                     bw_mp_state() != BW_MP_ENDED);
    ff = run->plat != NULL ? eidos_platform_fast_forward(run->plat) : 1;

    /* For even bounded speeds (2x, 4x), showing strictly 1 in every ff frames
     * locks presented frames to one parity (all even or all odd) and flips
     * randomly on timing jitter, causing 60 Hz alternating flame/glow sprites
     * (e.g. Darmanitan) to flicker.  Alternating odd strides (ff-1, ff+1)
     * keeps the exact average rate while alternating frame parity every show. */
    if (ff <= 1) {
        run->ff_alt = 0u;
        want = 1u;
        limit_ns = 16666667ull;
    } else if (ff < EIDOS_FAST_FORWARD_MAX && (ff & 1) == 0) {
        const double hz = run->plat != NULL ? eidos_platform_refresh_hz(run->plat) : 0.0;
        if (ff == 2 && hz >= 85.0) {
            /* 85+ Hz displays (90/120+ Hz): present every 2x tick (8.36 ms) so
             * every refresh gets a fresh frame without 2-refresh judder or parity flicker. */
            want = 1u;
            limit_ns = 16666667ull;
        } else {
            want = run->ff_alt ? (u32)(ff + 1) : (u32)(ff - 1);
            limit_ns = want > (u32)ff
                ? (16666667ull * (u64)want) / (u64)ff + 2000000ull
                : 16666667ull;
        }
    } else {
        want = (u32)ff;
        limit_ns = 16666667ull;
    }

    run->ff_skip = ff > 1 && run->ff_since + 1u < want
        && eidos_platform_now_ns(run->plat) - run->ff_shown_ns < limit_ns
        && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u
        && !eidos_ui_script_draw();     /* a test's picture is about to be taken */
    if (run->ff_skip) {
        run->ff_since++;
    } else {
        run->ff_since = 0u;
        if (ff > 1 && ff < EIDOS_FAST_FORWARD_MAX && (ff & 1) == 0) {
            run->ff_alt ^= 1u;
        }
    }
}

/* Badly behind (two frames or more): this frame will not be shown (the
 * present below, at most three in a row), so it is not composed either,
 * as a fast-forward frame is not.  Composing costs more than the game's
 * step on a slow host, so drawing the frames that are dropped kept the
 * host behind.  Not for a frame something reads: the display capture, a
 * test's picture, a --screenshot or EIDOS_SHOT_EVERY run. */
static void lag_step(BootRun *run)
{
    static int shots = -1;

    if (shots < 0) {
        shots = g_boot_shot_count != 0 || getenv("EIDOS_SHOT_EVERY") != NULL;
    }
    run->must_show = shots || eidos_ui_script_draw();
    run->lag_skip = !run->ff_skip && !run->must_show && run->plat != NULL
        && eidos_platform_lag_frames(run->plat) >= 2u && run->skipped < 3u
        && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u;
}


static void shots_step(BootRun *run)
{
    static int by_frames = -1;
    u64 n = eidos_frame_count(&run->loop);
    int i;

    if (by_frames < 0) {
        by_frames = getenv("EIDOS_ANIM_FRAMES") != NULL;
    }
    if (by_frames) {
        bd_anim_frames(n + 1u);
    }
    for (i = 0; i < g_boot_shot_count; i++) {
        if (g_boot_shots[i] == n) {
            boot_screenshot(run, n);
        }
    }
    {
        /* EIDOS_SHOT_EVERY=N: a screenshot every N frames from frame
         * EIDOS_SHOT_FROM on (a recording of a whole scene, which
         * --screenshot's list is too short for) */
        static int every = -1;
        static u64 from;

        if (every < 0) {
            const char *e = getenv("EIDOS_SHOT_EVERY"), *f = getenv("EIDOS_SHOT_FROM");

            every = e != NULL ? atoi(e) : 0;
            from = f != NULL ? strtoull(f, NULL, 10) : 0;
        }
        if (every > 0 && n >= from && (n - from) % (u64)every == 0) {
            boot_screenshot(run, n);
        }
    }
}

/* The halt hook: one frame of time passing. */
/* Test switch EIDOS_DEBUG_CRASH=N:trap|fault|panic|hang: at frame N the
 * game stops on purpose, for the crash report's test (sdk/crash_log.h,
 * docs/test-switches.md).  `trap`: an illegal instruction; `fault`: a
 * store through a wild pointer; `hang`: a loop with no end, for the
 * watchdog (--watchdog). */
static void debug_crash_step(BootRun *run)
{
    static const char *v;
    static int read;
    const char *kind;

    if (!read) {
        read = 1;
        v = getenv("EIDOS_DEBUG_CRASH");
    }
    if (v == NULL || *v == '\0' || eidos_frame_count(&run->loop) < (u64)strtoull(v, NULL, 10)) {
        return;
    }
    kind = strchr(v, ':');
    kind = kind != NULL ? kind + 1 : "trap";
    if (strcmp(kind, "panic") == 0) {
        bw_panic("EIDOS_DEBUG_CRASH", 0, "a panic asked for by the test switch");
    }
    if (strcmp(kind, "fault") == 0) {
        /* a store through a wild pointer: past the module's memory in the
         * 64-bit program, an access violation in a native one */
        *(volatile u32 *)(uintptr_t)0xFFFFFFF0u = 1u;
    }
    if (strcmp(kind, "hang") == 0) {
        for (volatile int spin = 1; spin;) {
        }
    }
    __builtin_trap();
}

/* The window shows what the last frame drew (sdk/field_time.c's pictures
 * between two ticks use it too, refresh.c). */
void boot_present(BootRun *run)
{
    run->skipped = 0;
    run->ff_shown_ns = eidos_platform_now_ns(run->plat);
    if (run->hi_n != 0u) {
#if defined(__vita__)
        static int shown;       /* (the start-up log ends with the game's first picture) */

        if (!shown) {
            VITA_STEP("game: first picture");
        }
#endif
        eidos_platform_present_nn(run->plat, (run->stale & 1u) != 0u ? NULL : run->hi_top,
                                  (int)run->hi_sn[0], (run->stale & 2u) != 0u ? NULL : run->hi_bottom,
                                  (int)run->hi_sn[1]);
#if defined(__vita__)
        if (!shown) {
            shown = 1;
            VITA_STEP("game: first picture shown");
        }
#endif
    }
}

/* The pictures a test or the interface asked for: the window as just shown. */
void boot_script_shots(BootRun *run)
{
    {
        /* EIDOS_UI_SCRIPT's "shot NAME" */
        char name[80], path[1024];

        if (eidos_ui_script_shot(name, (int)sizeof name)) {
            snprintf(path, sizeof(path), "%s/%s.bmp", g_boot_shot_dir, name);
            if (eidos_platform_screenshot(run->plat, path) == 0) {
                printf("eidos_boot: script shot %s (frame %llu)\n", path,
                       (unsigned long long)eidos_frame_count(&run->loop));
            } else {
                fprintf(stderr, "eidos_boot: cannot write %s\n", path);
            }
            fflush(stdout);
        }
    }
    {
        /* the style chooser's card, when the interface asks for it (ui.h,
         * eidos_ui_card_shot) */
        char path[1024];

        if (eidos_ui_card_shot(path, (int)sizeof path)) {
            (void)eidos_platform_screenshot(run->plat, path);
        }
    }
}

void boot_shots(BootRun *run)
{
    boot_capture_step(run);
    shots_step(run);
}

void boot_frame(void *user)
{
    BootRun *run = (BootRun *)user;
    int audio_device = 0;
    int speed = 1;   /* fast forward factor (Tab), eidos_platform_fast_forward */
    u64 t_step, t_ph;

    if (boot_refresh_step(run)) {
        return;                 /* a picture between two ticks (refresh.c) */
    }
    run->refresh = eidos_field_refresh_tick != NULL && eidos_field_refresh_tick();
    boot_refresh_take(run);

    restart_step(run);
    debug_crash_step(run);

    boot_scripted_step(run);

    /* Leave in a game in play: once its save is written and the player has
     * left, back to the title, as for a joiner whose session ended */
    if (bw_mp_take_left_to_title()) {
        printf("eidos_boot: left the multiplayer game; back to the title\n");
        fflush(stdout);
        eidos_boot_restart_to(0);
    }

    /* Multiplayer may hold the game here (sdk/mp.h). */
    if (bw_mp_paused()) {
        boot_mp_hold(run);
    }

    /*
     * The first frame of a run that was started again: the game goes into a
     * new game, or loads the save that is in force, the way the title's own
     * rows do it (ov088's startmenu.c).
     */
    if (g_boot_run_next != BOOT_RUN_TITLE && eidos_frame_count(&run->loop) > 0 &&
        SAVE_CONTROL_Get != NULL && boot_save_control_made()) {
        /* the game's own start-up has made its save control: the game
         * systems are up, and the title's own continue would run now */
        if (g_boot_run_quick && boot_proc_pushing_logo()) {
            g_boot_push = 1;            /* in the logo screen's place */
            boot_start_game(g_boot_run_next);
            g_boot_push = 0;
            g_boot_run_next = BOOT_RUN_TITLE;
            g_boot_run_quick = 0;
        } else if (boot_proc_replaceable()) {
            boot_start_game(g_boot_run_next);
            g_boot_run_next = BOOT_RUN_TITLE;
            g_boot_run_quick = 0;
        }
    }

    if (run->want_window && !run->window_tried) {
        boot_window_open(run);
    }

    if (eidos_frame_count(&run->loop) >= run->limit) {
        boot_finish(0, "ran");
    }
    if (eidos_ui_script_quit()) {
        boot_finish(eidos_ui_script_quit() == 2 ? 3 : 0, "the test script ended");
    }

    if (eidos_prof_on && g_game_since != 0) {
        unsigned long long now = eidos_prof_begin();

        eidos_prof_end(EIDOS_PROF_GAME, g_game_since);
        eidos_hitch_frame((double)(now - g_game_since) / 1e6, eidos_frame_count(&run->loop));
        {
            /* the VRAM bank map's share of a slow frame (sdk/dsmem.c) */
            extern unsigned bw_vram_stat_remaps, bw_vram_stat_moves;
            extern unsigned long long bw_vram_stat_bytes, bw_vram_stat_ns;

            if (now - g_game_since >= 50000000ull && getenv("EIDOS_HITCH_MS") != NULL) {
                fprintf(stderr, "eidos: hitch vram: %u remaps, %u bank moves, %.1f MB copied, %.1f ms\n",
                        bw_vram_stat_remaps, bw_vram_stat_moves, (double)bw_vram_stat_bytes / 1048576.0,
                        (double)bw_vram_stat_ns / 1e6);
            }
            bw_vram_stat_remaps = bw_vram_stat_moves = 0;
            bw_vram_stat_bytes = bw_vram_stat_ns = 0;
        }
    } else {
        eidos_hitch_frame(0.0, 0);      /* EIDOS_HITCH_MS turns the profiler's clock on */
    }

    /* Line 0 of the next frame: the vblank flag drops. */
    io_raw_write(REG_DISPSTAT, 2,
                 io_raw_read(REG_DISPSTAT, 2) & ~DISPSTAT_VBLANK_FLAG);
    io_raw_write(REG_VCOUNT, 2, 0);

    /* The input of this frame, before its vblank (sdk/input.h): the
     * window's keys and the --press / --input script, KEYINPUT and the
     * ARM7's XY halfword written, the touch panel's automatic samples. */
    t_step = eidos_prof_begin();
    g_boot_render_ns = 0;
    bw_input_frame();
    if (g_boot_trace_on) {
        g3d_hw_trace(eidos_frame_count(&run->loop) + 1u == g_boot_trace_frame);
    }
    ff_step(run);
    lag_step(run);
    /* (a test script's `freeze`: the game stands where it is, the screens
     * are composed and the interface drawn from what it left) */
    if (!eidos_ui_script_frozen()) {
        eidos_frame_run_one(&run->loop);
        eidos_rate_log_tick();
    }
    if (eidos_rate_quit()) {
        boot_finish(0, "the test's record is complete");
    }
    eidos_prof_end(EIDOS_PROF_STEP, t_step + g_boot_render_ns);
    /* The mod layer's frame tick: the mods' own frame handlers and the
     * network's, once a frame, after the game's own frame work and in the
     * game's thread (the halt hook runs on the game's idle thread). */
    if (!eidos_ui_script_frozen()) {
        bw_mod_frame_tick();
    }
    ACC_ALWAYS(acc_frame);
    boot_discord_frame();
    g_frames_seen++;
    if (!run->refresh) {
        boot_shots(run);
    }

    if (run->plat != NULL) {
        boot_audio_sync_step();
        speed = eidos_platform_fast_forward(run->plat);
        eidos_ui_set_speed(speed);
        audio_device = eidos_platform_audio_open(run->plat);
        /* Top up audio before presenting so a slow GPU upload frame (battle
         * backdrop, opponent sprite) enters present with a full queue. */
        t_ph = eidos_prof_begin();
        if (audio_device && speed > 1) {
            boot_audio_fast(run);
        } else if (audio_device) {
            boot_audio_push(run);
        }
        eidos_prof_end(EIDOS_PROF_AUDIO, t_ph);
        t_ph = eidos_prof_begin();
        /* Badly behind (two frames or more): skip showing this frame, at
         * most three in a row; the game's steps are never skipped.  Fast
         * forward (Tab) shows a frame whenever a display period has passed
         * since the last one, so the window keeps its frame rate whatever
         * speed the host reaches. */
        if (run->refresh) {
            ;       /* shown between this tick and the next (refresh.c) */
        } else if (run->ff_skip) {
            run->skipped = 0;
        } else if (run->lag_skip
                   || (!run->must_show && eidos_platform_lag_frames(run->plat) >= 2u && run->skipped < 3u)) {
            run->skipped++;
        } else {
            boot_present(run);
            eidos_rate_log_present();
        }
        eidos_prof_end(EIDOS_PROF_PRESENT, t_ph);
        if (!run->refresh) {
            boot_script_shots(run);
        }
        /* If present stalled, top up the 1x queue again before wait_frame
         * (no-op when the queue is already full). */
        if (audio_device && (speed <= 1 || !boot_audio_is_sped_up())) {
            t_ph = eidos_prof_begin();
            boot_audio_push(run);
            eidos_prof_end(EIDOS_PROF_AUDIO, t_ph);
        }
        if (run->refresh) {
            boot_refresh_plan(run);     /* the wait and the keys come with the pictures */
        } else {
            t_ph = eidos_prof_begin();
            boot_refresh_wait(run);
            eidos_prof_end(EIDOS_PROF_WAIT, t_ph);
        }
    }
    if (!audio_device) {
        boot_audio_silent(boot_audio_frames(run), speed);
    }
    eidos_prof_frame(eidos_frame_count(&run->loop));
    g_game_since = eidos_prof_begin();  /* the game's own threads run from here */
}
