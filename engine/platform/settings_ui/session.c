/*
 * engine/platform/settings_ui/session.c -- what a press does on a session's row, and what its host
 * or its world answers.
 */

#include "sui.h"

extern const char *eidos_settings_net_name(void);

int sui_poll_session(void)
{
    BwPortSessionState st;
    int redraw = 0;

    memset(&st, 0, sizeof st);
    (void)bw_port_session_poll(&st);
    if (st.busy != g_sui_sess.busy) {
        g_sui_sess.busy = st.busy;
        if (g_sui.tab == TAB_SESSION) {
            sui_build_rows();
            g_sui.cursor = 0;
            g_sui.scroll = 0;
        }
        redraw = 1;
    }
    if (st.done) {
        g_sui_sess.have = 1;
        g_sui_sess.rc = st.rc;
        g_sui_sess.host = st.host;
        if (!st.host && st.rc != BW_MOD_NET_OK && g_sui_mp_view == MP_VIEW_JOIN && g_sui.tab == TAB_SESSION) {
            /* a join the relay refused: back on the hub, saying why */
            put(g_sui_look.said, (int)sizeof g_sui_look.said,
                strcmp(bw_mod_net_last_error(), "unknown-code") == 0 ? ui_tr(STR_MP_NO_CODE) : sui_session_answer_text(st.rc));
            g_sui_mp_view = MP_VIEW_CHOOSE;
            sui_build_rows();
            g_sui.cursor = 0;
            g_sui.scroll = 0;
        }
        if (st.host && g_sui_host_from_hub) {
            g_sui_host_from_hub = 0;
            if (st.rc != BW_MOD_NET_OK && g_sui_mp_view == MP_VIEW_HOST && g_sui.tab == TAB_SESSION) {
                /* a game of Your games that could not be hosted: back on the hub, saying why */
                put(g_sui_look.said, (int)sizeof g_sui_look.said,
                    st.rc == BW_MOD_NET_E_IO || st.rc == BW_MOD_NET_E_NO_RELAY ? ui_tr(STR_MP_NO_ANSWER)
                                                                             : sui_session_answer_text(st.rc));
                g_sui_mp_view = MP_VIEW_CHOOSE;
                sui_build_rows();
                g_sui.cursor = 0;
                g_sui.scroll = 0;
            }
        }
        if (st.rc == BW_MOD_NET_OK && st.code[0] != '\0') {
            /* The code in force: the one the relay handed out, or the one
             * the player joined with.  The code the player types is a
             * setting of its own and is not touched here. */
            eidos_settings_session_set_code(st.code);
            if (getenv("EIDOS_MP_UI_LOG") != NULL) {
                fprintf(stderr, "eidos: mp ui: session code %s (%s)\n", st.code, st.host ? "hosting" : "joined");
            }
        }
        redraw = 1;
    }
    if (st.stamp + bw_mp_stamp() != g_sui_sess.stamp) {
        g_sui_sess.stamp = st.stamp + bw_mp_stamp();
        if (g_sui.tab == TAB_SESSION) {
            sui_build_rows_keep_cursor();
        }
        redraw = 1;
    }
    return redraw;
}

/* The service's own answers, in the screen's own words. */
const char *sui_session_answer_text(int rc)
{
    switch (rc) {
    case BW_MOD_NET_OK:           return ui_tr(STR_SESS_OK);
    case BW_MOD_NET_E_NO_RELAY:   return ui_tr(STR_SESS_NORELAY);
    case BW_MOD_NET_E_BUSY:       return ui_tr(STR_SESS_BUSY);
    case BW_MOD_NET_E_NO_SESSION: return ui_tr(STR_SESS_NOSESS);
    case BW_MOD_NET_E_RELAY:      return ui_tr(STR_SESS_REFUSED);
    case BW_MOD_NET_E_TOO_BIG:    return ui_tr(STR_SESS_BIG);
    case BW_MOD_NET_E_IO:         return ui_tr(STR_SESS_IO);
    case BW_MOD_NET_E_ARG:        return ui_tr(STR_SESS_ARG);
    default:                      return ui_tr(STR_SESS_FAILED);
    }
}

/* The value of the Host and Join rows: the state of the work. */
void sui_session_value(int host, char *out, int n)
{
    if (n > 0) {
        out[0] = '\0';
    }
    if (g_sui_sess.busy) {
        put(out, n, ui_tr(STR_SESSION_WAIT));
        return;
    }
    if (g_sui_sess.have && g_sui_sess.host == host && g_sui_sess.rc != BW_MOD_NET_OK) {
        if (strcmp(bw_mod_net_last_error(), "unknown-code") == 0) {
            put(out, n, ui_tr(STR_MP_NOT_FOUND));
        } else {
            put(out, n, sui_session_answer_text(g_sui_sess.rc));
        }
    }
}

