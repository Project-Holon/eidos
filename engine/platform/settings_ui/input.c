/*
 * engine/platform/settings_ui/input.c -- one frame of buttons, keys, touch, pointer and wheel.
 */

#include "sui.h"

extern const char *eidos_settings_net_name(void);
extern int         eidos_settings_net_text_key(int scancode);
extern void        eidos_settings_net_text_cancel(void);
extern void        eidos_settings_net_defaults(void);

static int poll_capture(void)
{
    EidosCaptured c;
    int r;
    memset(&c, 0, sizeof c);
    r = eidos_settings_capture_poll(&c);
    if (r == EIDOS_CAPTURE_KEY && eidos_settings_speech_cleared(g_sui.capturing - 1, &c)) {
        /* on nothing: the left trigger does it */
    } else if ((r == EIDOS_CAPTURE_KEY || r == EIDOS_CAPTURE_PAD)
        && eidos_settings_speech_takes_needed(g_sui.capturing - 1, r == EIDOS_CAPTURE_KEY, &c)) {
        ACC_HOOK(acc_bind_refused);
        g_sui.capturing = 0;
        g_sui.wait_release = 1;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    } else if (r == EIDOS_CAPTURE_KEY) {
        eidos_settings_set_key(g_sui.capturing - 1, 0, c.scancode);
    } else if (r == EIDOS_CAPTURE_PAD) {
        eidos_settings_set_pad(g_sui.capturing - 1, 0, c.pad_kind, c.pad_index);
    } else if (r == EIDOS_CAPTURE_CANCELLED) {
        g_sui.capturing = 0;
        g_sui.wait_release = 1;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    } else {
        return 0;
    }
    g_sui.capturing = 0;
    g_sui.wait_release = 1;
    return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
}

/*
 * One key of the host keyboard goes into the text being edited.  The
 * capture is armed again for the next key, and the edit ends when the
 * player presses Enter (the value is kept) or Escape (it is dropped).
 */
static int poll_text(void)
{
    EidosCaptured c;
    int r, done = 0;

    memset(&c, 0, sizeof c);
    r = eidos_settings_capture_poll(&c);
    if (r == EIDOS_CAPTURE_KEY) {
        done = eidos_settings_net_text_key(c.scancode);
        eidos_settings_capture_begin();     /* the next key */
    } else if (r == EIDOS_CAPTURE_CANCELLED) {
        eidos_settings_net_text_cancel();
        done = 2;
    } else if (r == EIDOS_CAPTURE_NONE) {
        /* No keyboard to type on: the text ends with the value it has. */
        done = 1;
    } else {
        return 0;
    }
    if (done != 0) {
        eidos_settings_capture_cancel();
        g_sui.editing = 0;
        g_sui.wait_release = 1;
        if (done == 1 && g_sui.cursor < g_sui.nrows &&
            g_sui.rows[g_sui.cursor].type == ROW_NET_NAME) {
            const char *name = eidos_settings_net_name();

            bw_mod_net_set_name(name);
            bw_mp_rename(name);
        }
        return EIDOS_SUI_REDRAW |
               (done == 1 ? EIDOS_SUI_SFX_SELECT : EIDOS_SUI_SFX_BACK);
    }
    return EIDOS_SUI_REDRAW;
}

/* Direction repeat: the first press acts at once, then after 20 frames every
 * 3 frames while held. */
static unsigned repeat_dirs(unsigned pressed, unsigned held)
{
    static const unsigned dirs[] = { 0x40u, 0x80u, 0x10u, 0x20u };
    unsigned out = pressed & 0xF0u;
    unsigned h = held & 0xF0u;
    int i;
    for (i = 0; i < 4; i++) {
        if (h & dirs[i]) {
            if (g_sui.hold_dir != (int)dirs[i]) {
                g_sui.hold_dir = (int)dirs[i];
                g_sui.hold_frames = 0;
            } else {
                g_sui.hold_frames++;
                if (g_sui.hold_frames >= 20 && (g_sui.hold_frames - 20) % 3 == 0) {
                    out |= dirs[i];
                }
            }
            return out;
        }
    }
    g_sui.hold_dir = 0;
    g_sui.hold_frames = 0;
    return out;
}

/* ------------------------------------------------------------------ */
/* The menu's own question                                             */
/* ------------------------------------------------------------------ */

