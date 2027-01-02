/*
 * sdk/follow_prints.c -- the marks of the Pokemon behind the player on the ground (sdk/follow_prints.h).
 *
 * A mark is a picture of the field effects' billboards, as the player's own footprints are: the game's picture of the
 * ground there, with its colours, and other texels.  One picture a direction for the feet, one a piece of the way
 * through a cell for a trail.  Few slots are free, so a picture is made when it is needed and goes when its slot is
 * wanted and no mark shows it.
 *
 * symbols:
 *   FIELD_EFFECT_ApplyPaletteTable       0x021AC1F0  thumb  ov021
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "follow_prints.h"

#define WEAK __attribute__((weak))

#define SIDE     16                 /* a picture, texels and map units */
#define PICTURES 16
#define SPARE    3                  /* slots that are left to the game */
#define MARKS    44
#define PARTS    4                  /* a trail's pieces in a cell: each fades by itself, so the fade runs along the trail */
#define UNIT     4096
#define PI       3.14159265f
#define NO_SLOT  0xFFFFu
#define GROUND_TALL 1.17f           /* a cell of the ground is this much taller on the screen than a picture of 16 */

struct PrVec { int x, y, z; };
struct PrSlotRecord {               /* src/game/arm9/billboard_act_types.h's BbActRec */
    void *resource;
    u8    format, sizeS, sizeT, paletteId;
    u32   kind;
};
struct PrSlot { u16 image; void *payload; };            /* BbActSlot */
struct PrSys {                      /* BbActSys, up to its slots */
    u16   heap, pad02;
    void *board, *upload;
    struct PrSlot *slots;
    u16   slot_count;
};
struct PrEntry {                    /* ... and BbActDesc */
    u16   slot;
    s16   width, height;
    u8    alpha, pad07;
    u32   flags, color;
    struct PrVec pos;
    void (*hook)(void *sys, int entry, void *arg);
    void *hook_arg;
};

extern void *G3D_SYSTEM_CreateResourceArcHandle(void *arc, u32 file) WEAK;
extern void *G3D_SYSTEM_GetTexDataAddr(void *resource) WEAK;
extern void *G3D_SYSTEM_GetPlttDataAddr(void *resource) WEAK;
extern void  FIELD_EFFECT_ApplyPaletteTable(void *effects, void *resource) WEAK;
extern u16   BILLBOARD_ACT_CreateSlots(void *sys, const struct PrSlotRecord *recs, u32 count) WEAK;
extern void  BILLBOARD_ACT_DeleteSlots(void *sys, u32 first, u32 count) WEAK;
extern u16   BILLBOARD_ACT_CreateEntries(void *sys, u16 base, const struct PrEntry *descs, u32 count, u32 mode) WEAK;
extern void  BILLBOARD_ACT_DeleteEntries(void *sys, u16 first, u32 count) WEAK;
extern void *BILLBOARD_ACT_GetBoard(void *sys) WEAK;
extern int   BILLBOARD_ACT_GetEntryElemId(void *sys, u16 entry) WEAK;
extern void  BILLBOARD_SetElemAlpha(void *board, int elem, u8 *alpha) WEAK;

static struct {
    void *sys, *arc, *effects;
    u16   files[3];                 /* a picture of the game's on earth, snow and sand */
    struct { u32 key; u16 slot; u32 used; } pic[PICTURES];
    struct {
        int   on;
        u16   entry;
        int   pic, age, stay, fade, strength;
        struct PrEntry look;
        u32   seq;                  /* of a trail: its pieces in order, 0: another mark */
        int   from, to, part, odd, ground, caps;
        float radius;
    } mark[MARKS];
    BwMarks trail;                  /* whose trail that is */
    u32   seq;
    u32   clock;
    int   next;                     /* the mark that goes when there is no room */
    float time;                     /* in landings: 0.5, 1.5, ... a foot is down */
    int   landing;                  /* of the pattern */
    int   walked;                   /* it walked in the last frame */
    int   x, z;
    /* a trail: the cell it goes through, its way through it, and the last piece that lies there */
    int   on_trail, cell_x, cell_z, from, to, part, starts, ground, y;
    float radius;
    int   idle;                     /* frames it has stood */
} g;

