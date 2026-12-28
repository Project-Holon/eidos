/*
 * games/bw2/nomods.c -- what the settings and the interface ask of the mods and
 * of multiplayer, which this program does not have yet.
 *
 * Every answer is the one Black's program gives with no mod installed, no
 * session; what can fail fails.  docs/bw2.md lists the parts.
 */

#include "discord_ipc.h"
#include "mod_menu.h"
#include "mod_panel_draw.h"
#include "mod_net.h"
#include "mod_title.h"
#include "mod_v6.h"
#include "move_anims.h"
#include "mp.h"
#include "ow_sprites.h"
#include "save_games.h"

#include <stddef.h>

/* discord_ipc.h */
int bw_discord_available(void) { return 0; }

/* save_games.h */
int bw_games_at(int i, BwGame *out) { (void)i; (void)out; return -1; }
int bw_games_count(void) { return 0; }

/* mod_menu.h */
int bw_mod_menu_apply(void) { return 0; }
int bw_mod_menu_clear(u32 index) { (void)index; return -1; }
void bw_mod_menu_clear_secrets(void) { }
u32 bw_mod_menu_count(void) { return 0; }
int bw_mod_menu_enabled_at(u32 index) { (void)index; return 0; }
int bw_mod_menu_find_joining(u32 *index, u32 *mode) { (void)index; (void)mode; return 0; }
int bw_mod_menu_find_mode(const char *id, u32 *index, u32 *mode) { (void)id; (void)index; (void)mode; return 0; }
int bw_mod_menu_find_room(u32 *index, u32 *mode) { (void)index; (void)mode; return 0; }
int bw_mod_menu_installed_folder(char *out, size_t size) { (void)out; (void)size; return -1; }
int bw_mod_menu_manager(void) { return 0; }
int bw_mod_menu_mode_begin(u32 index, u32 mode) { (void)index; (void)mode; return 0; }
int bw_mod_menu_mode_begin_join(u32 index, u32 mode, const char *code)
{
    (void)index; (void)mode; (void)code;
    return 0;
}
u32 bw_mod_menu_mode_count(u32 index) { (void)index; return 0; }
const char *bw_mod_menu_mode_export(u32 index, u32 mode) { (void)index; (void)mode; return ""; }
const char *bw_mod_menu_mode_id(u32 index, u32 mode) { (void)index; (void)mode; return ""; }
int bw_mod_menu_mode_in(u32 index, u32 mode) { (void)index; (void)mode; return 0; }
int bw_mod_menu_mode_joins(u32 index, u32 mode) { (void)index; (void)mode; return 0; }
const char *bw_mod_menu_mode_line(u32 index, u32 mode) { (void)index; (void)mode; return ""; }
int bw_mod_menu_mode_off(u32 index, u32 mode) { (void)index; (void)mode; return 0; }
const char *bw_mod_menu_mode_title(u32 index, u32 mode) { (void)index; (void)mode; return ""; }
int bw_mod_menu_mode_write_yaml(u32 index, u32 mode, const char *name, char version, char *path, u32 size)
{
    (void)index; (void)mode; (void)name; (void)version; (void)path; (void)size;
    return 0;
}
int bw_mod_menu_move_down(u32 index) { (void)index; return 0; }
int bw_mod_menu_move_up(u32 index) { (void)index; return 0; }
const char *bw_mod_menu_name_at(u32 index) { (void)index; return ""; }
const char *bw_mod_menu_namespace_at(u32 index) { (void)index; return ""; }
const char *bw_mod_menu_needs_eidos_at(u32 index) { (void)index; return ""; }
int bw_mod_menu_needs_game_at(u32 index) { (void)index; return 0; }
void bw_mod_menu_open(void) { }
const char *bw_mod_menu_option_choice(u32 index, u32 option, int choice)
{
    (void)index; (void)option; (void)choice;
    return "";
}
int bw_mod_menu_option_choice_count(u32 index, u32 option) { (void)index; (void)option; return 0; }
u32 bw_mod_menu_option_count(u32 index) { (void)index; return 0; }
const char *bw_mod_menu_option_heading(u32 index, u32 option) { (void)index; (void)option; return ""; }
const char *bw_mod_menu_option_help(u32 index, u32 option) { (void)index; (void)option; return ""; }
int bw_mod_menu_option_in_lobby(u32 index, u32 option) { (void)index; (void)option; return 0; }
int bw_mod_menu_option_in_mode(u32 index, u32 option, u32 mode) { (void)index; (void)option; (void)mode; return 0; }
int bw_mod_menu_option_kind(u32 index, u32 option) { (void)index; (void)option; return 0; }
const char *bw_mod_menu_option_label(u32 index, u32 option) { (void)index; (void)option; return ""; }
int bw_mod_menu_option_max(u32 index, u32 option) { (void)index; (void)option; return 0; }
int bw_mod_menu_option_min(u32 index, u32 option) { (void)index; (void)option; return 0; }
int bw_mod_menu_option_set(u32 index, u32 option, int value) { (void)index; (void)option; (void)value; return 0; }
int bw_mod_menu_option_set_text(u32 index, u32 option, const char *text)
{
    (void)index; (void)option; (void)text;
    return 0;
}
int bw_mod_menu_option_shown(u32 index, u32 option) { (void)index; (void)option; return 0; }
int bw_mod_menu_option_tab(u32 index, u32 option) { (void)index; (void)option; return 0; }
const char *bw_mod_menu_option_text(u32 index, u32 option, char *buf, size_t size)
{
    (void)index; (void)option; (void)buf; (void)size;
    return "";
}
int bw_mod_menu_option_value(u32 index, u32 option) { (void)index; (void)option; return 0; }
int bw_mod_menu_option_word(u32 index, u32 option) { (void)index; (void)option; return 0; }
const char *bw_mod_menu_option_yaml(u32 index, u32 option) { (void)index; (void)option; return ""; }
const char *bw_mod_menu_orphan_at(u32 index) { (void)index; return ""; }
u32 bw_mod_menu_orphan_count(void) { return 0; }
int bw_mod_menu_present_at(u32 index) { (void)index; return 0; }
int bw_mod_menu_press(u32 index, u32 option) { (void)index; (void)option; return 0; }
int bw_mod_menu_reload(void) { return -1; }
void bw_mod_menu_revert(void) { }
const char *bw_mod_menu_root_at(u32 index) { (void)index; return ""; }
int bw_mod_menu_rules_locked(void) { return 0; }
void bw_mod_menu_rules_push(void) { }
int bw_mod_menu_running_at(u32 index) { (void)index; return 0; }
int bw_mod_menu_set_enabled(u32 index, int on) { (void)index; (void)on; return -1; }
u32 bw_mod_menu_tab_count(u32 index) { (void)index; return 0; }
const char *bw_mod_menu_tab_title(u32 index, u32 tab) { (void)index; (void)tab; return ""; }
int bw_mod_menu_unavailable_at(u32 index) { (void)index; return 0; }

