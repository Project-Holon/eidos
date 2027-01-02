/*
 * engine/world/map/mesh.c -- a model added to the scene, triangle by
 * triangle, lit and placed.
 */

#include "map.h"
#include "../shadow_names.h"

int bmap_add_tri(Ctx *c, const BmapVertex t[3], const TriTag *tag, const float pos[3][3], int ground, int level_ok)
{
    BmapVertex *nv;
    TriTag *ng;
    size_t cap1 = c->vcap, cap2 = c->tcap;

    nv = (BmapVertex *)grow(c->v, &cap1, c->nv + 3u, sizeof *nv);
    if (nv == NULL) {
        return -1;
    }
    c->v = nv;
    c->vcap = cap1;
    ng = (TriTag *)grow(c->tag, &cap2, c->ntag, sizeof *ng);
    if (ng == NULL) {
        return -1;
    }
    c->tag = ng;
    c->tcap = cap2;
    memcpy(&c->v[c->nv], t, 3u * sizeof *t);
    c->nv += 3u;
    c->tag[c->ntag] = *tag;
    c->tag[c->ntag].mount = c->cur_mount;
    c->tag[c->ntag++].bob = c->cur_bob;
    if (ground && level_ok && !tag->far) {
        GTri *g = (GTri *)grow(c->gt, &c->gcap, c->ngt, sizeof *g);

        if (g == NULL) {
            return -1;
        }
        c->gt = g;
        memcpy(g[c->ngt].p, pos, sizeof g[0].p);
        g[c->ngt].water = tag->translucent;
        g[c->ngt].placed = (u8)(ground == GROUND_PLACED || ground == GROUND_PLACED_MADE);
        g[c->ngt].made = (u8)(ground == GROUND_MESH_MADE || ground == GROUND_PLACED_MADE);
        c->ngt++;
    }
    return 0;
}

/* A picture with clear pixels is no floor (leaf cards, grass tufts, a fence's top), except a grating the player
 * walks on: Tubeline Bridge's deck (texture h03_02 of the bridge's set g46, 45% clear between its bars; without
 * it the battle stood on the girders 146 under the deck); and Route 7's plank walkway over the long grass (texture
 * gura_hasi01 of the route's set g38: the planks share their picture with the posts' cut-out feet; without it a
 * battle against a trainer on the walkway stood on the ground 32 under the planks, which then cut across it). */
static int walked_grating(const char *key)
{
    return strncmp(key, "g46|h03_02|", 11) == 0 || strncmp(key, "g38|gura_hasi01|", 16) == 0;
}

/* One draw command of the model being added. */
typedef struct {
    Ctx *c;
    const Model *md;
    Done *dn;                           /* the model's completion, or NULL */
    const Aff *base;                    /* where the model stands */
    int ground;                         /* GROUND_* */
    unsigned di;                        /* the draw command's number */
    const DrawCmd *dc;
    const Mat *mt;
    Aff node;                           /* its node, in the world */
    TriTag tag;                         /* what its triangles share */
    int tw, th;                         /* its texture's size */
    int cutout;                         /* its picture has clear pixels, and is nothing the player walks on */
    int lit;                            /* its vertices with a normal take the map's light */
    unsigned short made_pat;            /* the pattern animation of the completion's own pictures; 0: none */
    int shaded;                         /* and one of them had a normal, drawn or left out */
} Draw;

static int has_normal(const Vtx *v)
{
    return v->nrm[0] != 0.0f || v->nrm[1] != 0.0f || v->nrm[2] != 0.0f;
}

static void turn_by(const Aff *m, const float in[3], float out[3])
{
    int q;

    for (q = 0; q < 3; q++) {
        out[q] = in[0] * m->r[0][q] + in[1] * m->r[1][q] + in[2] * m->r[2][q];
    }
}

static u8 byte_of(float part)
{
    return (u8)(part * 255.0f + 0.5f);
}

