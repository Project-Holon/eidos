/*
 * tests/test_settings.c -- the settings backend, under SDL's dummy drivers:
 * screen geometry and the touch mapping for every layout x scale (and the
 * fullscreen fits), binding conflicts and capture, the settings.ini round
 * trip, command-line overrides and the volume gain.
 */

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "install.h"
#include "platform.h"
#include "port_test.h"
#include "settings.h"

#define INI "test_settings_work.ini"

static void check_fill(const EidosScreenPlacement *pl, int ow, int oh,
                       const EidosViewport *vp)
{
    /* Fills one dimension exactly, the other is centred; aspect kept to a
     * pixel. */
    long d = (long)vp->content.w * pl->height -
             (long)vp->content.h * pl->width;
    int ok = (vp->content.w == ow || vp->content.h == oh) &&
             vp->content.w <= ow && vp->content.h <= oh &&
             vp->content.x == (ow - vp->content.w) / 2 &&
             vp->content.y == (oh - vp->content.h) / 2 &&
             d < pl->height + pl->width && -d < pl->height + pl->width;

    BW_CHECK_EQ("viewport fills", ok, 1);
}

static void test_geometry(void)
{
    static const int sizes[][2] = { { 768, 1152 }, { 1920, 1080 },
                                    { 1000, 1000 }, { 301, 777 },
                                    { 2560, 1440 }, { 640, 360 },
                                    { 123, 456 } };
    int layout, swap, gap, si, i;
    EidosScreenPlacement pl;
    EidosViewport vp;
    int x, y;

    for (layout = 0; layout < 2; layout++) {
        for (swap = 0; swap < 2; swap++) {
            for (gap = 0; gap <= 8; gap += 8) {
                for (si = 0; si < (int)(sizeof sizes / sizeof sizes[0]);
                     si++) {
                    int ow = sizes[si][0], oh = sizes[si][1], ok;

                    eidos_layout_place(layout, swap, gap, &pl);
                    eidos_display_viewport(&pl, ow, oh, &vp);
                    check_fill(&pl, ow, oh, &vp);
                    /* The bottom screen's corners map to its corners. */
                    ok = eidos_viewport_to_touch(&pl, &vp, vp.screen[1].x,
                                                 vp.screen[1].y, &x, &y) &&
                         x <= 2 && y <= 2;
                    ok &= eidos_viewport_to_touch(
                              &pl, &vp,
                              vp.screen[1].x + vp.screen[1].w - 1,
                              vp.screen[1].y + vp.screen[1].h - 1, &x, &y) &&
                          x >= 250 && x <= 255 && y >= 185 && y <= 191;
                    ok &= !eidos_viewport_to_touch(
                              &pl, &vp, vp.screen[0].x + vp.screen[0].w / 2,
                              vp.screen[0].y + vp.screen[0].h / 2, &x, &y);
                    BW_CHECK_EQ("touch corners", ok, 1);
                }
            }
        }
    }

    /* 3x the layout: nothing is letterboxed. */
    eidos_layout_place(EIDOS_LAYOUT_VERTICAL, 0, 0, &pl);
    eidos_display_viewport(&pl, 768, 1152, &vp);
    BW_CHECK_EQ("3x fills", vp.content.x == 0 && vp.content.y == 0 &&
                vp.screen[1].y == 576 && vp.screen[0].w == 768, 1);
    /* 1920x1080 vertical: height-limited 720x1080, no integer rule. */
    eidos_display_viewport(&pl, 1920, 1080, &vp);
    BW_CHECK_EQ("fs w", vp.content.w, 720);
    BW_CHECK_EQ("fs h", vp.content.h, 1080);
    BW_CHECK_EQ("fs x", vp.content.x, 600);
    BW_CHECK_EQ("fs bottom y", vp.screen[1].y, 540);
    BW_CHECK_EQ("fs touch start",
                eidos_viewport_to_touch(&pl, &vp, 600, 540, &x, &y) &&
                x == 0 && y == 0, 1);
    BW_CHECK_EQ("fs touch end",
                eidos_viewport_to_touch(&pl, &vp, 600 + 719, 1079, &x, &y) &&
                x == 255 && y == 191, 1);
    BW_CHECK_EQ("fs touch letterbox",
                eidos_viewport_to_touch(&pl, &vp, 599, 800, &x, &y), 0);
    /* Horizontal, swapped, 1920x1080: width-limited 1920x720, bottom left. */
    eidos_layout_place(EIDOS_LAYOUT_HORIZONTAL, 1, 0, &pl);
    eidos_display_viewport(&pl, 1920, 1080, &vp);
    BW_CHECK_EQ("h content", vp.content.w == 1920 && vp.content.h == 720 &&
                vp.content.y == 180, 1);
    BW_CHECK_EQ("h swapped bottom x", vp.screen[1].x, 0);
    BW_CHECK_EQ("h swapped top x", vp.screen[0].x, 960);
    BW_CHECK_EQ("h touch",
                eidos_viewport_to_touch(&pl, &vp, 0, 180, &x, &y) &&
                x == 0 && y == 0, 1);
    /* Smaller than the layout still fills. */
    eidos_display_viewport(&pl, 256, 96, &vp);
    BW_CHECK_EQ("tiny w", vp.content.w, 192 + 64);
    BW_CHECK_EQ("tiny h", vp.content.h, 96);
    eidos_display_viewport(&pl, 0, 0, &vp);
    BW_CHECK_EQ("empty output", vp.content.w, 0);

    /* The Fit multiple: smallest N covering the destination rectangles. */
    eidos_layout_place(EIDOS_LAYOUT_VERTICAL, 0, 0, &pl);
    {
        static const int fw[][3] = { { 256, 384, 1 }, { 258, 387, 2 },
                                     { 512, 768, 2 }, { 768, 1152, 2 },
                                     { 760, 1152, 2 }, { 1920, 1080, 2 },
                                     { 3840, 2160, 2 }, { 6000, 6000, 2 },
                                     { 100, 100, 1 } };

        for (i = 0; i < (int)(sizeof fw / sizeof fw[0]); i++) {
            eidos_display_viewport(&pl, fw[i][0], fw[i][1], &vp);
            BW_CHECK_EQ("fit N", eidos_resolution_fit(&vp, 6), fw[i][2]);
        }
        eidos_display_viewport(&pl, 3840, 2160, &vp);
        BW_CHECK_EQ("fit N clamps to max", eidos_resolution_fit(&vp, 2), 2);
        BW_CHECK_EQ("fit N capped at 2", eidos_resolution_fit(&vp, 6), 2);
        BW_CHECK_EQ("fit N: max 1", eidos_resolution_fit(&vp, 0), 1);
        BW_CHECK_EQ("fit N with a larger cap", eidos_resolution_fit_cap(&vp, 6, 6), 6);
    }

    /* A whole-number pixel scale: exact multiples, centred. */
    eidos_display_viewport_n(&pl, 1920, 1080, 2, &vp);
    BW_CHECK_EQ("2x w", vp.content.w, 512);
    BW_CHECK_EQ("2x h", vp.content.h, 768);
    BW_CHECK_EQ("2x centred x", vp.content.x, (1920 - 512) / 2);
    BW_CHECK_EQ("2x bottom screen y", vp.screen[1].y, (1080 - 768) / 2 + 384);
    BW_CHECK_EQ("2x screen h", vp.screen[1].h, 384);
    eidos_display_viewport_n(&pl, 1920, 1080, 9, &vp);
    BW_CHECK_EQ("too large: the largest that fits", vp.content.h, 384 * 2);
    eidos_display_viewport_n(&pl, 1920, 1080, 0, &vp);
    BW_CHECK_EQ("auto fills", vp.content.h, 1080);
    eidos_display_viewport_n(&pl, 200, 300, 3, &vp);
    BW_CHECK_EQ("below 1x fills", vp.content.w, 200);

    /* The first window: the largest multiple whose height fits 85%. */
    eidos_first_window_size(&pl, 1920, 1040, 85, &x, &y);
    BW_CHECK_EQ("1080p: 2x stacked", y, 768);
    eidos_first_window_size(&pl, 2560, 1400, 85, &x, &y);
    BW_CHECK_EQ("1440p: 3x stacked", y, 1152);
    eidos_layout_place(EIDOS_LAYOUT_SIDE_BY_SIDE, 0, 0, &pl);
    eidos_first_window_size(&pl, 1920, 1040, 85, &x, &y);
    BW_CHECK_EQ("1080p side by side: 3x", x, 1536);
    eidos_first_window_size(&pl, 0, 0, 85, &x, &y);
    BW_CHECK_EQ("unknown desktop: 1x", x, 512);
}

