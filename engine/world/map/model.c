/*
 * engine/world/map/model.c -- a model file (BMD0) read: its nodes, materials,
 * shapes and draw commands, and a shape's display list as triangles.
 * 
 * This reader is the battle map's own: it reads the material, texture pairing
 * and palette pairing records the model holds.  engine/g3d/nsbmd.c, the older
 * reader, guesses them.
 */

#include "map.h"

static int parse_nodes(Model *md)
{
    Buf m = md->m;
    Dict d;
    unsigned i;
    Aff *local;
    int *parent;

    if (bmap_dict_parse(m, 0x40, &d) != 0) {
        return -1;
    }
    md->nnodes = d.count;
    md->world = (Aff *)calloc(d.count ? d.count : 1u, sizeof(Aff));
    local = (Aff *)calloc(d.count ? d.count : 1u, sizeof(Aff));
    parent = (int *)malloc((d.count ? d.count : 1u) * sizeof(int));
    md->srt = (NodeSrt *)calloc(d.count ? d.count : 1u, sizeof(NodeSrt));
    if (md->world == NULL || md->srt == NULL || local == NULL || parent == NULL) {
        free(local);
        free(parent);
        return -1;
    }
    for (i = 0; i < d.count; i++) {
        size_t a = d.base + dict_off(&d, i), o;
        u32 flags = rd16(m, a);
        int first = rds16(m, a + 2), k;
        float t[3] = { 0, 0, 0 }, sc[3] = { 1, 1, 1 };
        Aff r = aff_identity();

        o = a + 4u;
        if ((flags & 1u) == 0u) {
            for (k = 0; k < 3; k++) {
                t[k] = (float)rds32(m, o + (size_t)k * 4u) / 4096.0f;
            }
            o += 12u;
        }
        if ((flags & 2u) == 0u) {
            float e[9] = { 0 };

            if ((flags & 8u) == 0u) {
                e[0] = (float)first / 4096.0f;
                for (k = 1; k < 9; k++) {
                    e[k] = (float)rds16(m, o + (size_t)(k - 1) * 2u) / 4096.0f;
                }
                o += 16u;
            } else {
                unsigned pivot = (flags >> 4) & 15u;
                float av = (float)rds16(m, o) / 4096.0f;
                float bv = (float)rds16(m, o + 2u) / 4096.0f;

                if (pivot < 9u) {
                    unsigned pr = pivot / 3u, pc = pivot % 3u, n = 0u, q;
                    float vals[4], cv = (flags & 0x200u) ? -bv : bv;
                    float dv = (flags & 0x400u) ? -av : av;

                    vals[0] = av; vals[1] = bv; vals[2] = cv; vals[3] = dv;
                    e[pivot] = (flags & 0x100u) ? -1.0f : 1.0f;
                    for (q = 0; q < 9u; q++) {
                        if (q / 3u != pr && q % 3u != pc) {
                            e[q] = vals[n++];
                        }
                    }
                }
                o += 4u;
            }
            for (k = 0; k < 9; k++) {
                r.r[k / 3][k % 3] = e[k];
            }
        }
        if ((flags & 4u) == 0u) {
            for (k = 0; k < 3; k++) {
                sc[k] = (float)rds32(m, o + (size_t)k * 4u) / 4096.0f;
            }
        }
        memcpy(md->srt[i].t, t, sizeof t);
        memcpy(md->srt[i].sc, sc, sizeof sc);
        for (k = 0; k < 9; k++) {
            md->srt[i].rot[k] = r.r[k / 3][k % 3];
        }
        for (k = 0; k < 3; k++) {
            int j;

            for (j = 0; j < 3; j++) {
                r.r[k][j] *= sc[k];
            }
        }
        memcpy(r.t, t, sizeof t);
        local[i] = r;
        parent[i] = -1;
    }
    /* the render commands name the parents and the draws */
    for (i = 0; i < d.count; i++) {
        md->world[i] = local[i];
    }
    free(local);
    {
        Buf mm = md->m;
        size_t at = rd32(mm, 0x04);
        int node = 0, material = 0, visible = 1, bb = 0;
        unsigned cap = 0, guard = 0;

        md->draws = NULL;
        md->ndraws = 0;
        while (at < mm.n && guard++ < 100000u) {
            u32 cmd = mm.p[at], op = cmd & 0x1Fu;
            size_t len;

            if (op == 0x01u) {
                break;
            }
            switch (op) {
            case 0x00: case 0x0B: len = 0; break;
            case 0x02:
                node = mm.p[at + 1];
                visible = mm.p[at + 2] != 0;
                bb = 0;
                len = 2;
                break;
            case 0x07: bb = 1; len = 1; break;
            case 0x08: bb = 2; len = 1; break;
            case 0x03: len = 1; break;
            case 0x04: material = mm.p[at + 1]; len = 1; break;
            case 0x05: {
                int shape = mm.p[at + 1];

                if (visible && (unsigned)shape < md->nshapes && (unsigned)material < md->nmats &&
                    (unsigned)node < md->nnodes) {
                    size_t cc = cap;
                    DrawCmd *nd = (DrawCmd *)grow(md->draws, &cc, md->ndraws, sizeof *nd);

                    if (nd == NULL) {
                        free(parent);
                        return -1;
                    }
                    md->draws = nd;
                    cap = (unsigned)cc;
                    nd[md->ndraws].shape = shape;
                    nd[md->ndraws].mat = material;
                    nd[md->ndraws].node = node;
                    nd[md->ndraws].bb = bb;
                    md->ndraws++;
                }
                len = 1;
                break;
            }
            case 0x06: {
                unsigned n = mm.p[at + 1], par = mm.p[at + 2];

                if (n < md->nnodes && par < md->nnodes && n != par) {
                    parent[n] = (int)par;
                }
                len = 3u + ((cmd & 0x20u) != 0u) + ((cmd & 0x40u) != 0u);
                break;
            }
            case 0x09: len = 2u + 3u * mm.p[at + 2]; break;
            case 0x0A: len = 12; break;
            case 0x0C: case 0x0D: len = 2; break;
            default: len = (size_t)-1; break;
            }
            if (len == (size_t)-1) {
                break;
            }
            at += 1u + len;
        }
    }
    {
        unsigned pass, n = d.count < 8u ? d.count : 8u;
        Aff *loc = (Aff *)malloc((d.count ? d.count : 1u) * sizeof(Aff));

        if (loc == NULL) {
            free(parent);
            return -1;
        }
        memcpy(loc, md->world, d.count * sizeof(Aff));
        for (pass = 0; pass < n; pass++) {
            for (i = 0; i < d.count; i++) {
                if (parent[i] >= 0) {
                    md->world[i] = aff_then(&loc[i], &md->world[parent[i]]);
                }
            }
        }
        free(loc);
    }
    md->parent = parent;
    return 0;
}