/* mod_net.h */
const char *bw_mod_net_last_error(void) { return ""; }
const char *bw_mod_net_last_error_text(void) { return ""; }
const char *bw_mod_net_lookup_json(void) { return ""; }
int bw_mod_net_lookup_kind(void) { return 0; }
int bw_mod_net_lookup_poll(void) { return -1; }
int bw_mod_net_lookup_start(const char *code) { (void)code; return -1; }
void bw_mod_net_lookup_stop(void) { }
void bw_mod_net_on_session(BwSessionHandler fn) { (void)fn; }
int bw_mod_net_peer_name(u32 peer, char *out, u32 out_size) { (void)peer; (void)out; (void)out_size; return -1; }
u32 bw_mod_net_self_peer(void) { return 0; }
int bw_mod_net_session_active(void) { return 0; }
int bw_mod_net_session_host(char *code_out, u32 size) { (void)code_out; (void)size; return -1; }
int bw_mod_net_session_join(const char *code) { (void)code; return -1; }
void bw_mod_net_set_name(const char *name) { (void)name; }
void bw_mod_net_set_relay(const char *host, u16 port) { (void)host; (void)port; }

/* mod_v6.h */
int bw_mod_text_get(u32 archive, u32 file, u32 entry, u32 block, u16 *out, u32 max_units)
{
    (void)archive; (void)file; (void)entry; (void)block; (void)out; (void)max_units;
    return -1;
}
int bw_mod_text_set_for(const char *root, u32 archive, u32 file, u32 entry, u32 block, const u16 *units, u32 count)
{
    (void)root; (void)archive; (void)file; (void)entry; (void)block; (void)units; (void)count;
    return -1;
}

/* mod_title.h */
int bw_mod_title_in_settings(void) { return 0; }
void bw_mod_title_request_autostart(void) { }
const char *bw_mod_title_take_join(void) { return ""; }
int bw_mod_title_take_multiplayer(void) { return 0; }

