/*
 * engine/world/remade/mesh/fold.c -- `fold`: a sheet's folded corner laid on it
 * and given sides.
 */

#include <math.h>
#include <stdlib.h>

#include "../remade.h"
#include "mesh.h"

/* `fold|rise=R,shade=S`: a sheet with a corner folded over itself (a rug knocked about).  The map draws the folded
 * corner as a sheet without thickness that hangs over the sheet (2 units up, joined to it at one end of the fold
 * line only): a picture for the field's steep camera, a sheet in the air for a battle's low one.  In the box:
 *   - a folded sheet is a piece (triangles of one draw joined at their corners) with a level upward face at the
 *     box's lowest height and corners higher than it: the faces at that height are the sheet, the others its folded
 *     corner (a shadow sheet in the box, a thing that stands on the sheet are pieces of their own and stay);
 *   - the folded corner is laid on the sheet: the height of each of its corners over the sheet is scaled so that
 *     the highest lies R over it (0, the default: the heights stay the map's);
 *   - every edge of the folded corner's upward faces that no other of them shares (the fold line, the free edges)
 *     gets a side down to the sheet, looking out, in the pixels along that edge stretched downward, S darker
 *     (default 0.8): a plate's rim (plate.c) under a face that is not level.
 * What it makes is its source triangle's: `settle` after it takes it down with the sheet. */
typedef struct {
    const RmTri *t;
    unsigned bat;
    double y[3];                /* its corners' heights as laid */
    int up, raised;
} FdTri;

