/*
 * engine/platform/settings_ui/keyboard.c -- the port's keyboard over a text row.
 */

#include "sui.h"

/* engine/ui/core/: the one-screen interface is drawing (then the port's own
 * keyboard takes the texts; the classic layout keeps the game's) */
extern int eidos_ui_enabled(void) __attribute__((weak));
extern const char *eidos_settings_net_name(void);
extern void        eidos_settings_net_set_name(const char *name);

/* The mod option KB_MOD_TEXT opens for (sui_keyboard_open clears g_sui_kb). */
int g_sui_kb_mod_next, g_sui_kb_opt_next;

/* The game's keyboard opens for a text: the frame's result asks for it. */
int sui_keyboard_open(int target)
{
    const char *start = "";

    memset(&g_sui_kb, 0, sizeof g_sui_kb);
    g_sui_kb.target = target;
    g_sui_kb.kind = 4;
    switch (target) {
    case KB_NAME:
        /* a plain text, not the game's player name (kind 0): the game
         * refuses an empty player name, so a player who opened the
         * multiplayer screen could not leave it without typing one; OK on
         * an empty text closes the keyboard and keeps the name as it was */
        g_sui_kb.max = 7;               /* the game's own length for a name */
        start = eidos_settings_net_name();
        break;
    case KB_CODE:
        g_sui_kb.max = 6;               /* the relay's codes */
        start = eidos_settings_session_join_code();
        break;
    case KB_MOD_TEXT: {
        static char now[128];

        g_sui_kb.mod = g_sui_kb_mod_next;
        g_sui_kb.opt = g_sui_kb_opt_next;
        g_sui_kb.max = bw_mod_menu_option_max((u32)g_sui_kb.mod, (u32)g_sui_kb.opt);
        start = bw_mod_menu_option_text((u32)g_sui_kb.mod, (u32)g_sui_kb.opt, now, sizeof now);
        break;
    }
    case KB_AP_SLOT:
        g_sui_kb.max = (int)sizeof g_sui_room.slot - 1;
        start = g_sui_room.slot;
        break;
    case KB_AP_PASS:
        g_sui_kb.max = (int)sizeof g_sui_room.pass - 1;
        start = g_sui_room.pass;
        break;
    default:
        g_sui_kb.max = 10;
        break;
    }
    if (eidos_ui_enabled != NULL && eidos_ui_enabled()) {
        /* the one-screen interface: the port's own keyboard, as long as the
         * text may be (up to EIDOS_PKB_MAX) */
        const char *title = ui_tr("NAME"), *sub = "", *prompt = eidos_sui_keyboard_prompt();
        int flags = 0;

        if (target == KB_MOD_TEXT) {
            const char *head = bw_mod_menu_option_heading((u32)g_sui_kb.mod, (u32)g_sui_kb.opt);
            const char *help = bw_mod_menu_option_help((u32)g_sui_kb.mod, (u32)g_sui_kb.opt);

            title = head != NULL && head[0] != '\0' ? head : sui_tab_title(g_sui.tab);
            sub = bw_mod_menu_option_label((u32)g_sui_kb.mod, (u32)g_sui_kb.opt);
            if (help != NULL && help[0] != '\0') {
                prompt = help;
            }
            if (bw_mod_menu_option_kind((u32)g_sui_kb.mod, (u32)g_sui_kb.opt) == BW_MOD_SETTING_SECRET) {
                flags |= EIDOS_PKB_SECRET;
            }
            if (bw_mod_menu_option_word((u32)g_sui_kb.mod, (u32)g_sui_kb.opt)) {
                flags |= EIDOS_PKB_NO_SPACE;
            }
        } else if (target == KB_AP_PASS) {
            title = ui_tr("ROOM");
            sub = ui_tr("PASSWORD");
            flags |= EIDOS_PKB_SECRET;
        } else if (target == KB_AP_SLOT) {
            title = ui_tr("ROOM");
            sub = ui_tr("SLOT");
            flags |= EIDOS_PKB_NO_SPACE;
        } else if (target == KB_CODE) {
            title = ui_tr("JOIN");
            sub = ui_tr("CODE");
            flags |= EIDOS_PKB_NO_SPACE;
        } else if (target == KB_NEW_GAME) {
            title = ui_tr("NEW GAME");
            sub = ui_tr("NAME");
        } else {
            sub = ui_tr("MULTIPLAYER");
        }
        {
            char t2[32], s2[32];
            int j;

            /* the header's words in capitals, as the game's keyboard has them */
            put(t2, (int)sizeof t2, title);
            put(s2, (int)sizeof s2, sub);
            for (j = 0; t2[j] != '\0'; j++) t2[j] = (char)toupper((unsigned char)t2[j]);
            for (j = 0; s2[j] != '\0'; j++) s2[j] = (char)toupper((unsigned char)s2[j]);
            eidos_pkb_open(t2, s2, prompt, start, g_sui_kb.max, flags);
        }
        return EIDOS_SUI_SFX_SELECT;
    }
    if (g_sui_kb.max > KB_LIMIT) {
        g_sui_kb.max = KB_LIMIT;            /* the game's keyboard: its own limit */
    }
    put(g_sui_kb.text, (int)sizeof g_sui_kb.text, start != NULL ? start : "");
    return EIDOS_SUI_KEYBOARD | EIDOS_SUI_SFX_SELECT;
}

