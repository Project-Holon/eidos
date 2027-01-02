/*
 * host/preview.c -- the outside of --preview-serve (docs/preview-serve.md):
 * the shared memory the pictures go to, the commands that come on stdin and
 * the events that go out on stdout.  The module asks through
 * sdk/wasm_host.h's preview_* imports; a native build calls the same
 * functions (engine/boot/serve.h).  What the commands mean is
 * engine/boot/serve.c's.
 *
 * stdout carries the events alone: what any other part of the program prints
 * there goes to stderr from the start on.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__)) || (defined(__APPLE__) && !TARGET_OS_IPHONE)
#define PREVIEW_HERE 1
#endif

int  preview_host_start(const char *name);
int  preview_host_on(void);
int  preview_host_take(char *out, unsigned cap);
void preview_host_say(const char *line);
void preview_host_picture(const uint8_t *rgb, unsigned w, unsigned h, unsigned frame);

#if defined(PREVIEW_HERE)

#include <SDL3/SDL.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#define MAX_W 1920u
#define MAX_H 1080u
#define HEAD  64u
#define ONE   (MAX_W * MAX_H * 4u)
#define LINE_MAX_BYTES (4u << 20)       /* a command longer than this is not one */

typedef struct Head {
    uint32_t magic, version, w, h, row, newest;
    uint64_t number;
    uint32_t first, step;
    uint32_t seq[3];
    uint32_t frame;
    uint32_t spare[2];
} Head;

typedef char head_is_64[sizeof(Head) == HEAD ? 1 : -1];

typedef struct Line {
    struct Line *next;
    size_t n;
    char text[1];
} Line;

static uint8_t *g_mem;
static int g_out = -1;                  /* the stdout the program was started with */
static SDL_Mutex *g_lock;
static Line *g_first, *g_last;
static int g_closed;
#if !defined(_WIN32)
static char g_name[64];

static void unlink_name(void)
{
    (void)shm_unlink(g_name);
}
#endif

static uint8_t *memory(const char *name)
{
    const size_t n = HEAD + 3u * (size_t)ONE;
#if defined(_WIN32)
    char full[64];
    HANDLE h;

    snprintf(full, sizeof full, "Local\\eidos-%s", name);
    h = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, (DWORD)n, full);
    if (h == NULL || GetLastError() == ERROR_ALREADY_EXISTS) {
        return NULL;
    }
    return (uint8_t *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, n);
#else
    void *p;
    int fd;

    snprintf(g_name, sizeof g_name, "/eidos-%s", name);
    fd = shm_open(g_name, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) {
        return NULL;
    }
    (void)atexit(unlink_name);
    if (ftruncate(fd, (off_t)n) != 0) {
        return NULL;
    }
    p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    (void)close(fd);
    return p != MAP_FAILED ? (uint8_t *)p : NULL;
#endif
}

static int read_some(char *buf, int cap)
{
#if defined(_WIN32)
    DWORD got = 0;

    /* (not the C library's stdin: a read that waits there holds the lock the exit needs) */
    return ReadFile(GetStdHandle(STD_INPUT_HANDLE), buf, (DWORD)cap, &got, NULL) ? (int)got : 0;
#else
    return (int)read(0, buf, (size_t)cap);
#endif
}

static void line_in(const char *s, size_t n)
{
    Line *l = (Line *)malloc(sizeof *l + n);

    if (l == NULL) {
        return;
    }
    l->next = NULL;
    l->n = n;
    memcpy(l->text, s, n);
    l->text[n] = '\0';
    SDL_LockMutex(g_lock);
    if (g_last != NULL) {
        g_last->next = l;
    } else {
        g_first = l;
    }
    g_last = l;
    SDL_UnlockMutex(g_lock);
}

static int SDLCALL reader(void *arg)
{
    static char buf[65536];
    char *held = NULL;
    size_t n = 0, cap = 0;
    int got, i, skip = 0;

    (void)arg;
    while ((got = read_some(buf, (int)sizeof buf)) > 0) {
        for (i = 0; i < got; i++) {
            if (buf[i] == '\n') {
                if (!skip && n > 0u) {
                    line_in(held, held[n - 1u] == '\r' ? n - 1u : n);
                }
                n = 0;
                skip = 0;
                continue;
            }
            if (n + 1u > cap) {
                char *more = cap < LINE_MAX_BYTES ? (char *)realloc(held, cap != 0u ? cap * 2u : 4096u) : NULL;

                if (more == NULL) {
                    skip = 1;
                    n = 0;
                    continue;
                }
                held = more;
                cap = cap != 0u ? cap * 2u : 4096u;
            }
            if (!skip) {
                held[n++] = buf[i];
            }
        }
    }
    free(held);
    SDL_LockMutex(g_lock);
    g_closed = 1;
    SDL_UnlockMutex(g_lock);
    return 0;
}

