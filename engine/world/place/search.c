/*
 * engine/world/place/search.c -- where on the map a battle stands: what a place
 * costs, and the searches for the cheapest one.
 */

#include "place.h"

/* The foe's slot as this placement has it: the game's, pushed back by the
 * row's distance (bmap_place_spec sets it before the search; one placement
 * runs at a time, on the worker). */
float g_bmap_foe_z = FOE_SZ_GAME, g_bmap_foe_dz;
/* BmapPlaceSpec.no_back: a facing is "back" when it is more than about 105
 * degrees from north (the south half and the two diagonals beside it). */
#define BACK_COS (-0.25)
/* the most the ground under the two Pokemon may differ (map units, a
 * little over a tile): a leader one step up on a stage is fine; more and
 * the levelled ground leaves one in the air or in the floor */
#define STEP_MAX 20.0f
/* how far (tiles) the centring looks for a wall on each side of the line */
#define CENTRE_TILES 12
#define N_FEAT 15          /* what place_score measures apart (g_feat) */
/* A wild area nobody placed (BmapPlaceSpec.by_player): the search's numbers (bmap_place_spec says what each is for). */
#define NEAR_TILES 6        /* how far from the player the battle may stand (tiles) */
#define NEAR_DIST 6.0f      /* a tile of that distance */
#define NEAR_TURN 18.0f     /* 45 degrees between the battle's facing and the player's (3 tiles' worth: the rule
                               between views placed by hand weighs the facing 60 and the distance 40 over 8 tiles) */
#define NEAR_DIAG 1.0f      /* a diagonal facing (the straight four come first) */
#define NEAR_NUDGE 0.5f     /* 5 degrees off the compass facing found, in the fine pass */
/* What a place itself costs in that search: place_score's measurements (g_feat) with the weights that put the 322
 * views placed by hand in 55 wild areas near the top of the places round them (fitted on six places and tested on
 * the seventh, each in turn: a hand-placed view ranks at a median 4.5% of the 630 places round it, 12.3% with
 * place_score's own sum; docs/battle-backdrop.md).  The scale: a sight line hidden from the command camera is 15,
 * as in place_score.  Then: your Pokemon and the foe off the area's own tiles, and little open ground ahead of
 * your Pokemon (under 6 tiles) and behind it (under 4).  A measurement at 0 did not matter to the views placed by
 * hand (the intro camera's sight, clutter away from the Pokemon). */
static const float k_near_w[N_FEAT] = {
    30.23f,     /* 0 the step between the two (a battle unit) */
    152.32f,    /* 1 the two on different levels */
    0.0f,       /* 2 a wild Pokemon out of the grass ahead */
    30.23f,     /* 3 off the player's level (not fitted: a view placed by hand has no player; the step's weight) */
    0.28f,      /* 4 the tiles under the Pokemon */
    1.60f,      /* 5 behind the foe */
    0.69f,      /* 6 off the middle of a corridor */
    16.74f,     /* 7 the field between them */
    0.0f,       /* 8 the camera's space */
    3.36f,      /* 9 a triangle in a footprint */
    15.0f,      /* 10 a sight line hidden from the command camera */
    0.0f,       /* 11 ... from the intro camera */
    26.65f,     /* 12 something at the command camera's lens */
    0.0f,       /* 13 ... at the intro camera's */
    0.0f,       /* 14 the triangles in the camera's space */
};
/* (These two from the fit with the places compared kept within 2 tiles of the hand-placed view.  Among all the places
 * within 6 tiles "on the area" also says "near the view", which NEAR_DIST charges apart: that fit gave 207 and 128,
 * and in a patch too small for both Pokemon the 207 took a view with a tree across the second foe before one with
 * your Pokemon beside the patch, Giant Chasm A232.7.) */
#define NEAR_OWN_OFF 129.18f    /* your Pokemon off the area's own tiles */
#define NEAR_FOE_OFF 119.96f    /* the foe off them */
#define NEAR_AHEAD 89.50f       /* no open tile ahead of your Pokemon (6 or more: nothing) */
#define NEAR_BEHIND 18.06f      /* none behind it (4 or more: nothing) */
/* The ground a Pokemon is stood on (the surface nearest the player's height) away from the game's own height of
 * the tile under it: the tile's floor is another one, over or under that ground (a ledge over a floor that runs on
 * under it: the Pokemon stood inside the ledge).  The weights are the step's between the two Pokemon, set by hand:
 * the views placed by hand have it on slopes and stairs only (15 and 19 of the 322, up to 1.5 battle units, none
 * another level), and a fit with it among the measurements gives weights of that order (27 to 76 a unit, 83 to 175
 * for another level). */
#define NEAR_FLOOR 30.23f       /* a battle unit between the two heights */
#define NEAR_FLOOR_LEVEL 152.32f /* more than STEP_MAX between them: another level */
/* The command camera's sight of more than the middle of the two Pokemon (k_more).  A double battle's place hidden:
 * fitted as k_near_w (18 of the 322 views placed by hand have one hidden, 16.5% of the places round them).  A
 * side of a Pokemon hidden: set by hand, a sight line's 15.  The fit gives it nothing (57 of the 322 views have one
 * hidden with the cameras nobody moved), but a tree close to the camera lay across a Pokemon's side or the
 * second foe in the areas nobody placed (Route 18) while every line to a middle was clear, and the views
 * placed by hand are as near the search's choice with it as without (79% within 2 tiles and 45 degrees). */
#define NEAR_DOUBLE 38.13f      /* a double battle's place hidden */
#define NEAR_SIDE 15.0f         /* a side of a Pokemon hidden */
/* The player's trainer where it seems to stand in the intro (near_sum).  Its tile and its ground: fitted as k_near_w
 * (the trainer's place and the intro camera as nobody moved them: 81 of the 322 views placed by hand have the tile,
 * 29% of the places round them).  A line of the intro camera's to it crossed: set by hand, a sight line's 15.  The
 * fit gives it nothing (the views placed by hand move the intro camera), but with that camera where nobody moved it
 * a tree close to it filled the picture's left side, where the trainer is drawn (Route 6, Route 12). */
#define NEAR_TR_TILE 38.07f     /* on a wall, a tree, outside the map, or on water in a battle on land */
#define NEAR_TR_FLOOR 28.38f    /* a battle unit between its ground and your Pokemon's */
#define NEAR_TR_HIDDEN 15.0f    /* one of the intro camera's three lines to it crossed */

/* The battle's spaces, in battle units: each Pokemon's footprint (a disc
 * of SLOT_R around its slot) and the camera's space (the box the camera
 * and its view of the Pokemon move through in ordinary moves).  Anything
 * rising more than CLEAR_H above the ground in them is in the way. */
#define SLOT_R   2.2f
#define CLEAR_H  1.0f
#define CAM_X0 -17.0f
#define CAM_X1  17.0f
#define CAM_Z0 -13.0f
#define CAM_Z1  34.0f
#define CAM_TOP 14.0f

/* A map point in battle space for the placement (px, pz, angle). */
static void to_battle(float mx, float my, float mz, float px, float pz, float gy, float ca,
                      float sa, float k, float out[3])
{
    float ux = mx - px, uz = mz - pz;

    out[0] = k * (ca * ux - sa * uz) + PLACE_SX;
    out[2] = k * (sa * ux + ca * uz) + PLACE_SZ;
    out[1] = GROUND_Y + k * (my - gy);
}

/* A double battle's four places (ov094 gBtlvMcssSlotPosDouble): the
 * player's two at +z, the foe's two at -z (pushed back with the foe's
 * slot); they reach about 2.5 units either side of the single's line. */
const float k_bmap_double[4][2] = {
    { -1.69f, 6.38f }, { 2.5f, 7.62f }, { 2.43f, -10.38f }, { -2.2f, -11.56f },
};
#define DOUBLE_R 1.6f

static int in_slot(float x, float z)
{
    float ax = x - 0.5f, az = z - PLACE_SZ, fx = x - FOE_SX, fz = z - FOE_SZ;
    int i;

    if (ax * ax + az * az < SLOT_R * SLOT_R || fx * fx + fz * fz < SLOT_R * SLOT_R) {
        return 1;
    }
    for (i = 0; i < 4; i++) {
        float dx = x - k_bmap_double[i][0], dz = z - k_bmap_double[i][1] - (i >= 2 ? FOE_SZ - FOE_SZ_GAME : 0.0f);

        if (dx * dx + dz * dz < DOUBLE_R * DOUBLE_R) {
            return 1;
        }
    }
    return 0;
}

/* The battle's cameras that hold longest (battle units, read from the
 * game's camera in battles): the command menu's and the one the intro and
 * the send-out start from, far behind the player's side. */
#define N_EYE 2
static float k_eyes[N_EYE][2][3] = {
    { { 6.7f, 6.7f, 17.3f }, { 0.0f, 2.6f, 0.0f } },
    { { 16.7f, 7.7f, 33.3f }, { 6.0f, 4.6f, 16.0f } },
};
const float k_bmap_intro_eye[3] = { 16.7f, 7.7f, 33.3f };
const float k_bmap_intro_target[3] = { 6.0f, 4.6f, 16.0f };
/* The sight lines: from each camera to the feet, the middle and the head
 * of each Pokemon, and the box they span. */
#define N_SIGHT 6
static float k_sight[N_SIGHT][3] = {
    { 0.5f, 0.6f, 7.0f }, { 0.5f, 1.8f, 7.0f }, { 0.5f, 3.2f, 7.0f },
    { FOE_SX, 0.6f, FOE_SZ_GAME }, { FOE_SX, 1.8f, FOE_SZ_GAME }, { FOE_SX, 3.2f, FOE_SZ_GAME },
};
/* More sight lines, for the search of a wild area nobody placed alone (near_sum; g_more_on: how many are tested,
 * 0 for every other search): from the command camera to the two sides of each Pokemon, then to the four places of
 * a double battle.  g_more: how many of the sides and of the double places something hides. */
#define N_MORE 8
#define MORE_HALF 1.5f          /* from a Pokemon's middle to its side (battle units) */
#define MORE_X0 -6.0f           /* the box they span reaches further left than SIGHT_X0 */
static float k_more[N_MORE][3];
static int g_more_on;
static float g_more[3];
/* ... and from the intro camera to the player's trainer where it seems to stand (near_sum): its feet, middle and
 * head.  g_more[2]: how many of the three something crosses. */
#define N_TRAINER 3
static float k_trainer[N_TRAINER][3];
#define SIGHT_X0 -0.5f
#define SIGHT_X1 17.5f
#define SIGHT_Z0 -26.0f
#define SIGHT_Z1 34.0f
/* In front of a camera's lens: closer than LENS_NEAR along its view and
 * inside its picture, something fills the screen. */
#define LENS_NEAR 5.0f

static int near_lens(int e, const float p[3])
{
    const float *eye = k_eyes[e][0], *at = k_eyes[e][1];
    float f[3], v[3], len = 0.0f, d = 0.0f, side2 = 0.0f;
    int i;

    for (i = 0; i < 3; i++) {
        f[i] = at[i] - eye[i];
        len += f[i] * f[i];
    }
    len = sqrtf(len);
    for (i = 0; i < 3; i++) {
        f[i] /= len;
        v[i] = p[i] - eye[i];
        d += v[i] * f[i];
    }
    if (d < 0.3f || d > LENS_NEAR) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        float o = v[i] - f[i] * d;

        side2 += o * o;
    }
    return side2 < 0.36f * d * d;       /* inside the picture, about */
}

/* Whether the segment a..b crosses the triangle (p0, p1, p2), strictly
 * between its ends (Moller and Trumbore). */
