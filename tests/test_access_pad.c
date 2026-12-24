/*
 * tests/test_access_pad.c -- the gamepad's speech commands (engine/access/pad.c)
 * behind the input layer (sdk/input.c): what the game sees of L and the
 * buttons under it, and which command each press gives.  No game data.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "access.h"
#include "hooks.h"
#include "port.h"
#include "input.h"
#include "platform.h"
#include "port_test.h"
#include "settings.h"

static char g_did[1600];
static int g_bound;             /* "Speech commands" is on a control of its own */
static int g_trigger;           /* the left trigger holds, as shipped */
static int g_nintendo;          /* the four face buttons as on Nintendo's pads */

int acc_on(void) { return 1; }
void acc_say(unsigned how, const char *s) { (void)how; snprintf(g_did + strlen(g_did), sizeof g_did - strlen(g_did), "%s|", s); }
void acc_hush(void) { acc_say(0, "hush"); }
void acc_command(int key, unsigned mods)
{
    char s[32];

    snprintf(s, sizeof s, "%s%d", (mods & ACC_MOD_SHIFT) != 0 ? "shift " : "", key);
    acc_say(0, s);
}
static unsigned g_at;           /* where the player is */
static unsigned at(void) { return g_at; }
static const AccGroup k_group = { "test", NULL, NULL, NULL, NULL, NULL, at };
int acc_group_count(void) { return 1; }
const AccGroup *acc_group_at(int i) { return i == 0 ? &k_group : NULL; }
const char *acc_pad_control(int kind, int index, char *out, int cap)
{
    static const char *const k[] = { "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "LB", "RB" };

    snprintf(out, (size_t)cap, "%s", kind == 0 ? k[index] : index == 4 ? "LT" : "RT");
    return out;
}
const char *acc_pad_names(u32 mask, int all, char *out, int cap)
{
    snprintf(out, (size_t)cap, "%s", mask == EIDOS_PAD_L ? all ? "LB or LT" : "LB" : mask == EIDOS_PAD_SPEECH ? "LT" : "?");
    return out;
}
const char *ui_tr(const char *en) { return en; }
const char *ui_trf(const char *en) { return en; }
void acc_sayf(unsigned how, const char *fmt, ...)
{
    char s[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    acc_say(how, s);
}

/* The bindings as shipped (engine/platform/platform.c), by SDL's numbers. */
static const struct { EidosButtonInfo b; int kind[2], index[2]; } k_buttons[] = {
    { { EIDOS_PAD_A, "a", "A" }, { 0, -1 }, { 0, 0 } }, { { EIDOS_PAD_B, "b", "B" }, { 0, -1 }, { 1, 0 } },
    { { EIDOS_PAD_X, "x", "X" }, { 0, -1 }, { 2, 0 } }, { { EIDOS_PAD_Y, "y", "Y" }, { 0, -1 }, { 3, 0 } },
    { { EIDOS_PAD_L, "l", "L" }, { 0, 1 }, { 9, 4 } }, { { EIDOS_PAD_R, "r", "R" }, { 0, 1 }, { 10, 5 } },
    { { EIDOS_PAD_START, "start", "Start" }, { 0, -1 }, { 6, 0 } }, { { EIDOS_PAD_SELECT, "select", "Select" }, { 0, -1 }, { 4, 0 } },
    { { EIDOS_PAD_UP, "up", "Up" }, { 0, 2 }, { 11, 1 } }, { { EIDOS_PAD_DOWN, "down", "Down" }, { 0, 1 }, { 12, 1 } },
    { { EIDOS_PAD_LEFT, "left", "Left" }, { 0, 2 }, { 13, 0 } }, { { EIDOS_PAD_RIGHT, "right", "Right" }, { 0, 1 }, { 14, 0 } },
    { { EIDOS_PAD_SPEECH, "speech", "Speech commands" }, { -1, -1 }, { 0, 0 } },
};
#define BUTTONS ((int)(sizeof k_buttons / sizeof k_buttons[0]))
int eidos_settings_button_count(void) { return BUTTONS; }
const EidosButtonInfo *eidos_settings_button(int i) { return i >= 0 && i < BUTTONS ? &k_buttons[i].b : NULL; }
int eidos_settings_get_key(int b, int s) { (void)b; (void)s; return 0; }
int eidos_settings_get_pad(int b, int s, int *kind, int *index)
{
    const int own = b == BUTTONS - 1 && g_bound && s == 0;

    *kind = own ? 1 : s < 2 ? k_buttons[b].kind[s] : -1;
    *index = own ? 4 : s < 2 ? k_buttons[b].index[s] ^ (g_nintendo && b < 4 && s == 0) : 0;
    return 0;
}
int eidos_settings_speech_trigger(void) { return g_trigger; }
static u32 g_ctl[2];            /* the pad's own controls, held till changed */

/* One frame with `pad` held on a gamepad and `keys` on the keyboard: what the game reads. */
static u32 frame(u32 pad, u32 keys, u32 flags)
{
    BwInputState s, now;

    memset(&s, 0, sizeof s);
    s.buttons = pad | keys;
    s.pad = pad;
    s.pad_flags = flags;
    s.pad_ctl[0] = g_ctl[0];
    s.pad_ctl[1] = g_ctl[1];
    bw_input_set_host(&s);
    bw_input_frame();
    acc_pad_run();
    bw_input_current(&now);
    return now.buttons;
}

/* The frames in which the game sees L, over `n` frames with nothing held. */
static int taps(int n)
{
    int k = 0;

    while (n-- > 0) {
        k += (frame(0, 0, 0) & BW_KEY_L) != 0;
    }
    return k;
}

static void did(const char *what, const char *want)
{
    if (strcmp(g_did, want) != 0) {
        printf("%s: got \"%s\", want \"%s\"\n", what, g_did, want);
    }
    BW_CHECK_EQ(what, strcmp(g_did, want), 0);
    g_did[0] = '\0';
}

int main(void)
{
    int i;

    bw_port_reset();
    bw_input_reset();
    bw_input_set_filter(acc_pad_filter);
    g_at = ACC_AT_BATTLE;
    (void)frame(0, 0, 0);

    BW_CHECK_EQ("A is the game's", frame(BW_KEY_A, 0, 0), BW_KEY_A);
    (void)frame(0, 0, 0);

    /* L alone: as it comes up, for two frames */
    for (i = 0; i < 5; i++) {
        BW_CHECK_EQ("L waits", frame(BW_KEY_L, 0, 0), 0u);
    }
    BW_CHECK_EQ("the interface does not see it either", bw_input_player_buttons(), 0u);
    BW_CHECK_EQ("the raw word does", bw_input_raw_buttons(), BW_KEY_L);
    BW_CHECK_EQ("L let go: a press", taps(10), 2);
    did("no command", "");
    for (i = 0; i < 100; i++) {
        (void)frame(BW_KEY_L, 0, 0);
    }
    BW_CHECK_EQ("held long and let go: nothing", taps(10), 0);

    /* L and a button; both in one frame too */
    (void)frame(BW_KEY_L, 0, 0);
    BW_CHECK_EQ("the button is hidden", frame(BW_KEY_L | BW_KEY_UP, 0, 0), 0u);
    (void)frame(BW_KEY_L, 0, 0);
    (void)frame(BW_KEY_L | BW_KEY_DOWN, 0, 0);
    did("the place's own", "11|shift 11|");
    BW_CHECK_EQ("L let go first: still hidden", frame(BW_KEY_DOWN, 0, 0), 0u);
    BW_CHECK_EQ("and no press of L", taps(10), 0);
    BW_CHECK_EQ("the next press is the game's", frame(BW_KEY_DOWN, 0, 0), BW_KEY_DOWN);
    (void)frame(0, 0, 0);
    BW_CHECK_EQ("together", frame(BW_KEY_L | BW_KEY_B, 0, 0), 0u);
    did("every screen's", "hush|");
    (void)taps(3);

    /* walking, then L: the walk stops, and is no command */
    BW_CHECK_EQ("walks", frame(BW_KEY_LEFT, 0, 0), BW_KEY_LEFT);
    BW_CHECK_EQ("stands", frame(BW_KEY_LEFT | BW_KEY_L, 0, 0), 0u);
    did("held from before", "");
    (void)taps(5);

    /* the game's own reset */
    (void)frame(BW_KEY_L | BW_KEY_R, 0, 0);
    BW_CHECK_EQ("L R START SELECT", frame(BW_KEY_L | BW_KEY_R | BW_KEY_START | BW_KEY_SELECT, 0, 0),
                BW_KEY_L | BW_KEY_R | BW_KEY_START | BW_KEY_SELECT);
    BW_CHECK_EQ("no press after it", taps(5), 0);
    g_did[0] = '\0';

    /* unplugged while L is held; a press that went to a rebind */
    (void)frame(BW_KEY_L, 0, 0);
    BW_CHECK_EQ("the pad is gone", frame(0, 0, BW_PAD_GONE), 0u);
    BW_CHECK_EQ("that is no press of L", taps(10), 0);
    (void)frame(0, 0, BW_PAD_GONE);
    (void)frame(BW_KEY_L, 0, 0);
    BW_CHECK_EQ("L bound just now", taps(10), 0);
    (void)frame(BW_KEY_L, 0, 0);
    BW_CHECK_EQ("L works again", taps(10), 2);

    /* the keyboard's L is at once, and holds nothing back */
    BW_CHECK_EQ("the keyboard's L", frame(0, BW_KEY_L, 0), BW_KEY_L);
    BW_CHECK_EQ("with an arrow", frame(0, BW_KEY_L | BW_KEY_UP, 0), BW_KEY_L | BW_KEY_UP);
    did("no command either", "");
    (void)taps(5);

    /* the right stick: its lines, on the walk too; one flick one press */
    g_ctl[1] = 1u << 6;
    for (i = 0; i < 5; i++) {
        (void)frame(0, 0, 0);
    }
    did("stick down", "55|");
    g_ctl[1] = 0;
    g_at = ACC_AT_WALK | ACC_AT_GEAR | ACC_AT_FIELD;
    (void)frame(0, 0, 0);
    g_ctl[1] = 1u << 4;
    (void)frame(0, 0, 0);
    did("stick right on the walk", "shift 55|");
    g_ctl[1] = 0;

    /* the left stick's click: the money, in the menus and shops alone */
    g_ctl[0] = 1u << 7;
    (void)frame(0, 0, 0);
    did("no money on the walk", "");
    g_ctl[0] = 0;
    g_at = ACC_AT_MENU;
    (void)frame(0, 0, 0);
    (void)frame(0, 0, 0);
    g_ctl[0] = 1u << 7;
    (void)frame(0, 0, 0);
    did("the money in a menu", "shift 16|");
    g_ctl[0] = 0;
    (void)frame(0, 0, 0);
    g_at = ACC_AT_WALK | ACC_AT_GEAR | ACC_AT_FIELD;
    (void)frame(0, 0, 0);

    /* L and R: the C-Gear, and what follows it */
    (void)frame(BW_KEY_L, 0, 0);
    (void)frame(BW_KEY_L | BW_KEY_R, 0, 0);
    (void)frame(BW_KEY_L, 0, 0);
    (void)frame(BW_KEY_L | BW_KEY_LEFT, 0, 0);
    (void)frame(BW_KEY_L, 0, 0);
    (void)frame(BW_KEY_L | BW_KEY_B, 0, 0);
    did("after L and R", "10|shift 10|17|");
    (void)taps(5);

    acc_bind_words(ACC_BIND_BOARD, g_did, (int)sizeof g_did);
    did("the news board", "hold LB or LT and press RB, then B");
    g_at = 0;
    (void)frame(0, 0, 0);

    /* a trigger that rests half way: L since the pad was plugged in is nobody's hold */
    BW_CHECK_EQ("the game sees it", frame(BW_KEY_L, 0, BW_PAD_NEW), BW_KEY_L);
    BW_CHECK_EQ("and the other buttons", frame(BW_KEY_L | BW_KEY_UP, 0, 0), BW_KEY_L | BW_KEY_UP);
    did("no command from it", "");
    BW_CHECK_EQ("once up", frame(0, 0, 0), 0u);
    BW_CHECK_EQ("it holds", frame(BW_KEY_L | BW_KEY_UP, 0, 0), 0u);
    did("the line before", "54|");
    BW_CHECK_EQ("another pad comes while L is held", frame(BW_KEY_L, 0, BW_PAD_NEW), 0u);
    BW_CHECK_EQ("no press of L after it", taps(10), 0);
    BW_CHECK_EQ("a command key", acc_bind_key(14), 1);
    BW_CHECK_EQ("no command key", acc_bind_key(27), 0);

    /* what is held when a capture ends is no command */
    (void)frame(0, 0, BW_PAD_GONE);
    g_ctl[1] = 1u << 6;
    (void)frame(0, 0, 0);
    did("the stick just bound", "");
    g_ctl[1] = 0;
    for (i = 0; i < 6; i++) {
        (void)frame(0, 0, 0);
    }

    /* a control of its own */
    g_at = ACC_AT_BATTLE;
    (void)frame(0, 0, 0);
    g_bound = 1;
    BW_CHECK_EQ("L is at once", frame(BW_KEY_L, 0, 0), BW_KEY_L);
    (void)frame(0, 0, 0);
    (void)frame(0, 0, BW_PAD_SPEECH);
    BW_CHECK_EQ("the control hides", frame(BW_KEY_UP, 0, BW_PAD_SPEECH), 0u);
    did("and gives the command", "11|");
    BW_CHECK_EQ("no press of L from it", taps(10), 0);
    acc_pad_help();
    did("the help", "right stick down: the next line of what the screen shows. right stick up: the line before. right stick right: the next section. "
                    "right stick left: the section before. Hold LT, and press: D-pad up: your side's HP and condition. D-pad down: the foe's side. "
                    "D-pad right: the next section. D-pad left: the section before. Back: the last line again. B: stop speaking. "
                    "Start: this help. RB: game speed, multiplayer and mod status.|");
    g_at = ACC_AT_WALK | ACC_AT_GEAR | ACC_AT_FIELD;
    acc_pad_help();
    BW_CHECK_EQ("with the C-Gear the status is after RB", strstr(g_did, "RB, then Y: game speed, multiplayer and mod status.") != NULL, 1);
    BW_CHECK_EQ("and RB is the C-Gear", strstr(g_did, "RB: the C-Gear's next part.") != NULL, 1);
    g_did[0] = '\0';
    g_bound = 0;

    /* as shipped: the left trigger holds, and L is at once */
    g_trigger = 1;
    g_at = ACC_AT_WALK | ACC_AT_FIELD;
    (void)frame(0, 0, 0);
    BW_CHECK_EQ("the shoulder button is L", frame(BW_KEY_L, 0, 0), BW_KEY_L);
    BW_CHECK_EQ("and holds nothing back", frame(BW_KEY_L | BW_KEY_A, 0, 0), BW_KEY_L | BW_KEY_A);
    (void)frame(0, 0, 0);
    did("no command from it", "");
    BW_CHECK_EQ("the trigger hides A", frame(BW_KEY_A, 0, BW_PAD_SPEECH), 0u);
    (void)frame(0, 0, BW_PAD_SPEECH);
    (void)frame(BW_KEY_X, 0, BW_PAD_SPEECH);
    (void)frame(0, 0, BW_PAD_SPEECH);
    (void)frame(BW_KEY_Y, 0, BW_PAD_SPEECH);
    did("directions, walk there, where", "14|shift 14|19|");
    BW_CHECK_EQ("no press of L from the trigger", taps(10), 0);
    acc_bind_words(13, g_did, (int)sizeof g_did);
    did("walk there is on the left button", "hold LT and press X");
    /* Nintendo's pads: X is above and Y on the left */
    g_nintendo = 1;
    (void)frame(BW_KEY_A, 0, BW_PAD_SPEECH);
    (void)frame(0, 0, BW_PAD_SPEECH);
    (void)frame(BW_KEY_Y, 0, BW_PAD_SPEECH);
    (void)frame(0, 0, BW_PAD_SPEECH);
    (void)frame(BW_KEY_X, 0, BW_PAD_SPEECH);
    (void)taps(3);
    did("the same places", "14|shift 14|19|");
    acc_bind_words(13, g_did, (int)sizeof g_did);
    did("by its place, SDL's third", "hold LT and press X");
    g_nintendo = 0;
    g_trigger = 0;

    /* F7, and speech off in the middle of a hold */
    acc_pad_enable(0);
    BW_CHECK_EQ("F7: L is the game's", frame(BW_KEY_L | BW_KEY_UP, 0, 0), BW_KEY_L | BW_KEY_UP);
    (void)frame(0, 0, 0);
    acc_pad_enable(1);
    (void)frame(BW_KEY_L, 0, 0);
    acc_pad_reset();
    BW_CHECK_EQ("speech off gives all back", frame(BW_KEY_L | BW_KEY_UP, 0, 0), BW_KEY_L | BW_KEY_UP);
    BW_REPORT("test_access_pad");
}
