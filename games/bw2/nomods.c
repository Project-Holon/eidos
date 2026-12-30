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
#include "mod_net.h"
#include "mod_title.h"
#include "egg_repair.h"
#include "link.h"
#include "mod_web.h"
#include "stat_repair.h"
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

/* mod_net.h, mod_web.h: no connection.  A call that opens or sends one fails;
 * only a mod's own code calls them (sdk/mod_v6.c, sdk/mod_v7.c, sdk/mod_world.c). */
const char *bw_mod_net_name(void) { return ""; }
void bw_mod_net_on_command(BwCommandHandler fn) { (void)fn; }
void bw_mod_net_publish(const char *topic, const char *json) { (void)topic; (void)json; }
void bw_mod_net_remove_for(const char *ns) { (void)ns; }
void bw_mod_net_session_leave(void) { }
int bw_mod_net_session_send(u32 peer, const void *buf, u32 size) { (void)peer; (void)buf; (void)size; return -1; }
void bw_mod_net_frame(void) { }
void bw_mod_net_reset(void) { }
void bw_mod_net_reset_mods(void) { }
void bw_mod_net_random_hex(char out[33]) { out[0] = '\0'; }
void bw_mod_net_set_world_hook(void (*fn)(char type, const u8 *payload, u32 size)) { (void)fn; }
int bw_mod_net_world_open(void) { return -1; }
int bw_mod_net_world_send(char type, const void *payload, u32 size)
{
    (void)type; (void)payload; (void)size;
    return -1;
}
int bw_mod_net_world_running(void) { return 0; }
void bw_mod_net_world_close(void) { }
int bw_mod_web_request(const char *url, const void *body, u32 body_size, const char *content_type, u32 *ticket)
{
    (void)url; (void)body; (void)body_size; (void)content_type; (void)ticket;
    return -1;
}
int bw_mod_web_read(void *out, u32 size) { (void)out; (void)size; return -1; }

/* mp.h, link.h: no shared game (a player in another one's game would have no
 * SAVE row) and no linked player. */
void bw_mp_frame(void) { }
int bw_mp_hide_save(void) { return 0; }
int bw_mp_shared_get_calling(const char *key, s32 *out) { (void)key; (void)out; return -1; }
int bw_mp_shared_set_calling(const char *key, s32 value) { (void)key; (void)value; return -1; }
int bw_mp_shared_add_calling(const char *key, s32 delta) { (void)key; (void)delta; return -1; }
int bw_mp_shared_cas_calling(const char *key, s32 expected, s32 value)
{
    (void)key; (void)expected; (void)value;
    return -1;
}
u32 bw_link_partner_peer(void) { return 0; }

/* sdk/egg_repair.c, sdk/stat_repair.c: they mend what older versions of the
 * port wrote into Black's saves.  No save of this game has either fault. */
int bw_egg_repair_save_loaded(void *gameData, u32 zone, int *rebuilt)
{
    (void)gameData; (void)zone; (void)rebuilt;
    return 0;
}
int bw_stat_repair_save_loaded(void *gameData) { (void)gameData; return 0; }
