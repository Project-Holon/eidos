/*
 * games/bw2/window.c -- the window, its sound and its input.
 *
 * The platform layer (engine/platform/) and the picture path of Black's
 * program (engine/boot/render.c, capture.c) as they are, with the settings
 * (engine/platform/settings.c) and the one-screen interface (engine/ui, bound
 * to this game by tools/uibind.py).  The other parts of Black's program answer
 * "off" (games/bw2/window_off.c, nomods.c).
 */

#include "boot.h"

#include "window.h"

#define LATENCY_FRAMES ((u32)BW_AUDIO_RATE * 70u / 1000u)   /* the device's queue, about 70 ms */
#define CHUNK_FRAMES   256u
#define CATCH_UP_MAX   8192u

static BootRun g_win;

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
    if (eidos_platform_init(&g_win.plat, &c) != 0) {
        g_win.plat = NULL;
        return -1;
    }
    eidos_settings_attach(g_win.plat);
    bw2_battle_sprites_start();
    if (cfg->outlines >= 0) {
        eidos_platform_set_outlines(g_win.plat, cfg->outlines);
    }
    eidos_platform_fast_forward_lock(1);
    printf("eidos_bw2: window open; 3D by %s; sound device %s\n",
           eidos_platform_gpu3d(g_win.plat) ? "OpenGL" : "the CPU",
           eidos_platform_audio_open(g_win.plat) ? "open" : "not open");
    fflush(stdout);
    return 0;
}

int bw2_window_sound(void)
{
    return g_win.plat != NULL && eidos_platform_audio_open(g_win.plat);
}

/* The device is the sound's clock: its queue is kept at the same length. */
static void push_sound(void)
{
    static s16 buf[2u * CHUNK_FRAMES];
    u32 queued = eidos_platform_audio_queued(g_win.plat), done = 0;

    while (queued < LATENCY_FRAMES && done < CATCH_UP_MAX) {
        bw_snd_render(buf, CHUNK_FRAMES);
        eidos_platform_queue_audio(g_win.plat, buf, CHUNK_FRAMES);
        queued += CHUNK_FRAMES;
        done += CHUNK_FRAMES;
    }
}

int bw2_window_frame(const EidosFrameLoop *loop, const char *shot)
{
    /* Two frames behind or more: up to three in a row are not drawn.  Not
     * one the display capture reads back for the game. */
    int late = shot == NULL && eidos_platform_lag_frames(g_win.plat) >= 2u && g_win.skipped < 3u
               && (bw_io_read32(G2D_HW_DISPCAPCNT) & 0x80000000u) == 0u;

    g_win.loop = *loop;
    g_win.lag_skip = late;
    boot_render(&g_win, NULL, NULL);    /* the interface each frame, the screens unless it is late */
    if (bw2_window_sound()) {
        push_sound();
    }
    if (late) {
        g_win.skipped++;
    } else {
        g_win.skipped = 0;
        if (g_win.hi_n != 0u) {
            eidos_platform_present_nn(g_win.plat, g_win.hi_top, (int)g_win.hi_sn[0],
                                      g_win.hi_bottom, (int)g_win.hi_sn[1]);
        }
        if (shot != NULL && eidos_platform_screenshot(g_win.plat, shot) != 0) {
            fprintf(stderr, "eidos_bw2: cannot write %s\n", shot);
        }
    }
    if (bw2_window_sound()) {
        push_sound();
    }
    eidos_platform_wait_frame(g_win.plat);
    return eidos_platform_pump(g_win.plat);
}

void bw2_window_close(void)
{
    if (g_win.plat != NULL) {
        eidos_platform_quit(g_win.plat);
        g_win.plat = NULL;
    }
}
