/*
 * sdk/field_time.c -- the field at any frame rate (docs/frame-rate.md).
 *
 * The game's tick stays what it was, 59.83 a second, and everything that
 * counts stays on it.  With a frame rate set, the field's 3D is not drawn in
 * its two halves by the two ticks of its update: it is drawn whole, once for
 * each picture of the display, between a tick and the next.  Any rate goes
 * through this one loop.  Without one, nothing here runs and the game's own
 * order is untouched.
 *
 * The drawing is the game's, on the game's main thread, where its loop has
 * finished its work: after the vblank, the transfers to VRAM and the main
 * tasks (GFL_USE_PostIrqUpdate).  The window belongs to the thread that runs
 * while the game's sleep (engine/boot/refresh.c): the main thread asks and
 * sleeps on a queue of its own, with no vblank between, so no time passes
 * for the game.
 *
 * What moves
 * ----------
 *
 * The game works out one step of everything that moves in each update of the
 * field, every second tick.  Such a value is spread over the time of its
 * update: a picture shows the part of the step that is done at its moment.
 * There is no guess and nothing to correct: both ends are the game's.
 *
 * At a rate that is a whole multiple of the ticks (59.83, so 60, 120 or 240
 * on a display) the pictures stand at the same places in every tick, and each
 * shows what is done when it goes: the first after an update already moves,
 * the last shows the step's end, as the game's own picture does.  At another
 * rate that would ask, now and then, for a part of the next step, which the
 * game has not worked out: a picture then shows its own moment.
 *
 * The player
 * ----------
 *
 * The player has a clock of its own while it walks.  From rest, with no
 * direction held, a direction key starts it at the picture that reads the
 * key: the player's part of the field's next update runs then, and that
 * update does the rest and skips the part.  So the player's updates stay one
 * for one with the field's, each run at most two ticks early, and what an
 * update leaves behind is what it leaves in the original: the check for an
 * event, the change of zone, the keys, the step, the camera that follows
 * (stubs/ov/patch_ov021_fieldmap_update.c).  While the player moves its
 * updates keep the same distance to the field's, each step lasts two ticks
 * as ever; at rest, or when an event starts, it is on the field's clock
 * again.  An event found early is given to the game by the update itself:
 * nothing between sees it.
 *
 * The keys of an update are those since the last one that took keys.  They
 * are gathered at every picture with the game's own reading of the pad
 * (KEY_MainSys on a copy of its work), so none is lost between two clocks
 * and none is seen twice.
 *
 * The values are put in the game's records for the drawing alone and the
 * game's own are put back after it, so everything the game draws from them
 * (a person's shadow, a reflection) follows without knowing.
 *
 * A person the game places (FLDMMDL_InitPosition, a new person) or a camera
 * it cuts (FIELD_CAMERA_ReloadSetting) is there at once: the game says so,
 * nothing here goes by how far a thing went.
 *
 * A thing that goes with a person (the Pokemon it surfs on, a mark over its
 * head) is worked out from the person's place in the field's update.  What is
 * spread is its distance to the person: it stands where the person is shown.
 * RIDERS below says which effects do that.
 *
 * A model's animation moves on with G3D_SYSTEM_IncObjectAnimeFrame and
 * G3D_SYSTEM_LoopObjectAnimeFrame.  Such a step is spread like any other, and
 * the DS library shows a part of a frame where the animation asks for it.  A
 * frame that is set (G3D_SYSTEM_SetObjectAnimeFrame) is there at once.
 *
 * Tests: EIDOS_DRAW_AGAIN=N, without a frame rate, draws the field N more
 * times after each of its updates, with nothing changed between.
 *
 * symbols:
 *   FIELDMAP_DrawStart  0x02189084  thumb  ov021
 *   FIELDMAP_DrawEnd  0x021890AC  thumb  ov021
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "field_time.h"
#include "os.h"
#include "types.h"

#define GAME_WEAK __attribute__((weak))

extern void FIELDMAP_DrawStart(void *fieldMap) GAME_WEAK;
extern void FIELDMAP_DrawEnd(void *fieldMap) GAME_WEAK;
extern void G3D_SYSTEM_SwapBuffersMain(void) GAME_WEAK;
extern void G3D_SYSTEM_ApplyLookAt(void) GAME_WEAK;
extern void G3D_CAMERA_Reset(void *camera) GAME_WEAK;
extern void GFL_USE_DoVramTransfer(void) GAME_WEAK;
extern void GFL_USE_RunMainTasks(void) GAME_WEAK;
extern int  PARTICLE_DrawAllSystems(void) GAME_WEAK;
extern int  PARTICLE_UpdateAllSystems(void) GAME_WEAK;
extern void *GAMESYSTEM_GetEvent(void *gameSystem) GAME_WEAK;
extern void GAMESYSTEM_SetEvent(void *gameSystem, void *event) GAME_WEAK;
extern void GAMESYSTEM_UpdateEventActiveFlag(void *gameSystem) GAME_WEAK;
extern void *UI_GetContext(void) GAME_WEAK;
extern void KEY_MainSys(void *ui) GAME_WEAK;

/* The effects' tables of functions in the game's data (FieldEffectObjFuncs), to
 * know them by: an effect has a copy of its table (RIDERS). */
extern void *bw_dsref_ov021_sNamipokeGridFuncs GAME_WEAK;
extern void *bw_dsref_ov021_sNamipokeRailFuncs GAME_WEAK;
extern void *bw_dsref_ov021_sNamipokeSplashFuncs GAME_WEAK;
extern void *bw_dsref_ov021_gSplashModelObjFuncs GAME_WEAK;
extern void *bw_dsref_ov021_gGyoeHeldTaskHeader GAME_WEAK;
extern void *bw_dsref_ov021_sGyoeTaskHeader GAME_WEAK;
extern void *bw_dsref_ov021_sHideFuncs GAME_WEAK;
extern void *bw_dsref_ov021_sD06DenkiFollowFuncs GAME_WEAK;

/* sdk/os_thread.c, sdk/os_interrupt.c */
extern u32  OS_DisableInterrupts(void);
extern u32  OS_RestoreInterrupts(u32 state);
extern void OS_SleepThread(OSThreadQueue *queue);
extern void OS_WakeupThread(OSThreadQueue *queue);

/* sdk/rate_log.c */
extern void eidos_rate_log_refresh(unsigned long long left_ns);
extern void eidos_rate_log_shown(double part, double player, const s32 *body, const s32 *board, const s32 *eye, const s32 *ride, const s32 *frame);
extern void eidos_rate_log_moved(const s32 *at, s32 from, s32 to, s32 end, double part);
extern void eidos_rate_log_update(u32 trg, u32 cont, unsigned long long ahead_ns);
extern void eidos_rate_log_step(unsigned long long due_ns, int early);

