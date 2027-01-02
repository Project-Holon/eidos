/*
 * engine/ui/core/script.c -- a scripted player: EIDOS_UI_SCRIPT and the scripted
 * mouse, docs/test-switches.md.
 */

#include "core.h"

extern void bw_preview_begin(void) __attribute__((weak));        /* preview_scene.c */
#include "plat_thread.h"

extern void eidos_platform_test_finger(int id, int kind, int x, int y) __attribute__((weak));
extern int eidos_platform_test_pad(const char *step) __attribute__((weak));

extern void GFL_USE_PlaySeDefaultVolume(u32 seqNo) __attribute__((weak));
extern u32 PM_VOICE_Play(u32 species, u32 form, u32 pan, u32 dual, u32 volumeBiasB,
                         u32 frequencyOffsetB, u32 reverse, void **recordedVoice)
    __attribute__((weak));
static struct { void (*fn)(void *); void *arg; } g_calls[GAME_CALLS];
static volatile u32 g_call_head, g_call_tail;

int eidos_ui_game_call(void (*fn)(void *arg), void *arg)
{
    u32 t = g_call_tail;

    if (fn == NULL || t - g_call_head >= GAME_CALLS) {
        return 0;
    }
    g_calls[t % GAME_CALLS].fn = fn;
    g_calls[t % GAME_CALLS].arg = arg;
    g_call_tail = t + 1;
    return 1;
}

/* ---- EIDOS_UI_SCRIPT: a test's steps (ui.h) ---- */

static struct {
    int loaded;
    char *text;
    const char *pc;             /* the next step */
    int line;
    int waiting;                /* 1 a scene, 2 frames, 3 a picture, 4 a scene with presses */
    char scene[40];
    u32 mash_keys, mash_every;
    u32 need, have, spent;
    char shot[80];
    int shot_due, draw;
    char rec_name[60];          /* "rec": a picture of every frame */
    u32 rec_left, rec_n;
    int quit;
} g_us;
static int g_us_play;           /* a `play` step ran: the script's end does not quit */
static int g_us_freeze;         /* a `freeze` step ran: the game's steps stop */
static int g_us_live;           /* a `live` step ran: the file is read on as it grows */
static long g_us_read;          /* how much of it was read */

static int us_live_more(void);

int eidos_ui_script_frozen(void)
{
    return g_us_freeze || !us_live_more();
}
char g_ui_us_type[128];         /* a `type` step's text for the next frame */

static u32 us_button(const char *s, int n)
{
    static const struct { const char *name; u32 bit; } k[] = {
        { "A", BW_KEY_A }, { "B", BW_KEY_B }, { "X", BW_KEY_X }, { "Y", BW_KEY_Y }, { "L", BW_KEY_L },
        { "R", BW_KEY_R }, { "START", BW_KEY_START }, { "SELECT", BW_KEY_SELECT }, { "UP", BW_KEY_UP },
        { "DOWN", BW_KEY_DOWN }, { "LEFT", BW_KEY_LEFT }, { "RIGHT", BW_KEY_RIGHT },
    };
    unsigned i;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if ((int)strlen(k[i].name) == n && strncmp(k[i].name, s, (size_t)n) == 0) {
            return k[i].bit;
        }
    }
    return 0;
}

/* A `live` script whose steps are all done: the file is asked for more whole
 * lines, and the game stands still until there are some, so whoever writes
 * them (a program that plays by what is said) has all the time it needs. */
