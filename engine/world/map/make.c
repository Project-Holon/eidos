/*
 * engine/world/map/make.c -- a remade model made from the map's own
 * (../bmap_remade.h): what its builder gets, and what becomes of what it
 * returns.
 */

#include "map.h"

/* A remade model's own texture as a scene texture. */
int bmap_done_tex(Ctx *c, Done *d, int t)
{
    size_t cap1 = c->tex_cap, cap2 = c->tex_cap;
    BmapTexture *nt;
    TexRef *nr;

    if (t < 0 || t >= d->ntex) {
        return -1;
    }
    if (d->tex[t].scene >= 0) {
        return d->tex[t].scene;
    }
    nt = (BmapTexture *)grow(c->tex, &cap1, c->ntex, sizeof *nt);
    if (nt == NULL) {
        return -1;
    }
    c->tex = nt;
    nr = (TexRef *)grow(c->texrefs, &cap2, c->ntex, sizeof *nr);
    if (nr == NULL) {
        return -1;
    }
    c->texrefs = nr;
    c->tex_cap = cap1;
    memset(&c->tex[c->ntex], 0, sizeof c->tex[0]);
    c->tex[c->ntex].w = d->tex[t].w;
    c->tex[c->ntex].h = d->tex[t].h;
    c->tex[c->ntex].rgba = (u8 *)malloc((size_t)d->tex[t].w * (size_t)d->tex[t].h * 4u);
    if (c->tex[c->ntex].rgba == NULL) {
        return -1;
    }
    memcpy(c->tex[c->ntex].rgba, d->tex[t].rgba, (size_t)d->tex[t].w * (size_t)d->tex[t].h * 4u);
    c->tex[c->ntex].repeat_s = d->tex[t].rs;
    c->tex[c->ntex].repeat_t = d->tex[t].rt;
    c->texrefs[c->ntex].ent = -1;
    c->texrefs[c->ntex].flags = 0;
    d->tex[t].scene = (int)c->ntex;
    return (int)c->ntex++;
}

/* Triangle names in order; a record's first member is its name. */
static int name_cmp(const void *a, const void *b)
{
    const u32 x = *(const u32 *)a, y = *(const u32 *)b;

    return x < y ? -1 : x > y;
}

/* What a builder gets: the model's draws and its textures. */
typedef struct {
    RmBatch *b;
    unsigned nb;
    RmTri *tri;
    RmTex *tex;
    unsigned ntex;
} Input;

/* Draw `dr` as a builder's batch: its triangles at `tri`, each with the mean of its corners' colours, and the draw's mean. */
static void read_draw(const BmapScene *t, const BmapDraw *dr, RmTri *tri, RmBatch *x)
{
    const unsigned n = dr->count / 3u * 3u;
    double sum[3] = { 0.0, 0.0, 0.0 };
    unsigned j, q;

    x->tri = tri;
    x->n = n / 3u;
    x->tex = dr->tex;
    x->cull = dr->cull;
    x->bb = dr->billboard;
    memcpy(x->pivot, dr->pivot, sizeof x->pivot);
    for (j = 0; j < n; j++) {
        const BmapVertex *v = &t->v[dr->first + j];
        const u8 rgb[3] = { v->r, v->g, v->b };
        RmTri *o = &tri[j / 3u];
        const unsigned k = j % 3u;

        o->p[k][0] = v->x; o->p[k][1] = v->y; o->p[k][2] = v->z;
        o->uv[k][0] = v->u; o->uv[k][1] = v->v;
        memcpy(o->crgb[k], rgb, 3u);
        if (k == 0) {
            o->id = v->obj;
        }
        for (q = 0; q < 3u; q++) {
            sum[q] += rgb[q];
            if (k == 2) {
                o->rgb[q] = (u8)(((unsigned)o->crgb[0][q] + o->crgb[1][q] + o->crgb[2][q]) / 3u);
            }
        }
    }
    for (q = 0; q < 3u; q++) {
        x->rgb[q] = (u8)(sum[q] / (double)n);
    }
}

