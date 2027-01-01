/*
 * patches: src/game/ov036/scrcmd_proc_fld.c SCRCMD_PROC_FLD_BuildItemListByBadges SCRCMD_PROC_FLD_BuildItemListFixed SCRCMD_PROC_FLD_SetItemSlot SCRCMD_PROC_FLD_ShowTmBuyConfirm
 *
 * A mod's shop lists (sdk/shops.h, eidos/tables/shops.txt), and the numbers
 * of the TMs it adds.  Black's is stubs/ov/patch_ov021_scrcmd_proc_fld.c.
 * This game reads a mart's list from a file (a/2/8/2, the counts a/2/8/3),
 * has two lists for Battle Points and a third kind of shop, the move tutors.
 *
 * symbols:
 *   sShopSizeByBadges  0x021D093C  data  ov036
 *   sFixedShopItemCounts  0x021D0918  data  ov036
 *   sFixedShopItems  0x021D5160  data  ov036
 *
 * The shop's work (ov036 scrcmd_proc_fld_types.h, ShopWork) is copied up to
 * the members these functions read and write.
 */

#include <stddef.h>

#include "shops.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;

struct MsgBank;
struct BmpWin;
struct WordSet;
struct Strbuf;
struct U16Vec;

typedef struct ShopItem {
    u16 itemId;
    u16 pad02;
    s32 price;
} ShopItem;

typedef struct ShopWork {
    u8 state;                       /* 0x000 */
    u8 nextState;
    u8 pad02[2];
    u16 heapId;                     /* 0x004 */
    u8 pad06[2];
    void *fontInfo;                 /* 0x008 */
    void *moneyData;
    void *bagData;                  /* 0x010 */
    void *recordData;
    void *battlePointData;          /* 0x018 */
    void *keySave;
    ShopItem items[45];             /* 0x020 */
    u16 itemCount;                  /* 0x188 */
    u8 listKind;                    /* 0x18A: 1 machines, 2 the tutors' moves */
    u8 currency;
    void *windows[7];               /* 0x18C */
    void *itemSlots;                /* 0x1A8 */
    void *yesNoMenu;
    void *shopMsgBank;              /* 0x1B0 */
    void *itemMsgBank;
    void *wordSet;                  /* 0x1B8 */
    void *priceFormat;
    void *textBuffer;               /* 0x1C0 */
    void *cancelText;               /* 0x1C4: a machine's row, "No. [n] [move]" */
} ShopWork;

#define SHOP_CHECK(name, cond) typedef char shop_check_##name[(cond) ? 1 : -1]
SHOP_CHECK(room, sizeof(((ShopWork *)0)->items) / sizeof(ShopItem) >= BW_SHOP_ITEMS);
SHOP_CHECK(count, sizeof(void *) != 4 || offsetof(ShopWork, itemCount) == 0x188);
SHOP_CHECK(slots, sizeof(void *) != 4 || offsetof(ShopWork, itemSlots) == 0x1A8);
SHOP_CHECK(text, sizeof(void *) != 4 || offsetof(ShopWork, cancelText) == 0x1C4);

#define SHOP_WIN_MESSAGE 6
#define PM_LANG_HALF_WIDTH_DIGITS 1
#define HEAP_TAIL(heap) ((heap) | 0x8000)
#define BANK_ITEM_NAMES 0x40
#define ARC_SHOP_LISTS 0x11A
#define ARC_SHOP_COUNTS 0x11B

struct BmpMenuWork {
    const void *text;
    u32 value;
};

extern u8 sShopSizeByBadges[];
extern u8 sFixedShopItemCounts[];
extern ShopItem *sFixedShopItems[];

extern void *ARC_TOOL_LoadMember(u32 arcId, u32 fileId, u16 heapId);
extern void GFL_HEAP_Free(void *ptr);
extern struct MsgBank *MSGDATA_CreateFromArchive(u32 resident, u32 arcId, u16 fileId, u32 heapId);
extern u32 MSGDATA_Delete(struct MsgBank *bank);
extern void *BMP_MENUWORK_Create(u32 count, u32 heapId);
extern void BMP_MENUWORK_AddMsgItem(struct BmpMenuWork *items, struct MsgBank *bank, u32 msgId, u32 param, u32 heapId);
extern void BMP_MENUWORK_AddStrItem(struct BmpMenuWork *items, const struct U16Vec *src, u32 param, u32 heapId);
extern u32 FILE_UTIL_IsMachineItem(u32 id);
extern u32 FILE_UTIL_GetItemParam(u32 item, u32 sel, u32 heap);
extern u16 FILE_UTIL_GetMachineMove(u16 machineId);
extern u32 GPOWER_ApplyShopPrice(u32 price);
extern void WORDSET_SetSlotFromMsgCB(struct WordSet *words, u32 slot, u32 entryIndex);
extern void WORDSET_SetSlotNumber(struct WordSet *words, u32 slot, u32 number, u32 topDigitIndex, u32 padMode,
                                  u32 isHalfWidth);
extern void WORDSET_CopyTaggedText(struct WordSet *words, struct Strbuf *dst, struct Strbuf *src);
extern void SCRCMD_PROC_FLD_PrepareMessageWindow(struct BmpWin *window);
extern void SCRCMD_PROC_FLD_ShowMessage(ShopWork *shop, u32 messageId);
/* sdk/machines.c */
extern u32 bw_machine_shop_number(u32 item);
void SCRCMD_PROC_FLD_SetItemSlot(ShopWork *shop, u32 index, u8 mode, u32 item, struct MsgBank *messageData);
u32 SCRCMD_PROC_FLD_LoadItemRows(ShopItem *items, int count);

