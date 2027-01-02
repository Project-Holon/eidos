/*
 * engine/platform/settings_ui/change.c -- what a press does on a row.
 */

#include "sui.h"

extern void        eidos_settings_net_relay_text_begin(void);
extern void        eidos_settings_net_name_text_begin(void);

/* The row the game refused a value on (g_sui_refused_tab, g_sui_refused_row; -1 none): its help lines are the game's
 * own message about it for as long as the cursor stays there. */
int g_sui_refused_tab = -1, g_sui_refused_row = -1;

/* An option row takes a value.  1 when it was set. */
int sui_set_option(int id, int value)
{
    int r = eidos_settings_set(id, value);

    g_sui_refused_tab = g_sui_refused_row = -1;
    if (r == EIDOS_SETTINGS_REFUSED) {
        g_sui_refused_tab = g_sui.tab;
        g_sui_refused_row = g_sui.cursor;
    }
    if (r == 0) {
        /* a value other rows hang on (the interface style under the one-screen layout, the weather haze under the
         * real-map backdrop): the list follows at once, the cursor on its row */
        sui_build_rows_keep_cursor();
    }
    return r == 0;
}

/* Left or right on an option row (d = -1 or +1). */
int sui_change_option(int id, int d, int wrap)
{
    const EidosOption *o = eidos_settings_option(id);
    int v, nv;
    if (o == NULL) {
        return 0;
    }
    v = eidos_settings_get(id);
    nv = v + d * (o->step > 0 ? o->step : 1);
    if (nv > o->max) {
        nv = wrap ? o->min : o->max;
    } else if (nv < o->min) {
        nv = wrap ? o->max : o->min;
    }
    if (nv == v) {
        return 0;
    }
    return sui_set_option(id, nv);
}

/*
 * A mod's own setting: a bool turns on and off, a choice steps through
 * its names and wraps around.  The choice is kept beside the mod's saved
 * data at once (sdk/mod_menu.h).
 */
int sui_change_mod_option(int mod, int option, int d)
{
    int kind = bw_mod_menu_option_kind((u32)mod, (u32)option);
    int count = bw_mod_menu_option_choice_count((u32)mod, (u32)option);
    int value = bw_mod_menu_option_value((u32)mod, (u32)option);

    if (kind == BW_MOD_SETTING_TEXT) {
        return 0;                   /* a text is typed (sui_mod_text_edit) */
    }
    if (bw_mod_menu_option_in_lobby((u32)mod, (u32)option) && bw_mod_menu_rules_locked()) {
        return 0;                   /* a joiner plays by the host's rules */
    }
    if (kind == BW_MOD_SETTING_BOOL) {
        value = value != 0 ? 0 : 1;
    } else if (kind == BW_MOD_SETTING_INT) {
        /* A number steps by one and stops at its bounds. */
        int lo = bw_mod_menu_option_min((u32)mod, (u32)option);
        int hi = bw_mod_menu_option_max((u32)mod, (u32)option);

        value += d;
        if (value < lo) {
            value = lo;
        } else if (value > hi) {
            value = hi;
        }
    } else {
        if (count <= 0) {
            return 0;
        }
        value += d;
        if (value < 0) {
            value = count - 1;
        } else if (value >= count) {
            value = 0;
        }
    }
    if (bw_mod_menu_option_set((u32)mod, (u32)option, value) != 0) {
        return 0;
    }
    /* a mode's rows can hang on this answer (an option's `?key=value`) */
    if (g_sui_mp_view == MP_VIEW_MODE) {
        sui_build_rows_keep_cursor();
    }
    return 1;
}

/* A mod's text option: typed on the game's keyboard. */
int sui_mod_text_edit(int mod, int option)
{
    g_sui_kb_mod_next = mod;
    g_sui_kb_opt_next = option;
    return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_MOD_TEXT);
}

/* The player's switch of a mod. */
int sui_toggle_mod(int mod)
{
    int on = bw_mod_menu_enabled_at((u32)mod);

    if (bw_mod_menu_unavailable_at((u32)mod)) {
        return 0;               /* (made for the other game: it cannot be switched on) */
    }
    if (bw_mod_menu_set_enabled((u32)mod, !on) != 0) {
        return 0;
    }
    sui_off_note(bw_mod_menu_root_at((u32)mod), !on);
    sui_modtabs_build();                /* its tabs go (or come back) at once */
    return 1;
}

/* The row of a mod's switch in the list that is built now. */
static int mod_row(u32 mod)
{
    int i;

    for (i = 0; i < g_sui.nrows; i++) {
        if (g_sui.rows[i].type == ROW_MOD_SWITCH && (u32)g_sui.rows[i].arg == mod) {
            return i;
        }
    }
    return -1;
}

/*
 * The player's own order: the order the mods load in is the order the
 * player chose (sdk/mod_menu.h, "The order").  L and R move the mod the
 * cursor is on; the list is built again and the cursor follows the mod.
 */
int sui_move_mod(int mod, int up)
{
    u32 index = (u32)mod;
    int row;

    if (up) {
        if (bw_mod_menu_move_up(index) != 0) {
            return 0;
        }
        index--;
    } else {
        if (bw_mod_menu_move_down(index) != 0) {
            return 0;
        }
        index++;
    }
    sui_build_rows();
    row = mod_row(index);
    if (row >= 0) {
        g_sui.cursor = row;
    }
    sui_clamp_scroll();
    return 1;
}

/* A text row: the name and the code on the game's keyboard, the others on
 * the host keyboard. */
int sui_text_row_action(int type)
{
    if (type == ROW_NET_NAME) {
        return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_NAME);
    }
    if (type == ROW_SESSION_JOINCODE) {
        return EIDOS_SUI_REDRAW | sui_keyboard_open(KB_CODE);
    }
    sui_begin_text_edit(type);
    return EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT;
}

void sui_begin_text_edit(int type)
{
    if (type == ROW_NET_RELAY) {
        eidos_settings_net_relay_text_begin();
    } else if (type == ROW_NET_NAME) {
        eidos_settings_net_name_text_begin();
    } else if (type == ROW_SESSION_JOINCODE) {
        eidos_settings_session_join_code_text_begin();
    } else if (type == ROW_NET_RELAY_PORT || type == ROW_NET_CONTROL_PORT) {
        eidos_settings_net_port_text_begin(type == ROW_NET_CONTROL_PORT);
    } else {
        eidos_settings_session_code_text_begin();
    }
    g_sui.editing = 1;
    eidos_settings_capture_begin();
}
