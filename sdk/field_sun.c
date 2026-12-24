/*
 * sdk/field_sun.c -- the sun and the moon over the field, for the shadows they cast.
 *
 * The setting is EIDOS_OPT_SHADOWS: soft, sharp, or the game's own.  Each frame the field draws outdoors this file
 * gives the renderer a light (G3dSun, engine/g3d/hw3d.h): where it stands, how strong its shadows are, and the matrix that takes
 * the frame's vertices back to the map.  It also names what each polygon is (G3dPoly.tag), and the
 * parts of a model whose artist named the material or its texture a shadow, so the renderer can leave
 * the painted shadows out.  The renderer does the rest from the frame itself (engine/platform/plat_sun.c).
 *
 * The path is the sun's at New York's latitude in the middle of each season (light_at); the moon does the
 * same from sunset to sunrise, south at midnight.  The hours of sunrise and sunset are the game's own
 * (_TimeZoneLightTable: where the morning and the night begin, by season).  The directions are real.  The
 * length of the shadows is not: it bends toward LONGEST, or a low light would throw them across the whole
 * screen.
 *
 * The map's painted shadows and the round ones under the people are never drawn beside these.  In weather that weakens
 * the light (snow) or hides it (rain), and around sunrise and sunset, the shadows are fainter and a little softer, never
 * gone (LEAST).  As the moon takes over from the sun they go for a moment and come back from its side (TURN).
 *
 * Test switches, in the place of the setting: EIDOS_SUN=0 the game's own, 1 soft, 2 sharp.  EIDOS_SUN_LENGTH=N:
 * another LONGEST (0: the real lengths).  EIDOS_SUN_FOOT=0: no shadow at the foot of things.
 * EIDOS_SUN_TRACE=1 logs the light and the polygons of each kind once a second.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dsmem.h"
#include "g3d.h"
#include "hw3d.h"

#define WEAK __attribute__((weak))

/* The port's settings (engine/platform/settings.h), spelled out: this file is built without the platform's headers.
 * settings.c checks the numbers. */
extern int eidos_settings_get(int id) WEAK;
#define OPT_SHADOWS 27          /* EIDOS_OPT_SHADOWS */
enum { SOFT = 0, SHARP = 1, ORIGINAL = 2 };     /* EIDOS_SHADOWS_* */

typedef struct { u32 hour, minute, second; } SunClock;

extern void GF_STANDARD_GetCachedTime(SunClock *t) WEAK;
extern u8 GAME_DATA_GetSeason(const void *gameData) WEAK;
extern u8 TIMEZONE_GetLight(int season, int timeZone) WEAK;
extern u8 ZONEDATA_GetAreaInnerOuter(const void *areaData) WEAK;
extern void NNS_G3dGeFlushBuffer(void) WEAK;
extern u16 ov021_WEATHER_GetWeatherId(void *weather) WEAK;

/* FieldMap (src/game/ov021/fieldmap_types.h) */
#define FM_GAMEDATA 0x008u
#define FM_AREADATA 0x00Cu
#define FM_WEATHER  0x020u
#define FM_CAMERA   0x0A4u
#define FM_ZONE     0x0D8u              /* location.zoneId: the zone the player is in */
/* G3dCamera */
#define G3C_EYE     0x20u
#define G3C_TARGET  0x38u

#define PI 3.14159265f
#define LATITUDE    40.7f               /* New York's */
#define LOW_NOON    38.0f               /* The low path (the winter sun, the summer moon) is raised over the whole day so
                                         * that it is this high in the south.  A choice of style: the real angle of the
                                         * shortest day is 25.9 degrees, and its long shadows on every day of a season
                                         * were too much.  Where it rises and sets, and every direction, stay real. */
#define LONGEST     2.0f                /* the longest shadow there can be, over the height of what casts it */
#define MIN_HEIGHT  7.0f                /* degrees: the light is never lower, or its shadows had no end */
#define FADE_FROM   4.0f                /* degrees over the horizon: the least shadow (LEAST) */
#define FADE_TO     9.0f                /* ... all of it that so low a light has: */
#define LOW_SHADE   0.65f               /* this much of a whole one, */
#define FULL_SHADE  45.0f               /* and a whole one from this height on */
/* What the shadow leaves of each colour of the ground: [0] the sun's, as the map's painted shadows do (black, alpha 8
 * of 31), [1] the moon's, deeper for the dark night colours, and cooler. */
