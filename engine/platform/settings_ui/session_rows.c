/*
 * engine/platform/settings_ui/session_rows.c -- the rows of a multiplayer session.
 */

#include "sui.h"

/* The Restore view's word: why the last restore did not happen ("" none). */
char g_sui_restore_said[96];

/* The Archipelago room a typed port names: the server (EIDOS_AP_HOST or
 * archipelago.gg), the slot to join as (the player's name to start with)
 * and the room's password. */
SuiRoomForm g_sui_room;

/* The mode the Mode view shows (sdk/mod_menu.h, "The ways to play a mod
 * offers"), the card it was opened from (its `in=` modes are its types),
 * and what its Start last said (no free save slot, the options file). */
int g_sui_mode_mod = -1;
int g_sui_mode_k = -1;
int g_sui_mode_card = -1;
char g_sui_mode_said[96];

/* A Your games entry to go on with, and a new co-op game to name, asked
 * for from the hub (done at the screen's next step). */
int g_sui_req_continue = -1;
int g_sui_req_coop_new;
int g_sui_req_restore;           /* (the hub's Restore card: its view at the next step) */
int g_sui_req_paste;                /* (hub) join with the clipboard's code, at the next step */
/* The hosting under way was asked for on the hub (a game of Your games):
 * if it fails the player is put back on the hub, with the reason. */
int g_sui_host_from_hub;
unsigned g_sui_mp_tick;

/* The host's games, read when the Host view opens (as many as there are). */
char (*g_sui_games)[BW_MP_GAME_NAME_MAX];
int  g_sui_ngames;

/* The host's games into a list grown to hold them all: how many. */
int sui_read_mp_games(char (**list)[BW_MP_GAME_NAME_MAX])
{
    int n = bw_mp_game_count();
    char (*grown)[BW_MP_GAME_NAME_MAX];

    if (n <= 0) {
        return 0;
    }
    grown = (char (*)[BW_MP_GAME_NAME_MAX])realloc(*list, (size_t)n * BW_MP_GAME_NAME_MAX);
    if (grown == NULL) {
        return 0;
    }
    *list = grown;
    return bw_mp_game_list(grown, n);
}

SuiTextEdit g_sui_kb;
#define STATUS_ENDED      2

int g_sui_mp_view;
int g_sui_copied;           /* the code was just copied */

/*
 * What the screen shows of the port's own session.  The state itself is
 * the port's own (sdk/mod_net.h, "The port's own session"); the screen
 * keeps the last answer, so it can say what happened.
 */
SuiSessionAsk g_sui_sess;

