/*
 * engine/access/world_int.h -- between world.c (the player, a step) and
 * world_things.c (the list of things): the game's records of the people on
 * the map, and what world.c reads of them once a frame.
 */
#ifndef EIDOS_ACCESS_WORLD_INT_H
#define EIDOS_ACCESS_WORLD_INT_H

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "nav.h"
#include "nav_int.h"
#include "overlay.h"
#include "port.h"
#include "ui_lang.h"
#include "world_map.h"

/* MmdlSys and Mmdl (ov010/fldmmdl_types.h) */
#define MS_MAX     0x04u
#define MS_BUF     0x18u
#define MM_SIZE    0x100u
#define MM_STATUS  0x00u
#define MM_OBJID   0x08u
#define MM_ZONE    0x0Au
#define MM_CODE    0x0Cu
#define MM_TYPE    0x10u
#define MM_EVENT   0x14u
#define MM_DIR     0x18u
#define MM_OLDX    0x36u
#define MM_NOWX    0x3Cu
#define MM_POS     0x44u
#define MM_WIDE    0x7Cu
#define MM_DEEP    0x7Du
#define ST_USE     0x0001u
#define ST_VANISH  0x0004u
#define ST_NO_HIT  0x0080u
#define ST_RAIL    0x2000u
/* MmdlHeader */
#define MH_ID      0x00u
#define MH_CODE    0x02u
#define MH_FLAG    0x08u
#define MH_EVENT   0x0Au
#define MH_POSTYPE 0x18u
#define MH_X       0x1Cu
#define MH_Z       0x1Eu
/* BgEventData */
#define BG_SCRIPT  0x00u
#define BG_TYPE    0x02u
#define BG_DIR     0x04u
#define BG_POSTYPE 0x06u
#define BG_X       0x08u
#define BG_Z       0x0Cu
#define BG_Y       0x10u
#define BG_HIDDEN  2u               /* an item no player can see: never said */

/* terrain ids (map_attr_types.h, and field_tile_move.c's two tables) */
#define T_GRASS_A  0x04u
#define T_GRASS_B  0x05u
#define T_DARK_A   0x06u
#define T_DARK_B   0x07u
#define T_TALL     0x08u
#define T_TALL_D   0x09u
#define T_SNOW     0x0Fu
#define T_ICE      0x10u
#define T_ICE_B    0x18u
#define T_HOLE     0x1Du
#define T_MUD      0x1Eu
#define T_GRASS_C  0x21u
#define T_DARK_C   0x22u
#define T_COUNTER  0xD4u
#define T_FALL     0x40u
#define T_QUICK    0x7Cu
#define T_PANEL    0x32u            /* what Chargestone Cave's stones fly to */
#define OVERLAY_STONES 51
#define STONE_ID   0xFDu            /* and their number as a figure           */
#define T_SEAM     0xA3u            /* where square ground and a line meet (RAIL_ATTR_IsJumpStart) */
#define T_HOP      0x41u
#define T_HOP_B    0x44u
#define T_LEDGE_E  0x72u
#define T_LEDGE_W  0x73u
#define T_LEDGE_N  0x74u
#define T_LEDGE_S  0x75u
#define T_DEEP     0xBEu
#define T_DEEP_B   0xBFu

#define HEIGHT_MAX 0x14000          /* FLDMMDL_MOVE_HitCheckMove: a floor this far up or down is a wall */
#define SLIDE_MAX  200

/* A thing's key: its kind, its zone, its number there. */
#define KEY_PERSON 0x10000000u
#define KEY_EXIT   0x20000000u
#define KEY_SIGN   0x30000000u
#define KEY_BORDER 0x40000000u
#define KEY_PLACE  0x50000000u
#define KEY_PIECE  0x60000000u
#define KEY_STORY  0x90000000u
#define KEY(kind, zone, n) ((kind) | ((u32)(zone) & 0xFFFu) << 16 | ((u32)(n) & 0xFFFFu))

/* ---- world.c ------------------------------------------------------- */
extern const int wt_dx[4], wt_dz[4];    /* one tile each way */
extern u32 wt_frame;                    /* the frame of the last wt_refresh */
extern u32 wt_change;                   /* acc_world_change */
extern const u8 *wt_me;                 /* the player's Mmdl */
extern int wt_nbody;                    /* how many stand in the way */
int wt_refresh(void);                   /* once a frame: 1 on a map */
const u8 *wt_mmdl_buffer(int *count);   /* every figure of the map */
s16 wt_height(s32 fx);                  /* map units as AccTile.h */
u32 wt_figure_key(const u8 *m);         /* a figure's key */
int wb_in_hole(const AccThing *boulder); /* it fills one, and is floor */
int wt_is_stone(const u8 *m);           /* one of Chargestone Cave's */

/* ---- world_things.c ------------------------------------------------ */
#define THINGS 200
extern AccThing wt_thing[THINGS];
extern int wt_nthing;

#endif