static const float k_shade[2][3] = { { 0.74f, 0.75f, 0.77f }, { 0.64f, 0.70f, 0.79f } };
/* EIDOS_MOONLIGHT=1: what the moon makes of the colours it falls on */
static const float k_moonlight[3] = { 1.06f, 1.10f, 1.16f };
/* A shadow's edge: half its width at what casts it, what each unit of the light's way adds, and the most, in units; the
 * side of the squares of the map it is made of (the map's pictures have a texel a unit).  The widening is about six
 * times the real sun's, so that the bars of a railing melt into one light band a few steps away. */
static const float k_edge[4] = { 0.4f, 0.03f, 3.5f, 1.0f };
#define FAINT 0.65f                     /* what is left of the shadow this far along the light from what casts it: */
#define FAR_OFF 150.0f
/* The shadow at the foot of things: this share of the whole, by the sun and by the moon (whose whole one is deeper than
 * the painted shadows). */
static const float k_foot[2] = { 1.0f, 0.88f };
#define LEAST 0.62f                     /* what is always left of a shadow: in rain, and as the sun or the moon rises or sets */
#define WEAK_EDGE 0.35f                 /* a soft edge is this much wider then, units */
#define TURN (1.0f / 30.0f)             /* the shadows go and come back by this a frame as the moon takes over from the sun */

/* The zones whose map is turned to the compass: where the map's up (-z) points, in quarter turns clockwise from
 * north (1: up is east, 3: up is west).  FOLLOW: up on the screen is north, whatever way the camera looks. */
#define FOLLOW 4
static const struct { u16 zone; u8 turn; } k_turned[] = {
    { 254, 1 }, { 302, 1 },             /* Tubeline Bridge  */
    { 249, 3 },                         /* Skyarrow Bridge  */
    { 28, FOLLOW }, { 30, FOLLOW },     /* Castelia City's harbour and plaza */
};

static int g_on;                        /* this frame has a light */
static G3dSun g_light;
static float g_share;                   /* how much of the whole shadow there is now, 0..1 */
static float g_weather = -1.0f;         /* the weather's part of it, moving */
static const void *g_field;
static int g_moon;                      /* the light is the moon's; */
static float g_turn = 1.0f;             /* ... how much of it there is as the one takes over from the other, 0..1 */
static struct { u32 n; float at[8][3]; int stale; } g_up;    /* the people in the air (G3dSun.up) */
static int g_used;                      /* there was a light since the start: the round shadows have been changed */

/* The test switches, read once. */
static struct {
    int read, style, moonlight, foot, trace;
    float longest;
} g_test;

static float switched(const char *name, float usual)
{
    const char *e = getenv(name);

    return e != NULL && e[0] != '\0' ? (float)atof(e) : usual;
}

/* The setting as it is now (SOFT, SHARP or ORIGINAL). */
static int style(void)
{
    if (!g_test.read) {
        g_test.read = 1;
        g_test.style = (int)switched("EIDOS_SUN", -1.0f);
        g_test.moonlight = switched("EIDOS_MOONLIGHT", 0.0f) != 0.0f;
        g_test.foot = switched("EIDOS_SUN_FOOT", 1.0f) != 0.0f;
        g_test.trace = getenv("EIDOS_SUN_TRACE") != NULL;
        g_test.longest = switched("EIDOS_SUN_LENGTH", LONGEST);
    }
    if (g_test.style >= 0) {
        return g_test.style == 0 ? ORIGINAL : g_test.style == 2 ? SHARP : SOFT;
    }
    return eidos_settings_get != NULL ? eidos_settings_get(OPT_SHADOWS) : ORIGINAL;
}

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static uintptr_t word(const void *base, unsigned at)
{
    u32 v;

    memcpy(&v, (const char *)base + at, sizeof v);
    return (uintptr_t)v;
}

static float fx(uintptr_t p, unsigned at)
{
    s32 v;

    memcpy(&v, (const void *)(p + at), sizeof v);
    return (float)v / 4096.0f;
}

/* How much of the sun or the moon the weather lets through (the ids of ov021's weather.c). */
static float weather_share(unsigned id)
{
    switch (id) {
    case 0:                             /* clear */
    case 8:                             /* diamond dust: a clear cold sky */
        return 1.0f;
    case 1:                             /* light snow */
        return 0.5f;
    default:                            /* rain, storms, sand, fog */
        return 0.0f;
    }
}

