/*
 * games/bw2/items.c -- the Bag pocket of an item, and the Free Space flags
 * for items mods add.
 *
 * Black asks the item's record (a/0/2/4: the four bits from bit 7 of the
 * u16 at 8).  Black 2 has a table of 639 pockets in the program
 * (sItemPockets) instead, and reads past its end for an item a mod adds.
 * The records say the same as the table for every item of the game, in both
 * versions, so here they are asked for all: an added item goes into the
 * pocket its record names, and so does one of the game's a mod moves.
 *
 * The Free Space.  The save has a bit for each of the game's 639 items
 * (21 words at 0x998).  Added items (item > GAME_ITEM_LAST) keep their bits
 * in a sidecar file ("eidos.freespace") through sdk/mod_savedata.c, so the
 * save block keeps its exact vanilla layout while added items can be moved
 * into and out of the Free Space.
 */

#include <stdio.h>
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

/* ---- the Free Space (arm9 myitem_savedata.c, extended for added items) ---- */

struct BagSlot {
    u16 itemId;
    u16 quantity;
};

#define FREE_SPACE_FLAGS 0x998u         /* struct MyItem's freeSpaceFlags */
#define POCKETS          5u             /* those of the save; 6 is none */
#define EXT_MAGIC        0x43505346u    /* "FSPC" */
#define EXT_WORDS        64u            /* 2048 added items past GAME_ITEM_LAST */
#define EXT_ITEMS        (EXT_WORDS * 32u)

extern u32 MYITEM_SAVEDATA_GetPocket(struct MyItem *bag, u32 pocket, struct BagSlot **slots, u32 *count);
extern u32 MYITEM_SAVEDATA_GetItemPocket(struct MyItem *bag, u16 item);
extern int MYITEM_SAVEDATA_IsInFreeSpace(struct MyItem *bag, u16 item);

extern const char *bw_mod_savedata_namespace(void);
extern void bw_mod_savedata_set_namespace(const char *ns);
extern int bw_mod_savedata_load(void *buf, u32 size);
extern int bw_mod_savedata_store(const void *buf, u32 size);

typedef struct FreeSpaceExt {
    u32 magic;
    u32 words;
    u32 bits[EXT_WORDS];
} FreeSpaceExt;

static FreeSpaceExt g_fs_ext;
static int g_fs_loaded;
static int g_fs_on_disk;
static int g_fs_new_game;

static int fs_io(int store)
{
    char prev[80];
    const char *ns = bw_mod_savedata_namespace();
    int rc;

    snprintf(prev, sizeof prev, "%s", ns != NULL ? ns : "");
    bw_mod_savedata_set_namespace("eidos.freespace");
    rc = store ? bw_mod_savedata_store(&g_fs_ext, sizeof g_fs_ext)
               : bw_mod_savedata_load(&g_fs_ext, sizeof g_fs_ext);
    bw_mod_savedata_set_namespace(prev);
    return rc;
}

static void fs_ensure(void)
{
    if (g_fs_loaded) {
        return;
    }
    g_fs_loaded = 1;
    g_fs_on_disk = !g_fs_new_game && fs_io(0) == (int)sizeof g_fs_ext
                   && g_fs_ext.magic == EXT_MAGIC && g_fs_ext.words == EXT_WORDS;
    if (!g_fs_on_disk) {
        memset(&g_fs_ext, 0, sizeof g_fs_ext);
        g_fs_ext.magic = EXT_MAGIC;
        g_fs_ext.words = EXT_WORDS;
    }
}

static int fs_has_any(void)
{
    u32 i;

    for (i = 0; i < EXT_WORDS; i++) {
        if (g_fs_ext.bits[i] != 0u) {
            return 1;
        }
    }
    return 0;
}

void bw_free_space_clear(void)
{
    memset(g_fs_ext.bits, 0, sizeof g_fs_ext.bits);
    g_fs_ext.magic = EXT_MAGIC;
    g_fs_ext.words = EXT_WORDS;
    g_fs_loaded = 1;
}

void bw_free_space_new_game(void)
{
    g_fs_new_game = 1;
    g_fs_loaded = 0;
    g_fs_on_disk = 0;
    memset(g_fs_ext.bits, 0, sizeof g_fs_ext.bits);
}

void bw_free_space_save_loaded(void)
{
    g_fs_new_game = 0;
    g_fs_loaded = 0;
}

void bw_free_space_save(void)
{
    fs_ensure();
    if (g_fs_on_disk || fs_has_any()) {
        g_fs_ext.magic = EXT_MAGIC;
        g_fs_ext.words = EXT_WORDS;
        if (fs_io(1) == 0) {
            g_fs_on_disk = 1;
        }
    }
}

int MYITEM_SAVEDATA_GetFreeSpaceFlag(struct MyItem *bag, u16 item)
{
    const u32 *flags = (const u32 *)(const void *)((const u8 *)bag + FREE_SPACE_FLAGS);

    if (item == 0u) {
        return 0;
    }
    if (item <= GAME_ITEM_LAST) {
        return (flags[item >> 5] & (1u << (item % 32u))) != 0u;
    }
    {
        const u32 idx = (u32)item - (GAME_ITEM_LAST + 1u);

        if (idx >= EXT_ITEMS) {
            return 0;
        }
        fs_ensure();
        return (g_fs_ext.bits[idx >> 5] & (1u << (idx & 31u))) != 0u;
    }
}

void MYITEM_SAVEDATA_MoveBetweenFreeSpace_(struct MyItem *bag, u16 item, int toFreeSpace)
{
    u32 *flags = (u32 *)(void *)((u8 *)bag + FREE_SPACE_FLAGS);

    if (item == 0u) {
        return;
    }
    if (item <= GAME_ITEM_LAST) {
        if (!toFreeSpace) {
            flags[item >> 5] &= ~(1u << (item % 32u));
        } else if (MYITEM_SAVEDATA_GetItemPocket(bag, item) != 6u) {
            flags[item >> 5] |= 1u << (item % 32u);
        }
        return;
    }
    {
        const u32 idx = (u32)item - (GAME_ITEM_LAST + 1u);

        if (idx >= EXT_ITEMS) {
            return;
        }
        fs_ensure();
        if (!toFreeSpace) {
            g_fs_ext.bits[idx >> 5] &= ~(1u << (idx & 31u));
        } else if (MYITEM_SAVEDATA_GetItemPocket(bag, item) != 6u) {
            g_fs_ext.bits[idx >> 5] |= 1u << (idx & 31u);
        }
    }
}

s32 MYITEM_SAVEDATA_CountFreeSpaceItems(struct MyItem *bag)
{
    struct BagSlot *slots;
    u32 pocket, count, i;
    s32 total = 0;

    for (pocket = 0; pocket < POCKETS; pocket++) {
        MYITEM_SAVEDATA_GetPocket(bag, pocket, &slots, &count);
        for (i = 0; i < count; i++) {
            if (slots[i].itemId != 0u && MYITEM_SAVEDATA_IsInFreeSpace(bag, slots[i].itemId)) {
                total++;
            }
        }
    }
    return total;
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
