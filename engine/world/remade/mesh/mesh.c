/*
 * engine/world/remade/mesh/mesh.c -- a map chunk's own mesh (a room: its floor, its
 * walls, the furniture drawn into it) remade piece by piece.
 *
 * A room's mesh is one model, made for the field's steep camera: a wall the
 * camera never faced is not there, a seat is a picture on the floor, a
 * console a card leaning back.  Each piece is the job of a builder the
 * standing models already have, so the settings are a list of builders, each
 * on a box of the room:
 *
 *     NAME[@X0:X1:Y0:Y1:Z0:Z1][|SETTINGS];NAME...
 *
 * NAME is tower, cushion, box, lower (the box's triangles moved down: `by`), fold (a sheet's folded corner laid
 * on it and given sides) or settle (every piece set down
 * onto what is under it; last); the box (the mesh's own space) takes the
 * triangles wholly inside it (no box: the whole room); SETTINGS are that
 * builder's own, as it takes them for a standing model.  Each builder sees
 * only its box, so a cushion's picture is a cushion's picture, not a room.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../remade.h"
#include "mesh.h"

#define MESH_PARTS 16

static RmBuild *mesh_builder(const char *name)
{
    if (strcmp(name, "tower") == 0) {
        return rm_tower;
    }
    if (strcmp(name, "cushion") == 0) {
        return rm_cushion;
    }
    if (strcmp(name, "box") == 0) {
        return rm_box;
    }
    if (strcmp(name, "lower") == 0) {
        return rm_lower;
    }
    if (strcmp(name, "settle") == 0) {
        return rm_settle;
    }
    if (strcmp(name, "fold") == 0) {
        return rm_fold;
    }
    if (strcmp(name, "turned") == 0) {
        return rm_turned;
    }
    if (strcmp(name, "rock") == 0) {
        return rm_rock;
    }
    if (strcmp(name, "hedge") == 0) {
        return rm_hedge;
    }
    if (strcmp(name, "cup") == 0) {
        return rm_cup;
    }
    if (strcmp(name, "plate") == 0) {
        return rm_plate;
    }
    if (strcmp(name, "candle") == 0) {
        return rm_candle;
    }
    if (strcmp(name, "skirt") == 0) {
        return rm_skirt;
    }
    if (strcmp(name, "stake") == 0) {
        return rm_stake;
    }
    if (strcmp(name, "driftwood") == 0) {
        return rm_driftwood;
    }
    return NULL;
}

/* v turned `deg` degrees about the unit axis a through c (Rodrigues); `dir`: a direction (no c). */
static void tip_point(const double a[3], double deg, const double c[3], const float in[3], float o[3], int dir)
{
    const double r = deg * 3.14159265358979 / 180.0, cs = cos(r), sn = sin(r);
    double v[3], kv[3], d;
    int k;

    for (k = 0; k < 3; k++) {
        v[k] = (double)in[k] - (dir ? 0.0 : c[k]);
    }
    rm_cross(a, v, kv);
    d = rm_dot(a, v);
    for (k = 0; k < 3; k++) {
        o[k] = (float)(v[k] * cs + kv[k] * sn + a[k] * d * (1.0 - cs) + (dir ? 0.0 : c[k]));
    }
}

/* One builder on the triangles of the box `bx` (NULL: all of them).  `tip=AX:AY:AZ:DEG:CX:CY:CZ` (a thing knocked
 * over, a builder made for it standing: the potted plant lying on its side): the triangles are turned -DEG about the
 * axis through (CX, CY, CZ) first, so the thing stands as the builder knows it, and what it makes is turned +DEG
 * back, so it lies where the thing lies. */