/* A vertex of the map's own at p; `n`: its normal in the world when the light falls on it, else NULL. */
static void put_vertex(Draw *d, BmapVertex *o, const Vtx *v, const float p[3], float *n)
{
    float col[3];

    col[0] = v->col[0]; col[1] = v->col[1]; col[2] = v->col[2];
    if (n != NULL) {
        vnorm(n);
        bmap_shade(&d->c->lights, d->mt, n, col);
    }
    o->x = p[0]; o->y = p[1]; o->z = p[2];
    o->u = v->uv[0] / (float)d->tw;
    o->v = v->uv[1] / (float)d->th;
    if (d->mt->vertex_color || n != NULL) {
        o->r = byte_of(col[0]); o->g = byte_of(col[1]); o->b = byte_of(col[2]);
    } else {
        o->r = o->g = o->b = 255;
    }
    o->a = (u8)(d->mt->alpha * 255u / 31u);
    o->obj = d->ground == GROUND_MESH ? 0u : d->c->obj;         /* (a placed model: its own number) */
    if (d->dn != NULL && (d->dn->flags & 1u) && !g_bmap_research_ids && d->ground != GROUND_MESH) {
        o->obj |= 0xC0000000u;          /* (the whole model rests on the floor: rest_bodies) */
    }
}

/* The face's normal, its length not made 1.  Returns that length. */
static float face_normal(const float p[3][3], float n[3])
{
    float e1[3], e2[3];
    int q;

    for (q = 0; q < 3; q++) {
        e1[q] = p[1][q] - p[0][q];
        e2[q] = p[2][q] - p[0][q];
    }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    return sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
}

