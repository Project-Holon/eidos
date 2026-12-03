/*
 * host/switch/nx_audio.c -- the game's sound, straight to the Switch's audio
 * renderer (libnx audren/audrv).
 *
 * SDL2's own Switch audio plays through one thread at the lowest priority.
 * Seen in an emulator: once the game's thread was busy all the time, or a
 * stall of a few tenths of a second had let its two buffers run dry, that
 * thread never took another sample.  The game's sound stopped for good, and
 * the title screen, which waits for it, took no button.
 *
 * Here a thread of its own (core 2, priority 0x2B, above the game's 0x2C)
 * keeps a few small buffers queued from a ring buffer and starts the voice
 * again when it has stopped, so a stall costs a silence and no more.  The
 * renderer resamples from the game's rate.
 */
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "nx_audio.h"

#define NX_BUFS     4
#define NX_FRAMES   512                 /* a buffer: 16 ms at 32768 Hz */
#define NX_STACK    0x8000
#define NX_PRIO     0x2B
#define NX_CORE     2

static struct {
    int open, run, playing;
    int rate, channels;
    AudioDriver drv;
    AudioDriverWaveBuf wb[NX_BUFS];
    u8 *pool;                           /* the buffers' memory, for the renderer */
    size_t pool_size;
    Thread thread;
    Mutex lock;                         /* the ring */
    unsigned char *ring;
    size_t cap, head, len;
} g_nx;

static const u8 k_sink[2] = { 0, 1 };

/* Fills one buffer from the ring (silence where there is none). */
static void fill(int i)
{
    const size_t bytes = (size_t)NX_FRAMES * (size_t)g_nx.channels * 2u;
    u8 *d = g_nx.pool + (size_t)i * bytes;
    size_t n;

    mutexLock(&g_nx.lock);
    n = g_nx.len < bytes ? g_nx.len : bytes;
    if (n > 0) {
        size_t first = g_nx.cap - g_nx.head < n ? g_nx.cap - g_nx.head : n;

        memcpy(d, g_nx.ring + g_nx.head, first);
        memcpy(d + first, g_nx.ring, n - first);
        g_nx.head = (g_nx.head + n) % g_nx.cap;
        g_nx.len -= n;
    }
    mutexUnlock(&g_nx.lock);
    /* EIDOS_SOUND_LOG=1: the gaps, each with its length and when it ended */
    {
        static int on = -1;
        static size_t gap;

        if (on < 0) {
            on = getenv("EIDOS_SOUND_LOG") != NULL;
        }
        if (on && n < bytes) {
            gap += bytes - n;
        }
        if (on && n == bytes && gap != 0) {
            fprintf(stderr, "sound gap: %.1f ms, ended at %.3f s\n", (double)gap * 1000.0 / ((double)g_nx.rate * (double)g_nx.channels * 2.0),
                    (double)armTicksToNs(armGetSystemTick()) / 1e9);
            gap = 0;
        }
    }
    memset(d + n, 0, bytes - n);
    armDCacheFlush(d, bytes);
}

static void loop(void *arg)
{
    const size_t bytes = (size_t)NX_FRAMES * (size_t)g_nx.channels * 2u;
    int i;

    (void)arg;
    while (__atomic_load_n(&g_nx.run, __ATOMIC_ACQUIRE)) {
        audrvUpdate(&g_nx.drv);
        for (i = 0; __atomic_load_n(&g_nx.playing, __ATOMIC_ACQUIRE) && i < NX_BUFS; i++) {
            AudioDriverWaveBuf *w = &g_nx.wb[i];

            if (w->state == AudioDriverWaveBufState_Free || w->state == AudioDriverWaveBufState_Done) {
                fill(i);
                memset(w, 0, sizeof *w);
                w->data_raw = g_nx.pool + (size_t)i * bytes;
                w->size = bytes;
                w->start_sample_offset = 0;
                w->end_sample_offset = NX_FRAMES;
                audrvVoiceAddWaveBuf(&g_nx.drv, 0, w);
            }
        }
        /* (a stall let the queue run dry: the voice stopped by itself) */
        if (__atomic_load_n(&g_nx.playing, __ATOMIC_ACQUIRE) && !audrvVoiceIsPlaying(&g_nx.drv, 0)) {
            audrvVoiceStart(&g_nx.drv, 0);
        }
        audrvUpdate(&g_nx.drv);
        audrenWaitFrame();
    }
}