void SCRCMD_PROC_FLD_BuildItemListByBadges(ShopWork *shop, u32 shopId, u32 fileId, u32 badges)
{
    struct MsgBank *messageData = MSGDATA_CreateFromArchive(0, 2, BANK_ITEM_NAMES, shop->heapId);
    const u32 file = shopId == 0xFF ? sShopSizeByBadges[badges] : fileId + 6;
    u8 *counts = NULL;
    u16 *own = NULL;
    const u16 *items;
    /* (a mod's list for it, else the game's) */
    int i, count = bw_shop_mart((int)file, &items);

    if (count < 0) {
        counts = ARC_TOOL_LoadMember(ARC_SHOP_COUNTS, 0, HEAP_TAIL(shop->heapId));
        own = ARC_TOOL_LoadMember(ARC_SHOP_LISTS, file, HEAP_TAIL(shop->heapId));
        items = own;
        count = counts[file];
    }
    if (FILE_UTIL_IsMachineItem(items[0])) {
        shop->listKind = 1;
    }
    shop->itemSlots = BMP_MENUWORK_Create((u32)count + 1, shop->heapId);
    for (i = 0; i < count; i++) {
        const u16 item = items[i];

        SCRCMD_PROC_FLD_SetItemSlot(shop, (u32)i, shop->listKind, item, messageData);
        shop->items[i].itemId = item;
        shop->items[i].price = (s32)GPOWER_ApplyShopPrice(FILE_UTIL_GetItemParam(item, 0, shop->heapId));
    }
    shop->itemCount = (u16)i;
    SCRCMD_PROC_FLD_LoadItemRows(shop->items, shop->itemCount);
    BMP_MENUWORK_AddMsgItem((struct BmpMenuWork *)shop->itemSlots + i, shop->shopMsgBank, 0xB, (u32)-2, shop->heapId);
    if (own != NULL) {
        GFL_HEAP_Free(own);
        GFL_HEAP_Free(counts);
    }
    MSGDATA_Delete(messageData);
}

void SCRCMD_PROC_FLD_BuildItemListFixed(ShopWork *shop, u32 tableIndex)
{
    struct MsgBank *msgBank = MSGDATA_CreateFromArchive(0, 2, BANK_ITEM_NAMES, shop->heapId);
    const u16 *items = NULL;
    const s32 *prices = NULL;
    const ShopItem *table = NULL;
    int row, itemCount = bw_shop_bp((int)tableIndex, &items, &prices);

    if (itemCount < 0) {
        table = sFixedShopItems[tableIndex];
        itemCount = sFixedShopItemCounts[tableIndex];
    }
    shop->itemSlots = BMP_MENUWORK_Create((u32)itemCount + 1, shop->heapId);
    for (row = 0; row < itemCount; row++) {
        const u16 item = table != NULL ? table[row].itemId : items[row];

        SCRCMD_PROC_FLD_SetItemSlot(shop, (u32)row, shop->listKind, item, msgBank);
        shop->items[row].itemId = item;
        shop->items[row].price = table != NULL ? table[row].price : prices[row];
    }
    shop->itemCount = (u16)row;
    BMP_MENUWORK_AddMsgItem((struct BmpMenuWork *)shop->itemSlots + row, shop->shopMsgBank, 0xB, (u32)-2, shop->heapId);
    MSGDATA_Delete(msgBank);
}

/* The digits a TM number takes: 2, 3 from TM100 (a mod's). */
static u32 tm_digits(u32 number)
{
    return number >= 100 ? 3 : 2;
}

void SCRCMD_PROC_FLD_SetItemSlot(ShopWork *shop, u32 index, u8 mode, u32 item, struct MsgBank *messageData)
{
    struct BmpMenuWork *slot = (struct BmpMenuWork *)shop->itemSlots + index;

    if (mode == 1 || mode == 2) {
        if (mode == 1) {
            const u32 number = bw_machine_shop_number(item);

            WORDSET_SetSlotNumber(shop->wordSet, 0, number, tm_digits(number), 2, PM_LANG_HALF_WIDTH_DIGITS);
            item = FILE_UTIL_GetMachineMove((u16)item);
        }
        WORDSET_SetSlotFromMsgCB(shop->wordSet, 1, item);
        WORDSET_CopyTaggedText(shop->wordSet, shop->textBuffer, shop->cancelText);
        BMP_MENUWORK_AddStrItem(slot, shop->textBuffer, index, shop->heapId);
    } else {
        BMP_MENUWORK_AddMsgItem(slot, messageData, item, index, shop->heapId);
    }
}

void SCRCMD_PROC_FLD_ShowTmBuyConfirm(ShopWork *shop, u32 messageId, u16 itemId, u32 price)
{
    const u32 number = bw_machine_shop_number(itemId);

    SCRCMD_PROC_FLD_PrepareMessageWindow(shop->windows[SHOP_WIN_MESSAGE]);
    WORDSET_SetSlotNumber(shop->wordSet, 0, number, tm_digits(number), 2, PM_LANG_HALF_WIDTH_DIGITS);
    WORDSET_SetSlotFromMsgCB(shop->wordSet, 1, FILE_UTIL_GetMachineMove(itemId));
    WORDSET_SetSlotNumber(shop->wordSet, 2, price, 5, 0, PM_LANG_HALF_WIDTH_DIGITS);
    SCRCMD_PROC_FLD_ShowMessage(shop, messageId);
}