/* The Mode view's Type row: the next of the card's types (the card itself
 * and its `in=` modes), wrapping round.  1 when it changed. */
int sui_mode_type_step(int d)
{
    int list[16], n = 0, k, at = 0;

    if (g_sui_mode_mod < 0) {
        return 0;
    }
    list[n++] = g_sui_mode_card;
    for (k = 0; k < (int)bw_mod_menu_mode_count((u32)g_sui_mode_mod) && n < 16; k++) {
        if (bw_mod_menu_mode_in((u32)g_sui_mode_mod, (u32)k) == g_sui_mode_card) {
            list[n++] = k;
        }
    }
    if (n < 2) {
        return 0;
    }
    for (k = 0; k < n; k++) {
        if (list[k] == g_sui_mode_k) {
            at = k;
        }
    }
    g_sui_mode_k = list[(at + d + n) % n];
    g_sui_mode_said[0] = '\0';
    sui_build_rows_keep_cursor();
    return 1;
}

/* ------------------------------------------------------------------ */
/* The world a typed code names (metaxy's code lookup)                 */
/* ------------------------------------------------------------------ */

/* Past one JSON value from p (a string, a number, an object, an array). */
static const char *json_end(const char *p)
{
    int depth = 0, in_str = 0;

    for (; *p != '\0'; p++) {
        if (in_str) {
            if (*p == '\\' && p[1] != '\0') {
                p++;
            } else if (*p == '"') {
                in_str = 0;
                if (depth == 0) {
                    return p + 1;
                }
            }
            continue;
        }
        if (*p == '"') {
            in_str = 1;
        } else if (*p == '{' || *p == '[') {
            depth++;
        } else if (*p == '}' || *p == ']') {
            if (--depth <= 0) {
                return p + 1;
            }
        } else if (depth == 0 && (*p == ',' || *p == '\n')) {
            return p;
        }
    }
    return p;
}

/* The value of `key` in the object at obj: its start and end, 1; or 0. */
static int json_get(const char *obj, const char *key, const char **vs, const char **ve)
{
    const char *p = obj;
    size_t kl = strlen(key);

    while (*p == ' ') p++;
    if (*p != '{') {
        return 0;
    }
    p++;
    for (;;) {
        const char *k;

        while (*p == ' ' || *p == ',' || *p == '\n') p++;
        if (*p != '"') {
            return 0;
        }
        k = ++p;
        while (*p != '\0' && *p != '"') {
            p += (*p == '\\' && p[1] != '\0') ? 2 : 1;
        }
        if (*p != '"') {
            return 0;
        }
        p++;
        while (*p == ' ' || *p == ':') p++;
        if ((size_t)(p - k) >= kl + 1 && strncmp(k, key, kl) == 0 && k[kl] == '"') {
            *vs = p;
            *ve = json_end(p);
            return 1;
        }
        p = json_end(p);
        if (*p == '\0' || *p == '}') {
            return 0;
        }
    }
}

/* A value as plain text: a string unquoted; an array or a word with its
 * quotes and spaces taken out ("[randomize,similar_stats]"). */
static void json_text(const char *vs, const char *ve, char *out, size_t size)
{
    size_t k = 0;
    int in_str = 0;

    for (; vs < ve && k + 1 < size; vs++) {
        if (*vs == '"') {
            in_str = !in_str;
        } else if (*vs == '\\' && in_str && vs + 1 < ve) {
            out[k++] = *++vs;
        } else if (in_str || *vs != ' ') {
            out[k++] = *vs;             /* a name keeps its spaces */
        }
    }
    out[k] = '\0';
}

/* A yaml line's values the same way ("[randomize, similar_stats]" too). */
static void plain_word(const char *s, size_t n, char *out, size_t size)
{
    size_t k = 0, i;

    for (i = 0; i < n && s[i] != '\0' && k + 1 < size; i++) {
        if (s[i] != '"' && s[i] != ' ' && s[i] != '\'') {
            out[k++] = s[i];
        }
    }
    out[k] = '\0';
}

static void look_line(const char *label, const char *value)
{
    if (g_sui_look.nlines < 24) {
        put(g_sui_look.line_label[g_sui_look.nlines], 48, label);
        put(g_sui_look.line_value[g_sui_look.nlines], 48, value);
        g_sui_look.nlines++;
    }
}

