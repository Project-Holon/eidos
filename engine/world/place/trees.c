/*
 * engine/world/place/trees.c -- the trees and the objects of a placed scene, and which
 * of them a camera stands in.
 */

#include "place.h"

/* A tree's pictures, by name (as k_tuft_names, grass.c): k_tree_names:
 * the pictures: the card trees' side, crown and top (ki00, ki02, ki03: a/a2/ax the side, b the
 * crown from above, d the top), White Forest's trees (wf_tree_*), and the forest's dead trunks and stumps
 * (dtree_*, stump_*: placed objects the camera's ball would bite into).
 * k_tree_shadow_names: the shadow a card tree lays on the ground (ki00c2, ki02c). */
static const char *const k_tree_names[] = {
    "ki00a2", "ki00b2", "ki00d2", "ki02ax", "ki02bx", "ki02dx", "ki03ax", "ki03bx", "ki03dx",
    "wf_tree_a", "wf_tree_a2", "wf_tree_b", "wf_tree_c", "wf_tree_k",
    "dtree_01_01", "dtree_02_01", "dtree_02_02", "stump_01_01", "stump_01_02", "stump_02_01", "stump_02_02",
};
static const char *const k_tree_shadow_names[] = { "ki00c2", "ki02c" };

/* The trees of the placed scene, for the camera's clearance (battle_view.c).
 *
 * The scene's triangles are joined into pieces: a placed object (BmapVertex.obj) is one piece; the map's own mesh
 * falls into the pieces its triangles make by shared corners within one draw.  Most outdoor maps build their trees
 * into the ground chunk, and a forest's tree is not one body: upright picture cards (32 or 64 map units wide), flat
 * leaf layers over them at two or three heights, a shadow on the ground under them, each a piece of its own.
 *
 * The foliage pieces: a piece with a green picture, no wider than 24 battle units, that is cut out of a card
 * (see-through pixels), a placed object, or a body at least 2 high (not a lawn patch).  Foliage pieces that stand in
 * one another's place (their boxes on the ground overlap by a quarter of the smaller one) are one tree: a card with
 * the layers over it, a crown with its trunk.  A tree at least 2 high and no wider than 44 gets a tag (1..253, its
 * number round again past that), written into the alpha byte of the vertex colour of every one of its triangles
 * (the renderers never read that byte as a colour), and an entry of BmapScene.trees.  The clearance then leaves out
 * the triangles with the tags of the trees it reaches: nothing else is cut, whatever stands in the same place.
 * A forest's long wall of joined cards (one piece over a thousand units wide) and its wide canopy sheets are split
 * into their panels first, each a foliage piece of its own (up to 40 wide), so the panel the camera stands in goes
 * without the rest of the wall; a tree may then be up to 44 wide. */

/* The placed objects (a building with its door, a gravestone, a bench, the ferry: every triangle of a placed model
 * that is no tree, not the map's own mesh), each with a tag of its own after the trees' (1..253 round again) on all
 * its triangles and an entry of BmapScene.objs laid out as the trees' are.  A tagged triangle is never cut by the
 * camera's clearance (a ball cut out of a stone showed its hollow inside, and stones came and went as the camera and
 * the people moved): an object goes only whole, for the whole battle, when a still camera stands in or right beside
 * it (bmap_place_trees).  A building's door shares its building's object number (map/chunk.c), so it
 * goes with it.  EIDOS_CUT_OBJECTS=1: the old way, objects cut by the clearance as the map is. */
static void find_objects(BmapScene *s)
{
    unsigned i, j, top = 0, n = 0;
    int *slot;

    if (getenv("EIDOS_CUT_OBJECTS") != NULL && atoi(getenv("EIDOS_CUT_OBJECTS")) != 0) {
        return;
    }
    for (i = 0; i < s->nv; i++) {
        const unsigned o = s->v[i].obj & 0x3FFFFFFFu;

        top = o > top ? o : top;
    }
    if (top == 0u || top > (1u << 20)) {
        return;
    }
    slot = (int *)malloc((top + 1u) * sizeof *slot);
    s->objs = (float (*)[8])malloc((top + 1u) * sizeof *s->objs);
    if (slot == NULL || s->objs == NULL) {
        free(slot);
        free(s->objs);
        s->objs = NULL;
        return;
    }
    for (i = 0; i <= top; i++) {
        slot[i] = -1;
    }
    /* each object's box: lo x, lo y, lo z, hi x, hi y, hi z kept in its entry until the end */
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            const BmapVertex *v = &s->v[j];
            const unsigned o = v->obj & 0x3FFFFFFFu;
            float *e;

            if (o == 0u || v->a != 0u || v->y < -900.0f) {
                continue;
            }
            if (slot[o] < 0) {
                slot[o] = (int)n;
                e = s->objs[n++];
                e[0] = e[3] = v->x;
                e[1] = e[4] = v->y;
                e[2] = e[5] = v->z;
                continue;
            }
            e = s->objs[slot[o]];
            e[0] = place_minf(e[0], v->x); e[3] = place_maxf(e[3], v->x);
            e[1] = place_minf(e[1], v->y); e[4] = place_maxf(e[4], v->y);
            e[2] = place_minf(e[2], v->z); e[5] = place_maxf(e[5], v->z);
        }
    }
    /* the entries as the trees' are: x, z, radius (to its box's corners), foot, top, tag, half the sides */
    for (i = 0; i < n; i++) {
        float *e = s->objs[i];
        const float lx = e[0], ly = e[1], lz = e[2], hx = e[3], hy = e[4], hz = e[5];
        const float sx = 0.5f * (hx - lx), sz = 0.5f * (hz - lz);

        e[0] = 0.5f * (lx + hx);
        e[1] = 0.5f * (lz + hz);
        e[2] = sqrtf(sx * sx + sz * sz);
        e[3] = ly;
        e[4] = hy;
        e[5] = (float)((s->n_trees + i) % 253u + 1u);
        e[6] = sx;
        e[7] = sz;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            BmapVertex *v = &s->v[j];
            const unsigned o = v->obj & 0x3FFFFFFFu;

            if (o != 0u && v->a == 0u && slot[o] >= 0) {
                v->a = (unsigned char)s->objs[slot[o]][5];
            }
        }
    }
    s->n_objs = n;
    free(slot);
    if (getenv("BMAP_TREE_LOG") != NULL) {
        fprintf(stderr, "objects: %u placed objects, %u trees (tags 1..253 shared)\n", n, s->n_trees);
    }
}