static int us_live_more(void)
{
    FILE *f;
    char *more = NULL;
    long size = 0;

    if (!g_us_live || g_us.quit || g_us.waiting != 0 || g_us.pc == NULL || *g_us.pc != '\0') {
        return 1;
    }
    if ((f = fopen(ui_getenv("EIDOS_UI_SCRIPT"), "rb")) != NULL) {
        fseek(f, 0, SEEK_END);
        size = ftell(f) - g_us_read;
        fseek(f, g_us_read, SEEK_SET);
        if (size > 0 && (more = (char *)calloc(1, (size_t)size + 2u)) != NULL
            && fread(more, 1, (size_t)size, f) != (size_t)size) {
            size = 0;
        }
        fclose(f);
    }
    while (more != NULL && size > 0 && more[size - 1] != '\n') {
        size--;                         /* a line still being written waits */
    }
    if (more == NULL || size <= 0) {
        free(more);
#if defined(__wasm__)
        bw_thread_sleep_ns(1000000ull);
#endif
        return 0;
    }
    more[size] = '\0';
    g_us_read += size;
    free(g_us.text);
    g_us.text = more;
    g_us.pc = more;
    return 1;
}

/* The scene's name is `want` (its spaces as underscores; "*": any). */
extern int bw_battle_view_ready(void) __attribute__((weak));   /* sdk/battle_view.c, eidos_boot only */