/* 0: no memory. */
static int read_input(const Ctx *c, const BmapScene *t, Input *in)
{
    unsigned i;

    in->b = (RmBatch *)calloc(t->nd ? t->nd : 1u, sizeof *in->b);
    in->tri = (RmTri *)calloc(t->nv / 3u + 1u, sizeof *in->tri);
    in->tex = (RmTex *)calloc(c->ntex ? c->ntex : 1u, sizeof *in->tex);
    in->ntex = (unsigned)c->ntex;
    if (in->b == NULL || in->tri == NULL || in->tex == NULL) {
        return 0;
    }
    for (i = 0; i < in->ntex; i++) {
        in->tex[i].w = c->tex[i].w;
        in->tex[i].h = c->tex[i].h;
        in->tex[i].rgba = c->tex[i].rgba;
        in->tex[i].grass = bmap_grass_find(c->tex[i].name) != NULL || bmap_grass_hidden(c->tex[i].name);
    }
    for (i = 0; i < t->nd; i++) {
        const BmapDraw *dr = &t->d[i];

        if (dr->count >= 3u && dr->first + dr->count / 3u * 3u <= t->nv) {
            read_draw(t, dr, &in->tri[dr->first / 3u], &in->b[in->nb++]);
        }
    }
    return 1;
}

/* The other pictures of a material with a pattern animation (g_bmap_made_anim), when all have the first one's size. */
static void read_pats(const Ctx *c, const Model *md, Buf set, Input *in)
{
    unsigned mi, i, k;

    for (mi = 0; mi < md->nmats; mi++) {
        const Mat *mt = &md->mats[mi];
        PatPlay p;

        if (!mt->has_tex || !bmap_pat_play(g_bmap_made_anim, mt, &p) || p.set.p != NULL) {
            continue;
        }
        for (i = 0; i < in->ntex; i++) {
            RmTex *t = &in->tex[i];

            if (t->npat != 0u || strcmp(c->tex[i].name, mt->tex) != 0) {
                continue;
            }
            for (k = 0; k < p.npic; k++) {
                Image img;

                memset(&img, 0, sizeof img);
                if (bmap_decode_in(set, p.tex[k], p.pal[k], &img) != 0 || img.w != t->w || img.h != t->h) {
                    free(img.rgba);
                    break;
                }
                t->pat[k] = img.rgba;
            }
            t->npat = k == p.npic ? k : 0u;
        }
    }
}

static FILE *log_open(const char *env, const char *key, const char *ext)
{
    char path[600];

    snprintf(path, sizeof path, "%s/%s.%s", getenv(env), key, ext);
    return fopen(path, "wb");
}

/* (research: BMAP_REMADE_IN=dir writes what the builder gets, dir/<name>.rmi, so a small tool can run the builders on it
 * alone in a second, without the game: tools/rmrun.c) */
