/*
 * engine/world/map/npc_model.c -- for bmap_npc.c: one cell of a people sheet
 * (BTX0) as a picture, and a model file added to a built scene.
 */

#include "map.h"

/* ------------------------------------------------------------------ */
/* NPC sprite cells (bmap_npc.c)                                       */
/* ------------------------------------------------------------------ */

/* One cw x ch cell of a field billboard texture file (a BTX0 in a/0/4/9).
 * The file holds one or more textures cut into cells, row by row, textures in
 * dictionary order (the game uploads them back to back and indexes cells
 * across them).  All textures use the file's first palette.  Returns 0 and a
 * malloc'd cw*ch*4 straight-alpha picture, or -1. */
int bmap_btx_cell(const unsigned char *data, size_t size, int cw, int ch,
                  unsigned cell, unsigned char **out)
{
    Buf d, blk;
    Dict td, pd;
    char pal[17], nm[17];
    unsigned ti, first = 0u;
    u8 *copy = (u8 *)malloc(size > 0u ? size : 1u);
    int rc = -1;

    if (copy == NULL) {
        return -1;
    }
    memcpy(copy, data, size);
    d.p = copy;
    d.n = size;
    if (cw <= 0 || ch <= 0 || bmap_container_block(d, "TEX0", &blk) != 0 ||
        bmap_dict_parse(blk, 0x3C, &td) != 0 ||
        bmap_dict_parse(blk, 0x3C + rd16(blk, 0x3C + 2), &pd) != 0 || pd.count == 0u) {
        free(copy);
        return -1;
    }
    /* The field draws billboards with colour 0 transparent whatever the
     * texture's own flag says, so set the flag on every texture first. */
    for (ti = 0; ti < td.count; ti++) {
        u8 *flags = copy + (size_t)(blk.p - copy) + td.rec + ti * 8u + 3u; /* params, high byte */

        *flags |= 0x20u;
    }
    dict_name(&pd, 0, pal);
    for (ti = 0; ti < td.count; ti++) {
        Image img;
        unsigned per, cols;

        dict_name(&td, ti, nm);
        memset(&img, 0, sizeof img);
        if (bmap_decode_block(blk, nm, pal, &img) != 0) {
            break;
        }
        cols = (unsigned)(img.w / cw);
        per = cols * (unsigned)(img.h / ch);
        if (per != 0u && cell < first + per) {
            unsigned c = cell - first, x0 = (c % cols) * (unsigned)cw,
                     y0 = (c / cols) * (unsigned)ch, y;
            u8 *o = (u8 *)malloc((size_t)cw * (size_t)ch * 4u);

            if (o == NULL) {
                free(img.rgba);
                break;
            }
            for (y = 0; y < (unsigned)ch; y++) {
                memcpy(o + (size_t)y * (size_t)cw * 4u,
                       img.rgba + ((size_t)(y0 + y) * (size_t)img.w + x0) * 4u,
                       (size_t)cw * 4u);
            }
            free(img.rgba);
            *out = o;
            rc = 0;
            break;
        }
        first += per;
        free(img.rgba);
    }
    free(copy);
    return rc;
}

/* A model file (BMD0) placed into a built scene: the field's 3D objects
 * (bmap_npc.c).  The model stands at (x, y, z) turned `turns` of a full
 * circle about y (0 faces +z), its textures from `btx` (a BTX0) or, when
 * that is empty, from the BMD0 itself.  It is lit by the fixed lights
 * (the zone's own light keyframe is not kept after the build).  The scene
 * must be the original of bmap_build, not a bmap_copy: its vertices, draws
 * and textures are grown in place.  New draws keep the opaque-then-
 * translucent order.  Returns 0 on success. */
int bmap_add_bmd(BmapScene *s, const unsigned char *bmd, size_t bmd_n,
                 const unsigned char *btx, size_t btx_n, const char *key,
                 float x, float y, float z, float turns)
{
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    Model md;
    Buf data, set;
    BmapScene t;
    Aff base;
    float tr[3];
    BmapVertex *nv;
    BmapDraw *nd;
    BmapTexture *nt;
    unsigned i, ot = 0, o, n, first_tr;
    int rc = -1;

    if (c == NULL || s->shared) {
        free(c);
        return -1;
    }
    data.p = bmd;
    data.n = bmd_n;
    set.p = btx_n ? btx : bmd;
    set.n = btx_n ? btx_n : bmd_n;
    memset(&t, 0, sizeof t);
    lights_fixed(&c->lights);
    if (bmap_model_parse(data, &md) != 0) {
        free(c);
        return -1;
    }
    tr[0] = x; tr[1] = y; tr[2] = z;
    base = aff_yaw(turns, tr);
    if (bmap_add_model(c, &md, key, set, &base, 0, NULL) == 0 && c->ntag > 0 && bmap_finish(c, &t) == 0) {
        nv = (BmapVertex *)realloc(s->v, (s->nv + t.nv) * sizeof *nv);
        if (nv != NULL) {
            s->v = nv;
        }
        nt = (BmapTexture *)realloc(s->t, (s->nt + c->ntex) * sizeof *nt);
        if (nt != NULL) {
            s->t = nt;
        }
        nd = (BmapDraw *)malloc((s->nd + t.nd + 1u) * sizeof *nd);
        if (nv != NULL && nt != NULL && nd != NULL) {
            memcpy(s->v + s->nv, t.v, t.nv * sizeof *nv);
            memcpy(s->t + s->nt, c->tex, c->ntex * sizeof *nt);   /* the scene owns the pixels now */
            ot = s->nt;
            for (i = 0; i < t.nd; i++) {
                t.d[i].first += s->nv;
                if (t.d[i].tex >= 0) {
                    t.d[i].tex += (int)ot;
                }
            }
            /* opaque old, opaque new, translucent old, translucent new */
            for (first_tr = 0; first_tr < s->nd && !s->d[first_tr].translucent; first_tr++) {
            }
            o = 0;
            memcpy(nd + o, s->d, first_tr * sizeof *nd);
            o += first_tr;
            for (n = 0; n < t.nd && !t.d[n].translucent; n++) {
            }
            memcpy(nd + o, t.d, n * sizeof *nd);
            o += n;
            memcpy(nd + o, s->d + first_tr, (s->nd - first_tr) * sizeof *nd);
            o += s->nd - first_tr;
            memcpy(nd + o, t.d + n, (t.nd - n) * sizeof *nd);
            o += t.nd - n;
            free(s->d);
            s->d = nd;
            s->nd = o;
            s->nv += t.nv;
            s->nt += (unsigned)c->ntex;
            s->tex_gen = bmap_tex_gen();
            c->ntex = 0;
            nd = NULL;
            rc = 0;
        } else {
            free(nd);
        }
        free(t.v);
        free(t.d);
    }
    model_free(&md);
    for (i = 0; i < c->ntex; i++) {
        free(c->tex[i].rgba);
    }
    for (i = 0; i < c->nents; i++) {
        free(c->ents[i].rgba);
    }
    free(c->tex);
    free(c->texrefs);
    free(c->ents);
    free(c->v);
    free(c->tag);
    free(c->gt);
    free(c->wet);
    free(c->walk);
    free(c);
    return rc;
}
