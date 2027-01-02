/*
 * engine/world/map/repair/water_pictures.c -- the picture under a pond carried on to the
 * pond's banks.
 */

#include "../map.h"

/*
 * The picture under the water goes on under the ground beside it.
 *
 * A pond is a see-through sheet over a hole in the ground, and well under it
 * (24 to 40 units in Pinwheel Forest) lies the picture of the sky it shows,
 * a level sheet as large as its part of the map: the textures the map's
 * makers named mizu_sita ("under the water").  The field's steep camera
 * always meets it.  The battle's low camera looks in under the pond's far
 * shore and past the picture's end, and the water had two colours with a
 * straight edge between them.  So the picture is continued, as it is laid,
 * into the cells beside it that the map's own floor covers, or water with
 * no ground of its own under it (another part of the pond); not where there
 * is neither, nor under water that has a bed (the sea), nor where another
 * floor lies under the picture (below a bridge, at a cliff's foot): it would
 * show there.  Where it ends for
 * good (the map's end) it stands up to just under the ground, seen from its
 * own side alone: a line of sight in under the last of the ground meets it.
 */
#define WPIC_CELL 64.0f
#define WPIC_STEPS 12               /* cells past its end: 768 map units */
#define WPIC_SAMPLE 16.0f
#define WPIC_DEEP 48.0f             /* the floor over it: at most this far up (the maps' ponds: 24 to 40) */

