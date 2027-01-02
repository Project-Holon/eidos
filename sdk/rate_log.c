/*
 * sdk/rate_log.c -- the record of a field run, for comparing two runs of
 * the game (docs/test-switches.md, EIDOS_RATE_LOG).
 *
 * A test's run writes one line for each thing that happens in the field,
 * with the game's own time in microseconds, so that a run at any frame rate
 * can be laid beside a run at the original one.  It reads the game's memory
 * after each step of the game and changes nothing of it, but for the two
 * random number generators, which it seeds once at the start: the DS seeds
 * them from its clock and its counters.
 *
 *   EIDOS_RATE_LOG=FILE    the record
 *   EIDOS_RATE_KEYS=FILE   the keys, by time and not by frame: lines
 *                          "AT KEYS HOLD" in milliseconds from the start,
 *                          "seed N", and "end AT", which ends the run
 *   EIDOS_RATE_RAM=FILE    a checksum of each 4 KB page of main memory, for
 *                          each tick (binary, 1024 words a tick)
 *
 *   EIDOS_RATE_FAULT=KIND:MS   one fault on purpose at that time, to prove
 *                          that a comparison sees it: `draw` (one random
 *                          draw too many), `place` (a person 1/4096 unit
 *                          off), `flag` (one bit of the save), `twice` (a
 *                          step's end seen twice), `key` (the keys read one
 *                          tick late from then on), `wait` (one script wait
 *                          a call longer), `miss` and `double` (the game
 *                          itself misses a step's end, or sees it twice)
 *   EIDOS_RATE_FORM=N      the player starts in another form (2 on the bicycle,
 *                          4 on the water)
 *   EIDOS_RATE_TRAINERS=1      at the start no trainer has been beaten: they see the player and stop him
 *
 *   EIDOS_RATE_DUMP=FILE@MS    the main memory (4 MB) and the program's own
 *                          variables at that time, to FILE.ram and FILE.var
 *
 *   EIDOS_RATE_PADS=FILE       instead of the keys by time: the pad of each
 *                          tick, lines "TICK BUTTONS" (hexadecimal) where it changes
 *   EIDOS_RATE_PAIRS=1         a record only after the field's update, with all
 *                          that came since the one before: for two programs
 *                          that do the same in another tick of the pair
 *
 *   EIDOS_RATE_SHOWN=FILE      what each picture between two ticks shows: "TIME
 *                          x y z  bx by bz  ex ey ez  frame part", the
 *                          player's place, its picture's, the camera's, the
 *                          frame, how much of the step is done, and of the
 *                          player's (field_time.c); then a thing that goes
 *                          with a person and a model's animation, if any
 *
 *   EIDOS_RATE_MOVED=FILE      each value of the game's that is on its way in such a picture: "TIME
 *                          PLACE FROM TO END PART" (field_time.c, eidos_field_moved_by and the animations)
 *
 *   EIDOS_RATE_HOST=FILE       the keys go by the computer's clock, not the game's, and FILE gets a
 *                          line for each picture shown: "TIME SUM SUM", when it was handed over
 *                          and checksums of where it has the map and the player, and
 *                          "TIME K KEYS" when the keys read change; in paced play, the time
 *                          from a key to the picture that shows it
 *
 * The record starts when the field has stood 120 ticks with no event (EIDOS_DEBUG_WARP
 * leaves after 60).
 *
 * A line is "TIME KIND ...":
 *   Z zone                       the zone the player is in
 *   E f0 f1 f2 f3                the running event's functions, innermost first
 *   P id x y z gx gy gz dir cmd seq bits   a person whose state changed
 *   T phase kind                 the player's step phase (3: a step ended)
 *   C ex ey ez tx ty tz          the camera's eye and target
 *   A e n x y z                  the place of the field's effect n
 *   A o n x y z frame ..         the 3D object n: its place unless the draw sets it, and its animations' frames
 *   B ex ey ez tx ty tz          a battle's camera, its eye and target
 *   G n x y z ox oy oz sum       a battle's picture n (a Pokemon or a trainer): its place, the offset of a shake, and a checksum of those and
 *                                its sizes, its turn and its marks (shown, see-through); "G n -" when it is gone
 *   R n                          n draws of the 64-bit generator in this tick
 *   M n                          n draws of the other one
 *   D offset old new             bytes of the save's work that changed
 *   V vm op at                   a script command, and where in its script
 *   W vm                         a script's wait has ended
 *   Q player seq                 a sequence started (music, effect, jingle)
 *   J number seq commands sum ticks steps cut voiced  a sequence has ended (rate_log.c, sound_end)
 *   K keys                       the keys the game's step reads
 *   X KEYS                       the keys the game's own key work holds, when they change
 *   U tick trg cont ahead        the keys an update of the field had, and how long
 *                                before it (microseconds) its player's part ran
 *   S early due                  the player's part of an update: with it (0),
 *                                early (1), early and a start (2)
 *   X n                          n ticks were not recorded: never expected
 *   F checksum size              the save's work at the end
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "dsmem.h"
#include "rate_log.h"
#include "../engine/g3d/hw3d.h"
#include "arm7/snd_seq.h"
#include "arm7/snd.h"
#include "types.h"

#define GAME_WEAK __attribute__((weak))

extern void *bw_dsref__GameSystemGlobal GAME_WEAK;
extern unsigned long long eidos_refresh_now(void) GAME_WEAK;    /* engine/boot/refresh.c */
extern u8 _GflUse[] GAME_WEAK;             /* sdk/game_globals.c */
extern void *bw_dsref_g_021469F8 GAME_WEAK;
extern void *GAMESYSTEM_GetEvent(void *gs) GAME_WEAK;
extern void *UI_GetContext(void) GAME_WEAK;
extern void *SAVE_CONTROL_Get(void) GAME_WEAK;
extern void *SAVE_CONTROL_GetWorkArea(void *save, u32 *size) GAME_WEAK;
extern void  GF_STANDARD_RandSeed(u32 seed) GAME_WEAK;
extern u32   GFL_USE_GetRandom(u32 range) GAME_WEAK;

