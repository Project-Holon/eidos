/* engine/world/sunk/rule.h -- how a Pokemon stands in what is under it: the rule alone, from the game's own numbers. */
#ifndef EIDOS_SUNK_RULE_H
#define EIDOS_SUNK_RULE_H
#include <math.h>
#include <string.h>

/* The map's own terrain ids (aletheia map_attr_types.h) put in the groups that act alike. */
enum { SG_NONE, SG_PUDDLE, SG_MARSH, SG_SHALLOW, SG_DEEP, SG_SNOW, SG_DEEP_SNOW, SG_SAND, SG_QUICKSAND, SG_MUD, SG_COUNT };

/* The Pokedex's classes of bodies that lie otherwise in the water than on legs. */
enum { SB_FINS = 2, SB_TENTACLES = 7, SB_NO_LEGS = 8, SB_WINGS = 11, SB_SNAKE = 12 };

enum { SK_WALK, SK_SWIM, SK_FLY, SK_FLOAT, SK_ROOTED };

/* `season`: 0 spring to 3 winter.  Some ids mean another ground with the season: the field gives them footprints then alone
 * (FLDMMDL_MOVE_AttrEffectGround, fldmmdl_move.c). */
static inline int sunk_ground(unsigned t, int season)
{
    switch (t) {
    case 0x02: return season == 3 ? SG_SNOW : SG_NONE;  /* ("PUDDLE" in aletheia: snow's footprints, in winter alone) */
    case 0x14: return SG_PUDDLE;                        /* RIPPLE_WATER: ankle water people walk through */
    case 0x1C: return season == 3 ? SG_DEEP_SNOW : SG_MARSH;    /* SPLASH_WATER_B: Route 8, the Moor, Icirrus (their winter
                                                         * pictures are snow: our reading, the field has no rule) */
    case 0x1E: return season == 3 ? SG_SNOW : season == 0 ? SG_MUD : SG_NONE;   /* MUD: footprints in spring and winter */
    case 0x17: return SG_SHALLOW;                       /* SPLASH_WATER: the sea's edge on a beach */
    case 0x3D: case 0x3E: case 0x3F: case 0x42: case 0x43:
        return SG_DEEP;                                 /* WATER, WATER_B, WATER_DEEP, WATER_C, WATER_DEEP_B */
    case 0x0E: return SG_SNOW;                          /* SNOW */
    case 0x0F: return SG_DEEP_SNOW;                     /* DEEP_SNOW */
    case 0x0B: case 0x19: case 0x23: return SG_SAND;    /* SAND_B, SAND_D (beaches), SAND_C (Relic Castle) */
    case 0x0C: return SG_QUICKSAND;                     /* SAND: the sand in which nobody can run (field_player_grid.c) */
    default: return SG_NONE;
    }
}

static inline int sunk_is_water(int g) { return g == SG_PUDDLE || g == SG_MARSH || g == SG_SHALLOW || g == SG_DEEP; }
static inline int sunk_is_snow(int g) { return g == SG_SNOW || g == SG_DEEP_SNOW; }
static inline int sunk_is_sand(int g) { return g == SG_SAND || g == SG_QUICKSAND || g == SG_MUD; }

/* What the game says of the sprite. */
typedef struct SunkMon {
    int species;
    int type1, type2, ability, egg1, egg2, rooted;      /* personal data; rooted: its staticSprite bit */
    float height, weight;                               /* metres, kilograms (personal data) */
    int body;                                           /* the Pokedex's class of its body, by form (SB_*) */
    int hovers;                                         /* the sprite's own flag (its cell header, BTLV_MCSS_GetStopCellFlags) */
    float size_y, ofs_y;                                /* its cell header: how tall the picture is, its middle's offset */
    float eye;                                          /* the lowest edge of its eyes over the place, texels; 0: it has none */
    int known;                                          /* this very picture has a row in battle_depth.tsv (a mod's has none) */
} SunkMon;

/* Depth in metres, then the least and the most share of the body, for a Pokemon that walks. */
static const float k_sunk_ground[SG_COUNT][3] = {
    { 0.0f, 0.0f, 0.0f },
    { 0.08f, 0.04f, 0.10f },    /* puddle */
    { 0.15f, 0.06f, 0.12f },    /* marsh */
    { 0.35f, 0.12f, 0.28f },    /* the sea's edge */
    { 1.50f, 0.34f, 0.52f },    /* deep water */
    { 0.10f, 0.05f, 0.08f },    /* snow */
    { 0.20f, 0.07f, 0.10f },    /* deep snow */
    { 0.08f, 0.04f, 0.07f },    /* sand */
    { 0.28f, 0.09f, 0.15f },    /* quicksand */
    { 0.13f, 0.05f, 0.09f },    /* mud */
};
/* One that swims: the share of its body under deep water. */
#define SUNK_SWIM_SHARE 0.30f
static inline float sunk_swim(int body)
{
    switch (body) {
    case SB_FINS: return 0.60f;         /* a fish lies in the water */
    case SB_SNAKE: return 0.40f;
    case SB_NO_LEGS: return 0.42f;      /* (the sea horses) */
    case SB_TENTACLES: return 0.42f;    /* the bell alone is over it */
    case SB_WINGS: return 0.22f;        /* a duck sits on it */
    default: return SUNK_SWIM_SHARE;
    }
}

