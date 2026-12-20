/*
 * engine/boot/frame.c -- the game's frame: the halt hook's work, in order.
 */

#include "boot.h"

/* Frames passed, for the watchdog's thread (a 32-bit word: no tearing). */
static volatile u32 g_frames_seen;

unsigned long long boot_progress(void)
{
    return g_frames_seen;
}
int  bw_mod_restart_take(u32 *flags);

/* The game's save control (weak: declared again below with the boot's
 * other game calls). */
extern void *SAVE_CONTROL_Get(void) __attribute__((weak));

/* The halt hook: one frame of time passing. */
static unsigned long long g_game_since;     /* the end of the last frame function (the profiler's clock) */

void boot_frame(void *user)
{
    BootRun *run = (BootRun *)user;
    int audio_device = 0;
    int speed = 1;   /* fast forward factor (Tab), eidos_platform_fast_forward */
    u64 t_step, t_ph;

    /*
     * The restart and the handoff's reload: both want the game to start
     * again, and neither can be done where the request was made (the
     * mod's handler is on the game's thread, and the reset clears the main
     * RAM the game is running in).  The request waits here and is carried
     * out now, at the frame loop's safe point.
     */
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

    /* A scripted multiplayer run for the port's own checks:
     * EIDOS_MP_TEST=host:<file> hosts at frame 300, writes the code to the
     * file and starts as soon as the lobby is ready; EIDOS_MP_TEST=join:<file>
     * joins with the code in the file. */
    {
        static int mp_test_done, mp_test_started;
        static BootSwitch mp_test, mp_test_at;
        const char *t = boot_switch(&mp_test, "EIDOS_MP_TEST");
        u64 n = eidos_frame_count(&run->loop);

        const char *at = boot_switch(&mp_test_at, "EIDOS_MP_TEST_AT");

        if (t != NULL && !mp_test_done &&
            n >= (at != NULL ? (u64)strtoul(at, NULL, 10) : 300u)) {
            char code[40];
            FILE *f;

            if (strncmp(t, "host:", 5) == 0) {
                if (bw_mp_host(code, sizeof code) == 0 &&
                    (f = fopen(t + 5, "wb")) != NULL) {
                    fputs(code, f);
                    fclose(f);
                }
                mp_test_done = 1;
            } else if (strncmp(t, "join:", 5) == 0 &&
                       (f = fopen(t + 5, "rb")) != NULL) {
                if (fgets(code, sizeof code, f) != NULL) {
                    (void)bw_mp_join(code);
                }
                fclose(f);
                mp_test_done = 1;
            }
        }
        if (t != NULL && mp_test_done && !mp_test_started && bw_mp_is_host() &&
            bw_mp_state() == BW_MP_LOBBY && bw_mp_start_blocker()[0] == '\0') {
            mp_test_started = 1;
            printf("eidos_boot: multiplayer test: the host starts\n");
            fflush(stdout);
            (void)bw_mp_start();
        }
        {
            /* EIDOS_MP_TEST_LEAVE_AT=<frame>: the multiplayer menu's Leave at that frame, in the game */
            static int left;
            static BootSwitch leave_at;
            const char *la = boot_switch(&leave_at, "EIDOS_MP_TEST_LEAVE_AT");

            if (la != NULL && !left && n >= (u64)strtoul(la, NULL, 10)) {
                left = 1;
                printf("eidos_boot: multiplayer test: Leave (state %d)\n", (int)bw_mp_state());
                fflush(stdout);
                bw_port_session_leave();
            }
        }
    }

    /* Leave in a game in play: once its save is written and the player has
     * left, back to the title, as for a joiner whose session ended */
    if (bw_mp_take_left_to_title()) {
        printf("eidos_boot: left the multiplayer game; back to the title\n");
        fflush(stdout);
        eidos_boot_restart_to(0);
    }

    /* A scripted Link run (sdk/link.h): EIDOS_LINK_TEST=host:<file> hosts a
     * Link session at frame EIDOS_LINK_TEST_AT (default 300) and writes the
     * code to the file; EIDOS_LINK_TEST=join:<file> waits for the file and
     * joins with its code.  EIDOS_LINK_LOG=1 prints the radio's state each
     * second. */
    {
        static int link_test_done;
        static u64 link_log_at;
        static BootSwitch link_test, link_test_at, link_log;
        const char *t = boot_switch(&link_test, "EIDOS_LINK_TEST");
        const char *at = boot_switch(&link_test_at, "EIDOS_LINK_TEST_AT");
        u64 n = eidos_frame_count(&run->loop);

        if (t != NULL && !link_test_done &&
            n >= (at != NULL ? (u64)strtoul(at, NULL, 10) : 300u)) {
            char code[40];
            FILE *f;

            if (strncmp(t, "host:", 5) == 0) {
                int rc = bw_link_host(code, sizeof code);

                printf("eidos_boot: link test: host rc=%d code=%s\n", rc, rc == 0 ? code : "-");
                if (rc == 0 && (f = fopen(t + 5, "wb")) != NULL) {
                    fputs(code, f);
                    fclose(f);
                }
                link_test_done = 1;
            } else if (strncmp(t, "join:", 5) == 0 &&
                       (f = fopen(t + 5, "rb")) != NULL) {
                if (fgets(code, sizeof code, f) != NULL) {
                    int rc = bw_link_join(code);

                    printf("eidos_boot: link test: join rc=%d\n", rc);
                    link_test_done = 1;
                }
                fclose(f);
            }
            fflush(stdout);
        }
        if (boot_switch(&link_log, "EIDOS_LINK_LOG") != NULL && bw_link_state() == BW_LINK_OPEN &&
            n >= link_log_at) {
            BwWmInfo wi;

            bw_arm7_wm_info(&wi);
            printf("eidos_boot: link f%llu state=%u aid=%u children=%04x parents=%u sent=%u heard=%u\n",
                   (unsigned long long)n, wi.state, wi.aid, wi.child_bitmap,
                   wi.parents_heard, wi.sent, wi.heard);
            fflush(stdout);
            link_log_at = n + 60u;
        }
    }

    /* The mods index without the screen (sdk/mod_catalog.h), for the port's
     * own checks: EIDOS_MODCAT_TEST=list reads the index at frame
     * EIDOS_MODCAT_TEST_AT (default 300) and prints the mods that fit this
     * game; get:<id> then installs that mod (or updates it) and prints the
     * mod menu's rows; remove:<id> removes it.  Each step prints how long it
     * took and the longest frame while it ran; idle:<ms> asks for nothing
     * and prints the longest frame of that time, to compare with. */
    {
        static int step;                /* 0 wait, 1 reading, 2 installing, 3 done */
        static unsigned long long began, last, longest;
        static BootSwitch modcat_test, modcat_test_at;
        const char *t = boot_switch(&modcat_test, "EIDOS_MODCAT_TEST");
        const char *at = boot_switch(&modcat_test_at, "EIDOS_MODCAT_TEST_AT");
        u64 n = eidos_frame_count(&run->loop);

        if (t != NULL && step != 3) {
            unsigned long long now = bw_clock_ns();

            if (step != 0 && now - last > longest) {
                longest = now - last;
            }
            last = now;
            if (step == 0 && n >= (at != NULL ? (u64)strtoul(at, NULL, 10) : 300u)) {
                began = now;
                longest = 0;
                if (strncmp(t, "idle:", 5) == 0) {
                    step = 4;           /* (nothing asked: the frames' own lengths, to compare with) */
                } else {
                    bw_mod_menu_open();
                    bw_mod_catalog_read(0);
                    step = 1;
                }
            } else if (step == 4) {
                if (now - began >= (unsigned long long)strtoul(t + 5, NULL, 10) * 1000000ull) {
                    printf("eidos_boot: mod catalog test: idle, %llu ms, longest frame %llu ms\n",
                           (now - began) / 1000000ull, longest / 1000000ull);
                    fflush(stdout);
                    step = 3;
                }
            } else if (step == 1 && bw_mod_catalog_poll() != BW_MOD_CATALOG_READING) {
                const char *id = strchr(t, ':') != NULL ? strchr(t, ':') + 1 : "";
                u32 i, count = bw_mod_catalog_count();
                int found = -1;

                printf("eidos_boot: mod catalog test: list %s, %u mods, %u unfit, %u unread, %llu ms, "
                       "longest frame %llu ms%s%s\n",
                       bw_mod_catalog_state() == BW_MOD_CATALOG_READY ? "ready" : "failed",
                       (unsigned)count, (unsigned)bw_mod_catalog_unfit(), (unsigned)bw_mod_catalog_unread(),
                       (now - began) / 1000000ull, longest / 1000000ull,
                       bw_mod_catalog_error()[0] != '\0' ? ": " : "", bw_mod_catalog_error());
                for (i = 0; i < count; i++) {
                    printf("eidos_boot: mod catalog test:   %s | %s | %s | %s | %llu bytes | installed %d\n",
                           bw_mod_catalog_id_at(i), bw_mod_catalog_name_at(i), bw_mod_catalog_version_at(i),
                           bw_mod_catalog_author_at(i), bw_mod_catalog_size_at(i),
                           bw_mod_catalog_installed_at(i));
                    if (strcmp(bw_mod_catalog_id_at(i), id) == 0) {
                        found = (int)i;
                    }
                }
                step = 3;
                if (strncmp(t, "get:", 4) == 0 && found >= 0 && bw_mod_catalog_install((u32)found) == 0) {
                    began = now;
                    longest = 0;
                    step = 2;
                } else if (strncmp(t, "remove:", 7) == 0) {
                    u32 rows = bw_mod_menu_count(), loaded = bw_mod_loader_count();
                    int rc = -2;

                    for (i = 0; i < rows; i++) {
                        char rid[108], rver[24];

                        if (bw_mod_catalog_installed_as(bw_mod_menu_root_at(i), rid, sizeof rid, rver, sizeof rver) &&
                            strcmp(rid, id) == 0) {
                            rc = bw_mod_catalog_remove(bw_mod_menu_root_at(i));
                            break;
                        }
                    }
                    printf("eidos_boot: mod catalog test: remove %s: %s%s (code mods loaded: %u before, %u after)\n",
                           id, rc == 0 ? "removed" : rc == -2 ? "not installed" : "failed: ",
                           rc == -1 ? bw_mod_catalog_job_error() : "", (unsigned)loaded,
                           (unsigned)bw_mod_loader_count());
                } else if (strncmp(t, "list", 4) != 0) {
                    printf("eidos_boot: mod catalog test: %s: not in the list, or busy\n", id);
                }
                fflush(stdout);
            } else if (step == 2) {
                unsigned long long got = 0, total = 0;
                int job;

                (void)bw_mod_catalog_poll();
                job = bw_mod_catalog_job(NULL, &got, &total);
                if (job == BW_MOD_CATALOG_JOB_DONE || job == BW_MOD_CATALOG_JOB_FAILED) {
                    u32 i;
                    int rc;

                    printf("eidos_boot: mod catalog test: install %s%s, %llu of %llu bytes, %llu ms, "
                           "longest frame %llu ms\n",
                           job == BW_MOD_CATALOG_JOB_DONE ? "done" : "failed: ",
                           job == BW_MOD_CATALOG_JOB_DONE ? "" : bw_mod_catalog_job_error(), got, total,
                           (now - began) / 1000000ull, longest / 1000000ull);
                    rc = bw_mod_catalog_finish();
                    printf("eidos_boot: mod catalog test: finish %d (code mods loaded: %u)\n", rc,
                           (unsigned)bw_mod_loader_count());
                    for (i = 0; i < bw_mod_menu_count(); i++) {
                        printf("eidos_boot: mod catalog test:   row %u | %s | on %d | runs %d | %s\n", (unsigned)i,
                               bw_mod_menu_name_at(i), bw_mod_menu_enabled_at(i), bw_mod_menu_running_at(i),
                               bw_mod_menu_root_at(i));
                    }
                    fflush(stdout);
                    step = 3;
                }
            }
        }
    }

    {
        /* EIDOS_SAVE_TEST_AT=<frame>: the next step after that frame saves
         * the way a joiner's game saves when the host saved (sdk/mp.h). */
        static BootSwitch save_test_at;
        const char *st = boot_switch(&save_test_at, "EIDOS_SAVE_TEST_AT");
        static int save_test_done;

        if (st != NULL && !save_test_done &&
            eidos_frame_count(&run->loop) >= (u64)strtoul(st, NULL, 10)) {
            save_test_done = 1;
            bw_mp_request_save_for_test();
        }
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
    /* Fast forward (Tab): one frame in `speed` is composed and shown, the
     * rest neither, so the game's own work is most of what runs; composing a
     * frame costs more than running one, more so at higher resolutions.  The
     * 3D engine still works out every frame: a swap shows what was sent the
     * frame before, so a frame it skipped would show stale or empty.  A frame is
     * shown sooner when a display period (1/60 s) has passed, so the window
     * keeps its frame rate at any speed, unlimited (left Shift+Tab) included.  Not
     * while the display capture is on: it reads the drawn frame back into
     * VRAM for the game. */
    {
        int ff;

        /* No fast forward in a multiplayer session (host or joiner): the
         * other players run at the game's own speed. */
        eidos_platform_fast_forward_lock(bw_mp_state() != BW_MP_OFF &&
                                         bw_mp_state() != BW_MP_ENDED);
        ff = run->plat != NULL ? eidos_platform_fast_forward(run->plat) : 1;

        run->ff_skip = ff > 1 && run->ff_since + 1u < (u32)ff
            && eidos_platform_now_ns(run->plat) - run->ff_shown_ns < 16666667ull
            && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u
            && !eidos_ui_script_draw();     /* a test's picture is about to be taken */
        run->ff_since = run->ff_skip ? run->ff_since + 1u : 0u;
    }
    /* Badly behind (two frames or more): this frame will not be shown (the
     * present below, at most three in a row), so it is not composed either,
     * as a fast-forward frame is not.  Composing costs more than the game's
     * step on a slow host, so drawing the frames that are dropped kept the
     * host behind.  Not for a frame something reads: the display capture, a
     * test's picture, a --screenshot or EIDOS_SHOT_EVERY run. */
    {
        static int shots = -1;

        if (shots < 0) {
            shots = g_boot_shot_count != 0 || getenv("EIDOS_SHOT_EVERY") != NULL;
        }
        run->lag_skip = !run->ff_skip && !shots && run->plat != NULL
            && eidos_platform_lag_frames(run->plat) >= 2u && run->skipped < 3u
            && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u
            && !eidos_ui_script_draw();
    }
    /* (a test script's `freeze`: the game stands where it is, the screens
     * are composed and the interface drawn from what it left) */
    if (!eidos_ui_script_frozen()) {
        eidos_frame_run_one(&run->loop);
    }
    eidos_prof_end(EIDOS_PROF_STEP, t_step + g_boot_render_ns);
    /* The mod layer's frame tick: the mods' own frame handlers and the
     * network's, once a frame, after the game's own frame work and in the
     * game's thread (the halt hook runs on the game's idle thread). */
    if (!eidos_ui_script_frozen()) {
        bw_mod_frame_tick();
    }
    g_frames_seen++;
    boot_capture_step(run);
    {
        u64 n = eidos_frame_count(&run->loop);
        int i;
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

    if (run->plat != NULL) {
        if (!eidos_platform_pump(run->plat)) {
            boot_mp_wait_saves(run);
            boot_finish(0, "window closed");
        }
        speed = eidos_platform_fast_forward(run->plat);
        eidos_ui_set_speed(speed);
        t_ph = eidos_prof_begin();
        /* Badly behind (two frames or more): skip showing this frame, at
         * most three in a row; the game's steps are never skipped.  Fast
         * forward (Tab) shows a frame whenever a display period has passed
         * since the last one, so the window keeps its frame rate whatever
         * speed the host reaches. */
        if (run->ff_skip) {
            run->skipped = 0;
        } else if (run->lag_skip
                   || (eidos_platform_lag_frames(run->plat) >= 2u && run->skipped < 3u)) {
            run->skipped++;
        } else {
            run->skipped = 0;
            run->ff_shown_ns = eidos_platform_now_ns(run->plat);
            if (run->hi_n != 0u) {
                eidos_platform_present_nn(run->plat, (run->stale & 1u) != 0u ? NULL : run->hi_top,
                                          (int)run->hi_sn[0], (run->stale & 2u) != 0u ? NULL : run->hi_bottom,
                                          (int)run->hi_sn[1]);
            }
        }
        eidos_prof_end(EIDOS_PROF_PRESENT, t_ph);
        {
            /* EIDOS_UI_SCRIPT's "shot NAME": the window as just shown */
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
            /* the style chooser's card: the window as just shown, when the
             * interface asks for it (ui.h, eidos_ui_card_shot) */
            char path[1024];

            if (eidos_ui_card_shot(path, (int)sizeof path)) {
                (void)eidos_platform_screenshot(run->plat, path);
            }
        }
        audio_device = eidos_platform_audio_open(run->plat);
        t_ph = eidos_prof_begin();
        if (audio_device && speed > 1) {
            boot_audio_fast(run);
        } else if (audio_device) {
            boot_audio_push(run);
        }
        eidos_prof_end(EIDOS_PROF_AUDIO, t_ph);
        t_ph = eidos_prof_begin();
        eidos_platform_wait_frame(run->plat);
        eidos_prof_end(EIDOS_PROF_WAIT, t_ph);
    }
    if (!audio_device) {
        boot_audio_silent(boot_audio_frames(run));
    }
    eidos_prof_frame(eidos_frame_count(&run->loop));
    g_game_since = eidos_prof_begin();  /* the game's own threads run from here */
}