void sui_build_session_rows(void)
{
    u32 peers;
    u32 i;

    if (mp_in_game()) {
        sui_add_row(ROW_SESSION_CODE, 0, 0);
        peers = bw_mp_player_count();
        for (i = 0; i < peers; i++) {
            BwMpPlayer p;

            if (bw_mp_player_at(i, &p) != 0) {
                break;
            }
            sui_add_row(ROW_MP_PLAYER, (int)p.peer, (int)i);
        }
        /* the session's rules: the multiplayer mods' `@lobby` options */
        {
            u32 m, o;

            for (m = 0; m < bw_mod_menu_count(); m++) {
                if (!bw_mod_menu_enabled_at(m)) {
                    continue;
                }
                for (o = 0; o < bw_mod_menu_option_count(m); o++) {
                    if (bw_mod_menu_option_in_lobby(m, o)) {
                        sui_add_row(ROW_MOD_OPTION, (int)m, (int)o);
                    }
                }
            }
        }
        if (bw_mp_is_host()) {
            sui_add_row(ROW_MP_START, 0, 0);
        } else {
            sui_add_row(ROW_MP_STATUS, STATUS_WAIT_HOST, 0);
        }
        sui_add_row(ROW_SESSION_LEAVE, 0, 0);
        return;
    }
    if (bw_mp_state() == BW_MP_ENDED) {
        sui_add_row(ROW_MP_STATUS, STATUS_ENDED, 0);
    }
    if (g_sui_sess.busy) {
        sui_add_row(ROW_MP_STATUS, STATUS_CONNECTING, 0);
        return;
    }
    if (g_sui_mp_view == MP_VIEW_JOIN) {
        sui_add_row(ROW_SESSION_JOINCODE, 0, 0);
        sui_add_row(ROW_MP_JOIN_GO, 0, 0);
        return;
    }
    if (g_sui_mp_view == MP_VIEW_HOST) {
        int i;

        for (i = 0; i < g_sui_ngames; i++) {
            sui_add_row(ROW_MP_GAME, i, 0);
        }
        sui_add_row(ROW_MP_NEW_GAME, 0, 0);
        if (g_sui_ngames > 0) {
            sui_add_row(ROW_MP_RESTORE, 0, 0);
        }
        return;
    }
    if (g_sui_mp_view == MP_VIEW_RESTORE) {
        int i;

        for (i = 0; i < g_sui_ngames; i++) {
            sui_add_row(ROW_MP_RESTORE_GAME, i, 0);
        }
        return;
    }
    if (g_sui_mp_view == MP_VIEW_ROOM) {
        sui_add_row(ROW_MP_ROOM_LINE, 0, 0);
        sui_add_row(ROW_MP_ROOM_SLOT, 0, 0);
        sui_add_row(ROW_MP_ROOM_PASS, 0, 0);
        sui_add_row(ROW_MP_ROOM_JOIN, 0, 0);
        return;
    }
    if (g_sui_mp_view == MP_VIEW_WORLD) {
        int i;

        for (i = 0; i < g_sui_look.nlines; i++) {
            sui_add_row(ROW_MP_WORLD_LINE, i, 0);
        }
        sui_add_row(ROW_MP_WORLD_JOIN, 0, 0);
        return;
    }
    if (g_sui_mp_view == MP_VIEW_MODE) {
        u32 o, k;
        int types = 0;

        /* the card's types first (Multiworld or Archipelago) */
        for (k = 0; k < bw_mod_menu_mode_count((u32)g_sui_mode_mod); k++) {
            types += bw_mod_menu_mode_in((u32)g_sui_mode_mod, k) == g_sui_mode_card;
        }
        if (types > 0) {
            sui_add_row(ROW_MP_MODE_TYPE, g_sui_mode_mod, g_sui_mode_k);
        }
        for (o = 0; o < bw_mod_menu_option_count((u32)g_sui_mode_mod); o++) {
            if (bw_mod_menu_option_in_mode((u32)g_sui_mode_mod, o, (u32)g_sui_mode_k)) {
                sui_add_row(ROW_MOD_OPTION, g_sui_mode_mod, (int)o);
            }
        }
        sui_add_row(ROW_MP_MODE_START, 0, 0);
        return;
    }
    sui_add_row(ROW_NET_NAME, 0, 0);
    sui_add_row(ROW_SESSION_HOST, 0, 0);
    sui_add_row(ROW_SESSION_JOIN, 0, 0);
    /* the ways to play the mods that are on offer (their `mode` lines) */
    {
        u32 i, k;

        for (i = 0; i < bw_mod_menu_count(); i++) {
            if (!bw_mod_menu_enabled_at(i) || !bw_mod_menu_present_at(i) || bw_mod_menu_unavailable_at(i)) {
                continue;
            }
            for (k = 0; k < bw_mod_menu_mode_count(i); k++) {
                if (bw_mod_menu_mode_in(i, k) < 0) {
                    sui_add_row(ROW_MP_MODE, (int)i, (int)k);   /* a card; its types are inside */
                }
            }
        }
    }
    /* Your games: what was started here goes on from here (the one-screen
     * view draws them in a list of its own) */
    {
        int k, n = eidos_sui_mp_games();

        for (k = 0; k < n; k++) {
            sui_add_row(ROW_MP_YOUR_GAME, k, 0);
        }
    }
}