/* The records read here, by the DS's offsets: the game's memory is the
 * DS's in the 32-bit program and in the 64-bit one's module. */
enum {
    GS_GAMEDATA = 0x1C, GS_FIELDMAP = 0x20,
    FM_CAMERA = 0x10, FM_MMDLSYS = 0x38, FM_PLAYER = 0x8C, FM_EFFECT = 0x94, FM_G3DOBJ = 0x130,
    EFFECT_SIZE = 0xD4, G3DOBJ_SIZE = 0x68, EFFECTS_MAX = 64, OBJECTS_MAX = 64,
    CAM_EYE = 0x3C, CAM_TARGET = 0x54,
    MS_MAX = 0x04, MS_BUF = 0x18, MMDL_SIZE = 0x100,
    FP_CORE = 0x04, CORE_PHASE = 0x10, CORE_KIND = 0x14,
    GD_PLAYERWORK = 4 + 4 * 0x44, GD_WALKCOUNT = 0x1C8, GD_WALKENABLED = 0x1C9,
    GFLUSE_RUNTIME = 0x10
};
#define PTR(p, at) (*(u8 *const *)((const u8 *)(p) + (at)))
#define W32(p, at) (*(const s32 *)((const u8 *)(p) + (at)))
#define H16(p, at) (*(const u16 *)((const u8 *)(p) + (at)))
#define S16(p, at) (*(const s16 *)((const u8 *)(p) + (at)))

#define KEYS_MAX   65536
#define PEOPLE_MAX 128
#define DRAWS_MAX  20000u

typedef struct KeyLine { u32 at, hold, keys; } KeyLine;   /* microseconds */

static struct {
    int read, on, started, ended, seed;
    FILE *out, *ram;
    unsigned long long ticks, now, start, left;   /* microseconds but for ticks */
    u32 quiet;
    KeyLine *keys;
    u32 key_count, key_first;
    u32 end_at;
    int zone;
    u32 event[4], keys_now, keys_read, phase, kind;
    s32 cam[6];
    u32 people[PEOPLE_MAX][11];
    s32 effects[EFFECTS_MAX][4], objects[OBJECTS_MAX][12];
    unsigned long long rng, rng_mul, rng_add;
    s32 mti;
    u32 mt0;
    u8 *save;
    u32 save_size;
    char fault[8];
    u32 fault_at, keys_before;
    int fault_done;
    int pairs;
    char *held;                 /* pairs: the lines since the last update, without their time */
    size_t held_size;
    u32 start_tick, *pads, pad_count;
    FILE *host;
    unsigned long long host_start;                 /* nanoseconds */
} g;

/* ------------------------------------------------------------------ */
/* The run's clock                                                      */
/* ------------------------------------------------------------------ */

/* A DS frame is 560190 cycles of 33513982 a second. */
static unsigned long long tick_us(unsigned long long ticks)
{
    return ticks * 560190ull * 1000000ull / 33513982ull;
}

static u32 since_start(void)
{
    return g.now - g.left > g.start ? (u32)(g.now - g.left - g.start) : 0;
}

/* A picture between two ticks: this long before the next (sdk/field_time.c). */
void eidos_rate_log_refresh(unsigned long long left_ns)
{
    g.left = left_ns / 1000ull;
}

void eidos_rate_log_moved(const s32 *at, s32 from, s32 to, s32 end, double part)
{
    static FILE *out;
    static int read;

    if (!read) {
        const char *e = getenv("EIDOS_RATE_MOVED");

        read = 1;
        out = e != NULL && *e != '\0' ? fopen(e, "w") : NULL;
    }
    if (out != NULL && g.started && !g.ended) {
        fprintf(out, "%u %p %d %d %d %.4f\n", (unsigned)since_start(), (const void *)at, (int)from, (int)to, (int)end, part);
    }
}

void eidos_rate_log_shown(double part, double player, const s32 *body, const s32 *board, const s32 *eye, const s32 *ride, const s32 *frame)
{
    static FILE *out;
    static int read;
    const s32 none[3] = { 0, 0, 0 };

    if (!read) {
        const char *e = getenv("EIDOS_RATE_SHOWN");

        read = 1;
        out = e != NULL && *e != '\0' ? fopen(e, "w") : NULL;
    }
    if (g.host != NULL && g.started && !g.ended && body != NULL) {
        fprintf(g.host, "%u S %d,%d\n", (unsigned)((eidos_refresh_now() - g.host_start) / 1000u), (int)body[0], (int)body[2]);
    }
    if (out == NULL || !g.started || g.ended) {
        return;
    }
    body = body != NULL ? body : none;
    board = board != NULL ? board : none;
    eye = eye != NULL ? eye : none;
    ride = ride != NULL ? ride : none;
    fprintf(out, "%u %d %d %d %d %d %d %d %d %d %u %.4f %.4f %d %d %d %d\n", (unsigned)since_start(), (int)body[0], (int)body[1], (int)body[2],
            (int)board[0], (int)board[1], (int)board[2], (int)eye[0], (int)eye[1], (int)eye[2],
            (unsigned)bw_input_frame_number(), part, player, (int)ride[0], (int)ride[1], (int)ride[2], frame != NULL ? (int)*frame : -1);
}