/* The light at `hour`: dir toward it, and its share by its height.  Returns 1 for the moon.
 *
 * The sun's own path at New York's latitude: its declination by the season, and the hour angle, stretched so that it
 * rises and sets at the game's hours for the season (due south at 12:00).  The full moon stands opposite the sun: it
 * rises as the sun sets, is due south at 24:00, and has the other season's declination, so it is high in winter. */
static int light_at(float hour, float rise, float set, unsigned season, const float north[2], float dir[3],
                    float disc[3], float *share, float *shade, float *shorter)
{
    static const float declination[4] = { 0.0f, 23.4f, 0.0f, -23.4f };      /* spring to winter */
    const int moon = hour < rise || hour >= set;
    const float lat = LATITUDE * PI / 180.0f, dec = declination[season] * (moon ? -1.0f : 1.0f) * PI / 180.0f;
    const float longest = g_test.longest;
    float from, mid, to, a, height, up, flat, x, z, len;

    if (moon) {
        if (hour < set) {
            hour += 24.0f;
        }
        from = set;
        mid = 24.0f;
        to = rise + 24.0f;
    } else {
        from = rise;
        mid = 12.0f;
        to = set;
    }
    a = (hour < mid ? (hour - mid) / (mid - from) : (hour - mid) / (to - mid)) * acosf(-tanf(lat) * tanf(dec));
    up = sinf(lat) * sinf(dec) + cosf(lat) * cosf(dec) * cosf(a);
    x = -cosf(dec) * sinf(a);                                               /* east */
    z = sinf(lat) * cosf(dec) * cosf(a) - cosf(lat) * sinf(dec);            /* south */
    height = asinf(up) * 180.0f / PI;
    if (dec < 0.0f) {
        height *= LOW_NOON / (90.0f - LATITUDE + dec * 180.0f / PI);
    }
    *share = clamp01((height - FADE_FROM) / (FADE_TO - FADE_FROM));
    *shade = LOW_SHADE + (1.0f - LOW_SHADE) * clamp01((height - FADE_TO) / (FULL_SHADE - FADE_TO));
    if (height < MIN_HEIGHT) {
        height = MIN_HEIGHT;            /* (as it fades: its shadows would have no end) */
    }
    up = sinf(height * PI / 180.0f);
    flat = cosf(height * PI / 180.0f);
    len = sqrtf(x * x + z * z);
    /* The disc stands at its height.  The shadows are cast from higher up: LONGEST bends their length over the
     * height of what casts them, so that they still grow through the day and never go past it. */
    disc[1] = up;
    *shorter = 1.0f;
    if (longest > 0.0f) {
        const float r = flat / up, l = longest * r / (r + longest);

        *shorter = sqrtf((1.0f + l * l) / (1.0f + r * r));
        up = 1.0f / sqrtf(1.0f + l * l);
        flat = l * up;
    }
    x = len > 0.0f ? x / len : 0.0f;
    z = len > 0.0f ? z / len : 1.0f;
    /* north is (north[0], north[1]) on the map's x and z; east is a quarter turn to its right */
    dir[0] = flat * (x * -north[1] - z * north[0]);
    dir[1] = up;
    dir[2] = flat * (x * north[0] - z * north[1]);
    up = sqrtf(1.0f - disc[1] * disc[1]);
    disc[0] = up * (x * -north[1] - z * north[0]);
    disc[2] = up * (x * north[0] - z * north[1]);
    return moon;
}

/* Clip x, y, w to the map: the camera's place plus the inverse of the three columns of its clip matrix.  (The matrix's
 * own last row is the camera's place through the same columns, rounded: far from the map's corner that is half a unit
 * off, so the place itself is used.) */