static void test_reshape(void)
{
    EidosScreenPlacement pl;
    int w, h;

    eidos_layout_place(EIDOS_LAYOUT_HORIZONTAL, 0, 0, &pl);
    eidos_window_reshape(256, 384, &pl, 0, 0, &w, &h);
    BW_CHECK_EQ("tall -> wide, same area", w == 512 && h == 192, 1);
    eidos_window_reshape(768, 1152, &pl, 0, 0, &w, &h);
    BW_CHECK_EQ("3x tall -> 3x wide", w == 1536 && h == 576, 1);
    eidos_layout_place(EIDOS_LAYOUT_VERTICAL, 0, 0, &pl);
    eidos_window_reshape(1536, 576, &pl, 0, 0, &w, &h);
    BW_CHECK_EQ("wide -> tall", w == 768 && h == 1152, 1);
    /* Clamped to the work area, aspect kept. */
    eidos_window_reshape(1536, 576, &pl, 800, 600, &w, &h);
    BW_CHECK_EQ("clamp height", h == 600 && w == 400, 1);
    eidos_layout_place(EIDOS_LAYOUT_HORIZONTAL, 0, 0, &pl);
    eidos_window_reshape(768, 1152, &pl, 1000, 2000, &w, &h);
    BW_CHECK_EQ("clamp width", w == 1000 && h == 375, 1);
    eidos_window_reshape(0, 0, &pl, 0, 0, &w, &h);
    BW_CHECK_EQ("degenerate stays positive", w >= 1 && h >= 1, 1);
}

/* The window takes the new arrangement's shape; fullscreen never leaves a
 * real (mode-switching) fullscreen flag.  Under the dummy driver the window
 * calls still run, so the size is observable. */
static void test_window_follows_layout(EidosPlatform *p)
{
    int w = 0, h = 0;
    SDL_Window *win = SDL_GetWindowFromID(1);

    eidos_platform_set_layout(p, EIDOS_LAYOUT_STACKED, 0, 0);
    eidos_platform_set_display(p, EIDOS_DISPLAY_WINDOWED, 400, 600);
    eidos_platform_set_layout(p, EIDOS_LAYOUT_SIDE_BY_SIDE, 0, 0);
    if (win != NULL) {
        SDL_GetWindowSize(win, &w, &h);
        BW_CHECK_EQ("window turns wide", w > h, 1);
        BW_CHECK_EQ("settings width follows",
                    eidos_settings_get(EIDOS_OPT_DISPLAY_WIDTH), w);
        BW_CHECK_EQ("settings height follows",
                    eidos_settings_get(EIDOS_OPT_DISPLAY_HEIGHT), h);
        eidos_platform_set_layout(p, EIDOS_LAYOUT_STACKED, 0, 0);
        SDL_GetWindowSize(win, &w, &h);
        BW_CHECK_EQ("window turns tall", h > w, 1);
        eidos_platform_set_display(p, EIDOS_DISPLAY_FULLSCREEN, 0, 0);
        BW_CHECK_EQ("no real fullscreen flag",
                    SDL_GetWindowFullscreenMode(win) != NULL, 0);
        eidos_platform_set_display(p, EIDOS_DISPLAY_WINDOWED, 0, 0);
    }
}

static void test_platform_modes(EidosPlatform *p)
{
    int layout, swap, n, x, y;
    EidosViewport vp;
    EidosScreenPlacement pl;
    static const int wins[][2] = { { 768, 1152 }, { 900, 700 }, { 333, 555 } };
    static u8 buf[2][256 * 6 * 192 * 6 * 4];

    for (layout = 0; layout < 2; layout++) {
        for (swap = 0; swap < 2; swap++) {
            int wi;

            BW_CHECK_EQ("set_layout",
                        eidos_platform_set_layout(p, layout, swap, 4), 0);
            eidos_layout_place(layout, swap, 4, &pl);
            for (wi = 0; wi < 3; wi++) {
                int ww = wins[wi][0], wh = wins[wi][1], ok;

                BW_CHECK_EQ("set_display",
                            eidos_platform_set_display(
                                p, EIDOS_DISPLAY_WINDOWED, ww, wh), 0);
                eidos_display_viewport(&pl, ww, wh, &vp);
                /* The platform mapping agrees with the pure one. */
                ok = eidos_platform_window_to_touch(
                         p, ww, wh, vp.screen[1].x + vp.screen[1].w / 2,
                         vp.screen[1].y + vp.screen[1].h / 2, &x, &y) &&
                     x >= 120 && x <= 135 && y >= 90 && y <= 101;
                BW_CHECK_EQ("platform touch", ok, 1);
                ok = !eidos_platform_window_to_touch(
                         p, ww, wh, vp.screen[0].x + 1, vp.screen[0].y + 1,
                         &x, &y);
                BW_CHECK_EQ("platform touch top", ok, 1);
            }
        }
    }
    {
        u32 w = 0, h = 0;

        eidos_platform_set_layout(p, EIDOS_LAYOUT_HORIZONTAL, 0, 0);
        eidos_platform_shot_size(p, &w, &h);
        BW_CHECK_EQ("shot size follows layout", w == 512 && h == 192, 1);
    }
    /* Frames of every multiple are accepted; the screenshot is at that
     * multiple, and the textures follow it. */
    eidos_platform_set_layout(p, EIDOS_LAYOUT_STACKED, 0, 0);
    for (n = 1; n <= 6; n++) {
        u32 w = 0, h = 0;
        size_t i, px = (size_t)256 * n * 192 * n;

        for (i = 0; i < px * 4; i++) {
            buf[0][i] = (u8)(n * 10 + (i & 3));
            buf[1][i] = (u8)(n * 20 + (i & 3));
        }
        eidos_platform_set_display(p, EIDOS_DISPLAY_WINDOWED, 700 + n * 31,
                                   900);
        eidos_platform_present_n(p, buf[0], buf[1], n);
        eidos_platform_shot_size(p, &w, &h);
        BW_CHECK_EQ("frame scale", eidos_platform_frame_scale(p), n);
        BW_CHECK_EQ("shot at N", w == 256u * n && h == 384u * n, 1);
        BW_CHECK_EQ("shot written",
                    eidos_platform_screenshot(p, "test_settings_shot.bmp"), 0);
    }
    remove("test_settings_shot.bmp");
    /* The same N through a stretched, a shrunk and a non-integer window. */
    eidos_platform_set_display(p, EIDOS_DISPLAY_WINDOWED, 257, 385);
    eidos_platform_present_n(p, NULL, NULL, 2);
    eidos_platform_set_display(p, EIDOS_DISPLAY_WINDOWED, 1500, 2300);
    eidos_platform_present_n(p, NULL, NULL, 2);
    eidos_platform_present(p, buf[0], buf[1]);
    BW_CHECK_EQ("back to 1x", eidos_platform_frame_scale(p), 1);

    /* Borderless and fullscreen: whether the dummy driver grants them or
     * not, the platform's mode and the answer agree, and the picture is
     * still placed on the output. */
    {
        int rc = eidos_platform_set_display(p, EIDOS_DISPLAY_BORDERLESS, 0, 0);
        BW_CHECK_EQ("borderless agrees",
                    rc == 0 ? eidos_platform_display_mode(p) ==
                                  EIDOS_DISPLAY_BORDERLESS
                            : eidos_platform_display_mode(p) ==
                                  EIDOS_DISPLAY_WINDOWED, 1);
        rc = eidos_platform_set_display(p, EIDOS_DISPLAY_FULLSCREEN, 0, 0);
        BW_CHECK_EQ("fullscreen agrees",
                    rc == 0 ? eidos_platform_display_mode(p) ==
                                  EIDOS_DISPLAY_FULLSCREEN
                            : eidos_platform_display_mode(p) !=
                                  EIDOS_DISPLAY_FULLSCREEN, 1);
        eidos_platform_viewport(p, &vp);
        BW_CHECK_EQ("fs viewport placed", vp.content.w > 0, 1);
        eidos_platform_set_display(p, EIDOS_DISPLAY_WINDOWED, 0, 0);
        BW_CHECK_EQ("back to windowed",
                    eidos_platform_display_mode(p), EIDOS_DISPLAY_WINDOWED);
    }
}