/* The game's records by the DS's offsets (the ones sdk/rate_log.c reads). */
enum {
    FM_CAMERA = 0x10, FM_MMDLSYS = 0x38, FM_BBD_MMDL = 0xB0,
    CAM_G3D = 0x0C, G3DCAM_FOVSIN = 0x0C, G3DCAM_EYE = 0x20,
    MS_MAX = 0x04, MS_BUF = 0x18,
    MMDL_SIZE = 0x100, MMDL_STATUS = 0x00, MMDL_OBJID = 0x08, MMDL_GRIDX = 0x3C, MMDL_GRIDZ = 0x40, MMDL_POS = 0x44, MMDL_OUTER = 0x5C, MMDL_DRAWWORK = 0xC4, MMDL_PARAM = 0xE4,
    FM_GAMESYSTEM = 0x04, GS_CREATOR = 0x10, GS_CREATOR_ARG = 0x14, UI_SIZE = 0x44, UI_FRAMERATE = 0x3D, UI_FRAMECOUNTER = 0x3E,
    BBSYS_BOARD = 0x04, BB_ELEMS = 0x08, BB_COUNT = 0x0E, BBELEM_SIZE = 0x1C, BBELEM_POS = 0x04,
    FM_EFFECT = 0x94, FM_G3DOBJ = 0x130,
    FE_OBJMGR = 0x20, EM_COUNT = 0x00, EM_OBJS = 0x08, EFFECT_SIZE = 0xD4, EFFECT_ACTIVE = 0x00, EFFECT_POS = 0x0C, EFFECT_WORK = 0x18, EFFECT_FUNCS = 0xB8, EFFECT_FUNCS_SIZE = 5 * 4, EFFECT_TASK = 0xD0,
    GO_COUNT = 0x06, GO_OBJS = 0x0C, G3DOBJ_SIZE = 0x68, G3DOBJ_STATUS = 0x08,
    CAMERA_WORDS = 14, CAMERA_EYE = (G3DCAM_EYE - G3DCAM_FOVSIN) / 4      /* sine, cosine, aspect, scale, flags, eye, target, up */
};
#define PTR(p, at) (*(u8 *const *)((const u8 *)(p) + (at)))
#define H16(p, at) (*(const u16 *)((const u8 *)(p) + (at)))
#define USED 1u
#define PLAYER_ID 0xFFu         /* its place among the people */

/* Values that one update of the field moves from one place to another. */
#define WORDS_MAX 14
typedef struct Spread {
    s32 *at;                    /* in the game's memory; NULL: nothing */
    int words;
    s32 from[WORDS_MAX], to[WORDS_MAX];
    s32 held[WORDS_MAX];        /* what the game's memory holds: `to`, or older for a step made early */
    int in;                     /* the drawing's values are in the game's memory */
    const s32 *on;              /* it rides on this person's place: the first three words are the distance to it */
    int offset;                 /* ... and on the draw offset beside it */
    s32 end;                    /* a loop of so many frames, or 0 */
    int updates, age;           /* the step lasts so many updates of the scene (0: one), and so many of them are over */
} Spread;

/* The time in which a step is shown: the update's own two ticks, on the
 * host's clock. */
typedef struct Clock {
    unsigned long long from, length;
} Clock;

#define PEOPLE_MAX 128
typedef struct Person {
    const u8 *mmdl;             /* the game's record while it is in use */
    u16 id;
    Spread body;                /* its position and the draw offset of its own moves */
    Spread outer;               /* the draw offset others give it (what it rides on): on the field's clock */
    Spread board;               /* its picture's position */
} Person;

/* A thing that goes with a person. */
#define RIDES_MAX 64
typedef struct Ride {
    Spread s;
    const void *what;           /* the effect or the model it belongs to, and the person: another one is another thing */
    const u8 *mmdl;
    int taken;                  /* by the last update */
} Ride;

#define FRAMES_MAX 512

static struct {
    Person *people;             /* PEOPLE_MAX of them */
    Ride *rides;                /* RIDES_MAX */
    Spread *frames;             /* FRAMES_MAX: the animations the last update moved on */
    int ride_count, frame_count;
    int went[PEOPLE_MAX];       /* the last update moved this one, or left it: it is where its step ends */
    int count;
    Spread camera;              /* the field of view to `up` */
    int placed[PEOPLE_MAX];     /* the game has placed this one since the last update */
    int cut;                    /* ... the camera */
    int player;                 /* its place among the people, or -1 */
    Clock world, own;           /* the field's update; the player's */
    Clock view;                 /* the camera's: the player's, but for what only the field's update knows */
    double part;                /* how much of the field's step the picture being drawn shows */
} m;

static struct {
    void *map;                  /* the field whose pictures are made between the ticks */
    int updated;                /* ... by the first of its two ticks */
    int touched;                /* it was updated in this tick */
    int tick;                   /* what eidos_field_refresh_tick answers */
    int drawing;                /* a picture between two ticks is being drawn */
    int particles;              /* the field's draw also moves the particles: owed */
    int updating;               /* the field's update runs */
    int counts;                 /* the update has not been drawn yet: eidos_field_draw_counts */
    void *drawn;                /* EIDOS_DRAW_AGAIN: the field drawn in this tick */
    void *battle;               /* the battle whose pictures are made between the ticks, instead of a field's */
    const EidosBattleGame *battle_game;
    EidosRefresh ask;
    int asked;
    OSThreadQueue queue;
} g;

/* The player's clock. */
static struct {
    const EidosFieldGame *game;
    int on;                     /* the player walks on a clock of its own */
    unsigned long long ahead;   /* ... so long before the field's, ns */
    /* the parts of the field's next update that are done */
    int checked;                /* the check for an event */
    void *event;                /* ... and what it found */
    void *checked_by;           /* ... the function that did */
    int stepped;                /* and the player's part */
    int was_x, was_z;           /* ... the player's tile before it */
    int skip_move;              /* the update that skips it is running */
    int taken;                  /* ... its player is taken already */
    int changed;                /* ... but the rest of it has moved the player */
    int seen;                   /* the camera of that update was looked at early */
    int corrected;              /* ... and is another one */
    int waits;                  /* the next update is not done early: the player goes on with the field's clock */
    u32 trg, cont;              /* the keys it had */
} p;

/* The keys since an update last took them: the game's key work (KeyWork,
 * arm9/touchpanel_shared_types.h), kept beside the game's own. */
enum { KW_CONT = 6, KW_CONT30 = 9, KW_TRG30, KW_REPEAT30, KW_PENDCONT, KW_PENDTRG, KW_WORDS = 19 };
#define DIRECTIONS 0xF0u
static struct {
    u32 w[KW_WORDS];
    int valid, fresh;           /* it has read the pad of every tick so far; of this one */
    int pressed;                /* a direction, after none */
} k;

/* ------------------------------------------------------------------ */
/* What moves                                                          */
/* ------------------------------------------------------------------ */

/* What a riding value stands on, as the game's memory has it now. */
static s32 ridden(const Spread *s, int i)
{
    return s->on != NULL && i < 3 ? s->on[i] + (s->offset ? s->on[3 + i] : 0) : 0;
}

/* The update is over: its step goes from where the last one ended to here. */
static void spread_take(Spread *s, void *at, int words, int moved)
{
    const size_t size = (size_t)words * sizeof(s32);
    int i;

    moved = moved && s->at == at && s->words == words;
    s->at = (s32 *)at;
    s->words = words;
    if (at == NULL) {
        return;
    }
    if (moved) {
        memcpy(s->from, s->to, size);
    }
    memcpy(s->held, at, size);
    for (i = 0; i < words; i++) {
        s->to[i] = s->held[i] - ridden(s, i);
    }
    if (!moved) {
        memcpy(s->from, s->to, size);
    }
}

