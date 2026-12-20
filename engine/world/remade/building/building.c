/*
 * engine/world/remade/building/building.c -- a building without a back.  The map's
 * houses have a front, two sides and a roof; the wall away from the field's
 * camera, and often the roof's far slope, are not in the model.
 *
 * A building's back is made, never copied from its front: the front has the
 * door.  What is made:
 *   1. The roof's far slope, where it is missing: a slope that looks south
 *      gets its twin on the other side of the ridge (a roof is alike on
 *      both sides of its ridge), unless a slope is there.
 *   2. The back wall: under every edge where the model ends at its north
 *      side (the roof's far eave, a gable's slope, a flat roof's rim) a
 *      wall goes down to the ground, where no wall stands.  It follows that
 *      edge in plan, so a round or an L-shaped house gets a back of its own
 *      shape, set in from the eave as far as the front wall is set in from
 *      the front eave, and it reaches up to the roof.
 *   The wall wears the building's own front, seen square on, without what
 *   belongs to the entrance: `erase` names those places for each building
 *   (a door, its posts, a sign), and each row there is plain wall from the
 *   front's own plain place `plain`.  Windows stay: a back has windows.
 *   Its inner side is dark, as a house is behind an open door.
 *
 * Settings: roof=0 (no roof twin), wall=0 (no back wall), shade (0.85: the
 * back wall's shade of the front's colours: it stands in the shade),
 * erase=X0:X1:Y0:Y1[:DX]+.. and plain=X (map units of the model's own space;
 * with DX a place takes the wall DX to its side: windows go on where a door was),
 * foot=Y (where the wall ends at the bottom: a house on posts), src=east
 * with span=Z0:Z1 (the picture is the east side's, that stretch of it laid
 * across the back: a tower's back is its side), lean=D (the wall's foot
 * stands D out, as the sides' feet do), flare=D (and D wider at each end),
 * twosided=1 (every upright wall from both sides: an open basin), small=0
 * (no closing of small pieces: chimneys, posts), sides=0 (no wall under an
 * eave that runs north-south: the model's own side walls stand set in under
 * the roof, a hut on posts), eaves=1 (each side wall carried up to the roof's
 * underside over it).
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "building.h"

/* The next of a setting's places ("a:b+a:b"), or NULL. */
char *bld_next(char *s)
{
    s = strchr(s, '+');
    return s != NULL ? s + 1 : NULL;
}

/* A triangle made here: to the output in colour `rgb`, and to the list, where it counts as one of the model. */
void bld_add(Building *h, Tr *t, const unsigned char rgb[3])
{
    double uv[3][2];
    int j;

    for (j = 0; j < 3; j++) {
        uv[j][0] = t->uv[j][0];
        uv[j][1] = t->uv[j][1];
    }
    rm_tri(h->out, t->id, -1, 1, rgb, t->p[0], t->p[1], t->p[2], uv[0], uv[1], uv[2], 0, 0);
    t->added = 1;
    h->tr[h->n++] = *t;
}

/* The model's triangles, without its camera-facing pictures, and the box they fill.  0: there are none. */
static int read_model(Building *h, const RmBatch *b, unsigned nb)
{
    unsigned bi, i, j, n = 0;
    int k;

    for (bi = 0; bi < nb; bi++) {
        n += b[bi].bb ? 0u : b[bi].n;
    }
    if (n == 0) {
        return 0;
    }
    h->tr = (Tr *)calloc((size_t)n * 3u, sizeof *h->tr);        /* (room for the triangles added) */
    if (h->tr == NULL) {
        h->out->fail = 1;
        return 0;
    }
    for (k = 0; k < 3; k++) {
        h->lo[k] = 1e30;
        h->hi[k] = -1e30;
    }
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *s = &b[bi].tri[i];
            Tr *t = &h->tr[h->n++];

            for (j = 0; j < 3; j++) {
                for (k = 0; k < 3; k++) {
                    t->p[j][k] = s->p[j][k];
                    h->lo[k] = s->p[j][k] < h->lo[k] ? s->p[j][k] : h->lo[k];
                    h->hi[k] = s->p[j][k] > h->hi[k] ? s->p[j][k] : h->hi[k];
                }
            }
            memcpy(t->uv, s->uv, sizeof t->uv);
            memcpy(t->rgb, s->rgb, sizeof t->rgb);
            t->id = s->id;
            t->bt = &b[bi];
            bld_tri_normal(t);
        }
    }
    h->n0 = h->n;
    h->ground = h->lo[1];
    return 1;
}

/* The back wall: where it stands, what it wears, its triangles. */
static void back_wall(Building *h)
{
    const unsigned first = h->out->ntri;
    const double shade = rm_optf(h->opt, "shade", 0.85);
    int k;

    h->ed = (Edge *)calloc((size_t)h->n * 3u, sizeof *h->ed);
    h->quad = (double (*)[4][3])malloc((size_t)h->n * 3u * sizeof *h->quad);
    h->qside = (unsigned char *)calloc((size_t)h->n * 3u, 1);
    if (h->ed == NULL || h->quad == NULL || h->qside == NULL) {
        h->out->fail = 1;
        return;
    }
    bld_open_edges(h);
    bld_front_setback(h);
    bld_side_walls(h);
    bld_drainpipes(h);
    bld_back_pieces(h);
    bld_fit_to_sides(h);
    bld_back_plane(h);
    if (h->nq == 0 || h->out->ntex >= 8 || !bld_picture(h)) {
        return;
    }
    h->src = h->tr[0].id;
    for (k = 0; k < 3; k++) {
        h->white[k] = (unsigned char)(255.0 * shade);
    }
    bld_wall(h);
    if (!h->out->fail && h->out->ntri != first) {
        h->out->tex[h->out->ntex].w = h->Wm;
        h->out->tex[h->out->ntex].h = h->Hm;
        h->out->tex[h->out->ntex].rgba = h->px;
        h->out->ntex++;
        h->px = NULL;                   /* (the output's now) */
    }
}

void rm_building(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    Building *h = (Building *)calloc(1, sizeof *h);

    if (h == NULL) {
        out->fail = 1;
        return;
    }
    h->tex = tex;
    h->ntex = ntex;
    h->opt = opt;
    h->out = out;
    if (read_model(h, b, nb)) {
        bld_loose_pieces(h);
        bld_walls_both_sides(h);
        if (rm_optf(opt, "roof", 1) != 0.0) {
            bld_roof_twin(h);
        }
        bld_door(h);
        bld_twin_band(h);
        bld_valley(h);
        bld_rim(h);
        if (rm_optf(opt, "wall", 1) != 0.0) {
            back_wall(h);
        }
        if (!out->fail) {
            rm_seal(b, nb, out, 0.7);
        }
    }
    free(h->tr);
    free(h->ed);
    free(h->quad);
    free(h->qside);
    free(h->px);
    free(h->ok);
    free(h);
}
