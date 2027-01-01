/*
 * engine/platform/settings_ui/multiplayer.c -- the Multiplayer screen's side of the model.
 */

#include "sui.h"

int eidos_sui_mp_up(void)
{
    return g_sui_mp_only && g_sui.level == 1 && g_sui.tab == TAB_SESSION;
}

int eidos_sui_mp_view(void)
{
    if (!eidos_sui_mp_up()) {
        return -1;
    }
    if (g_sui_sess.busy || g_sui_look.busy) {
        return EIDOS_SUI_MP_BUSY;
    }
    return g_sui_mp_view == MP_VIEW_JOIN ? EIDOS_SUI_MP_JOIN
         : g_sui_mp_view == MP_VIEW_HOST ? EIDOS_SUI_MP_HOST
         : g_sui_mp_view == MP_VIEW_MODE ? EIDOS_SUI_MP_MODE
         : g_sui_mp_view == MP_VIEW_WORLD ? EIDOS_SUI_MP_WORLD
         : g_sui_mp_view == MP_VIEW_ROOM ? EIDOS_SUI_MP_ROOM
         : g_sui_mp_view == MP_VIEW_RESTORE ? EIDOS_SUI_MP_RESTORE : EIDOS_SUI_MP_CHOOSE;
}

const char *eidos_sui_mp_restore_said(void)
{
    return g_sui_restore_said;
}

/* The mods' ways to play, in the order the Choose view lists them. */
static int mode_at_flat(int k, u32 *mod, u32 *mode)
{
    u32 i, m;

    for (i = 0; i < bw_mod_menu_count(); i++) {
        if (!bw_mod_menu_enabled_at(i) || !bw_mod_menu_present_at(i) || bw_mod_menu_unavailable_at(i)) {
            continue;
        }
        for (m = 0; m < bw_mod_menu_mode_count(i); m++) {
            if (bw_mod_menu_mode_in(i, m) >= 0) {
                continue;               /* a type on another mode's card */
            }
            if (k-- == 0) {
                *mod = i;
                *mode = m;
                return 1;
            }
        }
    }
    return 0;
}

int eidos_sui_mp_modes(void)
{
    u32 a, b;
    int k = 0;

    while (mode_at_flat(k, &a, &b)) {
        k++;
    }
    return k;
}

int eidos_sui_mp_mode_info(int k, const char **id, const char **title, const char **line)
{
    u32 mod, mode;

    if (k < 0) {
        /* the mode the Mode view shows */
        if (g_sui_mode_mod < 0) {
            return -1;
        }
        mod = (u32)g_sui_mode_mod;
        mode = (u32)g_sui_mode_k;
    } else if (!mode_at_flat(k, &mod, &mode)) {
        return -1;
    }
    if (id != NULL) *id = bw_mod_menu_mode_id(mod, mode);
    if (title != NULL) *title = bw_mod_menu_mode_title(mod, mode);
    if (line != NULL) *line = bw_mod_menu_mode_line(mod, mode);
    return bw_mod_menu_mode_off(mod, mode);
}

const char *eidos_sui_mp_mode_owner(void)
{
    return g_sui_mode_mod >= 0 ? bw_mod_menu_name_at((u32)g_sui_mode_mod) : "";
}

int eidos_sui_lobby_question(const char **ask, const char **help, const char *answer[2])
{
    const QuestionText *q = &k_sui_questions[g_sui_q.asking];

    if (!sui_question_up()) {
        return -1;
    }
    *ask = ui_tr(q->label);
    *help = ui_tr(q->help);
    answer[0] = ui_tr(q->yes);
    answer[1] = ui_tr(q->no);
    return g_sui_q.answer ? 0 : 1;
}

int eidos_sui_mp_rows(void)
{
    return eidos_sui_mp_up() ? g_sui.nrows : 0;
}

