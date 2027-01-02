/*
 * engine/access/access.c -- which screen is up, and the command keys.
 */
#include <string.h>

#include "acc_binds.h"
#include "access.h"
#include "platform.h"
#include "game_mem.h"
#include "game_state.h"
#include "input.h"
#include "settings.h"
#include "ui.h"
#include "ui_lang.h"

/* SDL's scancodes, which do not change (USB's own numbers) */
#define SC_T   ACC_KEY_T
#define SC_F7  64
#define SC_F8  65
#define SC_F9  66

void acc_message_frame(void);
void acc_season_tick(void);
/* The test tools (test/world_trace.c), in a build that has them (EIDOS_ACCESS_TESTS). */
extern void acc_world_trace(void) __attribute__((weak));

static const AccGroup *const k_groups[] = {
    &acc_group_port, &acc_group_front, &acc_group_battle, &acc_group_menus, &acc_group_apps, &acc_group_field,
};
#define GROUPS ((int)(sizeof k_groups / sizeof k_groups[0]))

static const AccScreen *g_now;
static int g_commands = 1;          /* F7 */
static int g_running;               /* speech was on last frame */
static struct { int sc; unsigned mods; } g_key[16];
static int g_nkey;

const char *acc_screen_name(void)
{
    return g_now != NULL ? g_now->name : "";
}

int acc_group_count(void)
{
    return GROUPS;
}

const AccGroup *acc_group_at(int i)
{
    return i >= 0 && i < GROUPS ? k_groups[i] : NULL;
}

void *acc_game_data(void)
{
    const void *gs = ui_game_system();

    return gs != NULL ? rdp(gs, GAMESYS_GAMEDATA) : NULL;
}

void acc_key_event(int scancode, unsigned mods)
{
    if (!acc_on()) {
        return;
    }
    if (g_nkey < (int)(sizeof g_key / sizeof g_key[0])) {
        g_key[g_nkey].sc = scancode;
        g_key[g_nkey].mods = mods;
        g_nkey++;
    }
}

static void help(void)
{
    int i;

    char hold[96], start[96];

    acc_say(ACC_NOW, ui_tr("T: the last line again. Period and Comma: what the screen shows, a line at a time. F7: command keys on or off."));
    if (eidos_settings_pads() > 0) {
        acc_sayf(ACC_QUEUE, ui_trf("On the gamepad, hold %s and press %s for its commands."),
                 acc_pad_holder(hold, (int)sizeof hold), acc_bind_held_name(ACC_BIND_HELP, 0, start, (int)sizeof start));
    }
    for (i = 0; i < GROUPS; i++) {
        if (k_groups[i]->help != NULL) {
            acc_say(ACC_QUEUE, k_groups[i]->help());
        }
    }
}

void acc_command(int key, unsigned mods)
{
    int i;

    for (i = 0; i < GROUPS; i++) {
        if (k_groups[i]->key != NULL && k_groups[i]->key(key, mods)) {
            return;
        }
    }
    if (key == ACC_KEY_COMMA || key == ACC_KEY_PERIOD) {
        void (*const lines)(void) = g_now != NULL ? g_now->lines : NULL;
        const int dir = key == ACC_KEY_PERIOD ? 1 : -1;

        if ((mods & ACC_MOD_SHIFT) != 0u) {
            acc_lines_jump(lines, dir);
        } else {
            acc_lines_step(lines, dir);
        }
        return;
    }
    if (key == SC_T && mods == 0u) {
        acc_lines_last(acc_message_last());
    }
}

static void keys(void)
{
    int k, n = g_nkey;

    g_nkey = 0;
    for (k = 0; k < n; k++) {
        const int sc = g_key[k].sc;

        if (sc == SC_F7) {
            g_commands = !g_commands;
            acc_pad_enable(g_commands);
            acc_say(ACC_NOW, g_commands ? ui_tr("Command keys on") : ui_tr("Command keys off"));
            continue;
        }
        if (!g_commands || eidos_ui_text_wanted()) {
            continue;               /* letters are being typed */
        }
        if (sc == SC_F8) {
            help();
            continue;
        }
        acc_command(sc, g_key[k].mods);
    }
}

/* The game is held (engine/boot/hold.c) and none of its screens run.  The keys
 * that only ask still answer.  1: T, the held lines are to be said again. */
int acc_held_keys(void)
{
    int k, again = 0;
    const int n = g_nkey;

    g_nkey = 0;
    for (k = 0; k < n; k++) {
        if (g_commands && g_key[k].sc == SC_T) {
            again = 1;
        } else if (g_commands && g_key[k].sc == SC_F9) {
            acc_command(SC_F9, g_key[k].mods);
        }
    }
    return again;
}

/* Speech was turned off: nothing it holds stays behind, such as the buttons
 * hidden from the game while L is down.  The screen is told again when it
 * comes back on. */
static void let_go(void)
{
    int i;

    if (!g_running) {
        return;
    }
    g_running = 0;
    if (g_now != NULL && g_now->leave != NULL) {
        g_now->leave();
    }
    g_now = NULL;
    acc_pad_reset();
    acc_pad_learn_stop();
    acc_message_forget();
    for (i = 0; i < GROUPS; i++) {
        if (k_groups[i]->off != NULL) {
            k_groups[i]->off();
        }
    }
}

void acc_frame(void)
{
    const AccScreen *found = NULL;
    int i, j, entering;

    if (!acc_on()) {
        let_go();
        g_nkey = 0;
        return;
    }
    acc_check_voice();
    if (!g_running) {
        g_running = 1;
        bw_input_set_filter(acc_pad_filter);
    }
    acc_message_frame();
    acc_season_tick();
    if (acc_world_trace != NULL) {
        acc_world_trace();
    }
    keys();
    acc_pad_run();
    acc_pad_learn_tick();
    for (i = 0; i < GROUPS; i++) {
        if (k_groups[i]->tick != NULL) {
            k_groups[i]->tick();
        }
    }
    for (i = 0; i < GROUPS && found == NULL; i++) {
        for (j = 0; k_groups[i]->screens != NULL && k_groups[i]->screens[j] != NULL; j++) {
            if (k_groups[i]->screens[j]->match()) {
                found = k_groups[i]->screens[j];
                break;
            }
        }
    }
    entering = found != g_now;
    if (entering) {
        if (g_now != NULL && g_now->leave != NULL) {
            g_now->leave();
        }
        g_now = found;
        acc_lines_screen(acc_message_last());
    }
    if (g_now != NULL) {
        g_now->poll(entering);
    }
}
