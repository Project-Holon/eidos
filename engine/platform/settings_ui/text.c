/*
 * engine/platform/settings_ui/text.c -- the rows as text: what the drawing side reads.
 */

#include "sui.h"
#include "mod_check.h"
#include "mod_loader.h"

/*
 * The port's own network settings (engine/platform/settings.c): the
 * relay's address, the relay's port, the control's port and the player's
 * name.  They are declared here because settings.h does not carry them
 * yet: the header is not this wave's file.  The screen shows them and the
 * player changes them there; the boot hands them to the network service
 * at the port's start-up (sdk/mod_net.h).
 */
extern const char *eidos_settings_net_relay(void);
extern const char *eidos_settings_net_name(void);

/* ------------------------------------------------------------------ */

int eidos_sui_row_count(void)
{
    int n;

    if (sui_question_up()) {
        return 3;               /* the header, the question, the grey bar */
    }
    n = g_sui.nrows - g_sui.scroll;
    if (n > visible_rows()) {
        n = visible_rows();
    }
    /* the header, the visible rows, and the grey bar inside a section */
    return 1 + n + (has_back() ? 1 : 0);
}

const char *eidos_sui_tab_name(int i)
{
    if (i < 0 || i >= sui_strip_count()) {
        return "";
    }
    return sui_tab_title(strip_tab(i));
}

const char *eidos_sui_tab_owner(int i)
{
    int k = i - strip_fixed();

    if (g_sui_mp_only || in_game() || i < strip_fixed() || k >= g_sui_modtab_n) {
        return NULL;
    }
    return bw_mod_menu_name_at((u32)g_sui_modtab[k].mod);
}

int eidos_sui_row_heading(int row)
{
    if (sui_question_up() || row < 1 || (has_back() && row == eidos_sui_row_count() - 1)) {
        return 0;
    }
    return sui_row_is_heading(g_sui.scroll + row - 1);
}

int eidos_sui_scroll(int *first, int *shown, int *total)
{
    if (first != NULL) {
        *first = sui_question_up() ? 0 : g_sui.scroll;
    }
    if (shown != NULL) {
        *shown = visible_rows();
    }
    if (total != NULL) {
        *total = sui_question_up() ? 1 : g_sui.nrows;
    }
    return 0;
}

int eidos_sui_has_back(void)
{
    return sui_question_up() || has_back();
}

int eidos_sui_cursor_row(void)
{
    if (sui_question_up()) {
        return 1;               /* the question's own row */
    }
    if (sui_on_back()) {
        return eidos_sui_row_count() - 1;
    }
    return 1 + g_sui.cursor - g_sui.scroll;
}

/* 1 when left and right change the row's value (an option row). */
/* A pad control (EIDOS_PADBIND_*) as its icon's number: SDL's button order,
 * then the triggers and the left stick's four directions (padglyph.h). */
static int pad_icon(int kind, int index)
{
    if (kind == EIDOS_PADBIND_BUTTON) {
        return index >= 0 && index <= 14 ? index : -1;
    }
    switch (index) {
    case 4:  return kind == EIDOS_PADBIND_AXIS_POS ? 15 : -1;     /* LT */
    case 5:  return kind == EIDOS_PADBIND_AXIS_POS ? 16 : -1;     /* RT */
    case 1:  return kind == EIDOS_PADBIND_AXIS_NEG ? 17 : 18;     /* stick up, down */
    case 0:  return kind == EIDOS_PADBIND_AXIS_NEG ? 19 : 20;     /* stick left, right */
    default: return -1;
    }
}

int eidos_sui_row_pad(int row, char *key, int nk)
{
    const Row *r;
    int slot, kind, index;

    if (key != NULL && nk > 0) {
        key[0] = '\0';
    }
    if (row < 1 || g_sui.scroll + row - 1 >= g_sui.nrows) {
        return -1;
    }
    r = &g_sui.rows[g_sui.scroll + row - 1];
    if (r->type != ROW_BIND || g_sui.capturing == r->arg + 1) {
        return -1;
    }
    for (slot = 0; slot < EIDOS_BIND_SLOTS; slot++) {
        int sc = eidos_settings_get_key(r->arg, slot);

        if (sc != 0 && key != NULL && nk > 0) {
            eidos_scancode_name(sc, key, (size_t)nk);
            break;
        }
    }
    for (slot = 0; slot < EIDOS_BIND_SLOTS; slot++) {
        if (eidos_settings_get_pad(r->arg, slot, &kind, &index) == 0 && kind >= 0) {
            return pad_icon(kind, index);
        }
    }
    return -1;
}

int eidos_sui_row_adjustable(int row)
{
    const Row *r;

    if (row < 1 || (has_back() && row == eidos_sui_row_count() - 1)
        || g_sui.scroll + row - 1 >= g_sui.nrows) {
        return 0;
    }
    r = &g_sui.rows[g_sui.scroll + row - 1];
    switch (r->type) {
    case ROW_MOD_OPTION:
        /* (a text, a password, a button and a mod's line have no value to
         * step: A opens the keyboard or presses it) */
        return bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2) < BW_MOD_SETTING_TEXT;
    case ROW_OPTION:
    case ROW_PANEL:
    case ROW_INJECT_MAX:
    case ROW_NET_RELAY_PORT:
    case ROW_NET_CONTROL_PORT:
        return 1;
    default:
        return 0;
    }
}

int eidos_sui_capturing(void)
{
    return g_sui.capturing;
}

int eidos_sui_tab(void)
{
    /* its place on the strip (eidos_sui_tab_name's index) */
    return g_sui.level == 0 ? -1 : sui_strip_pos(g_sui.tab);
}

