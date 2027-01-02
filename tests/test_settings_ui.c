/*
 * tests/test_settings_ui.c -- the settings screen's model (tabs, rows,
 * navigation, value changes, defaults, commit, the Multiplayer tab's views)
 * with no platform.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port_test.h"
#include "g3d.h"
#include "hw3d.h"
#include "settings.h"
#include "settings_ui.h"
#include "mp.h"
#include "mod_net.h"

void bw_set_save_dir(const char *path);   /* sdk/save.h */

void bw_mod_title_open_multiplayer(void);

#define INI "test_settings_ui_work.ini"

#define A 0x1u
#define B 0x2u
#define RIGHT 0x10u
#define LEFT 0x20u
#define UP 0x40u
#define DOWN 0x80u
#define R 0x100u
#define L 0x200u

/* sdk/mod_title.h: the screen is opened from the field menu, and closed */
void bw_ingame_settings_begin(void);
void bw_ingame_settings_end(void);

static char g_label[64];
static char g_value[64];

static void row(int i)
{
    eidos_sui_row_text(i, g_label, sizeof g_label, g_value, sizeof g_value);
}

static int press(unsigned b)
{
    eidos_sui_input(0, 0);
    return eidos_sui_input(b, b);
}

/* The lobby's last row is Leave: the cursor on it. */
static void to_leave(void)
{
    int i;

    for (i = 0; i < 40; i++) {
        row(eidos_sui_cursor_row());
        if (strcmp(g_label, "Leave") == 0) {
            return;
        }
        press(DOWN);
    }
}

/* Leave in a co-op lobby asks first: No is chosen, B is no, only the other
 * answer leaves, and a session that ends takes the question with it. */
static void test_leave(int host)
{
    char help[96], names[3][20];
    int active = -1;

    bw_mp_attach(host, "ABC123");
    bw_mod_title_open_multiplayer();
    eidos_sui_enter();
    to_leave();
    BW_CHECK_EQ("the lobby has Leave", strcmp(g_label, "Leave"), 0);
    press(A);
    row(0);
    BW_CHECK_EQ("Leave asks", strcmp(g_label, "Leave this co-op game?"), 0);
    row(1);
    BW_CHECK_EQ("Stay is chosen", strcmp(g_value, "Stay"), 0);
    eidos_sui_help_line(0, help, sizeof help);
    BW_CHECK_EQ("what it means for this player",
                strcmp(help, host ? "This ends the game for everyone." : "You can rejoin with the same code."), 0);
    BW_CHECK_EQ("two answers", eidos_sui_row_choices(1, &active, names), 2);
    BW_CHECK_EQ("Leave, Stay", strcmp(names[0], "Leave") == 0 && strcmp(names[1], "Stay") == 0 && active == 1, 1);
    press(A);
    BW_CHECK_EQ("A on Stay stays", (int)bw_mp_state(), (int)BW_MP_LOBBY);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("on Leave again", strcmp(g_label, "Leave"), 0);
    press(A);
    press(LEFT);
    press(B);
    BW_CHECK_EQ("B stays, whatever is chosen", (int)bw_mp_state(), (int)BW_MP_LOBBY);
    press(A);
    eidos_sui_touch(1, 1);
    BW_CHECK_EQ("a touch on Stay stays", (int)bw_mp_state(), (int)BW_MP_LOBBY);
    press(A);
    press(LEFT);
    row(1);
    BW_CHECK_EQ("left: Leave is chosen", strcmp(g_value, "Leave"), 0);
    press(A);
    BW_CHECK_EQ("A on Leave leaves", (int)bw_mp_state(), (int)BW_MP_OFF);
    row(1);
    BW_CHECK_EQ("back on the first view", strcmp(g_label, "Leave") != 0, 1);
    eidos_sui_leave();

    /* the session ends while the question is up */
    bw_mp_attach(host, "ABC123");
    bw_mod_title_open_multiplayer();
    eidos_sui_enter();
    to_leave();
    press(A);
    bw_mp_on_net(0, BW_MOD_NET_PORT_ENDED, "removed", 7);
    eidos_sui_input(0, 0);
    row(0);
    BW_CHECK_EQ("the question went with the session", strcmp(g_label, "Leave this co-op game?") != 0, 1);
    BW_CHECK_EQ("no grey bar of a question", eidos_sui_has_back(), 0);
    bw_mp_leave();
    eidos_sui_leave();
}

