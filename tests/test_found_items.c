/*
 * tests/test_found_items.c -- the tables of Pickup, the special spots and the
 * Hidden Grottoes (sdk/found_items.h).
 */

#include <stdio.h>
#include <string.h>

#include "found_items.h"
#include "port_test.h"

#define STR2(x) #x
#define STR(x) STR2(x)
#define EQ(got, want) BW_CHECK_EQ("line " STR(__LINE__), (long)(got), (long)(want))

static int line(int file, const char *s)
{
    char why[160] = "";
    const int rc = bw_found_parse_line(file, s, why, sizeof why);

    BW_CHECK_EQ(s, rc < 0, why[0] != '\0');     /* (a refusal says why, and nothing else does) */
    return rc;
}

int main(void)
{
    u32 w[BW_GROTTO_KINDS];

    /* without a line: the game's own */
    bw_found_clear();
    EQ(bw_pickup_item(0, 3, 17), 17);
    EQ(bw_spot_steps(20), 20);
    EQ(bw_spot_chance(10), 10);
    EQ(bw_spot_items(BW_SPOT_DUST), 0);
    EQ(bw_grotto_steps(256), 256);
    EQ(bw_grotto_chance(5), 5);
    EQ(bw_grotto_kinds(0, w), 0);

    EQ(line(BW_FOUND_PICKUP, "common.3 = 288   # an item\r\n"), 0);
    EQ(line(BW_FOUND_PICKUP, "rare.11=53"), 0);
    EQ(bw_pickup_item(0, 2, 80), 288);
    EQ(bw_pickup_item(0, 3, 80), 80);
    EQ(bw_pickup_item(1, 10, 221), 53);
    EQ(bw_pickup_item(0, 10, 221), 221);
    EQ(bw_pickup_item(0, 99, 5), 5);
    EQ(line(BW_FOUND_PICKUP, "# nothing"), 1);
    EQ(line(BW_FOUND_PICKUP, "  \n"), 1);
    EQ(line(BW_FOUND_PICKUP, "common.0 = 5"), -1);
    EQ(line(BW_FOUND_PICKUP, "common.19 = 5"), -1);
    EQ(line(BW_FOUND_PICKUP, "rare.12 = 5"), -1);
    EQ(line(BW_FOUND_PICKUP, "rare.1 = 0"), -1);
    EQ(line(BW_FOUND_PICKUP, "rare.1 = 5 6"), -1);
    EQ(line(BW_FOUND_PICKUP, "rare.1"), -1);

    EQ(line(BW_FOUND_SPOTS, "steps = 0"), 0);
    EQ(line(BW_FOUND_SPOTS, "chance = 100"), 0);
    EQ(bw_spot_steps(20), 0);
    EQ(bw_spot_chance(10), 100);
    EQ(line(BW_FOUND_SPOTS, "chance = x200"), 0);
    EQ(bw_spot_chance(10), 20);
    EQ(bw_spot_chance(70), 100);
    EQ(line(BW_FOUND_SPOTS, "chance = 101"), -1);
    EQ(line(BW_FOUND_SPOTS, "chance = x"), -1);
    EQ(bw_spot_chance(10), 20);
    EQ(line(BW_FOUND_SPOTS, "dust = 72, 73 74,75"), 0);
    EQ(bw_spot_items(BW_SPOT_DUST), 4);
    EQ(bw_spot_item(BW_SPOT_DUST, 3), 75);
    EQ(bw_spot_item(BW_SPOT_DUST, 4), 0);
    EQ(line(BW_FOUND_SPOTS, "dust = 5"), 0);
    EQ(bw_spot_items(BW_SPOT_DUST), 1);
    EQ(line(BW_FOUND_SPOTS, "dust.rare = 80 238"), 0);
    EQ(bw_spot_item(BW_SPOT_DUST_RARE, 1), 238);
    EQ(line(BW_FOUND_SPOTS, "shadow.rare = 571"), 0);
    EQ(bw_spot_items(BW_SPOT_SHADOW), 0);
    EQ(line(BW_FOUND_SPOTS, "dust ="), -1);
    EQ(line(BW_FOUND_SPOTS, "dust = 5x"), -1);
    EQ(line(BW_FOUND_SPOTS, "grass = 5"), -1);

    EQ(line(BW_FOUND_GROTTOES, "steps = 1"), 0);
    EQ(line(BW_FOUND_GROTTOES, "steps = 0"), -1);
    EQ(line(BW_FOUND_GROTTOES, "chance = 100"), 0);
    EQ(bw_grotto_steps(256), 1);
    EQ(bw_grotto_chance(5), 100);
    EQ(line(BW_FOUND_GROTTOES, "4 = 0 0 1 0 0 0 0 0 0 0 1"), 0);
    EQ(bw_grotto_kinds(3, w), 0);
    EQ(bw_grotto_kinds(4, w), 2);
    EQ(line(BW_FOUND_GROTTOES, "all = 1 1 1 0 0 0 0 0 0 0 0"), 0);
    EQ(bw_grotto_kinds(3, w), 3);
    EQ(w[2] == 1 && w[3] == 0, 1);
    EQ(bw_grotto_kinds(4, w), 2);
    EQ(w[10], 1);
    EQ(line(BW_FOUND_GROTTOES, "20 = 1 1 1 0 0 0 0 0 0 0 0"), -1);
    EQ(line(BW_FOUND_GROTTOES, "all = 0 0 0 0 0 0 0 0 0 0 0"), -1);
    EQ(line(BW_FOUND_GROTTOES, "all = 1 1 1"), -1);
    EQ(line(BW_FOUND_GROTTOES, "all = 1 1 1 0 0 0 0 0 0 0"), -1);

    BW_REPORT("test_found_items");
}