static int us_scene_is(const char *want)
{
    const char *a = want, *b = g_ui_scene;

    if (strcmp(want, "*") == 0) {
        return 1;
    }
    if (strcmp(want, "battle_map") == 0) {
        /* the battle's real map built, placed and shown: a capture never takes the battle before its map */
        return bw_battle_view_ready != NULL && bw_battle_view_ready();
    }
    while (*a != '\0' && *b != '\0' && (*a == *b || (*a == '_' && *b == ' '))) {
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static u32 us_mask(const char *t)
{
    u32 mask = 0;

    while (*t != '\0') {
        const char *u = t;
        u32 b;

        while (*u != '\0' && *u != '+') {
            u++;
        }
        b = us_button(t, (int)(u - t));
        if (b == 0) {
            return 0;
        }
        mask |= b;
        t = *u == '+' ? u + 1 : u;
    }
    return mask;
}

/* The scripted mouse (below): an event for the test driver's steps. */
static void us_mouse(int x, int y, int kind);

static void us_fail(const char *why)
{
    fprintf(stderr, "eidos: ui script: line %d: %s (scene %s, input frame %u)\n", g_us.line, why, g_ui_scene,
            (unsigned)bw_input_frame_number());
    fflush(stderr);
    if (ui_getenv("EIDOS_UI_SCRIPT_FOLLOW") != NULL) {
        g_us.waiting = 0;               /* the tester sees it and goes on */
        return;
    }
    g_us.quit = 2;
}

/* EIDOS_UI_SCRIPT_FOLLOW=1: at the script's end the game goes on, and whole
 * lines added to the file meanwhile are run: a test can decide the next key
 * by what the game has just said. */
static void us_follow(void)
{
    static u32 wait;
    const size_t had = strlen(g_us.text);
    FILE *f;
    long size;
    char *more;

    if (++wait % 4u != 0u || (f = fopen(ui_getenv("EIDOS_UI_SCRIPT"), "rb")) == NULL) {
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    more = size > (long)had ? (char *)calloc(1, (size_t)size + 2u) : NULL;
    if (more != NULL && fread(more, 1, (size_t)size, f) == (size_t)size) {
        while (size > (long)had && more[size - 1] != '\n') {
            more[--size] = '\0';                /* a line still being written */
        }
        free(g_us.text);
        g_us.text = more;
        g_us.pc = more + had;
    } else {
        free(more);
    }
    fclose(f);
}

/* POSIX's, which the Vita's newlib declares only outside strict C99 (engine/boot/boot.h) */
int setenv(const char *name, const char *value, int overwrite);
int unsetenv(const char *name);

static void us_env(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value != NULL ? value : "");      /* (empty takes it away) */
#else
    (void)(value != NULL ? setenv(name, value, 1) : unsetenv(name));
#endif
}

/* `debug NAME VALUE` sets the switch EIDOS_DEBUG_NAME for the next `debug go`, which makes the switches that act
 * once act again: another battle, party or screen in the same run.  `debug clear` empties those that one set. */
static void us_debug(const char *name, const char *line)
{
    static char set[24][48];
    static int n;
    const char *value = strstr(line, name) + strlen(name);
    int i;

    if (strcmp(name, "clear") == 0) {
        for (i = 0; i < n; i++) {
            us_env(set[i], NULL);
        }
        n = 0;
    } else if (strcmp(name, "go") == 0) {
        g_ui_debug_round++;
    } else if (n < 24) {
        snprintf(set[n], sizeof set[n], "EIDOS_DEBUG_%.30s", name);
        us_env(set[n], *value == ' ' ? value + 1 : value);
        n++;
    }
    ui_getenv_forget();
}

static void ui_script_step(void)
{
    if (!g_us.loaded) {
        const char *path = ui_getenv("EIDOS_UI_SCRIPT");
        FILE *f;
        long size;

        g_us.loaded = 1;
        if (path == NULL || (f = fopen(path, "rb")) == NULL) {
            return;
        }
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        fseek(f, 0, SEEK_SET);
        g_us.text = (char *)calloc(1, (size_t)size + 2u);
        if (g_us.text != NULL && fread(g_us.text, 1, (size_t)size, f) == (size_t)size) {
            g_us.pc = g_us.text;
            g_us_read = size;
        }
        fclose(f);
    }
    if (g_us.pc == NULL || g_us.quit) {
        return;
    }
    if (g_us.draw > 0) {
        g_us.draw--;
    }
    if (g_us.rec_left > 0u) {
        /* a recording: this frame's picture, whatever step is running */
        snprintf(g_us.shot, sizeof g_us.shot, "%s_%04u", g_us.rec_name, (unsigned)g_us.rec_n++);
        g_us.shot_due = 1;
        g_us.draw = 2;
        g_us.rec_left--;
        fprintf(stderr, "eidos: ui script: rec %s (scene %s, input frame %u)\n", g_us.shot, g_ui_scene,
                (unsigned)bw_input_frame_number());
    }
    for (;;) {
        char line[400], cmd[16] = "", a1[80] = "", a2[40] = "", a3[40] = "";
        const char *e;
        int n;

        if (g_us.waiting == 1 || g_us.waiting == 4) {
            g_us.have = us_scene_is(g_us.scene) ? g_us.have + 1u : 0u;
            if (g_us.have < g_us.need) {
                if (g_us.waiting == 4 && g_us.have == 0u && g_us.spent % g_us.mash_every == 0u) {
                    (void)bw_input_script_press(bw_input_frame_number() + 1u, g_us.mash_keys, 2);
                    if (ui_getenv("EIDOS_UI_KEY_LOG") != NULL) {
                        fprintf(stderr, "eidos: ui key: %s down at input frame %u\n",
                                g_us.mash_keys == BW_KEY_A ? "A" : g_us.mash_keys == BW_KEY_B ? "B" : "keys",
                                (unsigned)(bw_input_frame_number() + 1u));
                    }
                }
                if (++g_us.spent > 6000u) {
                    us_fail("the wait timed out");
                }
                return;
            }
            g_us.waiting = 0;
        } else if (g_us.waiting == 2) {
            if (++g_us.have < g_us.need) {
                return;
            }
            g_us.waiting = 0;
        } else if (g_us.waiting == 3) {
            /* two frames shown, then the picture, then one more frame */
            g_us.have++;
            if (g_us.have == 3u) {
                g_us.shot_due = 1;
            }
            if (g_us.have < 5u) {
                g_us.draw = 2;
                return;
            }
            g_us.waiting = 0;
        }
        if (*g_us.pc == '\0') {
            if (ui_getenv("EIDOS_UI_SCRIPT_FOLLOW") != NULL && !g_us_live) {
                us_follow();
                return;
            }
            if (!g_us_play && !g_us_live) {
                g_us.quit = g_us.quit ? g_us.quit : 1;
            }
            return;
        }
        e = g_us.pc;
        while (*e != '\0' && *e != '\n') {
            e++;
        }
        n = (int)(e - g_us.pc);
        n = n > (int)sizeof line - 1 ? (int)sizeof line - 1 : n;
        memcpy(line, g_us.pc, (size_t)n);
        line[n] = '\0';
        g_us.pc = *e == '\n' ? e + 1 : e;
        g_us.line++;
        if (sscanf(line, "%15s %79s %39s %39s", cmd, a1, a2, a3) < 1 || cmd[0] == '#') {
            continue;
        }
        if (strcmp(cmd, "wait") == 0) {
            snprintf(g_us.scene, sizeof g_us.scene, "%.39s", a1);
            g_us.need = a2[0] != '\0' ? (u32)atoi(a2) : 20u;
            g_us.have = 0;
            g_us.spent = 0;
            g_us.waiting = 1;
        } else if (strcmp(cmd, "frames") == 0) {
            g_us.need = (u32)atoi(a1);
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "mash") == 0) {
            snprintf(g_us.scene, sizeof g_us.scene, "%s", a1);
            g_us.mash_keys = us_mask(a2);
            g_us.mash_every = a3[0] != '\0' && atoi(a3) > 0 ? (u32)atoi(a3) : 40u;
            if (g_us.mash_keys == 0) {
                us_fail("an unknown button");
                return;
            }
            g_us.need = 10;
            g_us.have = 0;
            g_us.spent = 0;
            g_us.waiting = 4;
        } else if (strcmp(cmd, "key") == 0) {
            u32 mask = us_mask(a1);

            if (mask == 0) {
                us_fail("an unknown button");
                return;
            }
            (void)bw_input_script_press(bw_input_frame_number() + 1u, mask, a2[0] != '\0' ? (u32)atoi(a2) : 2u);
            if (ui_getenv("EIDOS_UI_KEY_LOG") != NULL) {
                /* (research: when a script's key goes down, for a recording's overlay) */
                fprintf(stderr, "eidos: ui key: %s down at input frame %u\n", a1, (unsigned)(bw_input_frame_number() + 1u));
            }
            g_us.need = 4;
            g_us.have = 0;
            g_us.waiting = 2;           /* the press is taken before the next step */
        } else if (strcmp(cmd, "pckey") == 0) {
            /* `pckey NAME`: a key of the PC's keyboard itself (an SDL scancode name), for what reads the
             * keyboard and not the game's buttons: a rebind's "press a key". */
            if (eidos_settings_test_key(a1) != 0) {
                us_fail("pckey: an unknown key");
                return;
            }
            g_us.need = 4;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "pad") == 0) {
            /* `pad add TYPE`, `pad down BUTTON`, `pad up BUTTON`, `pad axis AXIS VALUE`, `pad gone`: a gamepad SDL
             * makes up, so its presses come as a real one's */
            if (eidos_platform_test_pad == NULL || eidos_platform_test_pad(line + 4) != 0) {
                us_fail("pad: add, down, up, axis or gone, with SDL's names");
                return;
            }
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "type") == 0) {
            /* `type TEXT` (one word), or `type $NAME`: the text of the
             * environment variable NAME, so a test's password is never in
             * the script's file.  Typed on the next frame, as if from the
             * PC's keyboard. */
            const char *t = a1[0] == '$' ? getenv(a1 + 1) : a1;

            if (t == NULL) {
                us_fail("type: no such variable");
                return;
            }
            snprintf(g_ui_us_type, sizeof g_ui_us_type, "%s", t);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "tap") == 0) {
            (void)bw_input_script_touch(bw_input_frame_number() + 1u, atoi(a1), atoi(a2), a3[0] != '\0' ? (u32)atoi(a3) : 3u);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "drag") == 0) {
            /* the stylus down at (X0, Y0), moved to (X1, Y1) and lifted (eidos_ui_drag: about 24 frames) */
            char a4[16] = "";
            const char *p = line;
            int skip;

            for (skip = 0; skip < 4 && *p != '\0'; skip++) {       /* the fourth argument */
                while (*p != '\0' && *p != ' ') p++;
                while (*p == ' ') p++;
            }
            snprintf(a4, sizeof a4, "%s", p);
            eidos_ui_drag(atoi(a1), atoi(a2), atoi(a3), atoi(a4));
            g_us.need = 26;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "cmouse") == 0 || strcmp(cmd, "cclick") == 0) {
            /* the same in the interface's own pixels, X from the canvas's middle */
            us_mouse((g_ui_canvas.w / 2 + atoi(a1)) * g_ui_canvas.k, atoi(a2) * g_ui_canvas.k, cmd[1] == 'm' ? 1 : 0);
            g_us.need = 6;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "cdown") == 0 || strcmp(cmd, "cmove") == 0 || strcmp(cmd, "cup") == 0) {
            /* a held press, a move while held, its release (a drag: the touch scrolling's tests) */
            us_mouse((g_ui_canvas.w / 2 + atoi(a1)) * g_ui_canvas.k, atoi(a2) * g_ui_canvas.k,
                     cmd[1] == 'd' ? 4 : cmd[1] == 'm' ? 1 : 5);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "finger") == 0) {
            /* `finger ID down|move|up X Y`: a real finger event of the window system (two fingers at once; the
             * steps above are one pointer), X from the canvas's middle */
            int x = 0, y = 0;

            if (eidos_platform_test_finger == NULL || sscanf(line, "finger %*s %*s %d %d", &x, &y) != 2) {
                us_fail("finger: ID down|move|up X Y");
                return;
            }
            eidos_platform_test_finger(atoi(a1), a2[0] == 'd' ? 0 : a2[0] == 'm' ? 1 : 2,
                                       (g_ui_canvas.w / 2 + x) * g_ui_canvas.k, y * g_ui_canvas.k);
            g_us.need = 2;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "mouse") == 0 || strcmp(cmd, "click") == 0) {
            us_mouse(atoi(a1), atoi(a2), cmd[0] == 'm' ? 1 : 0);
            g_us.need = 6;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "shot") == 0) {
            snprintf(g_us.shot, sizeof g_us.shot, "%s", a1);
            g_us.have = 0;
            g_us.draw = 2;
            g_us.waiting = 3;
        } else if (strcmp(cmd, "rec") == 0) {
            snprintf(g_us.rec_name, sizeof g_us.rec_name, "%s", a1);
            g_us.rec_left = a2[0] != '\0' ? (u32)atoi(a2) : 60u;
            g_us.rec_n = 0;
        } else if (strcmp(cmd, "theme") == 0) {
            ui_theme_select(a1);
        } else if (strcmp(cmd, "option") == 0) {
            /* `option KEY N`: a setting by its name in settings.ini, to its N-th value */
            int id = 0;

            while (id < eidos_settings_option_count() && strcmp(eidos_settings_option(id)->key, a1) != 0) {
                id++;
            }
            if (id == eidos_settings_option_count() || eidos_settings_set(id, atoi(a2)) < 0) {
                us_fail("option: an unknown setting");
                return;
            }
        } else if (strcmp(cmd, "log") == 0) {
            fprintf(stderr, "eidos: ui script: %s (scene %s, input frame %u)\n", line + 4, g_ui_scene,
                    (unsigned)bw_input_frame_number());
        } else if (strcmp(cmd, "play") == 0) {
            g_us_play = 1;              /* the script's end hands the game to the player */
        } else if (strcmp(cmd, "live") == 0) {
            g_us_live = 1;              /* the file is read on as it grows */
        } else if (strcmp(cmd, "freeze") == 0) {
            g_us_play = 1;              /* the game stops where it is; the interface and */
            g_us_freeze = 1;            /* the window go on (the theme review app) */
        } else if (strcmp(cmd, "warp") == 0) {
            /* `warp ZONE X Z HEIGHT`: tiles, and map units up; the player faces up */
            char a4[16] = "0";

            (void)sscanf(line, "%*s %*s %*s %*s %15s", a4);
            ui_debug_warp_to((u32)atoi(a1), atoi(a2), atoi(a4), atoi(a3));
            g_us.need = 30;
            g_us.have = 0;
            g_us.waiting = 2;
        } else if (strcmp(cmd, "work") == 0 || strcmp(cmd, "flag") == 0) {
            /* `work ID VALUE`, `flag ID 0|1`: an event work or flag of the save */
            ui_debug_event(cmd[0] == 'f', (u32)strtoul(a1, NULL, 0), (u32)strtoul(a2, NULL, 0));
        } else if (strcmp(cmd, "gimmick") == 0) {
            /* `gimmick ID WORD VALUE`: a word of a field gimmick's saved state (a Gym's machines) */
            char a3g[16] = "0";

            (void)sscanf(line, "%*s %*s %*s %15s", a3g);
            ui_debug_gimmick((u32)strtoul(a1, NULL, 0), (u32)strtoul(a2, NULL, 0), (u32)strtoul(a3g, NULL, 0));
        } else if (strcmp(cmd, "debug") == 0) {
            us_debug(a1, line);
        } else if (strcmp(cmd, "quit") == 0) {
            g_us.quit = 1;
            return;
        } else {
            us_fail("an unknown step");
            return;
        }
    }
}