int eidos_sui_level(void)
{
    return g_sui.level;
}

int eidos_sui_tab_count(void)
{
    /* the Multiplayer screen has no tabs */
    return g_sui_mp_only ? 0 : sui_strip_count();
}

void sui_option_value_of(int id, int v, char *out, int n)
{
    const EidosOption *o = eidos_settings_option(id);

    if (v >= 0 && v <= 2 && sui_game_option_text(id, 2 + v, out, n)) {
        return;
    }
    if (o != NULL && o->kind == EIDOS_OPTKIND_CHOICE) {
        const char *name = sui_value_name(id, v);

        if (name != NULL) {
            put(out, n, ui_tr(name));
            return;
        }
    }
    if (o != NULL && o->zero_name != NULL && v == 0) {
        put(out, n, ui_tr(STR_AUTO));
        return;
    }
    {
        /* a choice's name is the interface's word; a number is a number */
        char tmp[64];

        if (o != NULL && o->kind == EIDOS_OPTKIND_CHOICE && o->choices != NULL && v >= o->min && v <= o->max) {
            put(out, n, ui_tr(o->choices[v]));
            return;
        }
        eidos_settings_value_text(id, tmp, sizeof tmp);
        put(out, n, tmp);
    }
}

/* The row and the help line of a mod that is not for the game loaded, by the
 * games it is for (bw_mod_menu_needs_game_at). */
static const char *mod_games_label(int games)
{
    return games == BW_MOD_GAME_BLACK ? "%s (Black only)" : games == BW_MOD_GAME_WHITE ? "%s (White only)"
         : games == BW_MOD_GAME_BW ? "%s (Black and White only)" : games == BW_MOD_GAME_BLACK2 ? "%s (Black 2 only)"
         : games == BW_MOD_GAME_WHITE2 ? "%s (White 2 only)" : games == BW_MOD_GAME_BW2 ? "%s (Black 2 and White 2 only)"
         : "%s (unknown game)";
}

/* The row of a mod that takes files from a game the player does not have. */
static const char *mod_rom_label(int games)
{
    return games == BW_MOD_GAME_BLACK ? "%s (needs Black)" : games == BW_MOD_GAME_WHITE ? "%s (needs White)"
         : games == BW_MOD_GAME_BLACK2 ? "%s (needs Black 2)" : games == BW_MOD_GAME_WHITE2 ? "%s (needs White 2)"
         : games == BW_MOD_GAME_BW ? "%s (needs Black or White)" : "%s (needs Black 2 or White 2)";
}

static const char *mod_games_help(int games)
{
    return games == BW_MOD_GAME_BLACK ? HELP_MOD_FOR_BLACK : games == BW_MOD_GAME_WHITE ? HELP_MOD_FOR_WHITE
         : games == BW_MOD_GAME_BW ? HELP_MOD_FOR_BW : games == BW_MOD_GAME_BLACK2 ? HELP_MOD_FOR_BLACK2
         : games == BW_MOD_GAME_WHITE2 ? HELP_MOD_FOR_WHITE2 : games == BW_MOD_GAME_BW2 ? HELP_MOD_FOR_BW2 : HELP_MOD_FOR_NONE;
}

/* Why a mod does not work in this game, two lines for the player: the files
 * say enough alone, else a sentence for each of the first two reasons. */
static void mod_parts_help(unsigned int parts, const char *l[2])
{
    static const struct { unsigned int bit; const char *say; } k_parts[] = {
        { BW_MOD_PART_CODE, HELP_MOD_CODE_OFF }, { BW_MOD_PART_RULES, HELP_MOD_RULES_OFF },
        { BW_MOD_PART_TABLES, HELP_MOD_TABLES_OFF }, { BW_MOD_PART_WORDS, HELP_MOD_WORDS_OFF },
    };
    unsigned int i, n = 0;

    l[0] = l[1] = "";
    if ((parts & BW_MOD_PART_FILES) != 0u) {
        l[0] = HELP_MOD_FILES_OFF1;
        l[1] = HELP_MOD_FILES_OFF2;
        return;
    }
    for (i = 0; i < sizeof k_parts / sizeof k_parts[0] && n < 2u; i++) {
        if ((parts & k_parts[i].bit) != 0u) {
            l[n++] = k_parts[i].say;
        }
    }
}

/* mod_menu.h: why a mod of the list, or a part of its code, does not run. */
int eidos_settings_mod_note(unsigned int mod, const char *l[2])
{
    if (bw_mod_menu_needs_eidos_at(mod) != NULL) {
        /* (made for a newer eidos) */
        l[0] = HELP_MOD_NEEDS_EIDOS;
        l[1] = HELP_MOD_UPDATE_EIDOS;
        return 1;
    }
    if (bw_mod_menu_needs_game_at(mod) == 0 && bw_mod_menu_needs_rom_at(mod) != 0) {
        /* (made with files of a game the player does not have) */
        l[0] = HELP_MOD_USES_FILES;
        l[1] = HELP_MOD_ADD_ROM;
        return 1;
    }
    if (bw_mod_menu_parts_off_at(mod) != 0u) {
        /* (not all of it works here) */
        mod_parts_help(bw_mod_menu_parts_off_at(mod), l);
        return 1;
    }
    if (bw_mod_menu_unavailable_at(mod)) {
        /* (made for the other game) */
        l[0] = mod_games_help(bw_mod_menu_needs_game_at(mod));
        l[1] = HELP_MOD_NOT_LOADED;
        return 1;
    }
    if (bw_mod_loader_hooks_off(bw_mod_menu_name_at(mod))[0] != '\0') {
        /* (it runs, but some functions it hooks are not in this game: the log names them) */
        l[0] = HELP_MOD_HOOKS_OFF;
        return 1;
    }
    return 0;
}

