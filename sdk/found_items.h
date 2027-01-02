/*
 * sdk/found_items.h -- what the game's own dice give in the field, from a
 * mod's tables: the items of Pickup (pickup.txt), the special spots, which are
 * the shaking grass, dust clouds, ripples and shadows (special_spots.txt), and
 * in Black 2 and White 2 the Hidden Grottoes (grottoes.txt).
 * docs/game-tables.md describes the three files.
 *
 * Without a line of a mod each function answers what the game gave it, and the
 * game's functions that ask (stubs/ov/patch_ov092_event_battle_return.c,
 * patch_ov021_effect_encount.c; games/bw2/ov/patch_ov036_effect_encount.c,
 * patch_ov036_hidden_hollow.c) roll as they always did.
 */
#ifndef BW_PORT_FOUND_ITEMS_H
#define BW_PORT_FOUND_ITEMS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Read every enabled mod's tables again; a line that does not read is said on
 * stderr and left out.  A later mod's line wins. */
void bw_found_load(void);
void bw_found_clear(void);

/* One line of a table (0 pickup.txt, 1 special_spots.txt, 2 grottoes.txt): 0
 * read, 1 nothing on the line, -1 refused with `why`. */
enum { BW_FOUND_PICKUP, BW_FOUND_SPOTS, BW_FOUND_GROTTOES, BW_FOUND_FILES };
int bw_found_parse_line(int file, const char *line, char *why, int why_size);

/* The item at `place` (0 first) of Pickup's common (rare 0) or rare list. */
#define BW_PICKUP_COMMON 18u
#define BW_PICKUP_RARE   11u
int bw_pickup_item(int rare, u32 place, int item);

/* The steps before a special spot is rolled for, and the chance in percent. */
u32 bw_spot_steps(u32 own);
u32 bw_spot_chance(u32 own);

/* The items of a list, one as likely as the next: how many there are, 0 when no
 * mod has a line for it, and the i-th. */
enum { BW_SPOT_DUST, BW_SPOT_DUST_RARE, BW_SPOT_DUST_LAST, BW_SPOT_SHADOW, BW_SPOT_SHADOW_RARE, BW_SPOT_LISTS };
u32 bw_spot_items(int list);
u32 bw_spot_item(int list, u32 i);

/* The Hidden Grottoes: every how many steps an empty one may fill, the chance in
 * percent, and how likely each of the eleven kinds is in grotto 0 to 19: their
 * sum, with the eleven in `w`, or 0 when no mod has a line for it. */
#define BW_GROTTOES      20u
#define BW_GROTTO_KINDS  11u     /* 3 Pokemon, 4 items in balls, 4 hidden items */
u32 bw_grotto_steps(u32 own);
u32 bw_grotto_chance(u32 own);
u32 bw_grotto_kinds(u32 grotto, u32 w[BW_GROTTO_KINDS]);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_FOUND_ITEMS_H */
