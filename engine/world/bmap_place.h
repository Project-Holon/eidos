/*
 * engine/world/bmap_place.h -- the map in battle space (place/).
 */

#ifndef EIDOS_ENGINE_WORLD_BMAP_PLACE_H
#define EIDOS_ENGINE_WORLD_BMAP_PLACE_H

#include "bmap.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Battle units per map unit: one tile (16 map units) is 2.88 battle units,
 * so the world is at about the size of the Pokemon (chosen by eye). */
#define BMAP_PLACE_K 0.18f
/* The own slot, where the player's place on the map lands, stands this far along z (and at x 0). */
#define BMAP_SLOT_Z 7.0f

/* Turn a built scene into battle space, in place.  (px, pz) is the player's
 * position (map units) and `facing` the game's 16-bit angle (0 north, 0x4000
 * west, 0x8000 south, 0xC000 east).  The player's tile centre lands on the
 * battle's own slot, the ground under it on the sprites' ground height, and
 * the map's forward is the foe's side. */
void bmap_place(BmapScene *s, float px, float pz, unsigned facing);
/* The same, searching up to `reach` tiles around (px, pz) and up to 45
 * degrees either side of the facing for a spot with clear ground and camera
 * space; with reach < 0 the spot and facing are used as given. */
void bmap_place_search(BmapScene *s, float px, float pz, unsigned facing, int reach);
/* the search distance of a real battle, in tiles */
#define BMAP_PLACE_REACH 4
/* the same for a trainer battle: the player stands right in front of the
 * trainer (a leader on a stage), and the battle needs about six tiles */
#define BMAP_PLACE_REACH_TRAINER 6

/* A placement with every choice spelled out (bmap_spots.c). */
typedef struct BmapPlaceSpec {
    float px, pz;           /* where the search starts: the own Pokemon's place
                               (map units)                                    */
    unsigned facing;        /* the game's 16-bit angle; any angle             */
    int reach;              /* tiles the spot may move; < 0: none             */
    int turn;               /* 45-degree steps the angle may turn either way:
                               0 keeps it, 1 at most (the foe stays where the
                               player looks)                                  */
    int has_rect;           /* the spot stays in [x0, x1] x [z0, z1] (map units) */
    int has_area;           /* a wild area: both Pokemon stand on its grass, in
                               [area[0], area[2]] x [area[1], area[3]] (map
                               units), when any spot in reach allows it      */
    float area[4];
    float x0, z0, x1, z1;
    float foe_dz;           /* the foe this far further back (battle units;
                               negative: closer)                              */
    int spot_floor;         /* 1: a fixed view of a wild area: the battle stands on the
                               game's own ground at the spot (its tile's height), not
                               on the surface nearest the player's height: the view
                               may lie on another level than the player             */
    BmapIntro intro;        /* the far cameras' own settings (zoom 0 counts
                               as 1; bmap_camera_intro)                       */
    int doubles;            /* the battle's rule: 0 single, 1 double, 2 triple,
                               3 rotation: where its Pokemon stand (whose feet a
                               tile's hand-made bush grows at, where the long
                               grass is pressed down)                          */
    int field;              /* a field view (eidos_spots' overworld): the grass
                               sheets stay as the field draws them, no tufts  */
    int foe_level;          /* 1: the ground levelled between the two (the foe
                               keeps the game's height); 0: each Pokemon on its
                               own ground, the foe's slot raised or lowered    */
    BmapIntro cam;          /* the command camera's own settings, the same for
                               every battle camera (zoom 0 counts as 1;
                               bmap_camera_view)                              */
    float trainer_foe[3];   /* the foe trainer's sprite moved: right, up, back
                               (battle units)                                  */
    float trainer_own[3];   /* the same for the player's own trainer sprite     */
    float trainer_size;     /* the foe trainer's height (0 or 1: the base)      */
    float trainer_own_size; /* the player's own trainer's height, the same      */
    int has_ally;           /* a battle beside an ally (its trainer at slot 12) */
    float trainer_ally[3];  /* the ally's sprite moved, and ...                 */
    float trainer_ally_size; /* ... its height                                  */
    int no_back;            /* the battle never looks south, toward where the
                               field camera stands: the side of the map the
                               field never shows (backs of buildings, missing
                               walls).  A placement facing that way is turned
                               round: the own Pokemon on the foe's place,
                               facing back along the same line.  For the auto
                               placement only (bmap_spots_spec)              */
    int by_player;          /* with has_area: a wild area on Auto that nobody
                               checked, or that was checked with this search
                               (BmapSpot.auto_near).  The battle stays by the
                               player (the tiles round px, pz) and looks the
                               player's way, on the area's own tiles where a
                               spot that near allows it.  0: any spot of the
                               area, wherever the player stands (a row on Auto
                               checked before this search keeps that one)     */
    int sight;              /* the second look: what the search takes is measured as a battle there would show it (each
                               Pokemon on its own ground, the cameras the battle waits at, only what is drawn;
                               place/sight.c).  Where nothing hides a Pokemon it stays.  Else the place that costs
                               least with that in place of the search's own sight lines, if more shows there.  For a
                               row on Auto nobody checked, one checked with it (BmapSpot.auto_near 2) and a place
                               without a row; never for a place set by hand or checked before. */
} BmapPlaceSpec;
/* The search of bmap_place_spec alone: where it would place the battle of `sp` on the prepared scene `s`, which stays
 * unplaced: out = the own Pokemon's place x, z (map units), the angle (radians), the scale, the foe's distance (foe_dz).  And the cameras' and
 * the trainers' sprites' settings of `sp` put on a scene that is placed already: with the same place and the same
 * ground rules these are all a new placement would change (the spot editor: a camera slider moves no ground). */