static int seg_hits_tri(const float a[3], const float b[3], const float p0[3], const float p1[3],
                        const float p2[3])
{
    float d[3], e1[3], e2[3], h[3], s[3], qv[3], det, f, u, v, t;
    int i;

    for (i = 0; i < 3; i++) {
        d[i] = b[i] - a[i];
        e1[i] = p1[i] - p0[i];
        e2[i] = p2[i] - p0[i];
    }
    h[0] = d[1] * e2[2] - d[2] * e2[1];
    h[1] = d[2] * e2[0] - d[0] * e2[2];
    h[2] = d[0] * e2[1] - d[1] * e2[0];
    det = e1[0] * h[0] + e1[1] * h[1] + e1[2] * h[2];
    if (fabsf(det) < 1e-6f) {
        return 0;
    }
    f = 1.0f / det;
    for (i = 0; i < 3; i++) {
        s[i] = a[i] - p0[i];
    }
    u = f * (s[0] * h[0] + s[1] * h[1] + s[2] * h[2]);
    if (u < 0.0f || u > 1.0f) {
        return 0;
    }
    qv[0] = s[1] * e1[2] - s[2] * e1[1];
    qv[1] = s[2] * e1[0] - s[0] * e1[2];
    qv[2] = s[0] * e1[1] - s[1] * e1[0];
    v = f * (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]);
    if (v < 0.0f || u + v > 1.0f) {
        return 0;
    }
    t = f * (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]);
    return t > 0.02f && t < 0.97f;
}

/* A map point for a battle point under the placement (px, pz, angle, k):
 * to_battle inverted. */
static void to_map(float bx, float bz, float px, float pz, float ca, float sa, float k, float *mx,
                   float *mz)
{
    float x = (bx - PLACE_SX) / k, z = (bz - PLACE_SZ) / k;

    *mx = px + ca * x + sa * z;
    *mz = pz - sa * x + ca * z;
}

/* What a walk-grid tile costs: under a Pokemon, on the field between the
 * two, in the camera's space near the Pokemon and further out.  Open floor
 * is free; a blocked tile (a wall, a table, a tree, a rock) costs; a tile
 * outside the map (beyond a room's walls) costs most.  Water is open for a
 * battle on water and nearly so for the camera.  `home` is the player's own
 * tile: on a map without a walk grid (rail maps) no tile has data, and none
 * costs. */
enum { AT_SLOT, AT_FIELD, AT_NEAR, AT_FAR };

static float tile_cost(int cls, int where, int home)
{
    static const float cost[4][4] = {
        /*            NONE   BLOCKED WATER  OPEN */
        /* slot  */ { 40.0f, 30.0f,  8.0f,  0.0f },
        /* field */ { 8.0f,  4.0f,   1.5f,  0.0f },
        /* near  */ { 1.0f,  0.4f,   0.0f,  0.0f },
        /* far   */ { 1.0f,  0.4f,   0.0f,  0.0f },
    };

    if ((cls == BMAP_TILE_WATER && home == BMAP_TILE_WATER) || (cls == BMAP_TILE_NONE && home == BMAP_TILE_NONE)) {
        return 0.0f;    /* a battle on water; a map with no walk grid (rails) */
    }
    return cost[where][cls];
}

/* Tests (BMAP_PLACE_LOG): the running score after each part of place_score,
 * printed with BMAP_PLACE_LOG for a spot used as given */
static float g_part[7];
/* ... and what it measured, each apart (research, BMAP_NEAR_DUMP): 0 the step between the two (battle units),
 * 1 the two on different levels, 2 a wild Pokemon out of the grass ahead, 3 off the player's level, 4 the tiles
 * under the Pokemon, 5 behind the foe, 6 off the middle of a corridor, 7 the field between them, 8 the camera's
 * space, 9 triangles in a footprint, 10 and 11 sight lines hidden from the command and the intro camera, 12 and
 * 13 something at their lenses, 14 the triangles in the camera's space (capped). */
static float g_feat[N_FEAT];

/* place_score, near_sum: the walk grid's part alone.  The map's faces take nearly all of the time and only ever add to
 * the cost, so a place already too dear without them need not be measured whole. */
static int g_grid_only;

/* What rises out of the ground (place_score), found once for all the places a search measures: the faces that do, by the
 * square of the map their first corner lies in.  Without it (no memory) every place goes over every face. */
#define RISE_CELL 64.0f
static struct {
    unsigned (*face)[2];            /* its first corner, its draw */
    unsigned *at;                   /* by square: its first in face; one more at the end */
    int x0, z0, w, h;
} g_rise;

/* Is the face j of the draw i one that place_score weighs? */
static int rises(const BmapScene *s, const unsigned char *grass, unsigned i, unsigned j)
{
    const BmapVertex *v = &s->v[j];

    if (v->obj & 0x80000000u) {
        /* research: a completed body's small faces (thousands a rock) are not weighed one by one;
         * the search does not see such a body yet (to do: a stand-in of a few faces) */
        return 0;
    }
    if (s->d[i].far || (grass != NULL && grass[i])) {
        return 0;
    }
    {
        /* a floor (a stage, a raised walkway) is ground to stand on,
         * not something in the way, however high it is */
        float ux = v[1].x - v[0].x, uy = v[1].y - v[0].y, uz = v[1].z - v[0].z;
        float wx = v[2].x - v[0].x, wy = v[2].y - v[0].y, wz = v[2].z - v[0].z;
        float nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx;

        return !(ny * ny > 0.5f * (nx * nx + ny * ny + nz * nz));
    }
}

static int rise_square(const BmapVertex *v)
{
    return ((int)floorf(v->z / RISE_CELL) - g_rise.z0) * g_rise.w + (int)floorf(v->x / RISE_CELL) - g_rise.x0;
}

static void rise_end(void)
{
    free(g_rise.face);
    free(g_rise.at);
    memset(&g_rise, 0, sizeof g_rise);
}

static void rise_begin(const BmapScene *s, const unsigned char *grass)
{
    int x1 = 0, z1 = 0;
    unsigned i, j, n = 0;
    int pass;

    rise_end();
    for (pass = 0; pass < 3; pass++) {      /* the squares, how many in each, the faces */
        for (i = 0; i < s->nd; i++) {
            const BmapDraw *d = &s->d[i];

            for (j = d->first; d->first + d->count <= s->nv && j + 2 < d->first + d->count; j += 3) {
                const BmapVertex *v = &s->v[j];

                if (!rises(s, grass, i, j)) {
                    continue;
                }
                if (pass == 0) {
                    const int x = (int)floorf(v->x / RISE_CELL), z = (int)floorf(v->z / RISE_CELL);

                    g_rise.x0 = n == 0 || x < g_rise.x0 ? x : g_rise.x0;
                    g_rise.z0 = n == 0 || z < g_rise.z0 ? z : g_rise.z0;
                    x1 = n == 0 || x > x1 ? x : x1;
                    z1 = n == 0 || z > z1 ? z : z1;
                    n++;
                } else if (pass == 1) {
                    g_rise.at[rise_square(v)]++;
                } else {
                    const unsigned k = --g_rise.at[rise_square(v)];

                    g_rise.face[k][0] = j;
                    g_rise.face[k][1] = i;
                }
            }
        }
        if (pass == 0) {
            g_rise.w = x1 - g_rise.x0 + 1;
            g_rise.h = z1 - g_rise.z0 + 1;
            if (g_rise.w <= 1024 && g_rise.h <= 1024) {
                g_rise.at = (unsigned *)calloc((size_t)g_rise.w * (size_t)g_rise.h + 1u, sizeof *g_rise.at);
                g_rise.face = (unsigned (*)[2])malloc((n + 1u) * sizeof *g_rise.face);
            }
            if (g_rise.at == NULL || g_rise.face == NULL) {
                rise_end();
                return;
            }
        } else if (pass == 1) {             /* (each square's end; the last pass counts down to its first) */
            for (i = 1; i <= (unsigned)(g_rise.w * g_rise.h); i++) {
                g_rise.at[i] += g_rise.at[i - 1u];
            }
        }
    }
}

/* How much is in the way for one placement (lower is better):
 *   - the game's walk grid under each Pokemon, on the field between them and
 *     over the camera's space (the camera's share is a fraction, so a larger
 *     scale, which covers fewer tiles, gains nothing by it);
 *   - triangles rising out of the ground in a Pokemon's footprint (a tree,
 *     a sign), between the camera and the Pokemon (nothing is left out of
 *     the view: what stands there hides the battle) and, a little, in the
 *     rest of the camera's space;
 *   - a slope or a step between the two Pokemon, and the own Pokemon's
 *     ground away from the player's own. */
