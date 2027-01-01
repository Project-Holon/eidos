/*
 * engine/boot/audio.c -- the sound: the driver's clock and the device.
 */

#include "boot.h"
#include "arm7/snd_hw.h"
#include "../access/hooks.h"

/* The game's sound, and with speech on the walk's tones over it. */
static void sound_render(s16 *buf, u32 n)
{
    bw_sndhw_set_output_gain(BW_SOUND_MUSIC, eidos_settings_get(EIDOS_OPT_MUSIC_VOLUME));
    bw_sndhw_set_output_gain(BW_SOUND_MENU, eidos_settings_get(EIDOS_OPT_MENU_VOLUME));
    bw_sndhw_set_output_gain(BW_SOUND_CRY, eidos_settings_get(EIDOS_OPT_CRY_VOLUME));
    bw_sndhw_set_output_gain(BW_SOUND_MOVE, eidos_settings_get(EIDOS_OPT_MOVE_VOLUME));
    bw_snd_render(buf, n);
    ACC_HOOK(acc_tone_mix, buf, n);
}

/*
 * The sound of a frame with no audio device (EIDOS_NO_AUDIO, a hidden
 * test run): rendered and dropped, or with EIDOS_AUDIO_WAV=FILE written to
 * a 16-bit stereo WAV at BW_AUDIO_RATE.  Each frame writes exactly its own
 * share, so the file stays in step with the frames at any speed, fast
 * forward included: a recording of a scripted run lines up with its
 * --screenshot frames (frame N starts at N * 560190 / 33513982 s).
 */
static FILE *g_wav;
static u32 g_wav_bytes;

static void wav_append(const s16 *buf, u32 n);

/* The device's own latency and chunk (boot_audio_push), for the model below */
#define AUDIO_CHUNK_FRAMES   256u
#define AUDIO_LATENCY_FRAMES 2304u     /* 70 ms at 32768 Hz */

/* Whether fast forward's sound advances with the game (boot_audio_fast):
 * the setting's Sped up, or one of the program's own jumps. */
static int audio_sped_up(void)
{
    return eidos_settings_get(EIDOS_OPT_FAST_SOUND) != 0 || eidos_ui_quiet()
        || eidos_platform_fast_forced();
}

int boot_audio_is_sped_up(void)
{
    return audio_sped_up();
}

/*
 * Audio-sync 1x hold for Controls > Fast-forward sound = Normal:
 *
 *   1. Battle entry (ov010_EVENT_BATTLE_ProcBattleTask, seq 0..2): the
 *      encounter animation and battle intro BGM stay in sync at 1x instead of
 *      the animation running fast ahead of 1x music.
 *      Note: in EVENT_BATTLE_ProcBattleTask, case 3 launches the ov093 battle
 *      proc and immediately advances seq to 4, so active battle runs at
 *      seq == 4 (at full fast-forward, including player Pokemon send-out and
 *      battle cries).
 *   2. Battle exit (seq >= 7, capped at 90 frames): the field BGM pop, field
 *      reopen, and fade-in stay cleanly in sync and immediately hand back to
 *      fast forward once the battle task closes.
 *   3. Pokemon Center healing jingle + machine animation (SEQ_ME_ASA = 0x514 /
 *      1300): played via FIELD_SOUND_SYSTEM_StartPushAndPlayTask(gs, 0x514) by
 *      EVENT_RECOVERY_RunBalls (and GFL_USE_PlayFanfare/PlayBgm elsewhere).
 *      Checking both GFL_USE_GetCurrentBgmId() and
 *      FIELD_SOUND_SYSTEM_GetFinalValue() holds 1x from the first frame the
 *      healing animation and jingle start until the jingle pops back to the
 *      Pokemon Center BGM.
 *   4. Direct one-shot PCM voices (overworld / Pokedex Pokemon cries via
 *      NNS_SndWaveOut / PM_VOICE) outside active battle (seq != 4).
 */
