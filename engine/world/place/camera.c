/*
 * engine/world/place/camera.c -- the battle's cameras on a placed map: a row's own
 * settings, the sprites' depth and size, the intro's way.
 */

#include "place.h"

/* the command camera's eye (where the battle settles) and target */
const float k_bmap_cmd_eye[3] = { 6.7f, 6.7f, 17.3f };
const float k_bmap_cmd_target[3] = { 0.0f, 2.6f, 0.0f };

int bmap_intro_none(const BmapIntro *in)
{
    return in == NULL
           || ((in->zoom == 1.0f || in->zoom <= 0.0f) && in->yaw == 0.0f && in->lift == 0.0f && in->side == 0.0f
               && in->tilt == 0.0f && in->aim == 0.0f);
}

float bmap_intro_progress(const float eye[3])
{
    float d[3], dd = 0.0f, w = 0.0f;
    int i;

    for (i = 0; i < 3; i++) {
        d[i] = k_bmap_intro_eye[i] - k_bmap_cmd_eye[i];
        dd += d[i] * d[i];
        w += (eye[i] - k_bmap_cmd_eye[i]) * d[i];
    }
    w /= dd;
    return w < 0.0f ? 0.0f : w > 1.0f ? 1.0f : w;
}

float bmap_view_depth(const float eye[3], const float target[3], const float p[3])
{
    float f[3], len = 0.0f, d = 0.0f;
    int i;

    for (i = 0; i < 3; i++) {
        f[i] = target[i] - eye[i];
        len += f[i] * f[i];
    }
    len = sqrtf(len);
    if (len <= 0.0f) {
        return 0.0f;
    }
    for (i = 0; i < 3; i++) {
        d += (p[i] - eye[i]) * f[i] / len;
    }
    return d;
}

float bmap_cmd_depth(const float p[3])
{
    return bmap_view_depth(k_bmap_cmd_eye, k_bmap_cmd_target, p);
}

float bmap_mon_size(const float p[3])
{
    return bmap_cmd_depth(p);
}

void bmap_rest_reset(BmapRest *r)
{
    int i;

    for (i = 0; i < BMAP_REST_MAX; i++) {
        r->rest[i] = 0.0f;
    }
    if (r->far <= 0.0f) {
        r->far = 0.5f;
    }
    r->still = r->far_still = 0;
}

void bmap_rest_frame(BmapRest *r, const float game_eye[3])
{
    float dx = game_eye[0] - r->last_eye[0], dy = game_eye[1] - r->last_eye[1], dz = game_eye[2] - r->last_eye[2];

    if (r->far <= 0.0f) {
        r->far = 0.5f;
    }
    /* did the game's camera move lately: a size change now is the scripts'
     * fake */
    r->still = dx * dx + dy * dy + dz * dz > 1e-8f ? 0 : r->still + 1;
    r->moving = r->still < BMAP_REST_STILL;
    memcpy(r->last_eye, game_eye, sizeof r->last_eye);
    r->prog = bmap_intro_progress(game_eye);
    r->far_still = r->prog > 0.99f && !r->moving ? r->far_still + 1 : 0;
}

float bmap_rest_sprite(BmapRest *r, int i, float size)
{
    float *rest;

    if (i < 0 || i >= BMAP_REST_MAX) {
        return size;
    }
    rest = &r->rest[i];
    if (size <= 0.0f) {
        *rest = 0.0f;               /* gone: it comes back from nothing */
    } else if (r->moving) {
        *rest = size;
    } else if (*rest <= 0.0f) {
        /* growing from nothing: toward the scripts' size here (a pop above
         * it and back is the script's own) */
        *rest = 1.0f + r->prog * (r->far - 1.0f);
    }
    if (r->far_still > 30 && size > 0.05f && size == *rest) {
        r->far = size;              /* learnt: the size at rest all the way back */
    }
    return *rest;
}

