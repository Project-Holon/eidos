/*
 * games/bw2/ui/sets/access/not_here.c -- what the spoken pages ask of parts this
 * build has not: multiplayer, the player's look, the mod catalogue, the pages of
 * the Union Room, the trades and the Musical, and Black's C-Gear page (this game
 * has its own, ui/cgear.c).  Each answers "not up" or "nothing".
 * A part that comes to this build takes its lines out of here.
 */
#include <string.h>

#include "types.h"
#include "avatar.h"
#include "mod_catalog.h"
#include "mp.h"
#include "spoken.h"

int eidos_ui_mp_focus(int *act, int *arg, int *pos, int *count, int *trainer);

/* the player's look, a setting of multiplayer (engine/avatar) */
const char *avatar_choice_name(int part, int id) { (void)part; (void)id; return ""; }
void avatar_look(AvatarLook *out) { memset(out, 0, sizeof *out); }

/* the mods of the net (sdk/mod_catalog.c) */
const char *bw_mod_catalog_error(void) { return ""; }
const char *bw_mod_catalog_name_at(u32 index) { (void)index; return ""; }
const char *bw_mod_catalog_author_at(u32 index) { (void)index; return ""; }
const char *bw_mod_catalog_version_at(u32 index) { (void)index; return ""; }
const char *bw_mod_catalog_about_at(u32 index) { (void)index; return ""; }
unsigned long long bw_mod_catalog_size_at(u32 index) { (void)index; return 0; }

/* multiplayer (sdk/mp.c; the rest is in games/bw2/nomods.c) */
const char *bw_mp_code(void) { return ""; }
int bw_mp_relay_restarted(void) { return 0; }
int bw_mp_start_blocker_kind(void) { return 0; }
const char *bw_mp_wait_text(void) { return ""; }
int eidos_ui_mp_focus(int *act, int *arg, int *pos, int *count, int *trainer)
{
    (void)act; (void)arg; (void)pos; (void)count; (void)trainer;
    return 0;
}

/* pages */
void cgear_ui_now(CgearUiNow *out) { memset(out, 0, sizeof *out); }
int dress_ui_now(DressUiNow *out) { memset(out, 0, sizeof *out); return 0; }
int trade_ui_now(TradeUiNow *out) { memset(out, 0, sizeof *out); return 0; }
int union_ui_now(UnionUiNow *out) { memset(out, 0, sizeof *out); return 0; }
