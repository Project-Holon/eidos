/*
 * patches: src/game/ov142/itemmenu.c ITEMMENU_BuildActionList ITEMMENU_CountListedSlots ITEMMENU_AddFreeSpaceItem ITEMMENU_InitFreeSpaceList ITEMMENU_SortFreeSpaceByName
 *
 * The Bag's lists and the items mods add.  The game keeps a byte for each of
 * its 639 items (isInPocket) and a 639-entry name-order table
 * (gFreeSpaceItemNameOrder): past their end for an added item.  With extended
 * Free Space flags in games/bw2/items.c, added items can be moved into and out
 * of the Free Space: InitFreeSpaceList scans the 5 pockets instead of 0..638,
 * CountListedSlots checks FindSlotInPocket for added items, and
 * SortFreeSpaceByName guards gFreeSpaceItemNameOrder.
 *
 * symbols:
 *   FILE_UTIL_GetItemRecordParam  0x02026820  thumb  arm9
 *   FILE_UTIL_LoadItemRecord  0x02026740  thumb  arm9
 *   GFL_HEAP_Alloc  0x0203A1FC  thumb  arm9
 *   GFL_HEAP_Free  0x0203A24C  thumb  arm9
 *   ITEMMENU_CheckItemFilter  0x0219BF04  thumb  ov142
 *   ITEMMENU_CompareFreeSpaceEntries  0x021A03D4  thumb  ov142
 *   ITEMMENU_FilterFreeSpaceList  0x021A063C  thumb  ov142
 *   ITEMMENU_GetCursorIndex  0x02199978  thumb  ov142
 *   ITEMMENU_GetSlot  0x02199928  thumb  ov142
 *   ITEMMENU_IsCheckModeAllowed  0x0219D43C  thumb  ov142
 *   ITEMMENU_IsItemRegistered  0x0219C0E8  thumb  ov142
 *   ITEM_IsNotJohtoBall  0x02026C14  thumb  arm9
 *   MATH_QSort  0x02077A4C  arm  arm9
 *   MYITEM_SAVEDATA_CountUsedSlotsInPocket  0x020084F8  thumb  arm9
 *   MYITEM_SAVEDATA_FindSlotInPocket  0x02008798  thumb  arm9
 *   MYITEM_SAVEDATA_GetFreeSpaceFlag  0x02008308  thumb  arm9
 *   MYITEM_SAVEDATA_GetOwnedFlags  0x0200891C  thumb  arm9
 *   MYITEM_SAVEDATA_GetPocketSlots  0x0200896C  thumb  arm9
 *   MYITEM_SAVEDATA_IsInFreeSpace  0x02008338  thumb  arm9
 *   MYITEM_SAVEDATA_SetInFreeSpace  0x020083C0  thumb  arm9
 *   gFreeSpaceItemNameOrder  0x021A1138  data  ov142  a2
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef int s32;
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

typedef struct SortEntry {
    Entry entry;
    u32 key;
} SortEntry;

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

extern const u16 gFreeSpaceItemNameOrder[ITEMS];
extern u32 FILE_UTIL_GetItemRecordParam(void *record, u32 param);
extern void *FILE_UTIL_LoadItemRecord(u32 item, u32 which, u32 heap);
extern void *GFL_HEAP_Alloc(u32 heap, u32 size, int clear, const char *file, int line);
extern void GFL_HEAP_Free(void *p);
extern void ITEMMENU_CheckItemFilter(Work *work, void *record, u16 *item, u8 *actions);
extern int ITEMMENU_CompareFreeSpaceEntries(const void *a, const void *b);
extern void ITEMMENU_FilterFreeSpaceList(List *list, u16 filter);
extern int ITEMMENU_GetCursorIndex(Work *work);
extern BagSlot *ITEMMENU_GetSlot(Work *work, int index);
extern int ITEMMENU_IsCheckModeAllowed(Work *work, int pocket);
extern int ITEMMENU_IsItemRegistered(Work *work, int item);
extern int ITEM_IsNotJohtoBall(u16 item);
extern void MATH_QSort(void *base, u32 count, u32 size, int (*cmp)(const void *, const void *), void *buf);
extern u32 MYITEM_SAVEDATA_CountUsedSlotsInPocket(void *bag, u32 pocket);
extern BagSlot *MYITEM_SAVEDATA_FindSlotInPocket(void *bag, u16 pocket, u16 item);
extern int MYITEM_SAVEDATA_GetFreeSpaceFlag(void *bag, u16 item);
extern void MYITEM_SAVEDATA_GetOwnedFlags(void *bag, u8 *owned);
extern BagSlot *MYITEM_SAVEDATA_GetPocketSlots(void *bag, u32 pocket, u32 *max);
extern int MYITEM_SAVEDATA_IsInFreeSpace(void *bag, u16 item);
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
    actions[3] = work->currentPocket != (int)FREE_SPACE ? 8 : 9;
    actions[4] = 10;
    GFL_HEAP_Free(record);
}

/* Collects the items of the Free Space pocket across all five bag pockets (including added items). */
void ITEMMENU_InitFreeSpaceList(List *list, void *bag, u32 filter, u16 heapId)
{
    u32 pocket, slots, i, count = 0;

    list->bag = bag;
    list->heapId = heapId;
    for (i = 0; i < ITEMS; i++) {
        list->entries[i].itemId = 0;
        list->entries[i].pocket = 6;
        list->entries[i].isShown = 0;
    }
    for (pocket = 0; pocket < FREE_SPACE && count < ITEMS; pocket++) {
        const BagSlot *items = MYITEM_SAVEDATA_GetPocketSlots(list->bag, pocket, &slots);

        for (i = 0; i < slots && count < ITEMS; i++) {
            const u16 id = items[i].itemId;

            if (id != 0 && MYITEM_SAVEDATA_IsInFreeSpace(list->bag, id)) {
                list->entries[count].itemId = id;
                list->entries[count].pocket = (u16)pocket;
                list->entries[count].isShown = 1;
                count++;
            }
        }
    }
    list->emptySlot.itemId = 0;
    list->emptySlot.quantity = 0;
    ITEMMENU_FilterFreeSpaceList(list, (u16)filter);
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

            if (e->itemId != 0 && e->isShown == 1) {
                int owned = e->itemId < ITEMS ? (int)list->isInPocket[e->itemId]
                                              : MYITEM_SAVEDATA_FindSlotInPocket(list->bag, e->pocket, e->itemId) != 0;

                count += owned != 0;
            }
        }
    }
    return count;
}