void rm_fold(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double rise = rm_optf(opt, "rise", 0.0), shade = rm_optf(opt, "shade", 0.8);
    double ymin = 1e30;
    unsigned total = 0, n = 0, i, j, k, *par;
    unsigned char *foot, *high;
    double *top;
    FdTri *f;

    (void)tex;
    (void)ntex;
    for (i = 0; i < nb; i++) {
        total += b[i].n;
    }
    if (total == 0) {
        return;
    }
    f = (FdTri *)calloc(total, sizeof *f);
    par = (unsigned *)calloc(total, sizeof *par);
    foot = (unsigned char *)calloc(total, 1);
    high = (unsigned char *)calloc(total, 1);
    top = (double *)calloc(total, sizeof *top);
    if (f == NULL || par == NULL || foot == NULL || high == NULL || top == NULL) {
        out->fail = 1;
        goto done;
    }
    for (i = 0; i < nb; i++) {
        for (j = 0; j < b[i].n; j++) {
            const RmTri *t = &b[i].tri[j];
            double e1[3], e2[3], nn[3], l;

            for (k = 0; k < 3; k++) {
                e1[k] = t->p[1][k] - t->p[0][k];
                e2[k] = t->p[2][k] - t->p[0][k];
                if (t->p[k][1] < ymin) {
                    ymin = t->p[k][1];
                }
            }
            rm_cross(e1, e2, nn);
            l = sqrt(rm_dot(nn, nn));
            f[n].t = t;
            f[n].bat = i;
            f[n].up = l > 1e-9 && nn[1] / l > 0.7;
            par[n] = n;
            n++;
        }
    }
    /* the pieces: triangles of one draw that share a corner */
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            int same = 0, a, c;

            if (f[i].bat != f[j].bat) {
                continue;
            }
            for (a = 0; a < 3 && !same; a++) {
                for (c = 0; c < 3 && !same; c++) {
                    same = fabs(f[i].t->p[a][0] - f[j].t->p[c][0]) < 0.05 && fabs(f[i].t->p[a][1] - f[j].t->p[c][1]) < 0.05 &&
                           fabs(f[i].t->p[a][2] - f[j].t->p[c][2]) < 0.05;
                }
            }
            if (same) {
                const unsigned ra = rm_root(par, i), rb = rm_root(par, j);

                if (ra != rb) {
                    par[ra] = rb;
                }
            }
        }
    }
    for (i = 0; i < n; i++) {
        const RmTri *t = f[i].t;
        const unsigned r = rm_root(par, i);
        const double hi = t->p[0][1] > t->p[1][1] ? (t->p[0][1] > t->p[2][1] ? t->p[0][1] : t->p[2][1])
                                                  : (t->p[1][1] > t->p[2][1] ? t->p[1][1] : t->p[2][1]);

        f[i].raised = hi > ymin + 0.05;
        if (f[i].up && !f[i].raised) {
            foot[r] = 1;
        }
        if (f[i].raised) {
            high[r] = 1;
            if (hi - ymin > top[r]) {
                top[r] = hi - ymin;
            }
        }
    }
    /* the folded corner laid on the sheet */
    for (i = 0; i < n; i++) {
        const RmTri *t = f[i].t;
        const unsigned r = rm_root(par, i);
        const double s = rise > 0.0 && top[r] > 0.0 ? rise / top[r] : 1.0;

        f[i].raised = f[i].raised && foot[r] && high[r];
        for (k = 0; k < 3; k++) {
            f[i].y[k] = f[i].raised ? ymin + (t->p[k][1] - ymin) * s : t->p[k][1];
        }
        if (f[i].raised && s != 1.0) {
            double q[3][3], uv[3][2];
            const unsigned first = out->ntri;
            int cull = b[f[i].bat].cull, a;

            for (k = 0; k < out->ntwo; k++) {
                if (out->two[k] == t->id) {
                    cull = 0;
                }
            }
            for (a = 0; a < 3; a++) {
                q[a][0] = t->p[a][0];
                q[a][1] = f[i].y[a];
                q[a][2] = t->p[a][2];
                uv[a][0] = t->uv[a][0];
                uv[a][1] = t->uv[a][1];
            }
            rm_tri(out, t->id, -1, cull, t->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
            for (k = first; k < out->ntri; k++) {
                out->tri[k].lit = 1;
            }
            rm_drop(out, t->id);
        }
    }
    /* its sides: each edge of its upward faces that no other of them shares, down to the sheet */
    for (i = 0; i < n; i++) {
        const RmTri *t = f[i].t;
        int a;

        if (!f[i].raised || !f[i].up) {
            continue;
        }
        for (a = 0; a < 3; a++) {
            const int a1 = (a + 1) % 3;
            const float *p0 = t->p[a], *p1 = t->p[a1];
            double q[4][3], uv[4][2], out_n[3], c[3] = { 0, 0, 0 };
            unsigned char rgb[3];
            int shared = 0, m;

            if (f[i].y[a] <= ymin + 0.01 && f[i].y[a1] <= ymin + 0.01) {
                continue;               /* (on the sheet: no side) */
            }
            for (j = 0; j < n && !shared; j++) {
                int s0 = 0, s1 = 0;

                if (j == i || !f[j].raised || !f[j].up || rm_root(par, j) != rm_root(par, i)) {
                    continue;
                }
                for (m = 0; m < 3; m++) {
                    const float *o = f[j].t->p[m];

                    s0 |= fabs(o[0] - p0[0]) < 0.05 && fabs(o[1] - p0[1]) < 0.05 && fabs(o[2] - p0[2]) < 0.05;
                    s1 |= fabs(o[0] - p1[0]) < 0.05 && fabs(o[1] - p1[1]) < 0.05 && fabs(o[2] - p1[2]) < 0.05;
                }
                shared = s0 && s1;
            }
            if (shared) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                c[k] = ((double)t->p[0][k] + t->p[1][k] + t->p[2][k]) / 3.0;
                q[0][k] = p0[k];
                q[1][k] = p1[k];
                q[2][k] = p1[k];
                q[3][k] = p0[k];
                rgb[k] = (unsigned char)(t->rgb[k] * shade);
            }
            q[0][1] = f[i].y[a];
            q[1][1] = f[i].y[a1];
            q[2][1] = q[3][1] = ymin;
            uv[0][0] = uv[3][0] = t->uv[a][0];
            uv[0][1] = uv[3][1] = t->uv[a][1];
            uv[1][0] = uv[2][0] = t->uv[a1][0];
            uv[1][1] = uv[2][1] = t->uv[a1][1];
            /* (looking out of the face: across the edge, away from its middle) */
            out_n[0] = -((double)p1[2] - p0[2]);
            out_n[1] = 0.0;
            out_n[2] = (double)p1[0] - p0[0];
            if (((double)p0[0] - c[0]) * out_n[0] + ((double)p0[2] - c[2]) * out_n[2] < 0.0) {
                out_n[0] = -out_n[0];
                out_n[2] = -out_n[2];
            }
            /* (the corner of the quad that the side turns about: one whose edge end stands over the sheet, so
             * that an edge end on the sheet leaves one triangle and no empty one) */
            m = q[0][1] - ymin > 0.01 ? 0 : 1;
            for (k = 1; k <= 2; k++) {
                const int v1 = (m + k) % 4, v2 = (m + k + 1) % 4;
                double g1[3], g2[3], gn[3];
                int w;

                for (w = 0; w < 3; w++) {
                    g1[w] = q[v1][w] - q[m][w];
                    g2[w] = q[v2][w] - q[m][w];
                }
                rm_cross(g1, g2, gn);
                if (rm_dot(gn, gn) < 1e-10) {
                    continue;           /* (an edge end on the sheet: this half is empty) */
                }
                if (rm_dot(gn, out_n) >= 0.0) {
                    rm_tri(out, t->id, -1, 1, rgb, q[m], q[v1], q[v2], uv[m], uv[v1], uv[v2], 0, 0);
                } else {
                    rm_tri(out, t->id, -1, 1, rgb, q[m], q[v2], q[v1], uv[m], uv[v2], uv[v1], 0, 0);
                }
            }
        }
    }
done:
    free(f);
    free(par);
    free(foot);
    free(high);
    free(top);
}