static void spread_put(Spread *s, double part)
{
    int i;

    s->in = s->at != NULL && memcmp(s->at, s->held, (size_t)s->words * sizeof(s32)) == 0
            && (s->on != NULL || memcmp(s->from, s->to, (size_t)s->words * sizeof(s32)) != 0
                || memcmp(s->held, s->to, (size_t)s->words * sizeof(s32)) != 0);
    if (!s->in) {
        return;                 /* at rest, or changed since the update: as it is */
    }
    for (i = 0; i < s->words; i++) {
        s->at[i] = s->from[i] + (s32)floor(((double)s->to[i] - (double)s->from[i]) * part + 0.5) + ridden(s, i);
    }
    if (s->end != 0 && s->at[0] >= s->end) {
        s->at[0] = s->held[0];  /* the loop starts again */
    }
}

static void spread_back(Spread *s)
{
    if (s->in) {
        memcpy(s->at, s->held, (size_t)s->words * sizeof(s32));
        s->in = 0;
    }
}

/* The game places a person: `mmdl` is one of its records. */
void eidos_field_placed(void *mmdl)
{
    int i;

    for (i = 0; i < m.count; i++) {
        if (m.people[i].mmdl == (const u8 *)mmdl) {
            m.placed[i] = 1;
        }
    }
}

void eidos_field_camera_cut(void)
{
    m.cut = 1;
}

static void moves_forget(void)
{
    Person *people = m.people;
    Ride *rides = m.rides;
    Spread *frames = m.frames;

    memset(&m, 0, sizeof m);
    m.people = people;
    m.rides = rides;
    m.frames = frames;
    m.player = -1;
    p.seen = 0;
    p.on = 0;                   /* (what is done of the next update stays done) */
    p.ahead = 0;
}

static double part_of(const Clock *c, unsigned long long moment)
{
    double part = 1.0;

    if (c->length != 0u) {
        part = moment > c->from ? (double)(moment - c->from) / (double)c->length : 0.0;
    }
    return part > 0.999999 ? 1.0 : part;        /* (a tick is no whole number of nanoseconds) */
}

/* The next step starts from what is shown of this one, `part` of it: only
 * for a value the game has changed in the middle of its step. */
static void spread_cut(Spread *s, double part)
{
    int i;

    for (i = 0; s->at != NULL && i < s->words; i++) {
        s->to[i] = s->from[i] + (s32)floor(((double)s->to[i] - (double)s->from[i]) * part + 0.5);
    }
}

static int spread_same(const Spread *s)
{
    return s->at != NULL && memcmp(s->at, s->to, (size_t)s->words * sizeof(s32)) == 0;
}

/* The picture of a person drawn as a billboard. */
static void *board_of(void *map, u8 *mmdl)
{
    u8 *sys = PTR(map, FM_BBD_MMDL), *board = sys != NULL ? PTR(sys, BBSYS_BOARD) : NULL;
    const u16 id = H16(mmdl, MMDL_DRAWWORK);

    if (board == NULL || (H16(mmdl, 4) & 2u) == 0u || mmdl[MMDL_PARAM + 2] != 1u || id >= H16(board, BB_COUNT)) {
        return NULL;            /* (moveBit 2: its drawing is set up) */
    }
    return PTR(board, BB_ELEMS) + (size_t)id * BBELEM_SIZE + BBELEM_POS;
}

static void camera_take(void *map, int moved)
{
    u8 *camera = PTR(map, FM_CAMERA);

    spread_take(&m.camera, camera != NULL ? PTR(camera, CAM_G3D) + G3DCAM_FOVSIN : NULL, CAMERA_WORDS, moved && !m.cut);
    m.cut = 0;
}

/* The camera of an update whose player's part is done early (EidosFieldGame.look). */
static void camera_seen(void *map)
{
    camera_take(map, 1);
    p.seen = 1;
}

static void person_take(void *map, int i, u8 *mmdl, int early, int *cut)
{
    Person *q = &m.people[i];
    const u16 id = H16(mmdl, MMDL_OBJID);
    const int used = (H16(mmdl, MMDL_STATUS) & USED) != 0u;
    const int moved = used && q->body.at != NULL && q->mmdl == mmdl && q->id == id && !m.placed[i];

    if (used && id == PLAYER_ID) {
        m.player = i;
        if (!moved) {
            *cut = 1;           /* the camera goes with the player */
        }
    }
    q->mmdl = mmdl;
    q->id = id;
    if (!early) {
        spread_take(&q->outer, used ? mmdl + MMDL_OUTER : NULL, 3, moved);
    }
    spread_take(&q->body, used ? mmdl + MMDL_POS : NULL, 6, moved);
    spread_take(&q->board, used ? board_of(map, mmdl) : NULL, 3, moved);
    m.placed[i] = 0;
    m.went[i] = moved;
}

/* After the player's part of an update, before the rest of it. */
static void player_take(void *map)
{
    u8 *sys = PTR(map, FM_MMDLSYS);
    int cut = 0;

    if (sys != NULL && m.player >= 0) {
        person_take(map, m.player, PTR(sys, MS_BUF) + (size_t)m.player * MMDL_SIZE, 1, &cut);
    }
    m.cut |= cut;
}

/* A value of `what` that goes with the person `mmdl`; `offset`: with its draw
 * offset too.  `free` words of its own, if any, follow the three of its place. */
static void ride_take(const void *what, const u8 *mmdl, s32 *at, int words, int offset)
{
    const u8 *buf = PTR(PTR(g.map, FM_MMDLSYS), MS_BUF);
    const size_t person = mmdl >= buf ? (size_t)(mmdl - buf) / MMDL_SIZE : PEOPLE_MAX;
    Ride *r = NULL;
    int i, moved;

    if (person >= (size_t)m.count) {
        return;
    }
    for (i = 0; i < m.ride_count && r == NULL; i++) {
        if (m.rides[i].s.at == at) {
            r = &m.rides[i];
        }
    }
    if (r == NULL) {
        if (m.ride_count == RIDES_MAX) {
            return;
        }
        r = &m.rides[m.ride_count++];
        memset(r, 0, sizeof *r);
    }
    moved = r->what == what && r->mmdl == mmdl && m.went[person];
    r->what = what;
    r->mmdl = mmdl;
    r->taken = 1;
    r->s.on = (const s32 *)(mmdl + MMDL_POS);
    r->s.offset = offset;
    spread_take(&r->s, at, words, moved);
}

/* The effects that go with a person, by their functions: where their work keeps
 * the person, whether they stand on its draw offset too, and what of theirs
 * is drawn beside the effect's own place. */
static const struct {
    void **funcs;
    u8 mmdl;                    /* the person in the effect's work */
    u8 parent;                  /* ... it is the work of the effect named there */
    u8 offset;
    u8 object[2];               /* the numbers of objects it places (their place and size); 0xFF: none */
    u8 place;                   /* a second place; 0xFF: none */
} RIDERS[] = {
    { &bw_dsref_ov021_sNamipokeGridFuncs, 0x20, 0, 1, { 0x18, 0x54 }, 0xFF },   /* the Pokemon surfed on, its wake (fldeff_namipoke.c) */
    { &bw_dsref_ov021_sNamipokeRailFuncs, 0x20, 0, 1, { 0xFF, 0xFF }, 0xFF },
    { &bw_dsref_ov021_sNamipokeSplashFuncs, 0x20, 1, 1, { 0xFF, 0xFF }, 0xFF },
    { &bw_dsref_ov021_gSplashModelObjFuncs, 0x04, 0, 0, { 0xFF, 0xFF }, 0xFF }, /* the rings around who stands in water (fldeff_splash.c) */
    { &bw_dsref_ov021_gGyoeHeldTaskHeader, 0x0C, 0, 0, { 0xFF, 0xFF }, 0xFF },   /* the marks over a head (fldeff_gyoe.c) */
    { &bw_dsref_ov021_sGyoeTaskHeader, 0x0C, 0, 0, { 0xFF, 0xFF }, 0xFF },
    { &bw_dsref_ov021_sHideFuncs, 0x08, 0, 0, { 0xFF, 0xFF }, 0xFF },           /* what a person hides under (fldeff_hide.c) */
    { &bw_dsref_ov021_sD06DenkiFollowFuncs, 0x10, 0, 0, { 0xFF, 0xFF }, 0x28 }, /* the electric rocks' glow (fldeff_d06denki.c) */
};