extern void *bw_dsref__GameSystemGlobal __attribute__((weak));
extern void *GAMESYSTEM_GetEvent(const void *gameSystem) __attribute__((weak));
extern void *GAMESYSTEM_GetGameData(const void *gameSystem) __attribute__((weak));
extern void *GAME_DATA_GetBgmInfo(const void *gameData) __attribute__((weak));
extern u32 FIELD_SOUND_SYSTEM_GetFinalValue(const void *fieldSound) __attribute__((weak));
extern u16 GFL_USE_GetCurrentBgmId(void) __attribute__((weak));
extern int ov010_EVENT_BATTLE_ProcBattleTask(void *event, int *state, void *work) __attribute__((weak));

#define AUDIO_SYNC_EXIT_MAX_FRAMES 90u
#define AUDIO_SYNC_RELEASE_FRAMES   6u
#define AUDIO_SYNC_SEQ_ME_ASA   0x514u  /* 1300: Pokemon Center healing jingle */

static uintptr_t game_system_ptr(void)
{
    uintptr_t gs;

    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL) {
        return 0u;
    }
    gs = (uintptr_t)*(void **)bw_dsref__GameSystemGlobal;
    if (!bw_ds_game_ptr((const void *)gs) || (gs & 3u) != 0u) {
        return 0u;
    }
    return gs;
}

static int battle_task_seq(void)
{
    uintptr_t gs, ev;
    int k;

    if (GAMESYSTEM_GetEvent == NULL || ov010_EVENT_BATTLE_ProcBattleTask == NULL) {
        return -1;
    }
    gs = game_system_ptr();
    if (gs == 0u) {
        return -1;
    }
    ev = (uintptr_t)GAMESYSTEM_GetEvent((const void *)gs);
    for (k = 0; k < 8 && bw_ds_game_ptr((const void *)ev) && (ev & 3u) == 0u; k++) {
        u32 func = 0u, parent = 0u, seq = 0u;

        memcpy(&func, (const u8 *)ev + 0x04u, sizeof func);
        if (func == (u32)(uintptr_t)ov010_EVENT_BATTLE_ProcBattleTask) {
            memcpy(&seq, (const u8 *)ev + 0x08u, sizeof seq);
            return (int)seq;
        }
        memcpy(&parent, (const u8 *)ev + 0x00u, sizeof parent);
        if (parent == 0u) {
            break;
        }
        ev = sizeof(void *) > 4 ? (uintptr_t)bw_ds_try_ptr(parent) : (uintptr_t)parent;
    }
    return -1;
}

static int healing_jingle_active(void)
{
    uintptr_t gs, gd, fs;

    if (GFL_USE_GetCurrentBgmId != NULL
        && GFL_USE_GetCurrentBgmId() == AUDIO_SYNC_SEQ_ME_ASA) {
        return 1;
    }
    if (GAMESYSTEM_GetGameData == NULL || GAME_DATA_GetBgmInfo == NULL
        || FIELD_SOUND_SYSTEM_GetFinalValue == NULL) {
        return 0;
    }
    gs = game_system_ptr();
    if (gs == 0u) {
        return 0;
    }
    gd = (uintptr_t)GAMESYSTEM_GetGameData((const void *)gs);
    if (!bw_ds_game_ptr((const void *)gd) || (gd & 3u) != 0u) {
        return 0;
    }
    fs = (uintptr_t)GAME_DATA_GetBgmInfo((const void *)gd);
    if (!bw_ds_game_ptr((const void *)fs) || (fs & 3u) != 0u) {
        return 0;
    }
    return FIELD_SOUND_SYSTEM_GetFinalValue((const void *)fs) == AUDIO_SYNC_SEQ_ME_ASA;
}

static int snd_oneshot_busy(void)
{
    u32 locked = bw_snd_locked_channels();
    int ch;

    if (locked == 0u) {
        return 0;
    }
    for (ch = 0; ch < 16; ch++) {
        if ((locked & (1u << ch)) != 0u) {
            u32 cnt = bw_snd_channel_cnt(ch);
            /* Bit 31 = busy, bits 27..28 = repeat (1 = looping stream). */
            if ((cnt & 0x80000000u) != 0u && ((cnt >> 27) & 3u) != 1u) {
                return 1;
            }
        }
    }
    return 0;
}