void bmap_place_where(BmapScene *s, const BmapPlaceSpec *sp, float out[5]);
void bmap_place_views(BmapScene *s, const BmapPlaceSpec *sp);
void bmap_place_spec(BmapScene *s, const BmapPlaceSpec *sp);
/* The part of bmap_place_spec that does not depend on where the battle
 * stands (the standing cards, the grass laid on the ground, the decals):
 * done once on a scene, then each bmap_copy of it can be placed without it
 * (the spot editor places one build many times).  bmap_place_spec does it
 * itself on a scene that has not had it.  `field`: as BmapPlaceSpec.field. */
void bmap_place_prepare(BmapScene *s, int field);

/* The battle camera with a place's intro settings.  A camera on the way
 * from the command camera's eye to the intro's (the intro's, the
 * send-out's) gets them in the part it has gone, in this order: it moves
 * toward what the intro looks at (at the intro's eye, its distance to the
 * target divided by `zoom`), turns `yaw` degrees about the upright line
 * through the battle's centre (its target with it), rises `lift`, slides
 * `side` to its right, then turns its look `aim` degrees to the right and
 * `tilt` degrees up from where it stands.  The command camera and the
 * close-ups are not changed, and the intro slides into the command camera
 * along one line, without a jump or a dip. */
void bmap_camera_intro(float eye[3], float target[3], const BmapIntro *in);
/* The command camera's settings (BmapPlaceSpec.cam) on a camera, in the part
 * `w` (0 to 1): the command camera and the close-ups get all of them (w 1),
 * the intro's camera none (w 0), a camera between the two the part of the
 * way it is from the intro's.  zoom comes closer to what the camera itself
 * looks at; the rest as bmap_camera_intro. */
void bmap_camera_view(float eye[3], float target[3], const BmapIntro *cam, float w);
/* How far a battle camera's eye is on the way from the command camera's
 * eye to the intro's: 0 at the command camera, 1 at the intro's and beyond
 * (the eye projected on the line between the two). */
float bmap_intro_progress(const float eye[3]);
/* How deep a point lies in front of a camera (eye, target): along its line
 * of sight.  The game's sprites take their depth so (MCSS_Draw: the
 * sprite's point through the camera, its z), so the nearer of two is the
 * one with the smaller depth, not the one nearer the eye. */