void bmap_find_trees(BmapScene *s)
{
    typedef struct { float lo[3], hi[3]; unsigned char leaf, cut, isobj, cand, tag, shade, wide, canopy; } Pc;
    unsigned *par, *slot, *objv, *gpar, *cidx, cap = 1u, i, j, top = 0, npc = 0, npc0, pcap, nc = 0, n = 0;
    int *pcof, *vpc;
    Pc *pc;
    signed char *green, *cutout, *dark;

    free(s->trees);
    s->trees = NULL;
    s->n_trees = 0;
    free(s->objs);
    s->objs = NULL;
    s->n_objs = 0;
    for (i = 0; i < s->nv; i++) {
        s->v[i].a = 0;                  /* (no tree) */
    }
    if (s->nv < 3u) {
        return;
    }
    while (cap < 2u * s->nv) {
        cap <<= 1;
    }
    for (i = 0; i < s->nv; i++) {
        const unsigned o = s->v[i].obj & 0x3FFFFFFFu;

        top = o > top && o < 0x100000u ? o : top;
    }
    par = (unsigned *)malloc((size_t)s->nv * sizeof *par);
    slot = (unsigned *)malloc((size_t)cap * sizeof *slot);
    objv = (unsigned *)malloc(((size_t)top + 1u) * sizeof *objv);
    pcof = (int *)malloc((size_t)s->nv * sizeof *pcof);
    green = (signed char *)calloc(s->nt > 0 ? s->nt : 1u, 1);
    cutout = (signed char *)calloc(s->nt > 0 ? s->nt : 1u, 1);
    dark = (signed char *)calloc(s->nt > 0 ? s->nt : 1u, 1);
    if (par == NULL || slot == NULL || objv == NULL || pcof == NULL || green == NULL || cutout == NULL || dark == NULL) {
        free(par); free(slot); free(objv); free(pcof); free(green); free(cutout); free(dark);
        return;
    }
    memset(slot, 0xFF, (size_t)cap * sizeof *slot);
    memset(objv, 0xFF, ((size_t)top + 1u) * sizeof *objv);
    for (i = 0; i < s->nv; i++) {
        par[i] = i;
        pcof[i] = -1;
    }
    /* each corner joined to the first corner at its place in its draw (the map's mesh) or to its object's first */
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            const BmapVertex *v = &s->v[j];
            const unsigned o = v->obj & 0x3FFFFFFFu;

            if (o != 0u && o <= top) {
                if (objv[o] == 0xFFFFFFFFu) {
                    objv[o] = j;
                }
                par[tree_root(par, j)] = tree_root(par, objv[o]);
            } else {
                const int qx = (int)lroundf(v->x * 32.0f), qy = (int)lroundf(v->y * 32.0f), qz = (int)lroundf(v->z * 32.0f);
                unsigned h = ((unsigned)qx * 73856093u ^ (unsigned)qy * 19349663u ^ (unsigned)qz * 83492791u ^ i * 2654435761u) & (cap - 1u);

                for (;;) {
                    const unsigned k = slot[h];

                    if (k == 0xFFFFFFFFu) {
                        slot[h] = j;
                        break;
                    }
                    if (k >= d->first && k < d->first + d->count && (s->v[k].obj & 0x3FFFFFFFu) == 0u
                        && (int)lroundf(s->v[k].x * 32.0f) == qx && (int)lroundf(s->v[k].y * 32.0f) == qy
                        && (int)lroundf(s->v[k].z * 32.0f) == qz) {
                        par[tree_root(par, j)] = tree_root(par, k);
                        break;
                    }
                    h = (h + 1u) & (cap - 1u);
                }
            }
            if ((j - d->first) % 3u != 0u) {
                par[tree_root(par, j)] = tree_root(par, j - (j - d->first) % 3u);   /* (its triangle's first corner) */
            }
        }
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            const unsigned r = tree_root(par, j);

            if (pcof[r] < 0) {
                pcof[r] = (int)npc++;
            }
        }
    }
    npc0 = npc;
    pcap = npc + s->nv / 3u + 1u;       /* (room for the panels the wide pieces are split into) */
    pc = (Pc *)calloc(pcap, sizeof *pc);
    gpar = (unsigned *)malloc((size_t)pcap * sizeof *gpar);
    cidx = (unsigned *)malloc((size_t)pcap * sizeof *cidx);
    vpc = (int *)malloc((size_t)s->nv * sizeof *vpc);
    if (pc == NULL || gpar == NULL || cidx == NULL || vpc == NULL) {
        free(par); free(slot); free(objv); free(pcof); free(green); free(cutout); free(pc); free(gpar); free(cidx);
        free(vpc); free(dark);
        return;
    }
    for (i = 0; i < pcap; i++) {
        pc[i].lo[0] = pc[i].lo[1] = pc[i].lo[2] = 1e30f;
        pc[i].hi[0] = pc[i].hi[1] = pc[i].hi[2] = -1e30f;
        gpar[i] = i;
    }
    for (i = 0; i < s->nv; i++) {
        vpc[i] = -1;
    }
    /* the pieces: their boxes, their foliage */
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        int leaf = 0, cut = 0, shade = 0;

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        if (d->tex >= 0 && (unsigned)d->tex < s->nt) {
            if (green[d->tex] == 0) {
                const BmapTexture *t = &s->t[d->tex];
                unsigned long clear = 0;
                int q;

                /* (a tree's picture and a tree's shadow by their names; whether the picture has see-through
                 * texels is counted: over 2 in 100) */
                green[d->tex] = !d->translucent && NAMED(s, d, k_tree_names) ? 1 : -1;
                for (q = 0; q < t->w * t->h; q++) {
                    clear += t->rgba[q * 4 + 3] < 128;
                }
                cutout[d->tex] = clear * 50ul > (unsigned long)(t->w * t->h) ? 1 : -1;
                dark[d->tex] = NAMED(s, d, k_tree_shadow_names) ? 1 : -1;
                if (getenv("BMAP_NAME_LOG") != NULL) {  /* research: what the colour tests take, by name */
                    fprintf(stderr, "bmap: name tree %s green %d cutout %d dark %d object %d (picture %d, %dx%d, draw %u)\n",
                            t->name[0] ? t->name : "-", green[d->tex] > 0, cutout[d->tex] > 0, dark[d->tex] > 0,
                            (s->v[d->first].obj & 0x3FFFFFFFu) != 0u, d->tex, t->w, t->h, i);
                }
            }
            leaf = green[d->tex] > 0;
            cut = cutout[d->tex] > 0;
            shade = dark[d->tex] > 0;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            const BmapVertex *v = &s->v[j];
            Pc *b = &pc[pcof[tree_root(par, j)]];

            vpc[j] = pcof[tree_root(par, j)];
            if (v->y <= -900.0f) {
                continue;
            }
            b->lo[0] = place_minf(b->lo[0], v->x); b->hi[0] = place_maxf(b->hi[0], v->x);
            b->lo[1] = place_minf(b->lo[1], v->y); b->hi[1] = place_maxf(b->hi[1], v->y);
            b->lo[2] = place_minf(b->lo[2], v->z); b->hi[2] = place_maxf(b->hi[2], v->z);
            b->leaf |= (unsigned char)leaf;
            b->cut |= (unsigned char)(leaf && cut);
            b->isobj |= (unsigned char)((v->obj & 0x3FFFFFFFu) != 0u);
            b->shade |= (unsigned char)shade;
        }
    }
    /* A wide piece of foliage cut out of cards (a forest's wall of joined pictures, its canopy sheets: wider than 24)
     * is split into its panels: a triangle and the next one of its draw when they share two corners (a card's two
     * halves), else the triangle alone.  Each panel a piece of its own from here on. */
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j + 2u < d->first + d->count; j += 3u) {
            const int pi = vpc[j];
            const Pc *b;
            unsigned np, q;

            if (pi < 0 || (unsigned)pi >= npc0) {
                continue;               /* (a panel already) */
            }
            b = &pc[pi];
            if (!b->cut || b->isobj || place_maxf(b->hi[0] - b->lo[0], b->hi[2] - b->lo[2]) <= 24.0f || npc >= pcap) {
                continue;
            }
            np = npc++;
            pc[np].leaf = 1;
            pc[np].cut = 1;
            for (q = 0; q < 3u; q++) {
                vpc[j + q] = (int)np;
            }
            if (j + 5u < d->first + d->count && vpc[j + 3u] == pi) {
                unsigned shared = 0, a, c;

                for (a = 0; a < 3u; a++) {
                    for (c = 0; c < 3u; c++) {
                        shared += fabsf(s->v[j + a].x - s->v[j + 3u + c].x) < 0.03f
                                  && fabsf(s->v[j + a].y - s->v[j + 3u + c].y) < 0.03f
                                  && fabsf(s->v[j + a].z - s->v[j + 3u + c].z) < 0.03f;
                    }
                }
                if (shared >= 2u) {
                    for (q = 3u; q < 6u; q++) {
                        vpc[j + q] = (int)np;
                    }
                }
            }
        }
    }
    for (i = 0; i < s->nv; i++) {
        if (vpc[i] >= (int)npc0 && s->v[i].y > -900.0f) {
            Pc *b = &pc[vpc[i]];
            const BmapVertex *v = &s->v[i];

            b->lo[0] = place_minf(b->lo[0], v->x); b->hi[0] = place_maxf(b->hi[0], v->x);
            b->lo[1] = place_minf(b->lo[1], v->y); b->hi[1] = place_maxf(b->hi[1], v->y);
            b->lo[2] = place_minf(b->lo[2], v->z); b->hi[2] = place_maxf(b->hi[2], v->z);
        }
    }
    /* the foliage pieces, and those that stand in one another's place joined into trees */
    for (i = 0; i < npc; i++) {
        Pc *b = &pc[i];

        const float wd = place_maxf(b->hi[0] - b->lo[0], b->hi[2] - b->lo[2]);

        /* (a panel of a split wall may be of any length: a wide one, over 40, is a tree of its own when it stands
         * upright, and the canopy when it lies level) */
        b->cand = b->leaf && b->hi[0] >= b->lo[0] && wd <= (i >= npc0 ? 1e9f : 24.0f)
                  && (b->cut || b->isobj || b->hi[1] - b->lo[1] >= 2.0f);
        b->wide = (unsigned char)(b->cand && i >= npc0 && wd > 40.0f);
        if (b->wide && b->hi[1] - b->lo[1] < 2.0f) {
            b->cand = 0;
            b->wide = 0;
            b->canopy = 1;
        }
        /* (a tree's shadow: a flat dark sheet cut out of a card, no green in it; it joins the tree over it and
         * makes no tree alone) */
        if (!b->cand && b->shade && !b->leaf && b->hi[0] >= b->lo[0] && b->hi[1] - b->lo[1] < 0.5f
            && place_maxf(b->hi[0] - b->lo[0], b->hi[2] - b->lo[2]) <= 24.0f) {
            b->cand = 1;
        }
        if (b->cand) {
            cidx[nc++] = i;
        }
    }
    for (i = 0; i < nc; i++) {
        const Pc *a = &pc[cidx[i]];
        const float ax0 = a->lo[0] - 0.25f, ax1 = a->hi[0] + 0.25f, az0 = a->lo[2] - 0.25f, az1 = a->hi[2] + 0.25f;

        for (j = i + 1u; j < nc; j++) {
            const Pc *b = &pc[cidx[j]];
            const float bx0 = b->lo[0] - 0.25f, bx1 = b->hi[0] + 0.25f, bz0 = b->lo[2] - 0.25f, bz1 = b->hi[2] + 0.25f;
            const float ox = place_minf(ax1, bx1) - place_maxf(ax0, bx0), oz = place_minf(az1, bz1) - place_maxf(az0, bz0);

            if (!a->wide && !b->wide && ox > 0.0f && oz > 0.0f
                && ox * oz >= 0.25f * place_minf((ax1 - ax0) * (az1 - az0), (bx1 - bx0) * (bz1 - bz0))) {
                /* (joined while the tree they make stays no wider than 44: a wall's panel, the sheets over it, the
                 * next panel and so on would chain a whole forest's edge into one; each tree's box is kept on its
                 * first piece) */
                const unsigned ra = tree_root(gpar, cidx[i]), rb = tree_root(gpar, cidx[j]);
                Pc *ga = &pc[ra];
                const Pc *gb = &pc[rb];

                if (ra != rb && place_maxf(ga->hi[0], gb->hi[0]) - place_minf(ga->lo[0], gb->lo[0]) <= 44.0f
                    && place_maxf(ga->hi[2], gb->hi[2]) - place_minf(ga->lo[2], gb->lo[2]) <= 44.0f) {
                    int k;

                    for (k = 0; k < 3; k++) {
                        ga->lo[k] = place_minf(ga->lo[k], gb->lo[k]);
                        ga->hi[k] = place_maxf(ga->hi[k], gb->hi[k]);
                    }
                    ga->leaf |= gb->leaf;       /* (the tree has foliage when one of its pieces has) */
                    gpar[rb] = ra;
                }
            }
        }
    }
    for (i = 0; i < nc; i++) {
        n += tree_root(gpar, cidx[i]) == cidx[i];
    }
    s->trees = n > 0u ? (float (*)[8])malloc((size_t)n * sizeof *s->trees) : NULL;
    for (i = 0; i < nc && s->trees != NULL; i++) {
        Pc *g = &pc[cidx[i]];
        const float r = 0.5f * place_maxf(g->hi[0] - g->lo[0], g->hi[2] - g->lo[2]);

        if (tree_root(gpar, cidx[i]) != cidx[i] || !g->leaf || g->hi[1] - g->lo[1] < 2.0f || (r > 40.0f && !g->wide)) {
            continue;
        }
        if (getenv("BMAP_TREE_LOG") != NULL && r > 40.0f) {    /* research: the wide ones, and what they are made of */
            unsigned nt3 = 0, q;

            for (q = 0; q + 2u < s->nv; q += 3u) {
                nt3 += vpc[q] >= 0 && tree_root(gpar, (unsigned)vpc[q]) == cidx[i];
            }
            fprintf(stderr, "trees: wide %u piece %u (%s) box x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f, %u triangles\n", s->n_trees,
                    cidx[i], cidx[i] >= npc0 ? "panel" : "piece", (double)g->lo[0], (double)g->hi[0], (double)g->lo[1],
                    (double)g->hi[1], (double)g->lo[2], (double)g->hi[2], nt3);
            for (q = 0; q + 2u < s->nv && nt3 <= 4u; q += 3u) {
                if (vpc[q] >= 0 && tree_root(gpar, (unsigned)vpc[q]) == cidx[i]) {
                    fprintf(stderr, "    (%.0f %.0f %.0f) (%.0f %.0f %.0f) (%.0f %.0f %.0f)\n", (double)s->v[q].x, (double)s->v[q].y,
                            (double)s->v[q].z, (double)s->v[q + 1u].x, (double)s->v[q + 1u].y, (double)s->v[q + 1u].z,
                            (double)s->v[q + 2u].x, (double)s->v[q + 2u].y, (double)s->v[q + 2u].z);
                }
            }
        }
        g->tag = (unsigned char)(s->n_trees % 253u + 1u);     /* (254: a placed object, 255: the canopy) */
        s->trees[s->n_trees][0] = 0.5f * (g->lo[0] + g->hi[0]);
        s->trees[s->n_trees][1] = 0.5f * (g->lo[2] + g->hi[2]);
        s->trees[s->n_trees][2] = r;
        s->trees[s->n_trees][3] = g->lo[1];
        s->trees[s->n_trees][4] = g->hi[1];
        s->trees[s->n_trees][5] = (float)g->tag;
        s->trees[s->n_trees][6] = 0.5f * (g->hi[0] - g->lo[0]);
        s->trees[s->n_trees][7] = 0.5f * (g->hi[2] - g->lo[2]);
        s->n_trees++;
    }
    /* the tag on every triangle of a tree */
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            const unsigned pi = (unsigned)vpc[j];

            if (vpc[j] >= 0 && pc[pi].cand) {
                s->v[j].a = pc[tree_root(gpar, pi)].tag;
            } else if (vpc[j] >= 0 && pc[pi].canopy) {
                s->v[j].a = 255;        /* (the canopy: out round each tree that is out) */
            }
        }
    }
    find_objects(s);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: %u trees for the camera's clearance (%u foliage pieces of %u pieces)\n", s->n_trees, nc, npc);
    }
    if (getenv("BMAP_DEBUG_TREES") != NULL) {
        /* research: each tree in a colour of its own (by its tag), foliage with no tag red, the rest dark grey,
         * all without their pictures */
        for (i = 0; i < s->nd; i++) {
            BmapDraw *d = &s->d[i];

            if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
                continue;
            }
            d->tex = -1;
            for (j = d->first; j < d->first + d->count; j++) {
                BmapVertex *v = &s->v[j];
                const unsigned t = v->a, lf = vpc[j] >= 0 && pc[vpc[j]].leaf;

                v->r = (unsigned char)(t ? 60u + (t * 97u) % 196u : lf ? 255u : 50u);
                v->g = (unsigned char)(t ? 60u + (t * 57u) % 196u : lf ? 0u : 50u);
                v->b = (unsigned char)(t ? 60u + (t * 151u) % 196u : lf ? 0u : 50u);
            }
        }
    }
    free(pc); free(gpar); free(cidx); free(par); free(slot); free(objv); free(pcof); free(green); free(cutout);
    free(vpc); free(dark);
}

