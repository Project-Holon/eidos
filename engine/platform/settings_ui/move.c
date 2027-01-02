/*
 * engine/platform/settings_ui/move.c -- entering and leaving the screen and its sections, the
 * questions it asks, and moving the cursor.
 */

#include "sui.h"

extern const char *eidos_settings_net_name(void);
extern void        eidos_settings_net_text_cancel(void);

/*
 * The port's own session (engine/platform/settings.c): the session's code
 * is a setting of the port's own, so it is read, changed, reverted and
 * committed with the rest of the settings, and the file keeps it
 * ([session], code).  The calls the screen makes on the peer session
 * service are the port's own too (sdk/mod_net.h, "The port's own
 * session").
 */

/*
 * The second code of a session: the one the player types to join a
 * session, kept apart from the code in force, so that hosting a session
 * does not overwrite what the player has typed.  It is a setting of the
 * port's own as well ([session], join_code).
 */

/*
 * The port's own run-status panel and the input injection's limit: the
 * settings' model holds them (engine/platform/settings.c), and the screen
 * shows them and the player changes them there.
 */

/*
 * The run restart (sdk/mod_restart.c has no header of its own, so the
 * prototype is here, the way the boot's is): the port's own restart.  The
 * request is recorded and the boot's frame loop carries it out, because
 * the reset clears the memory the game is running in.
 */
extern void bw_mod_restart(u32 flags);

const QuestionText k_sui_questions[] = {
    { "", "", "", "", 0 },                  /* QUESTION_NONE    */
    { "Restart run?",                    /* QUESTION_RESTART */
      "Return to title screen.", STR_Q_YES, STR_Q_NO, 0 },
    { STR_Q_LEAVE, HELP_Q_LEAVE_HOST, STR_SESSION_LEAVE, STR_Q_STAY, 1 },     /* QUESTION_LEAVE_HOST   */
    { STR_Q_LEAVE, HELP_Q_LEAVE_JOINER, STR_SESSION_LEAVE, STR_Q_STAY, 1 },   /* QUESTION_LEAVE_JOINER */
};

SuiQuestion g_sui_q;

int sui_question_up(void)
{
    return g_sui_q.asking != QUESTION_NONE;
}

/* The question goes up. */
int sui_question_ask(int what)
{
    if (what <= QUESTION_NONE || what > (int)(sizeof k_sui_questions /
                                              sizeof k_sui_questions[0]) - 1) {
        return 0;
    }
    g_sui_q.asking = what;
    g_sui_q.answer = 0;
    return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
}

/*
 * The question is answered.  The action it was about runs when the answer
 * is yes; the restart leaves the screen, because the run it ends is the
 * screen's own game.
 */
int sui_question_close(int yes)
{
    int what = g_sui_q.asking;

    g_sui_q.asking = QUESTION_NONE;
    if (yes && what == QUESTION_RESTART) {
        /* The port's own restart, once the screen has closed: the screen is
         * a game process still fading out, and a reset under it left a dead
         * menu (the reset clears the game's memory, not this screen's own
         * state).  eidos_sui_leave records the request, and the boot's frame
         * loop carries it out. */
        g_sui_q.restart = 1;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT | EIDOS_SUI_EXIT;
    }
    if (yes && (what == QUESTION_LEAVE_HOST || what == QUESTION_LEAVE_JOINER)) {
        return sui_session_leave();
    }
    return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
}

/* A session that ended by itself takes its Leave question with it (no
 * answer is given): 1 when it did. */
int sui_question_gone(void)
{
    if ((g_sui_q.asking != QUESTION_LEAVE_HOST && g_sui_q.asking != QUESTION_LEAVE_JOINER) || mp_in_game()) {
        return 0;
    }
    g_sui_q.asking = QUESTION_NONE;
    return 1;
}

/* The cursor runs over the rows and then, with the grey bar, one more
 * place: the bar. */
int sui_on_back(void)
{
    return has_back() && g_sui.cursor >= g_sui.nrows;
}

void sui_clamp_scroll(void)
{
    if (sui_on_back()) {
        return;
    }
    if (g_sui.cursor < g_sui.scroll) {
        g_sui.scroll = g_sui.cursor;
    }
    if (g_sui.cursor >= g_sui.scroll + visible_rows()) {
        g_sui.scroll = g_sui.cursor - visible_rows() + 1;
    }
    if (g_sui.scroll > g_sui.nrows - visible_rows()) {
        g_sui.scroll = g_sui.nrows - visible_rows();
    }
    if (g_sui.scroll < 0) {
        g_sui.scroll = 0;
    }
}

static int g_last_tab;
static int g_last_tab_game = TAB_GAME;      /* the same from inside the game: its own, the game's options first */
int g_sui_mp_only;          /* the Multiplayer screen alone (title menu) */
static void cursor_skip_heading(int d);

