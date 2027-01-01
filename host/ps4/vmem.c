/*
 * host/ps4/vmem.c -- the game module's memory on the PS4: guard pages, as on
 * a desktop (docs/lp64.md).  wasm2c's runtime (wasm-rt-mem-impl.c) reserves
 * 8 GiB of addresses and opens the start of them as the memory grows;
 * host/ps4/build.sh renames its mmap, mprotect and munmap to these.
 *
 * The addresses are reserved with no memory behind them, and direct memory
 * (the console's large pool, 4.5 GiB for a game) is mapped into them in
 * 2 MiB steps.  An access past it faults.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>

#include <orbis/libkernel.h>

#define STEP ((size_t)2 << 20)

static uint8_t *g_base;
static size_t g_size, g_mapped;
static int g_free;              /* the module it was for has ended (host/main.c, "The modules") */

void *ps4_mmap(void *addr, size_t size, int prot, int flags, int fd, off_t offset)
{
    void *p = NULL;
    int rc;

    (void)addr; (void)prot; (void)flags; (void)fd; (void)offset;
    if (g_free && size <= g_size) {
        g_free = 0;
        return g_base;
    }
    rc = g_base == NULL ? sceKernelReserveVirtualRange(&p, size, 0, STEP) : -1;
    if (rc != 0) {
        fprintf(stderr, "eidos: cannot reserve %zu MiB of addresses (0x%08x)\n", size >> 20, (unsigned)rc);
        errno = ENOMEM;
        return (void *)-1;
    }
    g_base = p;
    g_size = size;
    return p;
}

int ps4_mprotect(void *addr, size_t size, int prot)
{
    size_t end;

    (void)prot;
    if (size == 0) {
        return 0;
    }
    if ((uint8_t *)addr < g_base || (uint8_t *)addr + size > g_base + g_size) {
        errno = EINVAL;
        return -1;
    }
    end = ((size_t)((uint8_t *)addr - g_base) + size + STEP - 1) & ~(STEP - 1);
    if (end > g_mapped) {
        size_t n = end - g_mapped;
        void *at = g_base + g_mapped;
        off_t phys = 0;
        int rc = sceKernelAllocateDirectMemory(0, (off_t)sceKernelGetDirectMemorySize(), n, STEP, 0 /* write back, CPU */,
                                               &phys);

        if (rc == 0) {
            rc = sceKernelMapDirectMemory(&at, n, 0x03 /* read, write */, 0x10 /* at this address */, phys, STEP);
            if (rc != 0) {
                sceKernelReleaseDirectMemory(phys, n);
            }
        }
        if (rc != 0) {
            fprintf(stderr, "eidos: no more memory for the game: %zu MiB and %zu more (0x%08x)\n", g_mapped >> 20,
                    n >> 20, (unsigned)rc);
            errno = ENOMEM;
            return -1;
        }
        memset(at, 0, n);               /* (it can hold what an earlier program left) */
        g_mapped = end;
    }
    return 0;
}

int ps4_munmap(void *addr, size_t size)
{
    (void)size;
    /* the program is ending, or the next module takes the same addresses with the memory that is behind them: it has to be
     * empty, as new memory is */
    if (g_base != NULL && addr == g_base) {
        memset(g_base, 0, g_mapped);
        g_free = 1;
    }
    return 0;
}