static s32 *object_place(void *map, unsigned id)
{
    u8 *objs = PTR(map, FM_G3DOBJ);

    return objs != NULL && id < H16(objs, GO_COUNT) ? (s32 *)(PTR(objs, GO_OBJS) + (size_t)id * G3DOBJ_SIZE + G3DOBJ_STATUS) : NULL;
}

static void rides_take(void *map)
{
    u8 *sys = PTR(map, FM_EFFECT), *mgr = sys != NULL ? PTR(sys, FE_OBJMGR) : NULL, *people = PTR(map, FM_MMDLSYS);
    const u32 count = mgr != NULL ? *(const u32 *)(mgr + EM_COUNT) : 0u;
    int i, k;
    u32 n;
    size_t j;

    for (i = 0; i < m.ride_count; i++) {
        m.rides[i].taken = 0;
    }
    if (people == NULL) {
        m.ride_count = 0;
        return;
    }
    for (n = 0; n < count; n++) {
        u8 *effect = PTR(mgr, EM_OBJS) + (size_t)n * EFFECT_SIZE, *work = effect + EFFECT_WORK;

        for (j = 0; *(const u32 *)(effect + EFFECT_ACTIVE) != 0u && j < sizeof RIDERS / sizeof RIDERS[0]; j++) {
            const u8 *mmdl;

            if (RIDERS[j].funcs == NULL || *RIDERS[j].funcs == NULL
                || memcmp(effect + EFFECT_FUNCS, *RIDERS[j].funcs, EFFECT_FUNCS_SIZE) != 0) {
                continue;
            }
            mmdl = PTR(work, RIDERS[j].mmdl);
            if (RIDERS[j].parent) {
                mmdl = mmdl != NULL ? PTR(mmdl + EFFECT_WORK, RIDERS[j].mmdl) : NULL;
            }
            ride_take(effect, mmdl, (s32 *)(effect + EFFECT_POS), 3, RIDERS[j].offset);
            if (RIDERS[j].place != 0xFFu) {
                ride_take(effect, mmdl, (s32 *)(work + RIDERS[j].place), 3, RIDERS[j].offset);
            }
            for (k = 0; k < 2; k++) {
                s32 *at = RIDERS[j].object[k] != 0xFFu ? object_place(map, H16(work, RIDERS[j].object[k])) : NULL;

                if (at != NULL) {
                    ride_take(effect, mmdl, at, 6, RIDERS[j].offset);
                }
            }
        }
    }
    /* the people that are models (FLDMMDL_DRAW_DrawEffect, the game's way of drawing 12) */
    for (i = 0; i < m.count; i++) {
        const u8 *mmdl = m.people[i].mmdl;

        if ((H16(mmdl, MMDL_STATUS) & USED) != 0u && (H16(mmdl, 4) & 2u) != 0u && mmdl[MMDL_PARAM + 2] == 2u && mmdl[MMDL_PARAM + 3] == 12u) {
            s32 *at = object_place(map, H16(mmdl, MMDL_DRAWWORK));

            if (at != NULL) {
                ride_take(mmdl, mmdl, at, 3, 1);
            }
        }
    }
    for (i = k = 0; i < m.ride_count; i++) {
        if (m.rides[i].taken) {
            if (k != i) {
                m.rides[k] = m.rides[i];
            }
            k++;
        }
    }
    m.ride_count = k;
}

/* A model's animation moves on by a step in the field's update: from `from`,
 * the memory holds where the game has put it. */
static void frame_moves(s32 *at, s32 from, s32 step, s32 end)
{
    Spread *s = NULL;
    int i;

    if (!g.updating || m.frames == NULL) {
        return;
    }
    for (i = 0; i < m.frame_count && s == NULL; i++) {
        if (m.frames[i].at == at) {
            s = &m.frames[i];   /* twice in one update */
        }
    }
    if (s == NULL) {
        if (m.frame_count == FRAMES_MAX) {
            return;
        }
        s = &m.frames[m.frame_count++];
        memset(s, 0, sizeof *s);
        s->at = at;
        s->words = 1;
        s->from[0] = from;
    }
    s->held[0] = *at;
    s->to[0] = end != 0 ? from + step : *at;
    s->end = end;
    if (end != 0 && step < 0) {
        s->from[0] = s->to[0] = *at;    /* a loop that has turned over backwards: no part of it */
    }
}

/* How much of its step a value of the list shows in this picture. */
static double frame_part(const Spread *s)
{
    return s->updates > 1 ? (s->age + m.part) / s->updates : m.part;
}

/* A new update of the scene: the steps that are over leave the list, and so
 * does one whose value was put somewhere else since. */
static void frames_next(void)
{
    int i, n = 0;

    for (i = 0; i < m.frame_count; i++) {
        Spread *s = &m.frames[i];

        if (++s->age < s->updates && s->at[0] == s->held[0]) {
            m.frames[n++] = *s;
        }
    }
    m.frame_count = n;
}

/* The next update comes sooner, with `part` of this one's time gone: what is
 * on its way goes on from where it is shown now, over the updates it has
 * left, and the step that update makes adds to its way.  Its speed stays the
 * same, for the next update's time is longer by as much. */
static void frames_cut(double part)
{
    int i;

    for (i = 0; i < m.frame_count; i++) {
        Spread *s = &m.frames[i];

        m.part = part;
        s->from[0] += (s32)floor(((double)s->to[0] - (double)s->from[0]) * frame_part(s) + 0.5);
        s->updates = s->updates - s->age > 2 ? s->updates - s->age - 1 : 1;
        s->age = s->end != 0 ? 1 : -1;      /* (a loop that has just started again is where the update has it) */
    }
}

/* A value of the game's own that the scene's update has just moved by `step`
 * (sdk/field_time.h). */
void eidos_field_moved_by(void *at, s32 step)
{
    eidos_moved_over(at, step, 1);
}

void eidos_moved_over(void *at, s32 step, int updates)
{
    Spread *s;
    int i;

    if (!g.updating || m.frames == NULL) {
        return;
    }
    for (i = 0; i < m.frame_count && m.frames[i].at != at; i++) {
    }
    if (i == FRAMES_MAX) {
        return;
    }
    s = &m.frames[i];
    if (i == m.frame_count) {
        m.frame_count++;
        memset(s, 0, sizeof *s);
        s->at = (s32 *)at;
        s->words = 1;
        s->from[0] = *(s32 *)at;
    } else if (s->age != 0) {   /* a new step before the last one's time was over: from what is shown of it */
        m.part = 0.0;
        s->from[0] += (s32)floor(((double)s->to[0] - (double)s->from[0]) * frame_part(s) + 0.5) + *(s32 *)at - s->to[0];
        s->age = 0;
    } else {
        s->from[0] += *(s32 *)at - s->to[0];    /* twice in one update: the ways add up */
    }
    s->from[0] -= step;
    s->updates = updates;
    s->to[0] = s->held[0] = *(s32 *)at;
}

