/*
 * sdk/asm/IC_Invalidate.c -- IC_InvalidateAll at 0x02086320 and
 * IC_InvalidateRange at 0x0208632C.
 *
 * Replaces the two asm functions of src/game/arm9/os_cache.c (mcr p15,
 * c7,c5): the ARM9's instruction cache forgets code that changed in memory.
 * The host's code does not lie in the DS memory, so there is nothing to
 * forget.
 */

#include "asmsdk.h"

void IC_InvalidateAll(void)
{
}

void IC_InvalidateRange(void *start, u32 size)
{
    (void)start;
    (void)size;
}