/* The lookup's JSON as the World view's lines: the game, the players, and
 * the rules the joining mod declares (`yaml` lines name each option as the
 * world's configuration does), each in that mod's own words. */
static void look_read_world(const char *json)
{
    const char *vs, *ve, *p;
    char buf[64];
    int have_mod;
    u32 o;

    g_sui_look.nlines = 0;
    g_sui_look.nplayers = 0;
    g_sui_look.free = 0;
    g_sui_look.state[0] = '\0';
    g_sui_look.game[0] = '\0';
    if (json_get(json, "state", &vs, &ve)) json_text(vs, ve, g_sui_look.state, sizeof g_sui_look.state);
    if (json_get(json, "free", &vs, &ve)) g_sui_look.free = atoi(vs);
    if (json_get(json, "version", &vs, &ve)) json_text(vs, ve, g_sui_look.game, sizeof g_sui_look.game);
    if (json_get(json, "players", &vs, &ve) && *vs == '[') {
        for (p = vs + 1; p < ve && g_sui_look.nplayers < 16;) {
            const char *ns, *ne;

            while (p < ve && *p != '{') p++;
            if (p >= ve) break;
            if (json_get(p, "name", &ns, &ne)) {
                json_text(ns, ne, g_sui_look.players[g_sui_look.nplayers], sizeof g_sui_look.players[0]);
            }
            g_sui_look.claimed[g_sui_look.nplayers] = json_get(p, "claimed", &ns, &ne) && strncmp(ns, "true", 4) == 0;
            g_sui_look.nplayers++;
            p = json_end(p);
        }
    }
    have_mod = bw_mod_menu_find_joining(&g_sui_look.join_mod, &g_sui_look.join_mode);
    look_line(ui_tr(STR_MP_WORLD_GAME), g_sui_look.game[0] == 'w' ? ui_tr("White") : g_sui_look.game[0] == 'b' ? ui_tr("Black") : "...");
    snprintf(buf, sizeof buf, "%d of %d free", g_sui_look.free, g_sui_look.nplayers);
    look_line(ui_tr(STR_MP_WORLD_PLAYERS), buf);
    for (o = 0; have_mod && o < bw_mod_menu_option_count(g_sui_look.join_mod); o++) {
        const char *y = bw_mod_menu_option_yaml(g_sui_look.join_mod, o), *sp;
        char key[48], want[64], have[64];
        int kind, n, i, idx = 0;

        if (y == NULL || !bw_mod_menu_option_in_mode(g_sui_look.join_mod, o, g_sui_look.join_mode)) {
            continue;
        }
        sp = strchr(y, ' ');
        put(key, (int)sizeof key, y);
        if (sp != NULL && (size_t)(sp - y) < sizeof key) {
            key[sp - y] = '\0';
        }
        kind = bw_mod_menu_option_kind(g_sui_look.join_mod, o);
        n = kind == BW_MOD_SETTING_CHOICE ? bw_mod_menu_option_choice_count(g_sui_look.join_mod, o)
            : kind == BW_MOD_SETTING_BOOL ? 2 : 0;
        have[0] = '\0';
        if ((json_get(json, "player_options", &vs, &ve) && json_get(vs, key, &vs, &ve)) ||
            (json_get(json, "options", &vs, &ve) && json_get(vs, key, &vs, &ve))) {
            json_text(vs, ve, have, sizeof have);
        }
        if (kind == BW_MOD_SETTING_INT) {
            look_line(bw_mod_menu_option_label(g_sui_look.join_mod, o), have[0] != '\0' ? have : "...");
            continue;
        }
        /* the choice whose yaml value is the world's; a rule the world
         * leaves out is at its default, the option's first choice */
        for (i = 0; i < n && sp != NULL && have[0] != '\0'; i++) {
            const char *s = sp + 1;
            int k = i;

            while (k > 0 && *s != '\0') {
                if (*s++ == '|') k--;
            }
            plain_word(s, strcspn(s, "|"), want, sizeof want);
            if (strcmp(want, have) == 0) {
                idx = i;
                break;
            }
        }
        if (kind == BW_MOD_SETTING_BOOL) {
            look_line(bw_mod_menu_option_label(g_sui_look.join_mod, o), idx ? ui_tr(STR_ON) : ui_tr(STR_OFF));
        } else {
            const char *c = bw_mod_menu_option_choice(g_sui_look.join_mod, o, idx);

            look_line(bw_mod_menu_option_label(g_sui_look.join_mod, o), c != NULL ? c : "...");
        }
    }
    for (o = 0; o < (u32)g_sui_look.nplayers; o++) {
        look_line(g_sui_look.players[o], g_sui_look.claimed[o] ? ui_tr("Joined") : ui_tr("Free"));
    }
    g_sui_look.can_join = 0;
    g_sui_look.said[0] = '\0';
    if (!have_mod) {
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_WORLD_NO_MOD));
    } else if (strcmp(g_sui_look.state, "waiting") == 0) {
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_WORLD_WAITING));
    } else if (strcmp(g_sui_look.state, "closed") == 0) {
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_WORLD_CLOSED));
    } else if (strcmp(g_sui_look.state, "open") != 0) {
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_WORLD_BROKEN));
    } else if (g_sui_look.free <= 0) {
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_WORLD_FULL));
    } else if ((g_sui_look.game[0] == 'w') != (bw_mp_local_game() == 'W')) {
        /* every place is made for the maker's game: the other one's save
         * would get the wrong data */
        put(g_sui_look.said, (int)sizeof g_sui_look.said,
            g_sui_look.game[0] == 'w' ? ui_tr(STR_MP_WORLD_IS_WHITE) : ui_tr(STR_MP_WORLD_IS_BLACK));
    } else {
        g_sui_look.can_join = 1;
    }
}