static void push_key(int sc, int down)
{
    SDL_Event ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    ev.key.down = down != 0;
    ev.key.scancode = (SDL_Scancode)sc;
    SDL_PushEvent(&ev);
}

static void test_bindings(EidosPlatform *p)
{
    char buf[64];
    int kind = 0, index = 0, b;
    EidosCaptured cap;
    SDL_Event ev;

    eidos_settings_reset_bindings();
    /* Defaults: every button has a key and a pad control, but the speech commands' own. */
    for (b = 0; b < eidos_settings_button_count(); b++) {
        if (eidos_settings_button(b)->mask == EIDOS_PAD_SPEECH) {
            eidos_settings_get_pad(b, 0, &kind, &index);
            BW_CHECK_EQ("speech commands: on nothing", eidos_settings_get_key(b, 0) == 0 && kind < 0, 1);
            continue;
        }
        BW_CHECK_EQ("default key", eidos_settings_get_key(b, 0) != 0, 1);
        eidos_settings_get_pad(b, 0, &kind, &index);
        BW_CHECK_EQ("default pad", kind >= 0, 1);
    }
    /* Select has two keys by default. */
    BW_CHECK_EQ("select second key", eidos_settings_get_key(7, 1) != 0, 1);

    /* Conflict: binding Z (B) to A moves it. */
    BW_CHECK_EQ("B has Z", eidos_settings_get_key(1, 0), SDL_SCANCODE_Z);
    BW_CHECK_EQ("bind Z to A", eidos_settings_set_key(0, 1, SDL_SCANCODE_Z), 0);
    BW_CHECK_EQ("A slot 1 is Z", eidos_settings_get_key(0, 1), SDL_SCANCODE_Z);
    BW_CHECK_EQ("B lost Z", eidos_settings_get_key(1, 0), 0);
    /* Slot -1 takes the first empty slot (B's slot 0 is empty now). */
    BW_CHECK_EQ("bind K to B", eidos_settings_set_key(1, -1, SDL_SCANCODE_K), 0);
    BW_CHECK_EQ("K in B slot 0", eidos_settings_get_key(1, 0), SDL_SCANCODE_K);
    /* Taking another button's key hands it the key the slot had: a swap. */
    {
        int a0 = eidos_settings_get_key(0, 0);

        BW_CHECK_EQ("A takes B's K", eidos_settings_set_key(0, 0, SDL_SCANCODE_K), 0);
        BW_CHECK_EQ("A slot 0 is K", eidos_settings_get_key(0, 0), SDL_SCANCODE_K);
        BW_CHECK_EQ("B gets A's old key", eidos_settings_get_key(1, 0), a0);
    }
    BW_CHECK_EQ("clear", eidos_settings_set_key(1, 0, 0), 0);
    BW_CHECK_EQ("cleared", eidos_settings_get_key(1, 0), 0);
    BW_CHECK_EQ("escape reserved",
                eidos_settings_set_key(1, 0, SDL_SCANCODE_ESCAPE), -2);
    BW_CHECK_EQ("f12 reserved",
                eidos_settings_set_key(1, 0, SDL_SCANCODE_F12), -2);
    BW_CHECK_EQ("bad button", eidos_settings_set_key(99, 0, SDL_SCANCODE_K), -1);

    /* Pad conflict: south button moves from B to A. */
    BW_CHECK_EQ("pad bind",
                eidos_settings_set_pad(0, -1, EIDOS_PADBIND_BUTTON,
                                       SDL_GAMEPAD_BUTTON_SOUTH), 0);
    eidos_settings_get_pad(1, 0, &kind, &index);
    BW_CHECK_EQ("B lost pad A", kind == -1 ||
                !(kind == EIDOS_PADBIND_BUTTON &&
                  index == SDL_GAMEPAD_BUTTON_SOUTH), 1);

    /* Names are ASCII and non-empty. */
    BW_CHECK_EQ("name Z", strcmp(eidos_scancode_name(SDL_SCANCODE_Z, buf,
                                                     sizeof buf), "Z"), 0);
    BW_CHECK_EQ("name pad", strlen(eidos_pad_control_name(
        EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, buf,
        sizeof buf)) > 0, 1);
    BW_CHECK_EQ("name axis", strcmp(eidos_pad_control_name(
        EIDOS_PADBIND_AXIS_NEG, SDL_GAMEPAD_AXIS_LEFTY, buf, sizeof buf),
        "Left Stick Up"), 0);

    /* Capture a key, then cancel with Escape (which must not quit). */
    eidos_settings_capture_begin();
    BW_CHECK_EQ("pending", eidos_settings_capture_poll(&cap),
                EIDOS_CAPTURE_PENDING);
    push_key(SDL_SCANCODE_J, 1);
    BW_CHECK_EQ("pump alive", eidos_platform_pump(p), 1);
    BW_CHECK_EQ("captured key", eidos_settings_capture_poll(&cap),
                EIDOS_CAPTURE_KEY);
    BW_CHECK_EQ("captured J", cap.scancode, SDL_SCANCODE_J);
    BW_CHECK_EQ("consumed", eidos_settings_capture_poll(&cap),
                EIDOS_CAPTURE_NONE);
    eidos_settings_capture_begin();
    push_key(SDL_SCANCODE_ESCAPE, 1);
    BW_CHECK_EQ("escape cancels, no quit", eidos_platform_pump(p), 1);
    BW_CHECK_EQ("cancelled", eidos_settings_capture_poll(&cap),
                EIDOS_CAPTURE_CANCELLED);
    /* The speech's button may not be the game's A, B or a direction. */
    {
        int a = -1, start = -1, speech = -1, b;

        for (b = 0; b < eidos_settings_button_count(); b++) {
            const unsigned mask = eidos_settings_button(b)->mask;

            a = mask == EIDOS_PAD_A ? b : a;
            start = mask == EIDOS_PAD_START ? b : start;
            speech = mask == EIDOS_PAD_SPEECH ? b : speech;
        }
        cap.scancode = eidos_settings_get_key(a, 0);
        BW_CHECK_EQ("speech on A's key", eidos_settings_speech_takes_needed(speech, 1, &cap), 1);
        BW_CHECK_EQ("another button may", eidos_settings_speech_takes_needed(start, 1, &cap), 0);
        cap.scancode = eidos_settings_get_key(start, 0);
        BW_CHECK_EQ("speech on START's key", eidos_settings_speech_takes_needed(speech, 1, &cap), 0);
    }
    /* A pad button and an axis. */
    eidos_settings_capture_begin();
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    ev.gbutton.down = true;
    ev.gbutton.button = SDL_GAMEPAD_BUTTON_WEST;
    SDL_PushEvent(&ev);
    eidos_platform_pump(p);
    BW_CHECK_EQ("captured pad", eidos_settings_capture_poll(&cap),
                EIDOS_CAPTURE_PAD);
    BW_CHECK_EQ("pad index", cap.pad_index, SDL_GAMEPAD_BUTTON_WEST);
    eidos_settings_capture_begin();
    memset(&ev, 0, sizeof(ev));
    ev.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    ev.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHTX;
    ev.gaxis.value = -30000;
    SDL_PushEvent(&ev);
    eidos_platform_pump(p);
    BW_CHECK_EQ("captured axis", eidos_settings_capture_poll(&cap),
                EIDOS_CAPTURE_PAD);
    BW_CHECK_EQ("axis neg", cap.pad_kind, EIDOS_PADBIND_AXIS_NEG);
    /* Not armed: Escape does not quit either (a stray press closed the game). */
    push_key(SDL_SCANCODE_ESCAPE, 1);
    BW_CHECK_EQ("escape does not quit", eidos_platform_pump(p), 1);
}