/* A whole number of the game's that is spread, in 1/4096: a picture can show it between two of them. */
s32 eidos_field_shown_fx(const s32 *at)
{
    int i;

    for (i = 0; g.drawing && i < m.frame_count; i++) {
        if (m.frames[i].at == at && m.frames[i].words == 1 && m.frames[i].end == 0) {
            return (m.frames[i].from[0] * 4096) + (s32)floor((double)(m.frames[i].to[0] - m.frames[i].from[0]) * frame_part(&m.frames[i]) * 4096.0 + 0.5);
        }
    }
    return *at * 4096;
}

/* The game's two ways to move an animation on (src/game/arm9/g3d_system.c). */
typedef struct AnmObj {         /* NNSG3dAnmObj */
    s32 frame, ratio;
    const struct { u8 category0, revision, category1[2]; u16 frames; } *res;    /* NNSG3dResAnmCommon */
} AnmObj;

static AnmObj *anime_of(void *object, int index)
{
    void *anime = ((void **)PTR(object, 8))[index];     /* G3dObject.anmTbl, G3dAnime.anmObj */

    return anime != NULL ? (AnmObj *)PTR(anime, 4) : NULL;
}

int G3D_SYSTEM_IncObjectAnimeFrame(void *object, int index, s32 step)
{
    AnmObj *a = anime_of(object, index);
    s32 from, end;
    int goes = 1;

    if (a == NULL) {
        return 0;
    }
    from = a->frame;
    end = (s32)((u32)a->res->frames << 12);
    a->frame = from + step;
    if (a->frame >= end) {
        a->frame = end - 0x1000;
        goes = 0;
    } else if (a->frame < 0) {
        a->frame = 0;
        goes = 0;
    }
    frame_moves(&a->frame, from, step, 0);
    return goes;
}

int G3D_SYSTEM_LoopObjectAnimeFrame(void *object, int index, s32 step)
{
    AnmObj *a = anime_of(object, index);
    s32 from, end;
    int goes = 1;

    if (a == NULL) {
        return 0;
    }
    from = a->frame;
    end = (s32)((u32)a->res->frames << 12);
    a->frame = from + step;
    if (a->frame >= end) {
        a->frame = 0;
        goes = 0;
    } else if (a->frame < 0) {
        a->frame = end;
        goes = 0;
    }
    frame_moves(&a->frame, from, step, goes ? 0 : end);
    return goes;
}

/* After each update of the field. */
static void moves_take(void *map)
{
    u8 *sys = PTR(map, FM_MMDLSYS);
    const int player = p.taken ? m.player : -1;
    int i, cut = 0;

    /* The player's part was done early: its step goes on, but for what the
     * rest of the update has changed.  So does the camera's. */
    if (p.taken) {
        const double part = m.own.length != 0u ? (double)p.ahead / (double)m.own.length : 1.0;

        if (player >= 0 && !spread_same(&m.people[player].body)) {
            spread_cut(&m.people[player].body, part);
            spread_cut(&m.people[player].board, part);
            p.changed = 1;
        }
        p.taken = !p.changed;
        p.corrected = !p.changed && !(p.seen && spread_same(&m.camera));
        if (p.seen && (p.changed || p.corrected)) {
            spread_cut(&m.camera, m.view.length != 0u ? (double)p.ahead / (double)m.view.length : 1.0);
        }
    } else {
        m.player = -1;
    }
    m.count = 0;
    if (sys != NULL) {
        m.count = H16(sys, MS_MAX) < PEOPLE_MAX ? H16(sys, MS_MAX) : PEOPLE_MAX;
    }
    for (i = 0; i < m.count; i++) {
        u8 *mmdl = PTR(sys, MS_BUF) + (size_t)i * MMDL_SIZE;

        if (i != player || !p.taken) {
            person_take(map, i, mmdl, 0, &cut);
        } else {
            spread_take(&m.people[i].outer, mmdl + MMDL_OUTER, 3, 1);
        }
    }
    if (p.taken && p.seen && !p.corrected && !m.cut) {
        memcpy(m.camera.held, m.camera.to, sizeof m.camera.held);
    } else {
        camera_take(map, !cut);
    }
    p.seen = 0;
    rides_take(map);
}

static void moves_put(unsigned long long moment)
{
    const double world = part_of(&m.world, moment), own = part_of(&m.own, moment);
    int i;

    m.part = world;
    for (i = 0; i < m.count; i++) {
        const double part = i == m.player ? own : world;

        spread_put(&m.people[i].body, part);
        spread_put(&m.people[i].outer, world);
        spread_put(&m.people[i].board, part);
    }
    for (i = 0; i < m.ride_count; i++) {
        spread_put(&m.rides[i].s, world);       /* (after the people: it stands on what is shown of them) */
    }
    for (i = 0; i < m.frame_count; i++) {
        spread_put(&m.frames[i], frame_part(&m.frames[i]));
    }
    spread_put(&m.camera, part_of(&m.view, moment));
    if (g.battle != NULL) {
        g.battle_game->view();
    }
}

static void moves_back(void)
{
    int i;

    for (i = 0; i < m.count; i++) {
        spread_back(&m.people[i].body);
        spread_back(&m.people[i].outer);
        spread_back(&m.people[i].board);
    }
    for (i = 0; i < m.ride_count; i++) {
        spread_back(&m.rides[i].s);
    }
    for (i = 0; i < m.frame_count; i++) {
        spread_back(&m.frames[i]);
    }
    spread_back(&m.camera);
    if (g.battle != NULL) {
        g.battle_game->view();
    }
}

/* ------------------------------------------------------------------ */
/* The keys of an update                                               */
/* ------------------------------------------------------------------ */

/* After the window's thread has read the pad: as the game's tick reads it,
 * into the copy, where they add up until an update takes them. */
static void keys_poll(int tick)
{
    u8 ui[UI_SIZE];
    u32 *real = *(u32 **)UI_GetContext();
    u32 before;

    if (!k.valid) {
        memcpy(k.w, real, sizeof k.w);
        k.valid = 1;
        k.pressed = 0;
    }
    memcpy(k.w, real, 3u * sizeof k.w[0]);      /* the control mode */
    memcpy(ui, UI_GetContext(), sizeof ui);
    *(u32 **)ui = k.w;
    ui[UI_FRAMECOUNTER] = 1;                    /* (adds up, takes nothing) */
    before = k.w[KW_CONT];
    KEY_MainSys(ui);
    if ((k.w[KW_CONT] & DIRECTIONS) != 0u && (before & DIRECTIONS) == 0u) {
        k.pressed = 1;
    }
    k.fresh |= tick;
}

static void keys_set(u32 *work, u32 trg, u32 cont)
{
    work[KW_CONT30] = cont;
    work[KW_TRG30] = trg;
    work[KW_REPEAT30] |= trg;
}

static void keys_take(u32 *trg, u32 *cont)
{
    *trg = k.w[KW_PENDTRG];
    *cont = k.w[KW_PENDCONT];
    k.w[KW_PENDTRG] = k.w[KW_PENDCONT] = 0;
    k.pressed = 0;
}