#define CLEAR_TREES 3u
#define TREE_SIGHT 6.0f                 /* how far along the line of sight a tree in the way goes */
#define TREE_WIDE 7.0f                  /* a tree wider than twice this loses only this much round the camera */
#define TREE_NEAR 1.5f                  /* how near the camera stands to a tree's box for the tree to go */
unsigned bmap_clear_trees(const struct BmapScene *sc, const float eye[3], const float (*aim)[4], unsigned naim,
                          float clear[][4], unsigned n, unsigned max)
{
    float tr[CLEAR_TREES][5];
    unsigned nt = 0, ti, i, k, ai;

    for (ti = 0; sc != NULL && sc->trees != NULL && ti < sc->n_trees; ti++) {
        const float *t = sc->trees[ti];
        float de = 1e30f;               /* (the nearest of the camera's places to the tree's box: 0 inside it) */
        float cutx = eye[0], cutz = eye[2];     /* (a wide tree: the middle of the stretch that goes) */
        int hit = 0;

        for (ai = 0; aim != NULL && ai < naim; ai++) {
            /* in the line of sight: the eye's way to an aim (the battle's middle), on the ground, through the
             * tree's box (a little widened) within TREE_SIGHT of the eye, at a height the tree has */
            const float *mid = aim[ai];
            const float sx = mid[0] - eye[0], sz = mid[2] - eye[2], len = sqrtf(sx * sx + sz * sz);

            if (mid[3] > 0.0f && len > 1e-3f) {
                const float ux = sx / len, uz = sz / len, x0 = t[0] - t[6] - 0.3f, x1 = t[0] + t[6] + 0.3f;
                const float z0 = t[1] - t[7] - 0.3f, z1 = t[1] + t[7] + 0.3f;
                float ta = 0.0f, tb = place_minf(len, TREE_SIGHT);
                int ok = 1;

                if (fabsf(ux) < 1e-6f) {
                    ok = eye[0] >= x0 && eye[0] <= x1;
                } else {
                    const float a = (x0 - eye[0]) / ux, b = (x1 - eye[0]) / ux;

                    ta = place_maxf(ta, place_minf(a, b));
                    tb = place_minf(tb, place_maxf(a, b));
                }
                if (ok && fabsf(uz) < 1e-6f) {
                    ok = eye[2] >= z0 && eye[2] <= z1;
                } else if (ok) {
                    const float a = (z0 - eye[2]) / uz, b = (z1 - eye[2]) / uz;

                    ta = place_maxf(ta, place_minf(a, b));
                    tb = place_minf(tb, place_maxf(a, b));
                }
                if (ok && ta <= tb) {
                    const float ya = eye[1] + (mid[1] - eye[1]) * (ta / len);

                    if (ya > t[3] - 1.0f && ya < t[4] + 1.0f && (!hit || ta < de)) {
                        hit = 1;
                        de = ta;
                        cutx = eye[0] + ux * (ta + 0.5f * TREE_WIDE);   /* (where the view passes through it) */
                        cutz = eye[2] + uz * (ta + 0.5f * TREE_WIDE);
                    }
                }
            }
        }
        for (i = 0; i < n; i++) {
            const float dx = place_maxf(0.0f, fabsf(t[0] - clear[i][0]) - t[6]), dz = place_maxf(0.0f, fabsf(t[1] - clear[i][2]) - t[7]);
            const float dd = sqrtf(dx * dx + dz * dz);

            if (clear[i][3] > 0.0f && clear[i][1] > t[3] - 1.0f && clear[i][1] < t[4] + 1.0f && dd < TREE_NEAR) {
                /* (a wide tree: the stretch round the place that reached it, not round where the eye is now) */
                if (!hit || dd < de) {
                    cutx = clear[i][0];
                    cutz = clear[i][2];
                }
                hit = 1;
                de = place_minf(de, dd);
            }
        }
        if (!hit) {
            continue;
        }
        for (k = nt < CLEAR_TREES ? nt : CLEAR_TREES - 1u; k > 0u && tr[k - 1u][4] > de; k--) {
            memcpy(tr[k], tr[k - 1u], sizeof tr[k]);
        }
        if (nt < CLEAR_TREES || k < CLEAR_TREES - 1u || tr[k][4] > de) {    /* (a full list: only a nearer one) */
            tr[k][0] = t[0]; tr[k][1] = t[5]; tr[k][2] = t[1]; tr[k][3] = -(t[2] + 0.5f); tr[k][4] = de;
            if (t[2] > TREE_WIDE) {
                /* (a wide piece, a forest wall's panel with several trees painted on it, a wide leaf sheet: only
                 * its stretch round the camera goes, TREE_WIDE to either side of the point of it nearest the eye) */
                tr[k][0] = place_minf(place_maxf(cutx, t[0] - t[6]), t[0] + t[6]);
                tr[k][2] = place_minf(place_maxf(cutz, t[1] - t[7]), t[1] + t[7]);
                tr[k][3] = -TREE_WIDE;
            }
            nt = nt < CLEAR_TREES ? nt + 1u : nt;
        }
    }
    if (getenv("BMAP_TREE_LOG") != NULL && sc != NULL) {    /* research: what the rule sees */
        float best[3] = { 1e30f, 1e30f, 1e30f };
        unsigned bi[3] = { 0, 0, 0 };

        for (ti = 0; sc->trees != NULL && ti < sc->n_trees; ti++) {
            const float ex = sc->trees[ti][0] - eye[0], ez = sc->trees[ti][1] - eye[2], de = sqrtf(ex * ex + ez * ez);

            for (k = 0; k < 3u; k++) {
                if (de < best[k]) {
                    for (i = 2u; i > k; i--) { best[i] = best[i - 1u]; bi[i] = bi[i - 1u]; }
                    best[k] = de; bi[k] = ti;
                    break;
                }
            }
        }
        fprintf(stderr, "trees: %u known, %u taken; eye %.1f %.1f %.1f; first ball r %.1f\n", sc->n_trees, nt,
                (double)eye[0], (double)eye[1], (double)eye[2], n > 0u ? (double)clear[0][3] : 0.0);
        for (k = 0; k < 3u && sc->n_trees > k; k++) {
            const float *t = sc->trees[bi[k]];

            fprintf(stderr, "  tree at %.1f away: r %.1f, foot %.1f, top %.1f\n", (double)best[k], (double)t[2], (double)t[3], (double)t[4]);
        }
        for (ai = 0; aim != NULL && ai < naim; ai++) {
            fprintf(stderr, "  aim %u: %.1f %.1f %.1f height %.1f\n", ai, (double)aim[ai][0], (double)aim[ai][1],
                    (double)aim[ai][2], (double)aim[ai][3]);
        }
        for (k = 0; k < nt; k++) {
            fprintf(stderr, "  taken: at %.1f %.1f tag %.0f width %.1f, %.1f along\n", (double)tr[k][0], (double)tr[k][2],
                    (double)tr[k][1], (double)-tr[k][3], (double)tr[k][4]);
        }
    }
    if (nt > max) {
        nt = max;
    }
    if (n + nt > max) {
        n = max - nt;                   /* (the oldest places make room) */
    }
    for (ti = 0; ti < nt; ti++) {
        memcpy(clear[n], tr[ti], 4 * sizeof(float));
        n++;
    }
    return n;
}