/* Whether two small files hold the same bytes (both there). */
static int same_file(const char *a, const char *b)
{
    static char ta[16384], tb[16384];
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    size_t na = 0, nb = 0;

    if (fa != NULL) {
        na = fread(ta, 1, sizeof ta, fa);
        fclose(fa);
    }
    if (fb != NULL) {
        nb = fread(tb, 1, sizeof tb, fb);
        fclose(fb);
    }
    return fa != NULL && fb != NULL && na == nb && na < sizeof ta && memcmp(ta, tb, na) == 0;
}

static void snapshot(int *o, int *k, int *pk, int *pi)
{
    int i, b, s, n = 0;

    for (i = 0; i < EIDOS_OPT_COUNT; i++) {
        o[i] = eidos_settings_get(i);
    }
    for (b = 0; b < eidos_settings_button_count(); b++) {
        for (s = 0; s < EIDOS_BIND_SLOTS; s++) {
            k[n] = eidos_settings_get_key(b, s);
            eidos_settings_get_pad(b, s, &pk[n], &pi[n]);
            n++;
        }
    }
}

/* A line of the settings file starts with `what`. */
static int file_has(const char *what)
{
    char line[256];
    FILE *fp = fopen(INI, "rb");
    int found = 0;

    while (fp != NULL && fgets(line, sizeof line, fp) != NULL) {
        found |= strncmp(line, what, strlen(what)) == 0;
    }
    if (fp != NULL) {
        fclose(fp);
    }
    return found;
}

