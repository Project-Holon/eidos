/*
 * engine/world/map/mesh.c -- a model added to the scene, triangle by
 * triangle, lit and placed.
 */

#include "map.h"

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

int bmap_add_model(Ctx *c, Model *md, const char *setkey, Buf set, const Aff *base, int ground,
                     const BldAnim *anim)
{
    unsigned di;
    Done *dn = (Done *)g_bmap_done;

    for (di = 0; di < md->ndraws; di++) {
        const DrawCmd *dc = &md->draws[di];
        const Mat *mt = &md->mats[dc->mat];
        Aff node;
        TriList tl;
        size_t ti;
        int ent = -1, tex = -1;
        int translucent, lit, draw_shaded = 0;      /* (draw_shaded: a vertex of this draw was lit by its normal) */
        TriTag tag;
        Buf dl;

        if (mt->alpha == 0u || mt->cullbits == 0u) {
            continue;
        }
        if (mt->polymode == 3u) {
            continue;                   /* a shadow volume (a dark cave's mask round the player): not a surface */
        }
        if (mt->has_tex) {
            ent = bmap_tex_ent(c, setkey, set, mt);
            if (ent >= 0) {
                tex = bmap_tex_ref(c, ent, mt);
            }
        }
        if (getenv("BMAP_MAT_LOG") != NULL && !c->cur_far) {    /* research: the names the map's makers gave */
            fprintf(stderr, "bmap: mat set %s material %s texture %s palette %s scene texture %d polygon attributes %08X\n", setkey,
                    mt->name, mt->has_tex ? mt->tex : "-", mt->has_pal ? mt->pal : "-", tex, (unsigned)mt->poly);
        }
        translucent = mt->alpha < 31u || (ent >= 0 && c->ents[ent].partial);
        node = aff_then(&md->world[dc->node], base);
        lit = mt->light_mask != 0u && dc->bb == 0;
        memset(&tag, 0, sizeof tag);
        tag.tex = tex;
        tag.alpha = (u8)mt->alpha;
        tag.cull = (u8)(mt->cullbits == 3u ? 0 : mt->cullbits == 2u ? 1 : 2);
        tag.translucent = (u8)translucent;
        tag.bb = dc->bb;
        tag.far = c->cur_far;
        tag.uvanim = anim != NULL ? bmap_uv_anim(c, anim, mt->name) : 0;
        if (dc->bb) {
            static const float zero[3] = { 0, 0, 0 };

            int ax, ay;

            aff_apply(&node, zero, tag.pivot);
            /* A billboard replaces the node's rotation by the camera's: keep
             * the translation (the pivot) and the scale only, so the card's
             * offsets from the pivot carry no stale rotation. */
            for (ax = 0; ax < 3; ax++) {
                float sc = sqrtf(node.r[ax][0] * node.r[ax][0] + node.r[ax][1] * node.r[ax][1] +
                                 node.r[ax][2] * node.r[ax][2]);

                for (ay = 0; ay < 3; ay++) {
                    node.r[ax][ay] = ax == ay ? sc : 0.0f;
                }
            }
        }
        dl = sub(md->m, md->shapes[dc->shape].off);
        if (dl.n > md->shapes[dc->shape].size) {
            dl.n = md->shapes[dc->shape].size;
        }
        memset(&tl, 0, sizeof tl);
        if (bmap_decode_list(dl, &tl) != 0) {
            free(tl.v);
            return -1;
        }
        for (ti = 0; ti + 3u <= tl.n; ti += 3u) {
            BmapVertex bv[3];
            float wp[3][3];
            int k, shaded_all = 1;
            u32 tri_id = ((u32)(di + 1u) << 16) | (u32)(ti / 3u);
            TriTag tag1 = tag;

            if (dn != NULL && done_has(dn->drop, dn->ndrop, tri_id)) {
                continue;
            }
            if (dn != NULL && done_has(dn->two, dn->ntwo, tri_id)) {
                tag1.cull = 0;
            }
            if (dn != NULL && dn->nturn > 0 && dc->bb == 0) {
                /* its turned copy: the same corners turned half round in the model's
                 * space, the normals with them, lit the same way */
                u32 lo = 0, hi = dn->nturn;

                while (lo < hi) {
                    u32 mid = (lo + hi) / 2u;

                    if (dn->turn[mid].id < tri_id) lo = mid + 1u; else hi = mid;
                }
                if (lo < dn->nturn && dn->turn[lo].id == tri_id) {
                    const Aff *nw = &md->world[dc->node];
                    BmapVertex tv[3];
                    float tp[3][3];
                    int tw = tex >= 0 ? c->tex[tex].w : 1, th = tex >= 0 ? c->tex[tex].h : 1;

                    for (k = 0; k < 3; k++) {
                        const Vtx *v = &tl.v[ti + (size_t)k];
                        float lp[3], mp[3], col[3], mn[3], n[3];
                        int q, shaded = 0;

                        lp[0] = v->pos[0] * md->pos_scale;
                        lp[1] = v->pos[1] * md->pos_scale;
                        lp[2] = v->pos[2] * md->pos_scale;
                        aff_apply(nw, lp, mp);
                        mp[0] = 2.0f * dn->turn[lo].cx - mp[0];
                        mp[2] = 2.0f * dn->turn[lo].cz - mp[2];
                        aff_apply(base, mp, tp[k]);
                        col[0] = v->col[0]; col[1] = v->col[1]; col[2] = v->col[2];
                        if (lit && (v->nrm[0] != 0.0f || v->nrm[1] != 0.0f || v->nrm[2] != 0.0f)) {
                            for (q = 0; q < 3; q++) {
                                mn[q] = v->nrm[0] * nw->r[0][q] + v->nrm[1] * nw->r[1][q] + v->nrm[2] * nw->r[2][q];
                            }
                            mn[0] = -mn[0];
                            mn[2] = -mn[2];
                            for (q = 0; q < 3; q++) {
                                n[q] = mn[0] * base->r[0][q] + mn[1] * base->r[1][q] + mn[2] * base->r[2][q];
                            }
                            vnorm(n);
                            bmap_shade(&c->lights, mt, n, col);
                            shaded = 1;
                        }
                        tv[k].x = tp[k][0]; tv[k].y = tp[k][1]; tv[k].z = tp[k][2];
                        tv[k].u = v->uv[0] / (float)tw;
                        tv[k].v = v->uv[1] / (float)th;
                        if (mt->vertex_color || shaded) {
                            for (q = 0; q < 3; q++) {
                                (&tv[k].r)[q] = (u8)(col[q] * 255.0f + 0.5f);
                            }
                        } else {
                            tv[k].r = tv[k].g = tv[k].b = 255;
                        }
                        tv[k].a = (u8)(mt->alpha * 255u / 31u);
                        tv[k].obj = ground == 1 ? 0u : c->obj;
                        if ((dn->flags & 1u) && !g_bmap_research_ids && ground != 1) {
                            tv[k].obj |= 0xC0000000u;   /* (it rests on the floor with the model) */
                        }
                    }
                    if (bmap_add_tri(c, tv, &tag, (const float (*)[3])tp, 0, 0) != 0) {
                        free(tl.v);
                        return -1;
                    }
                }
            }

            for (k = 0; k < 3; k++) {
                const Vtx *v = &tl.v[ti + (size_t)k];
                float lp[3], col[3];
                int shaded = 0, q;
                int tw = tex >= 0 ? c->tex[tex].w : 1, th = tex >= 0 ? c->tex[tex].h : 1;

                lp[0] = v->pos[0] * md->pos_scale;
                lp[1] = v->pos[1] * md->pos_scale;
                lp[2] = v->pos[2] * md->pos_scale;
                aff_apply(&node, lp, wp[k]);
                col[0] = v->col[0]; col[1] = v->col[1]; col[2] = v->col[2];
                if (lit && (v->nrm[0] != 0.0f || v->nrm[1] != 0.0f || v->nrm[2] != 0.0f)) {
                    float n[3];

                    for (q = 0; q < 3; q++) {
                        n[q] = v->nrm[0] * node.r[0][q] + v->nrm[1] * node.r[1][q] +
                               v->nrm[2] * node.r[2][q];
                    }
                    vnorm(n);
                    bmap_shade(&c->lights, mt, n, col);
                    shaded = 1;
                    draw_shaded = 1;
                }
                if (!shaded) {
                    shaded_all = 0;
                }
                bv[k].x = wp[k][0];
                bv[k].y = wp[k][1];
                bv[k].z = wp[k][2];
                bv[k].u = v->uv[0] / (float)tw;
                bv[k].v = v->uv[1] / (float)th;
                if (mt->vertex_color || shaded) {
                    for (q = 0; q < 3; q++) {
                        (&bv[k].r)[q] = (u8)(col[q] * 255.0f + 0.5f);
                    }
                } else {
                    bv[k].r = bv[k].g = bv[k].b = 255;
                }
                bv[k].a = (u8)(mt->alpha * 255u / 31u);
                bv[k].obj = g_bmap_research_ids ? tri_id : ground == 1 ? 0u : c->obj;   /* 2: a placed model, its own number */
                if (dn != NULL && (dn->flags & 1u) && !g_bmap_research_ids && ground != 1) {
                    bv[k].obj |= 0xC0000000u;   /* research: the whole model rests on the floor (rest_bodies) */
                }
            }
            (void)shaded_all;
            {
                float e1[3], e2[3], nn[3], len;
                int level_ok = 0;

                for (k = 0; k < 3; k++) {
                    e1[k] = wp[1][k] - wp[0][k];
                    e2[k] = wp[2][k] - wp[0][k];
                }
                nn[0] = e1[1] * e2[2] - e1[2] * e2[1];
                nn[1] = e1[2] * e2[0] - e1[0] * e2[2];
                nn[2] = e1[0] * e2[1] - e1[1] * e2[0];
                len = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                level_ok = len > 0.0f && fabsf(nn[1]) >= 0.5f * len && dc->bb == 0 &&
                           !(ent >= 0 && c->ents[ent].cutout && !walked_grating(c->ents[ent].key));
                if (bmap_add_tri(c, bv, &tag1, (const float (*)[3])wp, ground, level_ok) != 0) {
                    free(tl.v);
                    return -1;
                }
            }
        }
        free(tl.v);
        if (dn != NULL) {
            /* the completion's new triangles that take this draw command's material */
            u32 xi;

            for (xi = 0; xi < dn->ntri; xi++) {
                const DoneTri *x = &dn->tri[xi];
                BmapVertex bv[3];
                float wp[3][3], n[3], col[3];
                TriTag xt = tag;
                int k, q, by_light;

                if ((x->src >> 16) != di + 1u) {
                    continue;
                }
                xt.bb = 0;
                xt.cull = x->cull;
                /* (a held animation, one frame: the source's state as the field had it, kept) */
                xt.uvanim = x->tex < 0 && tag.uvanim != 0 && tag.uvanim <= c->nuva && c->uva[tag.uvanim - 1].frames <= 1u
                            ? tag.uvanim : 0;
                if (x->kind == 1) {
                    /* a piece that keeps the battle's own directions (a shadow that falls the way the
                     * Pokemon's shadows fall, toward the foe's side): placed about the object's place with
                     * its own axes as the battle's, as a camera-facing picture is, but never turned
                     * (billboard kind 3: bmap_place_spec scales its offsets, the renderers leave it) */
                    static const float zero[3] = { 0, 0, 0 };

                    xt.bb = 3;
                    aff_apply(base, zero, xt.pivot);
                }
                if (x->tex >= 0) {
                    xt.tex = bmap_done_tex(c, dn, x->tex);
                    xt.translucent = 0;
                }
                if (x->alpha != 0) {
                    /* a see-through piece (a shadow, as the game draws a Pokemon's: half see-through) */
                    xt.alpha = x->alpha;
                    xt.translucent = 1;
                }
                for (q = 0; q < 3; q++) {
                    n[q] = x->n[0] * base->r[0][q] + x->n[1] * base->r[1][q] + x->n[2] * base->r[2][q];
                }
                vnorm(n);
                col[0] = x->rgb[0] / 255.0f; col[1] = x->rgb[1] / 255.0f; col[2] = x->rgb[2] / 255.0f;
                by_light = x->lit && mt->light_mask != 0u && draw_shaded;
                if (by_light) {
                    /* (lit as its source is: by the light when the draw's own faces are, else its source's
                     * vertex colour, as the builder gave it) */
                    bmap_shade(&c->lights, mt, n, col);
                }
                for (k = 0; k < 3; k++) {
                    aff_apply(base, x->p[k], wp[k]);
                    if (x->kind == 1) {
                        for (q = 0; q < 3; q++) {
                            wp[k][q] = xt.pivot[q] + x->p[k][q];
                        }
                    }
                    bv[k].x = wp[k][0]; bv[k].y = wp[k][1]; bv[k].z = wp[k][2];
                    bv[k].u = x->uv[k][0];
                    bv[k].v = x->uv[k][1];
                    for (q = 0; q < 3; q++) {
                        /* (a copy that carries its source's colour corner by corner: a wall's shade runs on across
                         * its two triangles, as on the map's own face; one colour a triangle shows the diagonal.
                         * Not a copy the light shades: that one has its own side's light, one colour a face) */
                        (&bv[k].r)[q] = x->corners && !by_light ? x->crgb[k][q] : (u8)(col[q] * 255.0f + 0.5f);
                    }
                    bv[k].a = x->alpha != 0 ? (u8)(x->alpha * 255u / 31u) : 255;
                    /* (the top bit: a completion's own triangles, which the battle's search for flat
                     * cut-out cards passes over: they are a body, and there are thousands) */
                    /* (a room's mesh remade: its new parts are bodies too, object 0 with the top bit: the
                     * battle's search for floor pictures must not lay a seat's top on the floor) */
                    bv[k].obj = ground == 1 ? 0x80000000u : (c->obj | 0x80000000u);
                    if ((x->kind == 2 || (dn->flags & 1u)) && ground != 1) {
                        bv[k].obj |= 0x40000000u;   /* a body that rests on the floor under it (rest_bodies) */
                    }
                }
                {
                    /* A level face a builder made that looks up is a surface for the placed models over it, as the
                     * map's own face it stands for was (a counter's top set down with its base: the cash register
                     * placed on it found nothing under it and stayed in the air).  Looks up: by its corners' order,
                     * or either way when it is drawn from both sides.  Not a piece that turns with the battle (kind
                     * 1), a picture that faces the camera, or a cut-out picture, as for the map's own faces. */
                    float e1[3], e2[3], ny, len;
                    int surf;

                    for (q = 0; q < 3; q++) {
                        e1[q] = wp[1][q] - wp[0][q];
                        e2[q] = wp[2][q] - wp[0][q];
                    }
                    ny = e1[2] * e2[0] - e1[0] * e2[2];
                    len = sqrtf((e1[1] * e2[2] - e1[2] * e2[1]) * (e1[1] * e2[2] - e1[2] * e2[1]) + ny * ny +
                                (e1[0] * e2[1] - e1[1] * e2[0]) * (e1[0] * e2[1] - e1[1] * e2[0]));
                    surf = (ground == GROUND_MESH || ground == GROUND_PLACED) && x->kind != 1 && x->alpha == 0 && dc->bb == 0 && len > 0.0f &&
                           (x->cull == 0 ? fabsf(ny) : ny) >= 0.5f * len &&
                           !(ent >= 0 && c->ents[ent].cutout && !walked_grating(c->ents[ent].key));
                    if (bmap_add_tri(c, bv, &xt, (const float (*)[3])wp,
                                ground == GROUND_MESH ? GROUND_MESH_MADE : ground == GROUND_PLACED ? GROUND_PLACED_MADE : 0, surf) != 0) {
                        return -1;
                    }
                }
            }
        }
    }
    return 0;
}
