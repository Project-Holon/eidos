/*
 * sdk/mem_vita.inc -- the Vita's own memmove and memset (sdk/mem_fast.c).
 *
 * Not in mem_fast.c itself: the overlay link (tools/ovlink.py) reads the
 * names a source defines without its #if lines, and gave every system's
 * build this memset.
 */

/* The console's C library copies a word at a time (a byte at a time when one
 * side is not aligned) and fills no faster.  The system's own copy and fill
 * (SceLibKernel) use NEON.  The overlap rules stay the ones above. */
#include <psp2/kernel/clib.h>

/* An address of the DS's (all below 0x40000000, the kernel's half here) is
 * reached through the data-abort handler (sdk/plat_crash.c), which reads this
 * file's Thumb loads and stores, not the system's NEON: those go by loops. */
#define VITA_DS(p) ((uintptr_t)(p) < 0x40000000u)

static void vita_ds_copy(unsigned char *d, const unsigned char *s, size_t n)
{
    if ((uintptr_t)d - (uintptr_t)s < (uintptr_t)n) {
        while (n-- != 0) {
            d[n] = s[n];
        }
        return;
    }
    if ((((uintptr_t)d | (uintptr_t)s) & 3u) == 0u) {
        for (; n >= 4u; n -= 4u, d += 4, s += 4) {
            *(volatile uint32_t *)d = *(const volatile uint32_t *)s;
        }
    }
    while (n-- != 0) {
        *(volatile unsigned char *)d++ = *(const volatile unsigned char *)s++;
    }
}

void *memmove(void *dest, const void *src, size_t n)
{
    unsigned char *d = (unsigned char *)dest;
    const unsigned char *s = (const unsigned char *)src;

    if (VITA_DS(dest) || VITA_DS(src) || !bw_vita_mem) {
        vita_ds_copy(d, s, n);
        return dest;
    }
    if (n < 16u) {
        if ((uintptr_t)d - (uintptr_t)s < (uintptr_t)n) {
            while (n-- != 0) {
                d[n] = s[n];
            }
        } else {
            while (n-- != 0) {
                *d++ = *s++;
            }
        }
        return dest;
    }
    if ((uintptr_t)d - (uintptr_t)s < (uintptr_t)n || (uintptr_t)s - (uintptr_t)d < (uintptr_t)n) {
        (void)sceClibMemmove(dest, src, n);
    } else {
        (void)sceClibMemcpy(dest, src, n);
    }
    return dest;
}

void *memset(void *dest, int c, size_t n)
{
    unsigned char *d = (unsigned char *)dest;

    if (n < 16u || VITA_DS(dest) || !bw_vita_mem) {
        while (n-- != 0) {
            *(volatile unsigned char *)d++ = (unsigned char)c;
        }
    } else {
        (void)sceClibMemset(dest, c, n);
    }
    return dest;
}
