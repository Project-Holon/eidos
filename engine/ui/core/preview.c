/*
 * engine/ui/core/preview.c -- the style chooser's preview: the real game played in
 * another style.
 */

#include "core.h"
#include "ui_styles.h"

extern void *GAMESYSTEM_GetEvent(const void *gsys) __attribute__((weak));

int g_ui_try;                   /* (ui.h) 0 none, 1 going in, 2 in the game, 3 going back */
int g_ui_try_goal;              /* the screen asked for */
int g_ui_try_moving;            /* on the way to it, under the cover */
static u32 g_try_since;             /* frames on the way (or going back) */
static u32 g_try_leg;               /* frames since the way last started the game again */
static int g_try_hold;              /* frames until the way's next step */
static int g_try_reloads;
static int g_try_cover;             /* going back: the cover is up */
static int g_try_leave;             /* frames until the game is started again at the title menu */
int g_ui_try_battle;            /* a battle asked for (ui_debug_battle) */
static int g_try_menu_want;         /* the X menu's button to press (engine/ui/field/) */
static int g_try_show;              /* on the way, but on show: the battle's challenge and opening */
static int g_try_auto_a;            /* the battle's opening messages go on by themselves */
static int g_card_state;            /* a card's picture (ui.h): 1 asked, 2 the frame without the preview's keys is drawn,
                                     * 3 its file is written */
static int g_card_style;            /* the style it is of (engine/platform/ui_styles.h) */
static int g_card_done[EIDOS_UI_STYLE_COUNT];          /* taken in this preview */
static char g_card_path[700];
static const char *const k_try_ids[EIDOS_UI_STYLE_COUNT] = { EIDOS_UI_STYLES(EIDOS_UI_STYLE_ID) };
static clock_t g_try_t0;            /* when the way began (EIDOS_UI_TRY_LOG) */
volatile u32 g_ui_try_game_frames;  /* the game's frames, counted on its thread (EIDOS_UI_TRY_LOG) */
static u32 g_try_gf0;               /* that count when the way began */
const char *g_ui_try_what;      /* that battle, as EIDOS_DEBUG_BATTLE words it */

extern void bw_mod_restart(u32 flags) __attribute__((weak));
extern void eidos_boot_restart_to(int what) __attribute__((weak));
extern void bw_slots_try_leave(void) __attribute__((weak));
extern int  bw_slots_try_embedded(void) __attribute__((weak));     /* 0: the game has no preview */
extern void eidos_platform_fast_hidden(int hidden) __attribute__((weak));
extern void eidos_field_set_plain_continue(int on) __attribute__((weak));  /* sdk/field_fade.c */

void eidos_ui_try_begin(void)
{
    if (eidos_field_set_plain_continue != NULL) {
        eidos_field_set_plain_continue(1);  /* its starts fade the field in plainly: no season's sign */
    }
    memset(g_card_done, 0, sizeof(g_card_done));
    g_card_state = 0;
    g_ui_try = 1;
    g_ui_try_goal = TRY_XMENU;
    g_ui_try_moving = 1;
    g_try_t0 = clock();
    g_try_gf0 = g_ui_try_game_frames;
    g_try_since = 0;
    g_try_leg = 0;
    g_try_hold = 0;
    g_try_reloads = 0;
    g_try_cover = 0;
    g_try_leave = 0;
    g_ui_try_battle = 0;
    g_try_menu_want = 0;
    g_try_show = 0;
    g_try_auto_a = 0;
}

int eidos_ui_try_state(void)
{
    return g_ui_try;
}

void eidos_ui_try_clear(void)
{
    if (g_ui_try == 3 && ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
        fprintf(stderr, "eidos: ui: preview left after %ld ms (%u of the game's frames)\n",
                (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC), (unsigned)(g_ui_try_game_frames - g_try_gf0));
    }
    if (eidos_field_set_plain_continue != NULL) {
        eidos_field_set_plain_continue(0);
    }
    g_ui_try = 0;
    g_ui_try_moving = 0;
    g_try_cover = 0;
    g_try_leave = 0;
    g_ui_try_battle = 0;
    g_try_menu_want = 0;
    g_try_show = 0;
    g_try_auto_a = 0;
}

int eidos_ui_try_menu_want(void)
{
    int w = g_try_menu_want;

    g_try_menu_want = 0;
    return w;
}

static int try_covered(void)
{
    return g_ui_try != 0 && ((g_ui_try_moving && !g_try_show) || g_try_cover);
}

int eidos_ui_card_shot(char *path, int cap)
{
    if (g_card_state != 2) {
        return 0;
    }
    if (!eidos_ui_style_card_tmp(g_card_path, (int)sizeof(g_card_path))) {
        g_card_state = 0;
        g_card_done[g_card_style] = 1;  /* (no folder to keep it in) */
        return 0;
    }
    snprintf(path, (size_t)cap, "%s", g_card_path);
    g_card_state = 3;
    return 1;
}

