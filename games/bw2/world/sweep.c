/*
 * games/bw2/world/sweep.c -- every battle place of the spot table built and
 * placed one after another, and what a battle there would show measured (the
 * live step `spots`, games/bw2/debug.c).
 *
 *     spots FILE [FIRST [LAST [SEASON [HOUR]]]]
 *
 * Runs on a thread of its own while the player stands still in the field, so
 * the field must not build maps ahead (EIDOS_BMAP_NO_AHEAD=1,
 * EIDOS_BMAP_NO_WARM=1).  FILE gets a line a place, written before the next
 * one starts: the last line without its numbers is the place that crashed.
 * FILE.rgb gets a small picture a place (W x H, three bytes a pixel): the
 * command menu's camera over the placed map, drawn here with a depth buffer,
 * the two Pokemon as boxes, without the trees, objects and walls the battle
 * leaves out (the renderers' rules: BD_TREES_OUT and the camera's clearance,
 * engine/platform/plat_gl3d.c).  The columns:
 *
 *   index, id, label, 0 or bmap_build's fault, milliseconds
 *   void     the part of the picture no surface covers, in percent
 *   own, foe the part of a Pokemon's box a surface stands before, percent: the
 *            worst one of the side, all places of the battle's rule counted
 *   lens     the part of the picture covered by something within 4 units of
 *            the camera, percent
 *   wall     1: a Pokemon of yours stands on a blocked tile, 2: a foe does, 3 both
 *   step     the two grounds' difference (battle units)
 *   moved    tiles from the player's place, and the turn in degrees
 *   rule     0 single, 1 double, 2 triple, 3 rotation; how far the foe stands back;
 *            the place taken: x, z, angle; how much of the ground your side and the foes stand on is
 *            missing (%: an open stairwell, a hole, a drop; water counts as ground)
 *
 * BMAP_SPOT_TRY=LIST: the lines of LIST instead of the whole table, each a row's index and a place tried for it as if
 * it were set by hand: INDEX X Z ANGLE [FOE_DZ] (map units, degrees), one line and one picture each, in that order.
 * With BMAP_SPOT_OUT=1 too: as the camera sees them while the player sends out the first Pokemon.
 * With BMAP_SPOT_GLOW=1 what is see-through covers as well: the light over a warp panel, which comes and goes.
 * The picture is a third wider then and the boxes are larger: a big Pokemon with a long tail has to stand free.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bmap.h"
#include "bmap_place.h"
#include "bmap_spots.h"
#include "plat_thread.h"
#include "still.h"

#include "sweep.h"

#define W 320
#define H 180
#define TAN_HALF 0.231f                 /* the battle camera's 13 degrees up and down */
#define NEAR_Z 0.5f
#define GROUND STILL_GROUND
#define OWN_Z 7.0f                      /* the own Pokemon of a single battle: the place's point */
#define MAX_SPOTS 2048

extern const float k_bmap_cmd_eye[3];
extern const float k_bmap_cmd_target[3];
extern const float k_bmap_intro_eye[3];
extern const float k_bmap_intro_target[3];
extern const float k_bmap_slots[4][6][2];       /* place/sight.c: the places of a rule, the player's side first */
extern const int k_bmap_nslots[4];
extern int ov012_EVENT_TRAINER_GetBattleType(int trainer);

static struct {
    char file[200];
    unsigned first, last, season, hour;
    int busy;
} g_sweep;

static unsigned char g_rule[MAX_SPOTS];         /* each row's rule, read on the game's own thread */
static int g_try;                               /* a tried place: the picture and the boxes with room to spare */
static int g_glow;                               /* BMAP_SPOT_GLOW: see-through things cover */
static int g_out;                                /* BMAP_SPOT_OUT: the send-out camera */
#define RGB_SIZE (W * H * 3)
static float *g_z;                              /* the picture's depth, colours and what was drawn: on the heap, */
static unsigned char *g_rgb, *g_hit;            /* the 32-bit program has little room (cmake/check_image.cmake) */