int eidos_sui_keyboard(int *kind, int *max, char *text, int n)
{
    if (g_sui_kb.target == KB_NONE || eidos_pkb() != NULL) {
        /* (none, or the port's own keyboard has it: the game's is not
         * opened under it) */
        return 0;
    }
    *kind = g_sui_kb.kind;
    *max = g_sui_kb.max;
    put(text, n, g_sui_kb.text);
    return g_sui_kb.target;
}

/* The keyboard's question for the port's own texts. */
const char *eidos_sui_keyboard_prompt(void)
{
    switch (g_sui_kb.target) {
    case KB_NAME:     return ui_tr(STR_KB_NAME);
    case KB_CODE:     return ui_tr(STR_KB_CODE);
    case KB_NEW_GAME: return ui_tr(STR_KB_NEW_GAME);
    case KB_MOD_TEXT: return bw_mod_menu_option_label((u32)g_sui_kb.mod, (u32)g_sui_kb.opt);
    case KB_AP_SLOT:  return ui_tr("Slot name?");
    case KB_AP_PASS:  return ui_tr("Room password?");
    default:          return NULL;
    }
}

void eidos_sui_keyboard_done(const char *text, int ok)
{
    int target = g_sui_kb.target;
    char buf[EIDOS_PKB_MAX + 8];
    int i;

    g_sui_kb.target = KB_NONE;
    if (!ok || text == NULL) {
        return;
    }
    put(buf, (int)sizeof buf, text);
    switch (target) {
    case KB_NAME:
        if (buf[0] != '\0') {
            eidos_settings_net_set_name(buf);
            bw_mod_net_set_name(buf);
            bw_mp_rename(buf);
        }
        break;
    case KB_CODE:
        for (i = 0; buf[i] != '\0'; i++) {
            if (buf[i] >= 'a' && buf[i] <= 'z') {
                buf[i] = (char)(buf[i] - 'a' + 'A');
            }
        }
        eidos_settings_session_set_join_code(buf);
        if (buf[0] != '\0') {
            (void)sui_session_action(ROW_MP_JOIN_GO);   /* joins at once */
        }
        break;
    case KB_NEW_GAME:
        if (bw_mp_game_create(buf, NULL, 0) == 0) {
            /* hosted at once (from the hub's card too: not the kept games' list) */
            g_sui_mp_view = MP_VIEW_HOST;
            (void)sui_session_action(ROW_SESSION_HOST);
        }
        break;
    case KB_MOD_TEXT:
        (void)bw_mod_menu_option_set_text((u32)g_sui_kb.mod, (u32)g_sui_kb.opt, buf);
        break;
    case KB_AP_SLOT:
        /* a slot name holds no space (the join line is words) */
        for (i = 0; buf[i] != '\0'; i++) {
            if (buf[i] == ' ') buf[i] = '_';
        }
        if (buf[0] != '\0') {
            put(g_sui_room.slot, (int)sizeof g_sui_room.slot, buf);
        }
        break;
    case KB_AP_PASS:
        for (i = 0; buf[i] != '\0'; i++) {
            if (buf[i] == ' ') buf[i] = '_';
        }
        put(g_sui_room.pass, (int)sizeof g_sui_room.pass, buf);   /* empty: no password */
        break;
    default:
        break;
    }
}