static float place_score(const BmapScene *s, const unsigned char *grass, float px, float pz,
                         double a, float k, float gp, int home)
{
    float ca = (float)cos(a), sa = (float)sin(a);
    float g0, g1, ox, oz, fx, fz, score = 0.0f, tris = 0.0f, near2, step;
    float bad = 0.0f, wsum = 0.0f, bx, bz;
    unsigned char hidden[N_EYE][N_SIGHT] = { { 0 } }, lens[N_EYE] = { 0 }, more[N_MORE] = { 0 }, tr[N_TRAINER] = { 0 };
    unsigned i, j;
    int q;

    to_map(0.5f, PLACE_SZ, px, pz, ca, sa, k, &ox, &oz);
    to_map(FOE_SX, FOE_SZ, px, pz, ca, sa, k, &fx, &fz);
    g0 = bmap_ground_y(s, ox, oz);
    g1 = bmap_ground_y(s, fx, fz);
    memset(g_feat, 0, sizeof g_feat);
    g_feat[0] = fabsf(g1 - g0) * k;
    g_feat[1] = fabsf(g1 - g0) > STEP_MAX ? 1.0f : 0.0f;
    g_feat[2] = bmap_tile_encounter(s, px, pz) && !bmap_tile_encounter(s, fx, fz) ? 1.0f : 0.0f;
    g_feat[3] = fabsf(g0 - gp) * k;
    score += 4.0f * fabsf(g1 - g0) * k;                 /* a slope or a step */
    if (fabsf(g1 - g0) > STEP_MAX) {
        score += 60.0f;     /* the two on different levels: one floats or sinks */
    }
    if (bmap_tile_encounter(s, px, pz) && !bmap_tile_encounter(s, fx, fz)) {
        score += 3.0f;      /* a wild Pokemon comes out of the grass ahead      */
    }
    score += 2.0f * fabsf(g0 - gp) * k;                 /* off the player's level */
    g_part[0] = score;
    /* the footprints: the centre and four points around it */
    for (q = 0; q < 5; q++) {
        static const float o[5][2] = { { 0, 0 }, { 0.7f, 0 }, { -0.7f, 0 }, { 0, 0.7f }, { 0, -0.7f } };
        float mx, mz;

        to_map(0.5f + o[q][0] * SLOT_R, PLACE_SZ + o[q][1] * SLOT_R, px, pz, ca, sa, k, &mx, &mz);
        score += tile_cost(bmap_tile(s, mx, mz), AT_SLOT, home) * (q == 0 ? 1.0f : 0.5f);
        to_map(FOE_SX + o[q][0] * SLOT_R, FOE_SZ + o[q][1] * SLOT_R, px, pz, ca, sa, k, &mx, &mz);
        score += tile_cost(bmap_tile(s, mx, mz), AT_SLOT, home) * (q == 0 ? 1.0f : 0.5f);
    }
    /* a double battle's four places: half the weight (most battles are
     * single), but a wall there shows in every double battle here */
    for (q = 0; q < 4; q++) {
        float mx, mz;

        to_map(k_bmap_double[q][0], k_bmap_double[q][1] + (q >= 2 ? FOE_SZ - FOE_SZ_GAME : 0.0f), px, pz, ca, sa, k, &mx, &mz);
        score += 0.5f * tile_cost(bmap_tile(s, mx, mz), AT_SLOT, home);
    }
    g_part[1] = score;
    g_feat[4] = g_part[1] - g_part[0];
    /* the space behind the foe: the backdrop of the usual view, a wall right
     * behind it costs most */
    for (q = 0; q < 3; q++) {
        static const float bzq[3] = { -13.0f, -17.0f, -21.0f }, wq[3] = { 1.5f, 0.75f, 0.4f };
        float mx, mz;

        to_map(FOE_SX, bzq[q] + FOE_SZ - FOE_SZ_GAME, px, pz, ca, sa, k, &mx, &mz);
        score += wq[q] * tile_cost(bmap_tile(s, mx, mz), AT_FIELD, home);
    }
    g_part[2] = score;
    g_feat[5] = g_part[2] - g_part[1];
    /* In a room or a corridor (walls on both sides of the battle line), the
     * line runs down the middle: at the own slot, the foe's slot and
     * between them, the floor reaching left and right of the line should
     * be the same.  Open on a side (outdoors), there is no middle. */
    for (q = 0; q < 3; q++) {
        const float lz[3] = { PLACE_SZ, 0.5f * (PLACE_SZ + FOE_SZ), FOE_SZ };
        static const float lx[3] = { 0.5f, 0.4f, FOE_SX };
        int side, reach_t[2];

        for (side = 0; side < 2; side++) {
            int d;

            reach_t[side] = -1;
            for (d = 1; d <= CENTRE_TILES; d++) {
                float mx, mz;
                int t;

                to_map(lx[q] + (side ? 1.0f : -1.0f) * (float)d * 16.0f * k, lz[q], px, pz, ca, sa, k, &mx,
                       &mz);
                t = bmap_tile(s, mx, mz);
                if (t == BMAP_TILE_BLOCKED || (t == BMAP_TILE_NONE && home != BMAP_TILE_NONE)) {
                    reach_t[side] = d;
                    break;
                }
            }
        }
        if (reach_t[0] > 0 && reach_t[1] > 0) {
            score += 1.5f * (float)abs(reach_t[0] - reach_t[1]);
        }
    }
    g_part[3] = score;
    g_feat[6] = g_part[3] - g_part[2];
    /* the field between them */
    for (q = 1; q < 8; q++) {
        float t = (float)q / 8.0f, mx, mz;

        to_map(0.5f + (FOE_SX - 0.5f) * t, PLACE_SZ + (FOE_SZ - PLACE_SZ) * t, px, pz, ca, sa, k, &mx, &mz);
        score += tile_cost(bmap_tile(s, mx, mz), AT_FIELD, home);
    }
    g_part[4] = score;
    g_feat[7] = g_part[4] - g_part[3];
    /* the camera's space, one sample a tile */
    step = 16.0f * k;
    for (bz = CAM_Z0 + 0.5f * step; bz < CAM_Z1; bz += step) {
        for (bx = CAM_X0 + 0.5f * step; bx < CAM_X1; bx += step) {
            int nearby = bx > -10.0f && bx < 10.0f && bz < 14.0f;
            float w = nearby ? 1.0f : 0.3f, mx, mz;

            to_map(bx, bz, px, pz, ca, sa, k, &mx, &mz);
            bad += w * tile_cost(bmap_tile(s, mx, mz), nearby ? AT_NEAR : AT_FAR, home);
            wsum += w;
        }
    }
    if (wsum > 0.0f) {
        score += 30.0f * bad / wsum;
    }
    g_part[5] = score;
    g_feat[8] = g_part[5] - g_part[4];
    /* what rises out of the ground */
    near2 = (40.0f / k) * (40.0f / k);
    {
        /* the squares within reach, a row at a time; without them the draws */
        const int rx0 = (int)floorf((px - 40.0f / k) / RISE_CELL) - g_rise.x0, rx1 = (int)floorf((px + 40.0f / k) / RISE_CELL) - g_rise.x0;
        const int rz0 = (int)floorf((pz - 40.0f / k) / RISE_CELL) - g_rise.z0, rz1 = (int)floorf((pz + 40.0f / k) / RISE_CELL) - g_rise.z0;
        const int x0 = rx0 > 0 ? rx0 : 0, x1 = rx1 < g_rise.w ? rx1 : g_rise.w - 1, z0 = rz0 > 0 ? rz0 : 0;
        const unsigned rows = g_rise.at == NULL ? s->nd : x0 > x1 || z0 >= g_rise.h || rz1 < z0 ? 0u : (unsigned)((rz1 < g_rise.h ? rz1 : g_rise.h - 1) - z0 + 1);
        unsigned r;

        for (r = 0; r < rows && !g_grid_only; r++) {
        const unsigned row = g_rise.at == NULL ? 0u : (unsigned)(z0 + (int)r) * (unsigned)g_rise.w;
        const unsigned from = g_rise.at == NULL ? 0u : g_rise.at[row + (unsigned)x0];
        const unsigned to = g_rise.at != NULL ? g_rise.at[row + (unsigned)x1 + 1u]
                            : s->d[r].first + s->d[r].count <= s->nv ? s->d[r].count / 3u : 0u;
        unsigned f;

        for (f = from; f < to; f++) {
            const BmapVertex *v;
            float p[3][3], lo[3], hi[3];

            i = g_rise.at == NULL ? r : g_rise.face[f][1];
            j = g_rise.at == NULL ? s->d[r].first + 3u * f : g_rise.face[f][0];
            v = &s->v[j];
            if ((v->x - px) * (v->x - px) + (v->z - pz) * (v->z - pz) > near2) {
                continue;
            }
            if (g_rise.at == NULL && !rises(s, grass, i, j)) {
                continue;
            }
            for (q = 0; q < 3; q++) {
                to_battle(v[q].x, v[q].y, v[q].z, px, pz, g0, ca, sa, k, p[q]);
            }
            for (q = 0; q < 3; q++) {
                lo[q] = place_minf(p[0][q], place_minf(p[1][q], p[2][q]));
                hi[q] = place_maxf(p[0][q], place_maxf(p[1][q], p[2][q]));
            }
            if (hi[1] < GROUND_Y + CLEAR_H || lo[1] > GROUND_Y + CAM_TOP) {
                continue;               /* the ground, or high above        */
            }
            if (hi[0] < CAM_X0 || lo[0] > CAM_X1 || hi[2] < CAM_Z0 || lo[2] > CAM_Z1) {
                continue;
            }
            for (q = 0; q < 3; q++) {
                if (in_slot(p[q][0], p[q][2])) {
                    score += 20.0f;     /* in a Pokemon's footprint         */
                    g_feat[9] += 1.0f;
                    if (getenv("BMAP_FOOT_LOG")) fprintf(stderr, "foot obj %u draw %u map (%.0f %.0f %.0f) battle (%.1f %.1f %.1f)-(%.1f %.1f)\n", v->obj, i, v->x, v->y, v->z, lo[0], lo[1], lo[2], hi[1], hi[2]); /*DBG*/
                    break;
                }
            }
            tris += 0.03f;
            /* the camera's sight of each Pokemon: whatever crosses a line from
             * the camera to its feet, middle or head hides it (a wall near
             * the camera hides the foe however far from the foe it stands) */
            if (lo[2] < SIGHT_Z1 && hi[2] > SIGHT_Z0 && lo[0] < SIGHT_X1 && hi[0] > SIGHT_X0) {
                int e;

                for (e = 0; e < N_EYE; e++) {
                    for (q = 0; q < N_SIGHT; q++) {
                        if (!hidden[e][q] && seg_hits_tri(k_eyes[e][0], k_sight[q], p[0], p[1], p[2])) {
                            hidden[e][q] = 1;
                        }
                    }
                    if (!lens[e] && (near_lens(e, p[0]) || near_lens(e, p[1]) || near_lens(e, p[2]))) {
                        lens[e] = 1;
                    }
                }
            }
            if (g_more_on > 0 && lo[2] < SIGHT_Z1 && hi[2] > SIGHT_Z0 && lo[0] < SIGHT_X1 && hi[0] > MORE_X0) {
                for (q = 0; q < g_more_on; q++) {
                    if (!more[q] && seg_hits_tri(k_eyes[0][0], k_more[q], p[0], p[1], p[2])) {
                        more[q] = 1;
                    }
                }
                for (q = 0; q < N_TRAINER; q++) {
                    if (!tr[q] && seg_hits_tri(k_eyes[1][0], k_trainer[q], p[0], p[1], p[2])) {
                        tr[q] = 1;
                    }
                }
            }
        }
        }
    }
    g_more[0] = (float)(more[0] + more[1] + more[2] + more[3]);
    g_more[1] = (float)(more[4] + more[5] + more[6] + more[7]);
    g_more[2] = (float)(tr[0] + tr[1] + tr[2]);
    for (q = 0; q < N_SIGHT; q++) {
        score += hidden[0][q] ? 15.0f : 0.0f;   /* the command camera: most of the battle */
        score += hidden[1][q] ? 6.0f : 0.0f;
        g_feat[10] += hidden[0][q] ? 1.0f : 0.0f;
        g_feat[11] += hidden[1][q] ? 1.0f : 0.0f;
    }
    g_feat[12] = lens[0] ? 1.0f : 0.0f;
    g_feat[13] = lens[1] ? 1.0f : 0.0f;
    g_feat[14] = place_minf(tris, 40.0f);
    score += lens[0] ? 30.0f : 0.0f;
    score += lens[1] ? 20.0f : 0.0f;
    g_part[6] = place_minf(tris, 40.0f);
    return score + place_minf(tris, 40.0f);
}

static FILE *g_near_dump;       /* (research, BMAP_NEAR_DUMP) */
/* What near_sum measured last beside g_feat: the distance from the player (tiles), the turn from the player's
 * facing (45-degree steps), your Pokemon and the foe off the area's own tiles, the open tiles ahead and behind,
 * the ground under your Pokemon and under the foe off its tile's own height (battle units), and how many of the
 * Pokemon's sides and of a double battle's places are hidden from the command camera (g_more), then the player's
 * trainer where it seems to stand in the intro: on a tile it cannot stand on (0 or 1), its ground away from your
 * Pokemon's (battle units) and how many of the intro camera's three lines to it something crosses. */
#define N_NEAR_M 13
static float g_near_m[N_NEAR_M];
static float g_near_took[N_FEAT + N_NEAR_M];    /* ... and all of it at the place the last search took */
static int g_near_took_n;
static int g_near_case;

/* A candidate of the search by the player: its place, its compass facing (0 to 7), its turn in the plain order of the
 * search, and the least it can cost (its distance and its turn from the player's: near_sum's other parts are 0 or
 * more). */
typedef struct NearCand {
    float x, z, lb;
    int n, ix;
} NearCand;

static int near_cand_cmp(const void *a, const void *b)
{
    const NearCand *p = (const NearCand *)a, *q = (const NearCand *)b;

    if (p->lb != q->lb) {
        return p->lb < q->lb ? -1 : 1;
    }
    return p->ix - q->ix;
}

/* BmapPlaceSpec.by_player: what a place costs: the place itself (k_near_w on place_score's measurements, a Pokemon off
 * the area's own tiles, the open ground ahead and behind), its distance from the player and the turn from the
 * player's facing.  wild: the area has wild tiles (water has none: its rectangle alone).  w: NEAR_DIST, NEAR_TURN. */
