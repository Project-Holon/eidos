/*
 * games/bw2/nomods.c -- what the settings and the interface ask of multiplayer
 * and of the services of mods with code, which this program does not have yet
 * (games/bw2/mods.c has the mods themselves).
 *
 * Every answer is the one Black's program gives with no such mod and no
 * session; what can fail fails.  docs/bw2.md lists the parts.
 */

#include "discord_ipc.h"
#include "mod_api.h"
#include "mod_loader.h"
#include "mod_panel_draw.h"
#include "mod_net.h"
#include "mod_title.h"
#include "mod_v6.h"
#include "mp.h"
#include "save_games.h"

#include <stddef.h>
#include <string.h>

/* discord_ipc.h */
int bw_discord_available(void) { return 0; }

/* save_games.h */
int bw_games_at(int i, BwGame *out) { (void)i; (void)out; return -1; }
int bw_games_count(void) { return 0; }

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

/* mod_title.h */
int bw_mod_title_in_settings(void) { return 0; }
void bw_mod_title_request_autostart(void) { }
const char *bw_mod_title_take_join(void) { return ""; }
int bw_mod_title_take_multiplayer(void) { return 0; }

/* mod_v6.h */
const BwTownmapMarker *bw_mod_townmap_marker_at(u32 n) { (void)n; return NULL; }
int bw_mod_v6_player_name(char *out, u32 size) { if (size != 0) { out[0] = '\0'; } return 0; }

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

/* sdk/mod_event_battle.c, sdk/mod_loader.c: no mod with code hears of a battle, none names a handler of its own */
int bw_mod_battle_gimmick(void *flow, void *poke, u32 kind, u32 *value, int ending);
int bw_mod_battle_gimmick(void *flow, void *poke, u32 kind, u32 *value, int ending)
{
    (void)flow; (void)poke; (void)kind; (void)value; (void)ending;
    return 0;                               /* (not refused) */
}
int bw_mod_battle_code(void *flow, void *poke, u32 battle_id, u32 point, u32 kind, u32 id, u32 side, u32 owner,
                       const char *ns);
int bw_mod_battle_code(void *flow, void *poke, u32 battle_id, u32 point, u32 kind, u32 id, u32 side, u32 owner,
                       const char *ns)
{
    (void)flow; (void)poke; (void)battle_id; (void)point; (void)kind; (void)id; (void)side; (void)owner; (void)ns;
    return 0;
}
void bw_mod_battle_ref(void *flow, void *poke, BwMonRef *out);
void bw_mod_battle_ref(void *flow, void *poke, BwMonRef *out)
{
    (void)flow; (void)poke;
    memset(out, 0, sizeof *out);
}
int bw_mod_loader_owner_at(u32 index, const char **ns, u32 *owner) { (void)index; (void)ns; (void)owner; return -1; }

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