int eidos_ui_script_draw(void)
{
    return g_us.draw > 0;
}

int eidos_ui_script_shot(char *name, int cap)
{
    if (!g_us.shot_due) {
        return 0;
    }
    g_us.shot_due = 0;
    snprintf(name, (size_t)cap, "%s", g_us.shot);
    return 1;
}

int eidos_ui_script_quit(void)
{
    return g_us.quit;
}

extern void bw_battle_view_game_frame(void) __attribute__((weak));     /* sdk/battle_view.c, eidos_boot only */

/* With the two DS screens shown, eidos_ui_frame does not run and g_ui_scene would stay "fallback".  A test script and
 * --preview-move go by the scene's name there too: the recipes' own matches read the game's state, and nothing is
 * drawn. */
static void scene_without_interface(void)
{
    u32 i, j;

    g_ui_scene = "fallback";
    ui_frame_none();
    for (i = 0; i < eidos_ui_group_count; i++) {
        const EidosUiRecipeGroup *g = &eidos_ui_groups[i];

        for (j = 0; j < *g->count; j++) {
            if (g->recipes[j]->match != NULL && g->recipes[j]->match()) {
                g_ui_scene = g->recipes[j]->name;
                return;
            }
        }
    }
}

void eidos_ui_game_frame(void)
{
    g_ui_try_game_frames++;
    if (bw_battle_view_game_frame != NULL) {
        bw_battle_view_game_frame();
    }
    int i, n = g_ui_sound_n;

    while (g_call_head != g_call_tail) {
        u32 h = g_call_head;

        g_calls[h % GAME_CALLS].fn(g_calls[h % GAME_CALLS].arg);
        g_call_head = h + 1;
    }
    ui_battle_only();
    ui_battle_only_watch();
    if (bw_preview_begin != NULL) {
        bw_preview_begin();
    }
    if (!g_ui_enabled && (bw_preview_move() != 0 || ui_getenv("EIDOS_UI_SCRIPT") != NULL)) {
        scene_without_interface();
    }
    if (!eidos_ui_battle_only()) {
        ui_debug_party();
        ui_debug_held();
        ui_debug_spare();
        ui_debug_warp();
        ui_debug_beacons();
        ui_debug_cutin();
        ui_debug_where();
        ui_live_objects_log();
        ui_event_log();
        ui_debug_battle();
        ui_debug_preview();
        ui_debug_script();
        ui_debug_shop();
        ui_debug_open();
        ui_debug_ltrade();
        ui_debug_seek(bw_input_frame_number());
        ui_debug_move(bw_input_frame_number());
        ui_debug_a_until(bw_input_frame_number());
    }
    ui_script_step();

    for (i = 0; i < n; i++) {
        if (GFL_USE_PlaySeDefaultVolume != NULL) {
            GFL_USE_PlaySeDefaultVolume(g_ui_sound[i]);
        }
        if (ui_getenv("EIDOS_UI_SOUND_LOG") != NULL) {
            fprintf(stderr, "eidos: ui sound 0x%X (%s)\n", (unsigned)g_ui_sound[i],
                    GFL_USE_PlaySeDefaultVolume != NULL ? "played" : "no sound system");
        }
    }
    g_ui_sound_n = 0;
    if (g_ui_cry != 0) {
        if (PM_VOICE_Play != NULL) {
            PM_VOICE_Play(g_ui_cry, 0, 64, 0, 0, 0, 0, NULL);
        }
        g_ui_cry = 0;
    }
}

