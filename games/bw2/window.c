/*
 * games/bw2/window.c -- the window, its sound and its input.
 *
 * The platform layer (engine/platform/) and the picture path of Black's
 * program (engine/boot/render.c, capture.c, refresh.c) as they are, with the settings
 * (engine/platform/settings.c) and the one-screen interface (engine/ui, bound
 * to this game by tools/uibind.py).  The other parts of Black's program answer
 * "off" (games/bw2/window_off.c, nomods.c).
 */

#include "boot.h"
#include "field_time.h"

#include "window.h"

#define LATENCY_FRAMES ((u32)BW_AUDIO_RATE * 70u / 1000u)   /* the device's queue, about 70 ms */
#define CHUNK_FRAMES   256u
#define CATCH_UP_MAX   8192u

BootRun g_boot_run;             /* (the name engine/boot/ has for it) */
static char g_shot[1024];       /* this frame's picture, or none */

/* A start option of the program as the settings' own option, for this run. */
static void option(const char *name, const char *value)
{
    char n[24], v[24];
    char *arg[2] = { n, v };
    int i = 0;

    if (value != NULL) {
        snprintf(n, sizeof n, "%s", name);
        snprintf(v, sizeof v, "%s", value);
        (void)eidos_settings_parse_arg(2, arg, &i);
    }
}

int bw2_window_open(const Bw2WindowConfig *cfg)
{
    EidosPlatformConfig c;
    char file[1024], scale[16];

    /* the settings lie with the saves of this run, never the player's own */
    snprintf(file, sizeof file, "%s/settings.ini", bw_save_dir());
    eidos_settings_set_path(file);
    eidos_settings_load();
    option("--layout", cfg->layout);
    if (cfg->scale > 0) {
        snprintf(scale, sizeof scale, "%d", cfg->scale);
        option("--resolution", scale);
    }
    memset(&c, 0, sizeof c);
    c.title = "eidos: Pokemon Black 2 (test build)";
    eidos_settings_fill_config(&c);
    c.audio = 1;
    c.audio_push = 1;
    if (eidos_platform_init(&g_boot_run.plat, &c) != 0) {
        g_boot_run.plat = NULL;
        return -1;
    }
    eidos_settings_attach(g_boot_run.plat);
    if (cfg->outlines >= 0) {
        eidos_platform_set_outlines(g_boot_run.plat, cfg->outlines);
    }
    eidos_platform_fast_forward_lock(1);
    printf("eidos_bw2: window open; 3D by %s; sound device %s\n",
           eidos_platform_gpu3d(g_boot_run.plat) ? "OpenGL" : "the CPU",
           eidos_platform_audio_open(g_boot_run.plat) ? "open" : "not open");
    fflush(stdout);
    return 0;
}

int bw2_window_sound(void)
{
    return g_boot_run.plat != NULL && eidos_platform_audio_open(g_boot_run.plat);
}

/* The device is the sound's clock: its queue is kept at the same length. */
static void push_sound(void)
{
    static s16 buf[2u * CHUNK_FRAMES];
    u32 queued = eidos_platform_audio_queued(g_boot_run.plat), done = 0;

    while (queued < LATENCY_FRAMES && done < CATCH_UP_MAX) {
        bw_snd_render(buf, CHUNK_FRAMES);
        eidos_platform_queue_audio(g_boot_run.plat, buf, CHUNK_FRAMES);
        queued += CHUNK_FRAMES;
        done += CHUNK_FRAMES;
    }
}

/* The picture to the window (refresh.c calls it for those between two frames). */
void boot_present(BootRun *run)
{
    run->skipped = 0;
    if (run->hi_n != 0u) {
        eidos_platform_present_nn(run->plat, run->hi_top, (int)run->hi_sn[0], run->hi_bottom, (int)run->hi_sn[1]);
    }
}

/* The picture file of the frame, once: the window as just shown. */
void boot_script_shots(BootRun *run)
{
    if (g_shot[0] != '\0' && eidos_platform_screenshot(run->plat, g_shot) != 0) {
        fprintf(stderr, "eidos_bw2: cannot write %s\n", g_shot);
    }
    g_shot[0] = '\0';
}

int bw2_window_between(void)
{
    BootRun *run = &g_boot_run;

    if (boot_refresh_step(run)) {
        return 1;
    }
    run->refresh = eidos_field_refresh_tick();
    boot_refresh_take(run);
    return 0;
}

void bw2_window_frame(const EidosFrameLoop *loop, const char *shot)
{
    BootRun *run = &g_boot_run;
    /* Two frames behind or more: up to three in a row are not drawn.  Not
     * one the display capture reads back for the game. */
    const int late = shot == NULL && eidos_platform_lag_frames(run->plat) >= 2u && run->skipped < 3u
                     && (bw_io_read32(G2D_HW_DISPCAPCNT) & 0x80000000u) == 0u;

    run->loop = *loop;
    run->lag_skip = late;
    snprintf(g_shot, sizeof g_shot, "%s", shot != NULL ? shot : "");
    boot_render(run, NULL, NULL);       /* the interface each frame, the screens unless it is late */
    if (bw2_window_sound()) {
        push_sound();
    }
    if (run->refresh) {
        ;                               /* shown between this frame and the next (engine/boot/refresh.c) */
    } else if (late) {
        run->skipped++;
    } else {
        boot_present(run);
        boot_script_shots(run);
    }
    if (bw2_window_sound()) {
        push_sound();
    }
    if (run->refresh) {
        boot_refresh_plan(run);         /* the wait and the keys come with the pictures */
    } else {
        boot_refresh_wait(run);
    }
}

void bw2_window_close(void)
{
    if (g_boot_run.plat != NULL) {
        eidos_platform_quit(g_boot_run.plat);
        g_boot_run.plat = NULL;
    }
}