int eidos_ui_quiet(void)
{
    return try_covered() && g_try_since >= 8u;
}

/* On the game's thread: the game starts again on the preview's save. */
static void try_reload_call(void *arg)
{
    (void)arg;
    if (eidos_boot_restart_to != NULL) {
        eidos_boot_restart_to(1);
    }
}

/* On the game's thread: the preview's save is let go, and the game starts
 * again at the title menu (the title screen where the boot has no such
 * start). */
static void try_leave_call(void *arg)
{
    (void)arg;
    if (bw_slots_try_leave != NULL) {
        bw_slots_try_leave();
    }
    if (eidos_boot_restart_to != NULL) {
        eidos_boot_restart_to(2);
    } else if (bw_mod_restart != NULL) {
        bw_mod_restart(0);
    }
}

static void try_reload(void)
{
    g_try_reloads++;
    g_try_leg = 0;
    g_try_hold = 20;
    (void)eidos_ui_game_call(try_reload_call, NULL);
}

/* While the preview's game is on a screen: its three keys at the right end
 * of the bottom bar (on the bar's own ground, so on a screen with no bar
 * they stand on a piece of one), and what they do. */
void ui_try_overlay(EidosUiCtx *c)
{
    static const char *const *const ids = k_try_ids;
    static const char *const lab[6] = { "SELECT", "Style", "Y", "Next screen", "START", "Exit preview" };
    static const u32 key[3] = { BW_KEY_SELECT, BW_KEY_Y, BW_KEY_START };
    u32 k = eidos_ui_keys_pressed();
    int n = 3, i, w = 0, x, bh, top, act = -1;

    if (g_ui_try != 2 || g_ui_try_moving) {
        return;
    }
    eidos_ui_take_keys(BW_KEY_SELECT | BW_KEY_START | BW_KEY_Y);
    if (g_card_state == 1) {
        g_card_state = 2;               /* this frame is the card's picture: the screen without the preview's keys */
        return;
    }
    for (i = 0; i < n; i++) {
        int kw = ui_keycap_w(lab[2 * i]);

        w += (kw < 13 ? 13 : kw) + 4 + ui_text_w(lab[2 * i + 1], UI_FONT_SMALL) + 10;
    }
    top = ui_bottom_bar(c, c->canvas->h - ui_bar_h(c), 17, &bh);
    x = c->canvas->w - c->safe_r - ui_touchpad_hint_w() - w - 2;
    if (!ui_hint_ground(c, x - 8, top, c->canvas->w - (x - 8), bh)) {
        ui_fill(c, x - 8, top, c->canvas->w - (x - 8), bh, UI_BODY2, 235);
        ui_fill(c, x - 8, top, c->canvas->w - (x - 8), 1, UI_EDGE, 255);
    }
    for (i = 0; i < n; i++) {
        int kw = ui_keycap_w(lab[2 * i]), aw = ui_text_w(lab[2 * i + 1], UI_FONT_SMALL);
        EidosUiRect r;

        kw = kw < 13 ? 13 : kw;
        r.x = x - 2;
        r.y = top;
        r.w = kw + 4 + aw + 4;
        r.h = bh;
        if ((eidos_ui_hit(r) & EIDOS_UI_CLICK) || (k & key[i])) {
            act = (int)key[i];
        }
        ui_keycap(c, x, top + (bh - 13) / 2, lab[2 * i]);
        x += kw + 4;
        x = ui_text(c, x, top + (bh - 13) / 2 + ui_text_y(13, UI_FONT_SMALL), lab[2 * i + 1], UI_LIGHT, UI_EDGE,
                    UI_FONT_SMALL, 1) + 10;
    }
    if (act == (int)BW_KEY_SELECT) {
        int next = (eidos_settings_get(EIDOS_OPT_UI_THEME) + 1) % EIDOS_UI_STYLE_COUNT;
        const char *now = ui_theme_active()->id;

        for (i = 0; i < EIDOS_UI_STYLE_COUNT; i++) {
            if (now != NULL && strcmp(now, ids[i]) == 0) {
                next = (i + 1) % EIDOS_UI_STYLE_COUNT;     /* (a test may name the style: go on from the one shown) */
            }
        }
        (void)eidos_settings_set(EIDOS_OPT_UI_THEME, next);
        ui_theme_select(ids[next]);
        eidos_ui_sound(0x548);
        eidos_ui_crossfade();
    } else if (act == (int)BW_KEY_Y) {
        g_ui_try_goal = (g_ui_try_goal + 1) % TRY_SCREENS;
        g_ui_try_moving = 1;
        g_try_show = 0;
        g_try_auto_a = 0;
        g_try_t0 = clock();
        g_try_gf0 = g_ui_try_game_frames;
        g_try_since = 0;
        g_try_leg = 0;
        g_try_hold = 0;
        g_try_reloads = 0;
        eidos_ui_sound(0x54C);
    } else if (act == (int)BW_KEY_START) {
        g_ui_try = 3;
        g_try_cover = 1;
        g_try_auto_a = 0;
        g_try_t0 = clock();
        g_try_gf0 = g_ui_try_game_frames;
        g_try_since = 0;
        g_try_leave = 10;               /* (the key's sound first) */
        eidos_ui_sound(0x551);
    }
}

