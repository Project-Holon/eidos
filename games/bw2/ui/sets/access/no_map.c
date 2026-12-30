/*
 * games/bw2/ui/sets/access/no_map.c -- the parts of the spoken map that know one
 * game's Gyms: Black's world_gimmick.c (their machines) and world_lead.c (the
 * way to a Leader) hold Black's zones and are not in pages.txt; world_others.c
 * is multiplayer's.  Here each says "there is none", so a machine is a plain
 * wall or floor.  world_cast.c is cast.c here, and world_story.c has a table of
 * this game's (own/world_story_rows.inc).
 */
#include <stddef.h>

#include "world_int.h"

extern u16 *ZONEDATA_GetEventWorkAddress(void *eventWork, u32 workId) __attribute__((weak));

/* world_gimmick.c */
int wg_event_work(u32 id)
{
    void *ev = wz_event_work();
    const u16 *at = ev != NULL && ZONEDATA_GetEventWorkAddress != NULL ? ZONEDATA_GetEventWorkAddress(ev, id) : NULL;

    return at != NULL ? (int)*at : 0;
}
u32 wg_words(int id, int n, int bytes) { (void)id; (void)n; (void)bytes; return 0; }
int wg_word(int id, int i) { (void)id; (void)i; return 0; }
void wg_was_read(int zone, unsigned script) { (void)zone; (void)script; }
int wg_sign(int zone, unsigned script, int x, int z, int h, AccThing *out)
{
    (void)zone; (void)script; (void)x; (void)z; (void)h; (void)out;
    return 0;
}
int wg_ramp(int zone, int x, int z, int dir) { (void)zone; (void)x; (void)z; (void)dir; return 0; }
int wg_fill(int zone, AccThing *out, int cap) { (void)zone; (void)out; (void)cap; return 0; }
int wg_exit_hidden(int zone, int index) { (void)zone; (void)index; return 0; }
const char *wg_exit_state(int zone, int to_zone) { (void)zone; (void)to_zone; return NULL; }
const char *wg_sign_state(int zone, unsigned script) { (void)zone; (void)script; return NULL; }
u32 wg_sum(int zone, int player_z) { (void)zone; (void)player_z; return 0; }
int wg_switch(int zone, int x, int z) { (void)zone; (void)x; (void)z; return 0; }
int wg_push_through(int zone, int x, int z, int dir) { (void)zone; (void)x; (void)z; (void)dir; return 0; }
int wg_cart_at(void) { return -1; }
int acc_world_ride(void) { return ACC_RIDE_NONE; }
const char *acc_world_hint(int zone) { (void)zone; return ""; }

/* world_lead.c */
void wl_name(int zone, char *out, int cap) { (void)zone; if (cap > 0) { out[0] = '\0'; } }
int wl_away(int zone) { (void)zone; return 0; }
int wl_thing(int zone, u32 key, const AccTile *hidden, AccThing *t) { (void)zone; (void)key; (void)hidden; (void)t; return 0; }
int wl_figure(int zone, int *home) { (void)zone; *home = -1; return -1; }
u32 acc_world_lead_state(void) { return 0; }
int acc_world_leads_out(const AccThing *t) { (void)t; return 0; }
int acc_world_lead(const AccSearch *reach, int end, AccLead *out) { (void)reach; (void)end; (void)out; return 0; }
int acc_world_ride_at(void) { return -1; }

/* world_others.c */
int wo_is_avatar(u32 object_id) { (void)object_id; return 0; }
u32 wo_sum(void) { return 0; }
int wo_fill(int zone, int curved, s32 player_y, AccThing *out, int cap)
{
    (void)zone; (void)curved; (void)player_y; (void)out; (void)cap;
    return 0;
}
const char *wo_name_at(int zone, u32 object_id, int x, int z) { (void)zone; (void)object_id; (void)x; (void)z; return ""; }
void wo_gone(u32 key) { (void)key; }
void wo_forget(void) { }
void wo_tick(void) { }
