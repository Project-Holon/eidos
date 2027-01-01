/*
 * games/bw2/live.c -- --live FILE: a test played step by step.
 *
 * The game does what the lines of the file say and stands still at its end
 * until a line is added, so whoever plays can look at a picture first:
 *
 *     press KEYS N        hold (A, UP, L+R) for N frames, then 2 frames of rest
 *     mash KEYS N         press every 20 frames for N frames
 *     talk N              A every 20 frames until no event runs, N at most
 *     until KEYS zone Z N the same until the field of zone Z runs, N at most (KEYS - for none);
 *     until KEYS person ID N   until this person is on the map
 *     until KEYS ov O N   until overlay O is loaded, until KEYS gone O N until it is not
 *     touch X Y N         the stylus on the lower screen for N frames
 *     pad STEP            a gamepad SDL makes up: add xbox, down start, up start (engine/platform/test_pad.h)
 *     finger ID KIND X Y  a finger of the window system, KIND 0 down, 1 moved, 2 up, X Y in the window
 *     wait N              N frames
 *     shot NAME           a picture, NAME.bmp in the --shot-dir
 *     film NAME STEP N    a picture every STEP frames until the field is quiet, N frames at most: NAME_00020.bmp ...
 *     meet FILE           waits for the other game's `meet` of the same file (two games of one test)
 *     quit
 *
 * and the steps of live_field.c, which read the map, and of debug.c (a warp,
 * a party, a battle).
 */

#include <stdio.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define nap() Sleep(20)
#else
#include <time.h>
static void nap(void) { struct timespec t = { 0, 20000000 }; nanosleep(&t, NULL); }
#endif

#include "input.h"

#include "debug.h"
#include "live.h"

/* engine/platform/platform.c */
extern int eidos_platform_test_pad(const char *step);
extern void eidos_platform_test_finger(int id, int kind, int x, int y);

static FILE *g_file;
static const char *g_dir;
static int g_walking;
static char g_line[256], g_shot[80];
static size_t g_used;
static unsigned g_left, g_mash;     /* frames of the step in hand */
static unsigned g_film, g_filmed;   /* film: its step, or 0, and its frames so far */
static char g_film_name[40];
static unsigned g_quiet;            /* talk: frames without an event, plus one */
static u32 g_mash_keys;
static char g_until;             /* z, o, g: what ends the presses early */
static unsigned g_until_no;
static char g_meet[200];             /* meet: its file while the other game is not there */
static long g_met;                  /* and the file's size when it is */

int bw2_live_open(const char *path, const char *out_dir)
{
    g_dir = out_dir;
    g_file = fopen(path, "rb");
    return g_file != NULL ? 0 : -1;
}

const char *bw2_live_shot(void)
{
    return g_shot[0] != '\0' ? g_shot : NULL;
}

/* 1: a whole line is in g_line. */
static int read_line(void)
{
    int c;

    clearerr(g_file);
    while ((c = fgetc(g_file)) != EOF) {
        if (c == '\n') {
            g_line[g_used] = '\0';
            g_used = 0;
            return 1;
        }
        if (c != '\r' && g_used + 1 < sizeof g_line) {
            g_line[g_used++] = (char)c;
        }
    }
    return 0;
}

static u32 keys_of(char *names)
{
    u32 keys = 0;
    char *k;

    for (k = strtok(names, "+"); k != NULL; k = strtok(NULL, "+")) {
        u32 b = bw_input_button_by_name(k);

        if (b == 0) {
            fprintf(stderr, "eidos_bw2: live: no key %s\n", k);
        }
        keys |= b;
    }
    return keys;
}

/* Each game adds a byte to the file; an odd size is a game that waits. */
static void meet(const char *path)
{
    FILE *f = fopen(path, "ab");

    if (f != NULL) {
        fputc('.', f);
        fseek(f, 0, SEEK_END);
        g_met = (ftell(f) + 1) / 2 * 2;
        fclose(f);
        snprintf(g_meet, sizeof g_meet, "%s", path);
    }
}

static int still_alone(void)
{
    FILE *f;
    long n = 0;

    if (g_meet[0] == '\0') {
        return 0;
    }
    if ((f = fopen(g_meet, "rb")) != NULL) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        fclose(f);
    }
    if (n >= g_met) {
        g_meet[0] = '\0';
    }
    return g_meet[0] != '\0';
}