/* mod_v6.h */
const BwTownmapMarker *bw_mod_townmap_marker_at(u32 n) { (void)n; return NULL; }
int bw_mod_v6_player_name(char *out, u32 size) { if (size != 0) { out[0] = '\0'; } return 0; }
int bw_mod_vfs_member_get(const char *archive, u32 index, void *out, u32 size)
{
    (void)archive; (void)index; (void)out; (void)size;
    return -1;
}
int bw_mod_vfs_member_set_for(const char *root, const char *archive, u32 index, const void *data, u32 size)
{
    (void)root; (void)archive; (void)index; (void)data; (void)size;
    return -1;
}

/* mp.h */
void bw_mp_attach(int host, const char *code) { (void)host; (void)code; }
const char *bw_mp_end_reason(void) { return ""; }
#ifndef EIDOS_VERSION
#define EIDOS_VERSION ""
#endif
const char *bw_mp_version(void) { return EIDOS_VERSION; }      /* (what the title shows; build.cmake) */
const char *bw_mp_game(void) { return ""; }
int bw_mp_game_count(void) { return 0; }
int bw_mp_game_create(const char *name, char *out, u32 size) { (void)name; (void)out; (void)size; return -1; }
int bw_mp_game_list(char names[][BW_MP_GAME_NAME_MAX], int max) { (void)names; (void)max; return 0; }
int bw_mp_game_restore(const char *name, char *why, u32 size) { (void)name; (void)why; (void)size; return -1; }
int bw_mp_game_select(const char *name) { (void)name; return -1; }
int bw_mp_is_host(void) { return 0; }
void bw_mp_leave_saving(void) { }
char bw_mp_local_game(void) { return 'B'; }
void bw_mp_look_changed(void) { }
int bw_mp_player_at(u32 index, BwMpPlayer *out) { (void)index; (void)out; return -1; }
u32 bw_mp_player_count(void) { return 0; }
void bw_mp_rename(const char *name) { (void)name; }
u32 bw_mp_stamp(void) { return 0; }
int bw_mp_start(void) { return -1; }
const char *bw_mp_start_blocker(void) { return ""; }
int bw_mp_started_pending(void) { return 0; }
BwMpState bw_mp_state(void) { return BW_MP_OFF; }

/* mod_panel_draw.h: no mod draws a panel */
void eidos_mod_panel_set_visible(int visible) { (void)visible; }

/* sdk/mod_event_v6.c: no mod changes who knows a move */
int bw_mod_move_known_ask(int slot, int species, int move, int site, int known);
int bw_mod_move_known_ask(int slot, int species, int move, int site, int known)
{
    (void)slot; (void)species; (void)move; (void)site;
    return known;
}

/* ow_sprites.h */
void bw_ow_sprites_ready(void) { }

/* move_anims.h */
u32 bw_preview_move(void) { return 0; }

/* sdk/preview_save.c, the style chooser's save: that one is Black's, so there is none here */
extern const unsigned char bw_preview_save_z[];
extern const unsigned int bw_preview_save_z_size, bw_preview_save_size, bw_preview_save_crc;
const unsigned char bw_preview_save_z[1] = { 0 };
const unsigned int bw_preview_save_z_size = 0, bw_preview_save_size = 0, bw_preview_save_crc = 0;

/* sdk/langmap.c: the cartridge's game code */
const char *bw_lang_gamecode(void);
#ifdef EIDOS_BW2_WHITE2
const char *bw_lang_gamecode(void) { return "IRDO"; }
#else
const char *bw_lang_gamecode(void) { return "IREO"; }
#endif

/* sdk/mod_savedata.c: the place of a mod's save data */
const char *bw_mod_savedata_namespace(void);
void bw_mod_savedata_set_namespace(const char *ns);
const char *bw_mod_savedata_namespace(void) { return ""; }
void bw_mod_savedata_set_namespace(const char *ns) { (void)ns; }

/* sdk/mod_text.c: no mod has a message for the field */
u32 bw_mod_text_take(void *font, u32 width, u16 *out, u32 max_units, u32 *ticket);
void bw_mod_text_answer(u32 ticket, int yes);
u32 bw_mod_text_take(void *font, u32 width, u16 *out, u32 max_units, u32 *ticket)
{
    (void)font; (void)width; (void)out; (void)max_units;
    if (ticket != NULL) {
        *ticket = 0u;
    }
    return 0u;
}
void bw_mod_text_answer(u32 ticket, int yes) { (void)ticket; (void)yes; }
