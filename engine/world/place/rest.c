/*
 * engine/world/place/rest.c -- objects that hang a little over the ground set down
 * on it.
 */

#include "place.h"

/*
 * research: a completed body that rests on the floor (a completion piece of
 * kind 2: bit 30 of its corners' object number).  The map holds its flat
 * picture at some height over the floor, another in every room; the body is
 * made from that picture and so hangs as high.  Each such body (the pieces of
 * one object) is moved down, or up, as a whole until its lowest corner is on
 * the highest level surface of the map under its middle: one at most
 * REST_MAX_H under its foot, and under its top.  In map units, before the
 * placement.
 */
#define REST_MAX_H 10.0f

void bmap_rest_bodies(BmapScene *s)
{
    typedef struct { unsigned obj; float lo, hi, x0, x1, z0, z1, best; int sheet; } Body;
    Body *b = NULL;
    unsigned nb = 0, cap = 0, i, j, last = 0;

    for (i = 0; i < s->nv; i++) {
        const BmapVertex *v = &s->v[i];

        if ((v->obj & 0xC0000000u) != 0xC0000000u) {
            continue;
        }
        if (nb == 0 || b[last].obj != v->obj) {
            for (j = 0; j < nb && b[j].obj != v->obj; j++) {
            }
            if (j == nb) {
                if (nb == cap) {
                    Body *nw = (Body *)realloc(b, (cap = cap ? cap * 2 : 16) * sizeof *b);

                    if (nw == NULL) {
                        free(b);
                        return;
                    }
                    b = nw;
                }
                b[nb].obj = v->obj;
                b[nb].lo = b[nb].x0 = b[nb].z0 = 1e30f;
                b[nb].hi = b[nb].x1 = b[nb].z1 = b[nb].best = -1e30f;
                b[nb].sheet = 0;        /* (it was left as the memory held it: a body lifted a hair over the floor or not, by chance) */
                nb++;
            }
            last = j;
        }
        b[last].lo = place_minf(b[last].lo, v->y);
        b[last].hi = place_maxf(b[last].hi, v->y);
        b[last].x0 = place_minf(b[last].x0, v->x);
        b[last].x1 = place_maxf(b[last].x1, v->x);
        b[last].z0 = place_minf(b[last].z0, v->z);
        b[last].z1 = place_maxf(b[last].z1, v->z);
    }
    if (nb == 0) {
        free(b);
        return;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        unsigned t;

        if (d->billboard || d->translucent || d->first + d->count > s->nv) {
            continue;                   /* (a picture, a see-through sheet, a shadow: nothing rests on it) */
        }
        for (t = d->first; t + 2 < d->first + d->count; t += 3) {
            const BmapVertex *u = &s->v[t];

            if ((u->obj & 0x80000000u) || !level_tri(u)) {
                continue;
            }
            for (j = 0; j < nb; j++) {
                float cx = (b[j].x0 + b[j].x1) / 2.0f, cz = (b[j].z0 + b[j].z1) / 2.0f;

                if (u->y > b[j].best && u->y < b[j].hi - 0.05f && u->y >= b[j].lo - REST_MAX_H && in_tri_xz(u, cx, cz)) {
                    b[j].best = u->y;
                }
            }
        }
    }
    /* a body whose foot is a level sheet (a table's shadow on the floor): it lies a hair over the floor */
    last = 0;
    for (i = 0; i + 2 < s->nv; i += 3) {
        const BmapVertex *v = &s->v[i];

        if ((v->obj & 0xC0000000u) != 0xC0000000u || !level_tri(v)) {
            continue;
        }
        if (b[last].obj != v->obj) {
            for (last = 0; last < nb && b[last].obj != v->obj; last++) {
            }
            if (last == nb) {
                last = 0;
                continue;
            }
        }
        if (v->y < b[last].lo + 0.01f) {
            b[last].sheet = 1;
        }
    }
    last = 0;
    for (i = 0; i < s->nv; i++) {
        BmapVertex *v = &s->v[i];

        if ((v->obj & 0xC0000000u) != 0xC0000000u) {
            continue;
        }
        if (b[last].obj != v->obj) {
            for (last = 0; b[last].obj != v->obj; last++) {
            }
        }
        if (b[last].best > -1e29f) {
            /* (a flat sheet lies a hair over the floor, as a floor picture does, so it still draws over it) */
            v->y += b[last].best - b[last].lo + (b[last].sheet || b[last].hi - b[last].lo < 0.01f ? DECAL_LIFT : 0.0f);
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        for (j = 0; j < nb; j++) {
            fprintf(stderr, "bmap: resting body %u: foot %.2f, floor %.2f\n", b[j].obj & 0x3FFFFFFFu, b[j].lo, b[j].best);
        }
    }
    free(b);
}