static void test_file(void)
{
    enum { NBUTTONS = 14, N = NBUTTONS * EIDOS_BIND_SLOTS };     /* (the DS's twelve, fast forward and speech) */
    int o1[EIDOS_OPT_COUNT], o2[EIDOS_OPT_COUNT];
    int k1[N], k2[N], pk1[N], pk2[N], pi1[N], pi2[N];
    FILE *fp;
    char *argv_a[] = { "x", "--fullscreen", "--resolution", "3", "--volume", "40",
                       "--layout", "horizontal", "--swap-screens" };
    char *argv_bad[] = { "x", "--volume", "loud" };
    char *argv_speech[] = { "x", "--speech", "off", "--speech", "on" };
    int i;

    BW_CHECK_EQ("the snapshots hold every button", eidos_settings_button_count(), NBUTTONS);
    eidos_settings_set_path(INI);
    remove(INI);
    BW_CHECK_EQ("no file -> defaults", eidos_settings_load(), 1);
    BW_CHECK_EQ("default 3D resolution is auto",
                eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 0);
    BW_CHECK_EQ("default pixel scale is auto",
                eidos_settings_get(EIDOS_OPT_DISPLAY_PIXEL_SCALE), 0);
    BW_CHECK_EQ("default volume", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 50);
    BW_CHECK_EQ("focus mute defaults off", eidos_settings_get(EIDOS_OPT_MUTE_UNFOCUSED), 0);
    BW_CHECK_EQ("navigation detail defaults to brief", eidos_settings_get(EIDOS_OPT_NAV_DETAIL), 0);
    BW_CHECK_EQ("guidance defaults to step by step", eidos_settings_get(EIDOS_OPT_NAV_GUIDANCE), 0);
    BW_CHECK_EQ("directions default to control labels", eidos_settings_get(EIDOS_OPT_NAV_DIRECTIONS), 0);
    BW_CHECK_EQ("reachability filter defaults off", eidos_settings_get(EIDOS_OPT_NAV_HIDE_UNREACHABLE), 0);
    BW_CHECK_EQ("default gap", eidos_settings_get(EIDOS_OPT_LAYOUT_GAP), 0);
    BW_CHECK_EQ("clean at start", eidos_settings_dirty(), 0);

    eidos_settings_set(EIDOS_OPT_DISPLAY_MODE, EIDOS_DISPLAY_BORDERLESS);
    eidos_settings_set(EIDOS_OPT_DISPLAY_RESOLUTION, 4);
    eidos_settings_set(EIDOS_OPT_DISPLAY_WIDTH, 900);
    eidos_settings_set(EIDOS_OPT_DISPLAY_HEIGHT, 700);
    eidos_settings_set(EIDOS_OPT_LAYOUT_ARRANGEMENT, EIDOS_LAYOUT_HORIZONTAL);
    eidos_settings_set(EIDOS_OPT_LAYOUT_SWAP, 1);
    eidos_settings_set(EIDOS_OPT_LAYOUT_GAP, 12);
    eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 35);
    eidos_settings_set(EIDOS_OPT_MUTE_UNFOCUSED, 1);
    eidos_settings_set(EIDOS_OPT_NAV_DETAIL, 1);
    eidos_settings_set(EIDOS_OPT_NAV_GUIDANCE, EIDOS_GUIDANCE_ON_DEMAND);
    eidos_settings_set(EIDOS_OPT_NAV_DIRECTIONS, 1);
    eidos_settings_set(EIDOS_OPT_NAV_HIDE_UNREACHABLE, 1);
    eidos_settings_set_key(0, -1, SDL_SCANCODE_J);
    eidos_settings_set_pad(2, 0, EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHTY);
    BW_CHECK_EQ("dirty", eidos_settings_dirty(), 1);
    BW_CHECK_EQ("commit", eidos_settings_commit(), 0);
    BW_CHECK_EQ("clean after commit", eidos_settings_dirty(), 0);
    BW_CHECK_EQ("no tmp left", bw_path_kind_utf8(INI ".tmp"), BW_PATH_NONE);
    snapshot(o1, k1, pk1, pi1);

    eidos_settings_defaults();
    BW_CHECK_EQ("defaults reset", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 50);
    BW_CHECK_EQ("defaults dirty", eidos_settings_dirty(), 1);
    eidos_settings_revert();
    snapshot(o2, k2, pk2, pi2);
    BW_CHECK_EQ("revert restores options", memcmp(o1, o2, sizeof o1), 0);
    BW_CHECK_EQ("revert restores keys", memcmp(k1, k2, sizeof k1), 0);

    BW_CHECK_EQ("load", eidos_settings_load(), 0);
    snapshot(o2, k2, pk2, pi2);
    BW_CHECK_EQ("round trip options", memcmp(o1, o2, sizeof o1), 0);
    BW_CHECK_EQ("round trip keys", memcmp(k1, k2, sizeof k1), 0);
    BW_CHECK_EQ("round trip pad kind", memcmp(pk1, pk2, sizeof pk1), 0);
    BW_CHECK_EQ("round trip pad index", memcmp(pi1, pi2, sizeof pi1), 0);
    /* a pad bound by the player stays theirs (#28): the flag is saved, and
     * only a reset of the bindings clears it */
    BW_CHECK_EQ("pad custom after a pad binding, reloaded", eidos_settings_pad_custom(), 1);
    eidos_settings_reset_bindings();
    BW_CHECK_EQ("reset bindings clears pad custom", eidos_settings_pad_custom(), 0);
    BW_CHECK_EQ("reload", eidos_settings_load(), 0);
    BW_CHECK_EQ("pad custom back from the file", eidos_settings_pad_custom(), 1);

    /* A second file kept the same (a standalone game's other game profile):
     * every save writes it too; a place that is gone neither fails the save
     * nor is made; with none named, only the settings' own file changes. */
    remove(INI ".other");
    eidos_settings_share_with(INI ".other");
    eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 20);
    BW_CHECK_EQ("commit with a shared file", eidos_settings_commit(), 0);
    BW_CHECK_EQ("the shared file holds the same", same_file(INI, INI ".other"), 1);
    BW_CHECK_EQ("no tmp left beside it", bw_path_kind_utf8(INI ".other.tmp"), BW_PATH_NONE);
    eidos_settings_share_with("test_settings_no_such_folder/settings.ini");
    eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 21);
    BW_CHECK_EQ("a shared place that is gone does not fail the save", eidos_settings_commit(), 0);
    BW_CHECK_EQ("and its folder is not made", bw_path_kind_utf8("test_settings_no_such_folder"), BW_PATH_NONE);
    eidos_settings_share_with(NULL);
    eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 22);
    BW_CHECK_EQ("commit with none", eidos_settings_commit(), 0);
    BW_CHECK_EQ("the other file stays as it was", same_file(INI, INI ".other"), 0);
    remove(INI ".other");

    /* Hand edits: unknown keys and bad values are ignored with a warning. */
    fp = fopen(INI, "wb");
    if (fp == NULL) {
        BW_CHECK_EQ("write ini", 0, 1);
        return;
    }
    fputs("# hi\n[Display]\nmode = Fullscreen\nresolution_3d = 99\n"
          "resolution = 4\nbogus = 1\n"
          "[sound]\nvolume=70\n[keys]\na = Space\nb = Nonsense Key\n"
          "[mystery]\nx=1\n[pad]\nup = dpup | lefty-\n", fp);
    fclose(fp);
    BW_CHECK_EQ("load edited", eidos_settings_load(), 0);
    BW_CHECK_EQ("mode", eidos_settings_get(EIDOS_OPT_DISPLAY_MODE),
                EIDOS_DISPLAY_FULLSCREEN);
    BW_CHECK_EQ("bad resolution keeps default (and the old key is dropped)",
                eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 0);
    BW_CHECK_EQ("volume", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 70);
    BW_CHECK_EQ("a is Space", eidos_settings_get_key(0, 0), SDL_SCANCODE_SPACE);
    BW_CHECK_EQ("b emptied", eidos_settings_get_key(1, 0), 0);
    BW_CHECK_EQ("untouched button keeps default",
                eidos_settings_get_key(2, 0), SDL_SCANCODE_S);

    /* Command-line overrides apply but are not saved. */
    eidos_settings_load();
    for (i = 1; i < 9; i++) {
        int rc = eidos_settings_parse_arg(9, argv_a, &i);
        BW_CHECK_EQ("arg consumed", rc, 1);
    }
    BW_CHECK_EQ("override mode", eidos_settings_get(EIDOS_OPT_DISPLAY_MODE),
                EIDOS_DISPLAY_FULLSCREEN);
    BW_CHECK_EQ("override resolution",
                eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 3);
    BW_CHECK_EQ("override volume", eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 40);
    BW_CHECK_EQ("override layout",
                eidos_settings_get(EIDOS_OPT_LAYOUT_ARRANGEMENT),
                EIDOS_LAYOUT_HORIZONTAL);
    BW_CHECK_EQ("override swap", eidos_settings_get(EIDOS_OPT_LAYOUT_SWAP), 1);
    BW_CHECK_EQ("override is not dirty", eidos_settings_dirty(), 0);
    eidos_settings_set(EIDOS_OPT_LAYOUT_GAP, 6);
    BW_CHECK_EQ("commit with overrides", eidos_settings_commit(), 0);
    eidos_settings_load();
    BW_CHECK_EQ("override not saved: mode",
                eidos_settings_get(EIDOS_OPT_DISPLAY_MODE),
                EIDOS_DISPLAY_FULLSCREEN);      /* the file's, not the flag's */
    BW_CHECK_EQ("override not saved: volume",
                eidos_settings_get(EIDOS_OPT_SOUND_VOLUME), 70);
    BW_CHECK_EQ("override not saved: resolution",
                eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION), 0);
    BW_CHECK_EQ("real change saved", eidos_settings_get(EIDOS_OPT_LAYOUT_GAP), 6);
    i = 1;
    BW_CHECK_EQ("bad value", eidos_settings_parse_arg(3, argv_bad, &i), -1);
    /* speech: nobody chose, and nothing of it is in the file */
    eidos_settings_load();
    BW_CHECK_EQ("speech: nobody chose", eidos_settings_speech_from(), EIDOS_SPEECH_OPEN);
    BW_CHECK_EQ("and it is off", eidos_settings_get(EIDOS_OPT_SPEECH), 0);
    BW_CHECK_EQ("commit", eidos_settings_commit(), 0);
    BW_CHECK_EQ("the file does not know it", file_has("speech") || file_has("walking_sounds") || file_has("footsteps") || file_has("progress_bars"), 0);
    /* the launcher's switch: for this run, not written, and no reader found changes it */
    for (i = 1; i < 3; i++) {
        BW_CHECK_EQ("--speech off", eidos_settings_parse_arg(3, argv_speech, &i), 1);
    }
    eidos_settings_speech_found();
    BW_CHECK_EQ("told off", eidos_settings_get(EIDOS_OPT_SPEECH), 0);
    BW_CHECK_EQ("by the command line", eidos_settings_speech_from(), EIDOS_SPEECH_TOLD);
    for (i = 3; i < 5; i++) {
        BW_CHECK_EQ("--speech on", eidos_settings_parse_arg(5, argv_speech, &i), 1);
    }
    BW_CHECK_EQ("told on", eidos_settings_get(EIDOS_OPT_SPEECH), 1);
    eidos_settings_defaults();
    BW_CHECK_EQ("a reset leaves the voice", eidos_settings_get(EIDOS_OPT_SPEECH), 1);
    BW_CHECK_EQ("commit with it", eidos_settings_commit(), 0);
    BW_CHECK_EQ("not in the file either", file_has("speech"), 0);
    /* a screen reader was found: on for now, still nobody's choice */
    eidos_settings_load();
    eidos_settings_speech_found();
    BW_CHECK_EQ("a reader found", eidos_settings_get(EIDOS_OPT_SPEECH), 1);
    BW_CHECK_EQ("nothing to save", eidos_settings_dirty(), 0);
    BW_CHECK_EQ("commit then", eidos_settings_commit(), 0);
    BW_CHECK_EQ("nor in the file", file_has("speech"), 0);
    /* the player's choice counts before a reader, and is kept */
    eidos_settings_set(EIDOS_OPT_SPEECH, 0);
    BW_CHECK_EQ("commit a choice", eidos_settings_commit(), 0);
    BW_CHECK_EQ("it is in the file", file_has("speech = off"), 1);
    eidos_settings_load();
    eidos_settings_speech_found();
    BW_CHECK_EQ("chosen off", eidos_settings_get(EIDOS_OPT_SPEECH), 0);
    BW_CHECK_EQ("by the player", eidos_settings_speech_from(), EIDOS_SPEECH_CHOSEN);
    eidos_settings_set(EIDOS_OPT_SPEECH, 1);
    BW_CHECK_EQ("commit on", eidos_settings_commit(), 0);
    eidos_settings_load();
    BW_CHECK_EQ("chosen on", eidos_settings_get(EIDOS_OPT_SPEECH), 1);
    i = 1;
    BW_CHECK_EQ("not ours", eidos_settings_parse_arg(2, (char *[]){ "x", "--frames" }, &i), 0);

    {
        char buf[32];
        eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 55);
        BW_CHECK_EQ("text", strcmp(eidos_settings_value_text(
            EIDOS_OPT_SOUND_VOLUME, buf, sizeof buf), "55%"), 0);
        BW_CHECK_EQ("clamped", (eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 500),
                                eidos_settings_get(EIDOS_OPT_SOUND_VOLUME)), 100);
    }
    remove(INI);
}