/* 0, or -1: the name is none or in use, or there is no memory.  Once a run. */
int preview_host_start(const char *name)
{
    size_t i, n = name != NULL ? strlen(name) : 0u;
    Head *h;
    SDL_Thread *t;

    if (g_mem != NULL) {
        return 0;
    }
    if (n < 1u || n > 30u) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        const char c = name[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) {
            return -1;
        }
    }
    g_lock = SDL_CreateMutex();
    g_mem = g_lock != NULL ? memory(name) : NULL;
    if (g_mem == NULL) {
        return -1;
    }
    fflush(stdout);
#if defined(_WIN32)
    g_out = _dup(1);
    (void)_dup2(2, 1);
    if (g_out >= 0) {
        (void)_setmode(g_out, _O_BINARY);
    }
#else
    g_out = dup(1);
    (void)dup2(2, 1);
#endif
    h = (Head *)(void *)g_mem;
    h->version = 1u;
    h->first = HEAD;
    h->step = ONE;
    h->frame = 0xFFFFFFFFu;
    h->newest = 2u;
    SDL_MemoryBarrierRelease();
    h->magic = 0x50444945u;
    t = SDL_CreateThread(reader, "preview", NULL);
    if (t == NULL) {
        return -1;
    }
    SDL_DetachThread(t);
    return 0;
}

int preview_host_on(void)
{
    return g_mem != NULL;
}

/* The next command: its length with its line in `out`; 0: none; -1: stdin is
 * closed and nothing is left; more than cap - 1: too long for `out`, it stays. */
int preview_host_take(char *out, unsigned cap)
{
    Line *l;
    int r;

    if (g_mem == NULL) {
        return 0;
    }
    SDL_LockMutex(g_lock);
    l = g_first;
    r = l != NULL ? (int)l->n : g_closed ? -1 : 0;
    if (l != NULL && l->n < cap) {
        g_first = l->next;
        if (g_first == NULL) {
            g_last = NULL;
        }
    }
    SDL_UnlockMutex(g_lock);
    if (l != NULL && l->n < cap) {
        memcpy(out, l->text, l->n + 1u);
        free(l);
    }
    return r;
}

void preview_host_say(const char *line)
{
    size_t n = strlen(line);
    char *s;

    if (g_out < 0 || (s = (char *)malloc(n + 1u)) == NULL) {
        return;
    }
    memcpy(s, line, n);
    s[n] = '\n';
#if defined(_WIN32)
    (void)_write(g_out, s, (unsigned)n + 1u);
#else
    {
        size_t at = 0;

        while (at < n + 1u) {
            const ssize_t w = write(g_out, s + at, n + 1u - at);

            if (w <= 0) {
                break;
            }
            at += (size_t)w;
        }
    }
#endif
    free(s);
}

void preview_host_picture(const uint8_t *rgb, unsigned w, unsigned h, unsigned frame)
{
    Head *head = (Head *)(void *)g_mem;
    uint32_t next;
    uint8_t *to;
    size_t i, n;

    if (head == NULL || rgb == NULL || w == 0u || h == 0u || w > MAX_W || h > MAX_H) {
        return;
    }
    next = (head->newest + 1u) % 3u;
    to = g_mem + HEAD + (size_t)next * ONE;
    n = (size_t)w * h;
    head->seq[next]++;                  /* odd: this buffer is being written */
    SDL_MemoryBarrierRelease();
    for (i = 0; i < n; i++) {
        to[i * 4u] = rgb[i * 3u];
        to[i * 4u + 1u] = rgb[i * 3u + 1u];
        to[i * 4u + 2u] = rgb[i * 3u + 2u];
        to[i * 4u + 3u] = 255u;
    }
    SDL_MemoryBarrierRelease();
    head->w = w;
    head->h = h;
    head->row = w * 4u;
    head->frame = frame;
    head->newest = next;
    SDL_MemoryBarrierRelease();
    head->seq[next]++;
    head->number++;
}

#else

int  preview_host_start(const char *name) { (void)name; return -1; }
int  preview_host_on(void) { return 0; }
int  preview_host_take(char *out, unsigned cap) { (void)out; (void)cap; return 0; }
void preview_host_say(const char *line) { (void)line; }
void preview_host_picture(const uint8_t *rgb, unsigned w, unsigned h, unsigned frame) { (void)rgb; (void)w; (void)h; (void)frame; }

#endif