#if defined(EIDOS_WRAP_PMVOICE)
/* The game's frame loop calls this once a frame on its main thread
 * (CMakeLists.txt, --wrap=PM_VOICE_StopFinished). */
extern void __real_PM_VOICE_StopFinished(void);
void __wrap_PM_VOICE_StopFinished(void);

void __wrap_PM_VOICE_StopFinished(void)
{

    eidos_ui_game_frame();
    __real_PM_VOICE_StopFinished();
}
#endif

/*
 * For checks only: EIDOS_UI_MOUSE scripts the mouse in window pixels, a
 * comma-separated list of events "frame:x:y" (move there and click: down
 * that frame, up two frames later), "frame:x:y:m" (move only, a hover, or
 * a drag while held), "frame:x:y:d" / "frame:x:y:u" (down and held, up) and
 * "frame:x:y:w+N" / "w-N" (wheel steps).  The real mouse is ignored while
 * the script has events left.
 */
typedef struct ScriptedMouse { u32 frame; int x, y, kind, wheel; } ScriptedMouse;
static ScriptedMouse g_script[256];
static int g_script_n = -1;
static int g_sx = -1, g_sy = -1;
static u32 g_release_at;
static int g_held;              /* down by a "d" event, until its "u" */

static void script_load(void)
{
    const char *s = ui_getenv("EIDOS_UI_MOUSE");

    g_script_n = 0;
    while (s != NULL && *s != '\0' && g_script_n < 256) {
        ScriptedMouse e;
        char *end;

        memset(&e, 0, sizeof(e));
        e.frame = (u32)strtoul(s, &end, 10);
        if (*end != ':') break;
        e.x = (int)strtol(end + 1, &end, 10);
        if (*end != ':') break;
        e.y = (int)strtol(end + 1, &end, 10);
        if (*end == ':') {
            if (end[1] == 'm') {
                e.kind = 1;
                end += 2;
            } else if (end[1] == 'r') {
                e.kind = 3;
                end += 2;
            } else if (end[1] == 'd') {
                e.kind = 4;
                end += 2;
            } else if (end[1] == 'u') {
                e.kind = 5;
                end += 2;
            } else if (end[1] == 'w') {
                e.kind = 2;
                e.wheel = (int)strtol(end + 2, &end, 10);
            }
        }
        g_script[g_script_n++] = e;
        s = (*end == ',') ? end + 1 : end;
        if (*s != '\0' && *s != ',' && (*s < '0' || *s > '9')) break;
    }
}

