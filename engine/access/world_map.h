/*
 * engine/access/world_map.h -- the ground of the map the player is on, every
 * block of it, loaded or not (world_map.c), and what a zone's own files say
 * (world_zone.c).  Only world*.c uses this.
 */
#ifndef EIDOS_ACCESS_WORLD_MAP_H
#define EIDOS_ACCESS_WORLD_MAP_H

#include "nav.h"
#include "types.h"

typedef struct WmHit {      /* one floor of a tile (the game's FieldG3dMapHit) */
    u32 attr;               /* terrain id, flags << 16                         */
    s32 height;             /* fx32, at the tile's middle                      */
} WmHit;

/* Map attribute words (src/game/ov021/map_attr.c).  Bit 1 of the flags is
 * "water": GetWalkResultOnFoot refuses it, GetWalkResultOnSurf asks for it. */
#define WM_TERRAIN(a) ((a) & 0xFFFFu)
#define WM_BLOCKED    0x00010000u
#define WM_WATER      0x00020000u
#define WM_ENCOUNTER  0x00040000u
#define WM_NO_ATTR    0xFFFFFFFFu

/* Follows the field: 0 while there is none.  Cheap; once a frame does. */
int   wm_refresh(void);
u32   wm_change(void);              /* grows when a block's answer changed    */
void *wm_field(void);               /* the game's FieldMap                    */
void *wm_mapper(void);
s32   wm_map_id(void);
void  wm_size(int *w, int *d);      /* in tiles                               */
int   wm_outside(int x, int z);     /* FIELD_G3D_MAPPER_IsOutsideGrid         */
/* MAP_ATTR_IsPresent / IsBlocked */
int   wm_present(u32 attr);
int   wm_blocked(u32 attr);
/* The floor of tile (x, z) nearest to height y, chosen as the game chooses
 * it (FIELD_G3D_MAPPER_QueryNearestHit); 0: no ground there. */
int   wm_near(int x, int z, s32 y, WmHit *out);
/* All floors of a tile, at most 16. */
int   wm_hits(int x, int z, WmHit *out);
int   wm_loaded(int x, int z);      /* the game has this block in memory now  */
int   wm_zone_at(int x, int z);     /* the zone of a tile, -1                 */
int   wm_zoned(void);               /* the matrix holds more than one zone    */
/* For the trace: compares the file's blocks with the loaded ones. */
void  wm_check(void);
/* For the tool that goes through every zone: the ground of any zone's map
 * from the files alone, until wm_online. */
int   wm_offline(int zone);
extern int wm_try_season;           /* wm_offline: as in this season; -1: as it is now */
int   wm_off_zone(void);            /* ... which; -1: none                    */
void  wm_online(void);

/* ---- a zone's event file (world_zone.c) ---------------------------- */
typedef struct WzZone {
    int zone;
    u8 *data;               /* the member of a/1/2/5                          */
    const u8 *bg, *npc, *con, *pos;
    int nbg, nnpc, ncon, npos;
    u32 used;
} WzZone;
#define WZ_BG  0x14
#define WZ_NPC 0x24
#define WZ_CON 0x14
#define WZ_POS 0x16
/* Exit numbers from here on are places with a script that takes the player
 * elsewhere: some doors, and quicksand.  `type` is 0. */
#define WZ_FALL 0x100
/* The zone's people, signs and exits: of the player's zone the game's own
 * tables (a script can change them), of another its file. */
const WzZone *wz_get(int zone);
/* An open exit of any zone of this map; `tile` (NULL: all) at height y. */
typedef struct WzExit {
    int zone, index;        /* whose, and its number there                    */
    int to_zone, to_exit;
    int dir, type;          /* EVENTDATA_SYSTEM_IsConnectExitDir, GetConnectExitType */
    int x, z, w, d, y;      /* tiles; y in map units                          */
    int rail, line;         /* on a curved place: x along line `line`, z across it */
    int fall_x, fall_y, fall_z;     /* a script's door: where it comes out; to_exit is -1 */
    int sand, reach;        /* quicksand: x, z its middle, and the tiles round it */
} WzExit;
int  wz_exit(const WzZone *z, int index, WzExit *out);      /* 0: closed      */
/* The exits one after the other: i = 0, 1 ..; -1 after the last. */
int  wz_index(const WzZone *z, int i);
int  wz_arrival(const WzZone *z, int index, WzExit *out);   /* a closed one too */
int  wz_exit_at(int x, int z, s32 y, WzExit *out);
int  wz_sand_at(int x, int z, WzExit *out);
void wz_exit_name(int from_zone, const WzExit *e, char *out, int cap);
void *wz_event_work(void);
s32  wz_map_of(int zone);
u32  wm_terrain_bits(u32 attr);     /* ACC_T_* (world.c)                       */
/* Curved places (world_rail.c). */
int  wr_offline(int zone);              /* with wm_offline: that zone's lines; 0: it has none */
void wr_online(void);
u32  wr_closed(void);                   /* changes when a line is opened or closed */
int  wr_figure(const void *mmdl, AccTile *out);
int  wr_pos(const AccTile *t, s32 pos[3]);
int  wr_at(const s32 pos[3], AccTile *out);
int  wr_axes(const AccTile *t, s32 up[2], s32 right[2]);
u32  wr_step(const AccTile *from, int dir, AccTile *to, u32 *attr);
int  wr_slide_down(const AccTile *from, AccTile *to);   /* a push down past the edge of a cliff path */
u32  wr_attr(const AccTile *t);
/* The test tools' own (test/). */
void wr_dump(void);
void acc_world_figures(void);
void acc_world_audit_out(void);                 /* =auditout */
void acc_world_audit(int draw_maps);             /* EIDOS_ACCESS_WORLD=audit (test/world_audit.c) */
void acc_world_map(int zone);           /* EIDOS_ACCESS_WORLD=map161 */
int  acc_world_zone_list(int zone);     /* the list of any zone, from the files (world_things.c) */