static int note_on(void)
{
    static int on = -1;

    return on < 0 ? (on = getenv("EIDOS_FOLLOW_LOG") != NULL) : on;
}

/* ---- the pictures ---- */

enum { HEAD = 1, TAIL = 2, NECK = 4 };      /* the ends of a trail */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* A foot with its toes that way: 1 where it is pressed.  The print as the game drew it, `turn` degrees to the right.
 * Returns its longer side in texels. */
static int draw_foot(u8 out[SIDE * SIDE], const u8 print[256], int dir, int turn)
{
    static const float k_way[4] = { 0, PI, -PI / 2, PI / 2 };
    const float a = k_way[dir & 3] + (float)turn * PI / 180.0f, c = cosf(a), s = sinf(a);
    int left = SIDE, right = -1, top = SIDE, low = -1, x, y;
    float mx, my;

    for (y = 0; y < SIDE; y++) {
        for (x = 0; x < SIDE; x++) {
            if (print[y * SIDE + x] != 0) {
                left = x < left ? x : left;
                right = x > right ? x : right;
                top = y < top ? y : top;
                low = y;
            }
        }
    }
    if (right < 0) {
        for (y = 0; y < SIDE; y++) {
            for (x = 0; x < SIDE; x++) {
                const float u = (float)x - 7.5f, v = (float)y - 7.5f, p = u * c + v * s, q = -u * s + v * c;

                out[y * SIDE + x] = p * p / 10.5f + q * q / 25.0f < 1.0f;
            }
        }
        return 10;
    }
    mx = (float)(left + right) * 0.5f;
    my = (float)(top + low) * 0.5f;
    for (y = 0; y < SIDE; y++) {
        for (x = 0; x < SIDE; x++) {
            const float u = (float)x - 7.5f, v = (float)y - 7.5f;
            const int px = (int)floorf(mx + u * c + v * s + 0.5f), py = (int)floorf(my - u * s + v * c + 0.5f);

            out[y * SIDE + x] = px >= 0 && px < SIDE && py >= 0 && py < SIDE && print[py * SIDE + px] != 0;
        }
    }
    return right - left > low - top ? right - left + 1 : low - top + 1;
}

/* A dent: an oval the way it goes, 2 in the middle and 1 at the rim. */
static void draw_dent(u8 out[SIDE * SIDE], int dir, float size)
{
    const float r = size * 0.5f;
    int x, y;

    for (y = 0; y < SIDE; y++) {
        for (x = 0; x < SIDE; x++) {
            const float u = (float)x - 7.5f, v = (float)y - 7.5f, a = (dir < 2 ? v : u) / r, b = (dir < 2 ? u : v) / (r * 0.7f);
            const float d = a * a + b * b;

            out[y * SIDE + x] = d < 0.5f ? 1 : d < 1.0f ? 2 : 0;
        }
    }
}

/* A quarter of a cell's trail (`part`, 0 to 3): it came in going `from` and leaves going `to`, in a curve of radius r
 * around the middle.  `caps`: the trail begins with this piece (HEAD) or with the one before (NECK) and grows to its
 * width over the two, or it ends with this one (TAIL).  The wave is whole in
 * a cell (or half of one), so the next cell goes on. */
