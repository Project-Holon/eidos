/*
 * engine/access/pad.c -- the commands on a gamepad: hold the left trigger, then a button; or the right stick.
 *
 * A command of the pad is a command key (binds.c has the list, and what each is
 * on): the press is handed on as that key.  So what a command does is written
 * once, and the help is read from the list.  Some are on a control by itself,
 * the right stick above all, which the game does not use.
 *
 * As shipped the left trigger is a second L.  With speech on it is the commands'
 * alone, and L is the shoulder button, which the game gets at once as ever
 * (eidos_platform_speech_trigger).  While the trigger is held, every button
 * under it is kept from the game (the filter, sdk/input.h).  Another control
 * can hold them: "Speech commands", Settings > Accessibility.
 *
 * On a pad without that trigger, or when the player put it on something else, L
 * holds them.  Pressed and let go alone, the game and the interface get L as it
 * comes up; held, it is kept from them too.  The keyboard's key for L is not:
 * the keyboard has keys of its own for the commands.
 */
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "access.h"
#include "input.h"
#include "platform.h"
#include "settings.h"
#include "ui_lang.h"

#define TAP_FRAMES 60           /* L held longer than this is no press of L   */
#define TAP_HOLD   2            /* frames the game gets a tapped L            */
#define RESET      (BW_KEY_L | BW_KEY_R | BW_KEY_START | BW_KEY_SELECT)     /* the game's own soft reset */

static struct {
    int off;                    /* F7: the commands are off                   */
    int down;                   /* L, or the button for it, is held           */
    int used;                   /* and something was pressed with it          */
    int frames, tap;
    int more;                   /* R was pressed in this hold                 */
    int rested;                 /* L was up since the pad was plugged in      */
    int broke;                  /* frames since a pad went or a key was being bound */
    u32 last, hide;
    u32 ctl[2];                 /* the pad's controls last frame              */
    unsigned at;                /* ACC_AT_* last frame                        */
    struct { int kind, index; u32 button; } want[8];     /* presses to be answered by acc_pad_run */
    int n;
} g_pad;

int acc_pad_test_held;

/* The button bound to "Speech commands", -1 when it is on nothing. */
static int own_button(void)
{
    int i, s, kind, index;

    for (i = eidos_settings_button_count() - 1; i >= 0; i--) {
        if (eidos_settings_button(i)->mask != EIDOS_PAD_SPEECH) {
            continue;
        }
        for (s = 0; s < EIDOS_BIND_SLOTS; s++) {
            if (eidos_settings_get_key(i, s) != 0
                || (eidos_settings_get_pad(i, s, &kind, &index) == 0 && kind >= 0)) {
                return i;
            }
        }
        return -1;
    }
    return -1;
}

static void want(u32 button, int kind, int index)
{
    if (g_pad.n < (int)(sizeof g_pad.want / sizeof g_pad.want[0])) {
        g_pad.want[g_pad.n].button = button;
        g_pad.want[g_pad.n].kind = kind;
        g_pad.want[g_pad.n++].index = index;
    }
}

/* Where the player is, for the commands of one place only. */
static unsigned places(void)
{
    unsigned at = 0;
    int i;

    for (i = 0; i < acc_group_count(); i++) {
        if (acc_group_at(i)->at != NULL) {
            at |= acc_group_at(i)->at();
        }
    }
    return at;
}

/* The controls pressed this frame that have a command by themselves. */
static void controls(const u32 ctl[2], int count)
{
    int w, i;

    for (w = 0; w < 2; w++) {
        const u32 fresh = count && g_pad.broke == 0 ? ctl[w] & ~g_pad.ctl[w] : 0u;

        g_pad.ctl[w] = ctl[w];
        for (i = 0; i < 32 && fresh != 0; i++) {
            const int kind = w == 0 ? EIDOS_PADBIND_BUTTON : (i & 1) != 0 ? EIDOS_PADBIND_AXIS_NEG : EIDOS_PADBIND_AXIS_POS;
            const int index = w == 0 ? i : i / 2;

            if ((fresh >> i & 1u) != 0 && acc_bind_on(kind, index, g_pad.at) >= 0) {
                want(0, kind, index);
            }
        }
    }
}