int eidos_sui_mp_row(int i, char *label, int nl, char *value, int nv)
{
    int keep = g_sui.scroll, asking = g_sui_q.asking, kind = EIDOS_SUI_MP_ROW_ACTION;
    const Row *r;

    if (nl > 0) label[0] = '\0';
    if (nv > 0) value[0] = '\0';
    if (!eidos_sui_mp_up() || i < 0 || i >= g_sui.nrows) {
        return -1;
    }
    /* the row's text as the list shows it, wherever the list scrolls, and
     * under a question too */
    g_sui_q.asking = QUESTION_NONE;
    g_sui.scroll = i;
    eidos_sui_row_text(1, label, nl, value, nv);
    g_sui.scroll = keep;
    g_sui_q.asking = asking;
    r = &g_sui.rows[i];
    if (r->type == ROW_MOD_OPTION) {
        int k2 = bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2);

        kind = k2 == BW_MOD_SETTING_TEXT || k2 == BW_MOD_SETTING_SECRET ? EIDOS_SUI_MP_ROW_TEXT
               : k2 == BW_MOD_SETTING_BUTTON ? EIDOS_SUI_MP_ROW_START
               : k2 == BW_MOD_SETTING_SHOW ? EIDOS_SUI_MP_ROW_INFO : EIDOS_SUI_MP_ROW_VALUE;
    } else if (r->type == ROW_MP_MODE_TYPE) {
        kind = EIDOS_SUI_MP_ROW_VALUE;
    } else if (r->type == ROW_MP_MODE_START || r->type == ROW_MP_WORLD_JOIN || r->type == ROW_MP_ROOM_JOIN) {
        kind = EIDOS_SUI_MP_ROW_START;
    } else if (r->type == ROW_MP_WORLD_LINE || r->type == ROW_MP_ROOM_LINE) {
        kind = EIDOS_SUI_MP_ROW_INFO;
    } else if (r->type == ROW_MP_ROOM_SLOT || r->type == ROW_MP_ROOM_PASS) {
        kind = EIDOS_SUI_MP_ROW_TEXT;
    }
    return kind;
}