/* ------------------------------------------------------------------ */
/* The files                                                           */
/* ------------------------------------------------------------------ */

static u32 names_mask(const char *names)
{
    char one[16];
    u32 mask = 0;
    size_t n;

    while (*names != '\0') {
        n = strcspn(names, "+");
        if (n >= sizeof one) {
            return 0;
        }
        memcpy(one, names, n);
        one[n] = '\0';
        mask |= bw_input_button_by_name(one);
        names += n;
        if (*names == '+') {
            names++;
        }
    }
    return mask;
}

static void read_keys(const char *path)
{
    FILE *f = path != NULL ? fopen(path, "r") : NULL;
    char line[128], names[64];
    double at, hold;
    unsigned seed;

    g.end_at = 0xFFFFFFFFu;
    if (f == NULL) {
        return;
    }
    g.keys = (KeyLine *)calloc(KEYS_MAX, sizeof *g.keys);
    while (g.keys != NULL && fgets(line, sizeof line, f) != NULL) {
        if (sscanf(line, "end %lf", &at) == 1) {
            g.end_at = (u32)(at * 1000.0);
        } else if (sscanf(line, "seed %u", &seed) == 1) {
            g.seed = (int)seed;
        } else if (sscanf(line, "%lf %63s %lf", &at, names, &hold) == 3 && g.key_count < KEYS_MAX) {
            KeyLine *k = &g.keys[g.key_count++];

            k->at = (u32)(at * 1000.0);
            k->hold = (u32)(hold * 1000.0);
            k->keys = names_mask(names);
            if (k->keys == 0u) {
                fprintf(stderr, "eidos: rate log: no such key: %s\n", names);
            }
        }
    }
    fclose(f);
}

static void read_pads(const char *path)
{
    FILE *f = path != NULL ? fopen(path, "r") : NULL;
    unsigned tick, pad, i = 0, last = 0;

    if (f == NULL) {
        return;
    }
    g.pads = (u32 *)calloc(KEYS_MAX, sizeof *g.pads);
    while (g.pads != NULL && fscanf(f, "%u %x", &tick, &pad) == 2 && tick < KEYS_MAX) {
        for (; i < tick; i++) {
            g.pads[i] = last;
        }
        last = pad;
        g.pads[i++] = pad;
    }
    g.pad_count = i;
    fclose(f);
}

static int is_on(void)
{
    if (!g.read) {
        const char *path = getenv("EIDOS_RATE_LOG"), *ram = getenv("EIDOS_RATE_RAM");

        g.read = 1;
        g.seed = 1;
        if (path != NULL && *path != '\0') {
            g.out = fopen(path, "w");
            g.on = g.out != NULL;
            read_keys(getenv("EIDOS_RATE_KEYS"));
            read_pads(getenv("EIDOS_RATE_PADS"));
            g.pairs = getenv("EIDOS_RATE_PAIRS") != NULL;
            if (getenv("EIDOS_RATE_HOST") != NULL) {
                g.host = fopen(getenv("EIDOS_RATE_HOST"), "w");
            }
            if (getenv("EIDOS_RATE_FAULT") != NULL) {
                unsigned ms = 0;

                (void)sscanf(getenv("EIDOS_RATE_FAULT"), "%7[a-z]:%u", g.fault, &ms);
                g.fault_at = ms * 1000u;
            }
            if (ram != NULL && *ram != '\0') {
                g.ram = fopen(ram, "wb");
            }
        }
    }
    return g.on;
}

/* ------------------------------------------------------------------ */
/* What the rest of the port reports                                    */
/* ------------------------------------------------------------------ */

/* The fault asked for is due: true once. */
static int fault(const char *kind)
{
    if (g.fault_done || !g.started || g.ended || strcmp(g.fault, kind) != 0 || since_start() < g.fault_at) {
        return 0;
    }
    g.fault_done = 1;
    fprintf(stderr, "eidos: rate log: fault %s at %u\n", kind, (unsigned)since_start());
    return 1;
}

/* The keys the file holds down now: read where the port joins the keys of
 * its sources (sdk/input.c). */
u32 eidos_rate_keys(void)
{
    u32 t, i, mask = 0;

    if (!is_on() || !g.started || g.ended) {
        return 0;
    }
    if (g.pads != NULL) {
        i = (u32)g.ticks - g.start_tick + 1u;           /* the tick that will read them */
        return i < g.pad_count ? g.pads[i] : 0u;
    }
    t = g.host != NULL ? (u32)((eidos_refresh_now() - g.host_start) / 1000u) : since_start();
    for (i = g.key_first; i < g.key_count && g.keys[i].at <= t; i++) {
        if (t - g.keys[i].at < g.keys[i].hold) {
            mask |= g.keys[i].keys;
        }
    }
    if (g.host != NULL && mask != g.keys_before) {
        g.keys_before = mask;
        fprintf(g.host, "%u K %X\n", (unsigned)t, (unsigned)mask);
    }
    if (strcmp(g.fault, "key") == 0 && t >= g.fault_at) {
        const u32 late = g.keys_before;

        g.keys_before = mask;
        return late;
    }
    return mask;
}