static float near_sum(const BmapScene *s, const unsigned char *grass, const BmapPlaceSpec *sp, int wild, float x, float z,
                      double an, float k, float gp, int home, const float w[2])
{
    const double pi = 3.14159265358979323846;
    const double a_player = (double)(sp->facing & 0xFFFFu) * 2.0 * pi / 65536.0;
    const double da = fabs(fmod(an - a_player + 5.0 * pi, 2.0 * pi) - pi);      /* 0 to pi */
    const float cca = (float)cos(an), csa = (float)sin(an);
    const float dist = sqrtf((x - sp->px) * (x - sp->px) + (z - sp->pz) * (z - sp->pz)) / 16.0f;
    float ox, oz, fx, fz, sc = 0.0f, off[2] = { 0.0f, 0.0f }, tgx, tgz, tmx, tmz, tr_tile, tr_floor;
    int i, on_o, on_f, run[2] = { 0, 0 }, side;

    to_map(0.5f, PLACE_SZ, x, z, cca, csa, k, &ox, &oz);
    to_map(FOE_SX, FOE_SZ, x, z, cca, csa, k, &fx, &fz);
    /* the sides of the two Pokemon, and a double battle's four places (as place_score's own double places) */
    for (i = 0; i < 4; i++) {
        k_more[i][0] = (i < 2 ? 0.5f : FOE_SX) + ((i & 1) ? MORE_HALF : -MORE_HALF);
        k_more[i][1] = 1.8f;
        k_more[i][2] = i < 2 ? PLACE_SZ : FOE_SZ;
        k_more[4 + i][0] = k_bmap_double[i][0];
        k_more[4 + i][1] = 1.8f;
        k_more[4 + i][2] = k_bmap_double[i][1] + (i >= 2 ? FOE_SZ - FOE_SZ_GAME : 0.0f);
    }
    {
        /* The player's trainer.  The intro draws it at the send-out's point with the place's offsets on it
         * (sdk/battle_view.c, own_trainer_point: right, up, back), under the ground before the camera and over
         * the map: it seems to stand where the intro camera's line through that point meets the ground. */
        const float *eye = k_eyes[1][0];
        const float tx = -15.0f + sp->trainer_own[0], ty = -11.0f + sp->trainer_own[1], tz = 0.0f - sp->trainer_own[2];
        const float t = eye[1] - ty > 0.01f ? (eye[1] - GROUND_Y) / (eye[1] - ty) : 1.0f;
        static const float up[N_TRAINER] = { 0.6f, 1.8f, 3.2f };

        tgx = eye[0] + t * (tx - eye[0]);
        tgz = eye[2] + t * (tz - eye[2]);
        for (i = 0; i < N_TRAINER; i++) {
            k_trainer[i][0] = tgx;
            k_trainer[i][1] = up[i];
            k_trainer[i][2] = tgz;
        }
        to_map(tgx, tgz, x, z, cca, csa, k, &tmx, &tmz);
    }
    g_more_on = g_bmap_place_doubles == 1 ? 8 : 4;
    (void)place_score(s, grass, x, z, an, k, gp, home);     /* (for g_feat and g_more) */
    g_more_on = 0;
    {
        /* its tile: a wall, a tree or outside the map; water for a battle on land.  Its ground against your
         * Pokemon's (battle units): a ledge or a drop behind the battle */
        const int cls = bmap_tile(s, tmx, tmz);

        tr_tile = cls == BMAP_TILE_BLOCKED || (cls == BMAP_TILE_NONE && home != BMAP_TILE_NONE)
                  || (cls == BMAP_TILE_WATER && home != BMAP_TILE_WATER) ? 1.0f : 0.0f;
        tr_floor = fabsf(bmap_ground_y(s, tmx, tmz) - bmap_ground_y(s, ox, oz)) * k;
    }
    on_o = ox >= sp->area[0] && ox <= sp->area[2] && oz >= sp->area[1] && oz <= sp->area[3] && (!wild || bmap_tile_encounter(s, ox, oz));
    on_f = fx >= sp->area[0] && fx <= sp->area[2] && fz >= sp->area[1] && fz <= sp->area[3] && (!wild || bmap_tile_encounter(s, fx, fz));
    /* the ground under each Pokemon against the game's own height of its tile (a tile with no height: nothing;
     * water: nothing, the water's surface is no tile's floor and lies off it the same everywhere) */
    for (side = 0; side < 2; side++) {
        float ty;

        if (bmap_tile(s, side ? fx : ox, side ? fz : oz) != BMAP_TILE_WATER
            && bmap_tile_height(s, side ? fx : ox, side ? fz : oz, &ty)) {
            off[side] = fabsf(bmap_ground_y(s, side ? fx : ox, side ? fz : oz) - ty);
        }
    }
    /* the open tiles straight ahead of your Pokemon (toward the foe and on) and straight behind it, up to 12 */
    for (side = 0; side < 2; side++) {
        for (i = 1; i <= 12; i++) {
            float mx, mz;
            int t;

            to_map(0.5f, PLACE_SZ + (side ? 1.0f : -1.0f) * (float)i * 16.0f * k, x, z, cca, csa, k, &mx, &mz);
            t = bmap_tile(s, mx, mz);
            if (t == BMAP_TILE_BLOCKED || (t == BMAP_TILE_NONE && home != BMAP_TILE_NONE)) {
                break;
            }
            run[side] = i;
        }
    }
    if (g_near_dump != NULL) {
        /* (research) the case, the place and facing, what place_score measured, the distance (tiles) and the turn
         * (45-degree steps) from the player, each Pokemon off the area, and the open tiles ahead and behind */
        fprintf(g_near_dump, "%d %.0f %.0f %.4f", g_near_case, x, z, an);
        for (i = 0; i < N_FEAT; i++) {
            fprintf(g_near_dump, " %.3f", g_feat[i]);
        }
        fprintf(g_near_dump, " %.3f %.3f %d %d %d %d %.3f %.3f %.0f %.0f %.0f %.3f %.0f\n", dist, da / (pi / 4.0), !on_o, !on_f,
                run[0], run[1], off[0] * k, off[1] * k, g_more[0], g_more[1], tr_tile, tr_floor, g_more[2]);
    }
    g_near_m[0] = dist;
    g_near_m[1] = (float)(da / (pi / 4.0));
    g_near_m[2] = (float)!on_o;
    g_near_m[3] = (float)!on_f;
    g_near_m[4] = (float)run[0];
    g_near_m[5] = (float)run[1];
    g_near_m[6] = off[0] * k;
    g_near_m[7] = off[1] * k;
    g_near_m[8] = g_more[0];
    g_near_m[9] = g_more[1];
    g_near_m[10] = tr_tile;
    g_near_m[11] = tr_floor;
    g_near_m[12] = g_more[2];
    for (i = 0; i < N_FEAT; i++) {
        sc += k_near_w[i] * g_feat[i];
    }
    sc += on_o ? 0.0f : NEAR_OWN_OFF;
    sc += on_f ? 0.0f : NEAR_FOE_OFF;
    sc += run[0] < 6 ? NEAR_AHEAD * (float)(6 - run[0]) / 6.0f : 0.0f;
    sc += run[1] < 4 ? NEAR_BEHIND * (float)(4 - run[1]) / 4.0f : 0.0f;
    for (side = 0; side < 2; side++) {
        sc += NEAR_FLOOR * off[side] * k + (off[side] > STEP_MAX ? NEAR_FLOOR_LEVEL : 0.0f);
    }
    sc += NEAR_SIDE * g_more[0] + NEAR_DOUBLE * g_more[1];
    sc += NEAR_TR_TILE * tr_tile + NEAR_TR_FLOOR * tr_floor + NEAR_TR_HIDDEN * g_more[2];
    return sc + w[0] * dist + w[1] * (float)(da / (pi / 4.0));
}

int bmap_place_near_measured(float *out, int n)
{
    int i;

    for (i = 0; i < n && i < g_near_took_n; i++) {
        out[i] = g_near_took[i];
    }
    return g_near_took_n;
}

/* What a search looks over, and from where. */
typedef struct {
    BmapScene *s;
    const unsigned char *grass;     /* the scene's grass (BmapScene.prep); NULL when its memory ran out */
    const BmapPlaceSpec *sp;
    float px, pz, gp;               /* the start (map units) and the ground there    */
    double a;                       /* the facing (radians)                          */
    float k;                        /* battle units per map unit                     */
    int home;                       /* the start's tile                              */
    int turn, no_back;              /* the spec's, or none (BMAP_FREE_ANGLE)          */
    int free_angle;
} Search;

#define PLACE_NONE 1e30f            /* no spot found yet                              */
#define PLACE_PI 3.14159265358979323846

/* The second look (BmapPlaceSpec.sight).  place_score's own sight lines run down the middle of a Pokemon at the
 * height of the player's ground, from a camera the command menu does not use, and count faces the battle never
 * draws.  sight.c measures what a battle there would really show.  Where nearly all shows (SEE_ENOUGH), the
 * search's own choice stays, and it stays unless another place mends a clear fault (SEE_FAULT, SEE_GAIN) or stands
 * clearly nearer to the player and shows no less (SEE_NEARER).  Else that measure takes the place of the lines'
 * cost, and what a turn and a shift cost is weighed against it.  Nothing comes first in this sum: half a Pokemon
 * behind a wall is worth a turn right round, a covered tail is worth no more than a few steps to the side.  What a
 * hidden Pokemon, a turn and a tile weigh against each other is fitted to nine places where the best of three or
 * four filmed views is known (docs/battle-backdrop.md). The others (SEE_ENOUGH, SEE_FAULT, SEE_GAIN, SEE_NEARER,
 * SEE_STEP, SEE_LOW, SEE_BLACK, SEE_WALL, LOOK_MOST, the foe's distance) are set by hand.
 * One thing is no part of the sum: a place where a Pokemon does not stand on the player's own ground (level.c) is
 * never taken.  Where the search's own choice is one, any other place wins that has no fault the choice does not
 * have; the search goes further and turns more only when there is none, and keeps its choice when there is still
 * none. */
#define SEE_NEAR_SHORT 40.0f        /* ... the foe nearer than the battle asks for */
#define SEE_NEAR_APART 14.0f        /* ... and each battle unit of it */
#define SEE_START_SHORT 0.9f       /* the same on place_score's scale */
#define SEE_START_APART 0.32f
#define SEE_ENOUGH 0.125f           /* of a Pokemon: less than this lost is no reason to look further */
#define SEE_FAULT 0.25f             /* ... one that loses this much is a clear fault, ... */
#define SEE_SLOPE 150.0f            /* what a flat place may cost more than one with a slope under a foot */
#define SEE_GAIN 0.125f             /* ... mended where the one that loses most loses at least this much less */
#define SEE_NEARER 2.0f             /* ... and this many tiles less to the player are clearly nearer */
#define SEE_STEP 0.03f              /* ... and the finer steps must show at least this much more */
#define SEE_NEAR 600.0f             /* near_sum: a Pokemon wholly hidden, past the picture's edge or with no floor */
#define SEE_NEAR_TURN 70.0f         /* ... 45 degrees off the player's facing */
#define SEE_NEAR_DIST 35.0f         /* ... a tile from the player */
#define SEE_START 45.0f             /* place_score: the three lines of 15 */
#define SEE_START_INTRO 18.0f       /* ... from the intro's camera: three of 6 */
/* parts of a Pokemon hidden: */
#define SEE_LOW 0.83f               /* a foe behind the command menu's panel (gone in the moment the panel is) */
#define SEE_BLACK 0.25f             /* a Pokemon before black */
#define SEE_WALL 0.67f              /* the picture's own part behind something upright */

/* A place the search measured: what it costs without its sight lines, its turn in the search's order. */
typedef struct {
    float x, z, base;
    float lost;                     /* (of a place looked at) what does not show there */
    float dz;                       /* the foe's distance (Spot.dz) */
    double a;
    int ix;
} SeenCand;

typedef struct {
    SeenCand *c;
    int n, cap;
} CandList;

