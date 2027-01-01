/*
 * games/bw2/items.c -- the Bag pocket of an item.
 *
 * Black asks the item's record (a/0/2/4: the four bits from bit 7 of the
 * u16 at 8).  Black 2 has a table of 639 pockets in the program
 * (sItemPockets) instead, and reads past its end for an item a mod adds.
 * The records say the same as the table for every item of the game, in both
 * versions, so here they are asked for all: an added item goes into the
 * pocket its record names, and so does one of the game's a mod moves.
 *
 * The Free Space.  The save has a bit for each item kept there, 21 words of
 * them, and the Bag's work a byte for each of the 639 items: an added item
 * has no place in either.  It always stays in its own pocket.
 */

#include <stdlib.h>
#include <string.h>

#include "bw_limits.h"
#include "game_numbers.h"
#include "mods.h"
#include "port.h"
#include "types.h"

struct MyItem;

#define ITEM_RECORDS "a/0/2/4"
#define ITEM_BYTES   36u

static u8 *g_pockets;           /* an item's pocket, read with the first question */
static u32 g_pocket_count;

void bw2_items_reset(void)
{
    free(g_pockets);
    g_pockets = NULL;
    g_pocket_count = 0;
}

static void read_pockets(void)
{
    const u32 count = bw_limit_get(BW_PORT_LIMIT_ITEM_LAST) + 1u;
    BwArcFile arc;
    u32 i;

    g_pockets = (u8 *)calloc(count, 1);
    if (g_pockets == NULL || bw_arc_open(&arc, ITEM_RECORDS) != 0) {
        return;
    }
    g_pocket_count = count;
    for (i = 0; i < count && i < arc.count; i++) {
        u8 record[ITEM_BYTES + 4u];

        if (bw_arc_read_member(&arc, i, record, sizeof record) >= 10) {
            g_pockets[i] = (u8)((record[8] | record[9] << 8) >> 7 & 15);
        }
    }
    bw_arc_close(&arc);
}

/* The game's own (arm9 myitem_savedata.c). */
u32 MYITEM_SAVEDATA_GetDefaultPocket(u32 item)
{
    if (g_pockets == NULL) {
        read_pockets();
    }
    return item < g_pocket_count ? g_pockets[item] : 0u;
}

/* ---- the Free Space (arm9 myitem_savedata.c, the game's own but for the added items) ---- */

struct BagSlot {
    u16 itemId;
    u16 quantity;
};

#define FREE_SPACE_FLAGS 0x998u         /* struct MyItem's freeSpaceFlags */
#define POCKETS          5u             /* those of the save; 6 is none */

extern u32 MYITEM_SAVEDATA_GetPocket(struct MyItem *bag, u32 pocket, struct BagSlot **slots, u32 *count);
extern u32 MYITEM_SAVEDATA_GetItemPocket(struct MyItem *bag, u16 item);

int MYITEM_SAVEDATA_GetFreeSpaceFlag(struct MyItem *bag, u16 item)
{
    const u32 *flags = (const u32 *)(const void *)((const u8 *)bag + FREE_SPACE_FLAGS);

    return item <= GAME_ITEM_LAST && (flags[item >> 5] & (1u << (item % 32u))) != 0u;
}

void MYITEM_SAVEDATA_MoveBetweenFreeSpace_(struct MyItem *bag, u16 item, int toFreeSpace)
{
    u32 *flags = (u32 *)(void *)((u8 *)bag + FREE_SPACE_FLAGS);

    if (item == 0u || item > GAME_ITEM_LAST) {
        return;
    }
    if (!toFreeSpace) {
        flags[item >> 5] &= ~(1u << (item % 32u));
    } else if (MYITEM_SAVEDATA_GetItemPocket(bag, item) != 6u) {
        flags[item >> 5] |= 1u << (item % 32u);
    }
}

/* `owned`: a byte for each of the game's items. */
void MYITEM_SAVEDATA_GetOwnedFlags(struct MyItem *bag, u8 *owned)
{
    struct BagSlot *slots;
    u32 pocket, count, i;

    memset(owned, 0, GAME_ITEM_LAST + 1u);
    for (pocket = 0; pocket < POCKETS; pocket++) {
        MYITEM_SAVEDATA_GetPocket(bag, pocket, &slots, &count);
        for (i = 0; i < count; i++) {
            if (slots[i].itemId != 0u && slots[i].itemId <= GAME_ITEM_LAST) {
                owned[slots[i].itemId] = 1;
            }
        }
    }
}