/* The keys of the field's update that begins. */
static void keys_update(void)
{
    if (!k.valid || !k.fresh) {
        k.valid = 0;            /* not every tick was seen: the game's own */
        return;
    }
    if (!p.checked) {
        keys_take(&p.trg, &p.cont);
    }
    keys_set(*(u32 **)UI_GetContext(), p.trg, p.cont);
    eidos_rate_log_update(p.trg, p.cont, p.checked ? p.ahead : 0u);
}

/* ------------------------------------------------------------------ */
/* The player's part of an update                                      */
/* ------------------------------------------------------------------ */

typedef void *(*EventCreator)(void *gameSystem, void *arg);

/* The check for an event, the first thing of an update (GAMESYSTEM_Main);
 * the function is the game's (arm9/game_event.c). */
int GAME_EVENT_StartByCreator(void *gameSystem, EventCreator creator, void *arg)
{
    void *event = p.event;
    const int checked = p.checked && p.checked_by == (void *)creator;

    keys_update();
    p.checked = 0;
    p.event = NULL;
    if (GAMESYSTEM_GetEvent(gameSystem) != NULL || creator == NULL) {
        return 0;
    }
    if (!checked) {
        event = creator(gameSystem, arg);
    }
    if (event == NULL) {
        return 0;
    }
    GAMESYSTEM_SetEvent(gameSystem, event);
    return 1;
}

/* What the player's early part has made: the update would work on it before it
 * is drawn, so no picture has it until then. */
#define MADE_MAX 128u
static struct {
    void *task[MADE_MAX];
    u32 kind[MADE_MAX];                 /* the objects', by their first word */
    u8 effect[MADE_MAX], object[MADE_MAX];
    int any;
} made;

static u32 effect_count(void *map, u8 **objs)
{
    u8 *sys = PTR(map, FM_EFFECT), *mgr = sys != NULL ? PTR(sys, FE_OBJMGR) : NULL;
    const u32 n = mgr != NULL ? *(const u32 *)(mgr + EM_COUNT) : 0u;

    *objs = n != 0u ? PTR(mgr, EM_OBJS) : NULL;
    return n < MADE_MAX ? n : MADE_MAX;
}

static u32 object_count(void *map, u8 **objs)
{
    u8 *ctrl = PTR(map, FM_G3DOBJ);
    const u32 n = ctrl != NULL ? H16(ctrl, GO_COUNT) : 0u;

    *objs = n != 0u ? PTR(ctrl, GO_OBJS) : NULL;
    return n < MADE_MAX ? n : MADE_MAX;
}

static void made_look(void *map, int after)
{
    u8 *effects, *objects;
    const u32 ne = effect_count(map, &effects), no = object_count(map, &objects);
    u32 i;

    made.any = 0;
    for (i = 0; i < ne; i++) {
        const u8 *e = effects + (size_t)i * EFFECT_SIZE;
        void *task = *(const u32 *)(e + EFFECT_ACTIVE) != 0u ? PTR(e, EFFECT_TASK) : NULL;

        made.effect[i] = after && task != NULL && task != made.task[i];
        made.any |= made.effect[i];
        made.task[i] = task;
    }
    for (i = 0; i < no; i++) {
        const u32 kind = *(const u32 *)(objects + (size_t)i * G3DOBJ_SIZE) & 3u;

        made.object[i] = after && kind != 0u && made.kind[i] == 0u;
        made.any |= made.object[i];
        made.kind[i] = kind;
    }
}

/* Out of the lists for the length of a draw, and in again. */
static void made_hide(void *map, int hide)
{
    static u32 effect_word[MADE_MAX], object_word[MADE_MAX];
    u8 *effects, *objects;
    const u32 ne = effect_count(map, &effects), no = object_count(map, &objects);
    u32 i;

    for (i = 0; made.any && i < ne; i++) {
        u32 *w = (u32 *)(effects + (size_t)i * EFFECT_SIZE + EFFECT_ACTIVE);

        if (made.effect[i]) {
            effect_word[i] = hide ? *w : effect_word[i];
            *w = hide ? 0u : effect_word[i];
        }
    }
    for (i = 0; made.any && i < no; i++) {
        u32 *w = (u32 *)(objects + (size_t)i * G3DOBJ_SIZE);

        if (made.object[i]) {
            object_word[i] = hide ? *w : object_word[i];
            *w = hide ? *w & ~3u : object_word[i];
        }
    }
}

/* The player's part of the next update, now.  `due`: when it is due. */
static void player_part(unsigned long long due, unsigned long long length, int starts)
{
    void *gs = PTR(g.map, FM_GAMESYSTEM);
    u8 *ui = (u8 *)UI_GetContext();
    u32 *work = *(u32 **)ui, saved[3];
    const u8 rate = ui[UI_FRAMERATE];
    const EventCreator creator = *(const EventCreator *)((u8 *)gs + GS_CREATOR);

    memcpy(saved, &work[KW_CONT30], sizeof saved);
    ui[UI_FRAMERATE] = 30;
    keys_take(&p.trg, &p.cont);
    keys_set(work, p.trg, p.cont);
    eidos_rate_log_step(due, starts ? 2 : 1);

    GAMESYSTEM_UpdateEventActiveFlag(gs);
    p.checked = 1;
    p.checked_by = (void *)creator;
    p.event = creator != NULL ? creator(gs, *(void **)((u8 *)gs + GS_CREATOR_ARG)) : NULL;
    if (p.event == NULL) {
        const u8 *mmdl = m.people[m.player].mmdl;

        p.was_x = *(const s16 *)(mmdl + MMDL_GRIDX);
        p.was_z = *(const s16 *)(mmdl + MMDL_GRIDZ);
        made_look(g.map, 0);
        p.game->player_part(g.map);
        made_look(g.map, 1);
        p.stepped = 1;
        player_take(g.map);
        m.own.from = due;
        m.own.length = length;
        if (p.on && p.game->whole(g.map)) {
            m.own.length += p.ahead;    /* the next step starts with the field's: this one lasts until then */
        }
        p.game->look(g.map, camera_seen);
        if (p.seen) {
            m.view = m.own;
            memcpy(m.camera.held, m.camera.at, sizeof m.camera.held);
        }
    } else {
        p.on = 0;
    }
    ui[UI_FRAMERATE] = rate;
    memcpy(&work[KW_CONT30], saved, sizeof saved);
}

/* The player still moves after its part of an update. */
static int player_moves(void)
{
    const Spread *body;

    if (m.player < 0 || !p.game->still(g.map)) {
        return m.player >= 0;
    }
    body = &m.people[m.player].body;
    return body->at != NULL && memcmp(body->from, body->to, sizeof body->to) != 0;
}

/* Before a picture that shows the field at `moment`.  `start`: the time a
 * key read for it counts from; `update`: the field's next update. */
static void player_clock(unsigned long long moment, unsigned long long start, unsigned long long update,
                         unsigned long long length)
{
    const int pressed = k.pressed, starts = !p.on;
    unsigned long long due;

    k.pressed = 0;
    if (p.checked || p.game == NULL || m.player < 0 || !k.valid || !p.game->running(g.map)) {
        return;
    }
    if (p.game->whole(g.map)) {
        p.waits = 1;
        return;
    }
    if (p.on) {
        due = update - p.ahead;
        if (due + 1000u >= moment) {
            return;             /* (the step under way reaches to it) */
        }
    } else {
        if (!pressed || !p.game->still(g.map)) {
            return;
        }
        due = start > m.world.from ? start : m.world.from;
        p.ahead = update - due;
        p.on = 1;
    }
    player_part(due, length, starts);
    if (p.on && !player_moves()) {
        p.on = 0;               /* at rest: the field's clock again, from its next update on */
    }
}