static u32 g_script_frame;       /* the frame the interface last read the mouse at */

static void us_mouse(int x, int y, int kind)
{
    if (g_script_n < 0) {
        script_load();
    }
    if (g_script_n < 256) {
        ScriptedMouse e;

        memset(&e, 0, sizeof(e));
        e.frame = g_script_frame + 2u;
        e.x = x;
        e.y = y;
        e.kind = kind;
        g_script[g_script_n++] = e;
    }
}

static int script_mouse(u32 frame, EidosUiMouse *m)
{
    /* the answer for a frame is kept: a scene that rebuilds the canvas reads
     * the pointer again, and the press and the release are told once */
    static u32 kept_frame = 0xFFFFFFFFu;
    static EidosUiMouse kept;
    static int kept_any;
    int i, any = 0;

    if (frame == kept_frame) {
        *m = kept;
        return kept_any;
    }
    g_script_frame = frame;
    if (g_script_n < 0) {
        script_load();
    }
    if (g_script_n == 0) {
        return 0;
    }
    kept_frame = frame;
    memset(m, 0, sizeof(*m));
    m->touch = eidos_ui_touchpad_available();      /* (EIDOS_PHONE=1: the scripted pointer is a finger) */
    m->x = g_sx;
    m->y = g_sy;
    if (g_release_at != 0 && frame >= g_release_at) {
        m->released = 1;
        g_release_at = 0;
    } else if (g_release_at != 0 || g_held) {
        m->down = 1;
    }
    for (i = 0; i < g_script_n; i++) {
        if (g_script[i].frame == frame) {
            m->x = g_sx = g_script[i].x;
            m->y = g_sy = g_script[i].y;
            if (g_script[i].kind == 0) {
                m->pressed = m->down = 1;
                g_release_at = frame + 2;
            } else if (g_script[i].kind == 2) {
                m->wheel += g_script[i].wheel;
            } else if (g_script[i].kind == 3) {
                m->right_pressed = 1;
            } else if (g_script[i].kind == 4) {
                m->pressed = m->down = 1;
                g_held = 1;
            } else if (g_script[i].kind == 5) {
                m->down = 0;
                m->released = 1;
                g_held = 0;
            }
        }
        if (g_script[i].frame >= frame) {
            any = 1;
        }
    }
    kept = *m;
    kept_any = (any || g_release_at != 0 || g_held || g_sx >= 0);
    return kept_any;
}