/* A picture has gone to the window. */
void eidos_rate_log_present(void)
{
    const G3dSnapshot *s;
    u32 i, k, sum = 2166136261u, person = 2166136261u, n = 0;

    if (g.host == NULL || !g.started || g.ended) {
        return;
    }
    s = g3d_hw_snapshot();
    for (i = 0; s != NULL && i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];

        if ((p->tag & G3D_TAG_KIND) == G3D_TAG_BOARD) {
            const G3dVertex *v = &s->verts[s->idx[p->first]], *w = &s->verts[s->idx[p->first + 2u]];

            /* the board at the picture's middle: the player's */
            if (labs((long)v->x + w->x) < v->w / 8 && labs((long)v->y + w->y) < v->w / 2) {
                person = ((person ^ (u32)v->x) * 16777619u ^ (u32)v->y) * 16777619u;
            }
            continue;
        }
        if ((p->tag & G3D_TAG_KIND) != G3D_TAG_MAP || n >= 64u) {
            continue;
        }
        n++;
        for (k = 0; k < p->count; k++) {
            const G3dVertex *v = &s->verts[s->idx[p->first + k]];

            sum = ((sum ^ (u32)v->x) * 16777619u ^ (u32)v->y) * 16777619u;
        }
    }
    fprintf(g.host, "%u %08X %08X\n", (unsigned)((eidos_refresh_now() - g.host_start) / 1000u), (unsigned)sum, (unsigned)person);
}

/* A thing that happens within a tick: with its time, or with the update's. */
static void event_line(const char *line)
{
    if (!g.started || g.ended) {
        return;
    }
    if (g.pairs) {
        const size_t n = strlen(line);
        char *p = (char *)realloc(g.held, g.held_size + n + 1u);

        if (p != NULL) {
            memcpy(p + g.held_size, line, n + 1u);
            g.held = p;
            g.held_size += n;
        }
    } else {
        fprintf(g.out, "%u %s\n", (unsigned)since_start(), line);
    }
    if (g.pairs && g.held != NULL && (g.held = (char *)realloc(g.held, g.held_size + 2u)) != NULL) {
        strcpy(g.held + g.held_size, "\n");
        g.held_size++;
    }
}

static void event_lines_out(u32 t)
{
    char *p = g.held, *end;

    for (; p != NULL && (end = strchr(p, '\n')) != NULL; p = end + 1) {
        *end = '\0';
        fprintf(g.out, "%u %s\n", (unsigned)t, p);
    }
    free(g.held);
    g.held = NULL;
    g.held_size = 0;
}

/* The field's update begins with these keys (sdk/field_time.c). */
void eidos_rate_log_update(u32 trg, u32 cont, unsigned long long ahead_ns)
{
    if (g.started && !g.ended) {
        fprintf(g.out, "%u U %u %X %X %u\n", (unsigned)since_start(), (unsigned)g.ticks - g.start_tick + 1u,
                (unsigned)trg, (unsigned)cont, (unsigned)(ahead_ns / 1000ull));
    }
}

void eidos_rate_log_step(unsigned long long due_ns, int early)
{
    if (g.started && !g.ended) {
        fprintf(g.out, "%u S %d %llu\n", (unsigned)since_start(), early, due_ns / 1000ull);
    }
}

void eidos_rate_script(int vm, u32 op, u32 at)
{
    char line[64];

    snprintf(line, sizeof line, "V %d %u %u", vm, (unsigned)op, (unsigned)at);
    event_line(line);
}

void eidos_rate_script_wait_end(int vm)
{
    char line[32];

    snprintf(line, sizeof line, "W %d", vm);
    event_line(line);
}

/* The life of each sequence: `J number seq commands sum ticks steps cut voiced`, when it
 * ends: which one since the record's start (the order of the Q lines), what the
 * game told its player while it played (volume, pitch, pan ...; how many
 * commands, and their checksum), the notes' time it came to and how many
 * steps of the sound's own clock (5.2 ms) it lasted; cut: the game stopped or
 * replaced it; voiced: the last of the steps in which it had a voice. */
static struct Sound { int on; u32 number, seq, commands, sum, tick, steps, voiced, taken; } g_sound[BW_SNDSEQ_PLAYERS];
static u32 g_sounds;

static void sound_end(int n, int cut)
{
    struct Sound *s = &g_sound[n];
    char line[96];

    if (s->on) {
        cut = cut == 0 && s->taken != 0u ? (int)s->taken : cut;
        snprintf(line, sizeof line, "J %u %u %u %08X %u %u %d %u", (unsigned)s->number, (unsigned)s->seq, (unsigned)s->commands,
                 (unsigned)s->sum, (unsigned)s->tick, (unsigned)s->steps, cut, (unsigned)s->voiced);
        event_line(line);
        s->on = 0;
    }
}

void eidos_rate_sound_command(u32 id, const u64 *arg)
{
    const u32 n = (u32)arg[0] & 0xFFFFFFu;
    struct Sound *s = &g_sound[n < BW_SNDSEQ_PLAYERS ? n : 0];
    int i;

    if (id == BW_SND_CMD_STOP_SEQ && n < BW_SNDSEQ_PLAYERS) {
        sound_end((int)n, 1);
        return;
    }
    if (!g.started || n >= BW_SNDSEQ_PLAYERS || !s->on
        || (id != BW_SND_CMD_PLAYER_PARAM && id != BW_SND_CMD_TRACK_PARAM && id != BW_SND_CMD_MUTE_TRACK
            && id != BW_SND_CMD_PLAYER_LOCAL_VAR && id != BW_SND_CMD_PAUSE_SEQ && id != BW_SND_CMD_SKIP_SEQ)) {
        return;
    }
    s->commands++;
    s->sum = (s->sum ^ id ^ (u32)arg[0] >> 24 << 8) * 16777619u;
    for (i = 1; i < 4; i++) {
        s->sum = (s->sum ^ (u32)arg[i]) * 16777619u;
    }
}

