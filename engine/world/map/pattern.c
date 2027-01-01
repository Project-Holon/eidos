/*
 * engine/world/map/pattern.c -- the map's pattern animations: a surface that
 * shows one picture after another.
 *
 * There are two kinds.  A placed model has them in a BTP0 file (the water at
 * the foot of a rock in the sea, a flag).  The ground has its own table, a
 * member of a/0/7/0 (the edge of the shallows, a river's bank, flowers).
 */

#include "map.h"

#define PAT_RATE 30u            /* the field moves both kinds on by a frame each time it runs, 30 a second */

const BldAnim *g_bmap_made_anim;

/* The number of picture (tex, pal) in p, added when it is new; -1: no room. */
static int pat_pic(PatPlay *p, const char *tex, const char *pal)
{
    unsigned i;

    for (i = 0; i < p->npic; i++) {
        if (strcmp(p->tex[i], tex) == 0 && strcmp(p->pal[i], pal) == 0) {
            return (int)i;
        }
    }
    if (p->npic == PAT_PICS) {
        return -1;
    }
    snprintf(p->tex[p->npic], sizeof p->tex[0], "%s", tex);
    snprintf(p->pal[p->npic], sizeof p->pal[0], "%s", pal);
    return (int)p->npic++;
}

/* Do `len` bytes from `at` on lie in b?  Every place and number a file gives is asked for here before it is read: a damaged
 * file, or a mod's, plays nothing. */
static int in_file(Buf b, size_t at, size_t len)
{
    return at <= b.n && len <= b.n - at;
}

static int name16(Buf b, size_t at, char out[17])
{
    if (!in_file(b, at, 16u)) {
        return 0;
    }
    memcpy(out, b.p + at, 16u);
    out[16] = '\0';
    return 1;
}

/* Material `name` in a placed model's BTP0 file.  0: the file has nothing for it, or is damaged. */
static int btp_read(Buf f, const char *name, PatPlay *o)
{
    const size_t blk = rd32(f, 16);
    Dict anims, mats;
    unsigned ai, mi;

    if (!in_file(f, blk, 8u) || memcmp(f.p + blk, "PAT0", 4) != 0 || bmap_dict_parse(f, blk + 8u, &anims) != 0) {
        return 0;
    }
    for (ai = 0; ai < anims.count; ai++) {
        const Buf a = sub(f, blk + dict_off(&anims, ai));
        const unsigned frames = rd16(a, 4), otex = rd16(a, 8), opal = rd16(a, 10);

        if (frames == 0u || frames > sizeof o->at || bmap_dict_parse(a, 12, &mats) != 0 || mats.entry < 8u) {
            continue;
        }
        for (mi = 0; mi < mats.count; mi++) {
            const size_t r = mats.rec + (size_t)mi * mats.entry;
            const unsigned nkey = rd16(a, r), keys = rd16(a, r + 6u);
            char nm[17];
            unsigned fr, k;

            dict_name(&mats, mi, nm);
            if (strcmp(nm, name) != 0 || nkey == 0u || !in_file(a, keys, nkey * 4u)) {
                continue;
            }
            memset(o, 0, sizeof *o);
            o->frames = frames;
            o->rate = PAT_RATE;
            for (fr = 0, k = 0; fr < frames; fr++) {
                char tex[17], pal[17];
                int pic;

                while (k + 1u < nkey && rd16(a, keys + (k + 1u) * 4u) <= fr) {
                    k++;
                }
                pic = name16(a, otex + (size_t)a.p[keys + k * 4u + 2u] * 16u, tex)
                      && name16(a, opal + (size_t)a.p[keys + k * 4u + 3u] * 16u, pal) ? pat_pic(o, tex, pal) : -1;
                if (pic < 0) {
                    return 0;
                }
                o->at[fr] = (u8)pic;
            }
            return 1;
        }
    }
    return 0;
}

static int pat_btp(Buf f, const char *name, PatPlay *o)
{
    return btp_read(f, name, o) && o->npic > 1u;
}

/* Each material of md wears the picture that BTP0 file f gives it at `frame` (a live object, as the field had it: a hidden
 * trainer's mound, whose flying earth is an empty picture until the trainer jumps out). */
