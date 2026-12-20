/*
 * engine/boot/audio.c -- the sound: the driver's clock and the device.
 */

#include "boot.h"

/*
 * The sound of a frame with no audio device (EIDOS_NO_AUDIO, a hidden
 * test run): rendered and dropped, or with EIDOS_AUDIO_WAV=FILE written to
 * a 16-bit stereo WAV at BW_AUDIO_RATE.  Each frame writes exactly its own
 * share, so the file stays in step with the frames at any speed, fast
 * forward included: a recording of a scripted run lines up with its
 * --screenshot frames (frame N starts at N * 560190 / 33513982 s).
 */
void boot_audio_silent(u32 n)
{
    static int state;               /* 0 not looked at, 1 off, 2 writing */
    static FILE *wav;
    static u32 bytes;
    static s16 buf[2u * 2048u];
    unsigned char h[44];

    if (state == 0) {
        const char *path = getenv("EIDOS_AUDIO_WAV");

        state = 1;
        if (path != NULL && *path != '\0' && (wav = fopen(path, "wb")) != NULL) {
            state = 2;
        }
    }
    if (state != 2 || n > 2048u) {
        bw_snd_render(NULL, n);
        return;
    }
    bw_snd_render(buf, n);
    fseek(wav, 44 + (long)bytes, SEEK_SET);
    fwrite(buf, 4, n, wav);
    bytes += n * 4u;
    /* the header again with the sizes so far: the file is whole whenever
     * the run stops */
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data\0\0\0\0", 44);
    h[4] = (unsigned char)(36u + bytes); h[5] = (unsigned char)((36u + bytes) >> 8);
    h[6] = (unsigned char)((36u + bytes) >> 16); h[7] = (unsigned char)((36u + bytes) >> 24);
    h[24] = (unsigned char)BW_AUDIO_RATE; h[25] = (unsigned char)(BW_AUDIO_RATE >> 8);
    h[26] = (unsigned char)(BW_AUDIO_RATE >> 16); h[27] = 0;
    h[28] = (unsigned char)(BW_AUDIO_RATE * 4); h[29] = (unsigned char)((BW_AUDIO_RATE * 4) >> 8);
    h[30] = (unsigned char)((BW_AUDIO_RATE * 4) >> 16); h[31] = 0;
    h[40] = (unsigned char)bytes; h[41] = (unsigned char)(bytes >> 8);
    h[42] = (unsigned char)(bytes >> 16); h[43] = (unsigned char)(bytes >> 24);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, 44, wav);
    fflush(wav);
}

/*
 * The window, opened by the thread that runs the frames.  The halt hook runs
 * on the game's idle thread, not on main(): a window belongs to the thread
 * that created it (a Win32 window's messages reach only that thread's
 * queue, and SDL's renderer is not thread-safe), so it is created here, at
 * the first frame, and pumped, drawn and closed by the same thread for the
 * rest of the run.  Created on main(), it was never pumped while main() sat
 * in the game's OS_WaitIrq, and Windows showed it frozen after a few
 * seconds.
 */
void boot_window_open(BootRun *run)
{
    EidosPlatformConfig cfg;

    run->window_tried = 1;
    memset(&cfg, 0, sizeof cfg);
    cfg.title = "eidos boot";
    eidos_settings_fill_config(&cfg);
    cfg.audio = 1;
    cfg.audio_push = 1;
    if (eidos_platform_init(&run->plat, &cfg) != 0) {
        fprintf(stderr, "eidos_boot: no window; running headless\n");
        run->plat = NULL;
    } else {
        eidos_settings_attach(run->plat);
    }
}

/*
 * Sound, clocked by the device.  The game's sound driver (sdk/arm7/snd.c)
 * is the ARM7's, driven by the game thread through the PXI: rendering it
 * from SDL's audio thread would race the game.  So it renders here, on the
 * frame thread, in fixed chunks, and the device's queue is kept filled to a
 * fixed latency (AUDIO_LATENCY_FRAMES, about 70 ms).  A frame that runs late
 * finds the queue shorter and renders more chunks to catch up, so the device
 * never runs dry for a late frame; a frame that is early finds it full and
 * renders none.  The driver's clock follows what the device plays, so the
 * sound neither drifts nor stutters in bursts when the game runs slow.
 */
#define AUDIO_CHUNK_FRAMES   256u
#define AUDIO_LATENCY_FRAMES 2304u     /* 70 ms at 32768 Hz */
#define AUDIO_MAX_PER_CALL   8192u     /* a stall's catch-up bound */

void boot_audio_push(BootRun *run)
{
    static s16 buf[2u * AUDIO_CHUNK_FRAMES];
    u32 queued = eidos_platform_audio_queued(run->plat);
    u32 done = 0;

    while (queued < AUDIO_LATENCY_FRAMES && done < AUDIO_MAX_PER_CALL) {
        bw_snd_render(buf, AUDIO_CHUNK_FRAMES);
        eidos_platform_queue_audio(run->plat, buf, AUDIO_CHUNK_FRAMES);
        queued += AUDIO_CHUNK_FRAMES;
        done += AUDIO_CHUNK_FRAMES;
    }
}

/*
 * Fast forward's sound: every frame's share is rendered, so the music and
 * the effects advance with the game, and queued while the device holds less
 * than the latency.  The device plays without a gap; what it cannot take in
 * real time is dropped.
 */
void boot_audio_fast(BootRun *run)
{
    static s16 buf[2u * 1024u];
    u32 n = boot_audio_frames(run);

    if (n > 1024u) {
        n = 1024u;
    }
    bw_snd_render(buf, n);
    if (eidos_ui_quiet()) {
        return;         /* the interface covers a jump in the game: not heard */
    }
    if (eidos_platform_audio_queued(run->plat) < AUDIO_LATENCY_FRAMES) {
        eidos_platform_queue_audio(run->plat, buf, n);
    }
}
