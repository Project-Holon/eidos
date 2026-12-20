/*
 * engine/world/remade/box/close.c -- `close=1`: the sides a box lacks.
 *
 * A box the map draws with some of its sides only (a low wooden partition by a
 * doorway: its top and one long side): each side it lacks (west, east, north,
 * south, top; the bottom stands on the floor) is added over the box's whole
 * side, in the picture of a side it has, the opposite side's if it has it, else
 * a neighbour's, carried on along the side's own across (as `bandw` carries a
 * wall's picture round a corner), in that side's light.
 */

#include "box.h"

/* The box lo..hi of these faces: its side `only` (0 west, 1 east, 2 north, 3 south, 4 top; -1: every side) drawn over
 * when its faces cover less than `least` of it; in the picture of a side it has, or in `plain`. */
void box_close_side(const RmBatch *b, unsigned nb, const double lo[3], const double hi[3], int only, double least,
                           const Plain *plain, RmOut *out)
{
    static const int sax[5] = { 0, 0, 2, 2, 1 }, ssg[5] = { -1, 1, -1, 1, 1 };
    double cover[5] = { 0, 0, 0, 0, 0 }, best[5] = { 0, 0, 0, 0, 0 };
    const RmTri *src[5] = { NULL, NULL, NULL, NULL, NULL };
    unsigned bi, i;
    int s, k;

    /* the sides it has: their faces' area, and the biggest face (its picture) */
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && b[bi].tex >= 0 && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            double e1[3], e2[3], n[3], a;

            for (k = 0; k < 3; k++) {
                e1[k] = (double)t->p[1][k] - t->p[0][k];
                e2[k] = (double)t->p[2][k] - t->p[0][k];
            }
            rm_cross(e1, e2, n);
            a = rm_norm(n) / 2.0;
            for (s = 0; s < 5 && a > 1e-6; s++) {
                const double plane = ssg[s] > 0 ? hi[sax[s]] : lo[sax[s]];

                if (n[sax[s]] * ssg[s] > 0.98 && fabs(t->p[0][sax[s]] - plane) < 0.2 && fabs(t->p[1][sax[s]] - plane) < 0.2 &&
                    fabs(t->p[2][sax[s]] - plane) < 0.2) {
                    cover[s] += a;
                    if (a > best[s]) {
                        best[s] = a;
                        src[s] = t;
                    }
                }
            }
        }
    }
    for (s = 0; s < 5; s++) {
        const int ax = sax[s], h = ax == 0 ? 2 : 0, o2 = ax == 1 ? 2 : 1;    /* (the side's across, and its up or depth) */
        const double side = (hi[h] - lo[h]) * (hi[o2] - lo[o2]);
        const RmTri *t = NULL;
        int sh, so;

        if ((only >= 0 && s != only) || side < 1.0 || cover[s] >= least * side) {
            continue;
        }
        /* its picture: the opposite side's, else the biggest neighbour's (a top only from a top) */
        if (ax != 1 && src[s ^ 1] != NULL) {
            t = src[s ^ 1];
        }
        if (ax != 1 && t == NULL) {
            double big = 0.0;

            for (k = 0; k < 4; k++) {
                if (src[k] != NULL && best[k] > big) {
                    big = best[k];
                    t = src[k];
                }
            }
        }
        if (t == NULL) {
            continue;
        }
        {
            /* the picture's place as a function of (across, up) on the source face: its own across (z for a west or
             * east face, x for a north or south one), up y; a top: (x, z) */
            double sn[3], e1[3], e2[3], m[2][3], q[4][3], uv[4][2], out_n[3] = { 0, 0, 0 };
            double x0, y0, x1, y1, x2, y2, det;
            int j;

            for (k = 0; k < 3; k++) {
                e1[k] = (double)t->p[1][k] - t->p[0][k];
                e2[k] = (double)t->p[2][k] - t->p[0][k];
            }
            rm_cross(e1, e2, sn);
            rm_norm(sn);
            sh = fabs(sn[1]) > 0.9 ? 0 : fabs(sn[0]) > 0.9 ? 2 : 0;
            so = fabs(sn[1]) > 0.9 ? 2 : 1;
            x0 = t->p[0][sh]; y0 = t->p[0][so];
            x1 = t->p[1][sh] - x0; y1 = t->p[1][so] - y0;
            x2 = t->p[2][sh] - x0; y2 = t->p[2][so] - y0;
            det = x1 * y2 - x2 * y1;
            if (fabs(det) < 1e-9) {
                continue;
            }
            for (k = 0; k < 2; k++) {
                const double d1 = (double)t->uv[1][k] - t->uv[0][k], d2 = (double)t->uv[2][k] - t->uv[0][k];

                m[k][0] = (d1 * y2 - d2 * y1) / det;
                m[k][1] = (d2 * x1 - d1 * x2) / det;
                m[k][2] = t->uv[0][k] - m[k][0] * x0 - m[k][1] * y0;
            }
            for (j = 0; j < 4; j++) {
                const double a = (j == 1 || j == 2) ? hi[h] : lo[h], u = j >= 2 ? hi[o2] : lo[o2];

                q[j][ax] = ssg[s] > 0 ? hi[ax] : lo[ax];
                q[j][h] = a;
                q[j][o2] = u;
                uv[j][0] = m[0][0] * a + m[0][1] * u + m[0][2];
                uv[j][1] = m[1][0] * a + m[1][1] * u + m[1][2];
            }
            out_n[ax] = ssg[s];
            {
                double f1[3], f2[3], fn[3];

                for (k = 0; k < 3; k++) {
                    f1[k] = q[1][k] - q[0][k];
                    f2[k] = q[2][k] - q[0][k];
                }
                rm_cross(f1, f2, fn);
                const unsigned char *rgb = plain != NULL && plain->on ? plain->rgb : t->rgb;

                if (plain != NULL && plain->on) {
                    for (j = 0; j < 4; j++) {
                        uv[j][0] = plain->uv[0];
                        uv[j][1] = plain->uv[1];
                    }
                }
                if (rm_dot(fn, out_n) >= 0.0) {
                    rm_tri(out, t->id, -1, 1, rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
                    rm_tri(out, t->id, -1, 1, rgb, q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
                } else {
                    rm_tri(out, t->id, -1, 1, rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
                    rm_tri(out, t->id, -1, 1, rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
                }
            }
        }
    }
}

void box_close(const RmBatch *b, unsigned nb, double least, RmOut *out)
{
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
    unsigned bi, i;
    int k;

    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            for (k = 0; k < 9; k++) {
                const double v = b[bi].tri[i].p[k / 3][k % 3];

                lo[k % 3] = v < lo[k % 3] ? v : lo[k % 3];
                hi[k % 3] = v > hi[k % 3] ? v : hi[k % 3];
            }
        }
    }
    if (lo[0] <= hi[0]) {
        box_close_side(b, nb, lo, hi, -1, least, NULL, out);
    }
}
