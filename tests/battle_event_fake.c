/*
 * tests/battle_event_fake.c -- the battle's event list for
 * test_battle_terrain.c: the dispatch and the multiplier are the port's
 * own (stubs/ov/patch_ov093_btl_event.c, built here as it is), the rest is
 * a small double of the game's btl_event.c with the same rules: factors in
 * the order of their priority, one that is added in a dispatch does not
 * hear that dispatch, one that runs is only marked for removal, a frame of
 * variables an event.
 */
#include "../stubs/ov/patch_ov093_btl_event.c"

#include <string.h>

struct BtlEventFactorList gBtlEventFactorList;
struct BtlEventVarStack gBtlEventVarStack;

#define FACTORS BTL_EVENT_FACTOR_MAX
struct BtlEventFactor gBtlEventFactorStorage[FACTORS];
#define g_pool gBtlEventFactorStorage

void fake_event_reset(void)
{
    memset(g_pool, 0, sizeof g_pool);
    memset(&gBtlEventFactorList, 0, sizeof gBtlEventFactorList);
    memset(&gBtlEventVarStack, 0, sizeof gBtlEventVarStack);
}

int fake_event_factors(void)
{
    struct BtlEventFactor *f;
    int n = 0;

    for (f = gBtlEventFactorList.head; f != 0; f = f->next) {
        n++;
    }
    return n;
}

struct BtlEventFactor *BTL_EVENT_AddFactor(int factorType, u32 key, int priority, u32 subPriority, u8 ownerId,
                                           const BtlEventHandler *handlers, u16 handlerCount)
{
    struct BtlEventFactor *f = 0, *cur, **at;
    int i;

    for (i = 0; i < FACTORS && f == 0; i++) {
        if (!g_pool[i].active) {
            f = &g_pool[i];
        }
    }
    if (f == 0) {
        return 0;
    }
    memset(f, 0, sizeof *f);
    f->priority = ((7u - (u32)priority) << 24) | subPriority;
    f->factorType = factorType;
    f->handlers = handlers;
    f->handlerCount = handlerCount;
    f->key = (u16)key;
    f->ownerId = ownerId;
    f->pokeId = ownerId;
    f->addDepth = gBtlEventFactorList.dispatchDepth;
    f->active = 1;
    for (at = &gBtlEventFactorList.head, cur = 0; *at != 0 && (*at)->priority >= f->priority; at = &(*at)->next) {
        cur = *at;
    }
    f->next = *at;
    f->prev = cur;
    if (f->next != 0) {
        f->next->prev = f;
    }
    *at = f;
    return f;
}

void BTL_EVENT_RemoveFactor(struct BtlEventFactor *factor)
{
    if (factor == 0 || !factor->active) {
        return;
    }
    if (factor->running) {
        factor->removePending = 1;
        return;
    }
    if (factor == gBtlEventFactorList.head) {
        gBtlEventFactorList.head = factor->next;
    }
    if (factor->prev != 0) {
        factor->prev->next = factor->next;
    }
    if (factor->next != 0) {
        factor->next->prev = factor->prev;
    }
    factor->active = 0;
}

struct BtlEventFactor *BTL_EVENT_FindFactor(int factorType, int ownerId)
{
    struct BtlEventFactor *f;

    for (f = gBtlEventFactorList.head; f != 0; f = f->next) {
        if (f->factorType == factorType && f->ownerId == ownerId && !f->removePending) {
            return f;
        }
    }
    return 0;
}

u16 BTL_EVENT_GetFactorKey(struct BtlEventFactor *factor)
{
    return factor->key;
}

u32 BTL_EVENT_GetFactorWork(struct BtlEventFactor *factor, int index)
{
    return factor->work[index];
}

void BTL_EVENT_SetFactorWork(struct BtlEventFactor *factor, int index, u32 value)
{
    factor->work[index] = value;
}

void fake_event_skip_check(struct BtlEventFactor *factor, BtlEventSkipCheck check)
{
    factor->skipCheck = check;
}

int BTL_EVENT_IsEventBlocked(struct BtlServerFlow *context, struct BtlEventFactor *target, int eventId)
{
    struct BtlEventFactor *f;

    for (f = gBtlEventFactorList.head; f != 0; f = f->next) {
        if (f->skipCheck != 0 && f->skipCheck(f, context, target->factorType, eventId, target->key, target->ownerId)) {
            return 1;
        }
    }
    return 0;
}

void BTL_EVENT_DispatchEventChecked(struct BtlServerFlow *context, int eventId)
{
    struct BtlEventFactor *f;

    gBtlEventFactorList.dispatchDepth++;
    BTL_EVENT_DispatchToFactors(context, eventId, BTL_EVENT_TYPE_ANY, 1);
    if (--gBtlEventFactorList.dispatchDepth == 0) {
        for (f = gBtlEventFactorList.head; f != 0; f = f->next) {
            f->addDepth = 0;
        }
    }
}

int BTL_EVENT_FindVar(struct BtlEventVarStack *stack, int key)
{
    u32 i;

    for (i = stack->frameTop; i < BTL_EVENT_VAR_MAX && stack->keys[i] != 0; i++) {
        if (stack->keys[i] == key) {
            return (int)i;
        }
    }
    return -1;
}

int BTL_EVENT_ClampVar(struct BtlEventVarStack *stack, int index, int value)
{
    (void)stack;
    (void)index;
    return value;
}

void BTL_EVENT_PushVarFrame(int line)
{
    struct BtlEventVarStack *s = &gBtlEventVarStack;

    (void)line;
    while (s->keys[s->frameTop] != 0) {
        s->frameTop++;
    }
    s->keys[s->frameTop++] = 1;
}

void BTL_EVENT_PopVarFrame(int line)
{
    struct BtlEventVarStack *s = &gBtlEventVarStack;
    u32 i;

    (void)line;
    for (i = s->frameTop; i < BTL_EVENT_VAR_MAX && s->keys[i] != 0; i++) {
        s->keys[i] = 0;
    }
    s->keys[--s->frameTop] = 0;
    while (s->frameTop > 0 && s->keys[s->frameTop - 1] != 1) {
        s->frameTop--;
    }
}

static void put_var(int key, __UINTPTR_TYPE__ value, int mode)
{
    struct BtlEventVarStack *s = &gBtlEventVarStack;
    u32 i = s->frameTop;

    while (s->keys[i] != 0 && s->keys[i] != key) {
        i++;
    }
    s->keys[i] = (u16)key;
    s->values[i] = (sptr)value;
    s->modes[i] = (u8)mode;
}

void BTL_EVENT_SetVar(int key, __UINTPTR_TYPE__ value)
{
    put_var(key, value, 0);
}

void BTL_EVENT_SetVarReadOnly(int key, __UINTPTR_TYPE__ value)
{
    put_var(key, value, 4);
}

/* a value the handlers multiply (the game's SetVarMultipliable) */
void fake_event_ratio(int key, int value)
{
    put_var(key, (__UINTPTR_TYPE__)value, 3);
}

sptr BTL_EVENT_GetVar(int key)
{
    int i = BTL_EVENT_FindVar(&gBtlEventVarStack, key);

    return i >= 0 ? gBtlEventVarStack.values[i] : 0;
}

int BTL_EVENT_OverwriteVar(int key, __UINTPTR_TYPE__ value)
{
    int i = BTL_EVENT_FindVar(&gBtlEventVarStack, key);

    if (i < 0 || gBtlEventVarStack.modes[i] > 1) {
        return 0;
    }
    gBtlEventVarStack.values[i] = (sptr)value;
    return 1;
}