void bmap_pat_hold(Model *md, Buf f, int frame)
{
    unsigned i;

    for (i = 0; i < md->nmats; i++) {
        Mat *mt = &md->mats[i];
        PatPlay p;

        if (btp_read(f, mt->name, &p)) {
            const unsigned at = p.at[frame < 0 ? 0u : (unsigned)frame < p.frames ? (unsigned)frame : p.frames - 1u];

            memcpy(mt->tex, p.tex[at], sizeof mt->tex);
            memcpy(mt->pal, p.pal[at], sizeof mt->pal);
            mt->has_tex = mt->has_pal = 1;
        }
    }
}

/* One entry of the ground's table: its keys, and the places of its lists in the file. */
typedef struct { unsigned nkey, ngroup, frames; size_t from, texs, pals, groups; } ItpEntry;

/* The entry at `at`.  0: it does not lie in the file. */
static int itp_entry(Buf f, size_t at, ItpEntry *t)
{
    size_t bytes, end;

    if (!in_file(f, at, 4u)) {
        return 0;
    }
    t->nkey = rd32(f, at);
    t->from = at + 4u;
    if (t->nkey == 0u || t->nkey > f.n) {       /* (so that the sums below hold in 32 bits) */
        return 0;
    }
    bytes = ((size_t)t->nkey + 3u) & ~(size_t)3u;
    end = ((size_t)t->nkey * 2u + 3u) & ~(size_t)3u;
    if (!in_file(f, t->from, end + bytes * 2u + 4u)) {
        return 0;
    }
    t->texs = t->from + end;
    t->pals = t->texs + bytes;
    t->groups = t->pals + bytes + 4u;
    t->ngroup = rd32(f, t->groups - 4u);
    if (t->ngroup > f.n) {
        return 0;
    }
    bytes = ((size_t)t->ngroup + 3u) & ~(size_t)3u;
    if (!in_file(f, t->groups, bytes + 4u)) {
        return 0;
    }
    t->frames = rd32(f, t->groups + bytes);
    return t->frames != 0u;
}

/* The ground's (FIELD_GROUND_ANIME_TexAnmInit, FIELD_GROUND_ANIME_KeyTableUnpack): a table of (keys, pictures); an entry
 * plays on the map's texture that has the name of its first picture. */
static int pat_itp(Buf f, const char *texname, PatPlay *o)
{
    const unsigned n = rd32(f, 0);
    unsigned e, g, k, fr;

    for (e = 0; e < n && in_file(f, 4u + (size_t)e * 8u, 8u); e++) {
        const size_t file = rd32(f, 8u + (size_t)e * 8u);
        ItpEntry t;
        Buf blk;
        Dict dt, dp;

        if (!itp_entry(f, rd32(f, 4u + (size_t)e * 8u), &t) || t.frames > sizeof o->at || bmap_container_block(sub(f, file), "TEX0", &blk) != 0
            || bmap_dict_parse(blk, rd16(blk, 14), &dt) != 0 || bmap_dict_parse(blk, rd16(blk, 0x34), &dp) != 0) {
            continue;
        }
        for (g = 0; g < t.ngroup; g++) {
            const unsigned k0 = f.p[t.groups + g], k1 = g + 1u < t.ngroup ? f.p[t.groups + g + 1u] : t.nkey;
            unsigned low = 255u;
            char nm[17];

            if (k0 >= k1 || k1 > t.nkey) {
                continue;
            }
            for (k = k0; k < k1; k++) {
                low = f.p[t.texs + k] < low ? f.p[t.texs + k] : low;
            }
            if (low >= dt.count) {
                continue;
            }
            dict_name(&dt, low, nm);
            if (strcmp(nm, texname) != 0) {
                continue;
            }
            memset(o, 0, sizeof *o);
            o->frames = t.frames;
            o->rate = PAT_RATE;
            o->set = sub(f, file);
            snprintf(o->setkey, sizeof o->setkey, "i%u_%p", e, (const void *)f.p);
            for (fr = 0, k = k0; fr < t.frames; fr++) {
                char tex[17], pal[17];
                int pic;

                while (k + 1u < k1 && rd16(f, t.from + (size_t)(k + 1u) * 2u) <= fr) {
                    k++;
                }
                if (f.p[t.texs + k] >= dt.count || f.p[t.pals + k] >= dp.count) {
                    return 0;
                }
                dict_name(&dt, f.p[t.texs + k], tex);
                dict_name(&dp, f.p[t.pals + k], pal);
                pic = pat_pic(o, tex, pal);
                if (pic < 0) {
                    return 0;
                }
                o->at[fr] = (u8)pic;
            }
            return o->npic > 1u;
        }
    }
    return 0;
}

