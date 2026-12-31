/*
 * games/bw2/ui/sets/access/gyms.h -- between gyms.c (the machines of the Gyms) and
 * lead.c (the way to a Leader).
 */
#ifndef EIDOS_BW2_ACCESS_GYMS_H
#define EIDOS_BW2_ACCESS_GYMS_H

#include "world_int.h"

enum {
    Z_CASTELIA = 29, Z_NIMBASA = 63, Z_DRIFTVEIL = 97, Z_DRIFTVEIL_TOP = 98, Z_MISTRALTON = 108, Z_OPELUCID = 121, Z_HUMILAU = 473,
    Z_CASTELIA_LEADER = 488, Z_ASPERTIA = 489, Z_VIRBANK = 502, Z_FRIGATE = 561, Z_FRIGATE_LATER = 564
};

/* the keys of the machines, under 0x80000000 */
enum { WG_COCOON = 400, WG_CONVEYOR = 420, WG_CANNON = 510, WG_WIND, WG_STATUE = 520, WG_LILY = 530, WG_FRIGATE = 570 };

typedef struct At { s16 x, z, h; } At;

const u8 *wg_saved(int id);
int wg_flag(u32 id);
int wg_wind_steps(void);         /* counted so far, 0 to 119; -1 not counted yet: Mistralton */
int wg_statue(int *tier, int *column, At *middle);

#define WG_PADS      11
#define WG_PAD_RIDES 37
typedef struct WgPadRide { u8 x, z, dir, length; } WgPadRide;
extern const WgPadRide wg_pad_ride[WG_PAD_RIDES];
int wg_pads(At pad[WG_PADS]);                               /* 0: not on that map */
int wg_pad_at(const At pad[WG_PADS], int x, int z);         /* -1 none */

#endif