/* Another sound took a voice of this player's: 2, its note was over and dying away; 3, it was still held.  It counts
 * when the player has no voice after it. */
void eidos_rate_voice_taken(int player, int dying)
{
    if (g_sound[player].on) {
        g_sound[player].taken = dying ? 2u : 3u;
    }
}

/* After a command: what it ended (also by dropping its data from the sound memory) was stopped by the game. */
void eidos_rate_sound_commanded(void)
{
    int n;

    for (n = 0; g.started && n < BW_SNDSEQ_PLAYERS; n++) {
        BwSndSeqPlayerInfo info;

        if (g_sound[n].on && ((void)bw_sndseq_player_info(n, &info), !info.active && !info.prepared)) {
            sound_end(n, 1);
        }
    }
}

void eidos_rate_sound_frame(void)
{
    int n;

    for (n = 0; g.started && n < BW_SNDSEQ_PLAYERS; n++) {
        if (g_sound[n].on) {
            BwSndSeqPlayerInfo info;

            (void)bw_sndseq_player_info(n, &info);
            if (!info.active && !info.prepared) {
                sound_end(n, 0);
            } else {
                g_sound[n].tick = (u32)info.tick;
                g_sound[n].steps++;
                if (info.channel_mask != 0u) {
                    g_sound[n].taken = 0;
                    g_sound[n].voiced = g_sound[n].steps;
                }
            }
        }
    }
}

void eidos_rate_sequence(int player, u32 seq)
{
    char line[48];

    snprintf(line, sizeof line, "Q %d %u", player, (unsigned)seq);
    event_line(line);
    if (g.started && player >= 0 && player < BW_SNDSEQ_PLAYERS) {
        sound_end(player, 1);
        memset(&g_sound[player], 0, sizeof g_sound[player]);
        g_sound[player].on = 1;
        g_sound[player].number = g_sounds++;
        g_sound[player].seq = seq;
    }
}

/* A script's wait has just ended; true: call it unfinished once more (the
 * fault `wait`). */
int eidos_rate_script_wait_fault(void)
{
    return fault("wait");
}

/* The player's form at the start of the record, once: a bit for each form (2 bicycle, 4 surfing). */
u32 eidos_rate_form(void)
{
    static int done;
    const char *e = getenv("EIDOS_RATE_FORM");

    if (done || !g.started || g.ended || e == NULL) {
        return 0;
    }
    done = 1;
    return (u32)atoi(e);
}

u32 eidos_rate_step_fault(u32 oldPhase, u32 phase)
{
    if (phase == 3u && fault("miss")) {
        return 0u;
    }
    if (oldPhase == 3u && phase == 1u && fault("double")) {       /* (the walk goes on) */
        return 3u;
    }
    return phase;
}

int eidos_rate_quit(void)
{
    return g.ended;
}

/* ------------------------------------------------------------------ */
/* The game's memory                                                    */
/* ------------------------------------------------------------------ */

static u8 *random_state(void)
{
    u8 *use = _GflUse;

    return use != NULL ? PTR(use, GFLUSE_RUNTIME) : NULL;
}

static u8 *twister(void)
{
    return &bw_dsref_g_021469F8 != NULL && bw_dsref_g_021469F8 != NULL ? *(u8 **)bw_dsref_g_021469F8 : NULL;
}

static u8 *save_work(u32 *size)
{
    *size = 0;
    return SAVE_CONTROL_Get != NULL && SAVE_CONTROL_GetWorkArea != NULL
         ? (u8 *)SAVE_CONTROL_GetWorkArea(SAVE_CONTROL_Get(), size) : NULL;
}

/* The battle's work (BtlvEffectWork, BtlvCamera, BtlvMcssWork of src/game/ov094, McssWork of src/game/arm9/mcss_types.h). */
static void log_battle(u32 t)
{
    enum { GBTLVEFF = 0x0220AF20, OV094_ID = 94, EFF_MCSS = 0x190, EFF_CAMERA = 0x19C, SPRITES = 14, SPRITE_SIZE = 0x5C,
           VALUES = 0xD4, VALUES_END = 0x150, BATTLE_EYE = 0x20, BATTLE_TARGET = 0x38, POS = 0xE0, OFS = 0x11C };
    static u32 was[SPRITES];
    static s32 cam[6];
    u8 *const *slot = (u8 *const *)bw_ds_try_ptr(GBTLVEFF), *eff = slot != NULL ? *slot : NULL, *w;
    s32 c[6];
    u32 i, k;

    if (eff < (u8 *)0x02000000u || eff >= (u8 *)0x02400000u || PTR(eff, EFF_CAMERA) == NULL || PTR(eff, EFF_MCSS) == NULL) {
        return;
    }
    memcpy(c, PTR(PTR(eff, EFF_CAMERA), 4) + BATTLE_EYE, 12);
    memcpy(c + 3, PTR(PTR(eff, EFF_CAMERA), 4) + BATTLE_TARGET, 12);
    if (memcmp(c, cam, sizeof c) != 0) {
        memcpy(cam, c, sizeof c);
        fprintf(g.out, "%u B %d %d %d %d %d %d\n", t, (int)c[0], (int)c[1], (int)c[2], (int)c[3], (int)c[4], (int)c[5]);
    }
    for (i = 0; i < SPRITES; i++) {
        u32 h = 0;

        w = PTR(PTR(eff, EFF_MCSS), 8 + i * SPRITE_SIZE);
        for (k = VALUES; w != NULL && k < VALUES_END; k += 4) {
            h = (h ^ (u32)W32(w, k)) * 16777619u + 1u;
        }
        if (h != was[i]) {
            was[i] = h;
            if (w == NULL) {
                fprintf(g.out, "%u G %u -\n", t, (unsigned)i);
            } else {
                fprintf(g.out, "%u G %u %d %d %d %d %d %d %08X\n", t, (unsigned)i, (int)W32(w, POS), (int)W32(w, POS + 4), (int)W32(w, POS + 8),
                        (int)W32(w, OFS), (int)W32(w, OFS + 4), (int)W32(w, OFS + 8), (unsigned)h);
            }
        }
    }
}