/* The game's own options (sdk/game_options.c in the game): a save's five values here, when g_game_on. */
static int g_game_on;
static int g_game_val[5] = { 2, 1, 1, 1, 0 };

int bw_game_option_get(int which);
int bw_game_option_set(int which, int value);

int bw_game_option_get(int which)
{
    return g_game_on && which >= 0 && which < 5 ? g_game_val[which] : -1;
}

int bw_game_option_set(int which, int value)
{
    if (!g_game_on || which < 0 || which >= 5) {
        return -1;
    }
    if (which == 4 && value == 1) {
        return EIDOS_SETTINGS_REFUSED;      /* (the game's "no save" refusal) */
    }
    g_game_val[which] = value;
    return 0;
}

/* The variable as getenv reads it: on Windows SDL's call does not reach the C library's copy.  "" unsets it. */
static void light_env(const char *value)
{
#ifdef _WIN32
    (void)_putenv_s("EIDOS_LIGHT_SHADOWS", value);
#else
    if (value[0] == '\0') {
        (void)unsetenv("EIDOS_LIGHT_SHADOWS");
    } else {
        (void)setenv("EIDOS_LIGHT_SHADOWS", value, 1);
    }
#endif
}

/* The game's own shadows by default where the GPU is weak, also with a file that has the old default. */
static void test_light_shadows(void)
{
    char line[256];
    int kept = 0;
    FILE *fp = fopen(INI, "w");

    BW_CHECK_EQ("light: the old file", fp != NULL, 1);
    if (fp == NULL) {
        return;
    }
    fputs("[display]\nshadows = soft\n", fp);
    fclose(fp);
    eidos_settings_set_path(INI);
    eidos_settings_load();
    BW_CHECK_EQ("elsewhere the file's choice", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_SOFT);

    light_env("1");
    eidos_settings_load();
    BW_CHECK_EQ("light: the old default is dropped", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_ORIGINAL);
    BW_CHECK_EQ("light: Defaults gives the same", eidos_settings_option(EIDOS_OPT_SHADOWS)->def, EIDOS_SHADOWS_ORIGINAL);

    eidos_settings_set(EIDOS_OPT_SHADOWS, EIDOS_SHADOWS_SOFT);
    BW_CHECK_EQ("light: saved", eidos_settings_commit(), 0);
    eidos_settings_load();
    BW_CHECK_EQ("light: the player's soft is kept", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_SOFT);
    fp = fopen(INI, "r");
    while (fp != NULL && fgets(line, sizeof line, fp) != NULL) {
        kept |= strcmp(line, "outdoor_shadows = soft\n") == 0;
    }
    if (fp != NULL) {
        fclose(fp);
    }
    BW_CHECK_EQ("light: under its own key", kept, 1);

    fp = fopen(INI, "w");
    if (fp != NULL) {
        fputs("[display]\nshadows = sharp\n", fp);
        fclose(fp);
    }
    eidos_settings_load();
    BW_CHECK_EQ("light: a Sharp chosen before is kept", eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_SHARP);

    fp = fopen(INI, "w");
    if (fp != NULL) {
        fputs("[display]\noutdoor_shadows = original\nshadows = sharp\n", fp);
        fclose(fp);
    }
    eidos_settings_load();
    BW_CHECK_EQ("light: the own key wins over an old sharp before or after it",
                eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_ORIGINAL);
    fp = fopen(INI, "w");
    if (fp != NULL) {
        fputs("[display]\nshadows = sharp\noutdoor_shadows = original\n", fp);
        fclose(fp);
    }
    eidos_settings_load();
    BW_CHECK_EQ("light: the own key wins after an old sharp too",
                eidos_settings_get(EIDOS_OPT_SHADOWS), EIDOS_SHADOWS_ORIGINAL);

    light_env("0");
    BW_CHECK_EQ("light: 0 is off", strcmp(eidos_settings_option(EIDOS_OPT_SHADOWS)->key, "shadows"), 0);
    light_env("1");
    BW_CHECK_EQ("light: 1 is on", strcmp(eidos_settings_option(EIDOS_OPT_SHADOWS)->key, "outdoor_shadows"), 0);

    light_env("");
    eidos_settings_load();
    remove(INI);
}

static void test_game_options(void)
{
    char text[4096];
    FILE *fp;
    size_t n;
    int dirty;

    (void)eidos_settings_commit();
    dirty = eidos_settings_dirty();
    BW_CHECK_EQ("clean before", dirty, 0);
    BW_CHECK_EQ("a game option", eidos_settings_option_is_game(EIDOS_OPT_GAME_TEXT_SPEED), 1);
    BW_CHECK_EQ("the last game option", eidos_settings_option_is_game(EIDOS_OPT_GAME_BUTTON_MODE), 1);
    BW_CHECK_EQ("not a game option", eidos_settings_option_is_game(EIDOS_OPT_FAST_SPEED), 0);

    /* no game: the game's defaults, and nothing to set */
    g_game_on = 0;
    BW_CHECK_EQ("no game: text speed mid", eidos_settings_get(EIDOS_OPT_GAME_TEXT_SPEED), 1);
    BW_CHECK_EQ("no game: save before IR", eidos_settings_get(EIDOS_OPT_GAME_BUTTON_MODE), 0);
    BW_CHECK_EQ("no game: a set fails", eidos_settings_set(EIDOS_OPT_GAME_TEXT_SPEED, 2), -1);

    /* a game: the save's values, read and written there and nowhere else */
    g_game_on = 1;
    BW_CHECK_EQ("the save's text speed", eidos_settings_get(EIDOS_OPT_GAME_TEXT_SPEED), 2);
    BW_CHECK_EQ("the save's sound", eidos_settings_get(EIDOS_OPT_GAME_SOUND), 1);
    BW_CHECK_EQ("a set", eidos_settings_set(EIDOS_OPT_GAME_TEXT_SPEED, 0), 0);
    BW_CHECK_EQ("written to the save", g_game_val[0], 0);
    BW_CHECK_EQ("read back", eidos_settings_get(EIDOS_OPT_GAME_TEXT_SPEED), 0);
    BW_CHECK_EQ("a value past the last is the last", eidos_settings_set(EIDOS_OPT_GAME_BATTLE_SCENE, 9), 0);
    BW_CHECK_EQ("clamped", g_game_val[1], 1);
    BW_CHECK_EQ("the game's refusal comes back",
                eidos_settings_set(EIDOS_OPT_GAME_BUTTON_MODE, 1), EIDOS_SETTINGS_REFUSED);
    BW_CHECK_EQ("the refused value is not set", eidos_settings_get(EIDOS_OPT_GAME_BUTTON_MODE), 0);
    BW_CHECK_EQ("the settings are not dirty by it", eidos_settings_dirty(), 0);

    /* the settings file never holds them */
    BW_CHECK_EQ("commit", eidos_settings_commit(), 0);
    fp = fopen(INI, "rb");
    BW_CHECK_EQ("the file is there", fp != NULL, 1);
    if (fp != NULL) {
        n = fread(text, 1, sizeof text - 1, fp);
        text[n] = '\0';
        fclose(fp);
        BW_CHECK_EQ("no [game] section in the file", strstr(text, "[game]") == NULL, 1);
        BW_CHECK_EQ("no game option in the file", strstr(text, "text_speed") == NULL, 1);
    }
    /* a reset of the port's settings leaves the save's alone */
    eidos_settings_defaults();
    BW_CHECK_EQ("defaults keep the save's value", eidos_settings_get(EIDOS_OPT_GAME_TEXT_SPEED), 0);
    eidos_settings_revert();
    g_game_on = 0;
}

static void test_gain(void)
{
    BW_CHECK_EQ("gain 100", eidos_audio_gain(12345, 100), 12345);
    BW_CHECK_EQ("gain 50", eidos_audio_gain(1000, 50), 500);
    BW_CHECK_EQ("gain 50 neg", eidos_audio_gain(-1000, 50), -500);
    BW_CHECK_EQ("gain 0", eidos_audio_gain(-32768, 0), 0);
    BW_CHECK_EQ("saturate hi", eidos_audio_gain(30000, 200), 32767);
    BW_CHECK_EQ("saturate lo", eidos_audio_gain(-30000, 200), -32768);
}