static void draw_trail(u8 out[SIDE * SIDE], const BwMarks *m, int from, int to, int part, int caps, int odd, float r)
{
    static const float k_dx[4] = { 0, 0, -1, 1 }, k_dy[4] = { -1, 1, 0, 0 };
    const float fx = k_dx[from], fy = k_dy[from], tx = k_dx[to], ty = k_dy[to], half = m->size * 0.5f, mid = SIDE * 0.5f;
    const float side = fx * ty - fy * tx;           /* 1 a turn to the right, -1 to the left, 0 straight on */
    const float curve = side != 0.0f ? r : 0.0f, length = 2.0f * (mid - curve) + PI * 0.5f * curve;
    const float waves = m->wavelength > 22.0f ? 0.5f : floorf(16.0f / clampf(m->wavelength, 4.0f, 22.0f) + 0.5f);
    int x, y;

    for (y = 0; y < SIDE; y++) {
        for (x = 0; x < SIDE; x++) {
            const float u = (float)x + 0.5f - mid, v = (float)y + 0.5f - mid;
            const float a = u * fx + v * fy, b = u * tx + v * ty;       /* along the way in, along the way out */
            float at, off, d, full = 1.0f;

            if (side == 0.0f) {
                at = a + mid;
                off = -u * fy + v * fx;
            } else if (a < -curve && (b <= curve || fabsf(b) < fabsf(a))) {
                at = a + mid;
                off = b * side;
            } else if (b > curve) {
                at = length - (mid - b);
                off = -a * side;
            } else {
                const float ca = a + curve, cb = b - curve;     /* from the curve's own middle */

                if (curve < 0.5f) {                             /* (a sharp corner: its outer end is round) */
                    at = length * 0.5f;
                    off = sqrtf(u * u + v * v);
                } else {
                    at = mid - curve + atan2f(ca, -cb) * curve;
                    off = side * (curve - sqrtf(ca * ca + cb * cb));
                }
            }
            {
                const float in = at - length * (float)part / PARTS, on = length * (float)(part + 1) / PARTS - at;

                if (in < 0.0f || on <= 0.0f) {
                    out[y * SIDE + x] = 0;
                    continue;
                }
                if (caps & (HEAD | NECK)) {
                    const float far = 1.0f - (in + (caps & HEAD ? 0.0f : length / PARTS)) / (2.0f * length / PARTS);

                    full = sqrtf(1.0f - far * far);
                }
                if (caps & TAIL) {
                    const float far = 1.0f - on / (length / PARTS);

                    full *= sqrtf(1.0f - far * far);
                }
            }
            if (m->style == BW_MARKS_SLITHER) {
                /* (in a curve it glides: the wave would make a corner of it) */
                off -= (waves < 1.0f && odd ? -m->wave : m->wave) * (curve > 0.0f ? 1.0f - curve / mid : 1.0f)
                     * sinf(2.0f * PI * waves * at / length);
            }
            d = fabsf(off) / clampf(full, 0.05f, 1.0f);
            out[y * SIDE + x] = d > half ? 0 : m->style == BW_MARKS_ROLL ? (d < half * 0.5f ? 1 : 2)
                              : d > half - 1.0f && half > 2.0f ? 2 : 1;
        }
    }
}

static u32 light(u16 c) { return (c & 31u) * 2u + (c >> 5 & 31u) * 5u + (c >> 10 & 31u); }