/* The turned copy of triangle `id` the completion asks for, or NULL. */
static const DoneTurn *turn_of(const Done *dn, u32 id)
{
    u32 lo = 0, hi = dn->nturn;

    while (lo < hi) {
        const u32 mid = (lo + hi) / 2u;

        if (dn->turn[mid].id < id) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < dn->nturn && dn->turn[lo].id == id ? &dn->turn[lo] : NULL;
}

/* A triangle's turned copy: the same corners turned half round in the model's space, the normals with them, lit the same
 * way. */
static int add_turned(Draw *d, const Vtx v[3], const DoneTurn *turn)
{
    const Aff *nw = &d->md->world[d->dc->node];
    BmapVertex bv[3];
    float p[3][3];
    int k, q;

    for (k = 0; k < 3; k++) {
        float lp[3], mp[3], mn[3], n[3];
        const int lit = d->lit && has_normal(&v[k]);

        for (q = 0; q < 3; q++) {
            lp[q] = v[k].pos[q] * d->md->pos_scale;
        }
        aff_apply(nw, lp, mp);
        mp[0] = 2.0f * turn->cx - mp[0];
        mp[2] = 2.0f * turn->cz - mp[2];
        aff_apply(d->base, mp, p[k]);
        if (lit) {
            turn_by(nw, v[k].nrm, mn);
            mn[0] = -mn[0];
            mn[2] = -mn[2];
            turn_by(d->base, mn, n);
        }
        put_vertex(d, &bv[k], &v[k], p[k], lit ? n : NULL);
    }
    return bmap_add_tri(d->c, bv, &d->tag, (const float (*)[3])p, 0, 0);
}

/* A triangle of the map's own.  A level one is a surface for what is placed over it. */
static int add_own(Draw *d, const Vtx v[3], u32 id, const TriTag *tag)
{
    BmapVertex bv[3];
    float p[3][3], n[3], len;
    int k, q;

    for (k = 0; k < 3; k++) {
        float lp[3];
        const int lit = d->lit && has_normal(&v[k]);

        for (q = 0; q < 3; q++) {
            lp[q] = v[k].pos[q] * d->md->pos_scale;
        }
        aff_apply(&d->node, lp, p[k]);
        if (lit) {
            turn_by(&d->node, v[k].nrm, n);
            d->shaded = 1;
        }
        put_vertex(d, &bv[k], &v[k], p[k], lit ? n : NULL);
        if (g_bmap_research_ids) {
            bv[k].obj = id;
        }
    }
    len = face_normal((const float (*)[3])p, n);
    return bmap_add_tri(d->c, bv, tag, (const float (*)[3])p, d->ground,
                        len > 0.0f && fabsf(n[1]) >= 0.5f * len && d->dc->bb == 0 && !d->cutout);
}

/* What a triangle the completion made is drawn with: the draw command's material, with the triangle's own changes. */
static void made_tag(const Draw *d, const DoneTri *x, TriTag *t)
{
    static const float zero[3] = { 0, 0, 0 };
    Ctx *c = d->c;
    const unsigned anim = d->tag.uvanim;

    *t = d->tag;
    t->bb = 0;
    t->cull = x->cull;
    /* (a held animation, one frame: the source's state as the field had it, kept) */
    if (!(x->tex < 0 && anim != 0 && anim <= c->nuva && c->uva[anim - 1].frames <= 1u)) {
        t->uvanim = 0;
    }
    if (x->kind == 1) {
        /* a piece that keeps the battle's own directions (a shadow that falls the way the Pokemon's shadows fall,
         * toward the foe's side): placed about the object's place with its own axes as the battle's, as a
         * camera-facing picture is, but never turned (billboard kind 3: bmap_place_spec scales its offsets, the
         * renderers leave it) */
        t->bb = 3;
        aff_apply(d->base, zero, t->pivot);
    }
    if (x->tex >= 0) {
        t->tex = bmap_done_tex(c, d->dn, x->tex);
        t->translucent = 0;
        t->patanim = x->alpha == 0 ? d->made_pat : 0;
        t->painted = 0;
    }
    if (x->alpha != 0) {
        /* a see-through piece (a shadow, as the game draws a Pokemon's: half see-through) */
        t->alpha = x->alpha;
        t->translucent = 1;
        t->painted = 1;
    }
}

/* Is the made triangle a surface for the placed models over it, as the map's own face it stands for was (a counter's top set
 * down with its base: the cash register placed on it found nothing under it and stayed in the air)?  It is when it lies
 * level and looks up: by its corners' order, or either way when it is drawn from both sides.  Not a piece that turns with
 * the battle (kind 1), a picture that faces the camera, or a cut-out picture, as for the map's own faces. */
static int made_surface(const Draw *d, const DoneTri *x, const float p[3][3])
{
    float n[3];
    const float len = face_normal(p, n);

    return (d->ground == GROUND_MESH || d->ground == GROUND_PLACED) && x->kind != 1 && x->alpha == 0 && d->dc->bb == 0 && len > 0.0f
           && (x->cull == 0 ? fabsf(n[1]) : n[1]) >= 0.5f * len && !d->cutout;
}

/* A triangle the completion made that takes this draw command's material. */
static int add_made(Draw *d, const DoneTri *x)
{
    BmapVertex bv[3];
    float p[3][3], n[3], col[3];
    TriTag tag;
    /* (lit as its source is: by the light when the draw's own faces are, else its source's vertex colour, as the builder
     * gave it) */
    const int by_light = x->lit && d->mt->light_mask != 0u && d->shaded;
    /* (the top bit: a completion's own triangles, which the battle's search for flat cut-out cards passes over: they are a
     * body, and there are thousands; a room's mesh remade too, object 0 with the top bit: the battle's search for floor
     * pictures must not lay a seat's top on the floor; the next bit: a body that rests on the floor under it, rest_bodies) */
    const u32 obj = d->ground == GROUND_MESH ? 0x80000000u
                    : d->c->obj | 0x80000000u | (x->kind == 2 || (d->dn->flags & 1u) ? 0x40000000u : 0u);
    int k, q;

    made_tag(d, x, &tag);
    turn_by(d->base, x->n, n);
    vnorm(n);
    for (q = 0; q < 3; q++) {
        col[q] = x->rgb[q] / 255.0f;
    }
    if (by_light) {
        bmap_shade(&d->c->lights, d->mt, n, col);
    }
    for (k = 0; k < 3; k++) {
        aff_apply(d->base, x->p[k], p[k]);
        for (q = 0; q < 3 && x->kind == 1; q++) {
            p[k][q] = tag.pivot[q] + x->p[k][q];
        }
        bv[k].x = p[k][0]; bv[k].y = p[k][1]; bv[k].z = p[k][2];
        bv[k].u = x->uv[k][0];
        bv[k].v = x->uv[k][1];
        for (q = 0; q < 3; q++) {
            /* (a copy that carries its source's colour corner by corner: a wall's shade runs on across its two triangles,
             * as on the map's own face; one colour a triangle shows the diagonal.  Not a copy the light shades: that one
             * has its own side's light, one colour a face) */
            (&bv[k].r)[q] = x->corners && !by_light ? x->crgb[k][q] : byte_of(col[q]);
        }
        bv[k].a = x->alpha != 0 ? (u8)(x->alpha * 255u / 31u) : 255;
        bv[k].obj = obj;
    }
    return bmap_add_tri(d->c, bv, &tag, (const float (*)[3])p,
                        d->ground == GROUND_MESH ? GROUND_MESH_MADE : d->ground == GROUND_PLACED ? GROUND_PLACED_MADE : 0,
                        made_surface(d, x, (const float (*)[3])p));
}

/* Where a picture that faces the camera turns.  It replaces the node's rotation by the camera's: the node keeps the
 * translation (the pivot) and the scale only, so the card's offsets from the pivot carry no stale rotation. */
static void set_pivot(Draw *d)
{
    static const float zero[3] = { 0, 0, 0 };
    Aff *node = &d->node;
    int ax, ay;

    aff_apply(node, zero, d->tag.pivot);
    for (ax = 0; ax < 3; ax++) {
        const float sc = sqrtf(node->r[ax][0] * node->r[ax][0] + node->r[ax][1] * node->r[ax][1] + node->r[ax][2] * node->r[ax][2]);

        for (ay = 0; ay < 3; ay++) {
            node->r[ax][ay] = ax == ay ? sc : 0.0f;
        }
    }
}

/* The draw command's material: its texture, its light, what its triangles share. */
static void read_material(Draw *d, const char *setkey, Buf set, const BldAnim *anim)
{
    Ctx *c = d->c;
    const Mat *mt = d->mt;
    const int ent = mt->has_tex ? bmap_tex_ent(c, setkey, set, mt) : -1;
    const int tex = ent >= 0 ? bmap_tex_ref(c, ent, mt) : -1;

    if (getenv("BMAP_MAT_LOG") != NULL && !c->cur_far) {    /* research: the names the map's makers gave */
        fprintf(stderr, "bmap: mat set %s material %s texture %s palette %s scene texture %d polygon attributes %08X\n", setkey,
                mt->name, mt->has_tex ? mt->tex : "-", mt->has_pal ? mt->pal : "-", tex, (unsigned)mt->poly);
    }
    d->tw = tex >= 0 ? c->tex[tex].w : 1;
    d->th = tex >= 0 ? c->tex[tex].h : 1;
    d->cutout = ent >= 0 && c->ents[ent].cutout && !walked_grating(c->ents[ent].key);
    d->lit = mt->light_mask != 0u && d->dc->bb == 0;
    d->tag.tex = tex;
    d->tag.alpha = (u8)mt->alpha;
    d->tag.cull = (u8)(mt->cullbits == 3u ? 0 : mt->cullbits == 2u ? 1 : 2);
    d->tag.translucent = (u8)(mt->alpha < 31u || (ent >= 0 && c->ents[ent].partial));
    d->tag.bb = d->dc->bb;
    d->tag.far = c->cur_far;
    d->tag.holes = (u8)(ent >= 0 && c->ents[ent].cutout);
    d->tag.painted = (u8)(says_shadow(mt->name) || (mt->has_tex && says_shadow(mt->tex)) ? 1 : !mt->has_tex ? 0 : tree_foot(mt->tex) ? 2 : leaves_aloft(mt->tex) ? 3 : 0);
    d->tag.uvanim = anim != NULL ? bmap_uv_anim(c, anim, mt->name) : 0;
    {
        PatPlay p;

        if (bmap_pat_play(anim, mt, &p)) {
            if (d->dn != NULL && (d->dn->flags & RM_FLAG_PAT) && (unsigned)d->dn->ntex >= p.npic) {
                int made[PAT_PICS];
                unsigned i;

                for (i = 0; i < p.npic; i++) {
                    made[i] = bmap_done_tex(c, d->dn, (int)i);
                }
                d->made_pat = bmap_pat_add(c, d->dn->key, &p, made);
            } else {
                d->tag.patanim = bmap_pat_anim(c, &p, mt, setkey, set);
            }
        }
    }
}

/* The draw command's triangles: the map's own, less those the completion leaves out, with the turned copies it asks for; then
 * the ones it made. */
static int add_draw(Draw *d)
{
    const Done *dn = d->dn;
    Buf dl = sub(d->md->m, d->md->shapes[d->dc->shape].off);
    TriList tl;
    size_t ti;
    u32 xi;
    int rc = 0;

    if (dl.n > d->md->shapes[d->dc->shape].size) {
        dl.n = d->md->shapes[d->dc->shape].size;
    }
    memset(&tl, 0, sizeof tl);
    rc = bmap_decode_list(dl, &tl) != 0 ? -1 : 0;
    for (ti = 0; rc == 0 && ti + 3u <= tl.n; ti += 3u) {
        const u32 id = ((u32)(d->di + 1u) << 16) | (u32)(ti / 3u);
        TriTag tag = d->tag;

        if (dn != NULL) {
            const DoneTurn *turn = d->dc->bb == 0 ? turn_of(dn, id) : NULL;

            if (done_has(dn->drop, dn->ndrop, id)) {
                /* (a draw whose every triangle is replaced: the new ones take the light as those did) */
                d->shaded |= d->lit && (has_normal(&tl.v[ti]) || has_normal(&tl.v[ti + 1u]) || has_normal(&tl.v[ti + 2u]));
                continue;
            }
            if (done_has(dn->two, dn->ntwo, id)) {
                tag.cull = 0;
            }
            rc = turn != NULL ? add_turned(d, &tl.v[ti], turn) : 0;
        }
        rc = rc == 0 ? add_own(d, &tl.v[ti], id, &tag) : rc;
    }
    free(tl.v);
    for (xi = 0; rc == 0 && dn != NULL && xi < dn->ntri; xi++) {
        if ((dn->tri[xi].src >> 16) == d->di + 1u) {
            rc = add_made(d, &dn->tri[xi]);
        }
    }
    return rc != 0 ? -1 : 0;
}

int bmap_add_model(Ctx *c, Model *md, const char *setkey, Buf set, const Aff *base, int ground, const BldAnim *anim)
{
    unsigned di;
    const size_t tri0 = c->ntag;
    float at[3] = { 0, 0, 0 };

    for (di = 0; di < md->ndraws; di++) {
        Draw d;

        memset(&d, 0, sizeof d);
        d.c = c;
        d.md = md;
        d.dn = (Done *)g_bmap_done;
        d.base = base;
        d.ground = ground;
        d.di = di;
        d.dc = &md->draws[di];
        d.mt = &md->mats[d.dc->mat];
        if (d.mt->alpha == 0u || d.mt->cullbits == 0u || d.mt->polymode == 3u) {
            continue;                   /* (not drawn; mode 3: a shadow volume, a dark cave's mask round the player) */
        }
        d.node = aff_then(&md->world[d.dc->node], base);
        read_material(&d, setkey, set, anim);
        if (d.dc->bb) {
            set_pivot(&d);
            memcpy(at, d.tag.pivot, sizeof at);
        }
        if (add_draw(&d) != 0) {
            return -1;
        }
    }
    if (g_bmap_done != NULL && (((Done *)g_bmap_done)->flags & RM_FLAG_FLOAT) && c->ntag > tri0) {
        if (c->nwet == c->wetcap) {
            const size_t cap = c->wetcap ? c->wetcap * 2u : 64u;
            struct Wet *nw = (struct Wet *)realloc(c->wet, cap * sizeof *nw);

            if (nw == NULL) {
                return -1;
            }
            c->wet = nw;
            c->wetcap = cap;
        }
        c->wet[c->nwet].tri = tri0;
        c->wet[c->nwet].end = c->ntag;
        memcpy(c->wet[c->nwet++].at, at, sizeof at);
    }
    return 0;
}