/* HACK, a guess by number: the most of its body that is under deep water, for those whose open mouth, tongue, trunk or
 * tusks hang low before the body.  The water comes about to the lower lip or the tip and not over all of it.  Set by eye
 * from their pictures, and only for a picture that has a row in the table: not their other side, not a mod's. */
static inline float sunk_hung(int species)
{
    switch (species) {
    case 108: return 0.42f;     /* Lickitung */
    case 232: return 0.38f;     /* Donphan */
    case 294: return 0.32f;     /* Loudred */
    case 295: return 0.26f;     /* Exploud: the jaw reaches down to its feet */
    case 303: return 0.38f;     /* Mawile */
    case 319: return 0.30f;     /* Sharpedo */
    case 367: return 0.27f;     /* Huntail */
    case 450: return 0.37f;     /* Hippowdon */
    case 473: return 0.42f;     /* Mamoswine */
    case 485: return 0.42f;     /* Heatran */
    default: return 1.0f;
    }
}

/* The cell header's box against the picture itself, the middle of all 649: the picture ends 3 texels
 * higher than the box at the foot and 2.5 lower at the top. */
static inline float sunk_gap(const SunkMon *m) { const float g = 3.0f - m->ofs_y; return g >= 2.0f ? g : 0.0f; }
static inline float sunk_top(const SunkMon *m) { return m->size_y - m->ofs_y - 2.5f; }

static inline int sunk_kind(const SunkMon *m, int ground)
{
    const int water = m->type1 == 10 || m->type2 == 10, flies = m->type1 == 2 || m->type2 == 2;
    const int bird = m->egg1 == 4 || m->egg2 == 4;

    if (m->rooted) {
        return SK_ROOTED;
    }
    if (water && !(m->hovers && bird) && (ground == SG_DEEP || (m->hovers && (ground == SG_MARSH || ground == SG_SHALLOW)))) {
        return SK_SWIM;
    }
    if (m->hovers || m->ability == 26) {
        return flies ? SK_FLY : SK_FLOAT;
    }
    return SK_WALK;
}

/* How many texels of the picture lie under the surface; `kind` is sunk_kind's. */
static inline float sunk_texels(const SunkMon *m, int kind, int ground)
{
    const float gap = sunk_gap(m), top = sunk_top(m), body = top - gap;
    float share, n, most;

    if (ground == SG_NONE || body < 4.0f || kind == SK_FLY || kind == SK_FLOAT) {
        return 0.0f;
    }
    if (kind == SK_ROOTED && ground != SG_DEEP) {
        return 0.0f;                    /* (Diglett, Dugtrio: the picture is of one already in the ground) */
    }
    if (kind == SK_SWIM) {
        /* an exception by number: Lapras (131) has a fish's class, and is ridden: its back stays over the water */
        share = ground == SG_DEEP ? (m->species == 131 ? 0.34f : sunk_swim(m->body)) : k_sunk_ground[ground][2];     /* (a fish in the shallows: as deep as they are) */
    } else {
        const float *g = k_sunk_ground[ground];
        const float h = m->height > 0.1f ? m->height : 0.1f;

        share = g[0] / h;
        if (sunk_is_snow(ground) || sunk_is_sand(ground)) {
            /* heavy for its height: deeper (22 kg at 1 m is the middle of all) */
            const float w = powf(m->weight / (h * h * 22.0f) + 0.01f, 0.25f);

            share *= w < 0.8f ? 0.8f : w > 1.25f ? 1.25f : w;
        }
        share = share < g[1] ? g[1] : share > g[2] ? g[2] : share;
        if (ground == SG_DEEP && (m->type1 == 2 || m->type2 == 2) && share > SUNK_SWIM_SHARE) {
            share = SUNK_SWIM_SHARE;    /* (a bird that sits on the water) */
        }
    }
    if (ground == SG_DEEP && m->known && share > sunk_hung(m->species)) {
        share = sunk_hung(m->species);
    }
    n = share * body;
    most = (kind == SK_SWIM && ground == SG_DEEP ? 0.64f : ground == SG_DEEP ? 0.55f : 0.30f) * body;    /* (the knees, on what one stands on) */
    n = n > most ? most : n;
    if (m->eye > 0.0f && gap + n > m->eye - 2.0f) {
        n = m->eye - 2.0f - gap;                        /* (never the eyes) */
    } else if (m->eye <= 0.0f && n > 0.35f * body) {
        n = 0.35f * body;
    }
    if (n < 2.0f) {
        n = 2.0f;
    }
    if (kind == SK_SWIM || ground == SG_DEEP) {
        n += gap;                       /* (a picture that hovers comes down to the water first) */
    }
    return floorf(n + 0.5f);
}
#endif