/* The trees the eye stands inside (its place within 0.3 of the tree's box, at a height the tree has).  Entries as
 * bmap_clear_trees makes them; returns their count. */
static unsigned trees_inside(const BmapScene *s, const float eye[3], float out[][4], unsigned max)
{
    unsigned n = 0, ti;

    for (ti = 0; s != NULL && s->trees != NULL && ti < s->n_trees && n < max; ti++) {
        const float *t = s->trees[ti];

        if (fabsf(eye[0] - t[0]) > t[6] + 0.3f || fabsf(eye[2] - t[1]) > t[7] + 0.3f || eye[1] < t[3] - 0.3f
            || eye[1] > t[4] + 0.3f) {
            continue;
        }
        out[n][0] = t[0];
        out[n][1] = t[5];
        out[n][2] = t[1];
        out[n][3] = -(t[2] + 0.5f);
        if (t[2] > TREE_WIDE) {         /* (a wide one: its stretch round the eye) */
            out[n][0] = place_minf(place_maxf(eye[0], t[0] - t[6]), t[0] + t[6]);
            out[n][2] = place_minf(place_maxf(eye[2], t[1] - t[7]), t[1] + t[7]);
            out[n][3] = -TREE_WIDE;
        }
        n++;
    }
    return n;
}

/* The nearest distance from p to the triangle a b c. */
static float point_tri_dist(const float p[3], const float a[3], const float b[3], const float c[3])
{
    float ab[3], ac[3], ap[3], q[3], d1, d2, d3, d4, d5, d6, va, vb, vc, den, v, w;
    int k;

    for (k = 0; k < 3; k++) {
        ab[k] = b[k] - a[k];
        ac[k] = c[k] - a[k];
        ap[k] = p[k] - a[k];
    }
    d1 = ab[0] * ap[0] + ab[1] * ap[1] + ab[2] * ap[2];
    d2 = ac[0] * ap[0] + ac[1] * ap[1] + ac[2] * ap[2];
    if (d1 <= 0.0f && d2 <= 0.0f) {
        memcpy(q, a, sizeof q);
    } else {
        float bp[3], cp[3];

        for (k = 0; k < 3; k++) {
            bp[k] = p[k] - b[k];
            cp[k] = p[k] - c[k];
        }
        d3 = ab[0] * bp[0] + ab[1] * bp[1] + ab[2] * bp[2];
        d4 = ac[0] * bp[0] + ac[1] * bp[1] + ac[2] * bp[2];
        d5 = ab[0] * cp[0] + ab[1] * cp[1] + ab[2] * cp[2];
        d6 = ac[0] * cp[0] + ac[1] * cp[1] + ac[2] * cp[2];
        vc = d1 * d4 - d3 * d2;
        vb = d5 * d2 - d1 * d6;
        va = d3 * d6 - d5 * d4;
        if (d3 >= 0.0f && d4 <= d3) {
            memcpy(q, b, sizeof q);
        } else if (d6 >= 0.0f && d5 <= d6) {
            memcpy(q, c, sizeof q);
        } else if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
            v = d1 / (d1 - d3);
            for (k = 0; k < 3; k++) q[k] = a[k] + v * ab[k];
        } else if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
            w = d2 / (d2 - d6);
            for (k = 0; k < 3; k++) q[k] = a[k] + w * ac[k];
        } else if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
            w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            for (k = 0; k < 3; k++) q[k] = b[k] + w * (c[k] - b[k]);
        } else {
            den = 1.0f / (va + vb + vc);
            v = vb * den;
            w = vc * den;
            for (k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w;
        }
    }
    for (k = 0; k < 3; k++) {
        q[k] -= p[k];
    }
    return sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
}