static void write_input(const Input *in, const char *key)
{
    const u32 head[2] = { in->nb, in->ntex };
    FILE *f = log_open("BMAP_REMADE_IN", key, "rmi");
    unsigned i, j;

    if (f == NULL) {
        return;
    }
    fwrite("RMI1", 1, 4, f);
    fwrite(head, 4, 2, f);
    for (i = 0; i < in->ntex; i++) {
        const int wh[2] = { in->tex[i].w, in->tex[i].h }, has = in->tex[i].rgba != NULL;

        fwrite(wh, 4, 2, f);
        fwrite(&has, 4, 1, f);
        if (has) {
            fwrite(in->tex[i].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
        }
    }
    for (i = 0; i < in->nb; i++) {
        const RmBatch *x = &in->b[i];
        const u8 f8[8] = { x->cull, x->bb, x->rgb[0], x->rgb[1], x->rgb[2], 0, 0, 0 };

        fwrite(&x->n, 4, 1, f);
        fwrite(&x->tex, 4, 1, f);
        fwrite(f8, 1, 8, f);
        fwrite(x->pivot, 4, 3, f);
        for (j = 0; j < x->n; j++) {
            const RmTri *q = &x->tri[j];
            const u8 c4[4] = { q->rgb[0], q->rgb[1], q->rgb[2], 0 };

            fwrite(q->p, 4, 9, f);
            fwrite(q->uv, 4, 6, f);
            fwrite(&q->id, 4, 1, f);
            fwrite(c4, 1, 4, f);
        }
    }
    fclose(f);
}

/* (research: BMAP_REMADE_DUMP=dir writes what the builder made, dir/<name>.bmc, the record a comparison with an earlier
 * build reads) */
static void write_made(const Done *d)
{
    const u32 head[5] = { (u32)d->ntex, d->ntwo, d->ndrop, d->nturn, d->ntri };
    FILE *f = log_open("BMAP_REMADE_DUMP", d->key, "bmc");
    unsigned i;

    if (f == NULL) {
        return;
    }
    fwrite("BMC2", 1, 4, f);
    fwrite(&d->flags, 4, 1, f);
    fwrite(head, 4, 5, f);
    for (i = 0; i < (unsigned)d->ntex; i++) {
        const int wh[2] = { d->tex[i].w, d->tex[i].h };
        const u8 fl[4] = { 0, 0, 0, 0 };

        fwrite(wh, 4, 2, f);
        fwrite(fl, 1, 4, f);
        fwrite(d->tex[i].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
    }
    fwrite(d->two, 4, d->ntwo, f);
    fwrite(d->drop, 4, d->ndrop, f);
    fwrite(d->turn, sizeof(DoneTurn), d->nturn, f);
    for (i = 0; i < d->ntri; i++) {
        const DoneTri *x = &d->tri[i];
        const u8 f8[8] = { x->cull, x->lit, x->rgb[0], x->rgb[1], x->rgb[2], x->kind, x->alpha, 0 };

        fwrite(&x->src, 4, 1, f);
        fwrite(&x->tex, 4, 1, f);
        fwrite(f8, 1, 8, f);
        fwrite(x->p, 4, 9, f);
        fwrite(x->uv, 4, 6, f);
        fwrite(x->n, 4, 3, f);
    }
    fclose(f);
}

/* Does draw x wear the picture `name`?  (the entry's key: "set|picture|palette") */
static int wears(const Ctx *c, const RmBatch *x, const char *name)
{
    const size_t len = strlen(name);
    const int ent = x->tex >= 0 && (size_t)x->tex < c->ntex ? c->texrefs[x->tex].ent : -1;
    const char *bar = ent >= 0 && (size_t)ent < c->nents ? strchr(c->ents[ent].key, '|') : NULL;

    return bar != NULL && strncmp(bar + 1, name, len) == 0 && bar[1u + len] == '|';
}

/* The things remade by their picture, wherever a chunk's mesh has it: each builder on its picture's draws. */
static void build_pictured(const Ctx *c, const Input *in, RmOut *o)
{
    RmBatch *own = (RmBatch *)calloc(in->nb ? in->nb : 1u, sizeof *own);
    const BmapRemade *p;
    unsigned i, k, n;

    for (k = 0; own != NULL && (p = bmap_remade_picture_at(k)) != NULL; k++) {
        for (i = n = 0; i < in->nb; i++) {
            if (wears(c, &in->b[i], p->name)) {
                own[n++] = in->b[i];
            }
        }
        if (n != 0u) {
            p->build(own, n, in->tex, in->ntex, p->opt, o);
        }
    }
    free(own);
}

/* The builder's lists become the record's, sorted by the triangles' names.  0: it changed nothing, or no memory. */
static int take_made(Done *d, RmOut *o)
{
    int i;

    if (o->fail || (o->ntri == 0 && o->ndrop == 0 && o->ntwo == 0 && o->nturn == 0 && o->flags == 0)) {
        return 0;
    }
    qsort(o->drop, o->ndrop, sizeof *o->drop, name_cmp);
    qsort(o->two, o->ntwo, sizeof *o->two, name_cmp);
    qsort(o->turn, o->nturn, sizeof *o->turn, name_cmp);
    d->flags = o->flags;
    d->ndrop = o->ndrop;
    d->drop = o->drop != NULL ? o->drop : (u32 *)calloc(1, sizeof(u32));
    d->ntri = o->ntri;
    d->tri = o->tri != NULL ? o->tri : (DoneTri *)calloc(1, sizeof(DoneTri));
    d->ntwo = o->ntwo;
    d->two = o->two != NULL ? o->two : (u32 *)calloc(1, sizeof(u32));
    d->nturn = o->nturn;
    d->turn = o->turn != NULL ? o->turn : (DoneTurn *)calloc(1, sizeof(DoneTurn));
    d->ntex = o->ntex;
    for (i = 0; i < o->ntex; i++) {
        d->tex[i].w = o->tex[i].w;
        d->tex[i].h = o->tex[i].h;
        d->tex[i].rgba = o->tex[i].rgba;
    }
    memset(o, 0, sizeof *o);
    return d->drop != NULL && d->tri != NULL && d->two != NULL && d->turn != NULL;
}

static void out_free(RmOut *o)
{
    int i;

    free(o->drop);
    free(o->two);
    free(o->turn);
    free(o->tri);
    for (i = 0; i < 8; i++) {
        free(o->tex[i].rgba);
    }
}

/* The model as the map makes it, standing alone at its own place under the fixed light, each triangle named ((draw command +
 * 1) << 16) | its place in the command's list.  0: there is nothing, or no memory. */
static int make_alone(Ctx *c, BmapScene *t, Model *md, const char *setkey, Buf set)
{
    const Done *keep = g_bmap_done;
    const Aff base = aff_identity();
    int rc;

    lights_fixed(&c->lights);
    c->obj = 1;
    g_bmap_done = NULL;
    g_bmap_research_ids = 1;
    rc = bmap_add_model(c, md, setkey, set, &base, GROUND_PLACED, NULL);
    g_bmap_research_ids = 0;
    g_bmap_done = keep;
    return rc == 0 && c->ntag != 0 && bmap_finish(c, t) == 0;
}

/*
 * Builds model `md`'s remade form into `d` (bmap_remade.h): the builder of
 * its line of the table gets the model's draws and textures and says which
 * triangles it leaves out and which it adds.  Returns 1 when it changed the
 * model.
 */
int bmap_remade_make(Done *d, const BmapRemade *e, Model *md, const char *setkey, Buf set)
{
    const int dump = getenv("BMAP_REMADE_DUMP") != NULL;
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    BmapScene t;
    Input in;
    RmOut o;
    unsigned i, k;
    int ok = 0;

    if (c == NULL) {
        return 0;
    }
    memset(&t, 0, sizeof t);
    memset(&in, 0, sizeof in);
    memset(&o, 0, sizeof o);
    if (make_alone(c, &t, md, setkey, set) && read_input(c, &t, &in)) {
        if (getenv("BMAP_REMADE_IN") != NULL) {
            write_input(&in, d->key);
        }
        read_pats(c, md, set, &in);
        if (e != NULL) {
            e->build(in.b, in.nb, in.tex, in.ntex, e->opt, &o);
        }
        if (d->key[0] == 'm') {         /* (a chunk's mesh) */
            build_pictured(c, &in, &o);
        }
        if (dump) {
            fprintf(stderr, "bmap: remade %s: %u new, %u left out, %u turned, %u both sides, flags %u%s\n", d->key, o.ntri, o.ndrop,
                    o.nturn, o.ntwo, o.flags, o.fail ? ", FAILED" : "");
        }
        ok = take_made(d, &o);
        if (ok && dump) {
            write_made(d);
        }
    }
    out_free(&o);
    free(in.b);
    free(in.tri);
    for (i = 0; in.tex != NULL && i < in.ntex; i++) {
        for (k = 0; k < 8u; k++) {
            free(in.tex[i].pat[k]);
        }
    }
    free(in.tex);
    free(t.v);
    free(t.d);
    bmap_ctx_free(c);
    return ok;
}