/* The question's own input.  (The question's state is above, with the
 * other state of the screen.) */
static int question_input(unsigned pressed, unsigned held)
{
    unsigned act = repeat_dirs(pressed, held);
    int res = 0;

    if (act & 0x20u) {                   /* left: yes (YES is the left choice) */
        if (!g_sui_q.answer) {
            g_sui_q.answer = 1;
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
        }
    } else if (act & 0x10u) {            /* right: no */
        if (g_sui_q.answer) {
            g_sui_q.answer = 0;
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
        }
    }
    if (pressed & 2u) {                  /* B: no */
        return sui_question_close(0);
    }
    if (pressed & 1u) {                  /* A: the answer that is chosen */
        return sui_question_close(g_sui_q.answer);
    }
    return res;
}

/* The screen's own input: the buttons the player pressed. */
static int sui_input(unsigned pressed, unsigned held);

/* A click from the one-screen layout (engine/ui/recipe_settings.c): taken
 * at the screen's next step, as a touch of that row or that section, so
 * the screen answers it once, with one sound, as it answers the stylus. */
static int g_req_row = -1, g_req_zone, g_req_tab = -1;
int g_sui_req_host_game;            /* (eidos_sui_mp_act, at the end) */

void eidos_sui_request_touch(int row, int zone)
{
    g_req_row = row;
    g_req_zone = zone;
}

void eidos_sui_request_tab(int tab)
{
    g_req_tab = tab;
}

/* What the last press that did or refused something answered, for engine/access. */
static int g_done_res;
static unsigned g_done_n;

unsigned eidos_sui_done(int *res)
{
    *res = g_done_res;
    return g_done_n;
}

static int input_step(unsigned pressed, unsigned held);

int eidos_sui_input(unsigned pressed, unsigned held)
{
    int res = input_step(pressed, held);

    if (res & (EIDOS_SUI_SFX_SELECT | EIDOS_SUI_SFX_BACK)) {
        g_done_res = res;
        g_done_n++;
    }
    return res;
}