/* Whether the camera at eye stands in or right beside the placed object t (an entry of BmapScene.objs): one of its
 * own faces within TREE_NEAR of the eye, or a face of it straight over the eye (a roof: the camera stands inside).
 * Its box alone is not enough: a long fence's or an L-shaped building's box holds places far from any of it. */
static int camera_at_object(const BmapScene *s, const float eye[3], const float *t)
{
    unsigned i, j;

    if (fabsf(eye[0] - t[0]) > t[6] + TREE_NEAR || fabsf(eye[2] - t[1]) > t[7] + TREE_NEAR
        || eye[1] < t[3] - TREE_NEAR || eye[1] > t[4] + TREE_NEAR) {
        return 0;
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j + 2u < d->first + d->count; j += 3u) {
            const BmapVertex *v = &s->v[j];
            const float a[3] = { v[0].x, v[0].y, v[0].z }, b[3] = { v[1].x, v[1].y, v[1].z };
            const float c[3] = { v[2].x, v[2].y, v[2].z };
            float den, u, w;

            if ((float)v->a != t[5] || place_minf(a[0], place_minf(b[0], c[0])) > t[0] + t[6] + 0.01f
                || place_maxf(a[0], place_maxf(b[0], c[0])) < t[0] - t[6] - 0.01f
                || place_minf(a[2], place_minf(b[2], c[2])) > t[1] + t[7] + 0.01f
                || place_maxf(a[2], place_maxf(b[2], c[2])) < t[1] - t[7] - 0.01f) {
                continue;               /* (another object with the same tag elsewhere) */
            }
            if (point_tri_dist(eye, a, b, c) < TREE_NEAR) {
                return 1;
            }
            /* (a face over the eye: the eye's upright line through the triangle, above the eye) */
            den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
            if (fabsf(den) < 1e-6f) {
                continue;
            }
            u = ((b[2] - c[2]) * (eye[0] - c[0]) + (c[0] - b[0]) * (eye[2] - c[2])) / den;
            w = ((c[2] - a[2]) * (eye[0] - c[0]) + (a[0] - c[0]) * (eye[2] - c[2])) / den;
            if (u >= 0.0f && w >= 0.0f && u + w <= 1.0f && u * a[1] + w * b[1] + (1.0f - u - w) * c[1] > eye[1]) {
                return 1;
            }
        }
    }
    return 0;
}

