/*
 * engine/ui/title/prepare.c -- the battle models made ahead.
 */

#include "title.h"

extern int  bw_battle_prepare_offered(void) TT_WEAK;
extern void bw_battle_prepare_start(void) TT_WEAK;
extern int  bw_battle_prepare_state(int *done, int *total) TT_WEAK;
extern void bw_battle_prepare_stop(void) TT_WEAK;

static int g_prep_open, g_prep_asked, g_prep_run, g_prep_cur, g_prep_cool;

/* 1 while the question or its bar is up: `run` 1 the bar, `cur` the choice (0 Prepare). */
int title_prep_now(int *run, int *cur, int *done, int *total)
{
    *run = g_prep_run;
    *cur = g_prep_cur;
    *done = *total = 0;
    if (g_prep_open && g_prep_run) {
        (void)bw_battle_prepare_state(done, total);
    }
    return g_prep_open;
}

static void prep_close(int answer)
{
    (void)eidos_settings_set(EIDOS_OPT_BATTLE_PREPARE, answer);
    (void)eidos_settings_commit();
    g_prep_open = 0;
    g_prep_run = 0;
    g_prep_cool = 15;
    eidos_ui_crossfade();
}

/* The question, and the bar while it works, as the style's own.  0: the style has none, nothing was drawn. */
static int prep_ask(EidosUiCtx *c, const char *head, const char *sub, int done, int total, int *act)
{
    static const char *const hint[2][6] = { { "A", "Choose", "\xE2\x86\x90\xE2\x86\x92", "Move", "B", "Skip" }, { "B", "Stop" } };
    const char *choice[2];
    char words[320];
    UiAskIn ask = { 0 };

    choice[0] = ui_tr("Prepare");
    choice[1] = ui_tr("Skip");
    snprintf(words, sizeof words, "%s\n%s", head, sub);
    ask.words = words;
    ask.choice = choice;
    ask.n = g_prep_run ? 0 : 2;
    ask.cur = g_prep_cur;
    ask.follow = &g_prep_cur;
    ask.done = done;
    ask.of = !g_prep_run ? 0 : total > 0 ? total : 1;
    ask.hint = hint[g_prep_run != 0];
    ask.n_hint = g_prep_run ? 1 : 3;
    return ui_ask(c, &ask, act);
}

