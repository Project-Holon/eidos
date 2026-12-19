/*
 * host/ps4/malloc.c -- the C library's malloc under a lock.  OpenOrbis's is
 * musl's, whose own locks are on only once musl's pthread_create has made a
 * thread; here the system's makes them, so two threads in malloc at once
 * would break the heap.  The linker sends every call here (--wrap).
 */
#include <pthread.h>
#include <stddef.h>

void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t m);
void *__real_realloc(void *p, size_t n);
void __real_free(void *p);
void *__real_memalign(size_t a, size_t n);

static pthread_mutex_t g_m;
static int g_ready;

static void lock(void)
{
    if (!g_ready) {                     /* the first call: before any thread */
        pthread_mutexattr_t a;

        pthread_mutexattr_init(&a);
        pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);     /* (calloc calls malloc) */
        pthread_mutex_init(&g_m, &a);
        g_ready = 1;
    }
    pthread_mutex_lock(&g_m);
}

static void *unlock(void *p)
{
    pthread_mutex_unlock(&g_m);
    return p;
}

void *__wrap_malloc(size_t n)             { lock(); return unlock(__real_malloc(n)); }
void *__wrap_calloc(size_t n, size_t m)   { lock(); return unlock(__real_calloc(n, m)); }
void *__wrap_realloc(void *p, size_t n)   { lock(); return unlock(__real_realloc(p, n)); }
void __wrap_free(void *p)                 { lock(); __real_free(p); unlock(NULL); }
void *__wrap_memalign(size_t a, size_t n) { lock(); return unlock(__real_memalign(a, n)); }
