/*
 * patches: src/game/ov142/itemmenu.c ITEMMENU_BuildActionList ITEMMENU_CountListedSlots ITEMMENU_AddFreeSpaceItem
 *
 * The Bag's lists and the items mods add.  The game keeps a byte for each of
 * its 639 items (isInPocket) and asks it for every item of a pocket: past its
 * end for an added one.  What is in a pocket's slots is in the Bag, so a
 * pocket's rows need no such question; the Free Space holds the game's items
 * only (games/bw2/items.c), and the menu of an added item does not offer it.
 *
 * symbols:
 *   FILE_UTIL_GetItemRecordParam  0x02026820  thumb  arm9
 *   FILE_UTIL_LoadItemRecord  0x02026740  thumb  arm9
 *   GFL_HEAP_Free  0x0203A24C  thumb  arm9
 *   ITEMMENU_CheckItemFilter  0x0219BF04  thumb  ov142
 *   ITEMMENU_GetCursorIndex  0x02199978  thumb  ov142
 *   ITEMMENU_GetSlot  0x02199928  thumb  ov142
 *   ITEMMENU_IsCheckModeAllowed  0x0219D43C  thumb  ov142
 *   ITEMMENU_IsItemRegistered  0x0219C0E8  thumb  ov142
 *   ITEM_IsNotJohtoBall  0x02026C14  thumb  arm9
 *   MYITEM_SAVEDATA_GetFreeSpaceFlag  0x02008308  thumb  arm9
 *   MYITEM_SAVEDATA_GetOwnedFlags  0x0200891C  thumb  arm9
 *   MYITEM_SAVEDATA_GetPocketSlots  0x0200896C  thumb  arm9
 *   MYITEM_SAVEDATA_SetInFreeSpace  0x020083C0  thumb  arm9
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;

#define ITEMS      639                  /* ITEMMENU_ITEM_ID_COUNT */
#define FREE_SPACE 5u                   /* ITEMMENU_POCKET_FREE_SPACE */

typedef struct BagSlot {
    u16 itemId;
    u16 quantity;
} BagSlot;

typedef struct Entry {                  /* ItemMenuFreeSpaceEntry (ov142/itemmenu_types.h) */
    u16 itemId;
    u16 pocket;
    int isShown;
} Entry;

typedef struct List {                   /* ItemMenuFreeSpaceList */
    BagSlot emptySlot;
    void *bag;
    u16 heapId;
    Entry entries[ITEMS];
    u8 isInPocket[ITEMS];
} List;

typedef struct Work {                   /* ItemMenuWork, up to the pocket */
    u8 head[0x54C];
    u16 heapId;
    u8 rest[0x82C - 0x54E];
    int currentPocket;
} Work;

extern u32 FILE_UTIL_GetItemRecordParam(void *record, u32 param);
extern void *FILE_UTIL_LoadItemRecord(u32 item, u32 which, u32 heap);
extern void GFL_HEAP_Free(void *p);
extern void ITEMMENU_CheckItemFilter(Work *work, void *record, u16 *item, u8 *actions);
extern int ITEMMENU_GetCursorIndex(Work *work);
extern BagSlot *ITEMMENU_GetSlot(Work *work, int index);
extern int ITEMMENU_IsCheckModeAllowed(Work *work, int pocket);
extern int ITEMMENU_IsItemRegistered(Work *work, int item);
extern int ITEM_IsNotJohtoBall(u16 item);
extern int MYITEM_SAVEDATA_GetFreeSpaceFlag(void *bag, u16 item);
extern void MYITEM_SAVEDATA_GetOwnedFlags(void *bag, u8 *owned);
extern BagSlot *MYITEM_SAVEDATA_GetPocketSlots(void *bag, u32 pocket, u32 *max);
extern void MYITEM_SAVEDATA_SetInFreeSpace(void *bag, u16 item, int toFreeSpace);

/* What the selected item's menu offers: use, give, toss, register, the Free Space, back.  0xFF: nothing there. */
void ITEMMENU_BuildActionList(Work *work, u8 *actions)
{
    BagSlot *slot = ITEMMENU_GetSlot(work, ITEMMENU_GetCursorIndex(work));
    void *record;
    u8 pocket;

    if (slot == 0 || slot->itemId == 0) {
        return;
    }
    record = FILE_UTIL_LoadItemRecord(slot->itemId, 0, work->heapId);
    pocket = (u8)FILE_UTIL_GetItemRecordParam(record, 5);
    ITEMMENU_CheckItemFilter(work, record, &slot->itemId, actions);
    if (ITEMMENU_IsCheckModeAllowed(work, pocket) == 0 && actions[0] != 2) {
        actions[0] = 0xFF;
    }
    if (FILE_UTIL_GetItemRecordParam(record, 3) == 0) {
        if (ITEM_IsNotJohtoBall(slot->itemId) == 1) {
            actions[1] = 6;
        }
        if (pocket != 2) {
            actions[2] = 3;
        }
    }
    if (FILE_UTIL_GetItemRecordParam(record, 4) != 0) {
        actions[2] = ITEMMENU_IsItemRegistered(work, slot->itemId) == 1 ? 5 : 4;
    }
    if (slot->itemId < ITEMS) {
        actions[3] = work->currentPocket != (int)FREE_SPACE ? 8 : 9;
    }
    actions[4] = 10;
    GFL_HEAP_Free(record);
}

/* Number of rows of a pocket. */
u32 ITEMMENU_CountListedSlots(List *list, u32 pocket)
{
    u32 count = 0, slots, i;

    MYITEM_SAVEDATA_GetOwnedFlags(list->bag, list->isInPocket);
    if (pocket != FREE_SPACE) {
        const BagSlot *items = MYITEM_SAVEDATA_GetPocketSlots(list->bag, pocket, &slots);

        for (i = 0; i < slots; i++) {
            count += items[i].itemId != 0 && !MYITEM_SAVEDATA_GetFreeSpaceFlag(list->bag, items[i].itemId);
        }
    } else {
        for (i = 0; i < ITEMS; i++) {
            const Entry *e = &list->entries[i];

            count += e->itemId != 0 && list->isInPocket[e->itemId] && e->isShown == 1;
        }
    }
    return count;
}

void ITEMMENU_AddFreeSpaceItem(List *list, u32 item, s16 pocket)
{
    int i;

    if (item >= ITEMS) {
        return;
    }
    for (i = 0; i <= 0x266; i++) {
        Entry *e = &list->entries[i];

        if (e->itemId == 0) {
            MYITEM_SAVEDATA_SetInFreeSpace(list->bag, (u16)item, 1);
            e->itemId = (u16)item;
            e->pocket = (u16)pocket;
            e->isShown = 1;
            return;
        }
    }
}