static int input_step(unsigned pressed, unsigned held)
{
    int res;

    g_sui_mp_tick++;
    if (eidos_pkb() != NULL) {
        /* the port's own keyboard has the keys until it closes (its OK or
         * Back, from a key, the pointer or the PC's keyboard) */
        char text[EIDOS_PKB_MAX + 8];
        int changed = eidos_pkb_input(pressed), r = eidos_pkb_result(text, (int)sizeof text);

        (void)held;
        if (r != 0) {
            eidos_sui_keyboard_done(text, r > 0);
            sui_build_rows_keep_cursor();
            return EIDOS_SUI_REDRAW | (r > 0 ? EIDOS_SUI_SFX_SELECT : EIDOS_SUI_SFX_BACK);
        }
        return changed ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE : 0;
    }
    if (g_sui.tab >= TAB_MOD_BASE && g_sui.level == 1) {
        u32 sig;

        if (g_sui.tab - TAB_MOD_BASE >= g_sui_modtab_n) {
            sui_enter_section(TAB_MODS);            /* its mod went off */
            return EIDOS_SUI_REDRAW;
        }
        sig = sui_modtab_sig();
        if (sig != g_sui_modtab_sig) {
            g_sui_modtab_sig = sig;
            sui_build_rows_keep_cursor();
            res = EIDOS_SUI_REDRAW;
            if (pressed == 0) {
                return res;
            }
        }
    }
    if (g_req_tab >= 0) {
        int t = g_req_tab;

        g_req_tab = -1;
        if (g_sui.level == 1 && !g_sui_mp_only && t >= 0 && t < sui_strip_count() && strip_tab(t) != g_sui.tab
            && !sui_question_up() && !g_sui.capturing && !g_sui.editing) {
            sui_enter_section(strip_tab(t));
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
        }
    }
    if (g_sui_req_host_game >= 0) {
        return sui_mp_take_host_game();
    }
    if (g_sui_req_coop_new) {
        /* a new co-op game: named on the keyboard, then hosted */
        g_sui_req_coop_new = 0;
        return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_NEW_GAME);
    }
    if (g_sui_req_restore) {
        /* the kept games the player's save can go into */
        g_sui_req_restore = 0;
        return sui_session_action(ROW_MP_RESTORE);
    }
    if (g_sui_req_paste) {
        /* the clipboard's code: joined with as a typed one is (eidos_sui_keyboard_done) */
        char text[160], code[16];

        g_sui_req_paste = 0;
        g_sui_look.said[0] = '\0';
        if (eidos_settings_clipboard_get(text, (int)sizeof text) != 0 ||
            !eidos_sui_code_from_text(text, code, (int)sizeof code)) {
            put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_NO_PASTE));
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        g_sui_mp_view = MP_VIEW_JOIN;
        g_sui_sess.have = 0;
        sui_build_rows();
        g_sui.cursor = 0;
        g_sui.scroll = 0;
        eidos_settings_session_set_join_code(code);
        return EIDOS_SUI_REDRAW | sui_session_action(ROW_MP_JOIN_GO);
    }
    if (g_sui_req_continue >= 0) {
        int want = g_sui_req_continue;
        EidosSuiGame gm;

        g_sui_req_continue = -1;
        if (eidos_sui_mp_game(want, &gm) != 0 || !gm.ok) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        if (gm.kind == EIDOS_SUI_GAME_COOP) {
            int res;

            g_sui_req_host_game = gm.kept;      /* hosted again: a new code */
            g_sui_look.said[0] = '\0';
            res = sui_mp_take_host_game();
            if (g_sui_sess.busy) {
                g_sui_host_from_hub = 1;        /* (sui_poll_session takes its answer) */
            } else if (g_sui_mp_view == MP_VIEW_HOST && !mp_in_game()) {
                /* it did not start: the hub again, saying why, not the Host view's list */
                put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_HOST_BUSY));
                g_sui_mp_view = MP_VIEW_CHOOSE;
                sui_build_rows();
                g_sui.cursor = 0;
                g_sui.scroll = 0;
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
            }
            return res;
        }
        /* a mode's save: the game goes on from it; the mod reads its own
         * saved data (no mode is told) */
        if (!bw_slots_continue(gm.slot)) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        if (getenv("EIDOS_MP_UI_LOG") != NULL) {
            fprintf(stderr, "eidos: mp ui: Your games: slot %d goes on\n", gm.slot);
        }
        bw_mod_title_request_autostart();
        return EIDOS_SUI_EXIT | EIDOS_SUI_SFX_SELECT;
    }
    if (sui_lookup_step()) {
        return EIDOS_SUI_REDRAW;
    }
    if (g_sui_req_abs >= 0) {
        return sui_mp_take_row();
    }
    if (sui_page_asked()) {
        return sui_page_take();
    }
    if (sui_question_gone()) {
        /* (its rows are the session's: built again as they stand now) */
        g_req_row = -1;
        (void)sui_poll_session();
        sui_build_rows();
        g_sui.cursor = 0;
        g_sui.scroll = 0;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    }
    if (g_req_row >= 0) {
        int row = g_req_row;

        g_req_row = -1;
        (void)eidos_sui_hover(row);     /* the row first, so the touch acts on it */
        return eidos_sui_touch(row, g_req_zone);
    }
    res = sui_input(pressed, held);

    /* the host's lobby rules go to the players when one changed */
    if (mp_in_game()) {
        bw_mod_menu_rules_push();
    }

    /*
     * The port's own session: the work runs on the port's own worker (the
     * relay takes up to three seconds to answer), so the screen asks for
     * the answer here and draws the screen again when it comes.
     */
    if (sui_poll_session()) {
        res |= EIDOS_SUI_REDRAW;
    }
    /* The game has started: the screen closes and the title menu goes
     * straight into the game (sdk/mod_title.h). */
    if (bw_mp_started_pending()) {
        res |= EIDOS_SUI_EXIT;
    }
    return res;
}