static void cand_add(CandList *l, float x, float z, double a, float base, int ix)
{
    if (l->n == l->cap) {
        const int cap = l->cap > 0 ? 2 * l->cap : 256;
        SeenCand *c = (SeenCand *)realloc(l->c, (size_t)cap * sizeof *c);

        if (c == NULL) {
            return;                 /* (one place less to choose from) */
        }
        l->c = c;
        l->cap = cap;
    }
    l->c[l->n].x = x;
    l->c[l->n].z = z;
    l->c[l->n].a = a;
    l->c[l->n].base = base;
    l->c[l->n].lost = 0.0f;
    l->c[l->n].dz = g_bmap_foe_dz;
    l->c[l->n++].ix = ix;
}

static int cand_cmp(const void *a, const void *b)
{
    const SeenCand *p = (const SeenCand *)a, *q = (const SeenCand *)b;

    if (p->base != q->base) {
        return p->base < q->base ? -1 : 1;
    }
    return p->ix - q->ix;
}

static void foe_at(float dz);
/* The distances between the two that the second look tries, longest first, all below what the battle asks for.  The
 * views placed by hand go down to 9 (17 is the game's). */
static const float k_apart[] = { 11.0f, 10.0f, 9.0f };
#define N_APART ((int)(sizeof k_apart / sizeof *k_apart))
#define GAME_APART (PLACE_SZ - FOE_SZ_GAME)

/* What the foe's present distance costs, when it is nearer than the battle asks for. */
static float apart_cost(const BmapPlaceSpec *sp, int near)
{
    const float less = sp->foe_dz - g_bmap_foe_dz;

    return less <= 0.0f ? 0.0f : near ? SEE_NEAR_SHORT + SEE_NEAR_APART * less : SEE_START_SHORT + SEE_START_APART * less;
}

/* What place_score's sight lines and lenses added to its score, and the same of near_sum's (just measured). */
static float start_sight(void)
{
    return 15.0f * g_feat[10] + 6.0f * g_feat[11] + 30.0f * g_feat[12] + 20.0f * g_feat[13];
}

static float near_sight(void)
{
    return k_near_w[10] * g_feat[10] + k_near_w[12] * g_feat[12] + NEAR_SIDE * g_more[0] + NEAR_DOUBLE * g_more[1];
}

/* The place taken so far, as sight.c sees it. */
#define LOOK_BEST 2
#define LOOK_MOST 100               /* places looked at before the finer steps: the likeliest come first ... */
#define WIDER 4                     /* how many tiles further it looks when no place stands right */
#define LOOK_SHORT 30               /* ... and at each shorter distance */
typedef struct {
    BmapSight *g;
    int near;                       /* near_sum's costs, else place_score's */
    const BmapPlaceSpec *sp;
    float px, pz;                   /* where the turn and the way are counted from */
    double pa;
    float view;                     /* the least that hides, turns or moves the battle at its own distance (look_view) */
    float cost;
    float base, x, z;               /* of the place asked about */
    double a;
    float bad0, worst0, way0;       /* at the search's own choice: a place where more is lost is never taken, ... */
    BmapSeen was;                   /* ... what shows there, ... */
    BmapSeen seen;                  /* ... and at the place taken, ... */
    SeenCand top[LOOK_BEST];        /* ... the best ones (base: their whole cost), ... */
    int ntop;
    SeenCand first;                 /* ... the search's own choice, ... */
    int asked;                      /* ... the places looked at, ... */
    int wrong;                      /* ... what is wrong with the ground at the search's own choice (level.c), ... */
    clock_t t0;                     /* ... since when */
} Look;

static float seen_bad(const BmapSeen *s)
{
    return s->still + s->out + s->low + s->off + s->cover;
}

static float seen_cost(const Look *k, const BmapSeen *s)
{
    const float part = s->still + s->out + s->off + s->cover + SEE_LOW * s->low + SEE_BLACK * s->black + SEE_WALL * s->wall;

    return k->near ? SEE_NEAR * part + k_near_w[12] * (float)s->lens
                   : SEE_START * part + SEE_START_INTRO * s->intro + 30.0f * (float)s->lens + 20.0f * (float)s->intro_lens;
}

static const BmapSeen k_all_shows;  /* (nothing hidden) */

/* How many tiles from the player. */
static float look_way(const Look *k, float x, float z)
{
    return sqrtf((x - k->px) * (x - k->px) + (z - k->pz) * (z - k->pz)) / 16.0f;
}

/* What a place costs for what it hides, its turn and its way, and for the foe being nearer. */
static float look_view(const Look *k, float x, float z, double a, const BmapSeen *s)
{
    const double da = fabs(fmod(a - k->pa + 5.0 * PLACE_PI, 2.0 * PLACE_PI) - PLACE_PI) / (PLACE_PI / 4.0);
    const float way = look_way(k, x, z);

    return seen_cost(k, s) + apart_cost(k->sp, k->near) + (k->near ? SEE_NEAR_DIST * way + SEE_NEAR_TURN * (float)da : 0.8f * way + 0.6f * (float)da);
}

/* Never a place that shows less than the search's own choice: neither in all nor of the Pokemon that loses most.  And the
 * foe comes nearer only for the view's sake: what the walk grid alone likes better is no reason. */
static int look_worth(const BmapSeen *s, void *arg)
{
    const Look *k = (const Look *)arg;
    const int mends = k->wrong || (k->worst0 >= SEE_FAULT && s->worst <= k->worst0 - SEE_GAIN);

    return seen_bad(s) < k->bad0 && s->worst < k->worst0 && (mends || look_way(k, k->x, k->z) <= k->way0 - SEE_NEARER)
           && (k->sp->foe_dz <= g_bmap_foe_dz || look_view(k, k->x, k->z, k->a, s) < k->view)
           && k->base + seen_cost(k, s) < (k->ntop < LOOK_BEST ? PLACE_NONE : k->top[LOOK_BEST - 1].base);
}

/* Is a place that costs at least `least` out of the question? */
static int look_past(const Look *k, float least)
{
    return least >= (k->ntop < LOOK_BEST ? k->cost + SEE_NEAR_DIST : k->top[LOOK_BEST - 1].base);
}

/* Looks at a place that costs `base` without what it hides.  1: the best so far, now in `best`. */
static int look_at(Look *k, float x, float z, double a, float base, Spot *best)
{
    SeenCand c;
    BmapSeen s;
    int i;

    if (look_past(k, base) || bmap_level_bad(x, z, a)) {
        return 0;
    }
    k->base = base;
    k->x = x;
    k->z = z;
    k->a = a;
    k->asked++;
    if (!bmap_sight_at(k->g, x, z, a, look_worth, k, &s) || !look_worth(&s, k)) {
        return 0;
    }
    c.x = x;
    c.z = z;
    c.a = a;
    c.base = base + seen_cost(k, &s);
    c.lost = seen_bad(&s);
    c.dz = g_bmap_foe_dz;
    c.ix = 0;
    i = k->ntop < LOOK_BEST ? k->ntop++ : LOOK_BEST - 1;
    for (; i > 0 && k->top[i - 1].base > c.base; i--) {
        k->top[i] = k->top[i - 1];
    }
    k->top[i] = c;
    if (c.base >= k->cost) {
        return 0;
    }
    k->seen = s;
    k->cost = c.base;
    k->view = k->sp->foe_dz <= g_bmap_foe_dz ? look_view(k, x, z, a, &s) : k->view;
    best->x = x;
    best->z = z;
    best->a = a;
    best->dz = g_bmap_foe_dz;
    best->cost = k->cost;
    return 1;
}

static void look_end(Look *k)
{
    bmap_sight_close(k->g);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        const BmapSeen *w = &k->was, *n = &k->seen;

        fprintf(stderr, "bmap: second look: lost %.2f, now %.2f, %d places in %.0f ms\n", (double)seen_bad(&k->was), (double)seen_bad(n),
                k->asked, 1000.0 * (double)(clock() - k->t0) / CLOCKS_PER_SEC);
        fprintf(stderr, "bmap: second look: hidden %.2f %.2f, past the edge %.2f %.2f, no floor %.2f %.2f, panel %.2f %.2f, own %.2f %.2f, feet %d\n",
                (double)w->still, (double)n->still, (double)w->out, (double)n->out, (double)w->off, (double)n->off, (double)w->low,
                (double)n->low, (double)w->cover, (double)n->cover, k->wrong);
    }
}

/* Begins the second look at the place `best`, which costs `base` without its sight lines.  0: every Pokemon shows
 * there (the search's choice stays), or no memory. */
static int look_begin(Look *k, const BmapScene *s, const BmapPlaceSpec *sp, const unsigned char *grass, float scale, float reach,
                      const Spot *best, float base, int near, float px, float pz, double pa)
{
    float most;

    memset(k, 0, sizeof *k);
    k->t0 = clock();
    k->near = near;
    bmap_level_flat(1, 1e9f);
    k->wrong = bmap_level_wrong(best->x, best->z, best->a, &most);
    bmap_level_flat(1, (k->wrong & (FEET_HEIGHT | FEET_WATER)) != 0 ? 0.0f : most);
    k->g = bmap_sight_open(s, sp, grass, scale, sp->px, sp->pz, reach + (k->wrong ? 16.0f * WIDER : 0.0f));
    if (k->g == NULL) {
        return 0;
    }
    if (!bmap_sight_at(k->g, best->x, best->z, best->a, NULL, NULL, &k->seen)) {
        memset(&k->seen, 0, sizeof k->seen);
    }
    k->was = k->seen;
    k->bad0 = seen_bad(&k->seen);
    k->worst0 = k->seen.worst;
    if (k->wrong == 0 || (k->wrong == FEET_SLOPE && k->bad0 >= SEE_ENOUGH)) {     /* (what hides the battle comes before a slope) */
        bmap_level_flat(0, 0.0f);
        k->wrong = 0;
    }
    if (!k->wrong && k->bad0 < SEE_ENOUGH) {
        look_end(k);
        return 0;
    }
    k->cost = base + seen_cost(k, &k->seen);
    k->sp = sp;
    k->px = near ? sp->px : px;
    k->pz = near ? sp->pz : pz;
    k->pa = near ? (double)(sp->facing & 0xFFFFu) * 2.0 * PLACE_PI / 65536.0 : pa;
    k->view = look_view(k, best->x, best->z, best->a, &k->seen);
    k->first.x = best->x;
    k->first.z = best->z;
    k->first.a = best->a;
    k->first.base = k->cost;
    k->first.lost = k->bad0;
    k->first.dz = g_bmap_foe_dz;
    k->way0 = look_way(k, best->x, best->z);
    if (k->wrong == FEET_SLOPE) {   /* (another place no farther than SEE_SLOPE costs, where nearly all shows too; else the choice stays) */
        k->cost += SEE_SLOPE;
        k->first.base = k->cost;
        k->bad0 = SEE_ENOUGH;
        k->worst0 = place_maxf(k->worst0, SEE_ENOUGH);
        k->first.lost = k->bad0;
        k->way0 = k->view = PLACE_NONE;
    } else if (k->wrong) {          /* (whatever stands right is better, but for a fault the search's choice has not) */
        k->cost = k->first.base = k->first.lost = k->bad0 = k->way0 = k->view = PLACE_NONE;
        k->worst0 = place_maxf(k->worst0, SEE_FAULT);
    }
    return 1;
}

/* The steps between: a tile and 15 degrees are too coarse in a corridor, where a quarter of a tile decides whether a
 * wall is in the way.  From each of the best places by steps to whatever costs less, as long as more shows for it
 * (SEE_STEP): what the place costs apart from that is measured by whole tiles. */
