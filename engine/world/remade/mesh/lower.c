/*
 * engine/world/remade/mesh/lower.c -- `lower`: a box's triangles moved down.
 */

#include "../remade.h"
#include "mesh.h"

/* `lower|by=D`: the box's triangles moved down D units, each in its own picture and light (a table drawn into the
 * room standing on the floor the field showed, over a floor the mesh lays lower). */
void rm_lower(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double by = rm_optf(opt, "by", 0.0);
    unsigned i, j;

    (void)tex;
    (void)ntex;
    if (by == 0.0) {
        return;
    }
    for (i = 0; i < nb; i++) {
        for (j = 0; j < b[i].n; j++) {
            const RmTri *t = &b[i].tri[j];
            double p[3][3], uv[3][2];
            unsigned first = out->ntri, k;
            int a;

            for (a = 0; a < 3; a++) {
                p[a][0] = t->p[a][0];
                p[a][1] = t->p[a][1] - by;
                p[a][2] = t->p[a][2];
                uv[a][0] = t->uv[a][0];
                uv[a][1] = t->uv[a][1];
            }
            {
                int cull = b[i].cull;

                for (k = 0; k < out->ntwo; k++) {
                    if (out->two[k] == t->id) {
                        cull = 0;       /* (shown from both sides: so is its copy) */
                    }
                }
                rm_tri(out, t->id, -1, cull, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
            }
            for (k = first; k < out->ntri; k++) {
                out->tri[k].lit = 1;
            }
            rm_drop(out, t->id);
        }
    }
}
