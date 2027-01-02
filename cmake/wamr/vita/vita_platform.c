/*
 * cmake/wamr/vita/vita_platform.c -- WAMR's platform functions for the PS
 * Vita (shared_platform.cmake, platform_internal.h).
 */

#include "platform_api_vmcore.h"

/* the port's monotonic clock (sdk/plat_thread.h) */
unsigned long long bw_clock_ns(void);

int
bh_platform_init(void)
{
    return 0;
}

void
bh_platform_destroy(void)
{
}

void *
os_malloc(unsigned size)
{
    return malloc(size);
}

void *
os_realloc(void *ptr, unsigned size)
{
    return realloc(ptr, size);
}

void
os_free(void *ptr)
{
    free(ptr);
}

int
os_dumps_proc_mem_info(char *out, unsigned int size)
{
    (void)out;
    (void)size;
    return -1;
}

/* A program has no pages of its own to map: a block from the heap, zeroed. */
void *
os_mmap(void *hint, size_t size, int prot, int flags, os_file_handle file)
{
    void *addr;

    (void)hint;
    (void)prot;
    (void)flags;
    (void)file;
    if (size >= UINT32_MAX) {
        return NULL;
    }
    addr = malloc(size);
    if (addr != NULL) {
        memset(addr, 0, size);
    }
    return addr;
}

void
os_munmap(void *addr, size_t size)
{
    (void)size;
    free(addr);
}

int
os_mprotect(void *addr, size_t size, int prot)
{
    (void)addr;
    (void)size;
    (void)prot;
    return 0;
}

void
os_dcache_flush(void)
{
}

void
os_icache_flush(void *start, size_t len)
{
    (void)start;
    (void)len;
}

korp_tid
os_self_thread(void)
{
    return pthread_self();
}

uint8 *
os_thread_get_stack_boundary(void)
{
    return NULL;                        /* no native stack check here */
}

void
os_thread_jit_write_protect_np(bool enabled)
{
    (void)enabled;
}

uint64
os_time_get_boot_us(void)
{
    return (uint64)(bw_clock_ns() / 1000u);
}

uint64
os_time_thread_cputime_us(void)
{
    return os_time_get_boot_us();
}

int
os_mutex_init(korp_mutex *mutex)
{
    return pthread_mutex_init(mutex, NULL) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_mutex_destroy(korp_mutex *mutex)
{
    return pthread_mutex_destroy(mutex) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_mutex_lock(korp_mutex *mutex)
{
    return pthread_mutex_lock(mutex) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_mutex_unlock(korp_mutex *mutex)
{
    return pthread_mutex_unlock(mutex) == 0 ? BHT_OK : BHT_ERROR;
}

uint8 *
os_get_dbus_mirror(void *ibus)
{
    return (uint8 *)ibus;
}

/* ---- waiting (core/shared/utils/runtime_timer.c asks for these) ---- */

int
os_cond_init(korp_cond *cond)
{
    return pthread_cond_init(cond, NULL) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_cond_destroy(korp_cond *cond)
{
    return pthread_cond_destroy(cond) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_cond_wait(korp_cond *cond, korp_mutex *mutex)
{
    return pthread_cond_wait(cond, mutex) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_cond_signal(korp_cond *cond)
{
    return pthread_cond_signal(cond) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_cond_broadcast(korp_cond *cond)
{
    return pthread_cond_broadcast(cond) == 0 ? BHT_OK : BHT_ERROR;
}

int
os_cond_reltimedwait(korp_cond *cond, korp_mutex *mutex, uint64 useconds)
{
    struct timespec until;
    int rc;

    if (useconds == BHT_WAIT_FOREVER) {
        return os_cond_wait(cond, mutex);
    }
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += (time_t)(useconds / 1000000u);
    until.tv_nsec += (long)(useconds % 1000000u) * 1000;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    rc = pthread_cond_timedwait(cond, mutex, &until);
    return rc == 0 || rc == ETIMEDOUT ? rc : BHT_ERROR;
}