/* The slot of a picture: px is 0 clear, 1 the mark, 2 its rim.  -1: there is no room. */
static int picture(u32 key, int ground, const u8 px[SIDE * SIDE])
{
    struct PrSlotRecord rec;
    u8 *tex;
    const u16 *colours;
    u32 dark = 1, rim = 1, k, i;
    int at = -1;

    for (i = 0; i < PICTURES; i++) {
        if (g.pic[i].slot != NO_SLOT && g.pic[i].key == key) {
            g.pic[i].used = g.clock;
            return (int)i;
        }
    }
    if (px == NULL) {
        return -1;
    }
    for (i = 0; i < PICTURES; i++) {
        int shown = 0;

        for (k = 0; k < MARKS; k++) {
            shown |= g.mark[k].on && g.mark[k].pic == (int)i;
        }
        if (!shown && (at < 0 || g.pic[i].slot == NO_SLOT || (g.pic[at].slot != NO_SLOT && g.pic[i].used < g.pic[at].used))) {
            at = (int)i;
        }
    }
    if (at < 0) {
        return -1;
    }
    if (g.pic[at].slot != NO_SLOT) {
        BILLBOARD_ACT_DeleteSlots(g.sys, g.pic[at].slot, 1);
        g.pic[at].slot = NO_SLOT;
    }
    {   /* (the game does not look whether a slot was left) */
        const struct PrSys *sys = (const struct PrSys *)g.sys;
        u32 left = 0;

        for (i = 0; i < sys->slot_count; i++) {
            left += sys->slots[i].image == NO_SLOT && sys->slots[i].payload == NULL;
        }
        if (left <= SPARE) {
            return -1;
        }
    }
    memset(&rec, 0, sizeof rec);
    rec.resource = G3D_SYSTEM_CreateResourceArcHandle(g.arc, g.files[ground]);
    if (rec.resource == NULL) {
        return -1;
    }
    FIELD_EFFECT_ApplyPaletteTable(g.effects, rec.resource);
    /* the darkest of its colours and the next one: each picture of the game's has them in another order */
    colours = (const u16 *)G3D_SYSTEM_GetPlttDataAddr(rec.resource);
    for (k = 2; k < 4; k++) {
        dark = light(colours[k]) < light(colours[dark]) ? k : dark;
    }
    rim = dark == 1 ? 2 : 1;
    for (k = 1; k < 4; k++) {
        rim = k != dark && light(colours[k]) < light(colours[rim]) ? k : rim;
    }
    tex = (u8 *)G3D_SYSTEM_GetTexDataAddr(rec.resource);
    memset(tex, 0, SIDE * SIDE / 4);
    for (i = 0; i < SIDE * SIDE; i++) {
        /* (the effects' billboards show a picture's last row at the top) */
        const u32 at_px = (SIDE - 1u - i / SIDE) * SIDE + i % SIDE;

        tex[i / 4] |= (u8)((px[at_px] == 1 ? dark : px[at_px] == 2 ? rim : 0u) << (2u * (i & 3u)));
    }
    rec.format = 2;                 /* (src/game/ov021/fldeff_footmark.c: FLDEFF_FOOTMARK_InitResource) */
    rec.sizeS = 0x11;
    rec.sizeT = 0x10;
    rec.paletteId = 0x10;
    rec.kind = 1;
    g.pic[at].slot = BILLBOARD_ACT_CreateSlots(g.sys, &rec, 1);
    g.pic[at].key = key;
    g.pic[at].used = g.clock;
    return at;
}

/* ---- the marks ---- */

static void take(int i)
{
    if (g.mark[i].on) {
        BILLBOARD_ACT_DeleteEntries(g.sys, g.mark[i].entry, 1);
        g.mark[i].on = 0;
    }
}

static int stamp(const BwMarks *m, int pic, float scale, float tall, int x, int y, int z)
{
    struct PrEntry e;
    int i;

    if (pic < 0) {
        return -1;
    }
    for (i = 0; i < MARKS && g.mark[i].on; i++) {
    }
    if (i == MARKS) {
        i = g.next = (g.next + 1) % MARKS;
        take(i);
    }
    memset(&e, 0, sizeof e);
    e.slot = g.pic[pic].slot;
    e.width = (s16)(scale * UNIT);
    e.height = (s16)(scale * tall * UNIT);
    e.alpha = (u8)m->strength;
    e.flags = 1;
    e.color = 1;
    e.pos.x = x;
    e.pos.y = y;
    e.pos.z = z;
    g.mark[i].entry = BILLBOARD_ACT_CreateEntries(g.sys, 0, &e, 1, 3);
    if (g.mark[i].entry == NO_SLOT) {
        return -1;
    }
    g.mark[i].look = e;
    g.mark[i].seq = 0;
    g.mark[i].on = 1;
    g.mark[i].pic = pic;
    g.mark[i].age = 0;
    g.mark[i].stay = m->stay;
    g.mark[i].fade = m->fade;
    g.mark[i].strength = m->strength;
    if (note_on()) {
        fprintf(stderr, "eidos: following: mark %d at %d %d %d\n", i, x / UNIT, y / UNIT, z / UNIT);
    }
    return i;
}