void boot_audio_sync_step(void)
{
    static u32 exit_frames;
    static u32 release_left;
    int seq, want = 0;

    if (audio_sped_up()) {
        exit_frames = 0u;
        release_left = 0u;
        eidos_platform_fast_sync(0);
        return;
    }

    seq = battle_task_seq();
    if (seq >= 0 && seq < 3) {
        /* Battle entry transition (encounter effect + battle intro BGM). */
        exit_frames = 0u;
        want = 1;
    } else if (seq >= 7) {
        /* Battle exit (field BGM pop, field reopen, fade-in). */
        if (exit_frames < AUDIO_SYNC_EXIT_MAX_FRAMES) {
            exit_frames++;
            want = 1;
        }
    } else {
        exit_frames = 0u;
    }

    if (!want && healing_jingle_active()) {
        /* Pokemon Center healing jingle + Pokeball machine animation. */
        want = 1;
    }

    if (!want && seq != 4 && snd_oneshot_busy()) {
        /* Direct one-shot PCM voice outside active battle (e.g. overworld/Pokedex cry). */
        want = 1;
    }

    if (want) {
        release_left = AUDIO_SYNC_RELEASE_FRAMES;
        eidos_platform_fast_sync(1);
    } else if (release_left > 0u) {
        /* On battle exit or healing completion (seq < 0), release immediately
         * so overworld movement resumes without delay. */
        if (seq < 0) {
            release_left = 0u;
            eidos_platform_fast_sync(0);
        } else {
            release_left--;
            eidos_platform_fast_sync(1);
        }
    } else {
        eidos_platform_fast_sync(0);
    }
}

/*
 * With EIDOS_AUDIO_WAV_DEVICE=1 as well, the file holds what a device would
 * play, at fast forward too: a model of the device's queue, filled the way
 * boot_audio_push and boot_audio_fast fill a real one (by the setting
 * Controls > Fast-forward sound) and drained by the frame's real time, a DS
 * frame's share divided by the speed.  The file's time is then the wall
 * clock's: a recording of a fast-forwarded run with its pictures sounds as
 * it would have sounded (a test cannot hear its device: a hidden window has
 * none).  Sample k of the file plays at k / BW_AUDIO_RATE seconds.
 */
static void audio_model(u32 n, int speed)
{
    static s16 buf[2u * 2048u];
    static u32 queued, drain_rem;
    u32 drain;

    if (speed > 1 && audio_sped_up()) {
        sound_render(buf, n);
        if (queued < AUDIO_LATENCY_FRAMES && !eidos_ui_quiet()) {
            wav_append(buf, n);
            queued += n;
        }
    } else {
        while (queued < AUDIO_LATENCY_FRAMES) {
            sound_render(buf, AUDIO_CHUNK_FRAMES);
            wav_append(buf, AUDIO_CHUNK_FRAMES);
            queued += AUDIO_CHUNK_FRAMES;
        }
    }
    /* the frame's real time: n at the game's own speed, n / speed faster */
    drain = speed > 1 ? (n + drain_rem) / (u32)speed : n;
    drain_rem = speed > 1 ? (n + drain_rem) % (u32)speed : 0;
    queued = queued > drain ? queued - drain : 0;
}

void boot_audio_silent(u32 n, int speed)
{
    static int state;               /* 0 not looked at, 1 off, 2 writing, 3 the device's model */
    static s16 buf[2u * 2048u];

    if (state == 0) {
        const char *path = getenv("EIDOS_AUDIO_WAV");
        const char *dev = getenv("EIDOS_AUDIO_WAV_DEVICE");

        state = 1;
        if (path != NULL && *path != '\0' && (g_wav = fopen(path, "wb")) != NULL) {
            state = dev != NULL && strcmp(dev, "1") == 0 ? 3 : 2;
        }
    }
    if (state == 3 && n <= 2048u) {
        audio_model(n, speed);
        return;
    }
    if (state != 2 || n > 2048u) {
        bw_snd_render(NULL, n);
        return;
    }
    sound_render(buf, n);
    wav_append(buf, n);
}

