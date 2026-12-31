/*
 * games/bw2/ui/sets/access/not_here.c -- what the spoken pages ask of parts this
 * build has not: the player's look, the mod catalogue, the pages of
 * the Union Room, the trades and the Musical.  Each answers "not up" or
 * "nothing".
 * A part that comes to this build takes its lines out of here.
 */
#include <string.h>

#include "types.h"
#include "avatar.h"
#include "mp.h"         /* AVATAR_LOOK_BYTES */
#include "mod_catalog.h"
#include "spoken.h"

/* the player's look, a setting of multiplayer (engine/avatar) */
const char *avatar_choice_name(int part, int id) { (void)part; (void)id; return ""; }
void avatar_look(AvatarLook *out) { memset(out, 0, sizeof *out); }
void avatar_set_look(const AvatarLook *look) { (void)look; }
int avatar_choice_count(int part) { (void)part; return 1; }
u32 avatar_choice_rgb(int body, int part, int id) { (void)body; (void)part; (void)id; return 0x808080u; }
void avatar_look_bytes(u8 *out) { memset(out, 0, AVATAR_LOOK_BYTES); }
void avatar_look_from_bytes(const u8 *in, AvatarLook *out) { memset(out, 0, sizeof *out); out->body = in[0] != 0; }
void avatar_card_owner(int own, const u8 *look_bytes) { (void)own; (void)look_bytes; }

/* the mods of the net (sdk/mod_catalog.c) */
const char *bw_mod_catalog_error(void) { return ""; }
const char *bw_mod_catalog_name_at(u32 index) { (void)index; return ""; }
const char *bw_mod_catalog_author_at(u32 index) { (void)index; return ""; }
const char *bw_mod_catalog_version_at(u32 index) { (void)index; return ""; }
const char *bw_mod_catalog_about_at(u32 index) { (void)index; return ""; }
unsigned long long bw_mod_catalog_size_at(u32 index) { (void)index; return 0; }

/* pages */
int dress_ui_now(DressUiNow *out) { memset(out, 0, sizeof *out); return 0; }
int trade_ui_now(TradeUiNow *out) { memset(out, 0, sizeof *out); return 0; }
int union_ui_now(UnionUiNow *out) { memset(out, 0, sizeof *out); return 0; }
