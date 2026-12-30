/*
 * games/bw2/ui/sets/access/shop_words.c -- the spoken words of this game's move
 * tutors (menus_shop.c): their list holds moves and they take shards.
 */
#include <stdio.h>

#include "game_mem.h"
#include "game_text.h"

/* ShopTask, the ShopWork in it at 8 */
#define T_HEAP     0x0Cu        /* u16                                         */
#define T_BAG      0x18u
#define T_LISTKIND 0x192u       /* u8: SHOP_LIST_*                             */
#define T_CURRENCY 0x193u       /* u8: SHOP_CURRENCY_*                         */
#define T_TUTOR    0x23Cu       /* u32: which tutor                            */

enum { LIST_MOVES = 2, CURRENCY_SHARDS = 2, TUTORS = 4 };

extern void *bw_dsref_ov036_sShopTutorCurrencyItems __attribute__((weak));     /* u16[4] */
extern u16   MYITEM_SAVEDATA_GetItemCountByID(void *bag, u16 item, u16 heap) __attribute__((weak));

int acc_shop_shards(const u8 *t);
u32 acc_shop_shards_had(const u8 *t);
void acc_shop_shards_text(const u8 *t, u32 n, char *out, int cap);
int acc_shop_moves(const u8 *t);

static u32 shard_item(const u8 *t)
{
    const u32 tutor = rd32(t, T_TUTOR);

    if (tutor >= TUTORS || &bw_dsref_ov036_sShopTutorCurrencyItems == NULL || bw_dsref_ov036_sShopTutorCurrencyItems == NULL) {
        return 0;
    }
    return rd16(bw_dsref_ov036_sShopTutorCurrencyItems, 2u * tutor);
}

int acc_shop_shards(const u8 *t)
{
    return rd8(t, T_CURRENCY) == CURRENCY_SHARDS;
}

int acc_shop_moves(const u8 *t)
{
    return rd8(t, T_LISTKIND) == LIST_MOVES;
}

u32 acc_shop_shards_had(const u8 *t)
{
    const u32 item = shard_item(t);

    return item != 0 && MYITEM_SAVEDATA_GetItemCountByID != NULL && rdp(t, T_BAG) != NULL
           ? MYITEM_SAVEDATA_GetItemCountByID(rdp(t, T_BAG), (u16)item, rd16(t, T_HEAP)) : 0;
}

/* "Red Shard x4" */
void acc_shop_shards_text(const u8 *t, u32 n, char *out, int cap)
{
    char name[64];

    snprintf(out, (size_t)cap, "%s x%u", ui_item_full_name(shard_item(t), name, (int)sizeof name), (unsigned)n);
}
