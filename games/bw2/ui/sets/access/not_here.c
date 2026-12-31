/*
 * games/bw2/ui/sets/access/not_here.c -- what the spoken pages ask of parts this
 * build has not: the mod catalogue, the pages of
 * the Union Room, the trades and the Musical.  Each answers "not up" or
 * "nothing".
 * A part that comes to this build takes its lines out of here.
 */
#include <string.h>

#include "types.h"
#include "mod_catalog.h"
#include "spoken.h"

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
