/*
 * games/bw2/ui/sets/bag/bag.c -- what this game's Bag (ov142 "ITEMMENU") has
 * of its own: the Free Space pocket, whose items the other pockets leave out,
 * and the lists to sort a pocket and to filter that one.
 */

#include "game_mem.h"
#include "game_text.h"
#include "bag.h"

#define WEAK __attribute__((weak))

/* ItemMenuWork (src/game/ov142/itemmenu_types.h) */
#define W_TASKFN      0x4FCu
#define W_ACTIONS     0x848u    /* u32[5]                                      */
#define W_SORTS       0x85Cu    /* u32[5]                                      */
#define W_FILTERS     0x870u    /* u32[7]                                      */
#define W_LIST        0x8C8u    /* ItemMenuFreeSpaceList                       */

#define FREE_SPACE    5
#define NOT_ON_Y      0xFFu
#define MSG_ALL       0x90      /* the filter list: everything                 */
#define MSG_CANCEL    8

extern u32 ov142_ITEMMENU_CountListedSlots(void *list, u32 pocket) WEAK;
extern u16 *ov142_ITEMMENU_GetListedSlot(void *list, u16 pocket, u16 index) WEAK;
extern int ov142_ITEMMENU_CountFilterActions(void *work) WEAK;
extern int ov142_ITEMMENU_IsDowsingOn(void *work) WEAK;
extern void ov142_ITEMMENU_TaskSortMenuInput(void *) WEAK;
extern void ov142_ITEMMENU_TaskFilterMenuInput(void *) WEAK;
extern u32 ITEM_GetRegisterFlagId(u32 id) WEAK;

/* sActionMsgIds, the table of ITEMMENU_OpenSortMenu */
static const u8 k_action_msg[13] = { 0, 6, 16, 1, 2, 18, 3, 5, 145, 146, 8, 87, 0 };
static const u8 k_sort_msg[6] = { 0x98, 0x9C, 0x99, 0x9A, 0x9B, MSG_CANCEL };

static int task_is(const void *work, void (*fn)(void *))
{
    return fn != NULL && rdp(work, W_TASKFN) == (void *)fn;
}

int bag_pocket_count(const void *work, int pocket)
{
    return (int)ov142_ITEMMENU_CountListedSlots((u8 *)work + W_LIST, (u32)pocket);
}

const u16 *bag_pocket_slot(const void *work, int pocket, int index)
{
    return ov142_ITEMMENU_GetListedSlot((u8 *)work + W_LIST, (u16)pocket, (u16)index);
}

int bag_menu_of_kinds(const void *work)
{
    return task_is(work, ov142_ITEMMENU_TaskSortMenuInput) || task_is(work, ov142_ITEMMENU_TaskFilterMenuInput);
}

int bag_menu_words(const void *work, int n, const char **label)
{
    const int sort = task_is(work, ov142_ITEMMENU_TaskSortMenuInput), filter = task_is(work, ov142_ITEMMENU_TaskFilterMenuInput);
    int i;

    n = n > (filter ? 7 : 5) ? (filter ? 7 : 5) : n;
    for (i = 0; i < n; i++) {
        const u32 id = rd32(work, (sort ? W_SORTS : filter ? W_FILTERS : W_ACTIONS) + 4u * (u32)i);

        if (sort) {
            label[i] = bag_msg(work, k_sort_msg[id < 6u ? id : 5u]);
        } else if (filter) {
            label[i] = id < FREE_SPACE ? bag_pocket_name((int)id) : bag_msg(work, id == 5u ? MSG_ALL : MSG_CANCEL);
        } else if (id == 0u && ov142_ITEMMENU_IsDowsingOn((void *)work)) {
            label[i] = bag_msg(work, 0xA0);         /* it is switched on: the word for switching it off */
        } else {
            label[i] = bag_msg(work, k_action_msg[id < 13u ? id : 10u]);
        }
    }
    return n;
}

int bag_registrable(u32 id)
{
    return ITEM_GetRegisterFlagId != NULL && ITEM_GetRegisterFlagId(id) != NOT_ON_Y;
}

/* START: a pocket's order, or what Free Space shows. */
int bag_sorts(const BagView *v)
{
    return v->pocket != FREE_SPACE ? v->count > 1 : ov142_ITEMMENU_CountFilterActions(v->work) > 2;
}