static void log_randoms(u32 t)
{
    u8 *r = random_state(), *m = twister();
    unsigned long long seed;
    u32 n = 0;

    if (r != NULL) {
        memcpy(&seed, r, 8);
        while (g.rng != seed && n < DRAWS_MAX) {
            g.rng = g.rng_mul * g.rng + g.rng_add;
            n++;
        }
        g.rng = seed;
        if (n != 0u) {
            fprintf(g.out, "%u R %u\n", t, (unsigned)n);    /* DRAWS_MAX: seeded again */
        }
    }
    if (m != NULL && (W32(m, 624 * 4) != g.mti || (u32)W32(m, 0) != g.mt0)) {
        fprintf(g.out, "%u M %d\n", t, (int)((W32(m, 624 * 4) - g.mti + 624) % 624));
        g.mti = W32(m, 624 * 4);
        g.mt0 = (u32)W32(m, 0);
    }
}

static void log_save(u32 t)
{
    u32 size, i, k;
    u8 *work = save_work(&size);

    if (work == NULL || g.save == NULL || size != g.save_size || memcmp(work, g.save, size) == 0) {
        return;
    }
    for (i = 0; i < size; i++) {
        if (work[i] == g.save[i]) {
            continue;
        }
        fprintf(g.out, "%u D %05X ", t, (unsigned)i);
        for (k = i; k < size && k < i + 16u && work[k] != g.save[k]; k++) {
            fprintf(g.out, "%02X", g.save[k]);
        }
        fputc(' ', g.out);
        for (; i < k; i++) {
            fprintf(g.out, "%02X", work[i]);
        }
        fputc('\n', g.out);
        i--;
    }
    memcpy(g.save, work, size);
}

static void log_people(u32 t, const u8 *sys)
{
    const u8 *m = PTR(sys, MS_BUF);
    u32 i, count = H16(sys, MS_MAX);

    for (i = 0; m != NULL && i < count && i < PEOPLE_MAX; i++, m += MMDL_SIZE) {
        u32 v[11];

        memset(v, 0, sizeof v);
        if ((W32(m, 0) & 1) != 0) {
            v[0] = (u32)W32(m, 0);
            v[1] = H16(m, 0x08);                               /* objId */
            v[2] = (u32)W32(m, 0x44); v[3] = (u32)W32(m, 0x48); v[4] = (u32)W32(m, 0x4C);
            v[5] = (u32)(s32)S16(m, 0x3C); v[6] = (u32)(s32)S16(m, 0x3E); v[7] = (u32)(s32)S16(m, 0x40);
            v[8] = H16(m, 0x18);                               /* the way they face */
            v[9] = H16(m, 0x26);                               /* the movement command */
            v[10] = H16(m, 0x28);                              /* its step */
        }
        if (memcmp(v, g.people[i], sizeof v) != 0) {
            memcpy(g.people[i], v, sizeof v);
            fprintf(g.out, "%u P %u %d %d %d %d %d %d %u %u %u %X\n", t, v[0] != 0u ? (unsigned)v[1] : 9999u,
                    (int)v[2], (int)v[3], (int)v[4], (int)v[5], (int)v[6], (int)v[7],
                    (unsigned)v[8], (unsigned)v[9], (unsigned)v[10], (unsigned)v[0]);
        }
    }
}

/* The field's effects and 3D objects (ov021's field_effect_types.h and field_g3dobj_types.h). */
static void log_effects(u32 t, const u8 *sys, const u8 *objs)
{
    const u8 *mgr = sys != NULL ? PTR(sys, 0x20) : NULL;
    u32 i, n = mgr != NULL ? (u32)W32(mgr, 0) : 0u;
    s32 v[12];
    int k;

    for (i = 0; i < n && i < EFFECTS_MAX; i++) {
        const u8 *e = PTR(mgr, 8) + i * EFFECT_SIZE;

        memset(v, 0, sizeof v);
        if (W32(e, 0) != 0) {
            v[0] = 1;
            memcpy(v + 1, e + 0x0C, 12);
        }
        if (memcmp(v, g.effects[i], sizeof g.effects[i]) != 0) {
            memcpy(g.effects[i], v, sizeof g.effects[i]);
            fprintf(g.out, "%u A e %u %d %d %d %d\n", t, (unsigned)i, (int)v[0], (int)v[1], (int)v[2], (int)v[3]);
        }
    }
    n = objs != NULL ? H16(objs, 6) : 0u;
    for (i = 0; i < n && i < OBJECTS_MAX; i++) {
        const u8 *o = PTR(objs, 0x0C) + i * G3DOBJ_SIZE;
        const u32 flags = (u32)W32(o, 0);

        memset(v, 0, sizeof v);
        if ((flags & 3u) == 1u) {
            v[0] = 1;
            if ((flags & 0x10u) == 0u) {        /* (manual draw: its effect sets the place) */
                memcpy(v + 1, o + 8, 12);
            }
            for (k = 0; k < 8; k++) {
                const u8 *anime = PTR(o, 0x48 + 4 * k), *a = anime != NULL ? PTR(anime, 4) : NULL;

                v[4 + k] = a != NULL ? W32(a, 0) : -1;
            }
        }
        if (memcmp(v, g.objects[i], sizeof v) != 0) {
            memcpy(g.objects[i], v, sizeof v);
            fprintf(g.out, "%u A o %u", t, (unsigned)i);
            for (k = 0; k < 12; k++) {
                fprintf(g.out, " %d", (int)v[k]);
            }
            fputc('\n', g.out);
        }
    }
}