/* 1 while it is up. */
int title_prep_screen(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, int ready, int arriving)
{
    u32 k = ready ? eidos_ui_keys_pressed() : 0u;
    int bar = ui_bar_h(c), done = 0, total = 0, st, i, act = -1;
    const char *head, *sub;

    if (bw_battle_prepare_offered == NULL) {
        return 0;
    }
    if (g_prep_open && !arriving) {
        return 0;                       /* (a notice of the game's: this after it) */
    }
    if (!g_prep_asked && arriving && !g_title_style_open) {
        /* (not while a test names the style: as the chooser).  Prepared
         * before, and an update changed the models: made again, with no
         * question */
        g_prep_asked = 1;
        if (eidos_settings_get(EIDOS_OPT_BATTLE_PREPARE) != 2 && bw_battle_prepare_offered()
            && (getenv("EIDOS_UI_THEME") == NULL || getenv("EIDOS_PREPARE_ASK") != NULL)) {
            g_prep_open = 1;
            g_prep_cur = 0;
            k = 0;
            if (eidos_settings_get(EIDOS_OPT_BATTLE_PREPARE) == 1) {
                g_prep_run = 1;
                bw_battle_prepare_start();
            }
        }
    }
    if (g_prep_cool > 0) {
        g_prep_cool--;                  /* the key that closed it is not the menu's */
        eidos_ui_take_keys(BW_KEY_GAME);
    }
    if (!g_prep_open) {
        return 0;
    }
    eidos_ui_take_keys(BW_KEY_GAME);
    if (g_prep_run) {
        st = bw_battle_prepare_state(&done, &total);
        if (st >= 2) {
            eidos_ui_sound(0x54C);
            prep_close(st == 2 || eidos_settings_get(EIDOS_OPT_BATTLE_PREPARE) == 1 ? 1 : 2);
            k = 0;
        }
    }
    head = ui_tr("Prepare Battle Assets");
    sub = g_prep_run ? ui_tr("Making the battle maps' 3D models...") : ui_tr("The first battle in each place starts faster.");
    k = ui_ask_keys(k);
    title_backdrop(c, W, H, (int)in->frame);
    if (!prep_ask(c, head, sub, done, total, &act)) {
        const char *hp[6];
        u32 hk[3];
        int hn = 0, bw = W < 420 ? W - 80 : 340, bx = (W - bw) / 2, top = (H - bar) / 2 - 34;

        ui_fill(c, 0, 0, W, H, UI_RAW(0x000000u), title_dim(150));
        ui_text(c, (W - ui_text_w(head, UI_FONT_LARGE) * 2) / 2, top - 22, head, UI_RAW(0xFFFFFFu),
                (s32)UI_RAW(0x101014u), UI_FONT_LARGE, 2);
        ui_text(c, (W - ui_text_w(sub, UI_FONT_SMALL)) / 2, top + 14, sub, UI_RAW(0xBEC4D0u), (s32)UI_RAW(0x101014u),
                UI_FONT_SMALL, 1);
        if (g_prep_run) {
            char pc[16];

            ui_progress(c, bx, top + 40, bw, done, total > 0 ? total : 1, UI_CYAN);
            snprintf(pc, sizeof pc, "%d%%", total > 0 ? done * 100 / total : 0);
            ui_text(c, (W - ui_text_w(pc, UI_FONT_LARGE)) / 2, top + 52, pc, UI_RAW(0xFFFFFFu), (s32)UI_RAW(0x101014u),
                    UI_FONT_LARGE, 1);
            hp[0] = "B";
            hp[1] = "Stop";
            hk[hn++] = BW_KEY_B;
        } else {
            static const char *const name[2] = { "Prepare", "Skip" };
            int cw = (bw - 8) / 2;

            for (i = 0; i < 2; i++) {
                EidosUiRect r;
                int lit = i == g_prep_cur, hit, tw = ui_text_w(ui_tr(name[i]), UI_FONT_LARGE);

                r.x = bx + i * (cw + 8);
                r.y = top + 38;
                r.w = cw;
                r.h = 24;
                hit = eidos_ui_hit(r);
                if ((hit & EIDOS_UI_CLICK) && ready) {
                    act = i;
                }
                if (lit) {
                    ui_fill(c, r.x - 2, r.y - 2, r.w + 4, r.h + 4, UI_RAW(0xFFFFFFu), 255);
                } else if (hit & EIDOS_UI_HOVER) {
                    ui_fill(c, r.x - 1, r.y - 1, r.w + 2, r.h + 2, UI_RAW(0x8A90A0u), 255);
                }
                ui_fill(c, r.x, r.y, r.w, r.h, UI_RAW(0x0A0C10u), 255);
                ui_text(c, r.x + (r.w - tw) / 2, r.y + ui_text_y(r.h, UI_FONT_LARGE), ui_tr(name[i]),
                        UI_RAW(lit ? 0xFFFFFFu : 0x9AA0AEu), (s32)UI_RAW(0x000000u), UI_FONT_LARGE, 1);
            }
            hp[0] = "A";
            hp[1] = "Choose";
            hk[hn++] = BW_KEY_A;
            hp[2 * hn] = "B";
            hp[2 * hn + 1] = "Skip";
            hk[hn++] = BW_KEY_B;
        }
        ui_hints(c, H - bar, W, hp, hn, hk);
    }
    if (!g_prep_open) {
        return 1;
    }
    if (g_prep_run) {
        if ((k & BW_KEY_B) || eidos_ui_right_click()) {
            eidos_ui_sound(0x551);
            bw_battle_prepare_stop();   /* (the screen closes when the model at work is done) */
        }
        return 1;
    }
    if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        g_prep_cur = !g_prep_cur;
        eidos_ui_sound(0x548);
    }
    if (k & BW_KEY_A) {
        act = g_prep_cur;
    }
    if ((k & BW_KEY_B) || (ready && eidos_ui_right_click())) {
        act = 1;
    }
    if (act == 0) {
        eidos_ui_sound(0x54C);
        g_prep_run = 1;
        bw_battle_prepare_start();
    } else if (act == 1) {
        eidos_ui_sound(0x551);
        prep_close(2);
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The mod manager                                                     */
/* ------------------------------------------------------------------ */

/*
 * The game's own mod manager, for a game no launcher starts (a phone, a
 * console, a download run by itself): offered when the game was started with
 * --mods (bw_mod_menu_manager).  A flag at the menu's top left, the style
 * flag's twin, opens a window in the menu's place: at the left the mods
 * installed that work with this game (a mod made for the other version is
 * not listed), each with its switch; at the right the chosen mod: its name,
 * who made it, its version and what it does.  The switches apply when the
 * window closes (bw_mod_menu_apply, on the game's thread), before any game
 * starts.
 *
 * The pad: up and down choose a mod, A turns it on or off, B closes.  The
 * pointer: a click chooses a mod, a click on the chosen mod or on its switch
 * turns it, the wheel or a drag moves the list, the button at the window's
 * foot turns the chosen mod, a right click closes.  Y opens the window from
 * the menu.
 */