/* Pairing dictionary: names -> the material ids that use them. */
static void apply_pairs(Buf b, size_t dict_at, Mat *mats, unsigned nmats, int pal)
{
    Dict d;
    unsigned i, k;

    if (bmap_dict_parse(b, dict_at, &d) != 0 || d.entry < 3u) {
        return;
    }
    for (i = 0; i < d.count; i++) {
        size_t r = d.rec + i * d.entry;
        u32 list = rd16(b, r);
        unsigned count = r + 2u < b.n ? b.p[r + 2] : 0u;
        char nm[17];

        dict_name(&d, i, nm);
        for (k = 0; k < count; k++) {
            unsigned id = list + k < b.n ? b.p[list + k] : 0xFFFFu;

            if (id < nmats) {
                if (pal) {
                    memcpy(mats[id].pal, nm, 17u);
                    mats[id].has_pal = 1;
                } else {
                    memcpy(mats[id].tex, nm, 17u);
                    mats[id].has_tex = 1;
                }
            }
        }
    }
}

static int parse_materials(Model *md)
{
    Buf m = md->m;
    Buf b = sub(m, rd32(m, 0x08));
    Dict d;
    unsigned i;

    if (bmap_dict_parse(b, 4, &d) != 0) {
        return -1;
    }
    md->nmats = d.count;
    md->mats = (Mat *)calloc(d.count ? d.count : 1u, sizeof(Mat));
    if (md->mats == NULL) {
        return -1;
    }
    apply_pairs(b, rd16(b, 0), md->mats, d.count, 0);
    apply_pairs(b, rd16(b, 2), md->mats, d.count, 1);
    for (i = 0; i < d.count; i++) {
        size_t a = dict_off(&d, i);
        u32 diff_amb = rd32(b, a + 4), spec_emi = rd32(b, a + 8);
        u32 poly = rd32(b, a + 0x0C), tex = rd32(b, a + 0x14);
        Mat *mt = &md->mats[i];

        dict_name(&d, i, mt->name);
        mt->cullbits = (poly >> 6) & 3u;
        mt->alpha = (poly >> 16) & 31u;
        mt->polymode = (poly >> 4) & 3u;
        mt->vertex_color = (diff_amb & 0x8000u) != 0u;
        mt->repeat[0] = (tex & 0x10000u) != 0u;
        mt->repeat[1] = (tex & 0x20000u) != 0u;
        mt->flip[0] = (tex & 0x40000u) != 0u;
        mt->flip[1] = (tex & 0x80000u) != 0u;
        rgb555(diff_amb, mt->diffuse);
        rgb555(diff_amb >> 16, mt->ambient);
        rgb555(spec_emi >> 16, mt->emission);
        mt->light_mask = poly & 15u;
        mt->poly = poly;
    }
    return 0;
}