static void option_value(int id, char *out, int n)
{
    sui_option_value_of(id, eidos_settings_get(id), out, n);
}

static void pad_short(int kind, int index, char *out, int n)
{
    char tmp[48];
    const char *t = sui_pad_short(kind, index);

    if (t == NULL) {
        eidos_pad_control_name(kind, index, tmp, sizeof tmp);
        t = tmp;
    }
    put(out, n, t);
}

/* "Key / Pad": the first key and the first pad control, in short names. */
static void bind_value(int button, char *out, int n)
{
    char key[48], pad[32];
    int slot, kind, index;
    key[0] = '\0';
    pad[0] = '\0';
    for (slot = 0; slot < EIDOS_BIND_SLOTS && key[0] == '\0'; slot++) {
        int sc = eidos_settings_get_key(button, slot);
        if (sc != 0) {
            eidos_scancode_name(sc, key, sizeof key);
        }
    }
    for (slot = 0; slot < EIDOS_BIND_SLOTS; slot++) {
        if (eidos_settings_get_pad(button, slot, &kind, &index) == 0 && kind >= 0) {
            pad_short(kind, index, pad, sizeof pad);
            break;
        }
    }
    if (pad[0] == '\0' && eidos_settings_button(button)->mask == EIDOS_PAD_SPEECH && eidos_settings_speech_trigger()) {
        pad_short(EIDOS_PADBIND_AXIS_POS, 4 /* SDL's left trigger */, pad, sizeof pad);
    }
    if (key[0] == '\0' && pad[0] == '\0') {
        put(out, n, ui_tr(STR_UNBOUND));
    } else if (pad[0] == '\0') {
        put(out, n, key);
    } else if (key[0] == '\0') {
        snprintf(out, (size_t)n, "- / %s", pad);
    } else {
        snprintf(out, (size_t)n, "%s / %s", key, pad);
    }
}

/* A text of the port's own settings: what is not set says so. */
static const char *net_text(const char *s)
{
    return (s != NULL && s[0] != '\0') ? s : ui_tr(STR_NONE);
}