/* Each step while the relay answers the lookup: a co-op game is joined as
 * before; a world opens the World view; nothing is said on the hub. */
int sui_lookup_step(void)
{
    int rc;

    if (!g_sui_look.busy) {
        return 0;
    }
    rc = bw_mod_net_lookup_poll();
    if (rc == 0 && ++g_sui_look.busy > 600) {
        /* ten seconds with no answer: said, and nothing is joined */
        bw_mod_net_lookup_stop();
        g_sui_look.busy = 0;
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_NO_ANSWER));
        g_sui_mp_view = MP_VIEW_CHOOSE;
        sui_build_rows();
        g_sui.cursor = 0;
        g_sui.scroll = 0;
        return EIDOS_SUI_REDRAW;
    }
    if (rc == 0) {
        return 0;
    }
    g_sui_look.busy = 0;
    if (rc < 0 || bw_mod_net_lookup_kind() == BW_LOOKUP_SESSION) {
        /* a co-op game (or a relay that could not be asked: the join says
         * what went wrong, as before) */
        if (bw_port_session_start(0, g_sui_look.code) == 0) {
            g_sui_sess.busy = 1;
        }
    } else if (bw_mod_net_lookup_kind() == BW_LOOKUP_WORLD) {
        look_read_world(bw_mod_net_lookup_json());
        g_sui_mp_view = MP_VIEW_WORLD;
    } else {
        put(g_sui_look.said, (int)sizeof g_sui_look.said, ui_tr(STR_MP_NO_CODE));
        g_sui_mp_view = MP_VIEW_CHOOSE;
    }
    if (getenv("EIDOS_MP_UI_LOG") != NULL) {
        fprintf(stderr, "eidos: mp ui: code %s is a %s\n", g_sui_look.code,
                rc < 0 ? "session (no answer)" : bw_mod_net_lookup_kind() == BW_LOOKUP_WORLD ? "world"
                : bw_mod_net_lookup_kind() == BW_LOOKUP_SESSION ? "session" : "nothing");
    }
    sui_build_rows();
    g_sui.cursor = 0;
    g_sui.scroll = 0;
    return EIDOS_SUI_REDRAW;
}

/* Leave, answered with yes.  The service's leave does not block. */
int sui_session_leave(void)
{
    bw_port_session_leave();
    g_sui_mp_view = MP_VIEW_CHOOSE;
    g_sui_sess.have = 0;
    sui_build_rows();
    g_sui.cursor = 0;
    g_sui.scroll = 0;
    return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
}

/*
 * The Session section's own rows.  Hosting and joining do not block the
 * frame thread: the port's own worker asks the relay and the screen
 * waits for the answer (sui_poll_session).
 */