int bmap_spread_water_pictures(Ctx *c)
{
    const size_t ntri = c->ntag;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, *top = NULL, *wet = NULL, *low = NULL;
    int *src = NULL, *dist = NULL, *queue = NULL, gw, gh, sw, sh, n, head = 0, tail = 0, rc = 0, made = 0, k;
    size_t i, npic = 0;

    if (getenv("BMAP_NO_WATERSKY") != NULL) {
        return 0;
    }
    for (i = 0; i < ntri; i++) {
        if (water_picture(c, i)) {
            const BmapVertex *v = &c->v[i * 3u];

            npic++;
            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], v[k].x); hi[0] = fmaxf(hi[0], v[k].x);
                lo[1] = fminf(lo[1], v[k].z); hi[1] = fmaxf(hi[1], v[k].z);
            }
        }
    }
    if (npic == 0u) {
        return 0;
    }
    for (k = 0; k < 2; k++) {
        lo[k] = (floorf(lo[k] / WPIC_CELL) - (float)WPIC_STEPS) * WPIC_CELL;
        hi[k] = (ceilf(hi[k] / WPIC_CELL) + (float)WPIC_STEPS) * WPIC_CELL;
    }
    gw = (int)((hi[0] - lo[0]) / WPIC_CELL + 0.5f);
    gh = (int)((hi[1] - lo[1]) / WPIC_CELL + 0.5f);
    n = gw * gh;
    sw = (int)((hi[0] - lo[0]) / WPIC_SAMPLE + 0.5f);
    sh = (int)((hi[1] - lo[1]) / WPIC_SAMPLE + 0.5f);
    if (n <= 0 || n > 1 << 20) {
        return 0;
    }
    src = (int *)malloc((size_t)n * sizeof *src);
    dist = (int *)calloc((size_t)n, sizeof *dist);
    queue = (int *)malloc((size_t)n * sizeof *queue);
    top = (float *)malloc((size_t)sw * (size_t)sh * sizeof *top);
    wet = (float *)malloc((size_t)sw * (size_t)sh * sizeof *wet);
    low = (float *)malloc((size_t)sw * (size_t)sh * sizeof *low);
    if (src == NULL || dist == NULL || queue == NULL || top == NULL || wet == NULL || low == NULL) {
        rc = -1;
        goto out;
    }
    for (k = 0; k < n; k++) {
        src[k] = -1;
    }
    for (k = 0; k < sw * sh; k++) {
        top[k] = wet[k] = -1e30f;
        low[k] = 1e30f;
    }
    /* the map's own solid ground, and water, over each place (not the pictures themselves, nor a cut-out: leaves) */
    for (i = 0; i < ntri; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        const float y = fminf(v[0].y, fminf(v[1].y, v[2].y));
        const float e1x = v[1].x - v[0].x, e1y = v[1].y - v[0].y, e1z = v[1].z - v[0].z;
        const float e2x = v[2].x - v[0].x, e2y = v[2].y - v[0].y, e2z = v[2].z - v[0].z;
        const float nx = e1y * e2z - e1z * e2y, nny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
        float *over = t->translucent ? wet : top;
        int sx, sz;

        if (fabsf(nny) < 0.5f * sqrtf(nx * nx + nny * nny + nz * nz)) {     /* a wall, a cliff: no floor */
            continue;
        }
        if (t->bb != 0 || v[0].obj != 0u || water_picture(c, i) || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1]
            || tri_cutout(c, i)) {
            continue;
        }
        for (sz = (int)fmaxf(0.0f, (z0 - lo[1]) / WPIC_SAMPLE - 1.0f); sz < sh && lo[1] + ((float)sz + 0.5f) * WPIC_SAMPLE <= z1; sz++) {
            for (sx = (int)fmaxf(0.0f, (x0 - lo[0]) / WPIC_SAMPLE - 1.0f); sx < sw && lo[0] + ((float)sx + 0.5f) * WPIC_SAMPLE <= x1; sx++) {
                if ((y > over[sz * sw + sx] || (!t->translucent && y < low[sz * sw + sx]))
                    && level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, lo[0] + ((float)sx + 0.5f) * WPIC_SAMPLE,
                                  lo[1] + ((float)sz + 0.5f) * WPIC_SAMPLE)) {
                    over[sz * sw + sx] = fmaxf(over[sz * sw + sx], y);
                    if (!t->translucent) {
                        low[sz * sw + sx] = fminf(low[sz * sw + sx], y);
                    }
                }
            }
        }
    }
    for (i = 0; i < ntri; i++) {
        if (water_picture(c, i)) {
            const BmapVertex *v = &c->v[i * 3u];

            for (k = 0; k < n; k++) {
                const float x = lo[0] + ((float)(k % gw) + 0.5f) * WPIC_CELL, z = lo[1] + ((float)(k / gw) + 0.5f) * WPIC_CELL;

                if ((src[k] < 0 || c->v[(size_t)src[k] * 3u].y < v[0].y)
                    && level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, x, z)) {
                    src[k] = (int)i;
                }
            }
        }
    }
    for (k = 0; k < n; k++) {
        if (src[k] >= 0) {
            queue[tail++] = k;
        }
    }
    while (head < tail && rc == 0) {
        const int at = queue[head++];
        int d;

        for (d = 0; d < 4 && rc == 0; d++) {
            const int x = at % gw + (d == 0 ? 1 : d == 1 ? -1 : 0), z = at / gw + (d == 2 ? 1 : d == 3 ? -1 : 0), to = z * gw + x;
            BmapVertex ref[3], bv[3], q[4];
            TriTag tag;
            float wp[3][3], ax, az, bx, bz, det, ny, y, wall;
            const int in = x >= 0 && z >= 0 && x < gw && z < gh;
            int sx, sz, whole = in && dist[at] < WPIC_STEPS, e, tri;

            if (in && src[to] >= 0) {
                continue;
            }
            memcpy(ref, &c->v[(size_t)src[at] * 3u], sizeof ref);
            tag = c->tag[src[at]];
            y = ref[0].y;
            for (sz = z * 4; whole && sz < z * 4 + 4; sz++) {
                for (sx = x * 4; sx < x * 4 + 4; sx++) {
                    whole &= (top[sz * sw + sx] > y + 2.0f && low[sz * sw + sx] > y + 2.0f && top[sz * sw + sx] <= y + WPIC_DEEP)
                             || (top[sz * sw + sx] < -1e29f && wet[sz * sw + sx] > y + 2.0f && wet[sz * sw + sx] <= y + WPIC_DEEP);
                }
            }
            if (whole) {
                src[to] = src[at];
                dist[to] = dist[at] + 1;
                queue[tail++] = to;
            }
            ax = ref[1].x - ref[0].x; az = ref[1].z - ref[0].z;
            bx = ref[2].x - ref[0].x; bz = ref[2].z - ref[0].z;
            det = ax * bz - bx * az;
            ny = az * bx - ax * bz;
            if (!whole) {
                /* the wall: the lowest of the ground over this cell's side of the edge is its top (none there: no wall) */
                float up = 1e30f;
                int nothing = in;

                for (sz = z * 4; nothing && sz < z * 4 + 4; sz++) {
                    for (sx = x * 4; sx < x * 4 + 4; sx++) {
                        nothing &= top[sz * sw + sx] < -1e29f && wet[sz * sw + sx] < -1e29f;
                    }
                }
                if (!nothing) {
                    continue;               /* (the map goes on there) */
                }
                for (sz = at / gw * 4; sz < at / gw * 4 + 4; sz++) {
                    for (sx = at % gw * 4; sx < at % gw * 4 + 4; sx++) {
                        const int side = d == 0 ? sx == at % gw * 4 + 3 : d == 1 ? sx == at % gw * 4 : d == 2 ? sz == at / gw * 4 + 3 : sz == at / gw * 4;

                        if (side) {
                            const float t = top[sz * sw + sx] > -1e29f ? top[sz * sw + sx] : wet[sz * sw + sx];

                            up = fminf(up, t);
                        }
                    }
                }
                if (up < y + 2.5f || up > y + WPIC_DEEP) {
                    continue;
                }
                wall = up - 0.5f - y;
            } else {
                wall = 0.0f;
            }
            for (e = 0; e < 4; e++) {
                /* (a wall's corners: the edge's two ends on the picture, then the same two up; its picture goes on as if level) */
                const float ex = lo[0] + (float)(at % gw + (d == 0)) * WPIC_CELL, ez = lo[1] + (float)(at / gw + (d == 2)) * WPIC_CELL;
                const float px = whole ? lo[0] + (float)(x + (e == 1 || e == 2)) * WPIC_CELL : d < 2 ? ex : ex + (float)(e == 1 || e == 2) * WPIC_CELL;
                const float pz = whole ? lo[1] + (float)(z + (e >= 2)) * WPIC_CELL : d < 2 ? ez + (float)(e == 1 || e == 2) * WPIC_CELL : ez;
                const float out = !whole && e >= 2 ? wall : 0.0f;
                const float dx = px + (d == 0 ? out : d == 1 ? -out : 0.0f) - ref[0].x, dz = pz + (d == 2 ? out : d == 3 ? -out : 0.0f) - ref[0].z;
                const float s1 = (dx * bz - bx * dz) / det, s2 = (ax * dz - dx * az) / det;

                q[e] = ref[0];
                q[e].x = px;
                q[e].y = y + out;
                q[e].z = pz;
                q[e].u = ref[0].u + s1 * (ref[1].u - ref[0].u) + s2 * (ref[2].u - ref[0].u);
                q[e].v = ref[0].v + s1 * (ref[1].v - ref[0].v) + s2 * (ref[2].v - ref[0].v);
            }
            for (tri = 0; tri < 2 && rc == 0; tri++) {
                float e1x, e1z, e2x, e2z, face;

                bv[0] = q[0]; bv[1] = q[1 + tri]; bv[2] = q[2 + tri];
                e1x = bv[1].x - bv[0].x; e1z = bv[1].z - bv[0].z;
                e2x = bv[2].x - bv[0].x; e2z = bv[2].z - bv[0].z;
                if (whole) {                    /* facing as the picture it continues */
                    face = e1z * e2x - e1x * e2z;
                } else {                        /* (a wall: facing back over the picture) */
                    const float e1y = bv[1].y - bv[0].y, e2y = bv[2].y - bv[0].y;

                    face = (e1y * e2z - e1z * e2y) * (d == 0 ? -1.0f : d == 1 ? 1.0f : 0.0f)
                           + (e1x * e2y - e1y * e2x) * (d == 2 ? -1.0f : d == 3 ? 1.0f : 0.0f);
                }
                if (face * ny < 0.0f) {
                    BmapVertex t = bv[1];

                    bv[1] = bv[2];
                    bv[2] = t;
                }
                for (k = 0; k < 3; k++) {
                    wp[k][0] = bv[k].x; wp[k][1] = bv[k].y; wp[k][2] = bv[k].z;
                }
                rc = bmap_add_tri(c, bv, &tag, (const float (*)[3])wp, 0, 0);
                made++;
            }
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: pictures under the water: %u triangles, %d added\n", (unsigned)npic, made);
    }
out:
    free(src);
    free(dist);
    free(queue);
    free(top);
    free(wet);
    free(low);
    return rc;
}