void eidos_sui_row_text(int row, char *label, int nl, char *value, int nv)
{
    const Row *r;
    char buf[96];

    if (nl > 0) { label[0] = '\0'; }
    if (nv > 0) { value[0] = '\0'; }
    if (sui_question_up()) {
        /* The menu's own question: the header, the question and the grey
         * bar. */
        const QuestionText *q = &k_sui_questions[g_sui_q.asking];

        if (row == 0) {
            put(label, nl, ui_tr(q->head ? q->label : STR_Q_TITLE));
        } else if (row == 1) {
            put(label, nl, ui_tr(q->head ? STR_Q_TITLE : q->label));
            put(value, nv, ui_tr(g_sui_q.answer ? q->yes : q->no));
        } else if (row == 2) {
            put(label, nl, ui_tr(STR_Q_CANCEL));
        }
        return;
    }
    if (row == 0) {
        int above = g_sui.scroll > 0;
        int below = g_sui.scroll + visible_rows() < g_sui.nrows;

        (void)above;
        (void)below;
        put(label, nl, sui_tab_title(g_sui.tab));
        return;
    }
    if (has_back() && row == eidos_sui_row_count() - 1) {
        put(label, nl, ui_tr(STR_BACK_L1));
        return;
    }
    if (row < 1 || g_sui.scroll + row - 1 >= g_sui.nrows) {
        return;
    }
    r = &g_sui.rows[g_sui.scroll + row - 1];
    switch (r->type) {
    case ROW_SECTION:
        put(label, nl, sui_tab_title(r->arg));
        break;
    case ROW_OPTION:
        if (!sui_game_option_text(r->arg, 0, label, nl)) {
            put(label, nl, k_sui_option_labels[r->arg] != NULL ? ui_tr(k_sui_option_labels[r->arg]) : "");
        }
        option_value(r->arg, value, nv);
        break;
    case ROW_BIND: {
        const EidosButtonInfo *b = eidos_settings_button(r->arg);
        const char *name = sui_button_short(r->arg) != NULL ? sui_button_short(r->arg) : (b != NULL ? b->label : "");

        /* The four directions are the interface's words ("Haut" in
         * French); the lettered buttons, Start and Select keep the DS's own
         * names (the table's Start and Select are the action words). */
        put(label, nl, r->arg >= BUTTON_FIRST_DIRECTION ? ui_tr(name) : name);      /* (and fast forward, after them) */
        if (g_sui.capturing == r->arg + 1) {
            put(value, nv, ui_tr(STR_PRESS_KEY));
        } else {
            bind_value(r->arg, value, nv);
        }
        break;
    }
    case ROW_PANEL:
        /* The run-status panel and the player's switch. */
        put(label, nl, ui_tr(STR_PANEL));
        put(value, nv, eidos_settings_panel_visible() ? ui_tr(STR_ON) : ui_tr(STR_OFF));
        break;
    case ROW_MOD_SWITCH:
        /* The mod's name and its switch; a mod whose folder is gone says
         * so, and stays off until it is back. */
        if (!bw_mod_menu_present_at((u32)r->arg)) {
            snprintf(buf, sizeof buf, ui_trf("%s (missing)"),
                     bw_mod_menu_name_at((u32)r->arg));
            put(label, nl, buf);
        } else if (bw_mod_menu_needs_eidos_at((u32)r->arg) != NULL) {
            /* A mod made for a newer eidos: the port does not load it.  The
             * row says which eidos it needs, and its switch does nothing. */
            snprintf(buf, sizeof buf, ui_trf("%s (eidos %s or later)"), bw_mod_menu_name_at((u32)r->arg),
                     bw_mod_menu_needs_eidos_at((u32)r->arg));
            put(label, nl, buf);
            put(value, nv, ui_tr(STR_UNAVAILABLE));
            break;
        } else if (bw_mod_menu_needs_game_at((u32)r->arg) == 0 && bw_mod_menu_needs_rom_at((u32)r->arg) != 0) {
            /* A mod made with files of a game the player does not have. */
            snprintf(buf, sizeof buf, ui_trf(mod_rom_label(bw_mod_menu_needs_rom_at((u32)r->arg))),
                     bw_mod_menu_name_at((u32)r->arg));
            put(label, nl, buf);
            put(value, nv, ui_tr(STR_UNAVAILABLE));
            break;
        } else if (bw_mod_menu_parts_off_at((u32)r->arg) != 0u) {
            /* Not all of it works in this game: the port does not load it,
             * and its switch does nothing (what does not work: the help
             * line). */
            put(label, nl, bw_mod_menu_name_at((u32)r->arg));
            put(value, nv, ui_tr(STR_UNAVAILABLE));
            break;
        } else if (bw_mod_menu_unavailable_at((u32)r->arg)) {
            /* A mod made for the other game: the port does not load it.
             * The row says which game it needs, and its switch does
             * nothing. */
            snprintf(buf, sizeof buf, ui_trf(mod_games_label(bw_mod_menu_needs_game_at((u32)r->arg))),
                     bw_mod_menu_name_at((u32)r->arg));
            put(label, nl, buf);
            put(value, nv, ui_tr(STR_UNAVAILABLE));
            break;
        } else {
            put(label, nl, bw_mod_menu_name_at((u32)r->arg));
        }
        put(value, nv, bw_mod_menu_enabled_at((u32)r->arg) ? ui_tr(STR_ON) : ui_tr(STR_OFF));
        break;
    case ROW_MOD_HEADING:
        /* a group's title over its options (indented with them in Mods) */
        snprintf(buf, sizeof buf, g_sui.tab >= TAB_MOD_BASE ? "%s" : "  %s",
                 bw_mod_menu_option_heading((u32)r->arg, (u32)r->arg2));
        put(label, nl, buf);
        put(value, nv, "");
        break;
    case ROW_MOD_OPTION:
        /* The mod's own setting, under the mod's name (in a mode's view
         * there is no name above it). */
        snprintf(buf, sizeof buf, g_sui.tab == TAB_SESSION || g_sui.tab >= TAB_MOD_BASE ? "%s" : "  %s",
                 ui_tr_mod(bw_mod_menu_option_label((u32)r->arg, (u32)r->arg2)));
        put(label, nl, buf);
        bw_mod_menu_option_text((u32)r->arg, (u32)r->arg2, buf, sizeof buf);
        if (bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2) == BW_MOD_SETTING_SECRET) {
            /* a password: a dot a letter (U+2022, engine/ui/assets.c) */
            int j, len = (int)strlen(buf), o2 = 0;

            for (j = 0; j < len && o2 + 4 < (int)sizeof buf; j++) {
                o2 += 3;
            }
            for (j = 0; j < o2; j += 3) {
                buf[j] = '\xE2';
                buf[j + 1] = '\x80';
                buf[j + 2] = '\xA2';
            }
            buf[o2] = '\0';
        }
        put(value, nv, bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2) == BW_MOD_SETTING_SHOW ? ui_tr_mod(buf) : buf);
        break;
    case ROW_MOD_CLEAR:
        put(label, nl, ui_tr(STR_MOD_CLEAR));
        break;
    case ROW_MOD_REVERT:
        put(label, nl, ui_tr(STR_MOD_REVERT));
        break;
    case ROW_MOD_RELOAD:
        put(label, nl, ui_tr(STR_MOD_RELOAD));
        break;
    case ROW_MOD_FOLDER:
        put(label, nl, ui_tr(STR_MOD_FOLDER));
        if (bw_mod_menu_installed_folder(buf, sizeof buf) != 0) {
            buf[0] = '\0';
        }
        put(value, nv, buf);
        break;
    case ROW_MOD_RESTART:
        put(label, nl, ui_tr(STR_MOD_RESTART));
        break;
    case ROW_ORPHAN: {
        const char *name = bw_mod_menu_orphan_at((u32)r->arg);
        put(label, nl, name != NULL ? name : "");
        put(value, nv, ui_tr(STR_ORPHAN));
        break;
    }
    case ROW_NET_RELAY:
        put(label, nl, ui_tr(STR_NET_RELAY));
        put(value, nv, net_text(eidos_settings_net_relay()));
        break;
    case ROW_NET_RELAY_PORT:
        put(label, nl, ui_tr(STR_NET_RPORT));
        if (eidos_settings_net_port_text(0) != NULL) {
            snprintf(buf, sizeof buf, "%s_", eidos_settings_net_port_text(0));
        } else {
            snprintf(buf, sizeof buf, "%d", eidos_settings_net_relay_port());
        }
        put(value, nv, buf);
        break;
    case ROW_NET_CONTROL_PORT:
        put(label, nl, ui_tr(STR_NET_CPORT));
        if (eidos_settings_net_port_text(1) != NULL) {
            snprintf(buf, sizeof buf, "%s_", eidos_settings_net_port_text(1));
        } else {
            snprintf(buf, sizeof buf, "%d", eidos_settings_net_control_port());
        }
        put(value, nv, buf);
        break;
    case ROW_NET_NAME:
        put(label, nl, ui_tr(STR_NET_NAME));
        put(value, nv, eidos_settings_net_name()[0] != '\0'
                       ? eidos_settings_net_name() : ui_tr(STR_MP_DEFAULT_NAME));
        break;
    case ROW_MP_STATUS:
        put(label, nl, r->arg == STATUS_CONNECTING ? ui_tr(STR_MP_CONNECTING) :
                       r->arg == STATUS_WAIT_HOST ? ui_tr(STR_MP_WAIT_HOST) :
                       ui_tr(bw_mp_end_reason()));
        break;
    case ROW_MP_JOIN_GO:
        put(label, nl, ui_tr(STR_SESSION_JOIN));
        sui_session_value(0, value, nv);
        break;
    case ROW_MP_GAME:
        put(label, nl, g_sui_games[r->arg]);
        if (strcmp(g_sui_games[r->arg], bw_mp_game()) == 0) {
            sui_session_value(1, value, nv);
        }
        break;
    case ROW_MP_NEW_GAME:
        put(label, nl, ui_tr(STR_MP_NEW_GAME));
        if (bw_mp_game()[0] == '\0') {
            sui_session_value(1, value, nv);
        }
        break;
    case ROW_MP_RESTORE:
        put(label, nl, ui_tr(STR_MP_RESTORE));
        break;
    case ROW_MP_RESTORE_GAME:
        put(label, nl, g_sui_games[r->arg]);
        break;
    case ROW_MP_MODE:
        put(label, nl, bw_mod_menu_mode_title((u32)r->arg, (u32)r->arg2));
        if (bw_mod_menu_mode_off((u32)r->arg, (u32)r->arg2)) {
            put(value, nv, ui_tr(STR_MP_MODE_OFF));
        }
        break;
    case ROW_MP_MODE_START:
        put(label, nl, bw_mod_menu_mode_export((u32)g_sui_mode_mod, (u32)g_sui_mode_k) != NULL ? ui_tr(STR_MP_MODE_EXPORT)
                       : bw_mod_menu_mode_joins((u32)g_sui_mode_mod, (u32)g_sui_mode_k) ? ui_tr(STR_MP_MODE_MAKE)
                       : ui_tr(STR_MP_MODE_START));
        if (bw_mod_menu_mode_off((u32)g_sui_mode_mod, (u32)g_sui_mode_k)) {
            put(value, nv, ui_tr(STR_MP_MODE_OFF));
        } else if (g_sui_mode_said[0] != '\0') {
            put(value, nv, g_sui_mode_said);
        }
        break;
    case ROW_MP_MODE_TYPE:
        put(label, nl, ui_tr(STR_MP_MODE_TYPE));
        put(value, nv, bw_mod_menu_mode_title((u32)g_sui_mode_mod, (u32)g_sui_mode_k));
        break;
    case ROW_MP_WORLD_LINE:
        if (r->arg >= 0 && r->arg < g_sui_look.nlines) {
            put(label, nl, g_sui_look.line_label[r->arg]);
            put(value, nv, g_sui_look.line_value[r->arg]);
        }
        break;
    case ROW_MP_WORLD_JOIN:
        put(label, nl, ui_tr(STR_MP_WORLD_JOIN));
        put(value, nv, g_sui_look.said);
        break;
    case ROW_MP_ROOM_LINE:
        put(label, nl, ui_tr("Server"));
        snprintf(buf, sizeof buf, "%s:%s", g_sui_room.host, g_sui_room.port);
        put(value, nv, buf);
        break;
    case ROW_MP_ROOM_SLOT:
        put(label, nl, ui_tr("Slot"));
        put(value, nv, g_sui_room.slot);
        break;
    case ROW_MP_ROOM_PASS:
        put(label, nl, ui_tr("Password"));
        put(value, nv, g_sui_room.pass[0] != '\0' ? "*****" : ui_tr("None"));
        break;
    case ROW_MP_ROOM_JOIN:
        put(label, nl, ui_tr(STR_MP_ROOM_JOIN));
        put(value, nv, g_sui_room.said);
        break;
    case ROW_MP_YOUR_GAME: {
        EidosSuiGame gm;

        if (eidos_sui_mp_game(r->arg, &gm) == 0) {
            put(label, nl, gm.title);
            if (!gm.ok) {
                snprintf(buf, sizeof buf, ui_trf("Needs %s"), gm.owner);
            } else {
                snprintf(buf, sizeof buf, "%s%s%s", ui_tr(gm.host ? "Host" : "Joined"), gm.code[0] != '\0' ? " " : "",
                         gm.code);
            }
            put(value, nv, buf);
        }
        break;
    }
    case ROW_INJECT_MAX:
        /* The longest press the injection allows, in frames.  0 is off. */
        put(label, nl, ui_tr(STR_INJECT));
        if (eidos_settings_input_inject_max() == 0) {
            put(value, nv, ui_tr(STR_OFF));
        } else {
            snprintf(buf, sizeof buf, "%d", eidos_settings_input_inject_max());
            put(value, nv, buf);
        }
        break;
    case ROW_SESSION_CODE:
        /* The code in force: the one the relay handed out when the player
         * hosted a session, or the one the player joined a session with.
         * The code the player types is a row of its own. */
        put(label, nl, ui_tr(STR_SESSION_CODE));
        if (g_sui_copied) {
            snprintf(buf, sizeof buf, "%s  %s", net_text(eidos_settings_session_code()),
                     ui_tr(STR_COPIED));
            put(value, nv, buf);
        } else {
            put(value, nv, net_text(eidos_settings_session_code()));
        }
        break;
    case ROW_SESSION_JOINCODE:
        /* The code being typed: the one the player types to join a
         * session.  Hosting a session does not overwrite it. */
        put(label, nl, ui_tr(STR_SESSION_JOINCODE));
        put(value, nv, net_text(eidos_settings_session_join_code()));
        break;
    case ROW_SESSION_HOST:
        put(label, nl, ui_tr(STR_SESSION_HOST));
        sui_session_value(1, value, nv);
        break;
    case ROW_SESSION_JOIN:
        put(label, nl, ui_tr(STR_SESSION_JOIN));
        break;
    case ROW_SESSION_LEAVE:
        put(label, nl, ui_tr(STR_SESSION_LEAVE));
        break;
    case ROW_SESSION_SELF:
        /* This player's own number in the session. */
        put(label, nl, ui_tr(STR_SESSION_SELF));
        snprintf(buf, sizeof buf, "#%u",
                 (unsigned int)bw_port_session_self_peer());
        put(value, nv, buf);
        break;
    case ROW_SESSION_PEER: {
        /* A peer of the session: the name the relay gave it and the number
         * it has. */
        char name[BW_MOD_NET_NAME_MAX + 1];

        name[0] = '\0';
        if (bw_port_session_peer_at((u32)r->arg2, NULL, name,
                                    (u32)sizeof(name)) != 0) {
            name[0] = '\0';
        }
        put(label, nl, name[0] != '\0' ? name : ui_tr(STR_SESSION_PEER));
        snprintf(buf, sizeof buf, "#%u", (unsigned int)(u32)r->arg);
        put(value, nv, buf);
        break;
    }
    case ROW_MP_START: {
        /* The host's Start: ready, or what it waits for. */
        const char *why = bw_mp_start_blocker();
        BwMpState st = bw_mp_state();

        put(label, nl, ui_tr(STR_MP_START));
        if (st == BW_MP_PLAYING || st == BW_MP_GRACE) {
            put(value, nv, ui_tr(STR_MP_RUNNING));
        } else {
            put(value, nv, why[0] != '\0' ? ui_tr(why) : ui_tr(STR_MP_READY));
        }
        break;
    }
    case ROW_MP_PLAYER: {
        /* A player of the lobby: its name, and whether it is here, its
         * game, and whether its multiplayer mods match the host's. */
        BwMpPlayer p;

        memset(&p, 0, sizeof p);
        (void)bw_mp_player_at((u32)r->arg2, &p);
        put(label, nl, p.name[0] != '\0' ? p.name : ui_tr(STR_SESSION_PEER));
        snprintf(buf, sizeof buf, "#%u %s%s", (unsigned int)p.peer,
                 !p.connected ? ui_tr(STR_MP_MISSING) :
                 bw_mp_game_name(p.game)[0] != '\0' ? bw_mp_game_name(p.game) : "...",
                 p.connected && p.game != 0 && !p.mods_ok ? ui_tr(STR_MP_MODS) : "");
        put(value, nv, buf);
        break;
    }
    case ROW_SESSION_REVERT:
        put(label, nl, ui_tr(STR_SESSION_REVERT));
        break;
    case ROW_SESSION_DEFAULTS:
        put(label, nl, ui_tr(STR_DEFAULTS));
        break;
    default:
        put(label, nl, ui_tr(STR_DEFAULTS));
        break;
    }
}