static int sui_input(unsigned pressed, unsigned held)
{
    unsigned act;
    const Row *r;
    int res;

    if (sui_question_up()) {
        /* The menu's own question is up: it takes the input until it is
         * answered. */
        return question_input(pressed, held);
    }

    if (g_sui.editing) {
        return poll_text();
    }

    if (g_sui.capturing) {
        res = poll_capture();
        if (g_sui.capturing && (pressed & 2u)) {          /* B cancels when no platform arms the capture */
            eidos_settings_capture_cancel();
            g_sui.capturing = 0;
            g_sui.wait_release = 1;
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        return res;
    }

    if (g_sui.wait_release) {
        /* The press that set a key must not also act as that button.  The
         * buttons given here are the game's, a frame behind the host's (and
         * `held` is the game's repeat, empty between repeats), so the host's
         * own buttons must also be up, for two frames running. */
        if ((pressed | held) == 0u && eidos_settings_host_buttons() == 0u) {
            if (++g_sui.wait_release > 2) {
                g_sui.wait_release = 0;
            }
        } else {
            g_sui.wait_release = 1;
        }
        return 0;
    }

    act = repeat_dirs(pressed, held);
    if (pressed & 2u) {
        if (g_sui.tab == TAB_SESSION && g_sui_mp_view != MP_VIEW_CHOOSE &&
            !mp_in_game() && !g_sui_sess.busy) {
            int was = g_sui_mp_view;
            int from = was == MP_VIEW_JOIN || was == MP_VIEW_WORLD || was == MP_VIEW_ROOM ? ROW_SESSION_JOIN
                     : was == MP_VIEW_MODE ? ROW_MP_MODE : ROW_SESSION_HOST;

            if (was == MP_VIEW_RESTORE) {
                /* back to the Host view, on its Restore row */
                g_sui_restore_said[0] = '\0';
                g_sui_mp_view = MP_VIEW_HOST;
                sui_build_rows();
                for (g_sui.cursor = 0; g_sui.cursor < g_sui.nrows - 1 && g_sui.rows[g_sui.cursor].type != ROW_MP_RESTORE; g_sui.cursor++) {
                }
                g_sui.scroll = 0;
                sui_clamp_scroll();
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
            }
            g_sui_look.said[0] = '\0';          /* the World view's word stays there */
            if (g_sui_look.busy) {
                bw_mod_net_lookup_stop();   /* B while the code is asked about */
                g_sui_look.busy = 0;
            }
            g_sui_mp_view = MP_VIEW_CHOOSE;
            sui_build_rows();
            /* back on the row the view came from */
            for (g_sui.cursor = 0; g_sui.cursor < g_sui.nrows - 1; g_sui.cursor++) {
                if (g_sui.rows[g_sui.cursor].type == from &&
                    (from != ROW_MP_MODE || (g_sui.rows[g_sui.cursor].arg == g_sui_mode_mod &&
                                             g_sui.rows[g_sui.cursor].arg2 == g_sui_mode_k))) {
                    break;
                }
            }
            g_sui.scroll = 0;
            sui_clamp_scroll();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        return EIDOS_SUI_EXIT | EIDOS_SUI_SFX_BACK;
    }
    if ((pressed & 0x300u) && !g_sui_mp_only) {
        /* L and R: the tab before or after */
        int d = (pressed & 0x100u) ? 1 : -1, n = sui_strip_count();

        sui_enter_section(strip_tab((sui_strip_pos(g_sui.tab) + d + n) % n));
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
    }
    if (act & 0x40u) {
        sui_move_cursor(-1);
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
    }
    if (act & 0x80u) {
        sui_move_cursor(1);
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
    }
    if (sui_on_back()) {
        if (pressed & 1u) {
            if (g_sui.level == 0) {
                return EIDOS_SUI_EXIT | EIDOS_SUI_SFX_SELECT;
            }
            sui_leave_section();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return 0;
    }
    r = &g_sui.rows[g_sui.cursor];
    if (r->type == ROW_SECTION) {
        if (pressed & 1u) {
            sui_enter_section(r->arg);
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return 0;
    }
    if (r->type == ROW_OPTION) {
        int d = (act & 0x10u) ? 1 : (act & 0x20u) ? -1 : 0;
        const EidosOption *o = eidos_settings_option(r->arg);
        int choice = o != NULL && o->kind == EIDOS_OPTKIND_CHOICE;
        if (d == 0 && (pressed & 1u) && choice) {
            d = 1;
        }
        if (d != 0 && sui_change_option(r->arg, d, choice)) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return 0;
    }
    if (r->type == ROW_PANEL) {
        /* The run-status panel's switch: left and right turn it on and off
         * alike, and the model's own value is what the drawing asks for. */
        int d = (act & 0x10u) ? 1 : (act & 0x20u) ? -1 : 0;
        if (d == 0 && (pressed & 1u)) {
            d = 1;
        }
        if (d != 0) {
            eidos_settings_panel_set_visible(!eidos_settings_panel_visible());
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return 0;
    }
    if (r->type == ROW_MOD_SWITCH) {
        int d = (act & 0x10u) ? 1 : (act & 0x20u) ? -1 : 0;
        if (d == 0 && (pressed & 1u)) {
            d = 1;
        }
        if (d != 0 && sui_toggle_mod(r->arg)) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        /* The player's own order: Y moves the mod towards the front of the
         * list, X towards the back. */
        if (pressed & 0x800u) {
            if (sui_move_mod(r->arg, 1)) {
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
            }
        }
        if (pressed & 0x400u) {
            if (sui_move_mod(r->arg, 0)) {
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;
            }
        }
        return 0;
    }
    if (r->type == ROW_MOD_OPTION) {
        int d = (act & 0x10u) ? 1 : (act & 0x20u) ? -1 : 0;
        int kind = bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2);

        if (kind == BW_MOD_SETTING_TEXT || kind == BW_MOD_SETTING_SECRET) {
            return (pressed & 1u) ? sui_mod_text_edit(r->arg, r->arg2) : 0;
        }
        if (kind == BW_MOD_SETTING_BUTTON) {
            return (pressed & 1u) ? mod_button(r->arg, r->arg2) : 0;
        }
        if (kind == BW_MOD_SETTING_SHOW) {
            return 0;                   /* a line to read */
        }
        if (d == 0 && (pressed & 1u)) {
            d = 1;
        }
        if (d != 0 && sui_change_mod_option(r->arg, r->arg2, d)) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return 0;
    }
    if (r->type == ROW_NET_RELAY_PORT || r->type == ROW_NET_CONTROL_PORT) {
        int d = (act & 0x10u) ? 1 : (act & 0x20u) ? -1 : 0;
        if (pressed & 1u) {
            /* A: type the port on the keyboard, as the address is typed */
            sui_begin_text_edit(r->type);
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        if (d != 0) {
            change_net_port(r->type, d);
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return 0;
    }
    if (r->type == ROW_INJECT_MAX) {
        /* The longest press the injection allows: the model's own value, in
         * frames.  0 turns the injection off. */
        int d = (act & 0x10u) ? 1 : (act & 0x20u) ? -1 : 0;
        if (d != 0) {
            int v = eidos_settings_input_inject_max() + d * INJECT_STEP;

            if (v != eidos_settings_input_inject_max()) {
                eidos_settings_input_set_inject_max(v);
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        }
        return 0;
    }
    if (r->type == ROW_NET_RELAY || r->type == ROW_NET_NAME ||
        r->type == ROW_SESSION_JOINCODE) {
        if (pressed & 1u) {
            return sui_text_row_action(r->type);
        }
        return 0;
    }
    if (r->type == ROW_SESSION_CODE) {
        if ((pressed & 1u) && eidos_settings_has_clipboard()) {
            /* A: the code onto the clipboard, to paste to the others */
            g_sui_copied = eidos_settings_clipboard_set(eidos_settings_session_code()) == 0;
            return EIDOS_SUI_REDRAW |
                   (g_sui_copied ? EIDOS_SUI_SFX_SELECT : EIDOS_SUI_SFX_BACK);
        }
        return 0;
    }
    if (r->type == ROW_SESSION_HOST || r->type == ROW_SESSION_JOIN ||
        r->type == ROW_SESSION_LEAVE || r->type == ROW_SESSION_REVERT ||
        r->type == ROW_SESSION_DEFAULTS || r->type == ROW_MP_START ||
        r->type == ROW_MP_JOIN_GO || r->type == ROW_MP_GAME ||
        r->type == ROW_MP_NEW_GAME || r->type == ROW_MP_MODE ||
        r->type == ROW_MP_MODE_START || r->type == ROW_MP_RESTORE || r->type == ROW_MP_RESTORE_GAME) {
        if (pressed & 1u) {
            return sui_session_action(r->type);
        }
        return 0;
    }
    if (pressed & 1u) {
        switch (r->type) {
        case ROW_BIND:
            eidos_settings_capture_begin();
            g_sui.capturing = r->arg + 1;
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        case ROW_DEFAULTS:
            /* the tab's own settings back to their defaults (Controls: the bindings, and its options too) */
            if (g_sui.tab == 2) {
                eidos_settings_reset_bindings();
            } else if (g_sui.tab == TAB_ACCESS) {
                eidos_settings_reset_speech_binds();
            }
            {
                int i;

                for (i = 0; i < g_sui.nrows; i++) {
                    /* (not the voice: who needs it would not see that it went) */
                    if (g_sui.rows[i].type == ROW_OPTION && g_sui.rows[i].arg != EIDOS_OPT_SPEECH) {
                        const EidosOption *o = eidos_settings_option(g_sui.rows[i].arg);

                        if (o != NULL) {
                            (void)eidos_settings_set(g_sui.rows[i].arg, o->def);
                        }
                    }
                }
            }
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        case ROW_MOD_CLEAR:
            /* The player's "clear saved data" for one mod: the mod's own
             * state file goes and its folder stays (sdk/mod_menu.h). */
            if (bw_mod_menu_clear((u32)r->arg) == 0) {
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        case ROW_MOD_REVERT:
            /* The switches go back to the port's list, and the panel's own
             * switch goes back to the state the last commit left. */
            bw_mod_menu_revert();
            sui_off_clear();
            sui_modtabs_build();        /* the tabs follow the switches back */
            eidos_settings_panel_revert();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        case ROW_MOD_RELOAD:
            return sui_reload_mods();
        case ROW_MOD_RESTART:
            /* The run ends: the player is asked first (the menu's own
             * question). */
            return sui_question_ask(QUESTION_RESTART);
        case ROW_NET_DEFAULTS:
            /* The network settings back to their defaults, and the
             * injection's limit with them: it is this section's own row. */
            eidos_settings_net_defaults();
            eidos_settings_input_defaults();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        default:
            break;
        }
    }
    return 0;
}

/*
 * The stylus went down on a row (a row of eidos_sui_row_count()).  `zone`
 * says where: 0..2 one of the choices drawn on the row, EIDOS_SUI_ZONE_DEC
 * or _INC the arrows around a value, EIDOS_SUI_ZONE_ROW anywhere else.  The
 * cursor goes to the row.  A choice is set at once; the arrows act when
 * the row was already the selected one (they are only drawn there); a row
 * without a value acts as it does for A.  Returns what eidos_sui_input does.
 */
int eidos_sui_touch(int row, int zone)
{
    const Row *r;
    int was, res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE;

    if (sui_question_up()) {
        /* The menu's own question is up: a touch on YES or NO answers it,
         * on the rest of its row with the answer shown (the grey bar says
         * no). */
        if (row == 1) {
            return sui_question_close(zone == 0 ? 1 : zone == 1 ? 0 : g_sui_q.answer);
        }
        if (row == 2) {
            return sui_question_close(0);
        }
        return 0;
    }
    if (g_sui.wait_release) {
        return 0;
    }
    if (g_sui.capturing) {
        eidos_settings_capture_cancel();
        g_sui.capturing = 0;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    }
    if (g_sui.editing) {
        /* The text is being edited: the keyboard is the player's now. */
        return 0;
    }
    if (has_back() && row == eidos_sui_row_count() - 1) {
        sui_leave_section();
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    }
    if (row < 1 || g_sui.scroll + row - 1 >= g_sui.nrows || sui_row_is_heading(g_sui.scroll + row - 1)) {
        return 0;                   /* (a heading is read, not chosen) */
    }
    was = g_sui.cursor == g_sui.scroll + row - 1;
    g_sui.cursor = g_sui.scroll + row - 1;
    r = &g_sui.rows[g_sui.cursor];
    switch (r->type) {
    case ROW_SECTION:
        sui_enter_section(r->arg);
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    case ROW_OPTION: {
        const EidosOption *o = eidos_settings_option(r->arg);

        if (o == NULL) {
            break;
        }
        if (zone >= 0 && o->kind == EIDOS_OPTKIND_CHOICE && o->min + zone <= o->max) {
            if (eidos_settings_get(r->arg) != o->min + zone && sui_set_option(r->arg, o->min + zone)) {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        } else if (was && (zone == EIDOS_SUI_ZONE_DEC || zone == EIDOS_SUI_ZONE_INC)) {
            if (sui_change_option(r->arg, zone == EIDOS_SUI_ZONE_INC ? 1 : -1, 0)) {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        }
        break;
    }
    case ROW_PANEL:
        /* The switch is drawn as two choices, off and on. */
        if (zone >= 0 && zone <= 1) {
            eidos_settings_panel_set_visible(zone);
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        } else if (was) {
            eidos_settings_panel_set_visible(!eidos_settings_panel_visible());
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        break;
    case ROW_MOD_SWITCH:
        /* The switch is drawn as two choices, off and on. */
        if (zone >= 0 && zone <= 1) {
            if (bw_mod_menu_set_enabled((u32)r->arg, zone) == 0) {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        } else if (was && sui_toggle_mod(r->arg)) {
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        break;
    case ROW_MP_MODE_TYPE:
        if (was && (zone == EIDOS_SUI_ZONE_DEC || zone == EIDOS_SUI_ZONE_INC || zone == EIDOS_SUI_ZONE_ROW)) {
            res = sui_mode_type_step(zone == EIDOS_SUI_ZONE_DEC ? -1 : 1) ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT
                                                                     : EIDOS_SUI_REDRAW;
        }
        break;
    case ROW_MP_WORLD_JOIN:
    case ROW_MP_ROOM_SLOT:
    case ROW_MP_ROOM_PASS:
    case ROW_MP_ROOM_JOIN:
        if (was) {
            res = sui_session_action(r->type);
        }
        break;
    case ROW_MP_ROOM_LINE:
        break;
    case ROW_MP_WORLD_LINE:
        break;
    case ROW_MP_YOUR_GAME:
        if (was) {
            g_sui_req_continue = r->arg;    /* goes on at the next step */
            res = EIDOS_SUI_REDRAW;
        }
        break;
    case ROW_MOD_OPTION: {
        int kind = bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2);

        if (kind == BW_MOD_SETTING_TEXT || kind == BW_MOD_SETTING_SECRET) {
            if (was) {
                res = sui_mod_text_edit(r->arg, r->arg2);
            }
            break;
        }
        if (kind == BW_MOD_SETTING_BUTTON) {
            if (was) {
                res = mod_button(r->arg, r->arg2);
            }
            break;
        }
        if (kind == BW_MOD_SETTING_SHOW) {
            break;
        }
        if (kind == BW_MOD_SETTING_BOOL && zone >= 0 && zone <= 1) {
            /* drawn as two choices, off and on: the one touched */
            if ((bw_mod_menu_option_value((u32)r->arg, (u32)r->arg2) != 0) != zone
                && sui_change_mod_option(r->arg, r->arg2, 1)) {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
            break;
        }
    }
        if (was && (zone == EIDOS_SUI_ZONE_DEC || zone == EIDOS_SUI_ZONE_INC)) {
            if (sui_change_mod_option(r->arg, r->arg2,
                                  zone == EIDOS_SUI_ZONE_INC ? 1 : -1)) {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        }
        break;
    case ROW_MOD_CLEAR:
        if (was) {
            if (bw_mod_menu_clear((u32)r->arg) == 0) {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            } else {
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
            }
        }
        break;
    case ROW_MOD_REVERT:
        if (was) {
            bw_mod_menu_revert();
            sui_off_clear();
            sui_modtabs_build();        /* the tabs follow the switches back */
            eidos_settings_panel_revert();
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        break;
    case ROW_MOD_RELOAD:
        if (was) {
            res = sui_reload_mods();
        }
        break;
    case ROW_MOD_RESTART:
        if (was) {
            /* The run ends: the player is asked first. */
            res = sui_question_ask(QUESTION_RESTART);
        }
        break;
    case ROW_NET_RELAY:
    case ROW_NET_NAME:
    case ROW_SESSION_JOINCODE:
        if (was) {
            res = sui_text_row_action(r->type);
        }
        break;
    case ROW_SESSION_HOST:
    case ROW_SESSION_JOIN:
    case ROW_SESSION_LEAVE:
    case ROW_SESSION_REVERT:
    case ROW_SESSION_DEFAULTS:
    case ROW_MP_START:
    case ROW_MP_JOIN_GO:
    case ROW_MP_GAME:
    case ROW_MP_NEW_GAME:
    case ROW_MP_RESTORE:
    case ROW_MP_RESTORE_GAME:
    case ROW_MP_MODE:
    case ROW_MP_MODE_START:
        if (was) {
            res = sui_session_action(r->type);
        }
        break;
    case ROW_NET_RELAY_PORT:
    case ROW_NET_CONTROL_PORT:
        if (was && (zone == EIDOS_SUI_ZONE_DEC || zone == EIDOS_SUI_ZONE_INC)) {
            change_net_port(r->type, zone == EIDOS_SUI_ZONE_INC ? 1 : -1);
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        } else if (was) {
            sui_begin_text_edit(r->type);
            res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        break;
    case ROW_INJECT_MAX:
        if (was && (zone == EIDOS_SUI_ZONE_DEC || zone == EIDOS_SUI_ZONE_INC)) {
            int v = eidos_settings_input_inject_max() +
                    (zone == EIDOS_SUI_ZONE_INC ? INJECT_STEP : -INJECT_STEP);

            if (v != eidos_settings_input_inject_max()) {
                eidos_settings_input_set_inject_max(v);
                res = EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        }
        break;
    case ROW_BIND:
        eidos_settings_capture_begin();
        g_sui.capturing = r->arg + 1;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    case ROW_DEFAULTS:
        if (was) {
            eidos_settings_defaults();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        break;
    case ROW_NET_DEFAULTS:
        if (was) {
            eidos_settings_net_defaults();
            eidos_settings_input_defaults();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        break;
    default:
        break;
    }
    return res;
}

/*
 * The mouse is over a row: the cursor goes there and nothing else happens
 * (no sound, no action), so a key goes on from the row the mouse was on.
 * `row` is as for eidos_sui_touch.  Returns 1 when the cursor moved.
 */
int eidos_sui_hover(int row)
{
    int at;

    if (sui_question_up() || g_sui.wait_release || g_sui.capturing || g_sui.editing) {
        return 0;
    }
    if (has_back() && row == eidos_sui_row_count() - 1) {
        at = g_sui.nrows;
    } else if (row >= 1 && g_sui.scroll + row - 1 < g_sui.nrows && !sui_row_is_heading(g_sui.scroll + row - 1)) {
        at = g_sui.scroll + row - 1;
    } else {
        return 0;
    }
    if (g_sui.cursor == at) {
        return 0;
    }
    g_sui.cursor = at;
    return 1;
}

/*
 * The mouse wheel over the list: the rows move by `steps` (up for a
 * positive count), as a page scrolls, with no sound.  A cursor the move
 * leaves outside the shown rows goes to the nearest shown one, quietly as
 * under eidos_sui_hover.  Returns 0 when the screen takes no wheel now (a
 * question, a capture, an edit): the caller then moves the
 * cursor with keys as before.
 */
int eidos_sui_wheel(int steps)
{
    int top, vis = visible_rows();

    if (sui_question_up() || g_sui.wait_release || g_sui.capturing || g_sui.editing) {
        return 0;
    }
    if (g_sui.nrows <= vis) {
        return 1;                   /* nothing to scroll; no key either    */
    }
    top = g_sui.scroll - steps;
    top = top > g_sui.nrows - vis ? g_sui.nrows - vis : top;
    top = top < 0 ? 0 : top;
    g_sui.scroll = top;
    if (!sui_on_back()) {
        if (g_sui.cursor < top) {
            g_sui.cursor = top;
            if (sui_row_is_heading(g_sui.cursor)) {
                g_sui.cursor++;             /* a heading heads the shown rows */
            }
        } else if (g_sui.cursor >= top + vis) {
            g_sui.cursor = top + vis - 1;
            if (sui_row_is_heading(g_sui.cursor)) {
                g_sui.cursor--;             /* (the group's first row is below) */
            }
        }
    }
    return 1;
}

/*
 * The Multiplayer screen seen by a one-screen view of its own
 * (engine/ui/recipe_multiplayer.c).  The view asks for an action by name;
 * the screen finds the row that does it and takes a touch on it at its
 * next step, as it takes a click on the settings recipe's rows, so the
 * sounds, the keyboards and the work are the ones the rows have.
 */
int g_sui_req_host_game = -1;   /* a kept game to host at the next step (declared above) */