static void log_field(u32 t, u8 *gs, const u8 *fm)
{
    const u8 *cam, *core, *player;
    u32 ev[4] = { 0, 0, 0, 0 };
    const u8 *e = (const u8 *)GAMESYSTEM_GetEvent(gs);
    int i, zone = H16(PTR(gs, GS_GAMEDATA) + GD_PLAYERWORK, 0);
    s32 c[6];

    if (zone != g.zone) {
        g.zone = zone;
        fprintf(g.out, "%u Z %d\n", t, zone);
    }
    for (i = 0; i < 4 && e != NULL; i++) {
        ev[i] = (u32)W32(e, 4);
        e = PTR(e, 0);
    }
    if (memcmp(ev, g.event, sizeof ev) != 0) {
        memcpy(g.event, ev, sizeof ev);
        fprintf(g.out, "%u E %X %X %X %X\n", t, (unsigned)ev[0], (unsigned)ev[1], (unsigned)ev[2], (unsigned)ev[3]);
    }
    if (fm == NULL) {
        return;
    }
    if (PTR(fm, FM_MMDLSYS) != NULL) {
        log_people(t, PTR(fm, FM_MMDLSYS));
    }
    log_effects(t, PTR(fm, FM_EFFECT), PTR(fm, FM_G3DOBJ));
    player = PTR(fm, FM_PLAYER);
    core = player != NULL ? PTR(player, FP_CORE) : NULL;
    if (core != NULL && ((u32)W32(core, CORE_PHASE) != g.phase || (u32)W32(core, CORE_KIND) != g.kind)) {
        g.phase = (u32)W32(core, CORE_PHASE);
        g.kind = (u32)W32(core, CORE_KIND);
        fprintf(g.out, "%u T %u %u\n", t, (unsigned)g.phase, (unsigned)g.kind);
    }
    cam = PTR(fm, FM_CAMERA);
    if (cam != NULL) {
        memcpy(c, cam + CAM_EYE, 12);
        memcpy(c + 3, cam + CAM_TARGET, 12);
        if (memcmp(c, g.cam, sizeof c) != 0) {
            memcpy(g.cam, c, sizeof c);
            fprintf(g.out, "%u C %d %d %d %d %d %d\n", t, (int)c[0], (int)c[1], (int)c[2],
                    (int)c[3], (int)c[4], (int)c[5]);
        }
    }
}

static void log_ram(void)
{
    static u32 sums[1024];
    const u32 *p = (const u32 *)(uintptr_t)0x02000000u;
    u32 page, i;

    if (g.ram == NULL) {
        return;
    }
    for (page = 0; page < 1024u; page++, p += 1024) {
        u32 h = 2166136261u;

        for (i = 0; i < 1024u; i++) {
            h = (h ^ p[i]) * 16777619u;
        }
        sums[page] = h;
    }
    fwrite(sums, sizeof sums, 1, g.ram);
}

/* EIDOS_RATE_DUMP: what the game holds, for a comparison name by name (the
 * program's variables are the game's too: its ARM9 ones live there). */
#if defined(_WIN32) && !defined(_WIN64)
extern u8 _data_start__[], _data_end__[], _bss_start__[], _bss_end__[];

static void write_file(const char *name, const char *end, const u8 *from, size_t n, const u8 *more, size_t more_n)
{
    char path[512];
    FILE *f;

    snprintf(path, sizeof path, "%s%s", name, end);
    f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(from, 1, n, f);
        fwrite(more, 1, more_n, f);
        fclose(f);
    }
}

static void dump(u32 t)
{
    static int done;
    const char *e = getenv("EIDOS_RATE_DUMP"), *at = e != NULL ? strrchr(e, '@') : NULL;
    char name[480];

    if (done || at == NULL || t < (u32)atoi(at + 1) * 1000u || (size_t)(at - e) >= sizeof name) {
        return;
    }
    done = 1;
    memcpy(name, e, (size_t)(at - e));
    name[at - e] = '\0';
    write_file(name, ".ram", (const u8 *)(uintptr_t)0x02000000u, 0x400000u, NULL, 0);
    write_file(name, ".var", _data_start__, (size_t)(_data_end__ - _data_start__), _bss_start__,
               (size_t)(_bss_end__ - _bss_start__));
    fprintf(stderr, "eidos: rate log: dump at %u, variables %p %u, %p %u\n", (unsigned)t, (void *)_data_start__,
            (unsigned)(_data_end__ - _data_start__), (void *)_bss_start__, (unsigned)(_bss_end__ - _bss_start__));
}
#else
static void dump(u32 t)
{
    (void)t;
}
#endif

extern void ZONEDATA_ResetEventFlag(void *eventWork, int flag) GAME_WEAK;
extern void *GAMESYSTEM_GetGameData(void *gameSystem) GAME_WEAK;
extern void *GAME_DATA_GetEventWork(void *gameData) GAME_WEAK;

static void trainers_again(void)
{
    unsigned i;

    if (getenv("EIDOS_RATE_TRAINERS") != NULL && ZONEDATA_ResetEventFlag != NULL) {
        void *work = GAME_DATA_GetEventWork(GAMESYSTEM_GetGameData(*(void **)bw_dsref__GameSystemGlobal));

        for (i = 1; i < 616u; i++) {
            ZONEDATA_ResetEventFlag(work, (int)i + 1420);     /* EVENT_TRAINER_ClearDefeatedFlag */
        }
    }
}