int nx_audio_open(int rate, int channels)
{
    static const AudioRendererConfig cfg = {
        .output_rate = AudioRendererOutputRate_48kHz,
        .num_voices = 4,
        .num_effects = 0,
        .num_sinks = 1,
        .num_mix_objs = 1,
        .num_mix_buffers = 2,
    };
    int mp, sink;
    Result rc;

    if (g_nx.open || (channels != 1 && channels != 2) || rate <= 0) {
        return 0;
    }
    memset(&g_nx, 0, sizeof g_nx);
    mutexInit(&g_nx.lock);
    g_nx.rate = rate;
    g_nx.channels = channels;
    g_nx.pool_size = ((size_t)NX_BUFS * (size_t)NX_FRAMES * (size_t)channels * 2u + 0xFFFu) & ~(size_t)0xFFFu;
    g_nx.pool = (u8 *)memalign(0x1000, g_nx.pool_size);
    if (g_nx.pool == NULL) {
        return 0;
    }
    memset(g_nx.pool, 0, g_nx.pool_size);
    rc = audrenInitialize(&cfg);
    if (R_FAILED(rc)) {
        fprintf(stderr, "eidos: no sound: audren %x\n", (unsigned)rc);
        free(g_nx.pool);
        return 0;
    }
    rc = audrvCreate(&g_nx.drv, &cfg, 2);
    if (R_FAILED(rc)) {
        fprintf(stderr, "eidos: no sound: audrv %x\n", (unsigned)rc);
        audrenExit();
        free(g_nx.pool);
        return 0;
    }
    mp = audrvMemPoolAdd(&g_nx.drv, g_nx.pool, g_nx.pool_size);
    audrvMemPoolAttach(&g_nx.drv, mp);
    sink = audrvDeviceSinkAdd(&g_nx.drv, AUDREN_DEFAULT_DEVICE_NAME, 2, k_sink);
    (void)sink;
    audrvUpdate(&g_nx.drv);
    audrenStartAudioRenderer();
    audrvVoiceInit(&g_nx.drv, 0, channels, PcmFormat_Int16, rate);
    audrvVoiceSetDestinationMix(&g_nx.drv, 0, AUDREN_FINAL_MIX_ID);
    if (channels == 2) {
        audrvVoiceSetMixFactor(&g_nx.drv, 0, 1.0f, 0, 0);
        audrvVoiceSetMixFactor(&g_nx.drv, 0, 1.0f, 1, 1);
    } else {
        audrvVoiceSetMixFactor(&g_nx.drv, 0, 1.0f, 0, 0);
        audrvVoiceSetMixFactor(&g_nx.drv, 0, 1.0f, 0, 1);
    }
    audrvVoiceStart(&g_nx.drv, 0);
    audrvUpdate(&g_nx.drv);
    g_nx.run = 1;
    g_nx.open = 1;
    if (R_FAILED(threadCreate(&g_nx.thread, loop, NULL, NULL, NX_STACK, NX_PRIO, NX_CORE))) {
        /* (that core or priority is not ours: the default core) */
        if (R_FAILED(threadCreate(&g_nx.thread, loop, NULL, NULL, NX_STACK, 0x2C, -2))) {
            g_nx.open = 0;
            audrenStopAudioRenderer();
            audrvClose(&g_nx.drv);
            audrenExit();
            free(g_nx.pool);
            return 0;
        }
    }
    threadStart(&g_nx.thread);
    return 1;
}

void nx_audio_close(void)
{
    if (!g_nx.open) {
        return;
    }
    __atomic_store_n(&g_nx.run, 0, __ATOMIC_RELEASE);
    threadWaitForExit(&g_nx.thread);
    threadClose(&g_nx.thread);
    audrenStopAudioRenderer();
    audrvClose(&g_nx.drv);
    audrenExit();
    free(g_nx.ring);
    free(g_nx.pool);
    memset(&g_nx, 0, sizeof g_nx);
}

void nx_audio_resume(void) { __atomic_store_n(&g_nx.playing, 1, __ATOMIC_RELEASE); }

int nx_audio_put(const void *buf, int len)
{
    int ok = 0;

    if (!g_nx.open || len < 0) {
        return 0;
    }
    mutexLock(&g_nx.lock);
    if (g_nx.cap - g_nx.len < (size_t)len) {
        size_t cap = g_nx.cap == 0 ? 65536u : g_nx.cap;
        unsigned char *nb;

        while (cap - g_nx.len < (size_t)len) {
            cap *= 2u;
        }
        nb = (unsigned char *)malloc(cap);
        if (nb != NULL) {
            if (g_nx.len > 0) {
                size_t first = g_nx.cap - g_nx.head < g_nx.len ? g_nx.cap - g_nx.head : g_nx.len;

                memcpy(nb, g_nx.ring + g_nx.head, first);
                memcpy(nb + first, g_nx.ring, g_nx.len - first);
            }
            free(g_nx.ring);
            g_nx.ring = nb;
            g_nx.cap = cap;
            g_nx.head = 0;
        }
    }
    if (g_nx.cap - g_nx.len >= (size_t)len && len > 0) {
        size_t at = (g_nx.head + g_nx.len) % g_nx.cap;
        size_t first = g_nx.cap - at < (size_t)len ? g_nx.cap - at : (size_t)len;

        memcpy(g_nx.ring + at, buf, first);
        memcpy(g_nx.ring, (const unsigned char *)buf + first, (size_t)len - first);
        g_nx.len += (size_t)len;
        ok = 1;
    }
    mutexUnlock(&g_nx.lock);
    return ok || len == 0;
}

int nx_audio_queued(void)
{
    int q;

    mutexLock(&g_nx.lock);
    q = (int)g_nx.len;
    mutexUnlock(&g_nx.lock);
    return q;
}

void nx_audio_lock(void) { mutexLock(&g_nx.lock); }
void nx_audio_unlock(void) { mutexUnlock(&g_nx.lock); }