int eidos_sui_row_choices(int row, int *active, char names[3][20])
{
    const Row *r;

    if (sui_question_up()) {
        /* the question's row: its two answers, the one the cursor is on lit (a
         * touch screen answers by tapping one) */
        if (row != 1) {
            return 0;
        }
        put(names[0], 20, ui_tr(k_sui_questions[g_sui_q.asking].yes));
        put(names[1], 20, ui_tr(k_sui_questions[g_sui_q.asking].no));
        *active = g_sui_q.answer ? 0 : 1;
        return 2;
    }
    const EidosOption *o;
    int i, count;

    if (sui_question_up()) {
        /* The menu's own question carries its answer as the row's value:
         * the drawing paths differ in what they show of a row. */
        return 0;
    }
    if (row < 1 || (has_back() && row == eidos_sui_row_count() - 1)
        || g_sui.scroll + row - 1 >= g_sui.nrows) {
        return 0;
    }
    r = &g_sui.rows[g_sui.scroll + row - 1];
    if (r->type == ROW_PANEL) {
        /* The panel's switch: two choices, off and on. */
        put(names[0], 20, ui_tr(STR_OFF));
        put(names[1], 20, ui_tr(STR_ON));
        if (active != NULL) {
            *active = eidos_settings_panel_visible() ? 1 : 0;
        }
        return 2;
    }
    if (r->type == ROW_MOD_OPTION && bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2) == BW_MOD_SETTING_BOOL) {
        /* A mod's on/off option: the two choices, as the port's own and the
         * mod's switch have them (not "on" between arrows) */
        put(names[0], 20, ui_tr(STR_OFF));
        put(names[1], 20, ui_tr(STR_ON));
        if (active != NULL) {
            *active = bw_mod_menu_option_value((u32)r->arg, (u32)r->arg2) ? 1 : 0;
        }
        return 2;
    }
    if (r->type == ROW_MOD_SWITCH) {
        /* The mod's switch: two choices, off and on.  A mod made for the
         * other game has none: its row says "Unavailable". */
        if (bw_mod_menu_unavailable_at((u32)r->arg)) {
            return 0;
        }
        put(names[0], 20, ui_tr(STR_OFF));
        put(names[1], 20, ui_tr(STR_ON));
        if (active != NULL) {
            *active = bw_mod_menu_enabled_at((u32)r->arg) && !bw_mod_menu_unavailable_at((u32)r->arg) ? 1 : 0;
        }
        return 2;
    }
    if (r->type != ROW_OPTION) {
        return 0;
    }
    o = eidos_settings_option(r->arg);
    if (o == NULL || o->kind != EIDOS_OPTKIND_CHOICE) {
        return 0;
    }
    count = o->max - o->min + 1;
    if (count < 2 || count > 3) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        const char *name = sui_choice_name(r->arg, o->min + i);

        if (name != NULL) {
            put(names[i], 20, ui_tr(name));
        } else {
            sui_option_value_of(r->arg, o->min + i, names[i], 20);
        }
    }
    if (active != NULL) {
        *active = eidos_settings_get(r->arg) - o->min;
    }
    return count;
}

