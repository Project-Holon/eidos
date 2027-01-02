/*
 * engine/world/map/anim.c -- the texture animations (BTA0) and the joint
 * animations (BCA0) of a placed model.
 */

#include "map.h"

/* A texture SRT track at a whole frame (NNSi_G3dAnmGetTexSRTScalarData,
 * NNSi_G3dAnmGetTexSRTRotData): bit 29 an inline value, bits 31:30 every
 * key, every second or every fourth frame (the frames between the mean of
 * two keys or a 3:1 blend, up to the last interpolated frame in bits 15:0),
 * bit 28 s16 keys.  The keys lie at `off` from the animation.  A rotation
 * key is a (sin, cos) pair of s16 in one word; `rot` takes those. */
static void srt_keys(Buf a, u32 info, u32 off, unsigned f, int rot, int *k0, int *k1, int *w)
{
    unsigned last = info & 0xFFFFu, q;

    (void)a;
    (void)off;
    (void)rot;
    *w = 4;
    *k0 = *k1 = (int)f;
    if ((info & 0xC0000000u) == 0u) {
        return;
    }
    if (info & 0x40000000u) {                   /* every second */
        if ((f & 1u) == 0u) {
            *k0 = *k1 = (int)(f >> 1);
        } else if (f > last) {
            *k0 = *k1 = (int)((last >> 1) + 1u);
        } else {
            *k0 = (int)(f >> 1);
            *k1 = *k0 + 1;
            *w = 2;
        }
        return;
    }
    q = f & 3u;                                 /* every fourth */
    if (q == 0u) {
        *k0 = *k1 = (int)(f >> 2);
    } else if (f > last) {
        *k0 = *k1 = (int)(q + (last >> 2));
    } else if (q == 2u) {
        *k0 = (int)(f >> 2);
        *k1 = *k0 + 1;
        *w = 2;
    } else if (q == 1u) {
        *k0 = (int)(f >> 2);
        *k1 = *k0 + 1;
        *w = 3;                                 /* 3:1 toward the first */
    } else {
        *k0 = (int)(f >> 2) + 1;
        *k1 = (int)(f >> 2);
        *w = 3;                                 /* 3:1 toward the next */
    }
}

static int srt_blend(int v0, int v1, int w)
{
    return w == 4 ? v0 : w == 2 ? (v0 + v1) >> 1 : (v0 * 3 + v1) >> 2;
}

static float srt_scalar(Buf a, u32 info, u32 off, unsigned f)
{
    int k0, k1, w;

    if (info & 0x20000000u) {
        return (float)(int)off / 4096.0f;
    }
    srt_keys(a, info, off, f, 0, &k0, &k1, &w);
    if (info & 0x10000000u) {
        return (float)srt_blend(rds16(a, off + (size_t)k0 * 2u), rds16(a, off + (size_t)k1 * 2u), w) / 4096.0f;
    }
    return (float)srt_blend(rds32(a, off + (size_t)k0 * 4u), rds32(a, off + (size_t)k1 * 4u), w) / 4096.0f;
}

static void srt_rot(Buf a, u32 info, u32 off, unsigned f, float *sn, float *cs)
{
    int k0, k1, w;

    if (info & 0x20000000u) {
        *sn = (float)(short)(off & 0xFFFFu) / 4096.0f;
        *cs = (float)(short)(off >> 16) / 4096.0f;
        return;
    }
    srt_keys(a, info, off, f, 1, &k0, &k1, &w);
    *sn = (float)srt_blend(rds16(a, off + (size_t)k0 * 4u), rds16(a, off + (size_t)k1 * 4u), w) / 4096.0f;
    *cs = (float)srt_blend(rds16(a, off + (size_t)k0 * 4u + 2u), rds16(a, off + (size_t)k1 * 4u + 2u), w) / 4096.0f;
}