static int start_step(void)
{
    char a[80] = "", path[200];
    unsigned n = 0, x, y, kind;
    u32 now = bw_input_frame_number();

    if (strcmp(g_line, "quit") == 0) {
        return 0;
    }
    if (bw2_debug_line(g_line)) {
        ;
    } else if (sscanf(g_line, "press %79s %u", a, &n) == 2) {
        (void)bw_input_script_press(now, keys_of(a), n);
        g_left = n + 2u;
    } else if (sscanf(g_line, "mash %79s %u", a, &n) == 2) {
        g_mash_keys = keys_of(a);
        g_mash = g_left = n;
    } else if (sscanf(g_line, "until %79s %15s %u %u", a, path, &x, &n) == 4) {
        g_mash_keys = a[0] == '-' ? 0u : keys_of(a);
        g_mash = g_left = n;
        g_until = path[0];
        g_until_no = x;
    } else if (sscanf(g_line, "talk %u", &n) == 1) {
        g_mash_keys = BW_KEY_A;
        g_mash = g_left = n;
        g_quiet = 1;
    } else if (sscanf(g_line, "touch %u %u %u", &x, &y, &n) == 3) {
        (void)bw_input_script_touch(now, (int)x, (int)y, n);
        g_left = n + 2u;
    } else if (strncmp(g_line, "pad ", 4) == 0) {
        if (eidos_platform_test_pad(g_line + 4) != 0) {
            fprintf(stderr, "eidos_bw2: live: no such pad step: %s\n", g_line + 4);
        }
        g_left = 2;
    } else if (sscanf(g_line, "finger %u %u %u %u", &n, &kind, &x, &y) == 4) {
        eidos_platform_test_finger((int)n, (int)kind, (int)x, (int)y);
        g_left = 2;
    } else if (sscanf(g_line, "meet %199s", path) == 1) {
        meet(path);
    } else if (sscanf(g_line, "wait %u", &n) == 1) {
        g_left = n;
    } else if (sscanf(g_line, "shot %79s", a) == 1) {
        memcpy(g_shot, a, sizeof g_shot);
        g_left = 1;
    } else if (sscanf(g_line, "film %39s %u %u", g_film_name, &n, &x) == 3 && n > 0) {
        snprintf(a, sizeof a, "quiet %u", x);
        (void)bw2_debug_line(a);
        g_film = n;
        g_filmed = 0;
    } else if (bw2_live_field(g_line, g_dir)) {
        g_walking = 1;
    } else if (g_line[0] != '\0') {
        fprintf(stderr, "eidos_bw2: live: not a step: %s\n", g_line);
    }
    return 1;
}

int bw2_live_step(void (*idle)(void))
{
    g_shot[0] = '\0';
    bw2_debug_frame();
    if (g_walking) {
        g_walking = bw2_live_walk();
        if (g_walking) {
            return 1;
        }
        g_left = 2;
    }
    while (g_left == 0) {
        if (bw2_debug_waiting()) {
            if (g_film != 0 && ++g_filmed % g_film == 0) {
                snprintf(g_shot, sizeof g_shot, "%s_%05u", g_film_name, g_filmed);
            }
            return 1;
        }
        if (still_alone()) {
            return 1;
        }
        g_film = 0;
        g_mash = 0;
        g_until = 0;
        g_quiet = 0;
        if (!read_line()) {
            idle();
            nap();
        } else if (!start_step()) {
            return 0;
        } else if (g_walking) {
            return 1;
        }
    }
    if (g_quiet != 0) {
        g_quiet = bw2_live_busy() ? 1 : g_quiet + 1;
        if (g_quiet > 30 && g_left > 2) {
            g_left = 2;
        }
    }
    if (g_until != 0 && g_left > 2 && (g_until == 'p' ? bw2_live_person((int)g_until_no) : bw2_debug_reached(g_until, g_until_no))) {
        fprintf(stderr, "eidos_bw2: live: %s: after %u\n", g_line, g_mash - g_left);
        g_left = 2;
        g_mash = 0;
        g_until = 0;
    }
    if (g_mash != 0 && g_mash_keys != 0 && g_quiet < 2 && (g_mash - g_left) % 20u == 0u) {
        (void)bw_input_script_press(bw_input_frame_number(), g_mash_keys, 4);
    }
    g_left--;
    return 1;
}
