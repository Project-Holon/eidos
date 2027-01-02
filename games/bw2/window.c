/*
 * games/bw2/window.c -- the window, its sound and its input.
 *
 * The platform layer (engine/platform/) and the picture path of Black's
 * program (engine/boot/render.c, capture.c, refresh.c, speed.c, audio.c) as they are, with the settings
 * (engine/platform/settings.c) and the one-screen interface (engine/ui, bound
 * to this game by tools/uibind.py).  The other parts of Black's program answer
 * "off" (games/bw2/window_off.c, nomods.c).
 */

#include "boot.h"
#include "field_time.h"

#include "window.h"
#include "addrs.h"

BootRun g_boot_run;             /* (the name engine/boot/ has for it) */
static char g_shot[1024];       /* this frame's picture, or none */

/* The settings' own options on the command line, for this run. */
static void options(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        (void)eidos_settings_parse_arg(argc, argv, &i);
    }
}

int bw2_window_open(const Bw2WindowConfig *cfg)
{
    EidosPlatformConfig c;
    char file[1024], scale[16];

    /* the settings of the player's folder (start.c); of a run with a saves
     * folder of its own (--save-dir), those that lie in it */
    if (getenv("EIDOS_SETTINGS") == NULL) {
        snprintf(file, sizeof file, "%s/settings.ini", bw_save_dir());
        eidos_settings_set_path(file);
    }
    eidos_settings_load();
    options(cfg->argc, cfg->argv);
    if (g_boot_last_layout_read[0] != '\0' && !g_boot_layout_given) {
        char name[] = "--layout", *arg[3] = { NULL, name, g_boot_last_layout_read };

        options(3, arg);
    }
    if (cfg->scale > 0) {
        char name[] = "--resolution", *arg[3] = { NULL, name, scale };

        snprintf(scale, sizeof scale, "%d", cfg->scale);
        options(3, arg);
    }
    memset(&c, 0, sizeof c);
    c.title = BW2_WHITE2 ? "eidos: Pokemon White 2" : "eidos: Pokemon Black 2";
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

/* The picture to the window (refresh.c calls it for those between two frames). */
void boot_present(BootRun *run)
{
    if (boot_menu_coming()) {
        return;
    }
    run->skipped = 0;
    run->ff_shown_ns = eidos_platform_now_ns(run->plat);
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
    {
        char path[1024];        /* the style chooser's card, when the interface asks for it (ui.h) */

        if (eidos_ui_card_shot(path, (int)sizeof path)) {
            (void)eidos_platform_screenshot(run->plat, path);
        }
    }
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
    int late, speed;

    run->loop = *loop;
    boot_audio_sync_step();
    boot_speed_step(run);
    if (shot != NULL) {
        run->ff_skip = 0;
    }
    speed = eidos_platform_fast_forward(run->plat);
    eidos_ui_set_speed(speed);
    /* Two frames behind or more: up to three in a row are not drawn.  Not
     * one the display capture reads back for the game. */
    late = !run->ff_skip && shot == NULL && eidos_platform_lag_frames(run->plat) >= 2u && run->skipped < 3u
           && (bw_io_read32(G2D_HW_DISPCAPCNT) & 0x80000000u) == 0u;
    run->lag_skip = late;
    if (shot != NULL) {                 /* (kept until a picture was shown: at the display's rate not every step has one) */
        snprintf(g_shot, sizeof g_shot, "%s", shot);
    }
    boot_render(run, NULL, NULL);       /* the interface each frame, the screens unless it is late or fast forward leaves it out */
    if (bw2_window_sound()) {
        if (speed > 1) {
            boot_audio_fast(run);
        } else {
            boot_audio_push(run);
        }
    }
    if (run->refresh) {
        ;                               /* shown between this frame and the next (engine/boot/refresh.c) */
    } else if (run->ff_skip) {
        run->skipped = 0;
    } else if (late) {
        run->skipped++;
    } else {
        boot_present(run);
        boot_script_shots(run);
    }
    if (bw2_window_sound() && (speed <= 1 || !boot_audio_is_sped_up())) {
        boot_audio_push(run);           /* (the present took its time) */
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