static int invert(const G3dMtx *clip, const float eye[3], float out[3][4])
{
    static const int col[3] = { 0, 1, 3 };
    double m[3][3], inv[3][3], det;
    int i, k;

    for (i = 0; i < 3; i++) {           /* clip[k] = sum over i of (p - eye)[i] * m[i][k] */
        for (k = 0; k < 3; k++) {
            m[i][k] = (double)clip->m[i * 4 + col[k]] / 4096.0;
        }
    }
    inv[0][0] = m[1][1] * m[2][2] - m[1][2] * m[2][1];
    inv[0][1] = m[0][2] * m[2][1] - m[0][1] * m[2][2];
    inv[0][2] = m[0][1] * m[1][2] - m[0][2] * m[1][1];
    inv[1][0] = m[1][2] * m[2][0] - m[1][0] * m[2][2];
    inv[1][1] = m[0][0] * m[2][2] - m[0][2] * m[2][0];
    inv[1][2] = m[0][2] * m[1][0] - m[0][0] * m[1][2];
    inv[2][0] = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    inv[2][1] = m[0][1] * m[2][0] - m[0][0] * m[2][1];
    inv[2][2] = m[0][0] * m[1][1] - m[0][1] * m[1][0];
    det = m[0][0] * inv[0][0] + m[0][1] * inv[1][0] + m[0][2] * inv[2][0];
    if (fabs(det) < 1e-9) {
        return -1;
    }
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 3; k++) {
            out[i][k] = (float)(inv[k][i] / det);
        }
        out[i][3] = eye[i];
    }
    return 0;
}

/* The field's draw begins (stubs/ov/patch_ov021_fieldmap_draw.c). */
void eidos_sun_begin(void *fieldMap)
{
    unsigned zone, season, i, id;
    float north[2] = { 0.0f, -1.0f }, share, shade, shorter, want, hour, rise, set;
    uintptr_t cam;
    SunClock now;
    const int look = style();
    int moon;

    g_on = 0;
    g_share = 0.0f;
    g_up.stale = 1;                     /* (kept while the people do not move: until the next is told) */
    if (look == ORIGINAL || !g3d_hw_gpu_draws(G3D_SNAP_SUN) || GF_STANDARD_GetCachedTime == NULL || TIMEZONE_GetLight == NULL
        || ZONEDATA_GetAreaInnerOuter == NULL || ov021_WEATHER_GetWeatherId == NULL
        || word(fieldMap, FM_AREADATA) == 0 || word(fieldMap, FM_CAMERA) == 0
        || ZONEDATA_GetAreaInnerOuter((const void *)word(fieldMap, FM_AREADATA)) == 0) {
        g_field = NULL;                 /* (innerOuter 0: indoors) */
        return;
    }
    cam = word(fieldMap, FM_CAMERA);
    memset(&g_light, 0, sizeof g_light);
    for (i = 0; i < 3; i++) {
        g_light.eye[i] = fx(cam, G3C_EYE + 4u * i);
        g_light.target[i] = fx(cam, G3C_TARGET + 4u * i);
    }
    zone = (unsigned)(word(fieldMap, FM_ZONE) & 0xFFFFu);
    for (i = 0; i < sizeof k_turned / sizeof k_turned[0]; i++) {
        if (k_turned[i].zone == zone) {
            static const float quarter[4][2] = { { 0, -1 }, { -1, 0 }, { 0, 1 }, { 1, 0 } };

            if (k_turned[i].turn == FOLLOW) {
                const float x = g_light.target[0] - g_light.eye[0], z = g_light.target[2] - g_light.eye[2];
                const float len = sqrtf(x * x + z * z);

                if (len > 0.0f) {
                    north[0] = x / len;
                    north[1] = z / len;
                }
            } else {
                north[0] = quarter[k_turned[i].turn][0];
                north[1] = quarter[k_turned[i].turn][1];
            }
        }
    }
    GF_STANDARD_GetCachedTime(&now);
    season = GAME_DATA_GetSeason((const void *)word(fieldMap, FM_GAMEDATA)) & 3u;
    rise = (float)TIMEZONE_GetLight((int)season, 0);
    set = (float)TIMEZONE_GetLight((int)season, 3);
    hour = (float)now.hour + (float)now.minute / 60.0f + (float)now.second / 3600.0f;
    moon = hour < rise || hour >= set;
    if (g_field != fieldMap) {
        g_moon = moon;
        g_turn = 1.0f;
    } else if (moon != g_moon) {
        g_turn -= TURN;                 /* (the last of the light that goes, until its shadows are gone) */
        if (g_turn <= 0.0f) {
            g_moon = moon;
            g_turn = 0.0f;
        } else {
            hour = (g_moon ? rise : set) - 0.001f;
        }
    } else if (g_turn < 1.0f) {
        g_turn = g_turn + TURN < 1.0f ? g_turn + TURN : 1.0f;
    }
    moon = light_at(hour, rise, set, season, north, g_light.dir, g_light.disc, &share, &shade, &shorter);
    id = word(fieldMap, FM_WEATHER) != 0 ? ov021_WEATHER_GetWeatherId((void *)word(fieldMap, FM_WEATHER)) : 0u;
    want = weather_share(id == 0xFFFFu ? 0u : id);
    if (g_field != fieldMap || g_weather < 0.0f) {
        g_weather = want;               /* (a field just built: nothing to fade from) */
        g_field = fieldMap;
    } else {
        const float step = 1.0f / 30.0f;

        g_weather += want > g_weather + step ? step : want < g_weather - step ? -step : want - g_weather;
    }
    share *= g_weather;
    g_share = fmaxf(LEAST, share * shade);
    for (i = 0; i < 3; i++) {
        g_light.tint[i] = k_shade[moon][i];
        g_light.lit[i] = moon && g_test.moonlight ? 1.0f + (k_moonlight[i] - 1.0f) * g_share : 1.0f;
    }
    g_light.n_up = g_up.n;
    memcpy(g_light.up, g_up.at, sizeof g_light.up);
    memcpy(g_light.edge, k_edge, sizeof g_light.edge);
    if (look == SHARP) {
        g_light.edge[1] = 0.0f;
        g_light.edge[2] = g_light.edge[0];
        g_light.edge[3] = 0.0f;
    } else {
        g_light.edge[0] += WEAK_EDGE * (1.0f - share);
    }
    g_light.faint[0] = FAINT;
    g_light.faint[1] = FAR_OFF * shorter;       /* (as soft as at the light's own height) */
    g_light.edge[1] /= shorter;
    g_light.foot = g_test.foot ? k_foot[moon] : 0.0f;
    g_light.strength = g_share * g_turn;
    g_light.painted = 0.0f;
    g_on = g_used = 1;
    if (g_test.trace) {
        static unsigned frames;

        if (++frames % 20u == 1u) {
            fprintf(stderr, "sun: zone %u season %u %02u:%02u %s dir %.3f %.3f %.3f share %.2f weather %u eye %.1f %.1f %.1f"
                    " target %.1f %.1f %.1f rise %.0f set %.0f disc %.3f %.3f %.3f\n", zone, season, now.hour, now.minute, moon ? "moon" : "sun",
                    (double)g_light.dir[0], (double)g_light.dir[1], (double)g_light.dir[2], (double)g_share, id,
                    (double)g_light.eye[0], (double)g_light.eye[1], (double)g_light.eye[2],
                    (double)g_light.target[0], (double)g_light.target[1], (double)g_light.target[2], (double)rise, (double)set,
                    (double)g_light.disc[0], (double)g_light.disc[1], (double)g_light.disc[2]);
        }
    }
}

