/*
 * engine/boot/refresh.c -- the pictures between two ticks of the game, for
 * the field at any frame rate (sdk/field_time.c, docs/frame-rate.md).
 *
 * In a tick whose pictures are made this way the halt hook (frame.c) does
 * everything it always does but for the picture, the wait and the keys;
 * those are done here, once for each picture of the display, and once more
 * for the next tick's keys.
 *
 * In every other tick the wait for the next one is here too: a key can bring
 * that one on (boot_refresh_wait).
 */

#include <math.h>

#include "boot.h"
#define EIDOS_HOST_SIDE
#include "../../sdk/field_time.h"

void eidos_field_refresh_done(int pressed);
void eidos_rate_log_present(void);      /* sdk/rate_log.h */

static u64 g_from, g_to;        /* this tick and the next on the host's clock */
static u64 g_early;             /* a key brought the tick that follows on to this time; 0: it comes when it is due */
#define TICK_NS 16715114ull

/* A display's refreshes, when the pictures follow them and its rate is no
 * multiple of the tick: refresh n is at g_origin + n / rate.  The present
 * waits for the vblank and tells where it is; a display's true rate is never
 * quite the one it names, so the origin goes along. */
static double g_origin;
static int g_follow;

/* EIDOS_SIM_DISPLAY=HZ[:US], tests: a display that is not there, at HZ, its
 * vblanks up to US microseconds late.  A present waits for the next one. */
static struct { double hz; unsigned late, seed; int read; u64 last; unsigned long shown, kept[4], brought; } g_sim;

static int sim_on(void)
{
    if (!g_sim.read) {
        const char *e = getenv("EIDOS_SIM_DISPLAY");

        g_sim.read = 1;
        if (e != NULL) {
            (void)sscanf(e, "%lf:%u", &g_sim.hz, &g_sim.late);
        }
    }
    return g_sim.hz > 0.0;
}

static void sim_present(BootRun *run)
{
    const u64 n = (u64)((double)eidos_platform_now_ns(run->plat) * g_sim.hz / 1e9) + 1u;

    g_sim.seed = g_sim.seed * 1103515245u + 12345u;
    eidos_platform_wait_until(run->plat, (u64)((double)n * 1e9 / g_sim.hz) + (g_sim.late != 0u ? (g_sim.seed >> 16) % g_sim.late * 1000u : 0u));
    if (g_sim.last != 0u && n > g_sim.last) {
        g_sim.kept[n - g_sim.last < 4u ? n - g_sim.last - 1u : 3u]++;   /* how many refreshes the picture before stood */
    }
    g_sim.last = n;
    if (++g_sim.shown % 2000u == 0u) {
        fprintf(stderr, "eidos: simulated display: a picture stood 1 refresh %lu times, 2 %lu, 3 %lu, more %lu; a key brought %lu ticks on\n",
                g_sim.kept[0], g_sim.kept[1], g_sim.kept[2], g_sim.kept[3], g_sim.brought);
    }
}

/* The frame rate asked for; 0: the original's.  The setting is the player's;
 * EIDOS_FRAME_RATE is a test's: a number, or "display" for the display's own, or numbers
 * with a comma between them, a tick count apart (a setting that changes in play). */
double eidos_refresh_wanted(void)
{
    static double fixed = -1.0;         /* the test's number; -2: the display's, -3: the setting says */

    static double turns[8];
    static unsigned count;

    if (fixed == -1.0) {
        const char *e = getenv("EIDOS_FRAME_RATE");
        const char *q;

        for (q = e; q != NULL && strchr(e, ',') != NULL && count < 8u; q = strchr(q, ',')) {
            q += *q == ',';
            turns[count++] = atof(q);
        }

        fixed = e == NULL || *e == '\0' ? -3.0 : strcmp(e, "display") == 0 ? -2.0 : atof(e) > 0.0 ? atof(e) : 0.0;
    }
    if (count > 1u) {
        return turns[eidos_frame_count(&g_boot_run.loop) / 97u % count];
    }
    if (fixed >= 0.0) {
        return fixed;
    }
    if (fixed == -3.0 && eidos_settings_get(EIDOS_OPT_FRAME_RATE) == 0) {
        return 0.0;
    }
    /* (asked each time: the window can change displays) */
    return sim_on() ? g_sim.hz : g_boot_run.plat != NULL ? eidos_platform_refresh_hz(g_boot_run.plat) : 0.0;
}

