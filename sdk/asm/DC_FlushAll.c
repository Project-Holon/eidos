/*
 * sdk/asm/DC_FlushAll.c -- DC_FlushAll at 0x02086284.
 *
 * Replaces the asm body in src/game/arm9/os_cache.c (TwlSDK os_cache.o):
 *
 *     mov r12, #0
 *     mov r1, #0                   the cache set (bits 30 and 31)
 *   set:
 *     mov r0, #0                   the line in the set
 *   line:
 *     orr r2, r1, r0
 *     mcr p15, 0, r12, c7, c10, 4  drain the write buffer
 *     mcr p15, 0, r2, c7, c14, 2   clean and invalidate that line (set/way)
 *     add r0, r0, #0x20; cmp r0, #0x400; blt line
 *     add r1, r1, #0x40000000; cmp r1, #0; bne set
 *     bx  lr
 *
 * void DC_FlushAll(void).  It writes every dirty line of the ARM946E-S data
 * cache back and empties the cache.  The host's memory is coherent and
 * nothing caches the emulated address space, so the function does nothing,
 * as DC_FlushRange (func_020862F0.c) does nothing for a range.
 *
 * The Tag Log calls it after it has loaded its graphics
 * (ov032/beacon_view.c BEACON_VIEW_LoadGraphics).  With no replacement here
 * the boot's stub for the asm body stopped the game there.
 */

#include "asmsdk.h"

void DC_FlushAll(void)
{
}
