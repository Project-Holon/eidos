/*
 * engine/access/pad_learn.c -- a controller SDL does not know as a gamepad.
 *
 * Such a one gives the game nothing: SDL has no list of which of its numbered
 * buttons is A.  With speech on the player hears that, holds one of its buttons
 * for two seconds, and is asked for each control in turn; the answers become a
 * mapping of SDL's own kind, kept in settings.ini.  From then on it is a gamepad
 * like any other, Settings and the commands included.
 *
 * The joystick is read by the program around the module (host/sdl.c,
 * w2c_eidos_pad_learn); a build without that has none of this.
 */
#include "access.h"

#if defined(__wasm__)
#include <stdio.h>
#include <string.h>

#include "settings.h"
#include "ui_lang.h"
#include "wasm_host.h"

#define LOOK_EVERY 30           /* frames between two looks for a new one     */
#define HOLD_LOOKS 4            /* two seconds of them                        */
#define WAIT       480          /* frames a control is waited for             */

/* The mapping's names in SDL's words, and what the player hears.  A stick is
 * asked for one way; the other follows. */
static const struct { const char *sdl, *say; } k_step[] = {
    { "a", "A" }, { "b", "B" }, { "x", "X" }, { "y", "Y" },
    { "leftshoulder", "left shoulder button" }, { "rightshoulder", "right shoulder button" },
    { "back", "Select" }, { "start", "Start" },
    { "dpup", "D-pad up" }, { "dpdown", "D-pad down" }, { "dpleft", "D-pad left" }, { "dpright", "D-pad right" },
    { "lefttrigger", "left trigger" }, { "righttrigger", "right trigger" },
    { "lefty", "left stick up" }, { "leftx", "left stick right" },
    { "righty", "right stick up" }, { "rightx", "right stick right" },
};
#define STEPS ((int)(sizeof k_step / sizeof k_step[0]))
#define STICK 14                /* the first of the sticks                    */

static struct {
    int known;                  /* the settings' own mappings were given to SDL */
    int look, held;
    int step;                   /* 1 to STEPS while it is being set up        */
    int wait, rest;
    char told[64];              /* the controller that was spoken of          */
    char used[STEPS][8];
    char map[600];
} g;

static void ask(void)
{
    g.wait = 0;
    g.rest = 1;
    acc_sayf(ACC_QUEUE, ui_trf("Now %s"), ui_tr(k_step[g.step - 1].say));
}

static void done(void)
{
    g.step = 0;
    if (g.used[0][0] != '\0' && bw_host_pad_learn(BW_PAD_LEARN_ADD, g.map, sizeof g.map) == 1) {
        eidos_settings_controller_add(g.map);
        (void)eidos_settings_commit();
        acc_say(ACC_QUEUE, ui_tr("The controller is set up."));
    } else {
        acc_say(ACC_QUEUE, ui_tr("The controller was not set up."));
    }
}

/* "+a1" for the right of a stick is its axis, "-a1" its axis turned round; up is the other way. */
static void answer(const char *control)
{
    const int i = g.step - 1, n = (int)strlen(g.map);
    char axis[8];

    if (i < STICK) {
        snprintf(g.map + n, sizeof g.map - (size_t)n, "%s:%s,", k_step[i].sdl, control);
    } else if (control[0] == '+' || control[0] == '-') {
        const int up = (i - STICK) % 2 == 0;

        snprintf(axis, sizeof axis, "%s", control + 1);
        snprintf(g.map + n, sizeof g.map - (size_t)n, "%s:%s%s,", k_step[i].sdl, axis, (control[0] == '-') == up ? "" : "~");
    }
}

static void step(void)
{
    char control[8] = "";
    int i;

    if (g.rest) {
        /* the last one is let go first */
        g.rest = bw_host_pad_learn(g.step == 1 && g.wait == 0 ? BW_PAD_LEARN_REST : BW_PAD_LEARN_FREE, NULL, 0) != 1;
        return;
    }
    if (bw_host_pad_learn(BW_PAD_LEARN_PRESSED, control, sizeof control) == 1) {
        for (i = 0; i < g.step - 1 && strcmp(g.used[i], control) != 0; i++) {
        }
        if (i < g.step - 1) {
            g.rest = 1;
            acc_say(ACC_NOW, ui_tr("That one is taken."));
            ask();
            return;
        }
        snprintf(g.used[g.step - 1], sizeof g.used[0], "%s", control);
        answer(control);
        acc_hush();
    } else if (++g.wait < WAIT) {
        return;
    } else if (g.step == 1) {
        done();                 /* nobody answers */
        return;
    } else {
        acc_say(ACC_QUEUE, ui_tr("Left out."));
    }
    if (++g.step > STEPS) {
        done();
    } else {
        ask();
    }
}

void acc_pad_learn_tick(void)
{
    char name[64] = "";
    int i, now;

    if (!g.known) {
        g.known = 1;
        for (i = 0; eidos_settings_controller(i)[0] != '\0'; i++) {
            snprintf(g.map, sizeof g.map, "%s", eidos_settings_controller(i));
            (void)bw_host_pad_learn(BW_PAD_LEARN_KNOWN, g.map, sizeof g.map);
        }
    }
    if (g.step > 0) {
        step();
        return;
    }
    if (++g.look < LOOK_EVERY) {
        return;
    }
    g.look = 0;
    now = bw_host_pad_learn(BW_PAD_LEARN_LOOK, name, sizeof name);
    if (now == 0) {
        g.told[0] = '\0';
        g.held = 0;
        return;
    }
    if (strcmp(name, g.told) != 0) {
        snprintf(g.told, sizeof g.told, "%s", name);
        acc_sayf(ACC_QUEUE, ui_trf("The game does not know this controller: %s. Hold one of its buttons for two seconds to set it up."),
                 name);
    }
    g.held = now == 2 ? g.held + 1 : 0;
    if (g.held == HOLD_LOOKS) {
        g.held = 0;
        g.map[0] = '\0';
        memset(g.used, 0, sizeof g.used);
        g.step = 1;
        acc_say(ACC_NOW, ui_tr("Press each control as it is asked for. For one it does not have, wait."));
        ask();
    }
}

void acc_pad_learn_stop(void)
{
    g.step = g.held = 0;
}
#else
void acc_pad_learn_tick(void) { }
void acc_pad_learn_stop(void) { }
#endif