/* One rate for all of a tick: the setting and the window's display can change
 * at any moment, and refresh n of one rate is not refresh n of another.  A
 * tick that still owes pictures keeps its rate when the setting goes back to
 * the original's (the next update asks eidos_refresh_wanted). */
static double g_rate;

void boot_refresh_take(const BootRun *run)
{
    const double wanted = eidos_refresh_wanted();

    if (wanted > 0.0 || !run->refresh) {
        g_rate = wanted;
    }
}

double eidos_refresh_rate(void)
{
    return g_rate;
}

/* How many pictures a tick has when the rate is a whole multiple of the
 * ticks, as the pacer counts one (platform.c: 57 to 63 for 60); else 0. */
int eidos_refresh_whole(void)
{
    const double rate = eidos_refresh_rate();
    const int k = (int)(rate / 60.0 + 0.5);

    return k >= 1 && rate >= 57.0 * k && rate <= 63.0 * k ? k : 0;
}

/* Refresh n's time on the host's clock, and the first refresh from a time. */
unsigned long long eidos_refresh_due(unsigned long long n)
{
    return (unsigned long long)(g_origin + (double)n * 1e9 / eidos_refresh_rate());
}

unsigned long long eidos_refresh_first(unsigned long long from)
{
    const double at = ((double)from - g_origin) * eidos_refresh_rate() / 1e9;
    unsigned long long n = at > 0.0 ? (unsigned long long)at : 0u;

    while (eidos_refresh_due(n) < from) {
        n++;
    }
    return n;
}

/* The next picture's time has come already: this one is not worth drawing. */
int eidos_refresh_late(unsigned long long next)
{
    static int skipped;

    if (!eidos_platform_paced(g_boot_run.plat) || eidos_platform_now_ns(g_boot_run.plat) <= next || skipped >= 7) {
        skipped = 0;            /* (the slowest machine still sees the field move) */
        return 0;
    }
    skipped++;
    return 1;
}

/* A present has just waited for a vblank: the refresh it ended is the one the
 * next picture is drawn in. */
static void follow_vblank(BootRun *run)
{
    const double period = 1e9 / eidos_refresh_rate();
    const double now = (double)eidos_platform_now_ns(run->plat);
    double off = (now - g_origin) / period;

    off = (off - floor(off + 0.5)) * period;    /* from the nearest refresh, either way */
    g_origin += off * 0.1;                      /* (a present that returns late is only noise) */
}

/* Not in fast forward, not while the display capture reads the picture for
 * the game (one tick, one picture), not in a held game. */
int eidos_refresh_ready(void)
{
    const BootRun *run = &g_boot_run;

    return run->plat != NULL && eidos_platform_fast_forward(run->plat) == 1
        && !eidos_ui_script_frozen()
        && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u;
}

/* The computer's clock, for the tests (sdk/rate_log.c). */
unsigned long long eidos_refresh_now(void)
{
    return eidos_platform_now_ns(g_boot_run.plat);
}

int eidos_refresh_span(unsigned long long *from, unsigned long long *to)
{
    *from = g_from;
    *to = g_to;
    return g_to > g_from;
}

/*
 * A key in a menu or a battle.  The game reads its keys at the start of a
 * tick, so a key waits for the next one.  With a frame rate set, a key that
 * goes down between two ticks brings the next tick on: it runs at this
 * refresh, and the one after it comes when it was due all along.  The game
 * runs the same ticks with the same keys, only this one sooner, by less than
 * a tick, so no count, no wait and no random draw is another one.  Never in a
 * multiplayer game, whose ticks others see, and never twice before the time
 * the tick was due.
 */
static struct { u32 buttons; int touch; } g_held;       /* what the last tick's keys had down */

static void keys_seen(void)
{
    BwInputState in;

    bw_input_current(&in);
    g_held.buttons = in.buttons;
    g_held.touch = in.touch;
}