void ui_read_mouse(const EidosUiFrame *in)
{
    EidosUiMouse scripted;
    const EidosUiMouse *m = &in->mouse;

    if (script_mouse(in->frame, &scripted)) {
        m = &scripted;
    }
    if (m->x < 0 || m->y < 0) {
        g_ui_mx = g_ui_my = g_ui_wx = g_ui_wy = -1;
    } else {
        g_ui_wx = m->x;
        g_ui_wy = m->y;
        g_ui_mx = m->x / g_ui_k;
        g_ui_my = m->y / g_ui_k;
    }
    g_ui_down = m->down;
    g_ui_pressed = m->pressed;
    g_ui_released = m->released;
    g_ui_touch = m->touch;
    g_ui_wheel = m->wheel;
    g_ui_right = m->right_pressed;
    /* Where the button went down is kept in window pixels and given in this
     * canvas's pixels at every read: a scene at another scale (the DS's:
     * eidos_ui_want_ds_scale) reads the pointer again after the canvas is
     * rebuilt, and next frame's first read is at the plain scale again.
     * The place was kept in the pixels of the last read, so the drag check
     * (ui_touch_scroll_update, at the plain scale) took the change of scale
     * for a move: a press held for a frame, as every real click is, counted
     * as a drag and was no click in any such scene (#50's work found it:
     * the Musical's props; the same for a click on the field's text) */
    if (g_ui_pressed) {
        g_ui_down_wx = m->x;
        g_ui_down_wy = m->y;
    }
    g_ui_down_x = g_ui_down_wx < 0 ? -1 : g_ui_down_wx / g_ui_k;
    g_ui_down_y = g_ui_down_wy < 0 ? -1 : g_ui_down_wy / g_ui_k;
    ui_speed_button_keep();         /* (a press on the fast-forward button is no scene's) */
}