/* The picture of a trail's piece; -1: there is no room for it. */
static int piece(int ground, int from, int to, int part, int caps, int odd, float radius)
{
    const u32 key = 0x30000000u | (u32)ground << 24 | (u32)(radius * 8.0f) << 12 | (u32)from << 9 | (u32)caps << 6 | (u32)to << 4
                  | (u32)part << 1 | (u32)odd;
    u8 px[SIDE * SIDE];
    int pic = picture(key, ground, NULL);

    if (pic < 0) {
        draw_trail(px, &g.trail, from, to, part, caps, odd, radius);
        pic = picture(key, ground, px);
    }
    return pic;
}

/* A piece that lies there gets other ends. */
static void recap(int i, int caps)
{
    struct PrEntry e;
    int pic;
    u16 entry;

    if (i < 0 || !g.mark[i].on || g.mark[i].seq == 0 || g.mark[i].caps == caps) {
        return;
    }
    pic = piece(g.mark[i].ground, g.mark[i].from, g.mark[i].to, g.mark[i].part, caps, g.mark[i].odd, g.mark[i].radius);
    if (pic < 0) {
        return;
    }
    e = g.mark[i].look;
    e.slot = g.pic[pic].slot;
    entry = BILLBOARD_ACT_CreateEntries(g.sys, 0, &e, 1, 3);
    if (entry == NO_SLOT) {
        return;
    }
    BILLBOARD_ACT_DeleteEntries(g.sys, g.mark[i].entry, 1);
    g.mark[i].entry = entry;
    g.mark[i].look = e;
    g.mark[i].pic = pic;
    g.mark[i].caps = caps;
}

/* The piece of the trail with that number, -1: it is gone. */
static int piece_at(u32 seq)
{
    int i;

    for (i = 0; i < MARKS && (!g.mark[i].on || g.mark[i].seq != seq || seq == 0); i++) {
    }
    return i < MARKS ? i : -1;
}

static void fade(void)
{
    void *board = BILLBOARD_ACT_GetBoard(g.sys);
    int i;

    for (i = 0; i < MARKS; i++) {
        int left;
        u8 alpha;

        if (!g.mark[i].on || ++g.mark[i].age <= g.mark[i].stay) {
            continue;
        }
        left = g.mark[i].stay + g.mark[i].fade - g.mark[i].age;
        if (left <= 0) {
            const u32 seq = g.mark[i].seq;
            const int next = seq != 0 ? piece_at(seq + 1u) : -1;

            take(i);
            if (next >= 0) {        /* the trail begins there now */
                const int then = piece_at(seq + 2u);

                recap(next, (g.mark[next].caps & TAIL) | HEAD);
                if (then >= 0) {
                    recap(then, g.mark[then].caps | NECK);
                }
            }
            continue;
        }
        alpha = (u8)(g.mark[i].strength * left / g.mark[i].fade);
        alpha = alpha < 1 ? 1 : alpha;
        g.mark[i].look.alpha = alpha;
        BILLBOARD_SetElemAlpha(board, BILLBOARD_ACT_GetEntryElemId(g.sys, g.mark[i].entry), &alpha);
    }
}

