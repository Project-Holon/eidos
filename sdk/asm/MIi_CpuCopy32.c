/*
 * sdk/asm/MIi_CpuCopy32.c -- MIi_CpuCopy32 at 0x02082A90.
 *
 * Replaces src/matched/arm9_sdk/MIi_CpuCopy32.c (an asm function).
 * void MIi_CpuCopy32(const void *srcp, void *destp, u32 size):
 *
 *       add   ip, r1, r2      ; end = dest + size
 *   1:  cmp   r1, ip          ; signed
 *       ldmltia r0!, {r2}
 *       stmltia r1!, {r2}
 *       blt   1b
 *
 * A forward word copy while the destination is below its end: a size that
 * is not a multiple of 4 is rounded up, a size with bit 31 set copies
 * nothing (the signed compare, see MIi_CpuClear32.c), and an overlapping
 * call sees each word loaded before it is stored.
 */

#include "asmsdk.h"

#if defined(__vita__)
void *bw_ds_try_ptr(u32 addr);
extern int bw_vita_mem;                 /* sdk/mem_fast.c */

/*
 * A copy to the DS's video memory by its number (the Xtransceiver's faces,
 * ov174): nothing is there on the Vita, so each word was caught and done by
 * the exception handler (sdk/plat_crash.c).  Here its place is asked once
 * every 4 KB.  Returns how much is copied; the loop below does the rest.
 */
static u32 copy_vram(const u8 *s, u32 d, u32 size)
{
    u32 off = 0;

    while ((s32)off < (s32)size && ((d + off) >> 24) == 6u) {
        u32 n = 0x1000u - ((d + off) & 0xFFFu), end;
        u8 *p = (u8 *)bw_ds_try_ptr(d + off);

        if (p == (u8 *)0 || ((d + off) & 3u) != 0u) {
            break;
        }
        end = (s32)(size - off) < (s32)n ? off + ((size - off + 3u) & ~3u) : off + n;
        for (; off < end; off += 4u, p += 4) {
            bw_wr32(p, bw_rd32(s + off));
        }
    }
    return off;
}
#endif

void MIi_CpuCopy32(const void *srcp, void *destp, u32 size)
{
    const u8 *s = (const u8 *)srcp;
    u8 *d = (u8 *)destp;
    u32 off = 0;

#if defined(__vita__)
    off = bw_vita_mem ? copy_vram(s, (u32)(uintptr_t)destp, size) : 0u;
#endif
    for (; (s32)off < (s32)size; off += 4) {
        u32 v = bw_rd32(s + off);

        bw_wr32(d + off, v);
    }
}