u32 acc_pad_filter(u32 held, u32 pad, u32 flags, const u32 ctl[2])
{
    const int own = own_button() >= 0 || eidos_settings_speech_trigger();
    const int down = own ? (flags & BW_PAD_SPEECH) != 0 || acc_pad_test_held : (pad & BW_KEY_L) != 0;
    int on;
    u32 fresh = held & ~g_pad.last & BW_KEY_GAME & ~(u32)BW_KEY_L, out;

    /* A worn trigger, or one of a controller that rests half way, is L held for ever: every
     * button would be hidden from the game.  L counts once it has been seen up. */
    if (down && (flags & BW_PAD_NEW) != 0) {
        g_pad.used = 1;                 /* the end of this hold is no press either */
    }
    g_pad.rested = !down || (g_pad.rested && (flags & BW_PAD_NEW) == 0);
    on = !g_pad.off && down && g_pad.rested;
    g_pad.last = held;
    g_pad.broke = (flags & BW_PAD_GONE) != 0 ? 4 : g_pad.broke > 0 ? g_pad.broke - 1 : 0;
    if (on && !g_pad.down) {
        g_pad.used = g_pad.frames = g_pad.more = 0;
    }
    if (g_pad.broke > 0) {
        g_pad.used = 1;                 /* its end is not the player's */
    }
    if (!on && g_pad.down && !own && !g_pad.used && g_pad.frames < TAP_FRAMES) {
        g_pad.tap = TAP_HOLD;
    }
    g_pad.down = on;
    if (on) {
        g_pad.frames++;
        if ((held & RESET) == RESET) {
            g_pad.used = 1;
            g_pad.n = 0;
            return held;
        }
        g_pad.hide = BW_KEY_GAME;
        if (g_pad.broke > 0) {
            fresh = 0;
        }
        controls(ctl, 0);
        while (fresh != 0) {
            const u32 b = fresh & (0u - fresh);

            fresh ^= b;
            g_pad.used = 1;
            want(b, 0, 0);
        }
    } else {
        /* what was pressed under L stays hidden until it is let go, so
         * letting L go first does not make the player walk or talk */
        g_pad.hide &= held;
        controls(ctl, !g_pad.off);
    }
    out = held & ~g_pad.hide;
    if (g_pad.tap > 0) {
        g_pad.tap--;
        out |= BW_KEY_L;
    }
    return out;
}

void acc_pad_enable(int on)
{
    g_pad.off = !on;
}

void acc_pad_reset(void)
{
    const int off = g_pad.off;

    memset(&g_pad, 0, sizeof g_pad);
    g_pad.off = off;
    bw_input_set_filter(NULL);
}

/* ---- the commands --------------------------------------------------- */

void acc_pad_run(void)
{
    const int n = g_pad.n;
    int k;

    g_pad.n = 0;
    g_pad.at = places();
    for (k = 0; k < n; k++) {
        const u32 b = g_pad.want[k].button;
        const int i = b != 0 ? acc_bind_under(b, g_pad.at, g_pad.more)
                             : acc_bind_on(g_pad.want[k].kind, g_pad.want[k].index, g_pad.at);

        if (b == BW_KEY_R) {
            g_pad.more = 1;             /* a second press goes on from it (AccBind.more) */
        }
        if (i < 0) {
            continue;
        }
        if (acc_bind(i)->key == ACC_KEY_HUSH) {
            acc_hush();
        } else if (acc_bind(i)->key == ACC_KEY_PADHELP) {
            acc_pad_help();
        } else {
            acc_command(acc_bind(i)->key, acc_bind(i)->mods);
        }
    }
}

const char *acc_pad_holder(char *out, int cap)
{
    if (own_button() >= 0) {
        return acc_pad_names(EIDOS_PAD_SPEECH, 1, out, cap);
    }
    return eidos_settings_speech_trigger() ? acc_pad_control(EIDOS_PADBIND_AXIS_POS, ACC_LEFT_TRIGGER, out, cap)
                                           : acc_pad_names(EIDOS_PAD_L, 1, out, cap);
}

/* The commands of this screen, those of one place first: by themselves, then with the trigger held. */
void acc_pad_help(void)
{
    const unsigned at = places();
    char name[128], hold[96], line[1600];
    int held, pass, i, n = 0;

    for (held = 0; held < 2; held++) {
        if (held && n < (int)sizeof line) {
            n += snprintf(line + n, sizeof line - (size_t)n, "%s", n > 0 ? " " : "");
        }
        if (held && n < (int)sizeof line) {
            n += snprintf(line + n, sizeof line - (size_t)n, ui_trf("Hold %s, and press:"),
                          acc_pad_holder(hold, (int)sizeof hold));
        }
        for (pass = 0; pass < 2; pass++) {
            for (i = 0; i < ACC_BINDS && n < (int)sizeof line; i++) {
                const AccBind *b = acc_bind(i);

                if (pass == 0 ? (b->at & at) == 0 : b->at != 0) {
                    continue;
                }
                name[0] = '\0';
                if (!held) {
                    if (b->kind >= 0 && acc_bind_on(b->kind, b->index, at) == i) {
                        (void)acc_bind_control_name(b->kind, b->index, name, (int)sizeof name);
                    }
                } else if (acc_bind_is(i, at)) {
                    (void)acc_bind_held_name(i, 0, name, (int)sizeof name);
                } else if (b->more != 0 && (at & ACC_AT_FIELD) != 0) {
                    (void)acc_bind_held_name(i, 1, name, (int)sizeof name);
                }
                if (name[0] != '\0') {
                    n += snprintf(line + n, sizeof line - (size_t)n, "%s%s: %s.", n > 0 ? " " : "", name, ui_tr(acc_bind_what(i, at)));
                }
            }
        }
    }
    acc_say(ACC_NOW, line);
}