typedef float (*LookCost)(const void *arg, float x, float z, double a);
static void look_fine(Look *k, LookCost cost, const void *arg, Spot *best)
{
    static const float step[8][3] = { { 4.0f, 0.0f, 0.0f }, { -4.0f, 0.0f, 0.0f }, { 0.0f, 4.0f, 0.0f }, { 0.0f, -4.0f, 0.0f },
                                      { 8.0f, 0.0f, 0.0f }, { -8.0f, 0.0f, 0.0f }, { 0.0f, 8.0f, 0.0f }, { 0.0f, -8.0f, 0.0f } };
    SeenCand from[LOOK_BEST];
    const int n = k->ntop > 0 ? k->ntop : 1;
    int i, j, go;

    memcpy(from, k->top, sizeof from);
    if (k->ntop == 0) {
        from[0] = k->first;         /* (no whole tile is better: beside the search's choice) */
    }
    for (i = 0; i < n; i++) {
        float x = from[i].x, z = from[i].z, at = from[i].base, lost = from[i].lost;
        double a = from[i].a;

        foe_at(from[i].dz);
        for (go = 0; go < 3 && lost >= SEE_STEP; go++) {
            float nx = x, nz = z, nat = at, nlost = lost;
            double na = a;

            for (j = 0; j < 12; j++) {
                const float cx = x + (j < 8 ? step[j][0] : 0.0f), cz = z + (j < 8 ? step[j][1] : 0.0f);
                const double ca = a + (j < 8 ? 0.0 : (double)((j & 1) ? -1 : 1) * (j < 10 ? 1.0 : 2.0) * PLACE_PI / 36.0);
                const float base = cost(arg, cx, cz, ca);
                BmapSeen s;

                k->base = base;
                k->x = cx;
                k->z = cz;
                k->a = ca;
                if (base >= nat || bmap_level_bad(cx, cz, ca)) {
                    continue;
                }
                k->asked++;
                k->ntop = 0;        /* (look_worth: whatever is no worse than the search's choice) */
                if (bmap_sight_at(k->g, cx, cz, ca, look_worth, k, &s) && look_worth(&s, k) && seen_bad(&s) <= lost - SEE_STEP
                    && base + seen_cost(k, &s) < nat) {
                    nat = base + seen_cost(k, &s);
                    nlost = seen_bad(&s);
                    nx = cx;
                    nz = cz;
                    na = ca;
                    if (nat < k->cost) {
                        k->cost = nat;
                        k->seen = s;
                        best->x = cx;
                        best->z = cz;
                        best->a = ca;
                        best->dz = g_bmap_foe_dz;
                        best->cost = nat;
                    }
                }
            }
            if (nat >= at) {
                break;
            }
            x = nx;
            z = nz;
            a = na;
            at = nat;
            lost = nlost;
        }
    }
}

static int sight_on(const BmapPlaceSpec *sp)
{
    return sp->sight && sp->reach >= 0 && getenv("BMAP_SIGHT_OFF") == NULL;    /* (research: the search alone) */
}

/* Does the area of the spec hold a tile where wild Pokemon appear?  (Water has none: its rectangle alone counts.) */
static int area_wild(const Search *q)
{
    const float *area = q->sp->area;
    float x, z;

    for (z = area[1] + 8.0f; z < area[3]; z += 16.0f) {
        for (x = area[0] + 8.0f; x < area[2]; x += 16.0f) {
            if (bmap_tile_encounter(q->s, x, z) != 0) {
                return 1;
            }
        }
    }
    return 0;
}

/* The battle by the start.  Every tile within `reach` of it, the facing and
 * up to `turn` 45-degree steps either side of it (the foe is where the
 * player looks, never beside or behind them).  The world keeps one scale
 * everywhere: a room is not shown larger, so the floor around the battle
 * stays in view.  The lowest place_score wins; distance and turning each
 * cost a little, so the start wins whenever it is as good.  With reach < 0
 * the start and facing are used as given.  When no tile within reach can
 * hold the battle (the start in a tree or on a wall, a trainer's row turned
 * round to look away from the field camera), the reach grows a tile at a
 * time, up to 6 more, until one can: the battle was left standing in the
 * tree.  Where even that finds none (ground the game's tiles close off in
 * this season: Dragonspiral Tower's garden outside winter), the closed tiles
 * within the row's own reach are scored as the open ones are. */
static float start_cost(const void *arg, float x, float z, double a)
{
    const Search *q = (const Search *)arg;
    const BmapPlaceSpec *sp = q->sp;
    const float dx = (x - q->px) / 16.0f, dz = (z - q->pz) / 16.0f;
    const double da = fabs(fmod(a - q->a + 5.0 * PLACE_PI, 2.0 * PLACE_PI) - PLACE_PI);
    float sc;

    if ((q->no_back && cos(a) < BACK_COS) || da > (double)q->turn * PLACE_PI / 4.0 + 1e-3 || bmap_tile(q->s, x, z) == BMAP_TILE_BLOCKED
        || (sp->has_rect && (x < sp->x0 || x > sp->x1 || z < sp->z0 || z > sp->z1))) {
        return PLACE_NONE;
    }
    sc = place_score(q->s, q->grass, x, z, a, q->k, q->gp, q->home);
    return sc - start_sight() + apart_cost(sp, 0) + 0.8f * sqrtf(dx * dx + dz * dz) + 0.6f * (float)(da / (PLACE_PI / 4.0));
}

/* The second look over the places of the list. */
static void start_look(Look *k, const Search *q, CandList *list, Spot *best)
{
    const BmapPlaceSpec *sp = q->sp;
    int n, d, most = k->asked + LOOK_MOST;

    foe_at(sp->foe_dz);
    qsort(list->c, (size_t)list->n, sizeof *list->c, cand_cmp);
    for (n = 0; n < list->n && k->asked < most && list->c[n].base < 1e29f && !look_past(k, list->c[n].base); n++) {
        (void)look_at(k, list->c[n].x, list->c[n].z, list->c[n].a, list->c[n].base, best);
    }
    look_fine(k, start_cost, q, best);
    for (d = 0; d < N_APART; d++) {     /* the same places with the foe nearer */
        most = k->asked + LOOK_SHORT;
        if (k_apart[d] - GAME_APART > sp->foe_dz - 0.25f) {
            continue;
        }
        foe_at(k_apart[d] - GAME_APART);
        g_grid_only = 1;
        for (n = 0; n < list->n; n++) {
            SeenCand *t = &list->c[n];

            t->base = look_view(k, t->x, t->z, t->a, &k_all_shows) < k->view && !(k->wrong && bmap_level_bad(t->x, t->z, t->a))
                          ? start_cost(q, t->x, t->z, t->a) : PLACE_NONE;
        }
        g_grid_only = 0;
        qsort(list->c, (size_t)list->n, sizeof *list->c, cand_cmp);
        for (n = 0; n < list->n && k->asked < most && list->c[n].base < 1e29f && !look_past(k, list->c[n].base); n++) {
            const SeenCand *t = &list->c[n];

            (void)look_at(k, t->x, t->z, t->a, start_cost(q, t->x, t->z, t->a), best);
        }
    }
    if (best->dz < sp->foe_dz) {
        look_fine(k, start_cost, q, best);
    }
}

/* All the places up to `reach` tiles from the start, for a second look that found none (Look.wrong). */
static void start_all(const Search *q, int reach, CandList *list)
{
    int dx, dz, n;

    list->n = 0;
    foe_at(q->sp->foe_dz);
    for (dz = -reach; dz <= reach; dz++) {
        for (dx = -reach; dx <= reach; dx++) {
            for (n = -q->turn; dx * dx + dz * dz <= reach * reach + reach && n <= q->turn; n++) {
                const float x = q->px + (float)dx * 16.0f, z = q->pz + (float)dz * 16.0f;
                const double a = q->a + (double)n * PLACE_PI / 4.0;
                const float base = start_cost(q, x, z, a);

                if (base < 1e29f) {
                    cand_add(list, x, z, a, base, list->n);
                }
            }
        }
    }
}

static Spot search_start(const Search *q)
{
    const BmapPlaceSpec *sp = q->sp;
    const int reach0 = sp->reach;
    Spot best = { q->px, q->pz, q->a, PLACE_NONE, sp->foe_dz };
    const int sight = sight_on(sp) && !(sp->has_area && sp->by_player);     /* (else search_near has its own) */
    CandList list = { NULL, 0, 0 };
    float best_base = 0.0f, far = 0.0f;
    int closed, reach, dx, dz, n;

    if (reach0 < 0) {
        best.cost = place_score(q->s, q->grass, q->px, q->pz, q->a, q->k, q->gp, q->home);
    }
    for (closed = 0; closed < 2 && best.cost > 1e29f; closed++)
    for (reach = reach0; reach >= 0 && reach <= reach0 + (closed ? 0 : 6) && best.cost > 1e29f; reach++)
    for (dz = -reach; dz <= reach; dz++) {
        for (dx = -reach; dx <= reach; dx++) {
            const float dist = sqrtf((float)(dx * dx + dz * dz));

            if (dist > (float)reach + 0.5f) {
                continue;
            }
            for (n = 0; n <= 2 * q->turn && n < 8; n++) {
                const double an = q->a + (double)((n + 1) / 2) * ((n & 1) ? 1.0 : -1.0) * PLACE_PI / 4.0;
                const float cx = q->px + (float)dx * 16.0f, cz = q->pz + (float)dz * 16.0f;
                float sc;

                if (q->no_back && cos(an) < BACK_COS) {
                    continue;           /* a turn toward the field camera */
                }
                if (!closed && bmap_tile(q->s, cx, cz) == BMAP_TILE_BLOCKED) {
                    continue;           /* never on a wall or a table */
                }
                if (sp->has_rect && (cx < sp->x0 || cx > sp->x1 || cz < sp->z0 || cz > sp->z1)) {
                    continue;
                }
                sc = place_score(q->s, q->grass, cx, cz, an, q->k, q->gp, q->home)
                     + 0.8f * dist + 0.6f * (float)((n + 1) / 2);
                if (sight) {
                    cand_add(&list, cx, cz, an, sc - start_sight(), list.n);
                    far = place_maxf(far, place_maxf(fabsf(cx - sp->px), fabsf(cz - sp->pz)));
                }
                if (sc < best.cost) {
                    best_base = sc - start_sight();
                    best.x = cx;
                    best.z = cz;
                    best.a = an;
                    best.cost = sc;
                }
            }
        }
    }
    if (sight && best.cost < 1e29f) {
        Look k;

        if (look_begin(&k, q->s, sp, q->grass, q->k, far, &best, best_base, 0, q->px, q->pz, q->a)) {
            start_look(&k, q, &list, &best);
            if (k.cost > 1e29f) {       /* nowhere there: on a slope then */
                bmap_level_flat(0, 0.0f);
                start_look(&k, q, &list, &best);
            }
            if (k.cost > 1e29f) {       /* nowhere there: to the sides too, and further */
                Search w = *q;

                w.turn = q->turn > 2 ? q->turn : 2;
                start_all(&w, reach0 + WIDER, &list);
                start_look(&k, &w, &list, &best);
            }
            look_end(&k);
        }
    }
    free(list.c);
    return best;
}

/* Research (BMAP_NEAR_DUMP): every candidate's measurements, the player's own spot and facing first. */
static void near_dump_begin(const Search *q, int wild, const float w[2])
{
    if (getenv("BMAP_NEAR_DUMP") == NULL) {
        return;
    }
    if (g_near_dump == NULL) {
        g_near_dump = fopen(getenv("BMAP_NEAR_DUMP"), "w");
    }
    g_near_case++;
    if (g_near_dump != NULL) {
        fprintf(g_near_dump, "# case %d\n", g_near_case);
        (void)near_sum(q->s, q->grass, q->sp, wild, q->sp->px, q->sp->pz,
                       (double)(q->sp->facing & 0xFFFFu) * 2.0 * PLACE_PI / 65536.0, q->k, q->gp, q->home, w);
    }
}