/* The texture animation of material `name` in a building's BTA0 files, as
 * 1 + its index in c->uva (made once per material and file), or 0.  The
 * matrix is the one the hardware gets (NNSi_G3dTexMtxScaleRotTrans4x4 and
 * its cheaper siblings, which are the same formula with a term left out),
 * in coordinates over the texture's size, which is what the vertices hold. */
unsigned short bmap_uv_anim(Ctx *c, const BldAnim *an, const char *name)
{
    unsigned bi;

    for (bi = 0; an != NULL && bi < an->n; bi++) {
        Buf f = an->bta[bi];
        size_t blk = rd32(f, 16);
        Dict anims, mats;
        unsigned ai, mi;

        if (blk + 8u > f.n || memcmp(f.p + blk, "SRT0", 4) != 0 || bmap_dict_parse(f, blk + 8u, &anims) != 0) {
            continue;
        }
        for (ai = 0; ai < anims.count; ai++) {
            Buf a = sub(f, blk + dict_off(&anims, ai));
            unsigned frames = rd16(a, 4);

            if (frames == 0u || bmap_dict_parse(a, 8, &mats) != 0 || mats.entry < 40u) {
                continue;
            }
            for (mi = 0; mi < mats.count; mi++) {
                char nm[17];
                size_t r = mats.rec + (size_t)mi * mats.entry, k;
                BmapUvAnim *ua;
                float *m;
                unsigned fr;

                dict_name(&mats, mi, nm);
                if (strcmp(nm, name) != 0) {
                    continue;
                }
                for (k = 0; k < c->nuva && !(an->has_fixed && an->fixed[bi] >= 0); k++) {
                    if (c->uva_key[k] == a.p + r) {
                        return (unsigned short)(k + 1u);
                    }
                }
                if (c->nuva >= 0xFFFEu) {
                    return 0;
                }
                if (c->nuva == c->uva_cap) {
                    size_t cap = c->uva_cap ? c->uva_cap * 2u : 8u;
                    BmapUvAnim *nu = (BmapUvAnim *)realloc(c->uva, cap * sizeof *nu);
                    const u8 **nk;

                    if (nu == NULL) {
                        return 0;
                    }
                    c->uva = nu;
                    nk = (const u8 **)realloc((void *)c->uva_key, cap * sizeof *nk);
                    if (nk == NULL) {
                        return 0;
                    }
                    c->uva_key = nk;
                    c->uva_cap = cap;
                }
                {
                    /* (held: one frame, the field's) */
                    const int held = an->has_fixed && an->fixed[bi] >= 0;
                    const unsigned slots = held ? 1u : frames;

                    m = (float *)malloc((size_t)slots * 6u * sizeof *m);
                    if (m == NULL) {
                        return 0;
                    }
                    if (held) {
                        frames = 1u;
                    }
                }
                for (fr = 0; fr < frames; fr++) {
                    if (an->has_fixed && an->fixed[bi] >= 0) {
                        const unsigned hold = (unsigned)an->fixed[bi] % rd16(a, 4);
                        float ss = srt_scalar(a, rd32(a, r + 0), rd32(a, r + 4), hold);
                        float st = srt_scalar(a, rd32(a, r + 8), rd32(a, r + 12), hold);
                        float ts = srt_scalar(a, rd32(a, r + 24), rd32(a, r + 28), hold);
                        float tt = srt_scalar(a, rd32(a, r + 32), rd32(a, r + 36), hold);
                        float sn, cs;
                        float *o = m + (size_t)fr * 6u;

                        srt_rot(a, rd32(a, r + 16), rd32(a, r + 20), hold, &sn, &cs);
                        o[0] = ss * cs;
                        o[1] = ss * sn;
                        o[2] = ss * (1.0f - sn - cs) * 0.5f - ss * ts;
                        o[3] = -st * sn;
                        o[4] = st * cs;
                        o[5] = (2.0f + st * sn - st * cs - st) * 0.5f + st * tt;
                        continue;
                    }
                    float ss = srt_scalar(a, rd32(a, r + 0), rd32(a, r + 4), fr);
                    float st = srt_scalar(a, rd32(a, r + 8), rd32(a, r + 12), fr);
                    float ts = srt_scalar(a, rd32(a, r + 24), rd32(a, r + 28), fr);
                    float tt = srt_scalar(a, rd32(a, r + 32), rd32(a, r + 36), fr);
                    float sn, cs;
                    float *o = m + (size_t)fr * 6u;

                    srt_rot(a, rd32(a, r + 16), rd32(a, r + 20), fr, &sn, &cs);
                    o[0] = ss * cs;
                    o[1] = ss * sn;
                    o[2] = ss * (1.0f - sn - cs) * 0.5f - ss * ts;
                    o[3] = -st * sn;
                    o[4] = st * cs;
                    o[5] = (2.0f + st * sn - st * cs - st) * 0.5f + st * tt;
                }
                ua = &c->uva[c->nuva];
                ua->frames = frames;
                ua->m = m;
                c->uva_key[c->nuva++] = a.p + r;
                return (unsigned short)c->nuva;
            }
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Gym gimmick models                                                  */
/* ------------------------------------------------------------------ */

/* A joint animation (BCA0, as NNSi_G3dAnmCalcJntAnmNode reads it): the pose
 * at a whole frame, without interpolation between frames.  A key array holds
 * every frame, every second or every fourth; the frames between are the
 * mean of two keys or a 3:1 blend, up to the animation's last interpolated
 * frame, and the key after it past that. */
static void bca_pick(u32 info, unsigned frame, unsigned *k0, unsigned *k1, unsigned *w0)
{
    unsigned last = (info & 0x1FFF0000u) >> 16, rem;

    *w0 = 4u;
    if ((info & 0xC0000000u) == 0u) {
        *k0 = *k1 = frame;
    } else if (info & 0x40000000u) {
        if ((frame & 1u) == 0u) {
            *k0 = *k1 = frame >> 1;
        } else if (frame > last) {
            *k0 = *k1 = (last >> 1) + 1u;
        } else {
            *k0 = frame >> 1;
            *k1 = *k0 + 1u;
            *w0 = 2u;
        }
    } else if ((rem = frame & 3u) == 0u) {
        *k0 = *k1 = frame >> 2;
    } else if (frame > last) {
        *k0 = *k1 = (last >> 2) + rem;
    } else if (frame & 1u) {
        *k0 = (frame & 2u) ? (frame >> 2) + 1u : frame >> 2;
        *k1 = (frame & 2u) ? frame >> 2 : *k0 + 1u;
        *w0 = 3u;
    } else {
        *k0 = frame >> 2;
        *k1 = *k0 + 1u;
        *w0 = 2u;
    }
}

/* Translation or scale key `k`: s16 or fx32 by bit 29 of the info word;
 * `per` values a key (a scale key holds the scale and its inverse). */
static float bca_val(Buf a, u32 info, u32 off, unsigned k, unsigned per)
{
    return (info & 0x20000000u) ? (float)rds16(a, off + (size_t)k * per * 2u)
                                : (float)rds32(a, off + (size_t)k * per * 4u);
}

static float bca_track(Buf a, u32 info, u32 off, unsigned frame, unsigned per)
{
    unsigned k0, k1, w0;

    bca_pick(info, frame, &k0, &k1, &w0);
    return ((float)w0 * bca_val(a, info, off, k0, per) + (float)(4u - w0) * bca_val(a, info, off, k1, per)) /
           4.0f / 4096.0f;
}

/* One rotation key into a row-major 3x3.  Returns 1 when only two rows are
 * stored (the third is their cross product). */
static int bca_rot_key(Buf an, u32 rot3, u32 rot9, u32 data, float e[9])
{
    int k;

    memset(e, 0, 9u * sizeof(float));
    if (data & 0x8000u) {
        size_t at = (size_t)rot3 + (size_t)(data & 0x7FFFu) * 6u;
        unsigned head = rd16(an, at), pivot = head & 15u, pr, pc, n = 0u, q;
        float u = (float)rds16(an, at + 2u), v = (float)rds16(an, at + 4u);
        float vals[4];

        if (pivot >= 9u) {
            return 0;
        }
        pr = pivot / 3u;
        pc = pivot % 3u;
        vals[0] = u;
        vals[1] = v;
        vals[2] = (head & 0x20u) ? -v : v;
        vals[3] = (head & 0x40u) ? -u : u;
        e[pivot] = (head & 0x10u) ? -4096.0f : 4096.0f;
        for (q = 0; q < 9u; q++) {
            if (q / 3u != pr && q % 3u != pc) {
                e[q] = vals[n++];
            }
        }
        for (k = 0; k < 9; k++) {
            e[k] /= 4096.0f;
        }
        return 0;
    } else {
        size_t at = (size_t)rot9 + (size_t)(data & 0x7FFFu) * 10u;
        int q[5], packed;

        for (k = 0; k < 5; k++) {
            q[k] = rds16(an, at + (size_t)k * 2u);
        }
        for (k = 0; k < 5; k++) {
            e[k] = (float)(q[k] >> 3) / 4096.0f;
        }
        packed = q[4] & 7;
        packed = (q[0] & 7) | (packed << 3);
        packed = (q[1] & 7) | (packed << 3);
        packed = (q[2] & 7) | (packed << 3);
        packed = (q[3] & 7) | (packed << 3);
        e[5] = (float)((int)((unsigned)packed << 19) >> 19) / 4096.0f;
        return 1;
    }
}

static void rot_row_norm(float *r)
{
    float l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);

    if (l > 0.0f) {
        r[0] /= l;
        r[1] /= l;
        r[2] /= l;
    }
}

static void rot_cross(float e[9])
{
    e[6] = e[1] * e[5] - e[2] * e[4];
    e[7] = e[2] * e[3] - e[0] * e[5];
    e[8] = e[0] * e[4] - e[1] * e[3];
}

/* The rotation at `frame` for a rotation track (info, off) or a constant key. */
static void bca_rot(Buf an, u32 rot3, u32 rot9, int constant, u32 info, u32 off, unsigned frame, float e[9])
{
    unsigned k0, k1, w0;
    float f[9];
    int c0, c1, k;

    if (constant) {
        if (bca_rot_key(an, rot3, rot9, info, e)) {
            rot_cross(e);
        }
        return;
    }
    bca_pick(info, frame, &k0, &k1, &w0);
    c0 = bca_rot_key(an, rot3, rot9, rd16(an, off + (size_t)k0 * 2u), e);
    if (w0 == 4u) {
        if (c0) {
            rot_cross(e);
        }
        return;
    }
    c1 = bca_rot_key(an, rot3, rot9, rd16(an, off + (size_t)k1 * 2u), f);
    for (k = 0; k < 9; k++) {
        e[k] = ((float)w0 * e[k] + (float)(4u - w0) * f[k]) / 4.0f;
    }
    rot_row_norm(e);
    rot_row_norm(e + 3);
    if (c0 || c1) {
        rot_cross(e);
    } else {
        rot_row_norm(e + 6);
    }
}

/* Poses the model's nodes from animation 0 of the BCA0 file `bca`, at
 * `frame` (-1: the last frame), and rebuilds the node world matrices.  A node
 * the animation does not list, or lists as unchanged, keeps its own value. */
int bmap_model_pose(Model *md, Buf bca, int frame)
{
    Buf jnt, an;
    Dict d;
    unsigned nframes, nnode, k, i, pass, n;
    u32 rot3, rot9;
    Aff *loc;
    NodeSrt *srt;

    if (md->srt == NULL || md->parent == NULL || bmap_container_block(bca, "JNT0", &jnt) != 0 ||
        bmap_dict_parse(jnt, 8, &d) != 0 || d.count == 0u) {
        return -1;
    }
    an = sub(jnt, dict_off(&d, 0));
    nframes = rd16(an, 4);
    nnode = rd16(an, 6);
    rot3 = rd32(an, 12);
    rot9 = rd32(an, 16);
    if (nframes == 0u) {
        return -1;
    }
    if (frame < 0 || (unsigned)frame >= nframes) {
        frame = (int)nframes - 1;
    }
    srt = (NodeSrt *)malloc((md->nnodes ? md->nnodes : 1u) * sizeof *srt);
    loc = (Aff *)malloc((md->nnodes ? md->nnodes : 1u) * sizeof *loc);
    if (srt == NULL || loc == NULL) {
        free(srt);
        free(loc);
        return -1;
    }
    memcpy(srt, md->srt, md->nnodes * sizeof *srt);
    for (k = 0; k < nnode; k++) {
        size_t rec = rd16(an, 20u + (size_t)k * 2u), p = rec + 4u;
        u32 w = rd32(an, rec), fl = w & 0xFFFFFFu;
        unsigned node = w >> 24, ax;
        NodeSrt *s;

        if (node >= md->nnodes) {
            continue;
        }
        s = &srt[node];
        if (fl & 1u) {
            memset(s->t, 0, sizeof s->t);
            memset(s->rot, 0, sizeof s->rot);
            s->rot[0] = s->rot[4] = s->rot[8] = 1.0f;
            s->sc[0] = s->sc[1] = s->sc[2] = 1.0f;
            continue;
        }
        if ((fl & 6u) == 0u) {
            static const u32 cbit[3] = { 8u, 0x10u, 0x20u };

            for (ax = 0; ax < 3u; ax++) {
                if (fl & cbit[ax]) {
                    s->t[ax] = (float)rds32(an, p) / 4096.0f;
                    p += 4u;
                } else {
                    s->t[ax] = bca_track(an, rd32(an, p), rd32(an, p + 4u), (unsigned)frame, 1u);
                    p += 8u;
                }
            }
        } else if (fl & 2u) {
            memset(s->t, 0, sizeof s->t);
        }
        if ((fl & 0xC0u) == 0u) {
            if (fl & 0x100u) {
                bca_rot(an, rot3, rot9, 1, rd32(an, p), 0u, 0u, s->rot);
                p += 4u;
            } else {
                bca_rot(an, rot3, rot9, 0, rd32(an, p), rd32(an, p + 4u), (unsigned)frame, s->rot);
                p += 8u;
            }
        } else if (fl & 0x40u) {
            memset(s->rot, 0, sizeof s->rot);
            s->rot[0] = s->rot[4] = s->rot[8] = 1.0f;
        }
        if ((fl & 0x600u) == 0u) {
            static const u32 sbit[3] = { 0x800u, 0x1000u, 0x2000u };

            for (ax = 0; ax < 3u; ax++) {
                size_t q = p + (size_t)ax * 8u;

                s->sc[ax] = (fl & sbit[ax]) ? (float)rds32(an, q) / 4096.0f
                                            : bca_track(an, rd32(an, q), rd32(an, q + 4u), (unsigned)frame, 2u);
            }
        } else if (fl & 0x200u) {
            s->sc[0] = s->sc[1] = s->sc[2] = 1.0f;
        }
    }
    for (i = 0; i < md->nnodes; i++) {
        Aff r = aff_identity();
        int a, b;

        for (a = 0; a < 3; a++) {
            for (b = 0; b < 3; b++) {
                r.r[a][b] = srt[i].rot[a * 3 + b] * srt[i].sc[a];
            }
        }
        memcpy(r.t, srt[i].t, sizeof r.t);
        loc[i] = r;
        md->world[i] = r;
    }
    n = md->nnodes < 8u ? md->nnodes : 8u;
    for (pass = 0; pass < n; pass++) {
        for (i = 0; i < md->nnodes; i++) {
            if (md->parent[i] >= 0) {
                md->world[i] = aff_then(&loc[i], &md->world[md->parent[i]]);
            }
        }
    }
    free(srt);
    free(loc);
    return 0;
}