/* The pattern animation of material mt.  0: it has none. */
int bmap_pat_play(const BldAnim *an, const Mat *mt, PatPlay *out)
{
    unsigned i;

    if (an == NULL) {
        return 0;
    }
    for (i = 0; i < an->nbtp; i++) {
        if (pat_btp(an->btp[i], mt->name, out)) {
            return 1;
        }
    }
    return an->itp.p != NULL && mt->has_tex && pat_itp(an->itp, mt->tex, out);
}

/* The scene's animation `key`, as 1 + its index in c->pat: the one there is, or p with its pictures' textures tex[] (NULL:
 * only the one there is).  0: none, or no memory. */
unsigned short bmap_pat_add(Ctx *c, const char *key, const PatPlay *p, const int *tex)
{
    size_t k;
    unsigned fr;
    BmapPatAnim *a;

    for (k = 0; k < c->npat; k++) {
        if (strcmp(c->pat_key[k], key) == 0) {
            return (unsigned short)(k + 1u);
        }
    }
    if (tex == NULL || c->npat >= 0xFFFEu) {
        return 0;
    }
    if (c->npat == c->pat_cap) {
        const size_t cap = c->pat_cap ? c->pat_cap * 2u : 8u;
        BmapPatAnim *np = (BmapPatAnim *)realloc(c->pat, cap * sizeof *np);
        char (*nk)[96];

        if (np == NULL) {
            return 0;
        }
        c->pat = np;
        nk = (char (*)[96])realloc(c->pat_key, cap * sizeof *nk);
        if (nk == NULL) {
            return 0;
        }
        c->pat_key = nk;
        c->pat_cap = cap;
    }
    a = &c->pat[c->npat];
    a->frames = p->frames;
    a->rate = p->rate;
    a->tex = (int *)malloc(p->frames * sizeof *a->tex);
    if (a->tex == NULL) {
        return 0;
    }
    for (fr = 0; fr < p->frames; fr++) {
        a->tex[fr] = tex[p->at[fr]];
    }
    snprintf(c->pat_key[c->npat], sizeof c->pat_key[0], "%s", key);
    if (getenv("BMAP_NAME_LOG") != NULL) {
        fprintf(stderr, "bmap: name pattern %s: %u pictures, %u frames\n", key, p->npic, p->frames);
    }
    return (unsigned short)++c->npat;
}

/* The same for a surface of material mt that wears the pictures as they are; `set`: the model's own texture set. */
unsigned short bmap_pat_anim(Ctx *c, const PatPlay *p, const Mat *mt, const char *setkey, Buf set)
{
    const char *sk = p->set.p != NULL ? p->setkey : setkey;
    const Buf from = p->set.p != NULL ? p->set : set;
    char key[96];
    int tex[PAT_PICS];
    unsigned i, id;

    snprintf(key, sizeof key, "%s|%s|%s|%d%d%d%d", sk, mt->name, p->tex[0], mt->repeat[0], mt->repeat[1], mt->flip[0], mt->flip[1]);
    id = bmap_pat_add(c, key, p, NULL);
    if (id != 0u) {
        return (unsigned short)id;
    }
    for (i = 0; i < p->npic; i++) {
        Mat m = *mt;
        int ent;

        memcpy(m.tex, p->tex[i], sizeof m.tex);
        memcpy(m.pal, p->pal[i], sizeof m.pal);
        m.has_tex = m.has_pal = 1;
        ent = bmap_tex_ent(c, sk, from, &m);
        tex[i] = ent >= 0 ? bmap_tex_ref(c, ent, &m) : -1;
        if (tex[i] < 0) {
            return 0;
        }
    }
    return bmap_pat_add(c, key, p, tex);
}