/* A camera moved by the settings `in`, in the part `w` (0 to 1).  The zoom
 * moves the eye by (1 - 1 / zoom) of `toward`, a vector chosen by the
 * caller; the camera then turns about the upright line through the
 * battle's centre, rises, slides to its right and turns its look. */
static void camera_shift(float eye[3], float target[3], const BmapIntro *in, float w, const float toward[3],
                         int keep_look)
{
    const double pi = 3.14159265358979323846;
    float ca, sa, x, zoom = in->zoom > 0.0f ? in->zoom : 1.0f;
    int i;

    if (zoom != 1.0f) {
        float k = w * (1.0f - 1.0f / zoom);     /* below 1: further out */

        for (i = 0; i < 3; i++) {
            float look = target[i] - eye[i];

            eye[i] += k * toward[i];
            if (keep_look) {
                /* the eye's own way still: a target that moves while the
                 * eye is near it (a strong zoom) would swing the view */
                target[i] = eye[i] + look;
            }
        }
    }
    /* turned about the upright line through the battle's centre, eye and
     * target together, and raised */
    if (in->yaw != 0.0f) {
        ca = (float)cos(in->yaw * w * pi / 180.0);
        sa = (float)sin(in->yaw * w * pi / 180.0);
        x = eye[0];
        eye[0] = x * ca + eye[2] * sa;
        eye[2] = eye[2] * ca - x * sa;
        x = target[0];
        target[0] = x * ca + target[2] * sa;
        target[2] = target[2] * ca - x * sa;
    }
    eye[1] += in->lift * w;
    target[1] += in->lift * w;
    {
        /* its own frame: f the way it looks, r its right (level) */
        float f[3], h, r[2], L, pitch, head;

        for (i = 0; i < 3; i++) {
            f[i] = target[i] - eye[i];
        }
        h = sqrtf(f[0] * f[0] + f[2] * f[2]);
        if (h < 1e-4f) {
            return;
        }
        r[0] = -f[2] / h;
        r[1] = f[0] / h;
        /* slid sideways, eye and target */
        eye[0] += r[0] * in->side * w;
        eye[2] += r[1] * in->side * w;
        target[0] += r[0] * in->side * w;
        target[2] += r[1] * in->side * w;
        /* the look turned and tilted about the eye, its length kept */
        L = sqrtf(h * h + f[1] * f[1]);
        pitch = atan2f(f[1], h) + (float)(in->tilt * w * pi / 180.0);
        head = atan2f(f[0], f[2]) - (float)(in->aim * w * pi / 180.0);
        if (pitch > 1.5f) {
            pitch = 1.5f;
        } else if (pitch < -1.5f) {
            pitch = -1.5f;
        }
        target[0] = eye[0] + L * cosf(pitch) * sinf(head);
        target[1] = eye[1] + L * sinf(pitch);
        target[2] = eye[2] + L * cosf(pitch) * cosf(head);
    }
}

/* The intro's change on a camera at progress w along the intro's line.
 * Closer: the eye moves the intro's eye's way to its target, by the part
 * `w` of what the full zoom moves the intro's eye.  The same move for every
 * camera, not one toward each camera's own target: the target travels out
 * with the eye during the pull, and a move toward it would take the eye in
 * front of the command camera and back.  The camera keeps looking the way
 * the game's does: with a strong zoom the eye ends near the intro's target,
 * and the game's target still moving there swung the view (a jump where
 * the pull ends). */
static void intro_shift(float eye[3], float target[3], const BmapIntro *in, float w)
{
    float toward[3];
    int i;

    if (bmap_intro_none(in) || w <= 0.0f) {
        return;
    }
    for (i = 0; i < 3; i++) {
        toward[i] = k_bmap_intro_target[i] - k_bmap_intro_eye[i];
    }
    camera_shift(eye, target, in, w, toward, 1);
}

void bmap_camera_view(float eye[3], float target[3], const BmapIntro *cam, float w)
{
    float toward[3];
    int i;

    if (bmap_intro_none(cam) || w <= 0.0f) {
        return;
    }
    for (i = 0; i < 3; i++) {
        toward[i] = target[i] - eye[i];
    }
    camera_shift(eye, target, cam, w, toward, 0);
}