static int parse_shapes(Model *md)
{
    Buf m = md->m;
    size_t base = rd32(m, 0x0C);
    Dict d;
    unsigned i;

    if (bmap_dict_parse(m, base, &d) != 0) {
        return -1;
    }
    md->nshapes = d.count;
    md->shapes = (Shape *)calloc(d.count ? d.count : 1u, sizeof(Shape));
    if (md->shapes == NULL) {
        return -1;
    }
    for (i = 0; i < d.count; i++) {
        size_t a = base + dict_off(&d, i);

        md->shapes[i].off = (u32)(a + rd32(m, a + 8));
        md->shapes[i].size = rd32(m, a + 12);
    }
    return 0;
}

/* Parses the first model of a BMD0 file (bytes of the whole file). */
int bmap_model_parse(Buf data, Model *md)
{
    Buf mdl;
    Dict models;

    memset(md, 0, sizeof *md);
    if (data.n < 16u || memcmp(data.p, "BMD0", 4) != 0 ||
        bmap_container_block(data, "MDL0", &mdl) != 0 || bmap_dict_parse(mdl, 8, &models) != 0 ||
        models.count == 0u) {
        return -1;
    }
    md->m = sub(mdl, dict_off(&models, 0));
    md->pos_scale = (float)rds32(md->m, 0x1C) / 4096.0f;
    /* nodes need shapes and materials counted first (render commands) */
    if (parse_materials(md) != 0 || parse_shapes(md) != 0 || parse_nodes(md) != 0) {
        model_free(md);
        return -1;
    }
    return 0;
}

static int gx_words(unsigned op)
{
    switch (op) {
    case 0x00: case 0x11: case 0x15: case 0x41: return 0;
    case 0x10: case 0x12: case 0x13: case 0x14: return 1;
    case 0x16: case 0x18: return 16;
    case 0x17: case 0x19: return 12;
    case 0x1A: return 9;
    case 0x1B: case 0x1C: return 3;
    case 0x23: return 2;
    case 0x34: return 32;
    case 0x70: return 3;
    case 0x71: return 2;
    case 0x40: case 0x50: case 0x60: case 0x72: return 1;
    default:
        if ((op >= 0x20 && op <= 0x22) || (op >= 0x24 && op <= 0x2B) ||
            (op >= 0x30 && op <= 0x33)) {
            return 1;
        }
        return -1;
    }
}

static float sext10(u32 v)
{
    return (float)((int)((v & 0x3FFu) << 22) >> 22);
}

static float s16f(u32 v, int hi)
{
    return (float)(short)(hi ? (v >> 16) : v);
}

static int tri_push(TriList *l, const Vtx *a, const Vtx *b, const Vtx *c)
{
    Vtx *nv = (Vtx *)grow(l->v, &l->cap, l->n + 2u, sizeof(Vtx));

    if (nv == NULL) {
        return -1;
    }
    l->v = nv;
    l->v[l->n++] = *a;
    l->v[l->n++] = *b;
    l->v[l->n++] = *c;
    return 0;
}