/* A wild area nobody placed or checked.  The battle stays by the player and looks the player's way,
 * as the views placed by hand do (the game picks the hand-placed view nearest the player's place and
 * facing).  Every open tile within NEAR_TILES of the player is tried with each of the eight compass
 * facings; the lowest sum wins (near_sum):
 *   - the place's own cost, with the weights fitted to the views placed by hand (k_near_w: level
 *     ground between the two, open ground between and ahead, a clear command camera, both on the
 *     area's own tiles);
 *   - NEAR_DIST a tile from the player;
 *   - NEAR_TURN for each 45 degrees between the battle's facing and the player's (so the battle
 *     turns only where the player's own way is walled in or hidden);
 *   - NEAR_DIAG for a diagonal facing.
 * Then the fine pass: that facing turned by up to 20 degrees either way in steps of 5, each step
 * costing NEAR_NUDGE, so the facing leaves the compass only where that clears the picture.
 * (Before, every spot of the area's whole rectangle and 6 tiles round it was tried and the lowest
 * score won wherever the player stood and looked: a route's battle showed a place 10 or 30 tiles
 * away, turned another way, and always the same one.)
 * Every facing is tried, the one toward the field camera too (no_back is for the search of a
 * trainer's row): the views placed by hand face south 27% of the time, where the player does. */
typedef struct {
    const Search *q;
    int wild;
} NearLook;

/* What a place costs in the second look without what it hides. */
static float near_cost(const void *arg, float x, float z, double a)
{
    static const float w[2] = { SEE_NEAR_DIST, SEE_NEAR_TURN };
    const NearLook *l = (const NearLook *)arg;
    const Search *q = l->q;
    float sc;

    if (bmap_tile(q->s, x, z) == BMAP_TILE_BLOCKED) {
        return PLACE_NONE;
    }
    sc = near_sum(q->s, q->grass, q->sp, l->wild, x, z, a, q->k, q->gp, q->home, w);
    return sc - near_sight() + apart_cost(q->sp, 1);
}

/* The second look round the player: every place up to `tiles` away again, every 15 degrees, those that cost least on the
 * walk grid first; then with the foe nearer. */
static void near_look(Look *k, const NearLook *l, int tiles, Spot *best)
{
    const BmapPlaceSpec *sp = l->q->sp;
    const double a_player = (double)(sp->facing & 0xFFFFu) * 2.0 * PLACE_PI / 65536.0;
    CandList list = { NULL, 0, 0 };
    int i, d, n, dx, dz;

    foe_at(sp->foe_dz);
    for (d = -1; d < N_APART; d++) {
        const int most = k->asked + (d < 0 ? LOOK_MOST : LOOK_SHORT);

        if (d == 0) {
            look_fine(k, near_cost, l, best);
        }
        if (d >= 0) {
            if (k_apart[d] - GAME_APART > sp->foe_dz - 0.25f) {
                continue;
            }
            foe_at(k_apart[d] - GAME_APART);
        }
        list.n = 0;
        for (dz = -tiles; dz <= tiles; dz++) {
            for (dx = -tiles; dx <= tiles; dx++) {
                const float x = sp->px + (float)dx * 16.0f, z = sp->pz + (float)dz * 16.0f, dist = sqrtf((float)(dx * dx + dz * dz));

                for (n = -11; dist <= (float)tiles + 0.5f && bmap_tile(l->q->s, x, z) != BMAP_TILE_BLOCKED && n <= 12; n++) {
                    const double an = a_player + (double)n * PLACE_PI / 12.0;

                    if ((d < 0 || look_view(k, x, z, an, &k_all_shows) < k->view)
                        && !look_past(k, SEE_NEAR_DIST * dist + SEE_NEAR_TURN * (float)abs(n) / 3.0f + apart_cost(sp, 1))
                        && !(k->wrong && bmap_level_bad(x, z, an))) {
                        g_grid_only = 1;
                        cand_add(&list, x, z, an, near_cost(l, x, z, an), list.n);
                        g_grid_only = 0;
                    }
                }
            }
        }
        qsort(list.c, (size_t)list.n, sizeof *list.c, cand_cmp);
        for (i = 0; i < list.n && k->asked < most && !look_past(k, list.c[i].base); i++) {
            const SeenCand *t = &list.c[i];

            (void)look_at(k, t->x, t->z, t->a, near_cost(l, t->x, t->z, t->a), best);
        }
    }
    if (best->dz < sp->foe_dz) {
        look_fine(k, near_cost, l, best);
    }
    free(list.c);
}

static void search_near(const Search *q, Spot *best)
{
    const BmapPlaceSpec *sp = q->sp;
    const double a_player = (double)(sp->facing & 0xFFFFu) * 2.0 * PLACE_PI / 65536.0;
    const int wild = area_wild(q);
    int near_tiles = NEAR_TILES, found = 0, side, dx, dz, n, nc = 0, c, best_ix = -1;
    float w_diag = NEAR_DIAG, w_nudge = NEAR_NUDGE, diag;
    float w[2] = { NEAR_DIST, NEAR_TURN };
    Spot spot = { sp->px, sp->pz, q->a, PLACE_NONE, sp->foe_dz };
    const char *e = getenv("BMAP_NEAR");    /* (research: tiles,per tile,per turn,diagonal,nudge) */
    NearCand *cand;
    double a_compass;
    FILE *dump;

    if (e != NULL) {
        (void)sscanf(e, "%d,%f,%f,%f,%f", &near_tiles, &w[0], &w[1], &w_diag, &w_nudge);
    }
    near_dump_begin(q, wild, w);

    /* The candidates in order of what their distance and turn alone cost (near_cand): a place's own
     * cost is never below 0, so once that alone is more than the best sum found, no later candidate
     * can win, and the rest are not measured.  The result is the one trying every candidate gives: an
     * equal sum goes to the candidate first in the plain order (rows of z, then x, then facing).
     * A research dump measures every one. */
    side = 2 * near_tiles + 1;
    cand = (NearCand *)malloc((size_t)side * (size_t)side * 8u * sizeof(NearCand));
    for (dz = -near_tiles; cand != NULL && dz <= near_tiles; dz++) {
        for (dx = -near_tiles; dx <= near_tiles; dx++) {
            float x, z, dist;

            if (sqrtf((float)(dx * dx + dz * dz)) > (float)near_tiles + 0.5f) {
                continue;
            }
            x = sp->px + (float)dx * 16.0f;
            z = sp->pz + (float)dz * 16.0f;
            if (bmap_tile(q->s, x, z) == BMAP_TILE_BLOCKED) {
                continue;
            }
            dist = sqrtf((x - sp->px) * (x - sp->px) + (z - sp->pz) * (z - sp->pz)) / 16.0f;
            for (n = 0; n < 8; n++) {
                const double an = (double)n * PLACE_PI / 4.0;
                const double da = fabs(fmod(an - a_player + 5.0 * PLACE_PI, 2.0 * PLACE_PI) - PLACE_PI);

                cand[nc].x = x;
                cand[nc].z = z;
                cand[nc].n = n;
                cand[nc].ix = nc;
                cand[nc].lb = w[0] * dist + w[1] * (float)(da / (PLACE_PI / 4.0)) + ((n & 1) ? w_diag : 0.0f);
                nc++;
            }
        }
    }
    if (cand != NULL && g_near_dump == NULL) {
        qsort(cand, (size_t)nc, sizeof *cand, near_cand_cmp);
    }
    for (c = 0; c < nc; c++) {
        const double an = (double)cand[c].n * PLACE_PI / 4.0;
        float sc;

        if (g_near_dump == NULL && best_ix >= 0 && cand[c].lb > spot.cost + 1e-3f + 1e-6f * spot.cost) {
            break;          /* (a margin for the sum's rounding: never a candidate that could win) */
        }
        if (g_near_dump == NULL && best_ix >= 0) {
            g_grid_only = 1;
            sc = near_sum(q->s, q->grass, sp, wild, cand[c].x, cand[c].z, an, q->k, q->gp, q->home, w)
                 + ((cand[c].n & 1) ? w_diag : 0.0f);
            g_grid_only = 0;
            if (sc > spot.cost + 1e-3f + 1e-6f * spot.cost) {
                continue;
            }
        }
        sc = near_sum(q->s, q->grass, sp, wild, cand[c].x, cand[c].z, an, q->k, q->gp, q->home, w)
             + ((cand[c].n & 1) ? w_diag : 0.0f);
        if (sc < spot.cost || (sc == spot.cost && best_ix >= 0 && cand[c].ix < best_ix)) {
            spot.cost = sc;
            spot.x = cand[c].x;
            spot.z = cand[c].z;
            spot.a = an;
            best_ix = cand[c].ix;
            found = 1 + (cand[c].n & 1);
        }
    }
    if (!found) {
        free(cand);
        return;
    }

    /* the fine pass */
    a_compass = spot.a;
    diag = found == 2 ? w_diag : 0.0f;
    for (n = -4; n <= 4; n++) {
        const double an = a_compass + (double)n * PLACE_PI / 36.0;
        float sc;

        if (n == 0) {
            continue;
        }
        sc = near_sum(q->s, q->grass, sp, wild, spot.x, spot.z, an, q->k, q->gp, q->home, w) + diag + w_nudge * (float)abs(n);
        if (sc < spot.cost) {
            spot.cost = sc;
            spot.a = an;
        }
    }
    free(cand);
    if (sight_on(sp)) {
        const NearLook l = { q, wild };
        Look k;

        if (look_begin(&k, q->s, sp, q->grass, q->k, (float)near_tiles * 16.0f, &spot, near_cost(&l, spot.x, spot.z, spot.a), 1, 0.0f, 0.0f, 0.0)) {
            near_look(&k, &l, near_tiles, &spot);
            if (k.cost > 1e29f) {       /* nowhere there: on a slope then */
                bmap_level_flat(0, 0.0f);
                near_look(&k, &l, near_tiles, &spot);
            }
            if (k.cost > 1e29f) {       /* nowhere there: further */
                near_look(&k, &l, near_tiles + WIDER, &spot);
            }
            look_end(&k);
        }
    }
    foe_at(spot.dz);
    *best = spot;
    /* (for bmap_place_near_measured: the place taken, measured once more, out of the dump) */
    dump = g_near_dump;
    g_near_dump = NULL;
    (void)near_sum(q->s, q->grass, sp, wild, spot.x, spot.z, spot.a, q->k, q->gp, q->home, w);
    g_near_dump = dump;
    memcpy(g_near_took, g_feat, sizeof g_feat);
    memcpy(g_near_took + N_FEAT, g_near_m, sizeof g_near_m);
    g_near_took_n = N_FEAT + N_NEAR_M;
}

/* A wild area checked with the search before search_near, which it keeps: both Pokemon in it, wherever in it (any
 * spot of the area and a few tiles round, any of the eight angles); the most of the battle in it first (a patch too
 * small for both keeps one), then the usual score.  In it: inside its rectangle, on its wild tiles (water: the
 * rectangle alone).  `best` keeps the start's cost: the log's. */