void eidos_sui_enter(void)
{
    Row *rows = g_sui.rows;
    int rowcap = g_sui.rowcap;

    memset(&g_sui, 0, sizeof g_sui);
    g_sui.rows = rows;               /* the list's own storage is kept */
    g_sui.rowcap = rowcap;
    g_sui_mp_view = MP_VIEW_CHOOSE;
    if (g_sui_look.busy) {
        bw_mod_net_lookup_stop();
    }
    g_sui_look.busy = 0;
    g_sui_look.said[0] = '\0';
    g_sui_req_continue = -1;
    g_sui_req_coop_new = 0;
    g_sui_req_restore = 0;
    g_sui_gl_n = -1;                    /* Your games read again */
    sui_off_clear();                    /* the switches as they stand now */
    sui_modtabs_build();                /* the running mods' own tabs */
    g_sui_mp_only = bw_mod_title_take_multiplayer();
    if (g_sui_mp_only) {
        const char *join = bw_mod_title_take_join();

        g_sui.tab = TAB_SESSION;
        g_sui.level = 1;
        sui_build_rows();
        if (join != NULL && !mp_in_game()) {
            /* --join CODE or an invite link: the code is joined at once */
            eidos_settings_session_set_join_code(join);
            g_sui_mp_view = MP_VIEW_JOIN;
            sui_build_rows();
            (void)sui_session_action(ROW_MP_JOIN_GO);
        } else if (eidos_settings_net_name()[0] == '\0') {
            /* No name yet: the other players see it, so the keyboard asks
             * for it before the screen first shows (mod_options_proc.c
             * opens it in place of the screen's fade-in). */
            (void)sui_keyboard_open(KB_NAME);
        }
        return;
    }
    /* the screen opens on the tab it was left on (the title menu's and the game's, each its own) */
    {
        const int t = in_game() ? g_last_tab_game : g_last_tab;

        sui_enter_section(t == TAB_ACCESS && !strip_speaks() ? strip_order()[0] : t);
    }
}

void eidos_sui_leave(void)
{
    eidos_pkb_close();
    bw_mod_menu_clear_secrets();
    if (g_sui_q.restart) {
        g_sui_q.restart = 0;
        bw_mod_restart(0);
    }
    if (g_sui.capturing) {
        eidos_settings_capture_cancel();
        g_sui.capturing = 0;
    }
    if (g_sui.editing) {
        /* The text being edited is given up: the value before the edit
         * stands. */
        eidos_settings_net_text_cancel();
        g_sui.editing = 0;
    }
    if (g_sui_q.asking != QUESTION_NONE) {
        /* A question that was up is given up: the answer is no. */
        g_sui_q.asking = QUESTION_NONE;
    }
    if (g_sui.mods_open) {
        /* The mods the player changed: the switches apply now, when the
         * player leaves the menu (sdk/mod_menu.h). */
        (void)bw_mod_menu_apply();
        g_sui.mods_open = 0;
    }
    eidos_settings_commit();
}

/*
 * Reload: the mods folder is read again and the list applies at once (a
 * mod whose files changed restarts), then the rows are built again, since
 * mods may have come or gone.
 */
int sui_reload_mods(void)
{
    int rc = bw_mod_menu_reload();

    sui_build_rows_keep_cursor();
    return EIDOS_SUI_REDRAW | (rc == 0 ? EIDOS_SUI_SFX_SELECT : EIDOS_SUI_SFX_BACK);
}

void sui_enter_section(int t)
{
    g_sui.tab = t;
    if (in_game()) {
        g_last_tab_game = t;
    } else if (t < TAB_STRIP || t == TAB_ACCESS) {
        g_last_tab = t;
    }
    g_sui.level = 1;
    g_sui.cursor = 0;
    g_sui.scroll = 0;
    if (t == TAB_MODS && !g_sui.mods_open) {
        /* The Mods section: the model is built again from the port's list
         * and the player's record, the way sdk/mod_menu.h says: the
         * screen calls it once, when the section is entered. */
        bw_mod_menu_open();
        g_sui.mods_open = 1;
    }
    sui_build_rows();
    cursor_skip_heading(1);         /* a mod tab may start with a heading */
}

void sui_leave_section(void)
{
    int i;

    g_sui.level = 0;
    /* the cursor goes back to the section's own place on the list */
    g_sui.cursor = sui_strip_pos(g_sui.tab);
    (void)i;
    g_sui.scroll = 0;
    sui_build_rows();
    sui_clamp_scroll();
}

/* A row the cursor never stops on: a mod's `heading`. */
int sui_row_is_heading(int i)
{
    return i >= 0 && i < g_sui.nrows && g_sui.rows[i].type == ROW_MOD_HEADING;
}

/* The cursor off a heading: on to the next row in direction d (the other
 * way at the end of the list), and the heading of the cursor's group kept
 * in view above it. */
static void cursor_skip_heading(int d)
{
    if (sui_row_is_heading(g_sui.cursor)) {
        int i = g_sui.cursor;

        while (sui_row_is_heading(i)) {
            i += d;
        }
        if (i < 0) {
            /* up from the first option of a list that starts with a heading:
             * round to the last place, as sui_move_cursor does on any other list
             * (Back, or the last row: a heading is never last) */
            i = g_sui.nrows - (has_back() ? 0 : 1);
        } else if (i >= g_sui.nrows) {
            for (i = g_sui.cursor; sui_row_is_heading(i); i -= d) {
            }
        }
        if (i >= 0 && i < g_sui.nrows + (has_back() ? 1 : 0)) {
            g_sui.cursor = i;
        }
    }
    sui_clamp_scroll();
    if (g_sui.scroll > 0 && g_sui.scroll == g_sui.cursor && sui_row_is_heading(g_sui.cursor - 1)) {
        g_sui.scroll--;
    }
}

void sui_move_cursor(int d)
{
    g_sui_copied = 0;
    int places = g_sui.nrows + (has_back() ? 1 : 0);

    if (places <= 0) {
        return;
    }
    g_sui.cursor = (g_sui.cursor + d + places) % places;
    cursor_skip_heading(d);
}