float bmap_view_depth(const float eye[3], const float target[3], const float p[3]);
/* How deep a battle point lies in front of the game's command camera. */
float bmap_cmd_depth(const float p[3]);
/*
 * A Pokemon's size in the 3D world, in units of its size at the command
 * camera: its depth before the game's command camera.  One size for every
 * camera: drawn at it over its depth before the camera drawn with, a
 * Pokemon shows as big as the game makes it at the command camera (where
 * the battle waits for the player, and where the scripts' sizes are 1) and
 * grows and shrinks with the camera's distance only, as the map around it
 * does.  The DS's sprites are flat and keep their size whatever the
 * camera; its scripts fake the distance by tweening the size with the
 * camera (0.5 far back), and those fakes are taken out (BmapRest).
 */
float bmap_mon_size(const float p[3]);
/*
 * The size at rest of the battle's sprites (McssWork shadowScale): the
 * scripts tween a sprite's size along with a camera move to fake its
 * distance; the size at rest follows the size while the game's camera moves
 * (and a few frames after: a tween's last step comes late), and with the
 * camera still a change is the script's own (a withdraw, a faint, the
 * send-out's pop) and shows.  A sprite that comes from nothing grows toward
 * the size the scripts give at this camera: 1 at the command camera, `far`
 * all the way back (0.5 in the scripts read so far; learnt from what they
 * do).  The game (sdk/battle_view.c) and the spot editor's preview run the
 * same steps.
 */
#define BMAP_REST_MAX   16
#define BMAP_REST_STILL 6           /* a size tween ends a step after its camera */
typedef struct BmapRest {
    float rest[BMAP_REST_MAX];      /* by sprite; 0 none (gone)               */
    float far;                      /* the size at rest all the way back      */
    float last_eye[3];
    int still, far_still, moving;
    float prog;                     /* bmap_intro_progress of the game's eye  */
} BmapRest;
/* A new battle: no sprite has a size at rest (`far` is kept). */
void  bmap_rest_reset(BmapRest *r);
/* Once a frame, before the sprites: the game's own camera eye. */
void  bmap_rest_frame(BmapRest *r, const float game_eye[3]);
/* Sprite i this frame, its size `size` (0: gone): its size at rest. */
float bmap_rest_sprite(BmapRest *r, int i, float size);
/* No change at all (zoom 1 or 0, everything else 0). */
int bmap_intro_none(const BmapIntro *in);
/* A battle point in the place's battle: the foe's side (z < 0) stretched so
 * the game's foe slot (z -10) lands where the place puts the foe (pushed
 * back by `dz`, raised by `dy`).  The game's cameras aim at its own slots;
 * warped the same way they frame the Pokemon where they now stand. */
void bmap_battle_warp(float p[3], float dy, float dz);
/* The other way: a point of the place's battle back where the game's own
 * battle has it. */
void bmap_battle_unwarp(float p[3], float dy, float dz);
/* The place's camera: the game's eye and target warped, then the intro
 * zoom (what the game draws with and what the backdrop uses). */
void bmap_battle_camera(float eye[3], float target[3], const BmapScene *s);
/* Change the command camera and the trainer offsets of an already placed
 * scene (the spot editor, while a drag goes on).  bmap_place_spec keeps what
 * it was given in the scene (BmapScene.cam, trainer_foe, trainer_own). */
void bmap_place_view_live(BmapScene *s, const BmapIntro *cam, const float trainer_foe[3],
                          const float trainer_own[3]);
/* True when the place changes the command camera or moves a trainer. */
int bmap_place_view_set(const BmapScene *s);

/* (tests: eidos_spots --check-auto) What the search of a wild area nobody placed (BmapPlaceSpec.by_player) measured at
 * the place it last took: place_score's 15 measurements (place/search.c, g_feat), then the distance from the player
 * (tiles), the turn from the player's facing (45-degree steps), your Pokemon and the foe off the area's own tiles
 * (0 or 1), the open tiles ahead of your Pokemon and behind it, and the ground under your Pokemon and under the
 * foe away from its tile's own height (battle units).  Writes up to n of them; returns how many there are (0: the
 * last placement was not that search). */
int bmap_place_near_measured(float *out, int n);

#ifdef __cplusplus
}
#endif

#endif
