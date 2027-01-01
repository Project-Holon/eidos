/*
 * engine/access/nav_tone.c -- short tones for the walk: a wall, a door
 * or a ledge beside the player, a phenomenon that has come up; a sound for each
 * step; and the beeps of a progress bar.
 *
 * The frame thread mixes them into the sound it is about to queue
 * (engine/boot/audio.c), after the game's own driver made it: the game's
 * sound, its players and its timing know nothing of them.  A side is heard
 * as a side (left, right) or as higher and lower (up, down).
 */
#include "input.h"
#include "nav_int.h"
#include "settings.h"

#define RATE 32768u

typedef struct Tone {
    u16 hz, to_hz;              /* glides from one to the other              */
    u16 len;                    /* samples                                   */
    s16 loud;
    u16 times;                  /* played so often, one after the other       */
} Tone;

static const Tone k_tone[NAV_TONES] = {
    { 210, 150, 2600, 7000, 1 },    /* wall: a low knock                     */
    { 700, 930, 4200, 4200, 1 },    /* door: a short rise                    */
    { 620, 380, 4200, 4600, 1 },    /* ledge: a short fall                   */
    { 1250, 1650, 1700, 3400, 5 },  /* a phenomenon: a quick high trill      */
};

typedef struct Play {
    const Tone *t;
    u32 at, phase;              /* phase: 16.16 of a turn                    */
    int left, right;            /* of 4                                      */
    int again;                  /* times still to come                       */
    u32 pitch;                  /* of 16                                     */
} Play;
static Play g_play;
/* A door on the left and a ledge above, met in one step: one after the other. */
#define WAITING 3
static Play g_next[WAITING];
static int g_waiting;

int nav_tones_on(void)
{
    return eidos_settings_get(EIDOS_OPT_WALK_SOUNDS) != 0;
}

void nav_tone(int kind, int dir)
{
    static u32 step;
    Play p;

    if (kind < 0 || kind >= NAV_TONES || !nav_tones_on()) {
        return;
    }
    if (nav_sweep_tone != NULL) {
        nav_sweep_tone(kind, dir);
    }
    p.t = &k_tone[kind];
    p.at = p.phase = 0;
    p.again = k_tone[kind].times - 1;
    p.left = dir == ACC_RIGHT ? 0 : 4;
    p.right = dir == ACC_LEFT ? 0 : 4;
    p.pitch = dir == ACC_UP ? 20 : dir == ACC_DOWN ? 13 : 16;
    if (g_play.t != NULL && step == bw_input_frame_number()) {
        if (g_waiting < WAITING) {
            g_next[g_waiting++] = p;
        }
        return;
    }
    step = bw_input_frame_number();
    g_waiting = 0;                      /* a step further on: what is left of the last one is old */
    g_play = p;
}

/* A sine from a parabola: near enough for a tone, and no table. */
static int wave(u32 phase)
{
    const s32 x = (s32)(phase & 0xFFFFu) - 0x8000;      /* -1 .. 1 as 1.15 */
    const s32 a = x < 0 ? -x : x;

    return (int)((x * ((0x8000 - a) >> 1)) >> 13);      /* about +-16384 */
}