int bmap_decode_list(Buf dl, TriList *out)
{
    size_t at = 0, n = 0, rcap = 0;
    Vtx cur, *run = NULL;
    u32 mode = 0;
    int ok = 0;

    memset(&cur, 0, sizeof cur);
    cur.col[0] = cur.col[1] = cur.col[2] = 1.0f;
    while (at + 4u <= dl.n) {
        u32 cmds = rd32(dl, at);
        int k;

        at += 4u;
        for (k = 0; k < 4; k++) {
            unsigned op = (cmds >> (k * 8)) & 0xFFu;
            int nw = gx_words(op), vertex = 0, i;
            u32 args[32];

            if (nw < 0) {
                goto done;
            }
            if (at + (size_t)nw * 4u > dl.n) {
                goto done;
            }
            for (i = 0; i < nw; i++) {
                args[i] = rd32(dl, at + (size_t)i * 4u);
            }
            at += (size_t)nw * 4u;
            switch (op) {
            case 0x20: rgb555(args[0], cur.col); break;
            case 0x21:
                cur.nrm[0] = sext10(args[0]) / 512.0f;
                cur.nrm[1] = sext10(args[0] >> 10) / 512.0f;
                cur.nrm[2] = sext10(args[0] >> 20) / 512.0f;
                break;
            case 0x22:
                cur.uv[0] = s16f(args[0], 0) / 16.0f;
                cur.uv[1] = s16f(args[0], 1) / 16.0f;
                break;
            case 0x23:
                cur.pos[0] = s16f(args[0], 0) / 4096.0f;
                cur.pos[1] = s16f(args[0], 1) / 4096.0f;
                cur.pos[2] = s16f(args[1], 0) / 4096.0f;
                vertex = 1;
                break;
            case 0x24:
                cur.pos[0] = sext10(args[0]) / 64.0f;
                cur.pos[1] = sext10(args[0] >> 10) / 64.0f;
                cur.pos[2] = sext10(args[0] >> 20) / 64.0f;
                vertex = 1;
                break;
            case 0x25:
                cur.pos[0] = s16f(args[0], 0) / 4096.0f;
                cur.pos[1] = s16f(args[0], 1) / 4096.0f;
                vertex = 1;
                break;
            case 0x26:
                cur.pos[0] = s16f(args[0], 0) / 4096.0f;
                cur.pos[2] = s16f(args[0], 1) / 4096.0f;
                vertex = 1;
                break;
            case 0x27:
                cur.pos[1] = s16f(args[0], 0) / 4096.0f;
                cur.pos[2] = s16f(args[0], 1) / 4096.0f;
                vertex = 1;
                break;
            case 0x28:
                cur.pos[0] += sext10(args[0]) / 4096.0f;
                cur.pos[1] += sext10(args[0] >> 10) / 4096.0f;
                cur.pos[2] += sext10(args[0] >> 20) / 4096.0f;
                vertex = 1;
                break;
            case 0x40: mode = args[0] & 3u; n = 0; break;
            case 0x41: n = 0; break;
            default: break;
            }
            if (vertex) {
                Vtx *nr = (Vtx *)grow(run, &rcap, n, sizeof(Vtx));

                if (nr == NULL) {
                    ok = -1;
                    goto done;
                }
                run = nr;
                run[n++] = cur;
                switch (mode) {
                case 0:
                    if (n % 3u == 0u && tri_push(out, &run[n - 3], &run[n - 2], &run[n - 1])) {
                        ok = -1;
                        goto done;
                    }
                    break;
                case 1:
                    if (n % 4u == 0u &&
                        (tri_push(out, &run[n - 4], &run[n - 3], &run[n - 2]) ||
                         tri_push(out, &run[n - 4], &run[n - 2], &run[n - 1]))) {
                        ok = -1;
                        goto done;
                    }
                    break;
                case 2:
                    if (n >= 3u) {
                        int r = (n % 2u == 1u)
                                    ? tri_push(out, &run[n - 3], &run[n - 2], &run[n - 1])
                                    : tri_push(out, &run[n - 2], &run[n - 3], &run[n - 1]);

                        if (r) {
                            ok = -1;
                            goto done;
                        }
                    }
                    break;
                default:
                    if (n >= 4u && n % 2u == 0u &&
                        (tri_push(out, &run[n - 4], &run[n - 3], &run[n - 1]) ||
                         tri_push(out, &run[n - 4], &run[n - 1], &run[n - 2]))) {
                        ok = -1;
                        goto done;
                    }
                    break;
                }
            }
        }
    }
done:
    free(run);
    return ok;
}