/* how far the camera is on the way from the command camera's eye to the
 * intro's (bmap_intro_progress).  The game's intro pulls the camera back
 * along that line, so the place's change grows with the pull and the
 * camera moves one way only. */
void bmap_camera_intro(float eye[3], float target[3], const BmapIntro *in)
{
    intro_shift(eye, target, in, bmap_intro_progress(eye));
}

/* The foe brought in or pushed back by dz: the foe's side (z < 0) is
 * stretched, so its slot (z -10) lands at -10 - dz.  That reaches down to
 * NEAR_DZ (9 apart, the foe's slot at -2); closer still, the stretch stops
 * there and everything in front of the player's Pokemon (z < 7) is drawn in
 * toward it as well, down to 5 apart (the foe in front of the middle).  The
 * two agree at NEAR_DZ, so the distance changes without a jump. */
#define NEAR_DZ -8.0f

void bmap_battle_warp(float p[3], float dy, float dz)
{
    float t, d1 = dz < NEAR_DZ ? NEAR_DZ : dz;

    if (dy == 0.0f && dz == 0.0f) {
        return;
    }
    if (p[2] < 0.0f) {
        t = -p[2] / -FOE_SZ_GAME;       /* 0 at the line between the sides, 1 at the foe */
        p[1] += dy * place_minf(t, 1.0f);
        p[2] += -d1 * t;
    }
    if (dz < NEAR_DZ && p[2] < PLACE_SZ) {
        float s = (PLACE_SZ - FOE_SZ_GAME + dz) / (PLACE_SZ - FOE_SZ_GAME + NEAR_DZ);

        p[2] = PLACE_SZ - (PLACE_SZ - p[2]) * s;
    }
}

void bmap_battle_unwarp(float p[3], float dy, float dz)
{
    float t, d1 = dz < NEAR_DZ ? NEAR_DZ : dz, k = 1.0f + d1 / -FOE_SZ_GAME;  /* z' = z * k on the foe's side */

    if (dy == 0.0f && dz == 0.0f) {
        return;
    }
    if (dz < NEAR_DZ && p[2] < PLACE_SZ) {
        float s = (PLACE_SZ - FOE_SZ_GAME + dz) / (PLACE_SZ - FOE_SZ_GAME + NEAR_DZ);

        if (s > 0.0f) {
            p[2] = PLACE_SZ - (PLACE_SZ - p[2]) / s;
        }
    }
    if (p[2] >= 0.0f || k <= 0.0f) {
        return;
    }
    p[2] /= k;
    t = -p[2] / -FOE_SZ_GAME;
    p[1] -= dy * place_minf(t, 1.0f);
}

void bmap_place_view_live(BmapScene *s, const BmapIntro *cam, const float trainer_foe[3],
                          const float trainer_own[3])
{
    if (s != NULL && s->view_set) {
        s->cam = *cam;
        memcpy(s->trainer_foe, trainer_foe, sizeof s->trainer_foe);
        memcpy(s->trainer_own, trainer_own, sizeof s->trainer_own);
    }
}

int bmap_place_view_set(const BmapScene *s)
{
    int i;

    if (s == NULL || !s->view_set) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        if (s->trainer_foe[i] != 0.0f || s->trainer_own[i] != 0.0f) {
            return 1;
        }
    }
    return !bmap_intro_none(&s->cam);
}

void bmap_battle_camera(float eye[3], float target[3], const BmapScene *s)
{
    float w;

    if (s == NULL) {
        return;
    }

    bmap_battle_warp(eye, s->foe_dy, s->foe_dz);
    bmap_battle_warp(target, s->foe_dy, s->foe_dz);
    w = bmap_intro_progress(eye);               /* before the command camera's change */
    if (s->view_set) {
        bmap_camera_view(eye, target, &s->cam, 1.0f - w);   /* the intro's camera is its own */
    }
    intro_shift(eye, target, &s->intro, w);
}