static s16 clip(int v)
{
    return (s16)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

/* ---- footsteps ----------------------------------------------------------- */

/* A step is a short breath of noise, dull or bright by the ground, and most
 * grounds have a tone under it. */
typedef struct Ground {
    u16 len;                    /* samples                                   */
    u16 bright;                 /* of 256: how much of the noise's highs     */
    s16 loud;
    u16 hz, to_hz;              /* the tone under it, 0 none                 */
    s16 tone;                   /* how loud that is                          */
    u8 twice;                   /* a rustle: it swells a second time         */
} Ground;

enum { G_FLOOR, G_GRASS, G_DARK, G_WATER, G_SAND, G_ICE };
static const Ground k_ground[] = {
    { 1500, 80, 11000, 250, 130, 8000, 0 },       /* a dull tap                */
    { 3400, 220, 8000, 0, 0, 0, 1 },            /* a bright rustle           */
    { 4600, 110, 12000, 0, 0, 0, 1 },            /* a longer, darker one      */
    { 4800, 60, 8000, 330, 620, 6000, 1 },      /* a splash that rises       */
    { 3000, 90, 11000, 0, 0, 0, 0 },             /* a soft crunch             */
    { 1100, 255, 3600, 2300, 1900, 4600, 0 },   /* a click                   */
};
static struct { const Ground *g; u32 at, phase, noise; int low, foot; } g_foot = { .noise = 0x2A6D365Bu };

void nav_step_sound(u32 terrain)
{
    const int k = (terrain & ACC_T_WATER) != 0u ? G_WATER : (terrain & ACC_T_ICE) != 0u ? G_ICE
                : (terrain & ACC_T_DARK) != 0u ? G_DARK : (terrain & ACC_T_GRASS) != 0u ? G_GRASS
                : (terrain & (ACC_T_SAND | ACC_T_QUICK)) != 0u ? G_SAND : G_FLOOR;

    if (eidos_settings_get(EIDOS_OPT_FOOTSTEPS) == 0) {
        return;
    }
    g_foot.g = &k_ground[k];
    g_foot.at = g_foot.phase = 0;
    g_foot.foot ^= 1;                   /* left and right differ a little */
    nav_trace("step sound %d", k);
}

static void step_mix(s16 *buf, u32 frames, int gain)
{
    const Ground *g = g_foot.g;
    u32 i;

    for (i = 0; g != NULL && i < frames && g_foot.at < g->len; i++, g_foot.at++) {
        const u32 left = g->len - g_foot.at, half = g->len / 2u;
        const u32 swell = g->twice && g_foot.at >= half ? g_foot.at - half : g_foot.at;
        const u32 hz = (g->hz * left + g->to_hz * g_foot.at) / g->len * (g_foot.foot ? 17u : 16u) / 16u;
        const int env = (int)((swell < 96u ? swell : 96u) * left / g->len);     /* of 96 */
        int v;

        g_foot.noise ^= g_foot.noise << 13;
        g_foot.noise ^= g_foot.noise >> 17;
        g_foot.noise ^= g_foot.noise << 5;
        g_foot.low += ((int)(g_foot.noise & 0x7FFFu) - 0x4000 - g_foot.low) * (g->bright + 1) / 256;
        v = (g_foot.low * g->loud + wave(g_foot.phase) * g->tone) / 16384 * env / 96;
        v = v * gain / 100;
        g_foot.phase += hz * 65536u / RATE;
        buf[2 * i] = clip(buf[2 * i] + v);
        buf[2 * i + 1] = clip(buf[2 * i + 1] + v);
    }
    if (g != NULL && g_foot.at >= g->len) {
        g_foot.g = NULL;
    }
}

/* ---- progress bars ------------------------------------------------------- */

#define BEEP_LEN (RATE * 40u / 1000u)

static struct { u32 hz, at, phase; int on; } g_beep;

void acc_progress_say(int percent)
{
    const int how = eidos_settings_get(EIDOS_OPT_PROGRESS);

    if (how == 0 || how == 2) {
        acc_sayf(ACC_QUEUE, "%d%%", percent);
    }
}

/* As screen readers beep: 40 ms, from 110 Hz, an octave higher every 25 percent. */
void acc_progress_beep(int percent)
{
    static const u16 k_fifth[6] = { 1024, 1176, 1351, 1552, 1783, 2048 };    /* 2 ^ (n / 5), of 1024 */
    const int how = eidos_settings_get(EIDOS_OPT_PROGRESS), p = percent < 0 ? 0 : percent > 100 ? 100 : percent;

    if (how == 1 || how == 2) {
        const u32 octave = 110u << (p / 25), in = (u32)(p % 25), low = k_fifth[in / 5], high = k_fifth[in / 5 + 1];

        g_beep.hz = octave * (low + (high - low) * (in % 5) / 5u) / 1024u;
        g_beep.at = g_beep.phase = 0;
        g_beep.on = 1;
        nav_trace("beep %d%%, %u Hz", p, (unsigned)g_beep.hz);
    }
}

void acc_progress(int percent)
{
    acc_progress_say(percent);
    acc_progress_beep(percent);
}

static void beep_mix(s16 *buf, u32 frames, int gain)
{
    u32 i;

    for (i = 0; g_beep.on && i < frames; i++, g_beep.at++) {
        const u32 left = BEEP_LEN - g_beep.at, edge = g_beep.at < left ? g_beep.at : left;
        const int v = (wave(g_beep.phase) * (int)(edge < 128u ? edge : 128u) / 128 * 5000 / 16384) * gain / 100;

        g_beep.phase += g_beep.hz * 65536u / RATE;
        buf[2 * i] = clip(buf[2 * i] + v);
        buf[2 * i + 1] = clip(buf[2 * i + 1] + v);
        g_beep.on = left > 1u;
    }
}

void acc_tone_mix(s16 *buf, u32 frames)
{
    const Tone *t = g_play.t;
    const int gain = eidos_settings_get(EIDOS_OPT_CUE_VOLUME);
    u32 i;

    if (buf != NULL) {
        beep_mix(buf, frames, gain);
        step_mix(buf, frames, gain);
    }
    if (t == NULL || buf == NULL) {
        return;
    }
    for (i = 0; i < frames && g_play.at < t->len; i++, g_play.at++) {
        const u32 left = t->len - g_play.at;
        const u32 hz = (t->hz * left + t->to_hz * g_play.at) / t->len * g_play.pitch / 16u;
        /* 4 ms in and a long way out: no click */
        const int env = g_play.at < 128u ? (int)g_play.at * 8 : (int)(left * 1024u / t->len);
        const int v = (wave(g_play.phase) * env / 1024 * t->loud / 16384) * gain / 100;

        g_play.phase += hz * 65536u / RATE;
        buf[2 * i] = clip(buf[2 * i] + v * g_play.left / 4);
        buf[2 * i + 1] = clip(buf[2 * i + 1] + v * g_play.right / 4);
    }
    if (g_play.at >= t->len && g_play.again > 0) {
        g_play.again--;
        g_play.at = 0;
    } else if (g_play.at >= t->len) {
        g_play.t = NULL;
        if (g_waiting > 0) {
            g_play = g_next[0];
            g_next[0] = g_next[1];
            g_next[1] = g_next[2];
            g_waiting--;
        }
    }
}