/* The part of a Pokemon's box (its middle at the foot x, y, z) a surface stands before, in percent; its outline drawn. */
static float covered(const StillCam *c, float x, float y, float z, float wide, float tall, const unsigned char col[3])
{
    float foot[3] = { x, y, z }, o[3];
    int x0, x1, y0, y1, px, py, n = 0, hid = 0;

    still_point(c, foot, o);
    if (o[2] < NEAR_Z) {
        return 100.0f;
    }
    x0 = (int)((float)W * 0.5f + (o[0] - wide * 0.5f) / o[2] * c->sx);
    x1 = (int)((float)W * 0.5f + (o[0] + wide * 0.5f) / o[2] * c->sx);
    y1 = (int)((float)H * 0.5f - o[1] / o[2] * c->sy);
    y0 = (int)((float)H * 0.5f - (o[1] + tall) / o[2] * c->sy);
    for (py = y0 < 0 ? 0 : y0; py < y1 && py < H; py++) {
        for (px = x0 < 0 ? 0 : x0; px < x1 && px < W; px++) {
            int at = py * W + px;

            /* (the feet stand in the ground's own picture: its lowest sixth is not counted) */
            if (py < y1 - (y1 - y0) / 6 || (g_try && g_z[at] < o[2] - 2.5f)) {
                n++;
                hid += g_z[at] < o[2] - (g_try ? 0.05f : 0.5f);     /* (tried: a tail cut by a wall beside it counts) */
            }
            if (px == x0 || px == x1 - 1 || py == y0 || py == y1 - 1) {
                memcpy(&g_rgb[3 * at], col, 3);
            }
        }
    }
    return n > 0 ? 100.0f * (float)hid / (float)n : 0.0f;
}

#define FOOTING 1.1f                             /* the feet's half width, battle units */
#define FOOTING_OVER 5.0f                       /* a level face up to this far over the floor: something stands there */
#define FOOTING_STEP 0.6f                       /* a floor this much higher or lower still carries them */

/* How much (%) of the ground round the feet at (x, y, z) is missing: of nine points, those with no level face of the
 * placed scene near that height, or with another one over it (a machine, a table). */
static float no_floor(const BmapScene *s, float x, float y, float z)
{
    unsigned char on[9] = { 0 }, over[9] = { 0 };
    unsigned i, d;
    int k, n = 0;

    for (d = 0; d < s->nd; d++) {
        for (i = s->d[d].first; i + 2 < s->d[d].first + s->d[d].count; i += 3) {
            const BmapVertex *v = &s->v[i];
            const float ax = v[1].x - v[0].x, ay = v[1].y - v[0].y, az = v[1].z - v[0].z;
            const float bx = v[2].x - v[0].x, by = v[2].y - v[0].y, bz = v[2].z - v[0].z;
            const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;

            if (fabsf(ny) < 0.9f * sqrtf(nx * nx + ny * ny + nz * nz) || fabsf(ny) < 1e-6f || s->d[d].far) {
                continue;
            }
            for (k = 0; k < 9; k++) {
                const float px = x + (float)(k % 3 - 1) * FOOTING - v[0].x, pz = z + (float)(k / 3 - 1) * FOOTING - v[0].z;
                const float u = (bx * pz - bz * px) / ny, w = (az * px - ax * pz) / ny;

                if (u >= -0.001f && w >= -0.001f && u + w <= 1.001f) {
                    const float up = v[0].y + u * ay + w * by - y;

                    on[k] |= fabsf(up) <= FOOTING_STEP;
                    over[k] |= up > FOOTING_STEP && up <= FOOTING_OVER && !s->d[d].translucent;
                }
            }
        }
    }
    for (k = 0; k < 9; k++) {
        n += !on[k] || over[k];
    }
    return 100.0f * (float)n / 9.0f;
}

/* How much (%) of the ground round the feet at (x, y, z) the camera does not see: something stands before it (what lies
 * outside the picture is not counted).  The shadow lies there. */
static float ground_hidden(const StillCam *c, float x, float y, float z)
{
    int k, n = 0, hid = 0;

    for (k = 0; k < 9; k++) {
        const float p[3] = { x + (float)(k % 3 - 1) * FOOTING, y, z + (float)(k / 3 - 1) * FOOTING };
        float o[3];
        int px, py;

        still_point(c, p, o);
        if (o[2] < 0.5f) {
            continue;
        }
        px = (int)(W * 0.5f + o[0] / o[2] * c->sx);
        py = (int)(H * 0.5f - o[1] / o[2] * c->sy);
        if (px < 0 || py < 0 || px >= W || py >= H) {
            continue;
        }
        n++;
        hid += g_z[py * W + px] < o[2] - 0.6f;
    }
    return n > 0 ? 100.0f * (float)hid / (float)n : 0.0f;
}

/* The tile's class under the battle point (x, z) of the placed scene. */
static int tile_at(const BmapScene *s, float x, float z)
{
    float X = x / s->place_k, Z = (z - OWN_Z) / s->place_k, ca = cosf(s->place_a), sa = sinf(s->place_a);

    return bmap_tile(s, s->place_x + ca * X + sa * Z, s->place_z - sa * X + ca * Z);
}

