/*
 * sdk/mi.c -- the MI module shim: the memcpy/memset family.
 *
 * On the DS these are DMA or CPU loops with width and alignment guarantees;
 * on the host they are memcpy and memset.  The width in the SDK name is the
 * *unit* the copy is performed in, not an alignment the caller must honour
 * for the 8-bit forms, so the byte forms take anything and the 16/32-bit
 * forms assume the caller's alignment exactly as the SDK does.
 *
 * MI_CpuCopy8, MI_CpuFill8 and MIi_CpuClear32 are not here: aletheia
 * matches them as asm functions, and sdk/asm/ carries their exact C (the
 * byte forms' unit order, MIi_CpuClear32 rounding the size up).
 *
 * MIi_CpuClearFast appears in the matched tree under its address spelling
 * (func_02082AC0, see src/matched/func_02008AF0.c) with the argument order
 * (value, dest, size); the alias below preserves that order rather than
 * normalising it, because the matched call site is the authority.
 */

#include <string.h>

#include "port.h"
#if defined(__vita__)
#include <stdint.h>

void *bw_ds_try_ptr(u32 addr);       /* sdk/dsmem.c */
extern int bw_vita_mem;              /* sdk/mem_fast.c */
#endif

void MI_CpuCopy16(const void *src, void *dst, u32 size)
{
    memcpy(dst, src, (size_t)size & ~(u32)1);
}

void MI_CpuCopy32(const void *src, void *dst, u32 size)
{
    memcpy(dst, src, (size_t)size & ~(u32)3);
}

void MI_CpuClear8(void *dst, u32 size)
{
    memset(dst, 0, (size_t)size);
}

void MI_CpuFill32(void *dst, u32 value, u32 size)
{
    u8 *p = (u8 *)dst;
    u32 i = 0;

#if defined(__vita__)
    /* The DS's video memory by its number (a scene's start clears all of it):
     * each word was an exception (sdk/plat_crash.c), half a second in all.
     * Its place is asked once every 4 KB, as in sdk/asm/MIi_CpuCopy32.c. */
    while (bw_vita_mem && i + 4 <= size && ((u32)(uintptr_t)p + i) >> 24 == 6u) {
        const u32 at = (u32)(uintptr_t)p + i;
        u32 n = 0x1000u - (at & 0xFFFu);
        u8 *h = (at & 3u) == 0u ? (u8 *)bw_ds_try_ptr(at) : (u8 *)0;

        if (h == (u8 *)0) {
            break;
        }
        n = n < size - i ? n : (size - i) & ~3u;
        for (i += n; n != 0u; n -= 4u, h += 4) {
            bw_wr32(h, value);
        }
    }
#endif
    for (; i + 4 <= size; i += 4) {
        bw_wr32(p + i, value);
    }
}

void MI_CpuClear32(void *dst, u32 size)
{
    MI_CpuFill32(dst, 0, size);
}

/*
 * MIi_CpuClearFast at 0x02082AC0, called as func_02082AC0(value, dst, size).
 */
void func_02082AC0(u32 value, void *dst, u32 size)
{
    MI_CpuFill32(dst, value, size);
}