void ITEMMENU_AddFreeSpaceItem(List *list, u32 item, s16 pocket)
{
    int i;

    if (item == 0) {
        return;
    }
    for (i = 0; i < ITEMS; i++) {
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

void ITEMMENU_SortFreeSpaceByName(List *list)
{
    SortEntry *sort;
    s32 count, i;

    count = (s32)MYITEM_SAVEDATA_CountUsedSlotsInPocket(list->bag, FREE_SPACE);
    if (count > ITEMS) {
        count = ITEMS;
    }
    sort = (SortEntry *)GFL_HEAP_Alloc(list->heapId, (u32)(sizeof(SortEntry) * ITEMS), 0, "bag_item.c", 525);
    for (i = 0; i < count; i++) {
        const u16 id = list->entries[i].itemId;
        const u32 order = id < ITEMS ? (u32)gFreeSpaceItemNameOrder[id] : (0x8000u + (u32)(id - ITEMS));

        sort[i].key = (u32)id + (order << 16);
        sort[i].entry = list->entries[i];
    }
    MATH_QSort(sort, (u32)count, sizeof(SortEntry), ITEMMENU_CompareFreeSpaceEntries, 0);
    for (i = 0; i < count; i++) {
        list->entries[i] = sort[i].entry;
    }
    GFL_HEAP_Free(sort);
}