static void one(const BmapSpot *r, unsigned i, FILE *out, FILE *pic)
{
    static const unsigned char blue[3] = { 40, 90, 255 }, red[3] = { 255, 60, 40 };
    BmapScene *base = (BmapScene *)calloc(1, sizeof *base), *s = (BmapScene *)calloc(1, sizeof *s);
    BmapPlaceSpec sp;
    const StillPic to = { W, H, g_z, g_rgb, g_hit };
    StillCam c;
    StillOut out_of;
    float eye[3], at[3], y, part[2] = { 0.0f, 0.0f }, open[2] = { 0.0f, 0.0f }, dx, dz, turn;
    unsigned gap = 0, lens = 0, k;
    int rc, wall = 0, rule = i < MAX_SPOTS ? g_rule[i] : 0, m;
    clock_t t0 = clock();

    fprintf(out, "%u\t%s\t%s", i, r->id, r->label);
    fflush(out);
    if (base == NULL || s == NULL) {
        fprintf(out, "\t-99\n");
        free(base);
        free(s);
        return;
    }
    bmap_set_wfbc(NULL);
    bmap_set_field_matrix(NULL);
    bmap_set_rider(r->px, r->pz, 0.0f, 0);
    bmap_set_weather(-1);
    rc = bmap_build(base, r->zone, r->px, r->pz, (int)g_sweep.season, (int)g_sweep.hour, 0);
    memset(g_rgb, 0, RGB_SIZE);
    if (rc != 0) {
        fprintf(out, "\t%d\n", rc);
        fwrite(g_rgb, 1, RGB_SIZE, pic);
        free(base);
        free(s);
        return;
    }
    if (bmap_tile_height(base, r->px, r->pz, &y)) {
        bmap_set_ref(base, y);
    }
    bmap_take(s, base);
    bmap_spots_spec(r, r->px, r->pz, (unsigned)(r->pf * 65536 / 360) & 0xFFFFu, &sp);
    sp.doubles = rule;
    bmap_place_spec(s, &sp);
    memcpy(eye, g_out ? k_bmap_intro_eye : k_bmap_cmd_eye, sizeof eye);
    memcpy(at, g_out ? k_bmap_intro_target : k_bmap_cmd_target, sizeof at);
    bmap_battle_camera(eye, at, s);
    still_cam(&c, &to, eye, at, g_try ? TAN_HALF * 1.35f : TAN_HALF);
    still_out(&out_of, s, eye, rule);
    for (k = 0; k < W * H; k++) {       /* (no surface: magenta) */
        g_rgb[3 * k] = g_rgb[3 * k + 2] = 255;
        g_rgb[3 * k + 1] = 0;
    }
    for (k = 0; g_try && k < s->nd; k++) {          /* (a railing's picture has soft edges only: it covers too) */
        s->d[k].translucent = s->d[k].translucent && (s->d[k].far || (s->d[k].alpha < 28u && !g_glow));
    }
    still_draw(s, &c, &to, &out_of, 0);
    for (k = 0; k < W * H; k++) {
        gap += !g_hit[k];
        lens += g_z[k] < 4.0f;
    }
    for (m = 0; m < k_bmap_nslots[rule]; m++) {
        const int foe = m >= k_bmap_nslots[rule] / 2;
        const float x = k_bmap_slots[rule][m][0], z = k_bmap_slots[rule][m][1] - (foe ? s->foe_dz : 0.0f);
        const float hid = covered(&c, x, GROUND + (foe ? s->foe_dy : 0.0f), z,
                                  !g_try ? 3.6f : foe ? 4.6f : 5.6f, !g_try ? 3.6f : foe ? 4.2f : 5.0f, foe ? red : blue);

        const float gy = GROUND + (foe ? s->foe_dy : 0.0f), miss = fmaxf(no_floor(s, x, gy, z), foe ? ground_hidden(&c, x, gy, z) : 0.0f);

        part[foe] = hid > part[foe] ? hid : part[foe];
        open[foe] = miss > open[foe] ? miss : open[foe];
        wall |= tile_at(s, x, z) == BMAP_TILE_BLOCKED ? 1 << foe : 0;
    }
    dx = (s->place_x - r->px) / 16.0f;
    dz = (s->place_z - r->pz) / 16.0f;
    turn = fmodf(s->place_a * 57.29578f - (float)r->pf + 900.0f, 360.0f) - 180.0f;
    fprintf(out, "\t0\t%.0f\t%.1f\t%.0f\t%.0f\t%.1f\t%d\t%.2f\t%.1f\t%.0f\t%d\t%.1f\t%.0f %.0f %.0f\t%.0f\t%.0f\n",
            1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC, 100.0 * gap / (W * H), (double)part[0], (double)part[1],
            100.0 * lens / (W * H), wall, (double)((s->place_g[1] - s->place_g[0]) * s->place_k),
            (double)sqrtf(dx * dx + dz * dz), (double)turn, rule, (double)s->foe_dz,
            (double)s->place_x, (double)s->place_z, (double)fmodf(s->place_a * 57.29578f + 720.0f, 360.0f),
            (double)open[0], (double)open[1]);
    fwrite(g_rgb, 1, RGB_SIZE, pic);
    bmap_free(s);
    bmap_free(base);
    free(s);
    free(base);
}