/* What the field has queued goes to the 3D hardware before the tag changes. */
static void commit(void)
{
    if (NNS_G3dGeFlushBuffer != NULL) {
        NNS_G3dGeFlushBuffer();
    }
    g3d_hw_flush();
}

/* The field's camera is in the 3D hardware's matrices (NNS_G3dGlbFlush just now). */
void eidos_sun_camera(void)
{
    static G3dMtxStack st;              /* (a copy: the clip matrix is worked out in it) */
    const G3dMtx *clip;

    if (!g_on) {
        return;
    }
    commit();
    st = g3d_hw_gx()->mtx;
    clip = g3d_mtx_stack_clip(&st);
    if (invert(clip, g_light.eye, g_light.world) != 0) {
        g_on = 0;
        return;
    }
    g_light.valid = 1;
    g3d_hw_set_sun(&g_light);
    /* (from here on, and for the map's blocks of the next frame, drawn before this call) */
    g3d_hw_set_sun_sweep(clip, g_light.world, g_light.dir, g_light.strength > 0.0f);
}

void eidos_sun_tag(unsigned tag)
{
    if (!g_on) {
        if (g3d_hw_tag() != 0u) {
            commit();
            g3d_hw_set_tag(0);
        }
        g3d_hw_set_sun_sweep(NULL, NULL, g_light.dir, 0);
        return;
    }
    commit();
    g3d_hw_set_tag(tag);
}

/* A person as their round shadow is worked out, each frame: where they are drawn (fx32), and how much of the height is a
 * jump's. */