/* (the C library's own environment, which the settings read) */
static void settings_env(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value);
#else
    if (value[0] == '\0') {
        (void)unsetenv(name);
    } else {
        (void)setenv(name, value, 1);
    }
#endif
}

int main(void)
{
    int r, i, first, shown, total;
    char help[96];
    /* the multiplayer games listed are the test's own (none) */
    bw_set_save_dir("test_settings_ui_tmp");
    remove(INI);
    eidos_settings_set_path(INI);
    eidos_settings_load();
    eidos_sui_enter();

    /* The screen opens on a tab: no list of sections, no grey bar. */
    BW_CHECK_EQ("seven tabs", eidos_sui_tab_count(), 7);
    BW_CHECK_EQ("the first tab", eidos_sui_tab(), 0);
    BW_CHECK_EQ("its name", strcmp(eidos_sui_tab_name(0), "Display"), 0);
    BW_CHECK_EQ("the last tab", strcmp(eidos_sui_tab_name(6), "Extras"), 0);
    BW_CHECK_EQ("no grey bar", eidos_sui_has_back(), 0);
    row(0);
    BW_CHECK_EQ("the header is the tab", strcmp(g_label, "Display"), 0);
    BW_CHECK_EQ("display rows", eidos_sui_row_count(), 1 + 6);
    row(1);
    BW_CHECK_EQ("mode label", strcmp(g_label, "Window mode"), 0);
    BW_CHECK_EQ("mode value", strcmp(g_value, "Windowed"), 0);
    BW_CHECK_EQ("cursor on first row", eidos_sui_cursor_row(), 1);

    /* Right changes the choice and asks for a redraw. */
    eidos_sui_input(0, 0);
    r = eidos_sui_input(RIGHT, RIGHT);
    BW_CHECK_EQ("right redraws", r & EIDOS_SUI_REDRAW, EIDOS_SUI_REDRAW);
    BW_CHECK_EQ("mode changed", eidos_settings_get(EIDOS_OPT_DISPLAY_MODE), 1);
    BW_CHECK_EQ("dirty", eidos_settings_dirty(), 1);
    row(1);
    BW_CHECK_EQ("mode value text", strcmp(g_value, "Fullscreen"), 0);
    press(LEFT);
    BW_CHECK_EQ("mode back", eidos_settings_get(EIDOS_OPT_DISPLAY_MODE), 0);

    /* Down moves; the pixel scale and the 3D resolution step from auto. */
    press(DOWN);
    BW_CHECK_EQ("cursor moved", eidos_sui_cursor_row(), 2);
    row(2);
    BW_CHECK_EQ("pixel scale label", strcmp(g_label, "Pixel scale"), 0);
    BW_CHECK_EQ("pixel scale auto default", strcmp(g_value, "Auto"), 0);
    press(RIGHT);
    row(2);
    BW_CHECK_EQ("pixel scale 1x", strcmp(g_value, "1x"), 0);
    press(DOWN);
    row(3);
    BW_CHECK_EQ("resolution label", strcmp(g_label, "3D resolution"), 0);
    BW_CHECK_EQ("resolution auto default", strcmp(g_value, "Auto"), 0);
    press(RIGHT);
    row(3);
    BW_CHECK_EQ("resolution 1x", strcmp(g_value, "1x"), 0);
    press(DOWN);
    row(4);
    BW_CHECK_EQ("outlines label", strcmp(g_label, "3D outlines"), 0);
    BW_CHECK_EQ("outlines off by default", eidos_settings_get(EIDOS_OPT_OUTLINES), 0);
    press(DOWN);
    row(5);
    BW_CHECK_EQ("GPU drawing label", strcmp(g_label, "GPU drawing"), 0);
    BW_CHECK_EQ("GPU drawing on by default", eidos_settings_get(EIDOS_OPT_GPU_2D), 1);
    row(6);
    BW_CHECK_EQ("renderer label", strcmp(g_label, "Renderer"), 0);
    BW_CHECK_EQ("OpenGL by default", eidos_settings_get(EIDOS_OPT_RENDERER), 0);
    row(7);
    BW_CHECK_EQ("frame rate label", strcmp(g_label, "Frame rate"), 0);
    BW_CHECK_EQ("the display's by default", eidos_settings_get(EIDOS_OPT_FRAME_RATE), 1);
    row(8);
    BW_CHECK_EQ("vsync label", strcmp(g_label, "VSync"), 0);
    BW_CHECK_EQ("vsync on by default", eidos_settings_get(EIDOS_OPT_VSYNC), 1);

    /* The action row puts the defaults back. */
    press(DOWN);
    press(DOWN);
    press(DOWN);
    press(DOWN);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("defaults row", strcmp(g_label, "Restore defaults"), 0);
    press(A);
    BW_CHECK_EQ("defaults restored", eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 0);
    BW_CHECK_EQ("defaults restored: pixel scale",
                eidos_settings_get(EIDOS_OPT_DISPLAY_PIXEL_SCALE), 0);
    press(DOWN);
    BW_CHECK_EQ("the cursor wraps to the top", eidos_sui_cursor_row(), 1);

    /* R and L change the tab, and wrap. */
    r = press(R);
    BW_CHECK_EQ("R redraws", r & EIDOS_SUI_REDRAW, EIDOS_SUI_REDRAW);
    BW_CHECK_EQ("R: Layout", eidos_sui_tab(), 1);
    BW_CHECK_EQ("layout rows", eidos_sui_row_count(), 1 + 4);
    press(L);
    BW_CHECK_EQ("L: Display", eidos_sui_tab(), 0);
    press(L);
    BW_CHECK_EQ("L wraps to Extras", eidos_sui_tab(), 6);
    press(R);
    BW_CHECK_EQ("R wraps to Display", eidos_sui_tab(), 0);

    /* The shadows have a row only where the renderer draws them. */
    row(5);
    BW_CHECK_EQ("no shadows row", strcmp(g_label, "Shadows") != 0, 1);
    g3d_hw_gpu_features(G3D_SNAP_SUN);
    press(L);
    press(R);
    row(5);
    BW_CHECK_EQ("shadows label", strcmp(g_label, "Shadows"), 0);
    BW_CHECK_EQ("soft by default", strcmp(g_value, "Soft"), 0);
    press(DOWN);
    press(DOWN);
    press(DOWN);
    press(DOWN);
    BW_CHECK_EQ("on the shadows row", eidos_sui_cursor_row(), 5);
    press(RIGHT);
    BW_CHECK_EQ("sharp", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_SHARP);
    press(RIGHT);
    BW_CHECK_EQ("original", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_ORIGINAL);
    row(5);
    BW_CHECK_EQ("original text", strcmp(g_value, "Original"), 0);
    press(LEFT);
    press(LEFT);
    BW_CHECK_EQ("soft again", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_SOFT);
    row(6);
    BW_CHECK_EQ("intensity label", strcmp(g_label, "Shadow intensity"), 0);
    BW_CHECK_EQ("light by default", strcmp(g_value, "Light"), 0);
    press(DOWN);
    press(RIGHT);
    BW_CHECK_EQ("dark", eidos_settings_get(EIDOS_OPT_SHADOW_INTENSITY), 1);
    press(LEFT);
    BW_CHECK_EQ("light again", eidos_settings_get(EIDOS_OPT_SHADOW_INTENSITY), 0);
    row(7);
    BW_CHECK_EQ("light colour label", strcmp(g_label, "Light colour"), 0);
    BW_CHECK_EQ("full by default", strcmp(g_value, "Full colour"), 0);
    press(DOWN);
    press(RIGHT);
    BW_CHECK_EQ("half", eidos_settings_get(EIDOS_OPT_LIGHT_COLOUR), 1);
    press(LEFT);
    BW_CHECK_EQ("full again", eidos_settings_get(EIDOS_OPT_LIGHT_COLOUR), 0);
    press(DOWN);
    row(eidos_sui_cursor_row());        /* (the list may have moved up) */
    BW_CHECK_EQ("glow label", strcmp(g_label, "Glow"), 0);
    BW_CHECK_EQ("stronger by default", strcmp(g_value, "Stronger"), 0);
    press(UP);
    press(UP);
    press(UP);
    g3d_hw_gpu_features(0u);
    press(L);
    press(R);
    row(5);
    BW_CHECK_EQ("no shadows row again", strcmp(g_label, "Shadows") != 0, 1);

    /* The edges' smoothing: a row only where the renderer does it, off or on,
     * and on a console that has no time for it in a battle on the real map
     * three choices.  The counter's row is the one-screen layout's. */
    BW_CHECK_EQ("two screens: no counter", strcmp(g_label, "GPU drawing"), 0);
    eidos_settings_set(EIDOS_OPT_LAYOUT_ARRANGEMENT, EIDOS_LAYOUT_ONE);
    press(L);
    press(R);
    row(5);
    BW_CHECK_EQ("no anti-aliasing row: the counter's", strcmp(g_label, "FPS counter"), 0);
    BW_CHECK_EQ("off by default", strcmp(g_value, "Off"), 0);
    g3d_hw_gpu_features(G3D_SNAP_AA);
    press(L);
    press(R);
    row(5);
    BW_CHECK_EQ("anti-aliasing label", strcmp(g_label, "3D anti-aliasing"), 0);
    BW_CHECK_EQ("on by default", strcmp(g_value, "On"), 0);
    BW_CHECK_EQ("... in a battle too", eidos_settings_aa(1), 1);
    BW_CHECK_EQ("set off", eidos_settings_set(EIDOS_OPT_AA, 0), 0);
    BW_CHECK_EQ("... off everywhere", eidos_settings_aa(0) | eidos_settings_aa(1), 0);
    BW_CHECK_EQ("no third choice", (eidos_settings_set(EIDOS_OPT_AA, 2), eidos_settings_get(EIDOS_OPT_AA)) <= 1, 1);
    settings_env("EIDOS_BACKDROP_AA", "0");
    eidos_settings_set(EIDOS_OPT_AA, 0);
    row(5);
    BW_CHECK_EQ("a console: auto", strcmp(g_value, "Auto"), 0);
    BW_CHECK_EQ("... the field is smoothed", eidos_settings_aa(0), 1);
    BW_CHECK_EQ("... a battle on the real map is not", eidos_settings_aa(1), 0);
    eidos_settings_set(EIDOS_OPT_AA, 1);
    row(5);
    BW_CHECK_EQ("always", strcmp(g_value, "Always"), 0);
    BW_CHECK_EQ("... in a battle too", eidos_settings_aa(1), 1);
    eidos_settings_set(EIDOS_OPT_AA, 2);
    row(5);
    BW_CHECK_EQ("never", strcmp(g_value, "Never"), 0);
    BW_CHECK_EQ("... nowhere", eidos_settings_aa(0), 0);
    settings_env("EIDOS_BACKDROP_AA", "");
    eidos_settings_set(EIDOS_OPT_AA, 1);
    eidos_settings_set(EIDOS_OPT_LAYOUT_ARRANGEMENT, eidos_settings_option(EIDOS_OPT_LAYOUT_ARRANGEMENT)->def);
    g3d_hw_gpu_features(0u);
    press(L);
    press(R);
    row(5);

    /* Sound: volume steps of 5. */
    press(R);
    press(R);
    press(R);
    BW_CHECK_EQ("sound tab", eidos_sui_tab(), 3);
    row(1);
    BW_CHECK_EQ("volume label", strcmp(g_label, "Master volume"), 0);
    press(LEFT);
    BW_CHECK_EQ("volume -5", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 45);

    /* Controls: the button icons, 12 buttons, fast forward's control and its
     * three settings, and the defaults, six shown, a scrollbar. */
    press(L);
    BW_CHECK_EQ("controls tab", eidos_sui_tab(), 2);
    BW_CHECK_EQ("controls rows shown", eidos_sui_row_count(), 1 + 6);
    eidos_sui_scroll(&first, &shown, &total);
    BW_CHECK_EQ("the scroll starts at the top", first, 0);
    BW_CHECK_EQ("six shown", shown, 6);
    BW_CHECK_EQ("nineteen in all", total, 19);
    press(UP);                                /* wraps to the last row */
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("last row", strcmp(g_label, "Restore defaults"), 0);
    eidos_sui_scroll(&first, &shown, &total);
    BW_CHECK_EQ("scrolled to the bottom", first, 19 - 6);
    press(DOWN);                              /* wraps to the first row */
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("the button icons first", strcmp(g_label, "Button icons"), 0);
    press(DOWN);
    for (i = 0; i < 12; i++) {
        row(eidos_sui_cursor_row());
        BW_CHECK_EQ("bind label short", (int)strlen(g_label) <= 6, 1);
        BW_CHECK_EQ("bind value short", (int)strlen(g_value) <= 20, 1);
        press(DOWN);
    }
    /* fast forward: its control (bound like a button), then its three settings */
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("fast forward's control", strcmp(g_label, "Fast-forward"), 0);
    BW_CHECK_EQ("its default key and pad control", strcmp(g_value, "Tab / RS Click"), 0);
    press(DOWN);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("fast forward's mode", strcmp(g_label, "Fast-forward mode"), 0);
    BW_CHECK_EQ("held by default", eidos_settings_get(EIDOS_OPT_FAST_MODE), 0);
    press(RIGHT);
    BW_CHECK_EQ("toggle", eidos_settings_get(EIDOS_OPT_FAST_MODE), 1);
    press(LEFT);
    BW_CHECK_EQ("hold again", eidos_settings_get(EIDOS_OPT_FAST_MODE), 0);
    press(DOWN);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("fast forward's speed", strcmp(g_label, "Fast-forward speed"), 0);
    BW_CHECK_EQ("twice by default", eidos_settings_get(EIDOS_OPT_FAST_SPEED), 0);
    press(RIGHT);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("three times next", eidos_settings_get(EIDOS_OPT_FAST_SPEED), 1);
    BW_CHECK_EQ("named 3x", strcmp(g_value, "3x"), 0);
    press(RIGHT);
    press(RIGHT);
    BW_CHECK_EQ("as fast as the host can last", eidos_settings_get(EIDOS_OPT_FAST_SPEED), 3);
    press(LEFT);
    press(LEFT);
    press(LEFT);
    BW_CHECK_EQ("twice again", eidos_settings_get(EIDOS_OPT_FAST_SPEED), 0);
    press(DOWN);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("fast forward's sound", strcmp(g_label, "Fast-forward sound"), 0);
    BW_CHECK_EQ("normal by default", eidos_settings_get(EIDOS_OPT_FAST_SOUND), 0);
    BW_CHECK_EQ("named Normal", strcmp(g_value, "Normal"), 0);
    press(RIGHT);
    BW_CHECK_EQ("sped up", eidos_settings_get(EIDOS_OPT_FAST_SOUND), 1);
    press(LEFT);
    BW_CHECK_EQ("normal again", eidos_settings_get(EIDOS_OPT_FAST_SOUND), 0);
    press(DOWN);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("the touch bars' size", strcmp(g_label, "Touch bar size"), 0);
    BW_CHECK_EQ("normal by default", eidos_settings_get(EIDOS_OPT_TOUCH_BARS), 0);
    press(RIGHT);
    BW_CHECK_EQ("large", eidos_settings_get(EIDOS_OPT_TOUCH_BARS), 1);
    press(LEFT);
    press(DOWN);                              /* the defaults */
    press(DOWN);                              /* back to the first row */
    press(DOWN);                              /* past the button icons */
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("first button", strcmp(g_label, "A"), 0);

    /* A on a binding row starts a capture; B cancels it without a platform. */
    press(A);
    BW_CHECK_EQ("capturing", eidos_sui_capturing(), 1);
    row(eidos_sui_cursor_row());
    BW_CHECK_EQ("press a key", strcmp(g_value, "Press a key"), 0);
    eidos_sui_help_line(0, help, sizeof help);
    BW_CHECK_EQ("capture help", help[0] != 0, 1);
    eidos_sui_input(B, B);
    BW_CHECK_EQ("cancelled", eidos_sui_capturing(), 0);
    BW_CHECK_EQ("still on the tab", eidos_sui_tab(), 2);
    eidos_sui_help_line(0, help, sizeof help);
    BW_CHECK_EQ("bind help", help[0] != 0, 1);
    /* The press that ends a capture acts on nothing: the game sees the host's
     * buttons a frame late, so two quiet frames must pass first. */
    eidos_sui_input(0, 0);
    r = eidos_sui_input(B, B);
    BW_CHECK_EQ("B right after a capture does nothing", r & EIDOS_SUI_EXIT, 0);
    eidos_sui_input(0, 0);

    /* B leaves; the title menu's MULTIPLAYER opens its own screen: your
     * name, Host and Join.  The name and the code are typed on the game's
     * keyboard; Host lists the kept games and a new one; B goes back. */
    r = press(B);
    BW_CHECK_EQ("B leaves the settings", r & EIDOS_SUI_EXIT, EIDOS_SUI_EXIT);
    eidos_sui_leave();
    bw_mod_title_open_multiplayer();
    eidos_sui_enter();
    BW_CHECK_EQ("the multiplayer screen", eidos_sui_tab(), 7);
    BW_CHECK_EQ("no tabs on it", eidos_sui_tab_count(), 0);
    press(R);
    BW_CHECK_EQ("R does not leave it", eidos_sui_tab(), 7);
    BW_CHECK_EQ("name and two buttons", eidos_sui_row_count(), 1 + 3);
    row(1);
    BW_CHECK_EQ("Your name", strcmp(g_label, "Your name"), 0);
    row(2);
    BW_CHECK_EQ("Host", strcmp(g_label, "Host"), 0);
    row(3);
    BW_CHECK_EQ("Join", strcmp(g_label, "Join"), 0);
    {
        int kind = -1, max = 0;
        char text[32];

        /* the name: the game's keyboard, a plain text (an empty OK closes
         * it, #30) with the port's question */
        r = press(A);
        BW_CHECK_EQ("A opens the keyboard", r & EIDOS_SUI_KEYBOARD, EIDOS_SUI_KEYBOARD);
        BW_CHECK_EQ("for the name", eidos_sui_keyboard(&kind, &max, text, sizeof text) != 0, 1);
        BW_CHECK_EQ("a plain text", kind, 4);
        BW_CHECK_EQ("seven letters", max, 7);
        BW_CHECK_EQ("the port's question",
                    eidos_sui_keyboard_prompt() != NULL && strcmp(eidos_sui_keyboard_prompt(), "Your name?") == 0, 1);
        /* OK on an empty name keeps the name as it was */
        eidos_sui_keyboard_done("", 0);
        BW_CHECK_EQ("empty: nothing waits", eidos_sui_keyboard(&kind, &max, text, sizeof text), 0);
        r = press(A);
        BW_CHECK_EQ("A opens it again", r & EIDOS_SUI_KEYBOARD, EIDOS_SUI_KEYBOARD);
        eidos_sui_keyboard_done("Cheren", 1);
        BW_CHECK_EQ("nothing waits", eidos_sui_keyboard(&kind, &max, text, sizeof text), 0);
        row(1);
        BW_CHECK_EQ("the new name", strcmp(g_value, "Cheren"), 0);

        /* Host: the kept games (none here) and a new one, named first */
        press(DOWN);
        press(A);
        BW_CHECK_EQ("New game alone", eidos_sui_row_count(), 1 + 1);
        row(1);
        BW_CHECK_EQ("New game", strcmp(g_label, "New game"), 0);
        r = press(A);
        BW_CHECK_EQ("named first", r & EIDOS_SUI_KEYBOARD, EIDOS_SUI_KEYBOARD);
        BW_CHECK_EQ("its question", eidos_sui_keyboard_prompt() != NULL, 1);
        eidos_sui_keyboard_done(NULL, 0);
        r = press(B);
        BW_CHECK_EQ("B goes back, not out", r & EIDOS_SUI_EXIT, 0);
        BW_CHECK_EQ("the cursor on Host", eidos_sui_cursor_row(), 2);

        /* Join: the code on the keyboard at once */
        press(DOWN);
        r = press(A);
        BW_CHECK_EQ("the code row and the Join button", eidos_sui_row_count(), 1 + 2);
        row(1);
        BW_CHECK_EQ("the code", strcmp(g_label, "Code"), 0);
        BW_CHECK_EQ("the code's keyboard", r & EIDOS_SUI_KEYBOARD, EIDOS_SUI_KEYBOARD);
        (void)eidos_sui_keyboard(&kind, &max, text, sizeof text);
        BW_CHECK_EQ("six letters", max, 6);
        eidos_sui_keyboard_done(NULL, 0);    /* cancelled: nothing is joined */
    }
    r = press(B);
    BW_CHECK_EQ("B goes back, not out", r & EIDOS_SUI_EXIT, 0);
    BW_CHECK_EQ("name, Host and Join again", eidos_sui_row_count(), 1 + 3);
    BW_CHECK_EQ("the cursor on Join", eidos_sui_cursor_row(), 3);

    /* B leaves; leaving commits. */
    r = press(B);
    BW_CHECK_EQ("B exits", r & EIDOS_SUI_EXIT, EIDOS_SUI_EXIT);
    eidos_sui_leave();
    BW_CHECK_EQ("committed", eidos_settings_dirty(), 0);
    eidos_settings_load();
    BW_CHECK_EQ("saved volume", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 45);

    /* The screen opens again on the tab it was left on; the stylus sets a
     * choice where it is touched, and the arrows act only on the selected
     * row. */
    eidos_sui_enter();
    BW_CHECK_EQ("the tab it was left on", eidos_sui_tab(), 2);
    press(L);
    press(L);
    BW_CHECK_EQ("display", eidos_sui_tab(), 0);
    eidos_settings_set(EIDOS_OPT_DISPLAY_MODE, 0);
    eidos_sui_touch(1, 2);
    BW_CHECK_EQ("touch sets the third choice", eidos_settings_get(EIDOS_OPT_DISPLAY_MODE), 2);
    BW_CHECK_EQ("cursor on the touched row", eidos_sui_cursor_row(), 1);
    eidos_sui_touch(1, 0);
    BW_CHECK_EQ("touch sets the first choice", eidos_settings_get(EIDOS_OPT_DISPLAY_MODE), 0);
    BW_CHECK_EQ("row 2 is adjustable", eidos_sui_row_adjustable(2), 1);
    BW_CHECK_EQ("row 3 is adjustable", eidos_sui_row_adjustable(3), 1);
    BW_CHECK_EQ("row 9 is not", eidos_sui_row_adjustable(9), 0);
    eidos_settings_set(EIDOS_OPT_DISPLAY_RESOLUTION, 2);
    eidos_sui_touch(3, EIDOS_SUI_ZONE_INC);
    BW_CHECK_EQ("first touch only selects", eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 2);
    BW_CHECK_EQ("selected", eidos_sui_cursor_row(), 3);
    eidos_sui_touch(3, EIDOS_SUI_ZONE_INC);
    BW_CHECK_EQ("arrow raises", eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 3);
    eidos_sui_touch(3, EIDOS_SUI_ZONE_DEC);
    BW_CHECK_EQ("arrow lowers", eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 2);
    r = press(B);
    BW_CHECK_EQ("B leaves", r & EIDOS_SUI_EXIT, EIDOS_SUI_EXIT);
    eidos_sui_leave();

    /* the code in a pasted text (the Multiplayer hub's Paste) */
    {
        char code[16];

        BW_CHECK_EQ("a relay code", eidos_sui_code_from_text("KCUHEM", code, sizeof code) && strcmp(code, "KCUHEM") == 0, 1);
        BW_CHECK_EQ("small letters and spaces around",
                    eidos_sui_code_from_text("  q8jqk9\r\n", code, sizeof code) && strcmp(code, "Q8JQK9") == 0, 1);
        BW_CHECK_EQ("an invite link",
                    eidos_sui_code_from_text("eidos://join/gredhe", code, sizeof code) && strcmp(code, "GREDHE") == 0, 1);
        BW_CHECK_EQ("a room's port", eidos_sui_code_from_text("38281", code, sizeof code) && strcmp(code, "38281") == 0, 1);
        BW_CHECK_EQ("a letter no code has", eidos_sui_code_from_text("ABCDE0", code, sizeof code), 0);
        BW_CHECK_EQ("the letter O", eidos_sui_code_from_text("ABCDEO", code, sizeof code), 0);
        BW_CHECK_EQ("five letters", eidos_sui_code_from_text("ABCDE", code, sizeof code), 0);
        BW_CHECK_EQ("seven characters", eidos_sui_code_from_text("ABCDEFG", code, sizeof code), 0);
        BW_CHECK_EQ("six digits", eidos_sui_code_from_text("123456", code, sizeof code), 0);
        BW_CHECK_EQ("one digit", eidos_sui_code_from_text("7", code, sizeof code), 0);
        BW_CHECK_EQ("a sentence", eidos_sui_code_from_text("join KCUHEM now", code, sizeof code), 0);
        BW_CHECK_EQ("nothing", eidos_sui_code_from_text("", code, sizeof code), 0);
        BW_CHECK_EQ("no text", eidos_sui_code_from_text(NULL, code, sizeof code), 0);
        BW_CHECK_EQ("a web address", eidos_sui_code_from_text("https://example.org/KCUHEM", code, sizeof code), 0);
        BW_CHECK_EQ("no room for it", eidos_sui_code_from_text("KCUHEM", code, 6), 0);
    }

    /* Opened from inside the game (the field menu's OPTIONS): the game's own options first, then the port's
     * sections that hold there; no Mods and no Network. */
    bw_ingame_settings_begin();
    eidos_sui_enter();
    BW_CHECK_EQ("in game: six tabs", eidos_sui_tab_count(), 6);
    BW_CHECK_EQ("in game: the first is Game", strcmp(eidos_sui_tab_name(0), "Game"), 0);
    BW_CHECK_EQ("in game: then Display", strcmp(eidos_sui_tab_name(1), "Display"), 0);
    BW_CHECK_EQ("in game: the last is Extras", strcmp(eidos_sui_tab_name(5), "Extras"), 0);
    for (i = 0; i < eidos_sui_tab_count(); i++) {
        BW_CHECK_EQ("in game: no Mods tab", strcmp(eidos_sui_tab_name(i), "Mods") != 0, 1);
        BW_CHECK_EQ("in game: no Network tab", strcmp(eidos_sui_tab_name(i), "Network") != 0, 1);
    }
    row(0);
    BW_CHECK_EQ("in game: it opens on Game", strcmp(g_label, "Game"), 0);
    BW_CHECK_EQ("in game: the game's five options and the reset", eidos_sui_row_count(), 1 + 6);
    row(1);
    BW_CHECK_EQ("in game: text speed first", strcmp(g_label, "Text speed"), 0);
    {
        /* the open tab as a whole (settings_ui/page.c) */
        EidosSuiRow all;
        char name[32];

        BW_CHECK_EQ("page: every row", eidos_sui_rows(), 6);
        BW_CHECK_EQ("page: the first is chosen", eidos_sui_at(), 0);
        BW_CHECK_EQ("page: row 0", eidos_sui_row_at(0, &all), 1);
        BW_CHECK_EQ("page: a choice of three", all.kind == EIDOS_SUI_KIND_CHOICE && all.n == 3, 1);
        BW_CHECK_EQ("page: its option", all.option, EIDOS_OPT_GAME_TEXT_SPEED);
        eidos_sui_row_choice(0, 2, name, sizeof name);
        BW_CHECK_EQ("page: its last value", strcmp(name, "fast") == 0 || strcmp(name, "Fast") == 0, 1);
        BW_CHECK_EQ("page: the last row", eidos_sui_row_at(5, &all) && all.kind == EIDOS_SUI_KIND_ACTION, 1);
        BW_CHECK_EQ("page: no row after it", eidos_sui_row_at(6, &all), 0);
        BW_CHECK_EQ("page: the cursor goes to a row", eidos_sui_hover_at(3), 1);
        BW_CHECK_EQ("page: and stands there", eidos_sui_at(), 3);
        BW_CHECK_EQ("page: not past the end", eidos_sui_hover_at(6), 0);
        eidos_sui_request_tab(4);               /* Sound */
        (void)eidos_sui_input(0, 0);
        BW_CHECK_EQ("page: volume is a bar", eidos_sui_row_at(0, &all) && all.kind == EIDOS_SUI_KIND_BAR, 1);
        eidos_sui_request_value(0, 35);
        (void)eidos_sui_input(0, 0);
        BW_CHECK_EQ("page: a number set", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 35);
        eidos_sui_request_tab(3);               /* Controls */
        (void)eidos_sui_input(0, 0);
        BW_CHECK_EQ("page: more rows than the list shows", eidos_sui_rows() > 6, 1);
        eidos_sui_request_row(eidos_sui_rows() - 2, 1);
        (void)eidos_sui_input(0, 0);
        BW_CHECK_EQ("page: a value of a row far down", eidos_settings_get(EIDOS_OPT_TOUCH_BARS), 1);
        BW_CHECK_EQ("page: its row is chosen", eidos_sui_at(), eidos_sui_rows() - 2);
        (void)eidos_sui_row_at(1, &all);
        BW_CHECK_EQ("page: a binding", all.kind == EIDOS_SUI_KIND_KEY && all.busy == 0, 1);
        eidos_sui_request_tab(0);
        (void)eidos_sui_input(0, 0);
    }
    press(R);
    row(0);
    BW_CHECK_EQ("in game: R goes to Display", strcmp(g_label, "Display"), 0);
    press(L);
    press(L);
    row(0);
    BW_CHECK_EQ("in game: L wraps to Extras", strcmp(g_label, "Extras"), 0);
    r = press(B);
    BW_CHECK_EQ("in game: B leaves", r & EIDOS_SUI_EXIT, EIDOS_SUI_EXIT);
    eidos_sui_leave();
    /* it opens again where it was left, and the title menu's place is its own */
    eidos_sui_enter();
    row(0);
    BW_CHECK_EQ("in game: it opens where it was left", strcmp(g_label, "Extras"), 0);
    eidos_sui_leave();
    bw_ingame_settings_end();
    eidos_sui_enter();
    BW_CHECK_EQ("at the title: seven tabs again", eidos_sui_tab_count(), 7);
    for (i = 0; i < eidos_sui_tab_count(); i++) {
        BW_CHECK_EQ("at the title: no Game tab", strcmp(eidos_sui_tab_name(i), "Game") != 0, 1);
    }
    eidos_sui_leave();

    test_leave(1);
    test_leave(0);

    remove(INI);
    BW_REPORT("test_settings_ui");
}