/* n stereo frames to the end of the file, and the header again with the
 * sizes so far: the file is whole whenever the run stops */
static void wav_append(const s16 *buf, u32 n)
{
    unsigned char h[44];
    u32 bytes;

    fseek(g_wav, 44 + (long)g_wav_bytes, SEEK_SET);
    fwrite(buf, 4, n, g_wav);
    g_wav_bytes += n * 4u;
    bytes = g_wav_bytes;
    memcpy(h, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\0\0\0\0\0\0\0\0\x04\0\x10\0data\0\0\0\0", 44);
    h[4] = (unsigned char)(36u + bytes); h[5] = (unsigned char)((36u + bytes) >> 8);
    h[6] = (unsigned char)((36u + bytes) >> 16); h[7] = (unsigned char)((36u + bytes) >> 24);
    h[24] = (unsigned char)BW_AUDIO_RATE; h[25] = (unsigned char)(BW_AUDIO_RATE >> 8);
    h[26] = (unsigned char)(BW_AUDIO_RATE >> 16); h[27] = 0;
    h[28] = (unsigned char)(BW_AUDIO_RATE * 4); h[29] = (unsigned char)((BW_AUDIO_RATE * 4) >> 8);
    h[30] = (unsigned char)((BW_AUDIO_RATE * 4) >> 16); h[31] = 0;
    h[40] = (unsigned char)bytes; h[41] = (unsigned char)(bytes >> 8);
    h[42] = (unsigned char)(bytes >> 16); h[43] = (unsigned char)(bytes >> 24);
    fseek(g_wav, 0, SEEK_SET);
    fwrite(h, 1, 44, g_wav);
    fflush(g_wav);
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
#define AUDIO_MAX_PER_CALL   8192u     /* a stall's catch-up bound */

void boot_audio_push(BootRun *run)
{
    static s16 buf[2u * AUDIO_CHUNK_FRAMES];
    u32 queued = eidos_platform_audio_queued(run->plat);
    u32 done = 0;

    while (queued < AUDIO_LATENCY_FRAMES && done < AUDIO_MAX_PER_CALL) {
        sound_render(buf, AUDIO_CHUNK_FRAMES);
        eidos_platform_queue_audio(run->plat, buf, AUDIO_CHUNK_FRAMES);
        queued += AUDIO_CHUNK_FRAMES;
        done += AUDIO_CHUNK_FRAMES;
    }
}

/*
 * Fast forward's sound, by the setting Controls > Fast-forward sound.
 *
 * Normal (the default): the sound is clocked by the device as at normal
 * speed (boot_audio_push), so the music plays at its own speed while the
 * game runs ahead of it.  The game's waits on a sound (a fanfare, a cry, a
 * wait for a sound effect's end) then take their real time.
 *
 * Sped up: every frame's share is rendered, so the music and the effects
 * advance with the game, and queued while the device holds less than the
 * latency.  The device plays without a gap; what it cannot take in real
 * time is dropped.  The program's own jumps take this way whatever the
 * setting (audio_sped_up): the style chooser's preview, covered by the
 * interface and unheard, and EIDOS_FAST_UNTIL_BATTLE (the spot editor's
 * Preview in game) run as fast as the host can, and the sound arrives where
 * the game is.
 */
void boot_audio_fast(BootRun *run)
{
    static s16 buf[2u * 1024u];
    u32 n;

    if (!audio_sped_up()) {
        boot_audio_push(run);
        return;
    }
    n = boot_audio_frames(run);

    if (n > 1024u) {
        n = 1024u;
    }
    sound_render(buf, n);
    if (eidos_ui_quiet()) {
        return;         /* the interface covers a jump in the game: not heard */
    }
    if (eidos_platform_audio_queued(run->plat) < AUDIO_LATENCY_FRAMES) {
        eidos_platform_queue_audio(run->plat, buf, n);
    }
}
