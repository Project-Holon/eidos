/*
 * games/bw2/online.c -- see online.h.  Black's program has the same steps in
 * engine/boot/run.c (the start) and frame.c (a frame); the held game and the
 * scripted sessions are its files (engine/boot/hold.c, scripted_net.c).
 */

#include "online.h"

#include <stdio.h>

#include "avatar.h"
#include "boot.h"
#include "game_numbers.h"
#include "mod_net.h"
#include "mp.h"
#include "save.h"
#include "save_slots.h"
#include "settings.h"

static int g_told;              /* the network has this start's settings */

void bw2_online_start(void)
{
    char tokens[512];

    bw_mod_net_set_transport(bw_mod_net_tcp_transport());
    if (bw_save_path(tokens, sizeof tokens, "net_tokens.txt") == 0) {
        bw_mod_net_set_token_file(tokens);
    }
    if (bw_mp_state() == BW_MP_OFF || bw_mp_state() == BW_MP_ENDED) {
        bw_slots_apply();
    }
    g_told = 0;
}

/* A player who typed no name goes by the figure's. */
const char *bw_net_figure_name(void)
{
    AvatarLook look;

    avatar_look(&look);
    return look.body ? GAME_HERO_F : GAME_HERO_M;
}

/* The player's own settings: read when the window opens (window.c), so the first frame after a start passes them on. */
static void tell_settings(void)
{
    bw_mod_net_set_relay(eidos_settings_net_relay_in_use(), (u16)eidos_settings_net_relay_port());
    bw_mod_net_set_name(eidos_settings_net_name());
    bw_mod_net_control_set_port(eidos_settings_net_control_port());
    g_told = 1;
}

static volatile int g_held;     /* no frame passes, and that is right (the watchdog's thread asks) */

int bw2_online_held(void)
{
    return g_held || bw_mp_saves_pending() > 0;
}

int bw2_online_frame(const EidosFrameLoop *loop)
{
    BootRun *run = &g_boot_run;

    run->loop = *loop;
    if (!g_told) {
        tell_settings();
    }
    boot_net_test_step(run);
    if (bw_mp_take_left_to_title()) {
        printf("eidos_bw2: left the multiplayer game; back to the title\n");
        fflush(stdout);
        g_boot_run_next = BOOT_RUN_TITLE;
        g_boot_restart_pending = 1;
    }
    if (bw_mp_paused()) {
        g_held = 1;
        boot_mp_hold(run);
        g_held = 0;
    }
    if (g_boot_restart_pending) {
        g_boot_restart_pending = 0;
        boot_run_restart();
        return 1;
    }
    return 0;
}