static void sweep_main(void *arg)
{
    char name[220];
    FILE *out, *pic;
    unsigned i;

    (void)arg;
    snprintf(name, sizeof name, "%s.rgb", g_sweep.file);
    out = fopen(g_sweep.file, g_sweep.first > 0 ? "a" : "w");
    pic = fopen(name, g_sweep.first > 0 ? "ab" : "wb");
    g_z = g_z != NULL ? g_z : (float *)calloc(W * H, sizeof *g_z);
    g_rgb = g_rgb != NULL ? g_rgb : (unsigned char *)calloc(1, RGB_SIZE);
    g_hit = g_hit != NULL ? g_hit : (unsigned char *)calloc(1, W * H);
    if (out != NULL && pic != NULL && g_z != NULL && g_rgb != NULL && g_hit != NULL) {
        const char *list = getenv("BMAP_SPOT_TRY");
        FILE *in = list != NULL ? fopen(list, "r") : NULL;
        char l[120];

        g_try = in != NULL;
        g_out = g_try && getenv("BMAP_SPOT_OUT") != NULL;
        g_glow = g_try && getenv("BMAP_SPOT_GLOW") != NULL;
        while (in != NULL && fgets(l, sizeof l, in) != NULL) {
            float x, z, a, dz;
            const BmapSpot *row;
            BmapSpot t;
            int n;

            n = sscanf(l, "%u %f %f %f %f", &i, &x, &z, &a, &dz);
            if (n >= 4 && (row = bmap_spots_get((int)i)) != NULL) {
                t = *row;
                t.mode = BMAP_SPOT_FIXED;
                t.sx = x;
                t.sz = z;
                t.angle = a;
                t.foe_dz = n >= 5 ? dz : row->foe_dz;       /* (as the battle there has it) */
                one(&t, i, out, pic);
                fflush(out);
                fflush(pic);
            }
        }
        if (in != NULL) {
            fclose(in);
        }
        for (i = g_sweep.first; list == NULL && i < (unsigned)bmap_spots_count() && i <= g_sweep.last; i++) {
            const BmapSpot *r = bmap_spots_get((int)i);

            if (r != NULL && r->view == 0) {
                one(r, i, out, pic);
                fflush(out);
                fflush(pic);
            }
        }
        fprintf(out, "done\n");
    }
    if (out != NULL) {
        fclose(out);
    }
    if (pic != NULL) {
        fclose(pic);
    }
    printf("live: the places are through\n");
    g_sweep.busy = 0;
}

void bw2_spots_sweep(const char *s)
{
    unsigned first = 0, last = 0xFFFFFFFFu, season = 0, hour = 12;
    int i;

    if (g_sweep.busy || sscanf(s, "%199s %u %u %u %u", g_sweep.file, &first, &last, &season, &hour) < 1) {
        printf("live: spots: a sweep is running, or no file\n");
        return;
    }
    g_sweep.first = first;
    g_sweep.last = last;
    g_sweep.season = season;
    g_sweep.hour = hour;
    for (i = 0; i < bmap_spots_count() && i < MAX_SPOTS; i++) {
        const BmapSpot *r = bmap_spots_get(i);
        int rule = r != NULL && r->trainer_id >= 0 ? ov012_EVENT_TRAINER_GetBattleType(r->trainer_id) : 0;

        g_rule[i] = (unsigned char)(rule == 0 && r != NULL ? (r->doubles != 0) : rule > 0 && rule <= 3 ? rule : 0);
    }
    g_sweep.busy = 1;
    if (bw_thread_start(sweep_main, NULL) == NULL) {
        g_sweep.busy = 0;
        printf("live: spots: no thread\n");
    }
}