/* EIDOS_UI_TRY_LOG: a step of the way, with its time and the game's frame. */
static void try_log(const char *what)
{
    if (ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
        fprintf(stderr, "eidos: ui: preview way: %s at %ld ms, game frame %u\n", what,
                (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC), (unsigned)(g_ui_try_game_frames - g_try_gf0));
    }
}

/* The field runs with no event: the player is free (X opens the menu). */
static int try_field_free(void)
{
    u8 *gs;

    if (ui_game_system() == NULL || GAMESYSTEM_GetEvent == NULL) {
        return 1;
    }
    gs = (u8 *)ui_game_system();
    return gs != NULL && *(void **)(gs + 0x20) != NULL && GAMESYSTEM_GetEvent(gs) == NULL;
}

/* A game without a save for the preview: its cards are taken in the player's own first battle in a style. */
static int card_in_play(void)
{
    return g_ui_try == 0 && g_ui_speed <= 1 && (bw_slots_try_embedded == NULL || !bw_slots_try_embedded());
}

/* Every frame: the way to the screen asked for, and the cover over it. */
void ui_try_frame(EidosUiCtx *c)
{
    static int was;
    static const char *acted_in;        /* the scene the way's last step was taken in */
    const char *s = g_ui_scene;
    int battle = strncmp(s, "battle_", 7) == 0, cover;

    if (!(g_ui_try_moving && (g_ui_try_goal == TRY_PARTY || g_ui_try_goal == TRY_BAG))) {
        g_try_menu_want = 0;            /* (an ask the X menu never took is not kept) */
    }

    if (g_ui_try == 2 && !g_ui_try_moving && bw_overlay_is_loaded(88)) {
        /* the title again (the game's own reset): going back.  (Not on the
         * way somewhere: a start from the save again loads that overlay for
         * the boot's first process.) */
        g_ui_try = 3;
    }
    if (g_ui_try == 3) {
        if (g_try_leave > 0 && --g_try_leave == 0) {
            (void)eidos_ui_game_call(try_leave_call, NULL);
        }
        if (g_try_cover && ++g_try_since > 900u) {
            g_try_cover = 0;            /* (the title menu did not come: what the game shows) */
        }
    } else if (g_ui_try != 0 && g_ui_try_moving) {
        int at = g_ui_try_goal == TRY_XMENU ? strcmp(s, "field-menu") == 0 && g_ui_scene_frames > 8
                 : g_ui_try_goal == TRY_PARTY ? strcmp(s, "party list") == 0 && g_ui_scene_frames > 4
                 : g_ui_try_goal == TRY_BAG ? strcmp(s, "bag") == 0 && g_ui_scene_frames > 4
                 : battle && g_ui_scene_frames > 2;

        g_try_since++;
        g_try_leg++;
        eidos_ui_take_keys(BW_KEY_GAME);        /* the player's keys wait */
        {
            static const char *seen;

            if (seen != s && ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
                fprintf(stderr, "eidos: ui: preview way: %s at %ld ms, game frame %u%s\n", s,
                        (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC),
                        (unsigned)(g_ui_try_game_frames - g_try_gf0), try_covered() ? "" : " (shown)");
            }
            seen = s;
        }
        if (at || g_try_since > 4000u) {
            if (!at) {
                fprintf(stderr, "eidos: ui: the preview did not reach screen %d (scene %s)\n", g_ui_try_goal, s);
            } else if (ui_getenv("EIDOS_UI_TRY_LOG") != NULL) {
                fprintf(stderr, "eidos: ui: preview screen %d after %ld ms (%u frames shown, %u of the game's)\n",
                        g_ui_try_goal, (long)((clock() - g_try_t0) * 1000 / CLOCKS_PER_SEC), (unsigned)g_try_since,
                        (unsigned)(g_ui_try_game_frames - g_try_gf0));
            }
            g_ui_try = 2;
            g_ui_try_moving = 0;
            g_try_menu_want = 0;
            g_try_auto_a = at && g_ui_try_goal == TRY_BATTLE && strcmp(s, "battle_action") != 0;
            g_try_show = 0;
            g_try_hold = 20;
        } else if (g_try_since < 8u) {
            /* the cover comes up, the key's sound plays */
        } else if (g_try_hold > 0 && acted_in == s) {
            g_try_hold--;               /* (a wait is for the scene it began in: it ends with it) */
        } else if (g_try_leg > 1500u && g_try_reloads < 2 && g_ui_try == 2) {
            try_reload();               /* stuck somewhere: from the save again */
            acted_in = s;
        } else {
            g_try_hold = 0;
            acted_in = s;
            if (battle) {
                if (g_ui_try_goal != TRY_BATTLE) {
                    try_reload();       /* a battle has no way out: the save again */
                }
            } else if (strcmp(s, "field") == 0) {
                if (try_field_free()) {
                    if (g_ui_try_goal == TRY_BATTLE) {
                        /* the trainer's challenge and the battle's opening
                         * are the game's to show: the cover lifts here */
                        g_ui_try_battle = 1;
                        g_try_show = 1;
                        g_try_hold = 300;
                        try_log("asks for the battle");
                    } else {
                        eidos_ui_press(BW_KEY_X, 2);
                        g_try_hold = 12;
                        try_log("presses X");
                    }
                }
            } else if (strcmp(s, "field-menu") == 0) {
                if (g_ui_try_goal == TRY_BATTLE) {
                    if (g_ui_scene_frames > 4) {
                        eidos_ui_press(BW_KEY_B, 2);
                        g_try_hold = 12;
                        try_log("presses B on the X menu");
                    }
                } else if (g_ui_try_goal == TRY_PARTY || g_ui_try_goal == TRY_BAG) {
                    /* the menu takes it when it is ready (engine/ui/field/) */
                    g_try_menu_want = g_ui_try_goal == TRY_PARTY ? 1 : 3;
                }
            } else if (g_ui_try == 2 && strcmp(s, "fallback") != 0
                       && strcmp(s, g_ui_try_goal == TRY_PARTY ? "party list" : g_ui_try_goal == TRY_BAG ? "bag" : "") != 0) {
                /* (not the screen the way is going to, in its first frames) */
                eidos_ui_press(BW_KEY_B, 2);        /* any other screen: B leads back */
                g_try_hold = 14;
                try_log("presses B");
            }
        }
    }
    if (g_ui_try == 2 && g_try_auto_a) {
        /* the battle's opening messages, up to its command menu (the
         * player's own A or B takes over) */
        if (!battle || strcmp(s, "battle_action") == 0 || (g_ui_keys_edge & (BW_KEY_A | BW_KEY_B))) {
            g_try_auto_a = 0;
        } else if (g_try_hold > 0) {
            g_try_hold--;
        } else if (strcmp(s, "battle_plain") == 0) {
            eidos_ui_press(BW_KEY_A, 2);
            g_try_hold = 24;
        }
    }
    {
        /* the style's card: one picture of the battle's command menu once it
         * has stood 45 frames in that style (no crossfade left in it) */
        static const char *shown;
        static int stood;
        const char *now = ui_theme_active()->id;
        int st = -1, i;

        for (i = 0; i < EIDOS_UI_STYLE_COUNT; i++) {
            if (now != NULL && strcmp(now, k_try_ids[i]) == 0) {
                st = i;
            }
        }
        if (g_card_state == 3) {
            eidos_ui_style_card_from(g_card_path, g_card_style);
            g_card_done[g_card_style] = 1;
            g_card_state = 0;
        }
        if ((g_ui_try == 2 ? !g_ui_try_moving && !g_try_auto_a : card_in_play()) && strcmp(s, "battle_action") == 0
            && shown == now) {
            stood++;
        } else {
            stood = 0;
            if (g_card_state == 1) {
                g_card_state = 0;       /* (the screen moved on before the picture) */
            }
        }
        shown = now;
        if (stood > 45 && g_ui_scene_frames > 45 && g_card_state == 0 && st >= 0 && !g_card_done[st]) {
            g_card_state = g_ui_try == 2 ? 1 : 2;       /* (in play there are no keys of the preview's to leave out) */
            g_card_style = st;
            if (g_ui_try != 2 && eidos_ui_style_card_there(st)) {
                g_card_state = 0;
                g_card_done[st] = 1;
            }
        }
    }
    cover = try_covered();
    if (cover != was) {
        was = cover;
        ui_fade_start();                   /* the cover comes and goes in a crossfade */
    }
    if (cover) {
        ui_fill(c, 0, 0, c->canvas->w, c->canvas->h, UI_RAW(0x0A0B0Eu), 255);
    }
    if (eidos_platform_fast_hidden != NULL) {
        eidos_platform_fast_hidden(eidos_ui_quiet());
    }
}