/* The placed objects a still camera stands in or right beside (camera_at_object): each an entry as a tree that goes
 * whole.  An object that only stands in the way of a moving camera stays, drawn whole. */
static unsigned objects_inside(const BmapScene *s, const float eye[3], float out[][4], unsigned max)
{
    unsigned n = 0, oi;

    for (oi = 0; s != NULL && s->objs != NULL && oi < s->n_objs && n < max; oi++) {
        const float *t = s->objs[oi];

        if (!camera_at_object(s, eye, t)) {
            continue;
        }
        out[n][0] = t[0];
        out[n][1] = t[5];
        out[n][2] = t[1];
        out[n][3] = -(t[2] + 0.5f);
        n++;
    }
    return n;
}

#define TREES_IN 16u                    /* the trees one still camera may stand inside */
#define OBJS_IN 8u                      /* the objects one still camera may stand in or beside */
unsigned bmap_place_trees(const BmapScene *s, float out[][4], unsigned max)
{
    /* (the middle between the two sides' places: the own Pokemon's and the foe's) */
    const float aim[1][4] = { { 0.5f * (PLACE_SX + FOE_SX), GROUND_Y, 0.5f * (PLACE_SZ + FOE_SZ_GAME), 1.0f } };
    unsigned n = 0, e, k, q, m, rule;

    if (s == NULL) {
        return 0;
    }
    for (e = 0; e < 2u; e++) {
        float eye[3], at[3], c[8u + TREES_IN + OBJS_IN][4];

        memcpy(eye, e ? k_bmap_intro_eye : k_bmap_cmd_eye, sizeof eye);
        memcpy(at, e ? k_bmap_intro_target : k_bmap_cmd_target, sizeof at);
        bmap_battle_camera(eye, at, s);
        memcpy(c[0], eye, sizeof eye);
        c[0][3] = 1.0f;
        rule = bmap_clear_trees(s, eye, aim, 1u, c, 1u, 8u);
        /* (and every tree this camera stands inside, whatever the rule's count: it would fill the view) */
        m = rule + trees_inside(s, eye, &c[rule], TREES_IN);
        m += objects_inside(s, eye, &c[m], OBJS_IN);   /* (and every placed object it stands in or right beside) */
        for (k = 0; k < m; k++) {
            int have = 0;

            if (c[k][3] >= 0.0f) {
                continue;
            }
            for (q = 0; q < n && !have; q++) {
                have = out[q][1] == c[k][1] && fabsf(out[q][0] - c[k][0]) < 0.5f && fabsf(out[q][2] - c[k][2]) < 0.5f;
            }
            if (!have && n < max) {
                if (getenv("BMAP_TREE_LOG") != NULL) {  /* research: what the set is made of */
                    fprintf(stderr, "trees: set %u: %s camera, %s: tag %.0f at %.1f %.1f width %.1f\n", n, e ? "intro" : "command",
                            k < rule ? "by the rule" : "stands inside", (double)c[k][1], (double)c[k][0], (double)c[k][2],
                            (double)-c[k][3]);
                }
                memcpy(out[n++], c[k], 4 * sizeof(float));
            }
        }
    }
    return n;
}