void eidos_sun_person(const s32 drawn[3], s32 jump)
{
    if (g_up.stale) {
        g_up.stale = 0;
        g_up.n = 0;
    }
    if (jump > 0 && g_up.n < 8u) {
        g_up.at[g_up.n][0] = (float)drawn[0] / 4096.0f;
        g_up.at[g_up.n][1] = (float)drawn[2] / 4096.0f;
        g_up.at[g_up.n][2] = (float)jump / 4096.0f;
        g_up.n++;
    }
}

/* ------------------------------------------------------------------ */
/* The people's bodies                                                 */
/* ------------------------------------------------------------------ */

/* The people's pictures from their side are wanted (eidos_sun_side): there is a light. */
int eidos_sun_sides(void)
{
    return g_on && g_light.strength > 0.0f;
}

/* The nth board drawn as one sees it who stands at the right end of it, for the depth of its body: at s, t of the
 * texture it is drawn with, or `texels` (a texture of the DS format fmt, w x h, whose colour 0 is see-through).
 * flip: G3dSide.flip. */
void eidos_sun_side(u32 nth, u32 flip, const u8 *texels, u32 fmt, s32 s, s32 t, u32 w, u32 h)
{
    static struct { u8 *rgba; u32 size; } held[G3D_SIDES];
    static u32 at;
    const u32 bits = fmt == G3D_TEXFMT_PAL4 ? 2u : fmt == G3D_TEXFMT_PAL16 ? 4u : fmt == G3D_TEXFMT_PAL256 ? 8u : 0u;
    G3dSide a;
    u32 i;

    if (!g_on || bits == 0u || w == 0u || h == 0u || w > 255u || h > 255u) {
        return;                         /* (the see-through formats: no person has one) */
    }
    memset(&a, 0, sizeof a);
    a.nth = nth;
    a.flip = (u8)flip;
    a.tex = -1;
    a.s = (s16)s;
    a.t = (s16)t;
    a.w = (u8)w;
    a.h = (u8)h;
    if (texels != NULL) {
        u64 hash = 0xCBF29CE484222325ull ^ (w << 8 | h);
        u8 *out;

        at = (at + 1u) % G3D_SIDES;
        if (held[at].size < w * h * 4u) {
            u8 *more = (u8 *)realloc(held[at].rgba, w * h * 4u);

            if (more == NULL) {
                return;
            }
            held[at].rgba = more;
            held[at].size = w * h * 4u;
        }
        out = held[at].rgba;
        memset(out, 0, w * h * 4u);
        for (i = 0; i < w * h; i++) {
            const u32 solid = (texels[i * bits / 8u] >> (i * bits % 8u) & ((1u << bits) - 1u)) != 0u;

            out[i * 4u + 3u] = solid ? 255u : 0u;
            hash = (hash ^ solid) * 0x100000001B3ull;
        }
        a.rgba = out;
        a.content[0] = (u32)hash | 1u;
        a.content[1] = (u32)(hash >> 32);
    }
    if (g_test.trace) {
        u32 on = 0;

        for (i = 0; a.rgba != NULL && i < w * h; i++) {
            on += a.rgba[i * 4u + 3u] != 0u;
        }
        fprintf(stderr, "sun: side of board %u: flip %u, %s %d %d, %u x %u, %u solid\n", nth, flip, texels != NULL ? "own" : "sheet", s, t, w, h, on);
    }
    g3d_hw_set_sun_side(&a);
}

/* The alpha of the round shadow under a person (stubs/ov/patch_ov021_fldeff_shadow.c); -1: the game's own. */
int eidos_sun_blob_alpha(int alpha)
{
    if (!g_used) {
        return -1;
    }
    return g_on ? 0 : alpha;
}

/* ------------------------------------------------------------------ */
/* The painted shadows                                                 */
/* ------------------------------------------------------------------ */

/* NNS_G3dDraw's state and a model's material block (src/game/arm9/nns_g3d_anm_calc_types.h), up to the members
 * read here. */
typedef struct SunRS {
    const u8 *c;
    void *pRenderObj;
    u32 flag;
    void *cbVecFunc[32];
    u8 cbVecTiming[32];
    u8 currentNode, currentMat, currentNodeDesc, dummy_;
    void *pMatAnmResult, *pJntAnmResult, *pVisAnmResult;
    u32 isMatCached[2];
    u32 bits[4];
    const void *nodeDict;
    const u8 *pResMat;
} SunRS;
#define RS_NODE_VISIBLE 0x0001u
#define RS_MAT_VALID    0x0008u
#define RS_SKIP_DRAW    0x0200u

