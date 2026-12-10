/*
 * host/ps4/cxx.c -- what Mesa (C++ in part) needs of the C library.
 */
#include <errno.h>
#include <sched.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

void *__dso_handle;

/* The system's pthread_once_t is 16 bytes and the header's 4: its own would
 * write over what lies beside (--wrap). */
int __wrap_pthread_once(int *o, void (*fn)(void))
{
    int none = 0;

    if (__atomic_load_n(o, __ATOMIC_ACQUIRE) == 2) return 0;
    if (__atomic_compare_exchange_n(o, &none, 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        fn();
        __atomic_store_n(o, 2, __ATOMIC_RELEASE);
        return 0;
    }
    while (__atomic_load_n(o, __ATOMIC_ACQUIRE) != 2) sched_yield();
    return 0;
}

/* Calls a game may not have in the system's library; Mesa asks them about the
 * machine. */
int sysctl(const int *name, unsigned n, void *out, size_t *len, const void *in, size_t inlen)
{
    (void)in;
    (void)inlen;
    if (n == 2 && name[0] == 6 && out != NULL && len != NULL) {     /* CTL_HW */
        unsigned long long v = name[1] == 3 ? 6 : name[1] == 7 ? 0x4000 : 4ull << 30;   /* HW_NCPU, HW_PAGESIZE, memory */

        memcpy(out, &v, *len < sizeof v ? *len : sizeof v);
        return 0;
    }
    errno = ENOENT;
    return -1;
}

int cpuset_getaffinity(int level, int which, long long id, size_t size, void *mask)
{
    (void)level;
    (void)which;
    (void)id;
    memset(mask, 0, size);
    if (size > 0) *(unsigned char *)mask = 0x3f;
    return 0;
}

int getrlimit(int what, struct rlimit *r)
{
    (void)what;
    (void)r;
    errno = EINVAL;
    return -1;
}

uid_t geteuid(void) { return 1; }
gid_t getegid(void) { return 1; }