/* What the other parts of the player's place lead to (world_ways.c). */
void wy_build(int zone);
int  wy_count(void);
void wy_thing(int i, AccThing *out);

struct AccSearch;
void acc_world_bodies(int zone, int home);
int  ww_arrive(struct AccSearch *s, const WzExit *e);   /* world_ways.c */

/* Object codes of the field's people and things (world_names.c). */
enum { WN_NOTHING, WN_PERSON, WN_ITEM, WN_TREE, WN_BOULDER, WN_THING, WN_POKEMON };
int  wn_object(unsigned code, char *out, int cap);  /* the kind, and its name */
/* The name of somebody of the story (world_cast.c); 0: nobody of it. */
int  wn_character(int zone, int figure, unsigned look, char *out, int cap);
int  wp_speaker(int zone, u32 msg, char *out, int cap);     /* who says a line of the zone's messages: "NAME: ..." */
int  wn_trainer(unsigned event_id, char *out, int cap);
void wn_trainer_name(unsigned trainer, char *out, int cap);     /* class and name */
int  wn_white(void);

/* Names of places, rooms and signs (world_places.c). */
int  wp_alike(int a, int b);            /* parts one walks between, not a street and a shop */
int  wp_named(int from, int to);        /* the exit there has a name, no plain word */
const char *wp_name(int zone);          /* "" when the game has none          */
const u8 *wp_script_file(int zone, long *size);     /* the zone's scripts, kept for a while */
int  wp_exit_kind(int from, int to);    /* ACC_C_DOOR or ACC_C_CONNECTION     */
int  wp_depth(int zone);                /* exits from outdoors, 0xFF: no way  */
int  wp_zones(void);
extern int wp_tell;
void wp_sign(int zone, unsigned script, unsigned type, char *out, int cap);

u32  wd_sum(void);                      /* reads the Dowsing Machine; another number when its rods have moved (world_dowse.c) */

/* The story events that wait in a zone now (world_story.c). */
typedef struct StPlace {
    int x, z, w, d, y;      /* tiles; y in map units                          */
    int line;               /* on a curved place, as in WzExit; -1            */
    int who;                /* the figure it is about, -1                     */
    int group, number;      /* the event; the record in the zone's file       */
} StPlace;
int  st_places(int zone, StPlace *out, int cap);
/* The event that waits for a talk with whoever has this script, or with the Gym's Leader; 0 none. */
int  st_waits(int zone, unsigned script, int leader);
u32  st_sum(int zone);

/* The machines of the Gyms and the like (world_gimmick.c): the things of a zone;
 * a number that changes with their states and with the part of the room the
 * player is in; a sign record that is a lever or a bookshelf (1: its name and
 * the like are in `out`, -1 it is not listed now, 0 a plain sign); one that was
 * read; a wall to push through. */
int  wg_fill(int zone, AccThing *out, int cap);
u32  wg_sum(int zone, int player_z);
int  wg_sign(int zone, unsigned script, int x, int z, int h, AccThing *out);
void wg_was_read(int zone, unsigned script);
int  wg_exit_hidden(int zone, int index);
const char *wg_exit_state(int zone, int to_zone);   /* NULL: nothing to see */
const char *wg_sign_state(int zone, unsigned script);   /* the same */
int  wg_push_through(int zone, int x, int z, int dir);
int  wg_carry(int zone, const AccTile *from, int dir, AccTile *to);    /* a step into a machine that carries the player: where to */
int  wg_switch(int zone, int x, int z);             /* a floor switch, which works for whoever steps onto it */
int  wg_ramp(int zone, int x, int z, int dir);     /* a turning ramp starts here, that way */

/* The other players of a multiplayer game (world_others.c): the things for the
 * list, a number that changes when one of them moved, whether a figure is one
 * the port put there for them, and the name of the player who stands where a
 * figure of the Union Room does ("" nobody). */
int  wo_fill(int zone, int curved, s32 player_y, AccThing *out, int cap);
u32  wo_sum(void);
int  wo_is_avatar(u32 object_id);
const char *wo_name_at(int zone, u32 object_id, int x, int z);
/* Once a frame of a session: who comes and goes, in words.  wo_gone: this thing
 * was walked to and is no longer on the map, so it is told at once. */
void wo_tick(void);
void wo_gone(u32 key);
void wo_forget(void);
int  wg_event_work(u32 id);         /* an event work of the save */
/* The saved words of gimmick `id` as bits, one for each of the first `n` that is
 * not 0; `bytes`: Nimbasa's track switches, which are bytes; a word itself. */
u32  wg_words(int id, int n, int bytes);
int  wg_word(int id, int i);
int  wg_cart_at(void);              /* the platform the player's cart stands at */

/* The Leader and the way to them (world_lead.c). */
int  wl_figure(int zone, int *home);    /* the number of the Leader's figure, and its zone; -1: no Gym */
void wl_name(int zone, char *out, int cap);
int  wl_away(int zone);                 /* their figure stands there, but the story says they are not in */
int  wl_thing(int zone, u32 key, const AccTile *hidden, AccThing *t);
int  wl_shelf(const AccThing *t, unsigned script);      /* world_things.c: is it the sign with that script */
u32  wl_figure_key(int zone, int number);               /* world_things.c */

/* Patches of wild Pokemon (world_wild.c). */
void ww_build(int zone);
int  ww_count(void);
void ww_patch(int i, int x, int z, AccThing *t);
u32  ww_key(int i);
const char *wn_furniture(u32 terrain, int *from_below);     /* NULL: none */

#endif