int eidos_sui_mp_row_extra(int i, const char **heading, const char **help, int *ok)
{
    static const char *const k_start_help[3] = {
        "Uses a free save slot, listed under Your games, and "
        "your other saves stay as they are.",
        "Makes the world on the relay and starts your game in it. Its code shows in your game: send it to "
        "your friends, who type it in the Join box.",
        "Saves your options as a file for the Archipelago room's host. The host also needs the "
        "arkhipelagos.apworld file from the mod's releases.",
    };
    const Row *r;

    if (heading != NULL) *heading = "";
    if (help != NULL) *help = "";
    if (ok != NULL) *ok = 1;
    if (!eidos_sui_mp_up() || i < 0 || i >= g_sui.nrows) {
        return -1;
    }
    r = &g_sui.rows[i];
    if (r->type == ROW_MOD_OPTION) {
        if (heading != NULL) *heading = bw_mod_menu_option_heading((u32)r->arg, (u32)r->arg2);
        if (help != NULL) *help = bw_mod_menu_option_help((u32)r->arg, (u32)r->arg2);
    } else if (r->type == ROW_MP_MODE_TYPE) {
        if (help != NULL) *help = "Left/Right switches the mode. The rows below "
                                  "and the text above change with it.";
    } else if (r->type == ROW_MP_MODE_START) {
        int k = bw_mod_menu_mode_export((u32)g_sui_mode_mod, (u32)g_sui_mode_k) != NULL ? 2
                : bw_mod_menu_mode_joins((u32)g_sui_mode_mod, (u32)g_sui_mode_k) ? 1 : 0;

        if (help != NULL) *help = k_start_help[k];
        if (ok != NULL) *ok = !bw_mod_menu_mode_off((u32)g_sui_mode_mod, (u32)g_sui_mode_k);
    } else if (r->type == ROW_MP_WORLD_JOIN) {
        if (help != NULL) *help = "Starts your game in this world, in a free save slot. It is listed under Your "
                                  "games. The host sets the rules.";
        if (ok != NULL) *ok = g_sui_look.can_join;
    } else if (r->type == ROW_MP_ROOM_SLOT) {
        if (help != NULL) *help = "The slot name in the room's game, as in the options file you sent its host.";
    } else if (r->type == ROW_MP_ROOM_PASS) {
        if (help != NULL) *help = "The room's password, if its host set one. Leave it empty if not.";
    } else if (r->type == ROW_MP_ROOM_JOIN) {
        if (help != NULL) *help = "Starts your game in the room, in a free save slot. It is listed under Your "
                                  "games and links to the room each time you play it.";
    }
    if (help != NULL && r->type != ROW_MOD_OPTION) {
        *help = ui_tr(*help);           /* the port's own help, not a mod's */
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Your games: the co-op games this player hosts, and the saves the     */
/* Multiplayer screen's cards made (sdk/save_games.h)                   */
/* ------------------------------------------------------------------ */

/* The list, read from the disk at most twice a second (the hub draws it
 * every frame): the cards' saves first, newest first, then the co-op
 * games the host kept. */
static EidosSuiGame *g_gl;     /* grown to hold them all */
static int g_gl_cap;
int g_sui_gl_n = -1;   /* (declared above) */
static unsigned g_gl_tick;

static void games_read(void)
{
    static char (*kept)[BW_MP_GAME_NAME_MAX];
    int nk, ng, i;

    if (g_sui_gl_n >= 0 && g_sui_mp_tick - g_gl_tick < 30u) {
        return;
    }
    g_gl_tick = g_sui_mp_tick;
    g_sui_gl_n = 0;
    ng = bw_games_count();
    nk = sui_read_mp_games(&kept);
    if (ng + nk > g_gl_cap) {
        EidosSuiGame *grown = (EidosSuiGame *)realloc(g_gl, (size_t)(ng + nk) * sizeof *grown);

        if (grown == NULL) {
            return;
        }
        g_gl = grown;
        g_gl_cap = ng + nk;
    }
    for (i = 0; i < ng; i++) {
        EidosSuiGame *out = &g_gl[g_sui_gl_n];
        BwGame g_sui;
        u32 mod, mode;
        int found = 0;

        if (bw_games_at(i, &g_sui) != 0) {
            break;
        }
        memset(out, 0, sizeof *out);
        out->kind = g_sui.kind == BW_GAME_WORLD ? EIDOS_SUI_GAME_WORLD : g_sui.kind == BW_GAME_ROOM ? EIDOS_SUI_GAME_ROOM
                    : EIDOS_SUI_GAME_SOLO;
        out->host = g_sui.role == BW_GAME_HOST;
        out->slot = g_sui.slot;
        put(out->code, (int)sizeof out->code, g_sui.code);
        if (bw_mod_menu_find_mode(g_sui.mode, &mod, &mode)) {
            put(out->title, (int)sizeof out->title, bw_mod_menu_mode_title(mod, mode));
            put(out->owner, (int)sizeof out->owner, bw_mod_menu_name_at(mod));
            found = bw_mod_menu_enabled_at(mod) && bw_mod_menu_present_at(mod) && !bw_mod_menu_unavailable_at(mod);
        } else {
            put(out->title, (int)sizeof out->title, g_sui.mode);
            put(out->owner, (int)sizeof out->owner, g_sui.ns);
        }
        /* a save of a mod that is off cannot go on: said, not hidden */
        out->ok = found;
        g_sui_gl_n++;
    }
    for (i = 0; i < nk; i++) {
        EidosSuiGame *out = &g_gl[g_sui_gl_n++];

        memset(out, 0, sizeof *out);
        out->kind = EIDOS_SUI_GAME_COOP;
        out->host = 1;
        out->ok = 1;
        out->kept = i;
        put(out->title, (int)sizeof out->title, kept[i]);
    }
}

int eidos_sui_code_from_text(const char *text, char *out, int n)
{
    static const char link[] = "eidos://join/";
    static const char letters[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
    char code[8];
    int len = 0, digits = 0, i;

    if (out == NULL || n <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (text == NULL) {
        return 0;
    }
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') {
        text++;
    }
    for (i = 0; link[i] != '\0'; i++) {
        char ch = text[i];

        if (ch >= 'A' && ch <= 'Z') {
            ch = (char)(ch - 'A' + 'a');
        }
        if (ch != link[i]) {
            break;
        }
    }
    if (link[i] == '\0') {
        text += i;
    }
    for (; *text != '\0' && *text != ' ' && *text != '\t' && *text != '\r' && *text != '\n'; text++) {
        char ch = *text;

        if (len >= 6) {
            return 0;                   /* longer than any code */
        }
        if (ch >= 'a' && ch <= 'z') {
            ch = (char)(ch - 'a' + 'A');
        }
        digits += ch >= '0' && ch <= '9';
        code[len++] = ch;
    }
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n') {
        text++;
    }
    if (*text != '\0') {
        return 0;                       /* more words after it */
    }
    code[len] = '\0';
    if (len == 6) {
        for (i = 0; i < 6; i++) {
            if (strchr(letters, code[i]) == NULL) {
                return 0;
            }
        }
    } else if (len < 2 || len > 5 || digits != len) {
        return 0;                       /* not a room's port either */
    }
    if (len + 1 > n) {
        return 0;
    }
    memcpy(out, code, (size_t)len + 1);
    return 1;
}

int eidos_sui_mp_games(void)
{
    games_read();
    return g_sui_gl_n;
}

int eidos_sui_mp_game(int i, EidosSuiGame *out)
{
    games_read();
    if (out == NULL || i < 0 || i >= g_sui_gl_n) {
        return -1;
    }
    *out = g_gl[i];
    return 0;
}

/* A row of the whole list asked for by a view that lays the rows out itself
 * (eidos_sui_mp_row_act), done at the screen's next step on that row: the
 * list's own scrolling and its grey bar never come into it. */
int g_sui_req_abs = -1, g_sui_req_abs_zone;

void eidos_sui_mp_row_act(int i, int zone)
{
    if (!eidos_sui_mp_up() || sui_question_up() || g_sui.editing || i < 0 || i >= g_sui.nrows) {
        return;
    }
    if (getenv("EIDOS_MP_UI_LOG") != NULL) {
        fprintf(stderr, "eidos: mp ui: row %d (type %d) zone %d\n", i, g_sui.rows[i].type, zone);
    }
    g_sui_req_abs = i;
    g_sui_req_abs_zone = zone;
}

/* Run from eidos_sui_input: the row a view asked for, as A (or left and
 * right on a value) does it there. */
int sui_mp_take_row(void)
{
    int i = g_sui_req_abs, zone = g_sui_req_abs_zone;
    const Row *r;

    g_sui_req_abs = -1;
    if (i < 0 || i >= g_sui.nrows) {
        return 0;
    }
    g_sui.cursor = i;
    sui_clamp_scroll();
    r = &g_sui.rows[i];
    if (r->type == ROW_MOD_OPTION) {
        int k2 = bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2);

        if (k2 == BW_MOD_SETTING_TEXT || k2 == BW_MOD_SETTING_SECRET) {
            return sui_mod_text_edit(r->arg, r->arg2);
        }
        if (k2 == BW_MOD_SETTING_BUTTON) {
            return mod_button(r->arg, r->arg2);
        }
        if (k2 == BW_MOD_SETTING_SHOW) {
            return EIDOS_SUI_REDRAW;
        }
        return sui_change_mod_option(r->arg, r->arg2, zone == EIDOS_SUI_ZONE_DEC ? -1 : 1)
               ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT : EIDOS_SUI_REDRAW;
    }
    if (r->type == ROW_MP_MODE_TYPE) {
        return sui_mode_type_step(zone == EIDOS_SUI_ZONE_DEC ? -1 : 1) ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT
                                                                  : EIDOS_SUI_REDRAW;
    }
    return sui_session_action(r->type);
}

static int mp_action_row(int action, int arg)
{
    static const int types[] = {
        ROW_NET_NAME, ROW_SESSION_HOST, ROW_SESSION_JOIN, ROW_MP_GAME,
        ROW_MP_NEW_GAME, ROW_MP_START, ROW_SESSION_LEAVE, ROW_SESSION_CODE,
        -1, ROW_MP_MODE, ROW_MP_MODE_START,
        -1, -1, -1,                         /* (the hub's own: CONTINUE, COOP_NEW, PASTE) */
        ROW_MP_RESTORE, ROW_MP_RESTORE_GAME
    };
    int i, k = 0;

    if (action < 0 || action >= (int)(sizeof types / sizeof types[0]) || types[action] < 0) {
        return -1;
    }
    if (types[action] == ROW_MP_MODE) {
        /* the arg-th mode row */
        for (i = 0; i < g_sui.nrows; i++) {
            if (g_sui.rows[i].type == ROW_MP_MODE && k++ == arg) {
                return i;
            }
        }
        return -1;
    }
    for (i = 0; i < g_sui.nrows; i++) {
        if (g_sui.rows[i].type == types[action]
            && ((types[action] != ROW_MP_GAME && types[action] != ROW_MP_RESTORE_GAME) || g_sui.rows[i].arg == arg)) {
            return i;
        }
    }
    return -1;
}

int eidos_sui_mp_can(int action, int arg)
{
    return eidos_sui_mp_up() && mp_action_row(action, arg) >= 0;
}

int eidos_sui_mp_act(int action, int arg)
{
    int i;

    if (!eidos_sui_mp_up() || sui_question_up() || g_sui.editing) {
        return 0;
    }
    if (action == EIDOS_SUI_MP_ACT_HOST_KEPT) {
        /* a game the host kept: the Host view's own row for it */
        if (g_sui_mp_view != MP_VIEW_CHOOSE || mp_in_game() || g_sui_sess.busy) {
            return 0;
        }
        g_sui_req_host_game = arg;
        return 1;
    }
    if (action == EIDOS_SUI_MP_ACT_RESTORE && g_sui_mp_view == MP_VIEW_CHOOSE) {
        /* the hub's Restore card, done at the screen's next step */
        if (mp_in_game() || g_sui_sess.busy || g_sui_look.busy) {
            return 0;
        }
        g_sui_req_restore = 1;
        return 1;
    }
    if (action == EIDOS_SUI_MP_ACT_CONTINUE || action == EIDOS_SUI_MP_ACT_COOP_NEW ||
        action == EIDOS_SUI_MP_ACT_PASTE) {
        /* from the hub only, done at the screen's next step */
        if (g_sui_mp_view != MP_VIEW_CHOOSE || mp_in_game() || g_sui_sess.busy || g_sui_look.busy) {
            return 0;
        }
        if (action == EIDOS_SUI_MP_ACT_PASTE && !eidos_settings_has_clipboard()) {
            return 0;
        }
        if (action == EIDOS_SUI_MP_ACT_COOP_NEW) {
            g_sui_req_coop_new = 1;
        } else if (action == EIDOS_SUI_MP_ACT_PASTE) {
            g_sui_req_paste = 1;
        } else {
            g_sui_req_continue = arg;
        }
        return 1;
    }
    if (action == EIDOS_SUI_MP_ACT_COPY) {
        /* as A on the code's row: the code onto the clipboard */
        if (!eidos_settings_has_clipboard() || mp_action_row(action, arg) < 0) {
            return 0;
        }
        g_sui_copied = eidos_settings_clipboard_set(eidos_settings_session_code()) == 0;
        return g_sui_copied;
    }
    i = mp_action_row(action, arg);
    if (getenv("EIDOS_MP_UI_LOG") != NULL) {
        fprintf(stderr, "eidos: mp ui: act %d arg %d -> row %d of %d (scroll %d, view %d)\n", action, arg, i,
                g_sui.nrows, g_sui.scroll, g_sui_mp_view);
    }
    if (i < 0) {
        return 0;
    }
    if (i < g_sui.scroll) {
        g_sui.scroll = i;
    }
    eidos_sui_request_touch(i - g_sui.scroll + 1, 0);
    return 1;
}

/* Run from eidos_sui_input: a kept game asked for from the hub is hosted
 * as the Host view's row for it hosts it. */
int sui_mp_take_host_game(void)
{
    int want = g_sui_req_host_game, i;

    g_sui_req_host_game = -1;
    if (want < 0 || sui_session_action(ROW_SESSION_HOST) == 0) {
        return 0;
    }
    for (i = 0; i < g_sui.nrows; i++) {
        if (g_sui.rows[i].type == ROW_MP_GAME && g_sui.rows[i].arg == want) {
            g_sui.cursor = i;
            return sui_session_action(ROW_MP_GAME);
        }
    }
    return EIDOS_SUI_REDRAW;
}

int eidos_sui_mp_status(char *out, int n)
{
    int i;
    char value[8];

    if (n > 0) {
        out[0] = '\0';
    }
    if (!eidos_sui_mp_up()) {
        return 0;
    }
    if (g_sui_mp_view == MP_VIEW_CHOOSE && !g_sui_look.busy && g_sui_look.said[0] != '\0' && !mp_in_game()) {
        put(out, n, ui_tr(g_sui_look.said));    /* a typed code names nothing */
        return 1;
    }
    for (i = 0; i < g_sui.nrows; i++) {
        if (g_sui.rows[i].type == ROW_MP_STATUS) {
            if (i < g_sui.scroll) {
                return 0;
            }
            eidos_sui_row_text(i - g_sui.scroll + 1, out, n, value, (int)sizeof value);
            return out[0] != '\0';
        }
    }
    return 0;
}