static void start(void)
{
    u8 *r = random_state(), *m = twister(), *work;

    g.started = 1;
    trainers_again();
    g.start = g.now;
    g.host_start = eidos_refresh_now != NULL ? eidos_refresh_now() : 0u;
    g.start_tick = (u32)g.ticks;
    g.zone = -1;
    if (r != NULL) {
        g.rng = 0x123456789ABCDEFull + (unsigned long long)g.seed * 0x9E3779B97F4A7C15ull;
        memcpy(r, &g.rng, 8);
        memcpy(&g.rng_mul, r + 8, 8);
        memcpy(&g.rng_add, r + 16, 8);
    }
    if (GF_STANDARD_RandSeed != NULL && m != NULL) {
        GF_STANDARD_RandSeed((u32)g.seed);
        g.mti = W32(m, 624 * 4);
        g.mt0 = (u32)W32(m, 0);
    }
    work = save_work(&g.save_size);
    if (work != NULL && g.save_size != 0u) {
        g.save = (u8 *)malloc(g.save_size);
        if (g.save != NULL) {
            memcpy(g.save, work, g.save_size);
        }
    }
    fprintf(stderr, "eidos: rate log: start at input frame %u, save work %u bytes, generators %s %s\n",
            (unsigned)bw_input_frame_number(), (unsigned)g.save_size, r != NULL ? "yes" : "NO", m != NULL ? "yes" : "NO");
}

static void finish(u32 t)
{
    u32 size, i, h = 2166136261u;
    u8 *work = save_work(&size);

    for (i = 0; work != NULL && i < size; i++) {
        h = (h ^ work[i]) * 16777619u;
    }
    fprintf(g.out, "%u F %08X %u\n", t, (unsigned)h, (unsigned)size);
    fclose(g.out);
    if (g.ram != NULL) {
        fclose(g.ram);
    }
    g.ended = 1;
}

/* After each step of the game (engine/boot/frame.c), before the next keys
 * are read. */
void eidos_rate_log_tick(void)
{
    u8 *gs, *fm;
    BwInputState in;
    u32 t;

    if (!is_on() || g.ended) {
        return;
    }
    g.ticks++;
    g.now = tick_us(g.ticks);
    gs = &bw_dsref__GameSystemGlobal != NULL && bw_dsref__GameSystemGlobal != NULL
       ? *(u8 **)bw_dsref__GameSystemGlobal : NULL;
    if (gs == NULL || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    fm = PTR(gs, GS_FIELDMAP);
    if (!g.started) {
        g.quiet = fm != NULL && GAMESYSTEM_GetEvent(gs) == NULL ? g.quiet + 1u : 0u;
        if (g.quiet < 120u || (H16(fm, 0xC8) >> 8) != 0u) {     /* (on the first half of the field's update) */
            return;
        }
        start();
    }
    t = since_start();
    bw_input_current(&in);
    if (in.buttons != g.keys_now) {
        g.keys_now = in.buttons;
        if (g.host != NULL) {           /* the game's tick has read them */
            fprintf(g.host, "%u S %X\n", (unsigned)((eidos_refresh_now() - g.host_start) / 1000u), (unsigned)in.buttons);
        }
        fprintf(g.out, "%u K %X\n", t, (unsigned)in.buttons);
    }
    if (UI_GetContext != NULL && UI_GetContext() != NULL) {
        const u32 *work = *(u32 **)UI_GetContext();         /* the game's key work: what its tick has read */

        if (work != NULL && work[6] != g.keys_read) {
            g.keys_read = work[6];
            fprintf(g.out, "%u X %X\n", t, (unsigned)work[6]);
        }
    }
    if (g.pairs && fm != NULL && PTR(gs, GS_GAMEDATA)[GD_WALKENABLED] != 0u && PTR(gs, GS_GAMEDATA)[GD_WALKCOUNT] == 0u) {
        return;                 /* the field's second tick */
    }
    event_lines_out(t);
    if (fm != NULL && g.fault[0] != 0 && PTR(fm, FM_MMDLSYS) != NULL && PTR(fm, FM_PLAYER) != NULL
        && PTR(PTR(fm, FM_PLAYER), FP_CORE) != NULL) {
        u8 *m = PTR(fm, FM_MMDLSYS), *core = PTR(PTR(fm, FM_PLAYER), FP_CORE), *w;
        u32 size;

        if (GFL_USE_GetRandom != NULL && fault("draw")) {
            (void)GFL_USE_GetRandom(0);
        }
        if (fault("place")) {
            *(s32 *)(PTR(m, MS_BUF) + 0x44) += 1;
        }
        w = save_work(&size);
        if (w != NULL && fault("flag")) {
            w[0x100] ^= 1u;
        }
        if (W32(core, CORE_PHASE) == 3 && fault("twice")) {
            *(s32 *)(core + CORE_PHASE) = 2;
        }
    }
    log_field(t, gs, fm);
    log_battle(t);
    log_randoms(t);
    log_save(t);
    log_ram();
    dump(t);
    if (g.host != NULL) {
        t = (u32)((eidos_refresh_now() - g.host_start) / 1000u);        /* (the keys' clock) */
    }
    while (g.key_first < g.key_count && g.keys[g.key_first].at + g.keys[g.key_first].hold < t) {
        g.key_first++;
    }
    if (t >= g.end_at) {
        finish(t);
    }
}
