/*
 * host/ps4/screen.c -- the television (1920x1080, sceVideoOut, two pictures)
 * and the game's small frames stretched over it by the CPU, in whole source
 * pixels.  The game's thread only copies its frame here: the stretching and
 * the wait for the television are the entry's thread's (main.c), and a frame
 * that comes before the last one was shown takes its place.
 */
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include "screen.h"

#define W PS4_W
#define H PS4_H
#define STEP 0x200000u

static int g_video = -1, g_back;
static int64_t g_count;
static uint32_t *g_fb[2];
static OrbisKernelEqueue g_eq;

int ps4_screen_init(void)
{
    OrbisVideoOutBufferAttribute attr;
    size_t size = ((size_t)W * H * 4 * 2 + STEP - 1) / STEP * STEP;
    off_t off = 0;
    void *mem = NULL;
    int rc;

    g_video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    if (g_video < 0) return g_video;
    if ((rc = sceKernelCreateEqueue(&g_eq, "eidos")) < 0) return rc;
    sceVideoOutAddFlipEvent(g_eq, g_video, 0);
    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), size, STEP, 3, &off);
    if (rc < 0) return rc;
    rc = sceKernelMapDirectMemory(&mem, size, 0x33, 0, off, STEP);
    if (rc < 0) return rc;
    g_fb[0] = mem;
    g_fb[1] = g_fb[0] + (size_t)W * H;
    memset(&attr, 0, sizeof attr);
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, W, H, W);
    rc = sceVideoOutRegisterBuffers(g_video, 0, (void **)g_fb, 2, &attr);
    if (rc < 0) return rc;
    sceVideoOutSetFlipRate(g_video, 0);
    return 0;
}

uint32_t *ps4_screen_back(void)
{
    return g_fb[g_back];
}

void ps4_screen_flip(void)
{
    g_count++;
    if (sceVideoOutSubmitFlip(g_video, g_back, ORBIS_VIDEO_OUT_FLIP_VSYNC, g_count) < 0) return;
    for (;;) {
        OrbisVideoOutFlipStatus st;
        OrbisKernelEvent ev;
        int n;

        sceVideoOutGetFlipStatus(g_video, &st);
        if (st.flipArg >= g_count) break;
        if (sceKernelWaitEqueue(g_eq, &ev, 1, &n, 0) != 0) break;
    }
    g_back ^= 1;
}

/* The television for the Vulkan driver (Mesa's, whose swapchain opens it
 * itself): asked for on the game's thread, left by the entry's, which draws. */
static atomic_int g_give;               /* 0: ours; 1: asked for; 2: given */

void ps4_screen_give(void)
{
    int ours = 0;

    atomic_compare_exchange_strong(&g_give, &ours, 1);
    while (atomic_load(&g_give) != 2) sceKernelUsleep(1000);
}

int ps4_screen_given(void)
{
    if (atomic_load(&g_give) == 1) {
        int rc = sceVideoOutUnregisterBuffers(g_video, 0), rc2 = sceVideoOutClose(g_video);

        fprintf(stderr, "eidos: the screen to Vulkan (0x%08x, 0x%08x)\n", (unsigned)rc, (unsigned)rc2);
        g_video = -1;
        g_fb[0] = g_fb[1] = NULL;
        atomic_store(&g_give, 2);
    }
    return atomic_load(&g_give) == 2;
}

/* ---- the game's frames ---- */

static pthread_mutex_t g_m;             /* (all zero: not made yet, which the system makes at its first lock) */
static pthread_cond_t g_c;
static uint32_t *g_new, *g_draw;        /* the frame that came, and the one being drawn */
static int g_w, g_h, g_cx, g_cy, g_has;

void ps4_game_frame(const void *pixels, int w, int h, int pitch, int cx, int cy)
{
    if (w <= 0 || h <= 0 || w > W || h > H) return;
    pthread_mutex_lock(&g_m);
    if (g_new == NULL || g_w != w || g_h != h) {
        free(g_new);
        g_new = malloc((size_t)w * h * 4);
        g_w = w;
        g_h = h;
    }
    if (g_new != NULL) {
        for (int y = 0; y < h; y++)
            memcpy(g_new + (size_t)y * w, (const char *)pixels + (size_t)y * pitch, (size_t)w * 4);
        g_cx = cx;
        g_cy = cy;
        g_has = 1;
        pthread_cond_signal(&g_c);
    }
    pthread_mutex_unlock(&g_m);
}

static void stretch(uint32_t *fb, const uint32_t *src, int w, int h)
{
    static uint16_t xm[W];
    static uint32_t line[W];
    static int xw, xd, black[2];
    int dw = W, dh = (int)((int64_t)W * h / w), x0, y0, last = -1;

    if (dh > H) {
        dh = H;
        dw = (int)((int64_t)H * w / h);
    }
    x0 = (W - dw) / 2;
    y0 = (H - dh) / 2;
    if (xw != w || xd != dw) {
        for (int x = 0; x < dw; x++) xm[x] = (uint16_t)((int64_t)x * w / dw);
        memset(line, 0, sizeof line);
        xw = w;
        xd = dw;
        black[0] = black[1] = 0;
    }
    if (black[g_back] < 1) {            /* what is around it, once a picture */
        for (size_t i = 0; i < (size_t)W * H; i++) fb[i] = 0xFF000000;
        black[g_back] = 1;
    }
    for (int y = 0; y < dh; y++) {
        int sy = (int)((int64_t)y * h / dh);

        if (sy != last) {
            const uint32_t *s = src + (size_t)sy * w;

            for (int x = 0; x < dw; x++) line[x] = s[xm[x]] | 0xFF000000;
            last = sy;
        }
        memcpy(fb + (size_t)(y0 + y) * W + x0, line, (size_t)dw * 4);
    }
}

int ps4_game_frame_draw(int ms)
{
    struct timespec ts;
    int w = 0, h = 0, cx = 0, cy = 0, has;
    static int dw, dh;

    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += (long)ms * 1000000L;
    ts.tv_sec += ts.tv_nsec / 1000000000L;
    ts.tv_nsec %= 1000000000L;
    pthread_mutex_lock(&g_m);
    while (!g_has)
        if (pthread_cond_timedwait(&g_c, &g_m, &ts) != 0) break;
    has = g_has;
    if (has) {
        uint32_t *t = g_new;

        w = g_w; h = g_h; cx = g_cx; cy = g_cy;
        if (dw != w || dh != h) {
            free(g_draw);
            g_draw = malloc((size_t)w * h * 4);
            dw = w;
            dh = h;
        }
        g_new = g_draw;
        g_draw = t;
        if (g_new == NULL) g_w = 0;     /* (made again for the next one) */
        g_has = 0;
    }
    pthread_mutex_unlock(&g_m);
    if (!has || g_draw == NULL) return 0;
    if (cx >= 0)                        /* the cursor: a small cross, each pixel the inverse of its own */
        for (int i = -4; i <= 4; i++) {
            if (cx + i >= 0 && cx + i < w && cy >= 0 && cy < h) g_draw[(size_t)cy * w + cx + i] ^= 0xFFFFFF;
            if (i != 0 && cy + i >= 0 && cy + i < h && cx < w) g_draw[(size_t)(cy + i) * w + cx] ^= 0xFFFFFF;
        }
    stretch(g_fb[g_back], g_draw, w, h);
    return 1;
}