static int key_brings(BootRun *run, u64 at, u64 due)
{
    BwInputState in;

    if (at + TICK_NS + 1000u < due || at >= due || bw_mp_state() != BW_MP_OFF || !eidos_refresh_ready()) {
        return 0;
    }
    bw_input_current(&in);
    return (in.buttons & ~g_held.buttons) != 0u || (in.touch && !g_held.touch) || eidos_platform_clicked(run->plat);
}

static void pump(BootRun *run, int tick)
{
    if (!(tick ? eidos_platform_pump(run->plat) : eidos_platform_pump_between(run->plat))) {
        boot_mp_wait_saves(run);
        boot_finish(0, "window closed");
    }
}

/* A tick's end without pictures of its own: the wait for the next tick, then
 * its keys.  The window's events come after the wait, just before the game's
 * next step reads the keys: taken before it, a key pressed while the frame
 * waited (most of a frame's time) reached the game a frame later. */
void boot_refresh_wait(BootRun *run)
{
    g_follow = eidos_platform_follow_refresh(run->plat, 0);
    g_early = 0;
    if (eidos_refresh_rate() <= 0.0 || !eidos_platform_paced(run->plat) || !eidos_refresh_ready()) {
        eidos_platform_wait_frame(run->plat);
    } else {
        const u64 due = eidos_platform_plan_frame(run->plat, eidos_frame_count(&run->loop));
        const u64 now = eidos_platform_now_ns(run->plat);
        const int whole = eidos_refresh_whole();     /* so many refreshes in a tick, and they divide it (docs/frame-rate.md) */
        u64 n = whole ? 0u : eidos_refresh_first(now), at;

        for (g_to = due; (at = whole ? due - TICK_NS + TICK_NS * n / (u64)whole : eidos_refresh_due(n)) < due; n++) {
            if (at < now) {
                continue;
            }
            eidos_platform_wait_until(run->plat, at);
            pump(run, 0);
            bw_input_publish_refresh();
            if (key_brings(run, at, due)) {
                g_early = at;
                g_sim.brought++;
                break;
            }
        }
        if (g_early == 0u) {
            eidos_platform_wait_until(run->plat, due);
        }
    }
    pump(run, 1);
    bw_input_publish_late();    /* without it the game reads the keys of the pump before this one */
    keys_seen();
}

/* The halt hook's end in such a tick: when the next one is due. */
void boot_refresh_plan(BootRun *run)
{
    const double rate = eidos_refresh_rate();

    /* a whole multiple of the tick is paced by the platform's own way */
    g_follow = eidos_platform_follow_refresh(run->plat, rate > 0.0 && eidos_refresh_whole() == 0
                                             && fabs(rate - eidos_platform_refresh_hz(run->plat)) < 1.0);
    g_from = g_to;
    g_to = eidos_platform_plan_frame(run->plat, eidos_frame_count(&run->loop));
    if (g_early != 0u) {
        g_from = g_early;
        g_early = 0;
    }
    if (g_from == 0 || g_from >= g_to || g_to - g_from > 100000000ull) {
        g_from = g_to > TICK_NS ? g_to - TICK_NS : 0;
    }
}

/* What the game's thread asked for, if anything (the halt hook's start). */
int boot_refresh_step(BootRun *run)
{
    const EidosRefresh *ask = eidos_field_refresh_asked != NULL ? eidos_field_refresh_asked() : NULL;

    if (ask == NULL) {
        return 0;
    }
    if (ask->show) {
        /* The swap is a write to the 3D hardware, and the last write stands
         * until the next one comes: without this each picture would be
         * shown one picture late. */
        g3d_hw_flush();
        boot_render_screens(run);
        if (ask->last_show) {
            boot_shots(run);
        }
        boot_present(run);
        if (sim_on()) {
            sim_present(run);
        }
        if (g_follow || sim_on()) {
            follow_vblank(run);
        }
        if (ask->last_show) {
            boot_script_shots(run);
        }
        eidos_rate_log_present();
    }
    if (g_early == 0u) {
        eidos_platform_wait_until(run->plat, ask->until);
    }
    pump(run, ask->tick);
    if (ask->tick) {
        bw_input_publish_late();
        keys_seen();
    } else {
        bw_input_publish_refresh();
        if (ask->may_press && key_brings(run, ask->until, g_to)) {
            g_early = ask->until;
            g_sim.brought++;
        }
    }
    eidos_field_refresh_done(g_early != 0u);
    return 1;
}
