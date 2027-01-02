/*
 * games/bw2/ui/sets/shop/shop.c -- what this game's shop (ov036
 * scrcmd_proc_fld.c) has of its own: the move tutors, who take shards.
 */

#include "game_mem.h"
#include "shop.h"

/* ShopTask, the ShopWork in it at 8 */
#define T_LISTKIND 0x192u       /* u8: SHOP_LIST_*                             */
#define T_CURRENCY 0x193u       /* u8: SHOP_CURRENCY_*                         */
#define T_TUTOR    0x23Cu       /* u32: which tutor                            */

enum { LIST_ITEMS, LIST_MACHINES, LIST_MOVES };
enum { CURRENCY_MONEY, CURRENCY_BATTLE_POINTS, CURRENCY_SHARDS };

/* SHOP_STATE_*: two states of the tutors stand before the bonus */
enum { STATE_BUY_MOVE = 9, STATE_TEACH_MOVE, STATE_BONUS_ITEM, STATE_MESSAGE_WAIT, STATE_EXIT };

extern void *bw_dsref_ov036_sShopTutorCurrencyItems __attribute__((weak));     /* u16[4] */

int shop_state(int state)
{
    switch (state) {
    case STATE_BUY_MOVE:
    case STATE_TEACH_MOVE:
    case STATE_MESSAGE_WAIT:
        return S_MESSAGE;
    case STATE_BONUS_ITEM:
        return S_BONUS;
    default:
        return state >= STATE_EXIT ? S_EXIT : state;
    }
}

void shop_trade(Shop *s)
{
    const u32 currency = rd8(s->t, T_CURRENCY), kind = rd8(s->t, T_LISTKIND), tutor = rd32(s->t, T_TUTOR);

    s->tm = kind == LIST_MACHINES;
    s->moves = kind == LIST_MOVES;
    s->pays = currency == CURRENCY_BATTLE_POINTS ? SHOP_PAYS_BP : currency == CURRENCY_SHARDS ? SHOP_PAYS_ITEM : SHOP_PAYS_MONEY;
    if (s->pays == SHOP_PAYS_ITEM && tutor < 4u && &bw_dsref_ov036_sShopTutorCurrencyItems != NULL
        && bw_dsref_ov036_sShopTutorCurrencyItems != NULL) {
        s->pay_item = rd16(bw_dsref_ov036_sShopTutorCurrencyItems, 2u * tutor);
    }
}