/* The feet of a landing come down. */
static void land(const BwMarks *m, const u8 print[256], const BwPrintsStep *s)
{
    static const int k_ahead[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
    const int *to = k_ahead[s->dir];
    u8 px[SIDE * SIDE];
    int i;

    for (i = 0; i < m->at[g.landing]; i++) {
        const BwMarksFoot *f = &m->foot[g.landing][i];
        const float ahead = f->ahead + m->ahead, side = f->side + m->side;
        /* (to its right: the way it goes, a quarter on) */
        const int x = s->x + (int)(((float)to[0] * ahead - (float)to[1] * side) * UNIT);
        const int z = s->z + (int)(((float)to[1] * ahead + (float)to[0] * side) * UNIT);

        if (m->style == BW_MARKS_HOP) {
            const u32 key = 0x20000000u | (u32)s->ground << 24 | (u32)(s->dir < 2) << 16 | (u32)(m->size * 8.0f);
            int pic = picture(key, s->ground, NULL);

            if (pic < 0) {
                draw_dent(px, s->dir, m->size);
                pic = picture(key, s->ground, px);
            }
            stamp(m, pic, 1.0f, 1.0f, x, s->y, z);
        } else {
            const int turn = (int)floorf(f->turn / 5.0f + 0.5f) * 5;
            const u32 key = 0x10000000u | (u32)s->ground << 24 | (u32)s->dir << 16 | (u32)(turn + 360);
            const int side_len = draw_foot(px, print, s->dir, turn);

            stamp(m, picture(key, s->ground, px), clampf(m->size / (float)side_len, 0.1f, 2.0f), 1.0f, x, s->y, z);
        }
    }
}

/* The pieces of the cell it is in, up to `part`. */
static void lay(const BwMarks *m, int part)
{
    const int odd = m->wavelength > 22.0f && ((g.cell_x + g.cell_z) & 1);

    while (g.part < part) {
        const int at = ++g.part, last = piece_at(g.seq);
        const int caps = TAIL | (g.starts ? HEAD : last >= 0 && (g.mark[last].caps & HEAD) ? NECK : 0);
        int i;

        g.starts = 0;
        if (g.ground == BW_PRINTS_NOWHERE) {
            g.starts = 1;           /* (it begins anew where the ground takes it again) */
            continue;
        }
        i = stamp(m, piece(g.ground, g.from, g.to, at, caps, odd, g.radius), 1.0f, g.from < 2 || g.to < 2 ? GROUND_TALL : 1.0f,
                  (g.cell_x * SIDE + SIDE / 2) * UNIT, g.y, (g.cell_z * SIDE + SIDE / 2) * UNIT);
        if (i < 0) {
            g.starts = 1;
            continue;
        }
        if ((caps & HEAD) == 0 && last >= 0 && last != i) {
            recap(last, g.mark[last].caps & ~TAIL);         /* it goes on */
        } else if (caps & HEAD) {
            g.seq++;                                    /* (not the one after the last) */
        }
        g.mark[i].seq = ++g.seq;
        g.mark[i].from = g.from;
        g.mark[i].to = g.to;
        g.mark[i].part = at;
        g.mark[i].odd = odd;
        g.mark[i].ground = g.ground;
        g.mark[i].caps = caps;
        g.mark[i].radius = g.radius;
    }
}

/* A trail, as it goes through a cell. */
static void trail(const BwMarks *m, const BwPrintsStep *s)
{
    const int in = (s->dir < 2 ? s->way_z / UNIT : s->way_x / UNIT) & (SIDE - 1);
    const int went = s->dir == 0 || s->dir == 2 ? SIDE - 1 - ((in - 1) & (SIDE - 1)) : in;       /* 0 to 15 units of it */
    const int cx = s->way_x / UNIT >> 4, cz = s->way_z / UNIT >> 4, ground = s->kind & m->grounds ? s->ground : BW_PRINTS_NOWHERE;

    if (in == SIDE / 2) {
        return;                     /* (in the middle it may still turn) */
    }
    if (!g.on_trail || cx != g.cell_x || cz != g.cell_z) {
        if (g.on_trail) {
            lay(m, PARTS - 1);      /* (a fast one: the rest of the cell it left) */
        }
        g.starts = g.on_trail ? g.starts : 1;
        g.part = g.on_trail || went < SIDE / 2 ? -1 : PARTS / 2 - 1;
        g.on_trail = 1;
        g.cell_x = cx;
        g.cell_z = cz;
        g.from = s->dir;
        g.to = went < SIDE / 2 && s->next >= 0 && (s->next ^ s->dir) != 1 ? s->next : s->dir;    /* (not straight back) */
        g.radius = m->corner;
    }
    g.ground = ground;
    g.y = s->y;
    if (went > SIDE / 2 && g.to != s->dir) {
        g.to = s->dir;              /* (it goes another way than it was to: what lies there is straight) */
        g.from = (g.from ^ s->dir) == 1 ? s->dir : g.from;
        g.radius = 0.0f;
    }
    lay(m, went * PARTS / SIDE);
}

int bw_prints_frame(const BwMarks *m, const u8 print[256], const BwPrintsStep *s, int *phase)
{
    float went, before;
    int feet;

    *phase = 0;
    if (g.sys == NULL || BILLBOARD_ACT_CreateSlots == NULL || G3D_SYSTEM_CreateResourceArcHandle == NULL
        || FIELD_EFFECT_ApplyPaletteTable == NULL) {
        return -1;
    }
    g.clock++;
    fade();
    went = (fabsf((float)(s->x - g.x)) + fabsf((float)(s->z - g.z))) / UNIT;
    g.x = s->x;
    g.z = s->z;
    if (went > 24.0f) {
        went = 0;                   /* (it came out somewhere else) */
        g.on_trail = 0;
    }
    if (!s->walks || m->style == BW_MARKS_NONE) {
        g.walked = 0;
        g.time = 0;
        g.landing = 0;
        g.on_trail = g.on_trail && m->style != BW_MARKS_NONE && ++g.idle <= m->stay;       /* (a short stop does not break it) */
        return -1;
    }
    feet = m->style == BW_MARKS_STEPS || m->style == BW_MARKS_HOP;
    g.idle = 0;
    if (!g.walked) {
        g.walked = 1;
        went = 0;
    }
    if (!feet) {
        g.trail = *m;
        trail(m, s);
        return -1;
    }
    before = g.time;
    g.time += m->stride > 0 ? went / m->stride : 1.0f / m->cadence;
    if (floorf(g.time + 0.5f) > floorf(before + 0.5f)) {
        g.landing = (int)fmodf(floorf(g.time + 0.5f) - 1.0f, (float)m->landings);
        if (s->ground != BW_PRINTS_NOWHERE && (s->kind & m->grounds)) {
            land(m, print, s);
        }
    }
    if (!m->legs) {
        return -1;
    }
    /* (the sprite is up for half of a step, then down with the foot; its two legs change twice in one round of `order`,
     * however many turns that has) */
    before = !m->own_pattern && m->landings > 2 ? g.time * 2.0f / (float)m->landings : g.time;
    *phase = (int)((before - floorf(before)) * 10.0f);
    return (int)fmodf(floorf(before), 2.0f);
}

void bw_prints_changed(void)
{
    u32 i;

    /* (the key does not name the print: no picture of the old one may be found again) */
    for (i = 0; i < PICTURES; i++) {
        g.pic[i].key = 0;
    }
    for (i = 0; i < MARKS; i++) {
        g.mark[i].seq = 0;          /* (an old trail fades as it lies) */
    }
    g.walked = 0;
    g.on_trail = 0;
}

void eidos_prints_ready(void *sys, void *arc, void *effects, const u16 *pictures)
{
    u32 i;

    memset(&g, 0, sizeof g);
    g.sys = sys;
    g.arc = arc;
    g.effects = effects;
    g.files[BW_PRINTS_EARTH] = pictures[0];
    g.files[BW_PRINTS_SNOW] = pictures[10];
    g.files[BW_PRINTS_SAND] = pictures[20];
    g.on_trail = 0;
    for (i = 0; i < PICTURES; i++) {
        g.pic[i].slot = NO_SLOT;
    }
}

void eidos_prints_gone(void)
{
    int i;

    if (g.sys == NULL) {
        return;
    }
    for (i = 0; i < MARKS; i++) {
        take(i);
    }
    for (i = 0; i < PICTURES; i++) {
        if (g.pic[i].slot != NO_SLOT) {
            BILLBOARD_ACT_DeleteSlots(g.sys, g.pic[i].slot, 1);
        }
    }
    memset(&g, 0, sizeof g);
}