/* A made-up pad of a maker, plugged in and pressed once, so it is the one in use. */
static SDL_Joystick *g_stick;
static SDL_JoystickID g_stick_id;

static u32 press(EidosPlatform *p, int button)
{
    u32 now;

    SDL_SetJoystickVirtualButton(g_stick, button, true);
    (void)eidos_platform_pump(p);
    now = eidos_platform_buttons(p);
    SDL_SetJoystickVirtualButton(g_stick, button, false);
    (void)eidos_platform_pump(p);
    return now;
}

static int plug(EidosPlatform *p, int vendor, int product)
{
    SDL_VirtualJoystickDesc d;

    if (g_stick != NULL) {
        SDL_CloseJoystick(g_stick);
        SDL_DetachVirtualJoystick(g_stick_id);
    }
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.vendor_id = (Uint16)vendor;
    d.product_id = (Uint16)product;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
    g_stick_id = SDL_AttachVirtualJoystick(&d);
    g_stick = g_stick_id != 0 ? SDL_OpenJoystick(g_stick_id) : NULL;
    if (g_stick == NULL) {
        return 0;
    }
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(g_stick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    (void)eidos_platform_pump(p);
    return press(p, SDL_GAMEPAD_BUTTON_DPAD_UP) == EIDOS_PAD_UP;
}

#define SWITCH p, 0x057e, 0x2009
#define XBOX   p, 0x045e, 0x0b12

static int button_of(u32 mask)
{
    int b;

    for (b = 0; b < eidos_settings_button_count() && eidos_settings_button(b)->mask != mask; b++) {
    }
    return b;
}

/* Which button confirms, on each maker's pad, after the player bound something. */
static void test_face_buttons(EidosPlatform *p)
{
    eidos_settings_reset_bindings();
    if (!plug(SWITCH)) {
        printf("test_settings: SDL makes no pad here: %s\n", SDL_GetError());
        return;
    }
    BW_CHECK_EQ("Switch: A is on the right", press(p, SDL_GAMEPAD_BUTTON_EAST), EIDOS_PAD_A);
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_FAST), 0, EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    BW_CHECK_EQ("and stays there with fast forward on a trigger", press(p, SDL_GAMEPAD_BUTTON_EAST), EIDOS_PAD_A);
    BW_CHECK_EQ("A, B, X and Y are not the player's by that", eidos_settings_pad_custom(), 0);
    BW_CHECK_EQ("an Xbox pad", plug(XBOX), 1);
    BW_CHECK_EQ("its lower button confirms all the same", press(p, SDL_GAMEPAD_BUTTON_SOUTH), EIDOS_PAD_A);
    BW_CHECK_EQ("its right one is back", press(p, SDL_GAMEPAD_BUTTON_EAST), EIDOS_PAD_B);
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_SELECT), 0, EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_LEFT_STICK);
    BW_CHECK_EQ("bound there: the Switch's keeps its own", plug(SWITCH) && press(p, SDL_GAMEPAD_BUTTON_EAST) == EIDOS_PAD_A, 1);

    /* a face button bound: all four are the player's, as this pad showed them */
    BW_CHECK_EQ("the Xbox pad again", plug(XBOX), 1);
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_START), 0, EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_NORTH);
    BW_CHECK_EQ("START on the upper one", press(p, SDL_GAMEPAD_BUTTON_NORTH), EIDOS_PAD_START);
    BW_CHECK_EQ("the lower one still confirms", press(p, SDL_GAMEPAD_BUTTON_SOUTH), EIDOS_PAD_A);
    BW_CHECK_EQ("the player's now", eidos_settings_pad_custom(), 1);
    /* the DS's own places by hand, then another button: they stay (#28) */
    eidos_settings_reset_bindings();
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_A), 0, EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_EAST);
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_X), 0, EIDOS_PADBIND_BUTTON, SDL_GAMEPAD_BUTTON_NORTH);
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_FAST), 0, EIDOS_PADBIND_AXIS_POS, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    BW_CHECK_EQ("A set to the right by hand stays", press(p, SDL_GAMEPAD_BUTTON_EAST), EIDOS_PAD_A);
    BW_CHECK_EQ("and B below", press(p, SDL_GAMEPAD_BUTTON_SOUTH), EIDOS_PAD_B);
    eidos_settings_reset_bindings();
}


/* Whether `button` is on that control of the pad, as the pad in use reads it. */
static int is_on(u32 mask, int kind, int index)
{
    int s, k, n, yes = 0;

    for (s = 0; s < EIDOS_BIND_SLOTS; s++) {
        yes |= eidos_settings_get_pad(button_of(mask), s, &k, &n) == 0 && k == kind && n == index;
    }
    return yes;
}