int eidos_field_update_begin(void *fieldMap, const EidosFieldGame *game)
{
    const int done = p.stepped;

    g.updating = g.map == fieldMap;
    frames_next();
    made.any = 0;
    p.game = game;
    p.stepped = 0;
    p.skip_move = p.taken = done;
    return done;
}

void eidos_field_player_was(int *x, int *z)
{
    if (p.stepped) {
        *x = p.was_x;
        *z = p.was_z;
    }
}

int eidos_field_moved(void *mmdl)
{
    if (p.skip_move && H16(mmdl, MMDL_OBJID) == PLAYER_ID) {
        p.skip_move = 0;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The two halves of the field's draw (stubs/ov/patch_ov021_fieldmap_draw.c) */
/* ------------------------------------------------------------------ */

/* The lists, made once: only a game with a frame rate has them. */
static int moves_room(void)
{
    if (m.people == NULL) {
        m.people = (Person *)calloc(PEOPLE_MAX, sizeof *m.people);
        m.rides = (Ride *)calloc(RIDES_MAX, sizeof *m.rides);
        m.frames = (Spread *)calloc(FRAMES_MAX, sizeof *m.frames);
    }
    return m.people != NULL && m.rides != NULL && m.frames != NULL;
}

/* Pictures between the ticks are asked for and can be shown. */
static int wanted(void)
{
    return eidos_refresh_wanted != NULL && eidos_refresh_wanted() > 0.0 && eidos_refresh_ready() && moves_room();
}

/* The 3D system's own camera is the last picture's.  Code of the next update
 * asks it whether a place is in view (sdk/zone_people.c, sdk/scene_walks.c):
 * it gets the answer of the update's camera, at every rate: from the place
 * where the original's first half of drawing sets it (eidos_field_draw_start),
 * and again after the pictures. */
static void camera_rests(void)
{
    u8 *camera = g.battle == NULL && g.map != NULL ? PTR(g.map, FM_CAMERA) : NULL;

    if (camera != NULL && PTR(camera, CAM_G3D) != NULL) {
        G3D_CAMERA_Reset(PTR(camera, CAM_G3D));
        G3D_SYSTEM_ApplyLookAt();
    }
}

/* The first half, in the tick of the update; true: it is not drawn here. */
int eidos_field_draw_start(void *fieldMap, int normal)
{
    if (g.drawing) {
        return 0;
    }
    g.updating = 0;
    g.battle = NULL;
    if (g.map != fieldMap) {
        moves_forget();         /* another field: nothing moves from the last one's places */
    }
    g.map = normal && wanted() ? fieldMap : NULL;
    g.touched = g.map != NULL;
    p.skip_move = 0;
    if (g.touched) {
        moves_take(fieldMap);
        camera_rests();
        g.updated = 1;
        g.counts = 1;
    } else {
        moves_forget();
    }
    return g.touched;
}

/* The second half, in the tick after it.  1: not drawn here.  2: both halves
 * now: a field that starts draws them in one tick (FIELDMAP_SeqStart), and its
 * effects' first update comes after that draw. */
int eidos_field_draw_end(void *fieldMap)
{
    if (g.drawing || g.map != fieldMap) {
        return 0;
    }
    if (g.updated) {
        g.updated = 0;
        return 2;
    }
    g.touched = 1;
    g.particles = 1;
    return 1;
}

/* The battle's update begins (stubs/ov/patch_ov094_btlv_effect_main.c): one in
 * each tick.  What moves in it says so itself (eidos_moved_over). */
void eidos_battle_update_begin(void *battle, const EidosBattleGame *game)
{
    const int on = wanted();

    if (!on || g.battle != battle) {
        moves_forget();
        g.map = NULL;
        g.battle = on ? battle : NULL;
    }
    g.battle_game = game;
    frames_next();
    g.updating = on;
}

/* ... and ends; true: it is not drawn here. */
int eidos_battle_update_end(void *battle)
{
    g.updating = 0;
    if (g.battle == NULL || g.battle != battle) {
        return 0;
    }
    g.touched = 1;
    g.counts = 1;
    g.particles = 1;
    return 1;
}

/* The field changed its way of drawing between the halves: both are drawn
 * by the second tick. */
void eidos_field_draw_leave(void)
{
    g.map = NULL;
    g.touched = 0;
}

/* Some of the game's draws count (stubs/ov/patch_ov021_fldeff_hide.c): in the
 * first draw of each update, as many times as in the original. */
int eidos_field_draw_counts(void)
{
    return !g.drawing || g.counts;
}

/* The particles, which the game draws and then moves with one call. */
void eidos_field_particles(void)
{
    PARTICLE_DrawAllSystems();
    if (!g.drawing) {
        PARTICLE_UpdateAllSystems();
    }
}

void eidos_field_drawn(void *fieldMap)
{
    g.drawn = fieldMap;
}

/* ------------------------------------------------------------------ */
/* The game's loop (NitroMain, arm9/gfl_use.c)                          */
/* ------------------------------------------------------------------ */

extern void eidos_map_edges_shift(void *fieldMap) __attribute__((weak));     /* sdk/map_edges.c */
extern void g3d_hw_flush(void) __attribute__((weak));   /* engine/g3d/hw3d.c */

static void draw_field(void *fieldMap)
{
    g.drawing = 1;
    if (g.battle != NULL) {
        g.battle_game->draw();
        g.drawing = 0;
        g.counts = 0;
        return;
    }
    if (eidos_map_edges_shift != NULL) {
        eidos_map_edges_shift(fieldMap);    /* (a view stop at a map's edge follows the player's place) */
    }
    made_hide(fieldMap, 1);
    FIELDMAP_DrawStart(fieldMap);
    FIELDMAP_DrawEnd(fieldMap);
    made_hide(fieldMap, 0);
    g.drawing = 0;
    g.counts = 0;
}

/* Called once a tick, after the game's work and before the swap; empty in
 * the game. */
void GFL_USE_NoOpFrameHook(void)
{
    static int again = -1;
    void *fieldMap = g.drawn;
    int i;

    if (!k.fresh) {
        k.valid = 0;
    }
    k.fresh = 0;
    g.tick = g.touched;
    g.touched = 0;
    g.drawn = NULL;
    if (again < 0) {
        const char *e = getenv("EIDOS_DRAW_AGAIN");

        again = e != NULL ? atoi(e) : 0;
    }
    if (g.tick || fieldMap == NULL || again == 0) {
        return;
    }
    for (i = 0; i < again; i++) {
        G3D_SYSTEM_SwapBuffersMain();
        draw_field(fieldMap);
    }
    g.drawn = NULL;
}

int eidos_field_refresh_tick(void)
{
    return g.tick;
}

const EidosRefresh *eidos_field_refresh_asked(void)
{
    return g.asked ? &g.ask : NULL;
}

void eidos_field_refresh_wake(void)
{
    if (g.asked == 2) {
        g.asked = 0;
        OS_WakeupThread(&g.queue);
    }
}

/* The window's thread shows, waits and reads the keys.  True: a new key brings the next tick on. */
static int ask(int show, int last_show, unsigned long long until, int tick, int may_press)
{
    const u32 e = OS_DisableInterrupts();

    g.ask.show = show;
    g.ask.last_show = last_show;
    g.ask.until = until;
    g.ask.tick = tick;
    g.ask.may_press = may_press;
    g.ask.pressed = 0;
    g.asked = 1;
    while (g.asked) {
        OS_SleepThread(&g.queue);
    }
    (void)OS_RestoreInterrupts(e);
    keys_poll(tick);
    return g.ask.pressed;
}

void eidos_field_refresh_done(int pressed)
{
    if (g.asked) {
        g.ask.pressed = pressed;
        g.asked = 2;
    }
}

/* Tests: what a picture shows of the player and the camera. */
static void shown(unsigned long long moment)
{
    const Person *q = m.player >= 0 ? &m.people[m.player] : NULL;
    const Ride *ride = NULL;
    int i;

    for (i = 0; i < m.ride_count && ride == NULL && q != NULL; i++) {
        if (m.rides[i].mmdl == q->mmdl) {
            ride = &m.rides[i];
        }
    }
    eidos_rate_log_shown(part_of(&m.world, moment), part_of(&m.own, moment), q != NULL ? q->body.at : NULL,
                         q != NULL ? q->board.at : NULL,
                         m.camera.at != NULL ? m.camera.at + CAMERA_EYE : NULL,
                         ride != NULL ? ride->s.at : NULL, m.frame_count > 0 ? m.frames[0].at : NULL);
    for (i = 0; i < m.frame_count; i++) {
        eidos_rate_log_moved(m.frames[i].at, m.frames[i].from[0], m.frames[i].to[0], m.frames[i].end, frame_part(&m.frames[i]));
    }
}

/* One picture of what moves_put has put in, which then goes out again.  The
 * swap stands until the next write to the 3D hardware; what the port adds to
 * a finished picture reads the game's camera (sdk/field_clouds.c), so the
 * swap is carried out while this picture's is there. */
static void picture(void)
{
    draw_field(g.map);
    G3D_SYSTEM_SwapBuffersMain();
    if (g3d_hw_flush != NULL) {
        g3d_hw_flush();
    }
    moves_back();
}

/* The pictures of the display between this tick and the next.  At a whole
 * multiple of the ticks they divide the tick; at another rate picture n is
 * due at n / rate on the host's clock. */
static void refresh_loop(void)
{
    const double rate = eidos_refresh_rate();
    const int whole = eidos_refresh_whole();
    unsigned long long from, to, n = 0, at, next, moment, update, step;
    int show = 0, last = 0, ends;

    if (rate <= 0.0 || !eidos_refresh_span(&from, &to)) {
        return;
    }
    if (g.battle != NULL && !g.battle_game->here(g.battle)) {
        moves_forget();         /* it ended after its update */
        g.battle = NULL;
        g.particles = 0;
        return;
    }
    step = (unsigned long long)(1e9 / rate);
    ends = !g.updated;          /* the update's second tick */
    if (g.battle != NULL) {     /* an update in every tick, and no clock but its own */
        m.world.from = from;
        m.world.length = to - from;
        update = to;
        ends = 1;
    } else if (g.updated) {
        g.updated = 0;
        m.world.from = from;
        m.world.length = 2u * (to - from);
        if (p.changed) {
            m.own = m.view = m.world;
            p.on = 0;
            p.ahead = 0;
        } else if (!p.taken) {  /* the update did the player's part too: when it was due */
            if (p.waits) {
                p.on = 0;
                p.ahead = 0;
            }
            eidos_rate_log_step(from - p.ahead, 0);
            m.own.from = from - p.ahead;
            m.own.length = m.world.length;
            if (p.on && p.ahead != 0u && p.game->whole(g.map)) {
                m.own.length += p.ahead;
            }
            m.view = m.own;
            if (!p.on || !p.game->running(g.map) || !player_moves()) {
                p.on = 0;
                p.ahead = 0;
            }
        } else {
            if (p.corrected) {  /* from what is shown to the update's camera, in the time the player's step has left */
                m.view.from = from;
                m.view.length = m.own.from + m.own.length > from ? m.own.from + m.own.length - from : 0u;
            }
            if (!p.on) {
                p.ahead = 0;
            }
        }
        p.taken = p.changed = p.corrected = p.waits = 0;
        update = to + (to - from);
    } else {
        update = to;
    }
#define DUE(n) (whole ? from + (to - from) * (n) / (unsigned)whole : eidos_refresh_due(n))
    if (!whole) {
        n = eidos_refresh_first(from);
    }
    for (at = DUE(n); at < to; at = next) {
        next = DUE(++n);
        eidos_rate_log_refresh(to - at);
        if (ask(show, last, at, 0, g.battle != NULL && !g.counts)) {
            eidos_rate_log_refresh(0);
            frames_cut(part_of(&m.world, at));
            (void)ask(0, 0, at, 1, 0);
            return;
        }
        show = 0;
        if (eidos_refresh_late(next)) {
            continue;           /* the game keeps its speed */
        }
        moment = whole ? next : at;
        g.battle != NULL ? (void)0 : player_clock(moment, whole || at < step ? at : at - step, update, 2u * (to - from));
        moves_put(moment);
        shown(moment);
        picture();
        show = 1;
        last = next >= to;
    }
#undef DUE
    if (ends && g.counts) {     /* no picture fell in this update, or there was no time for one: it is drawn all the same */
        moves_put(to);
        picture();
        show = last = 1;
    }
    eidos_rate_log_refresh(0);
    camera_rests();
    (void)ask(show, last, to, 1, 0);
}

extern int eidos_ui_press_taken(void) GAME_WEAK;        /* engine/ui/ui.h; not in every link */

/*
 * A battle's tick (stubs/ov/patch_ov094_btlv_effect_main.c): 1 when the interface took a press while a menu of the
 * battle waits, which the game's idle camera is to know.  EIDOS_IDLE_CAMERA_LOG=1 tells who saw each press and when the
 * camera begins to wander.
 */
int eidos_idle_camera_press(int waits, int phase, int timer, u32 keys)
{
    static int on = -1, was;
    const int taken = eidos_ui_press_taken != NULL && eidos_ui_press_taken();

    if (!waits) {
        return 0;                       /* (the press is forgotten all the same) */
    }
    if (on < 0) {
        on = getenv("EIDOS_IDLE_CAMERA_LOG") != NULL;
    }
    if (on && (keys != 0 || taken || phase != was)) {
        fprintf(stderr, "idle camera: phase %d, waited %d; the game's keys %03X, the interface took a press %d\n", phase, timer, (unsigned)keys, taken);
    }
    was = phase;
    return taken;
}

/* A new run of the game (sdk/port_reset.c). */
void eidos_field_time_reset(void)
{
    memset(&g, 0, sizeof g);
    memset(&p, 0, sizeof p);
    memset(&k, 0, sizeof k);
    made.any = 0;
    moves_forget();
}

void GFL_USE_PostIrqUpdate(void)
{
    GFL_USE_DoVramTransfer();
    GFL_USE_RunMainTasks();
    if (g.tick) {
        refresh_loop();
        g.tick = 0;
    }
    if (g.particles) {
        g.particles = 0;
        PARTICLE_UpdateAllSystems();
    }
}
