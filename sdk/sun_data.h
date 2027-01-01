/* sdk/sun_data.h: the bytes of assets/battle-sun.dat, wherever this build keeps them. */
#ifndef BW_PORT_SUN_DATA_H
#define BW_PORT_SUN_DATA_H

#include "types.h"

/* n bytes from `at` on into out: 0, or -1 (engine/world/shade/sun_sheet.h, ShadeSunRead). */
int bw_sun_data(u32 at, void *out, u32 n);

#endif