static void search_area(const Search *q, Spot *best)
{
    const float *area = q->sp->area;
    const int wild = area_wild(q);
    const int step = (area[2] - area[0]) * (area[3] - area[1]) > 400.0f * 256.0f ? 32 : 16;
    Spot in_area = { q->px, q->pz, q->a, PLACE_NONE, q->sp->foe_dz };
    int best_n = -1, n;
    float x, z;

    for (z = area[1] - 96.0f + 8.0f; z < area[3] + 96.0f; z += (float)step) {
        for (x = area[0] - 96.0f + 8.0f; x < area[2] + 96.0f; x += (float)step) {
            if (bmap_tile(q->s, x, z) == BMAP_TILE_BLOCKED) {
                continue;
            }
            for (n = 0; n < 8; n++) {
                const double an = (double)n * PLACE_PI / 4.0;
                const float ca = (float)cos(an), sa = (float)sin(an);
                float ox, oz, fx, fz, sc;
                int in = 0;

                if (q->no_back && cos(an) < BACK_COS) {
                    continue;       /* toward the field camera */
                }
                if (q->free_angle && getenv("BMAP_FORCE_FACING") != NULL && cos(an - q->a) < 0.99) {
                    continue;       /* research: the forced facing alone */
                }
                to_map(0.5f, PLACE_SZ, x, z, ca, sa, q->k, &ox, &oz);
                to_map(FOE_SX, FOE_SZ, x, z, ca, sa, q->k, &fx, &fz);
                in += ox >= area[0] && ox <= area[2] && oz >= area[1] && oz <= area[3]
                      && (!wild || bmap_tile_encounter(q->s, ox, oz));
                in += fx >= area[0] && fx <= area[2] && fz >= area[1] && fz <= area[3]
                      && (!wild || bmap_tile_encounter(q->s, fx, fz));
                if (in < best_n) {
                    continue;
                }
                sc = place_score(q->s, q->grass, x, z, an, q->k, q->gp, q->home);
                if (in > best_n || sc < in_area.cost) {
                    best_n = in;
                    in_area.cost = sc;
                    in_area.x = x;
                    in_area.z = z;
                    in_area.a = an;
                }
            }
        }
    }
    if (best_n > 0) {
        best->x = in_area.x;
        best->z = in_area.z;
        best->a = in_area.a;
    }
}

/* Research (BMAP_SIGHT_DUMP=TILES[f], BMAP_SIGHT_AT="X Z DEG;..."): what the search says a place costs without its sight
 * lines, its distance or its turn, and what the second look sees there: every open tile that near the start with each of
 * 24 facings (f: every half tile, 72 facings), or the places given. */
static void sight_say(const Search *q, BmapSight *g, int near, int wild, float x, float z, double deg)
{
    const BmapPlaceSpec *sp = q->sp;
    const float w[2] = { 0.0f, 0.0f };
    const double an = deg * PLACE_PI / 180.0, face = (double)(sp->facing & 0xFFFFu) * 360.0 / 65536.0;
    const float sc = near ? near_sum(q->s, q->grass, sp, wild, x, z, an, q->k, q->gp, q->home, w)
                          : place_score(q->s, q->grass, x, z, an, q->k, q->gp, q->home);
    BmapSeen s;
    int i;

    if (!bmap_sight_at(g, x, z, an, NULL, NULL, &s)) {
        return;
    }
    fprintf(stderr, "seen %.0f %.0f %.0f moved %.2f turned %.0f base %.1f own %.3f foe %.3f off %.3f out %.3f low %.3f worst %.3f black %.3f wall %.3f lens %d intro %.2f step %.2f feet %d lines %.1f parts",
            (double)x, (double)z, fmod(deg + 720.0, 360.0), sqrt((double)((x - sp->px) * (x - sp->px) + (z - sp->pz) * (z - sp->pz))) / 16.0,
            fabs(fmod(deg - face + 900.0, 360.0) - 180.0), (double)(sc - (near ? near_sight() : start_sight())), (double)s.own,
            (double)(s.still - s.own), (double)s.off, (double)s.out, (double)s.low, (double)s.worst, (double)s.black, (double)s.wall, s.lens, (double)s.intro, (double)g_feat[0], bmap_level_wrong(x, z, an, NULL),
            (double)(near ? near_sight() : start_sight()));
    for (i = 0; near && i < N_FEAT; i++) {
        fprintf(stderr, "%c%.1f", i ? ',' : ' ', (double)(k_near_w[i] * g_feat[i]));
    }
    for (i = 2; near && i < N_NEAR_M; i++) {
        fprintf(stderr, ",%.1f", (double)g_near_m[i]);
    }
    fputc('\n', stderr);
}

static void sight_dump(const Search *q)
{
    const BmapPlaceSpec *sp = q->sp;
    const char *e = getenv("BMAP_SIGHT_DUMP"), *at = getenv("BMAP_SIGHT_AT");
    const double face = (double)(sp->facing & 0xFFFFu) * 360.0 / 65536.0;
    const int fine = e != NULL && strchr(e, 'f') != NULL, turns = fine ? 72 : 24;
    const float each = fine ? 8.0f : 16.0f;
    const int r = (e != NULL ? atoi(e) : 0) * (fine ? 2 : 1), near = sp->has_area && sp->by_player, wild = near && area_wild(q);
    BmapSight *g;
    int dx, dz, n;

    if ((r <= 0 && at == NULL) || !sp->sight) {
        return;
    }
    g = bmap_sight_open(q->s, sp, q->grass, q->k, sp->px, sp->pz, at != NULL ? 160.0f : (float)r * each);
    while (g != NULL && at != NULL) {
        float x, z, deg;

        if (sscanf(at, "%f %f %f", &x, &z, &deg) == 3) {
            sight_say(q, g, near, wild, x, z, deg);
        }
        at = strchr(at, ';') != NULL ? strchr(at, ';') + 1 : NULL;
    }
    for (dz = -r; g != NULL && dz <= r; dz++) {
        for (dx = -r; dx <= r; dx++) {
            const float x = sp->px + (float)dx * each, z = sp->pz + (float)dz * each;

            for (n = 0; r > 0 && dx * dx + dz * dz <= r * r + r && bmap_tile(q->s, x, z) != BMAP_TILE_BLOCKED && n < turns; n++) {
                sight_say(q, g, near, wild, x, z, face + 360.0 / turns * (double)n);
            }
        }
    }
    bmap_sight_close(g);
}

/* The foe `dz` further back than the game has it, where the scores read it. */
static void foe_at(float dz)
{
    int i;

    g_bmap_foe_dz = dz;
    g_bmap_foe_z = FOE_SZ_GAME - dz;
    for (i = 3; i < N_SIGHT; i++) {
        k_sight[i][2] = g_bmap_foe_z;
    }
}

/* The cameras' and the foe's places of this spec, where the scores read them (k_eyes, k_sight). */
void bmap_set_eyes(const BmapPlaceSpec *sp)
{
    foe_at(sp->foe_dz);
    g_bmap_place_doubles = sp->doubles;
    /* the intro camera as this place turns, raises and zooms it */
    memcpy(k_eyes[1][0], k_bmap_intro_eye, sizeof k_bmap_intro_eye);
    memcpy(k_eyes[1][1], k_bmap_intro_target, sizeof k_bmap_intro_target);
    memcpy(k_eyes[0][0], k_bmap_cmd_eye, sizeof k_bmap_cmd_eye);
    memcpy(k_eyes[0][1], k_bmap_cmd_target, sizeof k_bmap_cmd_target);
    bmap_camera_view(k_eyes[0][0], k_eyes[0][1], &sp->cam, 1.0f);
    bmap_camera_intro(k_eyes[1][0], k_eyes[1][1], &sp->intro);
}

/* Where the battle of the spec stands on the prepared scene, and the start it was looked for from. */
Spot bmap_find_spot(BmapScene *s, const BmapPlaceSpec *sp, float k, float start[2])
{
    const clock_t t0 = clock();
    Search q;
    Spot best;

    memset(&q, 0, sizeof q);
    q.s = s;
    q.grass = s->prep;
    q.sp = sp;
    q.px = sp->px;
    q.pz = sp->pz;
    q.a = (double)(sp->facing & 0xFFFFu) * 2.0 * PLACE_PI / 65536.0;
    q.k = k;
    /* research (BMAP_FREE_ANGLE=1): the facing exactly as given, with the
     * search for a clear spot still on: no turn, no turning round */
    q.free_angle = getenv("BMAP_FREE_ANGLE") != NULL;
    q.no_back = sp->no_back && !q.free_angle;
    q.turn = q.free_angle ? 0 : sp->turn;
    if (q.free_angle && getenv("BMAP_FORCE_FACING") != NULL) {
        /* ... and that facing, whatever the row says (a trainer's row looks at the trainer) */
        q.a = (double)((unsigned)atoi(getenv("BMAP_FORCE_FACING")) & 0xFFFFu) * 2.0 * PLACE_PI / 65536.0;
    }
    if (sp->has_rect) {                 /* the start inside the rectangle */
        q.px = place_minf(place_maxf(q.px, sp->x0), sp->x1);
        q.pz = place_minf(place_maxf(q.pz, sp->z0), sp->z1);
    }
    if (q.no_back && sp->reach >= 0 && cos(q.a) < BACK_COS) {
        /* the battle would look toward the field camera: the same line from
         * its other end, the own Pokemon where the foe would stand */
        float fx, fz;

        to_map(FOE_SX, FOE_SZ, q.px, q.pz, (float)cos(q.a), (float)sin(q.a), k, &fx, &fz);
        q.px = fx;
        q.pz = fz;
        q.a += PLACE_PI;
    }
    q.gp = bmap_ground_y(s, q.px, q.pz);
    q.home = bmap_tile(s, q.px, q.pz);
    g_near_took_n = 0;
    rise_begin(s, q.grass);
    bmap_level_begin(s, sp, k);
    sight_dump(&q);

    best = search_start(&q);
    if (sp->has_area && sp->by_player && getenv("BMAP_NEAR_OFF") == NULL) {     /* (research: the search before) */
        search_near(&q, &best);
    } else if (sp->has_area) {
        search_area(&q, &best);
    }
    foe_at(best.dz);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        float most = 0.0f;
        int wrong;

        bmap_level_flat(1, 1e9f);
        wrong = bmap_level_wrong(best.x, best.z, best.a, &most);

        fprintf(stderr, "bmap: feet %d%s%s%s most %.1f\n", wrong, wrong & FEET_HEIGHT ? " height" : "", wrong & FEET_WATER ? " water" : "",
                wrong & FEET_EDGE ? " edge" : wrong & FEET_SLOPE ? " slope" : "", (double)most);
    }
    if (g_near_took_n == 0) {
        /* (for bmap_place_near_measured: what place_score measures at the place taken) */
        (void)place_score(s, s->prep, best.x, best.z, best.a, k, q.gp, q.home);
        memcpy(g_near_took, g_feat, sizeof g_feat);
        g_near_took_n = N_FEAT;
    }
    rise_end();
    start[0] = q.px;
    start[1] = q.pz;
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        if (sp->reach < 0) {
            fprintf(stderr, "bmap: parts step %.1f slots %.1f behind %.1f centre %.1f field %.1f camera %.1f objects %.1f\n",
                    g_part[0], g_part[1] - g_part[0], g_part[2] - g_part[1], g_part[3] - g_part[2],
                    g_part[4] - g_part[3], g_part[5] - g_part[4], g_part[6]);
        }
        fprintf(stderr, "bmap: placed at %.0f %.0f angle %.0f scale %.2f score %.1f (%.0f ms) apart %.1f\n", best.x, best.z,
                best.a * 180.0 / PLACE_PI, k, best.cost, 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC, (double)(GAME_APART + best.dz));
        /* research: the sky colour and the fog, for the picture measurements */
        fprintf(stderr, "bmap: sky %u %u %u fog %d %u %u %u %.0f %.0f draws %u verts %u\n", s->clear[0], s->clear[1],
                s->clear[2], s->fog_on, s->fog[0], s->fog[1], s->fog[2], (double)s->fog_start, (double)s->fog_end,
                s->nd, s->nv);
    }
    return best;
}
