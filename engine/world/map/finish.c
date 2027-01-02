/*
 * engine/world/map/finish.c -- the loaded triangles sorted into draws.
 */

#include "map.h"

/* ------------------------------------------------------------------ */
/* Build                                                               */
/* ------------------------------------------------------------------ */

static const TriTag *g_sort_tags;

/* Orders by draw key; 0 when two triangles belong to the same draw. */
static int key_cmp(const TriTag *x, const TriTag *y)
{
    if (x->translucent != y->translucent) return (int)x->translucent - (int)y->translucent;
    if (x->tex != y->tex) return x->tex < y->tex ? -1 : 1;
    if (x->alpha != y->alpha) return (int)x->alpha - (int)y->alpha;
    if (x->cull != y->cull) return (int)x->cull - (int)y->cull;
    if (x->keep != y->keep) return (int)x->keep - (int)y->keep;
    if (x->far != y->far) return (int)x->far - (int)y->far;
    if (x->bb != y->bb) return x->bb - y->bb;
    if (x->uvanim != y->uvanim) return (int)x->uvanim - (int)y->uvanim;
    if (x->patanim != y->patanim) return (int)x->patanim - (int)y->patanim;
    if (x->bob != y->bob) return (int)x->bob - (int)y->bob;
    if (x->mount != y->mount) return (int)x->mount - (int)y->mount;
    if (x->bb) {
        int k;

        for (k = 0; k < 3; k++) {
            if (x->pivot[k] != y->pivot[k]) return x->pivot[k] < y->pivot[k] ? -1 : 1;
        }
    }
    if (x->painted != y->painted) return (int)x->painted - (int)y->painted;
    if (x->holes != y->holes) return (int)x->holes - (int)y->holes;
    return 0;
}

static int cmp_tri(const void *pa, const void *pb)
{
    unsigned a = *(const unsigned *)pa, b = *(const unsigned *)pb;
    int r = key_cmp(&g_sort_tags[a], &g_sort_tags[b]);

    return r ? r : a < b ? -1 : a > b ? 1 : 0;
}

/* The triangles' numbers in draw order: a merge sort by key_cmp that keeps triangles of equal keys in their own
 * order.  cmp_tri is key_cmp with the triangle's number after it, a total order, so qsort with it had exactly one
 * answer, and it is this one.  qsort called cmp_tri through a pointer for each of its millions of comparisons,
 * which in the 64-bit build is a checked call: a third of a grassy route's build. */
static void sort_tris(unsigned *order, size_t n, const TriTag *tags)
{
    unsigned *tmp = (unsigned *)malloc((n ? n : 1u) * sizeof *tmp);
    unsigned *src = order, *dst = tmp;
    size_t w, i;

    if (tmp == NULL) {
        g_sort_tags = tags;
        qsort(order, n, sizeof(unsigned), cmp_tri);
        return;
    }
    /* runs of 16 by insertion (a later triangle moves only past greater keys) */
    for (i = 0; i < n; i += 16u) {
        const size_t e = i + 16u < n ? i + 16u : n;
        size_t k;

        for (k = i + 1u; k < e; k++) {
            const unsigned x = order[k];
            size_t m = k;

            while (m > i && key_cmp(&tags[order[m - 1u]], &tags[x]) > 0) {
                order[m] = order[m - 1u];
                m--;
            }
            order[m] = x;
        }
    }
    for (w = 16u; w < n; w *= 2u) {
        unsigned *t;

        for (i = 0; i < n; i += 2u * w) {
            const size_t mid = i + w < n ? i + w : n, end = i + 2u * w < n ? i + 2u * w : n;
            size_t a = i, b = mid, o = i;

            while (a < mid && b < end) {
                /* (the left run's triangle first unless the right one's key is smaller: equal keys keep their order) */
                dst[o++] = key_cmp(&tags[src[b]], &tags[src[a]]) < 0 ? src[b++] : src[a++];
            }
            while (a < mid) {
                dst[o++] = src[a++];
            }
            while (b < end) {
                dst[o++] = src[b++];
            }
        }
        t = src;
        src = dst;
        dst = t;
    }
    if (src != order) {
        memcpy(order, src, n * sizeof *order);
    }
    free(tmp);
}

/* The triangles of the builder to a scene's: sorted by draw, in the builder's own list (it becomes the scene's;
 * nothing is held twice), and their draws. */
int bmap_finish(Ctx *c, BmapScene *s)
{
    size_t nt = c->ntag, i, nd = 0;
    unsigned *order = (unsigned *)malloc((nt ? nt : 1u) * sizeof(unsigned));
    BmapVertex *out;

    if (order == NULL) {
        return -1;
    }
    for (i = 0; i < nt; i++) {
        order[i] = (unsigned)i;
    }
    sort_tris(order, nt, c->tag);
    for (i = 0; i < nt; i++) {
        nd += i == 0u || key_cmp(&c->tag[order[i - 1u]], &c->tag[order[i]]) != 0;
    }
    if (c->v == NULL) {
        c->v = (BmapVertex *)malloc(sizeof *c->v);
    }
    s->d = (BmapDraw *)calloc(nd ? nd : 1u, sizeof(BmapDraw));
    if (c->v == NULL || s->d == NULL) {
        free(order);
        return -1;
    }
    s->nd = 0;
    for (i = 0; i < nt; i++) {
        const TriTag *t = &c->tag[order[i]];
        BmapDraw *d = s->nd ? &s->d[s->nd - 1u] : NULL;

        if (d == NULL || key_cmp(&c->tag[order[i - 1u]], t) != 0) {
            d = &s->d[s->nd++];
            d->tex = t->tex;
            d->first = (unsigned)(i * 3u);
            d->count = 0;
            d->alpha = t->alpha;
            d->cull = t->cull;
            d->translucent = t->translucent;
            d->billboard = (unsigned char)t->bb;
            d->far = t->far;
            d->uvanim = t->uvanim;
            d->patanim = t->patanim;
            d->bob = t->bob;
            d->mount = t->mount;
            d->keep = t->keep;
            d->painted = t->painted;
            d->holes = t->holes;
            memcpy(d->pivot, t->pivot, sizeof d->pivot);
        }
        d->count += 3u;
    }
    /* each triangle to its place, one ring of moves after the other (order[i] == i: in place) */
    for (i = 0; i < nt; i++) {
        BmapVertex first[3];
        size_t k = i;

        if (order[i] == i) {
            continue;
        }
        memcpy(first, &c->v[i * 3u], sizeof first);
        while (order[k] != i) {
            const size_t from = order[k];

            memcpy(&c->v[k * 3u], &c->v[from * 3u], sizeof first);
            order[k] = (unsigned)k;
            k = from;
        }
        memcpy(&c->v[k * 3u], first, sizeof first);
        order[k] = (unsigned)k;
    }
    free(order);
    out = (BmapVertex *)realloc(c->v, (nt ? nt * 3u : 1u) * sizeof *out);     /* (the room it has left is given back) */
    s->v = out != NULL ? out : c->v;
    c->v = NULL;
    s->nv = (unsigned)(nt * 3u);
    return 0;
}