/* "Speech commands" and the two "Restore defaults". */
static void test_speech_button(EidosPlatform *p)
{
    const int speech = button_of(EIDOS_PAD_SPEECH);
    const int LT = SDL_GAMEPAD_AXIS_LEFT_TRIGGER, POS = EIDOS_PADBIND_AXIS_POS, BTN = EIDOS_PADBIND_BUTTON;
    EidosCaptured c;

    eidos_settings_reset_speech_binds();
    eidos_settings_reset_bindings();
    if (!plug(XBOX)) {
        return;
    }
    /* Controls: the game's buttons back, the speech's where it is, and nothing on both */
    (void)eidos_settings_set_pad(speech, 0, POS, LT);
    BW_CHECK_EQ("L gave the trigger", is_on(EIDOS_PAD_L, POS, LT), 0);
    eidos_settings_reset_bindings();
    BW_CHECK_EQ("Controls restored: the speech keeps the trigger", is_on(EIDOS_PAD_SPEECH, POS, LT), 1);
    BW_CHECK_EQ("and L is not on it too", is_on(EIDOS_PAD_L, POS, LT), 0);
    /* the next start: as it was */
    BW_CHECK_EQ("saved", eidos_settings_commit(), 0);
    eidos_settings_defaults();
    BW_CHECK_EQ("read again", eidos_settings_load(), 0);
    BW_CHECK_EQ("the speech still has the trigger", is_on(EIDOS_PAD_SPEECH, POS, LT), 1);
    /* Accessibility: what it had goes back */
    eidos_settings_reset_speech_binds();
    BW_CHECK_EQ("Accessibility restored: the speech is on nothing", is_on(EIDOS_PAD_SPEECH, POS, LT), 0);
    BW_CHECK_EQ("L has the trigger again", is_on(EIDOS_PAD_L, POS, LT), 1);
    /* moved on: what it was on before is the game's again, on the pad and on the keyboard */
    (void)eidos_settings_set_pad(speech, 0, POS, LT);
    (void)eidos_settings_set_pad(speech, 0, BTN, SDL_GAMEPAD_BUTTON_LEFT_STICK);
    BW_CHECK_EQ("moved: L has the trigger again", is_on(EIDOS_PAD_L, POS, LT), 1);
    BW_CHECK_EQ("the speech is on the stick", is_on(EIDOS_PAD_SPEECH, BTN, SDL_GAMEPAD_BUTTON_LEFT_STICK), 1);
    (void)eidos_settings_set_key(speech, 0, SDL_SCANCODE_RETURN);
    (void)eidos_settings_set_key(speech, 0, SDL_SCANCODE_F);
    BW_CHECK_EQ("START has Enter again", eidos_settings_get_key(button_of(EIDOS_PAD_START), 0), SDL_SCANCODE_RETURN);
    BW_CHECK_EQ("the pad's is untouched by the key", is_on(EIDOS_PAD_SPEECH, BTN, SDL_GAMEPAD_BUTTON_LEFT_STICK), 1);
    eidos_settings_reset_speech_binds();
    /* a face button keeps its place through the reset, and the others theirs */
    (void)eidos_settings_set_pad(speech, 0, BTN, SDL_GAMEPAD_BUTTON_WEST);
    eidos_settings_reset_bindings();
    BW_CHECK_EQ("the left button is still the speech's", is_on(EIDOS_PAD_SPEECH, BTN, SDL_GAMEPAD_BUTTON_WEST), 1);
    BW_CHECK_EQ("and nothing of the game's", press(p, SDL_GAMEPAD_BUTTON_WEST) & 0xFFFu, 0u);
    BW_CHECK_EQ("the upper one is Y", press(p, SDL_GAMEPAD_BUTTON_NORTH), EIDOS_PAD_Y);
    BW_CHECK_EQ("the lower one confirms", press(p, SDL_GAMEPAD_BUTTON_SOUTH), EIDOS_PAD_A);
    /* Delete: on nothing, and X is back */
    memset(&c, 0, sizeof c);
    c.scancode = SDL_SCANCODE_K;
    BW_CHECK_EQ("K is no Delete", eidos_settings_speech_cleared(speech, &c), 0);
    c.scancode = SDL_SCANCODE_DELETE;
    BW_CHECK_EQ("Delete on another button is a key", eidos_settings_speech_cleared(0, &c), 0);
    BW_CHECK_EQ("Delete", eidos_settings_speech_cleared(speech, &c), 1);
    BW_CHECK_EQ("the left button is X again", press(p, SDL_GAMEPAD_BUTTON_WEST), EIDOS_PAD_X);
    /* on a control the game has as shipped and needs: not after a reset */
    eidos_settings_reset_bindings();
    (void)eidos_settings_set_pad(button_of(EIDOS_PAD_A), 0, POS, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    (void)eidos_settings_set_pad(speech, 0, BTN, SDL_GAMEPAD_BUTTON_SOUTH);
    eidos_settings_reset_bindings();
    BW_CHECK_EQ("A has its button back", press(p, SDL_GAMEPAD_BUTTON_SOUTH), EIDOS_PAD_A);
    BW_CHECK_EQ("the speech let it go", is_on(EIDOS_PAD_SPEECH, BTN, SDL_GAMEPAD_BUTTON_SOUTH), 0);
    /* a key, the same way */
    (void)eidos_settings_set_key(speech, 0, eidos_settings_get_key(button_of(EIDOS_PAD_START), 0));
    eidos_settings_reset_bindings();
    BW_CHECK_EQ("START's key stays the speech's", eidos_settings_get_key(speech, 0) != 0, 1);
    BW_CHECK_EQ("and is not START's too", eidos_settings_get_key(speech, 0) != eidos_settings_get_key(button_of(EIDOS_PAD_START), 0), 1);
    eidos_settings_reset_speech_binds();
    BW_CHECK_EQ("until Accessibility is restored", eidos_settings_get_key(button_of(EIDOS_PAD_START), 0) != 0, 1);
    eidos_settings_reset_bindings();
}

int main(void)
{
    EidosPlatformConfig cfg;
    EidosPlatform *p = NULL;

    SDL_setenv_unsafe("SDL_VIDEODRIVER", "dummy", 0);
    SDL_setenv_unsafe("SDL_AUDIODRIVER", "dummy", 0);
    /* the pads made up here alone, whatever is plugged into the computer */
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x045e/0x0b12,0x057e/0x2009");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    test_geometry();
    test_reshape();
    test_gain();

    eidos_settings_set_path(INI);
    remove(INI);
    eidos_settings_load();
    memset(&cfg, 0, sizeof cfg);
    eidos_settings_fill_config(&cfg);
    cfg.audio = 1;
    cfg.audio_push = 1;
    if (eidos_platform_init(&p, &cfg) != 0) {
        printf("no SDL video (dummy driver unavailable): skipped\n");
        BW_REPORT("test_settings");
    }
    eidos_settings_attach(p);
    test_platform_modes(p);
    test_window_follows_layout(p);
    {
        char buf[16];
        int v = 0;

        eidos_settings_set(EIDOS_OPT_DISPLAY_RESOLUTION, 0);
        BW_CHECK_EQ("res text auto", strcmp(eidos_settings_value_text(
            EIDOS_OPT_DISPLAY_RESOLUTION, buf, sizeof buf), "auto"), 0);
        eidos_settings_set(EIDOS_OPT_DISPLAY_RESOLUTION, 5);
        BW_CHECK_EQ("res text 5x", strcmp(eidos_settings_value_text(
            EIDOS_OPT_DISPLAY_RESOLUTION, buf, sizeof buf), "5x"), 0);
        BW_CHECK_EQ("fixed N", eidos_settings_internal_scale(), 5);
        eidos_settings_set(EIDOS_OPT_DISPLAY_RESOLUTION, 99);
        BW_CHECK_EQ("res clamps to max",
                    eidos_settings_get(EIDOS_OPT_DISPLAY_RESOLUTION),
                    EIDOS_RESOLUTION_MAX);
        /* Fit follows the window. */
        eidos_settings_set(EIDOS_OPT_DISPLAY_RESOLUTION, 0);
        eidos_settings_set(EIDOS_OPT_LAYOUT_ARRANGEMENT, EIDOS_LAYOUT_VERTICAL);
        eidos_settings_set(EIDOS_OPT_LAYOUT_SWAP, 0);
        eidos_settings_set(EIDOS_OPT_LAYOUT_GAP, 0);
        eidos_settings_set(EIDOS_OPT_DISPLAY_WIDTH, 512);
        eidos_settings_set(EIDOS_OPT_DISPLAY_HEIGHT, 768);
        v = eidos_settings_internal_scale();
        BW_CHECK_EQ("fit at 512x768", v, 2);
        eidos_settings_set(EIDOS_OPT_DISPLAY_WIDTH, 1024);
        eidos_settings_set(EIDOS_OPT_DISPLAY_HEIGHT, 1536);
        BW_CHECK_EQ("fit at 1024x1536 capped", eidos_settings_internal_scale(), 2);
        eidos_settings_revert();
    }
    eidos_settings_set(EIDOS_OPT_SOUND_VOLUME, 50);
    {
        s16 frames[64];
        memset(frames, 0x11, sizeof frames);
        eidos_platform_queue_audio(p, frames, 32);   /* runs with a gain */
    }
    test_bindings(p);
    test_face_buttons(p);
    test_speech_button(p);
    eidos_settings_detach();
    eidos_platform_quit(p);
    test_file();
    test_light_shadows();
    test_game_options();
    /* The relay's port: 4141 by default, and typed as digits. */
    eidos_settings_net_defaults();
    BW_CHECK_EQ("the relay port is the relay's own",
                eidos_settings_net_relay_port(), 4141);
    eidos_settings_net_port_text_begin(0);
    BW_CHECK_EQ("the typing starts empty",
                strcmp(eidos_settings_net_port_text(0), ""), 0);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_5);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_X);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_0);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_0);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_0);
    BW_CHECK_EQ("digits only", strcmp(eidos_settings_net_port_text(0), "5000"), 0);
    BW_CHECK_EQ("Enter keeps it",
                eidos_settings_net_text_key(SDL_SCANCODE_RETURN), 1);
    BW_CHECK_EQ("the port is the typed one", eidos_settings_net_relay_port(), 5000);
    eidos_settings_net_port_text_begin(0);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_RETURN);
    BW_CHECK_EQ("an empty text keeps the port", eidos_settings_net_relay_port(), 5000);
    /* The address takes a name and a port after a colon (';' is the key). */
    eidos_settings_net_relay_text_begin();
    (void)eidos_settings_net_text_key(SDL_SCANCODE_A);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_PERIOD);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_B);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_SEMICOLON);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_9);
    (void)eidos_settings_net_text_key(SDL_SCANCODE_RETURN);
    BW_CHECK_EQ("a domain with a port", strcmp(eidos_settings_net_relay(), "a.b:9"), 0);
    eidos_settings_net_defaults();

    BW_REPORT("test_settings");
}