static void mesh_part(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, RmBuild *fn, const double *bx,
                      const char *opt, RmOut *out)
{
    RmBatch *sb;
    RmTri *st;
    unsigned i, j, k, total = 0, nsb = 0, at = 0;
    double tip[7];
    int tipped = 0;

    {
        char tb[160];

        if (rm_opt(opt, "tip", tb, sizeof tb) != NULL
            && sscanf(tb, "%lf:%lf:%lf:%lf:%lf:%lf:%lf", &tip[0], &tip[1], &tip[2], &tip[3], &tip[4], &tip[5], &tip[6]) == 7
            && rm_norm(tip) > 1e-9 && bx != NULL) {
            tipped = 1;
        }
    }
    if (bx == NULL) {
        fn(b, nb, tex, ntex, opt, out);
        return;
    }
    for (i = 0; i < nb; i++) {
        total += b[i].n;
    }
    sb = (RmBatch *)calloc(nb ? nb : 1u, sizeof *sb);
    st = (RmTri *)calloc(total ? total : 1u, sizeof *st);
    if (sb == NULL || st == NULL) {
        free(sb);
        free(st);
        out->fail = 1;
        return;
    }
    for (i = 0; i < nb; i++) {
        unsigned first = at;

        for (j = 0; j < b[i].n; j++) {
            const RmTri *t = &b[i].tri[j];
            int in = 1;

            for (k = 0; k < 3u && in; k++) {
                in = t->p[k][0] >= bx[0] - 0.05 && t->p[k][0] <= bx[1] + 0.05 && t->p[k][1] >= bx[2] - 0.05 &&
                     t->p[k][1] <= bx[3] + 0.05 && t->p[k][2] >= bx[4] - 0.05 && t->p[k][2] <= bx[5] + 0.05;
            }
            if (in) {
                st[at] = *t;
                if (tipped) {
                    for (k = 0; k < 3u; k++) {
                        tip_point(tip, -tip[3], &tip[4], t->p[k], st[at].p[k], 0);
                    }
                }
                at++;
            }
        }
        if (at > first) {
            sb[nsb] = b[i];
            sb[nsb].tri = &st[first];
            sb[nsb].n = at - first;
            nsb++;
        }
    }
    if (nsb > 0) {
        const unsigned made = out->ntri;

        fn(sb, nsb, tex, ntex, opt, out);
        if (tipped) {
            for (i = made; i < out->ntri; i++) {
                RmNew *t = &out->tri[i];
                float q[3];

                for (k = 0; k < 3u; k++) {
                    tip_point(tip, tip[3], &tip[4], t->p[k], q, 0);
                    t->p[k][0] = q[0]; t->p[k][1] = q[1]; t->p[k][2] = q[2];
                }
                tip_point(tip, tip[3], &tip[4], t->n, q, 1);
                t->n[0] = q[0]; t->n[1] = q[1]; t->n[2] = q[2];
            }
        }
    }
    free(sb);
    free(st);
}

void rm_mesh(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const char *p = opt;

    while (p != NULL && *p != '\0') {
        const char *end = strchr(p, ';');
        size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        char part[4096], name[16], *set, *at;   /* (a room's walls: a tower part of many bands) */
        double bx[6];
        int has_box = 0;
        RmBuild *fn;

        if (len >= sizeof part) {
            len = sizeof part - 1u;
        }
        memcpy(part, p, len);
        part[len] = '\0';
        set = strchr(part, '|');
        if (set != NULL) {
            *set++ = '\0';
        }
        at = strchr(part, '@');
        if (at != NULL) {
            *at++ = '\0';
            has_box = sscanf(at, "%lf:%lf:%lf:%lf:%lf:%lf", &bx[0], &bx[1], &bx[2], &bx[3], &bx[4], &bx[5]) == 6;
        }
        snprintf(name, sizeof name, "%.15s", part);
        fn = mesh_builder(name);
        if (fn != NULL && (at == NULL || has_box)) {
            const unsigned made = out->ntri;
            const clock_t t0 = clock();

            out->seal_from = made;      /* (a part seals what it made itself only) */
            mesh_part(b, nb, tex, ntex, fn, has_box ? bx : NULL, set != NULL ? set : "", out);
            out->seal_from = 0;
            if (getenv("RM_MESH_TIME") != NULL) {         /* research: where the time goes */
                fprintf(stderr, "mesh: %s%s %.0f ms, %u new\n", name, has_box ? "@box" : "",
                        1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC, out->ntri - made);
            }
            if (fn == rm_lower && has_box) {
                /* (the parts the earlier builders made in the box go down with it: a bed's new side, its seal) */
                const double by = rm_optf(set != NULL ? set : "", "by", 0.0);
                unsigned i, k, a;

                for (i = 0; i < made; i++) {
                    RmNew *t = &out->tri[i];
                    int in = 1;

                    for (k = 0; k < 3u && in; k++) {
                        in = t->p[k][0] >= bx[0] - 0.05 && t->p[k][0] <= bx[1] + 0.05 && t->p[k][1] >= bx[2] - 0.05 &&
                             t->p[k][1] <= bx[3] + 0.05 && t->p[k][2] >= bx[4] - 0.05 && t->p[k][2] <= bx[5] + 0.05;
                    }
                    if (in) {
                        for (a = 0; a < 3u; a++) {
                            t->p[a][1] = (float)(t->p[a][1] - by);
                        }
                    }
                }
            }
        }
        p = end != NULL ? end + 1 : NULL;
    }
}