/* ------------------------------------------------------------------ */
/* Help text for the bottom screen */

int eidos_sui_help_count(void)
{
    return 4;
}

void eidos_sui_help_line(int i, char *out, int n)
{
    const char *l[4] = { "", "", "", "" };
    int data = 0;               /* bit i: line i is a mod's or the relay's words */
    const Row *r = (g_sui.nrows > 0 && !sui_on_back()) ? &g_sui.rows[g_sui.cursor] : NULL;
    if (n > 0) {
        out[0] = '\0';
    }
    if (sui_question_up()) {
        /* The menu's own question: what it asks, and how it is answered. */
        l[0] = k_sui_questions[g_sui_q.asking].help;
        l[1] = HELP_Q_CHOOSE2;
        l[2] = HELP_Q_CHOOSE1;
        l[3] = "";
    } else if (g_sui.capturing) {
        l[0] = HELP_CAPTURE1;
        l[1] = HELP_CAPTURE2;
    } else if (g_sui.editing) {
        l[0] = HELP_TEXT_EDIT1;
        l[1] = HELP_TEXT_EDIT2;
    } else if (sui_on_back()) {
        l[0] = g_sui.level == 0 ? HELP_BACK_L0 : HELP_BACK_L1;
        l[2] = g_sui.level == 0 ? HELP_KEYS_L0 : HELP_KEYS_L1;
        l[3] = g_sui.level == 0 ? HELP_KEYS_L0B : HELP_KEYS_L1B;
    } else if (g_sui.level == 0 && r != NULL) {
        static const char *const sec[] = {
            HELP_SECTION_DISPLAY, HELP_SECTION_LAYOUT, HELP_SECTION_CONTROLS,
            HELP_SECTION_SOUND, HELP_SECTION_MODS, HELP_SECTION_NETWORK,
            HELP_SECTION_EXTRAS, HELP_SECTION_SESSION, HELP_SECTION_GAME, HELP_SECTION_ACCESS };
        l[0] = r->arg >= TAB_MOD_BASE ? HELP_SECTION_MOD_TAB : sec[r->arg];
        l[2] = HELP_KEYS_L0;
        l[3] = HELP_KEYS_L0B;
    } else if (r != NULL) {
        switch (r->type) {
        case ROW_OPTION: {
            static char game_help[2][96];
            char both[192];

            l[0] = k_sui_option_help[r->arg][0] != NULL ? k_sui_option_help[r->arg][0] : "";
            l[1] = k_sui_option_help[r->arg][1] != NULL ? k_sui_option_help[r->arg][1] : "";
            if (sui_game_option_text(r->arg, g_sui.level != 0 && g_sui.tab == g_sui_refused_tab && g_sui.cursor == g_sui_refused_row ? 5 : 1,
                                 both, (int)sizeof both)) {
                /* the game's help message: its own two lines */
                char *cut = strchr(both, '\n');

                if (cut != NULL) {
                    *cut = '\0';
                }
                put(game_help[0], (int)sizeof game_help[0], both);
                put(game_help[1], (int)sizeof game_help[1], cut != NULL ? cut + 1 : "");
                l[0] = game_help[0];
                l[1] = game_help[1];
                data |= 3;      /* (the game's words: not looked up again) */
            }
            break;
        }
        case ROW_BIND:
            l[0] = HELP_BIND1;
            l[1] = HELP_BIND2;
            if (eidos_settings_button(r->arg) != NULL && eidos_settings_button(r->arg)->mask == EIDOS_PAD_SPEECH) {
                l[0] = HELP_SPEECH1;
                l[1] = HELP_SPEECH2;
            }
            break;
        case ROW_PANEL:
            l[0] = HELP_PANEL1;
            l[1] = HELP_PANEL2;
            break;
        case ROW_MOD_SWITCH:
            l[0] = HELP_MOD_SWITCH1;
            l[1] = HELP_MOD_SWITCH2;
            if (eidos_settings_mod_note((u32)r->arg, l) == 2) {
                data = 2;               /* (the functions' names) */
            }
            break;
        case ROW_MOD_OPTION:
            if (g_sui.tab >= TAB_MOD_BASE) {
                /* a mod tab: the mod's own `help` line, split in two where a
                 * word ends nearest its middle */
                static char half[2][160];
                const char *h = bw_mod_menu_option_help((u32)r->arg, (u32)r->arg2);
                int len = h != NULL ? (int)strlen(h) : 0, cut = -1, j;

                for (j = 0; j < len; j++) {
                    if (h[j] == ' ' && (cut < 0 || abs(j - len / 2) < abs(cut - len / 2))) {
                        cut = j;
                    }
                }
                if (len <= 44 || cut < 0) {
                    put(half[0], (int)sizeof half[0], h != NULL ? h : "");
                    half[1][0] = '\0';
                } else {
                    snprintf(half[0], sizeof half[0], "%.*s", cut, h);
                    put(half[1], (int)sizeof half[1], h + cut + 1);
                }
                l[0] = half[0];
                l[1] = half[1];
                data = 3;
                break;
            }
            l[0] = HELP_MOD_OPTION1;
            l[1] = HELP_MOD_OPTION2;
            break;
        case ROW_MOD_CLEAR:
            l[0] = HELP_MOD_CLEAR1;
            l[1] = HELP_MOD_CLEAR2;
            break;
        case ROW_MOD_RELOAD:
            l[0] = HELP_MOD_RELOAD1;
            l[1] = HELP_MOD_RELOAD2;
            break;
        case ROW_MOD_FOLDER:
            l[0] = HELP_MOD_FOLDER1;
            l[1] = HELP_MOD_FOLDER2;
            break;
        case ROW_MOD_REVERT:
            l[0] = HELP_MOD_REVERT1;
            l[1] = HELP_MOD_REVERT2;
            break;
        case ROW_ORPHAN:
            l[0] = HELP_ORPHAN1;
            l[1] = HELP_ORPHAN2;
            break;
        case ROW_NET_RELAY:
            l[0] = HELP_NET_RELAY1;
            l[1] = HELP_NET_RELAY2;
            break;
        case ROW_NET_RELAY_PORT:
            l[0] = HELP_NET_RPORT1;
            l[1] = HELP_NET_RPORT2;
            break;
        case ROW_NET_CONTROL_PORT:
            l[0] = HELP_NET_CPORT1;
            l[1] = HELP_NET_CPORT2;
            break;
        case ROW_NET_NAME:
            l[0] = HELP_NET_NAME1;
            l[1] = HELP_NET_NAME2;
            break;
        case ROW_INJECT_MAX:
            l[0] = HELP_INJECT1;
            l[1] = HELP_INJECT2;
            break;
        case ROW_NET_DEFAULTS:
            l[0] = HELP_NET_DEFAULTS1;
            l[1] = HELP_NET_DEFAULTS2;
            break;
        case ROW_SESSION_CODE:
            l[0] = HELP_SESSION_CODE1;
            l[1] = HELP_SESSION_CODE2;
            break;
        case ROW_SESSION_JOINCODE:
            l[0] = HELP_SESSION_JCODE1;
            l[1] = HELP_SESSION_JCODE2;
            break;
        case ROW_SESSION_HOST:
            l[0] = HELP_SESSION_HOST1;
            l[1] = HELP_SESSION_HOST2;
            break;
        case ROW_SESSION_JOIN:
            l[0] = HELP_SESSION_JOIN1;
            l[1] = HELP_SESSION_JOIN2;
            break;
        case ROW_SESSION_LEAVE:
            l[0] = HELP_SESSION_LEAVE1;
            l[1] = HELP_SESSION_LEAVE2;
            break;
        case ROW_SESSION_SELF:
            l[0] = HELP_SESSION_SELF1;
            l[1] = HELP_SESSION_SELF2;
            break;
        case ROW_SESSION_PEER:
            l[0] = HELP_SESSION_PEER1;
            l[1] = HELP_SESSION_PEER2;
            break;
        case ROW_MP_START:
            l[0] = HELP_MP_START1;
            l[1] = HELP_MP_START2;
            break;
        case ROW_MP_PLAYER:
            l[0] = HELP_MP_PLAYER1;
            l[1] = HELP_MP_PLAYER2;
            break;
        case ROW_MP_GAME:
            l[0] = HELP_MP_GAME1;
            l[1] = HELP_MP_GAME2;
            break;
        case ROW_MP_NEW_GAME:
            l[0] = HELP_MP_NEW1;
            l[1] = HELP_MP_NEW2;
            break;
        case ROW_MP_RESTORE:
            l[0] = HELP_MP_RESTORE1;
            l[1] = HELP_MP_RESTORE2;
            break;
        case ROW_MP_RESTORE_GAME:
            l[0] = HELP_MP_RESTORE_GAME1;
            l[1] = HELP_MP_RESTORE_GAME2;
            break;
        case ROW_SESSION_REVERT:
            l[0] = HELP_SESSION_REVERT1;
            l[1] = HELP_SESSION_REVERT2;
            break;
        case ROW_SESSION_DEFAULTS:
            l[0] = HELP_DEFAULTS1;
            l[1] = HELP_DEFAULTS2;
            break;
        case ROW_MOD_RESTART:
            l[0] = HELP_MOD_RESTART1;
            l[1] = HELP_MOD_RESTART2;
            break;
        default:
            l[0] = HELP_DEFAULTS1;
            l[1] = HELP_DEFAULTS2;
            break;
        }
        l[2] = HELP_KEYS_L1;
        l[3] = HELP_KEYS_L1B;
        /* a refused host or join: the relay's own words */
        if ((r->type == ROW_SESSION_HOST || r->type == ROW_MP_JOIN_GO ||
             r->type == ROW_MP_GAME || r->type == ROW_MP_NEW_GAME) &&
            g_sui_sess.have && g_sui_sess.rc != BW_MOD_NET_OK &&
            bw_mod_net_last_error_text()[0] != '\0') {
            l[1] = bw_mod_net_last_error_text();
            data |= 2;
        }
    }
    if (i >= 0 && i < 4) {
        put(out, n, (data >> i) & 1 ? l[i] : ui_tr(l[i]));
    }
}