int sui_session_action(int type)
{
    switch (type) {
    case ROW_SESSION_HOST:
        if (g_sui_mp_view == MP_VIEW_CHOOSE) {
            /* Host: the games the host kept, newest first, and a new one */
            g_sui_ngames = sui_read_mp_games(&g_sui_games);
            g_sui_mp_view = MP_VIEW_HOST;
            g_sui_sess.have = 0;
            sui_build_rows();
            g_sui.cursor = 0;
            g_sui.scroll = 0;
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        if (bw_port_session_start(1, NULL) == 0) {
            g_sui_sess.busy = 1;
            g_sui_sess.have = 0;
            sui_build_rows();
            g_sui.cursor = 0;
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    case ROW_SESSION_JOIN:
        /* Join: the code is asked for on the game's keyboard at once */
        g_sui_mp_view = MP_VIEW_JOIN;
        g_sui_sess.have = 0;
        sui_build_rows();
        g_sui.cursor = 0;
        g_sui.scroll = 0;
        return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_CODE);
    case ROW_MP_GAME:
        if (bw_mp_game_select(g_sui_games[g_sui.rows[g_sui.cursor].arg]) != 0) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        return sui_session_action(ROW_SESSION_HOST);
    case ROW_MP_NEW_GAME:
        /* the new game is named first */
        return sui_keyboard_open(KB_NEW_GAME);
    case ROW_MP_RESTORE:
        /* the kept games: the one picked goes on from the player's save */
        g_sui_ngames = sui_read_mp_games(&g_sui_games);
        g_sui_restore_said[0] = '\0';
        g_sui_mp_view = MP_VIEW_RESTORE;
        sui_build_rows();
        g_sui.cursor = 0;
        g_sui.scroll = 0;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    case ROW_MP_RESTORE_GAME: {
        /* a copy of the save on the Continue card becomes the game's save, then the game is hosted */
        const char *name = g_sui_games[g_sui.rows[g_sui.cursor].arg];

        if (bw_mp_game_restore(name, g_sui_restore_said, sizeof g_sui_restore_said) != 0
            || bw_mp_game_select(name) != 0) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        g_sui_mp_view = MP_VIEW_HOST;
        return sui_session_action(ROW_SESSION_HOST);
    }
    case ROW_MP_JOIN_GO: {
        const char *code = eidos_settings_session_join_code();

        if (code == NULL || code[0] == '\0') {
            /* no code to join with: the player types one first */
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        /* a number of up to five digits is an Archipelago room's port
         * (a relay code has six characters): the Room view */
        {
            size_t n = strlen(code), k;
            int digits = n >= 2 && n <= 5;

            for (k = 0; k < n; k++) {
                digits &= code[k] >= '0' && code[k] <= '9';
            }
            if (digits) {
                const char *host = getenv("EIDOS_AP_HOST");

                memset(&g_sui_room, 0, sizeof g_sui_room);
                put(g_sui_room.host, (int)sizeof g_sui_room.host, host != NULL && host[0] != '\0' ? host : "archipelago.gg");
                put(g_sui_room.port, (int)sizeof g_sui_room.port, code);
                put(g_sui_room.slot, (int)sizeof g_sui_room.slot,
                    eidos_settings_net_name()[0] != '\0' ? eidos_settings_net_name() : STR_MP_DEFAULT_NAME);
                g_sui_mp_view = MP_VIEW_ROOM;
                sui_build_rows();
                g_sui.cursor = 0;
                g_sui.scroll = 0;
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
        }
        /* first the relay says what the code names: a co-op game or a
         * world (sui_lookup_step); a relay that cannot be asked: a co-op game,
         * as before */
        g_sui_look.said[0] = '\0';
        if (bw_mod_net_lookup_start(code) == 0) {
            put(g_sui_look.code, (int)sizeof g_sui_look.code, code);
            g_sui_look.busy = 1;
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        if (bw_port_session_start(0, code) == 0) {
            g_sui_sess.busy = 1;
            sui_build_rows();
            g_sui.cursor = 0;
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    }
    case ROW_SESSION_LEAVE:
        /* The player is asked first. */
        return sui_question_ask(bw_mp_is_host() ? QUESTION_LEAVE_HOST : QUESTION_LEAVE_JOINER);
    case ROW_MP_START:
        /* The host starts the game when everyone is ready. */
        if (bw_mp_start() == 0) {
            sui_build_rows_keep_cursor();
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
        }
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
    case ROW_MP_MODE: {
        /* a mod's way to play: its options and Start */
        const Row *r = &g_sui.rows[g_sui.cursor];

        if (bw_mod_menu_mode_off((u32)r->arg, (u32)r->arg2)) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        g_sui_mode_mod = r->arg;
        g_sui_mode_k = r->arg2;
        g_sui_mode_card = r->arg2;
        g_sui_mode_said[0] = '\0';
        g_sui_mp_view = MP_VIEW_MODE;
        sui_build_rows();
        g_sui.cursor = 0;
        g_sui.scroll = 0;
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    }
    case ROW_MP_MODE_TYPE:
        return sui_mode_type_step(1) ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT : EIDOS_SUI_REDRAW;
    case ROW_MP_WORLD_LINE:
    case ROW_MP_ROOM_LINE:
        return 0;                       /* a line to read */
    case ROW_MP_ROOM_SLOT:
        return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_AP_SLOT);
    case ROW_MP_ROOM_PASS:
        return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_AP_PASS);
    case ROW_MP_ROOM_JOIN: {
        /* the mod that joins rooms starts a new game, told the room
         * (mode_code: "ap <host:port> <slot> <password>") */
        u32 rm, rk;
        char line[160];

        if (!bw_mod_menu_find_room(&rm, &rk)) {
            put(g_sui_room.said, (int)sizeof g_sui_room.said, ui_tr(STR_MP_ROOM_NO_MOD));
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        snprintf(line, sizeof line, "ap %s:%s %s %s", g_sui_room.host, g_sui_room.port, g_sui_room.slot,
                 g_sui_room.pass[0] != '\0' ? g_sui_room.pass : "-");
        if (bw_mod_menu_mode_begin_join(rm, rk, line) != 0) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        if (getenv("EIDOS_MP_UI_LOG") != NULL) {
            fprintf(stderr, "eidos: mp ui: joins the room %s:%s as %s\n", g_sui_room.host, g_sui_room.port, g_sui_room.slot);
        }
        (void)bw_slots_new_game();
        bw_mod_title_request_autostart();
        return EIDOS_SUI_EXIT | EIDOS_SUI_SFX_SELECT;
    }
    case ROW_MP_WORLD_JOIN:
        /* the world's own new game: the mod that joins worlds, told the code
         * (mode_code during game.new) */
        if (!g_sui_look.can_join) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        if (bw_mod_menu_mode_begin_join(g_sui_look.join_mod, g_sui_look.join_mode, g_sui_look.code) != 0) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        (void)bw_slots_new_game();
        bw_mod_title_request_autostart();
        return EIDOS_SUI_EXIT | EIDOS_SUI_SFX_SELECT;
    case ROW_MP_MODE_START:
        if (bw_mod_menu_mode_off((u32)g_sui_mode_mod, (u32)g_sui_mode_k)) {
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;   /* a type not built yet */
        }
        if (bw_mod_menu_mode_export((u32)g_sui_mode_mod, (u32)g_sui_mode_k) != NULL) {
            /* an Archipelago options file for the room's host; its path
             * goes on the clipboard to attach or send */
            char path[600], name[40];

            if (bw_mod_v6_player_name(name, sizeof name) <= 0) {
                put(name, (int)sizeof name, STR_MP_DEFAULT_NAME);
            }
            if (bw_mod_menu_mode_write_yaml((u32)g_sui_mode_mod, (u32)g_sui_mode_k, name, bw_mp_local_game(), path,
                                            sizeof path) == 0) {
                (void)eidos_settings_clipboard_set(path);
                put(g_sui_mode_said, (int)sizeof g_sui_mode_said, ui_tr(STR_MP_SAVED));
                return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
            }
            put(g_sui_mode_said, (int)sizeof g_sui_mode_said, ui_tr(STR_MP_NOT_SAVED));
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        /* A new game in a file of its own (games/, sdk/save_games.h), told
         * the mode (mode_get during game.new). */
        if (bw_mod_menu_mode_begin((u32)g_sui_mode_mod, (u32)g_sui_mode_k) != 0) {
            if (getenv("EIDOS_MP_UI_LOG") != NULL) {
                fprintf(stderr, "eidos: mp ui: mode %d/%d did not begin\n", g_sui_mode_mod, g_sui_mode_k);
            }
            return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
        }
        if (getenv("EIDOS_MP_UI_LOG") != NULL) {
            fprintf(stderr, "eidos: mp ui: mode %d/%d begins a new game\n", g_sui_mode_mod, g_sui_mode_k);
        }
        (void)bw_slots_new_game();
        bw_mod_title_request_autostart();
        return EIDOS_SUI_EXIT | EIDOS_SUI_SFX_SELECT;
    case ROW_SESSION_REVERT:
        /* The code back to the state the last commit left. */
        eidos_settings_session_revert();
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    case ROW_SESSION_DEFAULTS:
        /* The code back to nothing. */
        eidos_settings_session_defaults();
        return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
    default:
        break;
    }
    return 0;
}