typedef void (*SunMatFunc)(void *rs, u32 opt, const void *mat, u32 idx);
extern SunMatFunc *bw_dsref_gMatHandlerTable WEAK;      /* the game's table, where the game's data is */

static unsigned rd16(const u8 *p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }

/* Entry idx of a resource dictionary: its data, and its 16-byte name. */
static const u8 *dict_entry(const u8 *dict, u32 idx, const u8 **name)
{
    const u8 *e = dict + rd16(dict + 6);        /* ofsEntry: the entry size, the size of all, the entries, the names */

    if (idx >= dict[1]) {
        return NULL;
    }
    if (name != NULL) {
        *name = e + rd16(e + 2) + 16u * idx;
    }
    return e + 4 + rd16(e) * idx;
}

static int is_name(const u8 *name, const char *want)
{
    return strncmp((const char *)name, want, 16) == 0;
}

/* "kage" (Japanese for shadow) or "shadow" anywhere in a resource's name, or the shadow under White Forest's trees */
static int says_shadow(const u8 *name)
{
    char t[17];
    int i;

    for (i = 0; i < 16; i++) {
        t[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    }
    t[16] = '\0';
    return strstr(t, "kage") != NULL || strstr(t, "shadow") != NULL || strcmp(t, "wf_tree_k") == 0;
}

/* The pictures laid under a tree: its root, opaque, in a see-through round shadow.  They do not say so in their names:
 * these are all there are in the outdoor models (looked up one by one). */
static int tree_foot(const u8 *name)
{
    static const char *const k_names[] = { "ki02c", "ki00c2", "out25_ki04", "g_ki04" };
    u32 i;

    for (i = 0; i < sizeof k_names / sizeof k_names[0]; i++) {
        if (is_name(name, k_names[i])) {
            return 1;
        }
    }
    return 0;
}

/* The marks of a material (G3dPoly.tag). */
static u32 material_marks(const u8 *res, u32 idx)
{
    const u8 *tex = res + rd16(res), *name;
    u32 i, k;

    if (dict_entry(res + 4, idx, &name) != NULL && says_shadow(name)) {
        return G3D_TAG_PAINTED;
    }
    for (i = 0; i < tex[1]; i++) {      /* the textures, each with the list of the materials that use it */
        const u8 *e = dict_entry(tex, i, &name);

        for (k = 0; k < e[2]; k++) {
            if (res[rd16(e) + k] == idx) {
                if (says_shadow(name)) {
                    return G3D_TAG_PAINTED;
                }
                return tree_foot(name) ? G3D_TAG_ROOTED : is_name(name, "bc_ha01") ? G3D_TAG_ALOFT : 0u;
            }
        }
    }
    return 0u;
}

/*
 * The MAT command of a model's draw list: src/game/arm9/nns_g3d_sbc.c's, in the game's place (docs/hooks.md).  While
 * the field is drawn under a light, the polygons of a material named a shadow are marked (G3D_TAG_PAINTED).
 */
void NNSi_G3dFuncSbc_MAT(SunRS *rs, u32 opt)
{
    if (!(rs->flag & RS_SKIP_DRAW)) {
        const u32 idx = rs->c[1];

        if (g_on && g3d_hw_tag() != 0u && rs->pResMat != NULL) {
            const u32 tag = (g3d_hw_tag() & G3D_TAG_KIND) | material_marks(rs->pResMat, idx);

            if (tag != g3d_hw_tag()) {
                commit();
                g3d_hw_set_tag(tag);
            }
        }
        if ((rs->flag & RS_NODE_VISIBLE) || !(rs->flag & RS_MAT_VALID) || idx != rs->currentMat) {
            const u8 *ofs = rs->pResMat != NULL ? dict_entry(rs->pResMat + 4, idx, NULL) : NULL;
            const u8 *mat = ofs != NULL ? rs->pResMat + ((u32)rd16(ofs) | (u32)rd16(ofs + 2) << 16) : NULL;

            bw_dsref_gMatHandlerTable[mat != NULL ? rd16(mat) : 0u](rs, opt, mat, idx);
        }
    }
    rs->c += 2;
}
