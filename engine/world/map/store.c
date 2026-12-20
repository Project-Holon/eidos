/*
 * engine/world/map/store.c -- the remade models (../bmap_remade.h): made
 * once, kept for the run, and written to a folder for the next one.
 */

#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "remade_stamp.h"     /* the stamp of the code that makes the remade models (cmake/remade_stamp.cmake) */
#include "map.h"

Done g_bmap_dones[512];
unsigned g_bmap_ndones;
const Done *g_bmap_done;      /* the completion of the model bmap_add_model is adding */
int g_bmap_research_ids;      /* the models dump: a vertex's object number is its triangle's name */

static int remade_make(struct Done *d, const BmapRemade *e, Model *md, const char *setkey, Buf set);
static int store_load(struct Done *d, const BmapRemade *e, const Model *md);
static void store_save(const struct Done *d, const BmapRemade *e, const Model *md);
clock_t g_bmap_bt[BT_COUNT];
unsigned g_bmap_bt_n[BT_COUNT];

/* ---- the remade models' store (bmap.h, bmap_set_remade_store) ---- */
static char g_store_dir[600];
static unsigned long long g_store_stamp;

static unsigned long long store_fnv(unsigned long long h, const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    size_t i;

    for (i = 0; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

void bmap_set_remade_store(const char *dir, const char *stamp)
{
    if (getenv("EIDOS_REMADE_STORE") != NULL) {
        dir = getenv("EIDOS_REMADE_STORE");     /* (tests: one folder for runs with a profile each) */
    }
    snprintf(g_store_dir, sizeof g_store_dir, "%s", dir != NULL && getenv("EIDOS_NO_REMADE_STORE") == NULL ? dir : "");
    g_store_stamp = store_fnv(1469598103934665603ull, stamp != NULL ? stamp : "", stamp != NULL ? strlen(stamp) : 0u);
    /* (the code that makes the models is part of the stamp, not the program's file: a 64-bit build's and a console's
     * program cannot read its own file, and models of an older program were kept there for good) */
    g_store_stamp = store_fnv(g_store_stamp, EIDOS_REMADE_STAMP, sizeof EIDOS_REMADE_STAMP);
    if (g_store_dir[0] != '\0') {
#ifdef _WIN32
        (void)_mkdir(g_store_dir);
#else
        (void)mkdir(g_store_dir, 0755);
#endif
    }
}

const Done *bmap_done_get(const void *owner, int pack, unsigned id, Model *md, const char *setkey, Buf set)
{
    char key[24];

    snprintf(key, sizeof key, "b%d_%05u", pack, id);
    return bmap_done_get_key(owner, key, md, setkey, set);
}

/* The same for any key: "b0_00123" a building model, "m00505" the mesh of map chunk 505 (a room's own furniture and
 * walls, made for the field's camera). */
const Done *bmap_done_get_key(const void *owner, const char *key, Model *md, const char *setkey, Buf set)
{
    return bmap_done_get_posed(owner, key, 0u, md, setkey, set);
}

/* Does the mesh of a map chunk (key "m...") use a picture that is remade wherever it is (bmap_remade_picture_at:
 * the towns' bench)?  Then the chunk is remade with no table row of its own, or after its row's builder. */
static int remade_pictured(const char *key, const Model *md)
{
    const BmapRemade *p;
    unsigned i, k;

    if (key[0] != 'm') {
        return 0;
    }
    for (k = 0; (p = bmap_remade_picture_at(k)) != NULL; k++) {
        for (i = 0; i < md->nmats; i++) {
            if (md->mats[i].has_tex && strcmp(md->mats[i].tex, p->name) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

/* The records kept in memory, freed. */
static void dones_drop(void)
{
    unsigned i;

    for (i = 0; i < g_bmap_ndones; i++) {
        int t;

        for (t = 0; t < g_bmap_dones[i].ntex; t++) {
            free(g_bmap_dones[i].tex[t].rgba);
        }
        free(g_bmap_dones[i].two);
        free(g_bmap_dones[i].drop);
        free(g_bmap_dones[i].turn);
        free(g_bmap_dones[i].tri);
    }
    memset(g_bmap_dones, 0, sizeof g_bmap_dones);
    g_bmap_ndones = 0;
    g_bmap_done = NULL;
}

/* The same, for a model in a pose of its own (`pose`: its animations' frames, hashed): made and kept for that pose. */
const Done *bmap_done_get_posed(const void *owner, const char *key, u32 pose, Model *md, const char *setkey, Buf set)
{
    static u32 seen;
    unsigned i;
    Done *d = NULL;

    if (getenv("EIDOS_NO_REMADE") != NULL) {
        return NULL;
    }
    if (seen != bw_data_generation()) {
        /* The run went to the other version of the game (sdk/port.h,
         * bw_data_generation).  A record is found by its model's name, and
         * the other game's model of that name need not be the same model,
         * so none is kept: each is made again, or read from the store,
         * which does compare the model (store_sum). */
        seen = bw_data_generation();
        dones_drop();
    }
    for (i = 0; i < g_bmap_ndones && d == NULL; i++) {
        if (strcmp(g_bmap_dones[i].key, key) == 0 && g_bmap_dones[i].pose == pose) {
            d = &g_bmap_dones[i];
        }
    }
    if (d == NULL) {
        const BmapRemade *e = bmap_remade_find(key);

        if ((e == NULL && !remade_pictured(key, md)) || g_bmap_ndones >= 512u) {
            return NULL;                /* (not remade: nothing is kept for it) */
        }
        d = &g_bmap_dones[g_bmap_ndones++];
        memset(d, 0, sizeof *d);
        snprintf(d->key, sizeof d->key, "%s", key);
        d->pose = pose;
        if (!store_load(d, e, md)) {
            const clock_t t0 = clock();

            d->state = remade_make(d, e, md, setkey, set) ? 1 : -1;
            g_bmap_bt[BT_REMADE] += clock() - t0;
            g_bmap_bt_n[BT_REMADE]++;
            store_save(d, e, md);
        }
    }
    if (d->state != 1) {
        return NULL;
    }
    if (d->owner != owner) {            /* a new build: its textures are not in this scene yet */
        int t;

        d->owner = owner;
        for (t = 0; t < d->ntex; t++) {
            d->tex[t].scene = -1;
        }
    }
    return d;
}

/* What a stored model must match to be used: the program that made it, the model's settings and the model itself
 * (the game's own model record: another version of the game, a mod's model). */
static unsigned long long store_sum(const BmapRemade *e, const Model *md)
{
    unsigned long long h = g_store_stamp;

    /* (e NULL: a chunk remade for a picture of its mesh only; that table's part of the stamp) */
    h = store_fnv(h, e != NULL && e->opt != NULL ? e->opt : "", e != NULL && e->opt != NULL ? strlen(e->opt) : 0u);
    h = store_fnv(h, md->m.p, md->m.n);
    return h;
}

static void store_path(const Done *d, char *path, size_t n)
{
    snprintf(path, n, "%s/%s_%08x.rmc", g_store_dir, d->key, (unsigned)d->pose);
}

/* The stored form of the model into d (its state set: made, or "the builder made nothing"); 0 when there is none
 * that matches. */
static int store_load(Done *d, const BmapRemade *e, const Model *md)
{
    char path[720];
    unsigned long long sum = 0;
    u32 head[8];
    FILE *f;
    int t, ok = 0;

    if (g_store_dir[0] == '\0') {
        return 0;
    }
    store_path(d, path, sizeof path);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    if (getenv("BMAP_STORE_LOG") != NULL) {
        unsigned long long s2 = 0;
        u32 h2[8];
        long at = ftell(f);

        if (fread(h2, 4, 8, f) == 8 && fread(&s2, 8, 1, f) == 1) {
            fprintf(stderr, "store: %s file sum %llx want %llx (stamp %llx, model %u bytes) counts %u %u %u %u %u\n", d->key, s2,
                    store_sum(e, md), g_store_stamp, (unsigned)md->m.n, h2[2], h2[3], h2[4], h2[5], h2[6]);
        }
        fseek(f, at, SEEK_SET);
    }
    if (fread(head, 4, 8, f) != 8 || memcmp(head, "RMC1", 4) != 0 || fread(&sum, 8, 1, f) != 1
        || sum != store_sum(e, md) || head[2] > 8u || head[3] > 4000000u || head[4] > 4000000u || head[5] > 4000000u
        || head[6] > 4000000u) {
        fclose(f);
        return 0;
    }
    if (head[1] != 1u) {                /* (the builder made nothing: kept, so it is not run again) */
        fclose(f);
        d->state = -1;
        return 1;
    }
    d->ntex = (int)head[2];
    d->ntwo = head[3];
    d->ndrop = head[4];
    d->nturn = head[5];
    d->ntri = head[6];
    d->flags = head[7];
    d->two = (u32 *)calloc(d->ntwo + 1u, sizeof(u32));
    d->drop = (u32 *)calloc(d->ndrop + 1u, sizeof(u32));
    d->turn = (DoneTurn *)calloc(d->nturn + 1u, sizeof(DoneTurn));
    d->tri = (DoneTri *)calloc(d->ntri + 1u, sizeof(DoneTri));
    ok = d->two != NULL && d->drop != NULL && d->turn != NULL && d->tri != NULL;
    for (t = 0; ok && t < d->ntex; t++) {
        int wh[2];

        ok = fread(wh, 4, 2, f) == 2 && wh[0] > 0 && wh[1] > 0 && wh[0] <= 4096 && wh[1] <= 4096;
        if (ok) {
            d->tex[t].w = wh[0];
            d->tex[t].h = wh[1];
            d->tex[t].scene = -1;
            d->tex[t].rgba = (u8 *)malloc((size_t)wh[0] * (size_t)wh[1] * 4u);
            ok = d->tex[t].rgba != NULL
                 && fread(d->tex[t].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f) == (size_t)wh[0] * (size_t)wh[1];
        }
    }
    ok = ok && fread(d->two, 4, d->ntwo, f) == d->ntwo && fread(d->drop, 4, d->ndrop, f) == d->ndrop
         && fread(d->turn, sizeof(DoneTurn), d->nturn, f) == d->nturn
         && fread(d->tri, sizeof(DoneTri), d->ntri, f) == d->ntri;
    fclose(f);
    if (!ok) {
        /* (a cut-off file: nothing of it is kept, the model is made) */
        for (t = 0; t < 8; t++) {
            free(d->tex[t].rgba);
            d->tex[t].rgba = NULL;
        }
        free(d->two); free(d->drop); free(d->turn); free(d->tri);
        d->two = d->drop = NULL;
        d->turn = NULL;
        d->tri = NULL;
        d->ntex = 0;
        d->ntwo = d->ndrop = d->nturn = d->ntri = d->flags = 0;
        return 0;
    }
    d->state = 1;
    return 1;
}

/* The model just made, written for the next session (to a file of another name first: a write cut off leaves no
 * half file under the real name). */
static void store_save(const Done *d, const BmapRemade *e, const Model *md)
{
    char path[720], tmp[736];
    const unsigned long long sum = store_sum(e, md);
    u32 head[8];
    FILE *f;
    int t, ok;

    if (g_store_dir[0] == '\0') {
        return;
    }
    store_path(d, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.part", path);
    f = fopen(tmp, "wb");
    if (f == NULL) {
        return;
    }
    memcpy(head, "RMC1", 4);
    head[1] = d->state == 1 ? 1u : 0u;
    head[2] = d->state == 1 ? (u32)d->ntex : 0u;
    head[3] = d->state == 1 ? d->ntwo : 0u;
    head[4] = d->state == 1 ? d->ndrop : 0u;
    head[5] = d->state == 1 ? d->nturn : 0u;
    head[6] = d->state == 1 ? d->ntri : 0u;
    head[7] = d->flags;
    ok = fwrite(head, 4, 8, f) == 8 && fwrite(&sum, 8, 1, f) == 1;
    for (t = 0; ok && d->state == 1 && t < d->ntex; t++) {
        const int wh[2] = { d->tex[t].w, d->tex[t].h };

        ok = fwrite(wh, 4, 2, f) == 2
             && fwrite(d->tex[t].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f) == (size_t)wh[0] * (size_t)wh[1];
    }
    if (ok && d->state == 1) {
        ok = fwrite(d->two, 4, d->ntwo, f) == d->ntwo && fwrite(d->drop, 4, d->ndrop, f) == d->ndrop
             && fwrite(d->turn, sizeof(DoneTurn), d->nturn, f) == d->nturn
             && fwrite(d->tri, sizeof(DoneTri), d->ntri, f) == d->ntri;
    }
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);
        ok = rename(tmp, path) == 0;
    }
    if (!ok) {
        remove(tmp);
    }
}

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

/*
 * Builds model `md`'s remade form into `d` (bmap_remade.h).  The model is
 * made as the map makes it, standing alone at its own place under the fixed
 * light, each triangle named ((draw command + 1) << 16) | its place in the
 * command's list; the builder gets its draws and its textures and says which
 * triangles it leaves out and which it adds.  Returns 1 when the builder
 * changed the model.  Research: BMAP_REMADE_DUMP=dir writes what it made as
 * dir/<name>.bmc (the record a comparison with an earlier build reads).
 */
static int remade_make(Done *d, const BmapRemade *e, Model *md, const char *setkey, Buf set)
{
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    const Done *keep = g_bmap_done;
    Aff base = aff_identity();
    BmapScene t;
    RmBatch *bt = NULL;
    RmTri *tri = NULL;
    RmTex *tx = NULL;
    RmOut o;
    unsigned i, j, nb = 0;
    int rc, ok = 0;

    memset(&t, 0, sizeof t);
    memset(&o, 0, sizeof o);
    if (c == NULL) {
        return 0;
    }
    lights_fixed(&c->lights);
    c->obj = 1;
    g_bmap_done = NULL;
    g_bmap_research_ids = 1;
    rc = bmap_add_model(c, md, setkey, set, &base, 2, NULL);
    g_bmap_research_ids = 0;
    g_bmap_done = keep;
    if (rc != 0 || c->ntag == 0 || bmap_finish(c, &t) != 0) {
        goto out;
    }
    bt = (RmBatch *)calloc(t.nd ? t.nd : 1u, sizeof *bt);
    tri = (RmTri *)calloc(t.nv / 3u + 1u, sizeof *tri);
    tx = (RmTex *)calloc(c->ntex ? c->ntex : 1u, sizeof *tx);
    if (bt == NULL || tri == NULL || tx == NULL) {
        goto out;
    }
    for (i = 0; i < c->ntex; i++) {
        tx[i].w = c->tex[i].w;
        tx[i].h = c->tex[i].h;
        tx[i].rgba = c->tex[i].rgba;
    }
    for (i = 0; i < t.nd; i++) {
        const BmapDraw *dr = &t.d[i];
        unsigned n = dr->count / 3u * 3u;
        double sum[3] = { 0.0, 0.0, 0.0 };
        RmBatch *x;

        if (n == 0 || dr->first + n > t.nv) {
            continue;
        }
        x = &bt[nb++];
        x->tri = &tri[dr->first / 3u];
        x->n = n / 3u;
        x->tex = dr->tex;
        x->cull = dr->cull;
        x->bb = dr->billboard;
        memcpy(x->pivot, dr->pivot, sizeof x->pivot);
        for (j = 0; j < n; j++) {
            const BmapVertex *v = &t.v[dr->first + j];
            RmTri *q = &tri[(dr->first + j) / 3u];
            unsigned k = j % 3u;

            q->p[k][0] = v->x; q->p[k][1] = v->y; q->p[k][2] = v->z;
            q->uv[k][0] = v->u; q->uv[k][1] = v->v;
            q->crgb[k][0] = v->r; q->crgb[k][1] = v->g; q->crgb[k][2] = v->b;
            if (k == 0) {
                q->id = v->obj;
            }
            if (k == 2) {
                q->rgb[0] = (u8)(((unsigned)v[-2].r + v[-1].r + v->r) / 3u);
                q->rgb[1] = (u8)(((unsigned)v[-2].g + v[-1].g + v->g) / 3u);
                q->rgb[2] = (u8)(((unsigned)v[-2].b + v[-1].b + v->b) / 3u);
            }
            sum[0] += v->r; sum[1] += v->g; sum[2] += v->b;
        }
        for (j = 0; j < 3; j++) {
            x->rgb[j] = (u8)(sum[j] / (double)n);
        }
    }
    /* (research: BMAP_REMADE_IN=dir writes what the builder gets, dir/<name>.rmi, so a small tool can run the
     * builders on it alone in a second, without the game: tools/rmrun.c) */
    if (getenv("BMAP_REMADE_IN") != NULL) {
        char path[600];
        FILE *f;

        snprintf(path, sizeof path, "%s/%s.rmi", getenv("BMAP_REMADE_IN"), d->key);
        f = fopen(path, "wb");
        if (f != NULL) {
            u32 n2[2] = { nb, (u32)c->ntex };

            fwrite("RMI1", 1, 4, f);
            fwrite(n2, 4, 2, f);
            for (i = 0; i < (unsigned)c->ntex; i++) {
                int wh[2] = { tx[i].w, tx[i].h }, has = tx[i].rgba != NULL;

                fwrite(wh, 4, 2, f);
                fwrite(&has, 4, 1, f);
                if (has) {
                    fwrite(tx[i].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
                }
            }
            for (i = 0; i < nb; i++) {
                const RmBatch *x = &bt[i];
                u8 f8[8] = { x->cull, x->bb, x->rgb[0], x->rgb[1], x->rgb[2], 0, 0, 0 };

                fwrite(&x->n, 4, 1, f);
                fwrite(&x->tex, 4, 1, f);
                fwrite(f8, 1, 8, f);
                fwrite(x->pivot, 4, 3, f);
                for (j = 0; j < x->n; j++) {
                    const RmTri *q = &x->tri[j];
                    u8 c4[4] = { q->rgb[0], q->rgb[1], q->rgb[2], 0 };

                    fwrite(q->p, 4, 9, f);
                    fwrite(q->uv, 4, 6, f);
                    fwrite(&q->id, 4, 1, f);
                    fwrite(c4, 1, 4, f);
                }
            }
            fclose(f);
        }
    }
    if (e != NULL) {
        e->build(bt, nb, tx, (unsigned)c->ntex, e->opt, &o);
    }
    if (d->key[0] == 'm') {
        /* the things remade by their picture, wherever a chunk's mesh has it: each builder on its picture's draws */
        RmBatch *pb = (RmBatch *)calloc(nb ? nb : 1u, sizeof *pb);
        const BmapRemade *p;
        unsigned k;

        for (k = 0; pb != NULL && (p = bmap_remade_picture_at(k)) != NULL; k++) {
            const size_t len = strlen(p->name);
            unsigned npb = 0;

            for (i = 0; i < nb; i++) {
                const int ti = bt[i].tex;
                const int ent = ti >= 0 && (size_t)ti < c->ntex ? c->texrefs[ti].ent : -1;
                const char *bar = ent >= 0 && (size_t)ent < c->nents ? strchr(c->ents[ent].key, '|') : NULL;

                /* (the entry's key: "set|picture|palette") */
                if (bar != NULL && strncmp(bar + 1, p->name, len) == 0 && bar[1u + len] == '|') {
                    pb[npb++] = bt[i];
                }
            }
            if (npb != 0u) {
                p->build(pb, npb, tx, (unsigned)c->ntex, p->opt, &o);
            }
        }
        free(pb);
    }
    if (getenv("BMAP_REMADE_DUMP") != NULL) {
        fprintf(stderr, "bmap: remade %s: %u new, %u left out, %u turned, %u both sides, flags %u%s\n", d->key, o.ntri, o.ndrop,
                o.nturn, o.ntwo, o.flags, o.fail ? ", FAILED" : "");
    }
    if (o.fail || (o.ntri == 0 && o.ndrop == 0 && o.ntwo == 0 && o.nturn == 0 && o.flags == 0)) {
        goto out;
    }
    qsort(o.drop, o.ndrop, sizeof *o.drop, u32_cmp);
    qsort(o.two, o.ntwo, sizeof *o.two, u32_cmp);
    qsort(o.turn, o.nturn, sizeof *o.turn, u32_cmp);      /* (by the triangle's name, its first member) */
    d->flags = o.flags;
    d->ndrop = o.ndrop;
    d->drop = o.drop != NULL ? o.drop : (u32 *)calloc(1, sizeof(u32));
    d->ntri = o.ntri;
    d->tri = o.tri != NULL ? o.tri : (DoneTri *)calloc(1, sizeof(DoneTri));
    d->ntwo = o.ntwo;
    d->two = o.two != NULL ? o.two : (u32 *)calloc(1, sizeof(u32));
    d->nturn = o.nturn;
    d->turn = o.turn != NULL ? o.turn : (DoneTurn *)calloc(1, sizeof(DoneTurn));
    d->ntex = o.ntex;
    for (i = 0; i < (unsigned)o.ntex; i++) {
        d->tex[i].w = o.tex[i].w;
        d->tex[i].h = o.tex[i].h;
        d->tex[i].rgba = o.tex[i].rgba;
    }
    memset(&o, 0, sizeof o);            /* (its lists are the record's now) */
    ok = d->drop != NULL && d->tri != NULL && d->two != NULL && d->turn != NULL;
    if (ok && getenv("BMAP_REMADE_DUMP") != NULL) {
        char path[600];
        FILE *f;

        snprintf(path, sizeof path, "%s/%s.bmc", getenv("BMAP_REMADE_DUMP"), d->key);
        f = fopen(path, "wb");
        if (f != NULL) {
            u32 n5[5] = { (u32)d->ntex, d->ntwo, d->ndrop, d->nturn, d->ntri };

            fwrite("BMC2", 1, 4, f);
            fwrite(&d->flags, 4, 1, f);
            fwrite(n5, 4, 5, f);
            for (i = 0; i < (unsigned)d->ntex; i++) {
                int wh[2] = { d->tex[i].w, d->tex[i].h };
                u8 fl[4] = { 0, 0, 0, 0 };

                fwrite(wh, 4, 2, f);
                fwrite(fl, 1, 4, f);
                fwrite(d->tex[i].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
            }
            fwrite(d->two, 4, d->ntwo, f);
            fwrite(d->drop, 4, d->ndrop, f);
            fwrite(d->turn, sizeof(DoneTurn), d->nturn, f);
            for (i = 0; i < d->ntri; i++) {
                const DoneTri *x = &d->tri[i];
                u8 f8[8] = { x->cull, x->lit, x->rgb[0], x->rgb[1], x->rgb[2], x->kind, x->alpha, 0 };

                fwrite(&x->src, 4, 1, f);
                fwrite(&x->tex, 4, 1, f);
                fwrite(f8, 1, 8, f);
                fwrite(x->p, 4, 9, f);
                fwrite(x->uv, 4, 6, f);
                fwrite(x->n, 4, 3, f);
            }
            fclose(f);
        }
    }
out:
    free(o.drop);
    free(o.two);
    free(o.turn);
    free(o.tri);
    for (i = 0; i < 8u; i++) {
        free(o.tex[i].rgba);
    }
    free(bt);
    free(tri);
    free(tx);
    free(t.v);
    free(t.d);
    for (i = 0; i < c->nents; i++) {
        free(c->ents[i].rgba);
    }
    if (c->tex != NULL) {
        for (i = 0; i < c->ntex; i++) {
            free(c->tex[i].rgba);
        }
    }
    for (i = 0; i < c->narcs; i++) {
        bw_arc_close(&c->arcs[i].f);
    }
    free(c->ents);
    free(c->tex);
    free(c->texrefs);
    free(c->v);
    free(c->tag);
    free(c->gt);
    free(c->walk);
    for (i = 0; i < c->nuva; i++) {
        free(c->uva[i].m);
    }
    free(c->uva);
    free((void *)c->uva_key);
    free(c);
    return ok;
}

/* All the models of this stamp are in the store (bmap_prepare went through): its mark, a file beside them. */
static void prepared_path(char *path, size_t n)
{
    snprintf(path, n, "%s/prepared.txt", g_store_dir);
}

int bmap_prepared(void)
{
    char path[720];
    unsigned long long sum = 0;
    FILE *f;
    int ok;

    if (g_store_dir[0] == '\0') {
        return 0;
    }
    prepared_path(path, sizeof path);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    ok = fscanf(f, "%llx", &sum) == 1 && sum == g_store_stamp;
    fclose(f);
    return ok;
}

/* The place of a remade model in the table, when it was not made yet in this run of bmap_prepare; -1. */
static int prepare_want(const char *key, const unsigned char *had)
{
    const BmapRemade *e = bmap_remade_find(key);
    const ptrdiff_t at = e != NULL ? e - bmap_remade_at(0) : -1;

    return at >= 0 && at < 512 && !had[at] ? (int)at : -1;
}

int bmap_prepare(volatile int *done, volatile int *total, volatile int *stop)
{
    static unsigned char had[512], area_had[65536 / 8], chunk_had[65536 / 8];
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    Blob headers, chunk, matrix;
    unsigned zone, nz, i, n = 0;
    int rc = -1;

    memset(had, 0, sizeof had);
    memset(area_had, 0, sizeof area_had);
    memset(chunk_had, 0, sizeof chunk_had);
    memset(&headers, 0, sizeof headers);
    while (bmap_remade_at(n) != NULL) {
        n++;
    }
    *done = 0;
    *total = (int)n;
    if (c == NULL || g_store_dir[0] == '\0' || bmap_read_flat("a/0/1/3", &c->area_file) != 0
        || bmap_arc_load(c, "a/0/1/2", 0, &headers) != 0) {
        goto out;
    }
    dones_drop();
    nz = (unsigned)(headers.n / 48u);
    for (zone = 0; zone < nz && !*stop; zone++) {
        const Buf hb = bb_of(&headers);
        const unsigned area = rd16(hb, zone * 48u + 2u);
        char key[24], set[40];
        Area *ar;
        Buf mb;
        unsigned w, h, k;
        Blob *gs;
        int at;

        ar = bmap_area_get(c, area);
        if (ar == NULL) {
            continue;
        }
        if (!(area_had[area >> 3] & (1u << (area & 7u)))) {
            area_had[area >> 3] |= (unsigned char)(1u << (area & 7u));
            snprintf(set, sizeof set, "b%d_%u", ar->indoor, ar->id);
            for (i = 0; i < ar->nb && !*stop; i++) {
                snprintf(key, sizeof key, "b%d_%05u", ar->indoor, ar->bids[i]);
                if ((at = prepare_want(key, had)) >= 0) {
                    (void)bmap_done_get_key(c, key, &ar->bmodels[i], set, bb_of(&ar->btex));
                    dones_drop();
                    had[at] = 1;
                    ++*done;
                }
            }
        }
        memset(&matrix, 0, sizeof matrix);
        if (bmap_arc_load(c, "a/0/0/9", rd16(hb, zone * 48u + 4u), &matrix) == 0) {
            mb = bb_of(&matrix);
            w = rd16(mb, 4);
            h = rd16(mb, 6);
            for (k = 0; 8u + (size_t)(k + 1u) * 4u <= mb.n && k < w * h && !*stop; k++) {
                const unsigned ch = rd32(mb, 8u + k * 4u);
                Model md;

                if (ch == NO_CHUNK || ch > 65535u || (chunk_had[ch >> 3] & (1u << (ch & 7u)))) {
                    continue;
                }
                chunk_had[ch >> 3] |= (unsigned char)(1u << (ch & 7u));
                snprintf(key, sizeof key, "m%05u", ch);
                if ((at = prepare_want(key, had)) < 0 || bmap_arc_load(c, "a/0/0/8", ch, &chunk) != 0) {
                    continue;
                }
                gs = bmap_ground_set(c, ar->texset);
                snprintf(set, sizeof set, "g%u", ar->texset);
                if (gs != NULL && rd32(bb_of(&chunk), 4) < chunk.n
                    && bmap_model_parse(sub(bb_of(&chunk), rd32(bb_of(&chunk), 4)), &md) == 0) {
                    (void)bmap_done_get_key(c, key, &md, set, bb_of(gs));
                    model_free(&md);
                    dones_drop();
                    had[at] = 1;
                    ++*done;
                }
                blob_free(&chunk);
            }
            blob_free(&matrix);
        }
        /* (the areas and the ground sets of this zone are not kept: the tables hold 64 of each) */
        for (i = 0; i < c->nareas; i++) {
            bmap_area_free(&c->areas[i]);
        }
        c->nareas = 0;
        for (i = 0; i < c->ntsets; i++) {
            blob_free(&c->tsets[i]);
        }
        c->ntsets = 0;
    }
    rc = *stop ? 1 : 0;
out:
    if (c != NULL) {
        for (i = 0; i < c->narcs; i++) {
            bw_arc_close(&c->arcs[i].f);
        }
        blob_free(&c->area_file);
        free(c);
    }
    blob_free(&headers);
    if (rc == 0) {
        char path[720];
        FILE *f;

        prepared_path(path, sizeof path);
        f = fopen(path, "wb");
        if (f != NULL) {
            fprintf(f, "%llx\n", g_store_stamp);
            fclose(f);
        }
        *done = *total;                 /* (a few entries name models no map holds by that name: live objects) */
    }
    return rc;
}
