/*
 * engine/world/map/area.c -- an area's buildings and texture set, and the
 * scene's textures made from them.
 */

#include "map.h"

Blob *bmap_ground_set(Ctx *c, unsigned texset)
{
    unsigned i;

    for (i = 0; i < c->ntsets; i++) {
        if (c->tset_id[i] == texset) {
            return &c->tsets[i];
        }
    }
    if (c->ntsets >= 64u) {
        return NULL;
    }
    c->tset_id[c->ntsets] = texset;
    memset(&c->tsets[c->ntsets], 0, sizeof c->tsets[0]);
    bmap_arc_load(c, "a/0/1/4", texset, &c->tsets[c->ntsets]);
    return &c->tsets[c->ntsets++];
}

static unsigned building_member(unsigned area, unsigned count)
{
    unsigned m = area >= 0xD2u ? area - 0xD2u : area >= 2u ? (area - 2u) / 4u : 0u;

    return m < count ? m : 0u;
}

Area *bmap_area_get(Ctx *c, unsigned area)
{
    unsigned i, n, k;
    Area *a;
    const char *arc, *tarc;
    ArcSlot *s;
    unsigned member;
    Buf m;

    for (i = 0; i < c->nareas; i++) {
        if (c->areas[i].id == area) {
            return &c->areas[i];
        }
    }
    if (c->nareas >= 64u) {
        return NULL;
    }
    a = &c->areas[c->nareas++];
    memset(a, 0, sizeof *a);
    a->id = area;
    if (bmap_area_record(c, area, &a->texset, &a->indoor, &a->light_type) != 0) {
        return a;
    }
    {
        /* the ground's own animation, as the field plays it (FIELD_GROUND_ANIME_AnmSetInit: the record's
         * itaAnime names a member of a/0/6/9, whose BTA0 the field binds to every ground chunk): the water's,
         * the river's and the shore's moving textures */
        unsigned index = (area >= 2u && area < 0xD2u) ? area + (unsigned)(c->season & 3) : area;
        Buf f = bb_of(&c->area_file);

        if (index < AREA_RECORDS && (size_t)(index + 1u) * 10u <= f.n && f.p[index * 10u + 4u] != 0xFFu &&
            bmap_arc_load(c, "a/0/6/9", f.p[index * 10u + 4u], &a->ita_file) == 0 && a->ita_file.n >= 4u &&
            memcmp(a->ita_file.p, "BTA0", 4) == 0) {
            a->ita.bta[0] = bb_of(&a->ita_file);
            a->ita.n = 1u;
        }
        if (index < AREA_RECORDS && (size_t)(index + 1u) * 10u <= f.n && f.p[index * 10u + 5u] != 0xFFu &&
            bmap_arc_load(c, "a/0/7/0", f.p[index * 10u + 5u], &a->itp_file) == 0 && a->itp_file.n >= 12u) {
            a->ita.itp = bb_of(&a->itp_file);
        }
    }
    arc = a->indoor ? "a/2/2/9" : "a/2/3/0";
    tarc = a->indoor ? "a/1/7/6" : "a/1/7/7";
    s = bmap_arc_get(c, arc);
    if (s == NULL) {
        return a;
    }
    member = building_member(area, s->f.count);
    if (bmap_arc_load(c, arc, member, &a->bfile) != 0) {
        return a;
    }
    bmap_arc_load(c, tarc, member, &a->btex);
    m = bb_of(&a->bfile);
    n = m.n > 2u ? m.p[2] / 2u : 0u;
    a->bmodels = (Model *)calloc(n ? n : 1u, sizeof(Model));
    a->bids = (unsigned *)calloc(n ? n : 1u, sizeof(unsigned));
    a->banims = (BldAnim *)calloc(n ? n : 1u, sizeof(BldAnim));
    a->bsub = (unsigned *)calloc(n ? n : 1u, sizeof(unsigned));
    a->boff = (float (*)[3])calloc(n ? n : 1u, sizeof *a->boff);
    if (a->bmodels == NULL || a->bids == NULL || a->banims == NULL || a->bsub == NULL || a->boff == NULL) {
        return a;
    }
    for (k = 0; k < n; k++) {
        u32 def = rd32(m, 4u + k * 4u), file = rd32(m, 4u + (n + k) * 4u);
        Model md;

        if (file < m.n && bmap_model_parse(sub(m, file), &md) == 0) {
            BldAnim *an = &a->banims[a->nb];
            size_t at = def + 0x10u;
            unsigned j;

            a->bmodels[a->nb] = md;
            a->bids[a->nb] = rd16(m, def);
            a->bsub[a->nb] = def + 12u <= m.n ? rd16(m, def + 4u) : 0xFFFFu;
            if (a->bsub[a->nb] != 0xFFFFu) {
                a->boff[a->nb][0] = (float)rds16(m, def + 6u);
                a->boff[a->nb][1] = (float)rds16(m, def + 8u);
                a->boff[a->nb][2] = (float)rds16(m, def + 10u);
            }
            if (at < m.n && m.p[at] == 1u) {        /* kind 1: every one, looping */
                for (j = 0; j < 4u; j++) {
                    int off = rds32(m, at + 4u + j * 4u);

                    if (off != -1 && at + (size_t)off + 4u <= m.n &&
                        memcmp(m.p + at + off, "BTA0", 4) == 0) {
                        an->bta[an->n++] = sub(m, at + (size_t)off);
                    }
                    if (off != -1 && at + (size_t)off + 4u <= m.n && memcmp(m.p + at + off, "BTP0", 4) == 0) {
                        an->btp[an->nbtp++] = sub(m, at + (size_t)off);
                    }
                }
            }
            a->nb++;
        }
    }
    return a;
}

void bmap_area_free(Area *a)
{
    unsigned i;

    for (i = 0; i < a->nb; i++) {
        model_free(&a->bmodels[i]);
    }
    free(a->bmodels);
    free(a->bids);
    free(a->banims);
    free(a->bsub);
    free(a->boff);
    blob_free(&a->btex);
    blob_free(&a->bfile);
    blob_free(&a->ita_file);
    blob_free(&a->itp_file);
}

/* ------------------------------------------------------------------ */
/* Scene assembly                                                      */
/* ------------------------------------------------------------------ */

/*
 * A rock wall's picture with a ragged foot: solid rows over a see-through
 * edge of teeth, on a wall that stands on the ground.  The pictures are named:
 * each was seen in a battle with the holes along its foot and with them
 * closed (bmap_back_cliff_feet).
 *
 *   gake01a     the rock wall of 212 of the 282 ground texture sets
 *   ga_s01a     the Desert Resort's rock
 *   d0gake_001  the caves' rock (a black slit along the foot of every wall)
 *   out57_gake01a  Black 2's Reversal Mountain and the end of its Route 13: gake01a in red
 *
 * The shape of the picture is no rule.  28 pictures of the ground sets have
 * their see-through pixels in their last rows only, and most are no wall on
 * the ground: a bench's open space under its seat (nagaisu), the notches of a
 * single rock (iwa01), a wall's corner (t02_kabe02), a table, a curtain, the
 * teeth of rock that hang under Chargestone Cave's bridges (d6gake_06, to be
 * seen through), Liberty Garden's rock (out22_gake: its edge lies over grass
 * that shows anyway), Driftveil Gym's rock walls (in27_sou07, in27_sou08: no
 * hole shows at their foot in the dark, and the floor's light colour behind
 * the teeth looks like loose shapes on the wall).  A face behind those fills
 * what the makers left open or adds a fault where there was none.
 * Not seen in any battle, so not named: yana (the Dreamyard), c8_gake01w
 * (blocks 200 to 203, in no map grid of this version).
 *
 * Returns where the foot begins, as a part of the picture's height, or 0.
 */
static float ragged_foot(const Image *img, const char *name)
{
    static const char *const k_rock[] = { "gake01a", "ga_s01a", "d0gake_001", "out57_gake01a" };
    size_t k;
    int x, y, first = -1;

    for (k = 0; k < sizeof k_rock / sizeof k_rock[0] && strcmp(name, k_rock[k]) != 0; k++) {
    }
    if (k == sizeof k_rock / sizeof k_rock[0] || img->rgba == NULL || (!img->cutout && !img->partial)) {
        return 0.0f;
    }
    for (y = 0; y < img->h && first < 0; y++) {
        for (x = 0; x < img->w; x++) {
            if (img->rgba[((size_t)y * (size_t)img->w + (size_t)x) * 4u + 3u] != 255u) {
                first = y;
                break;
            }
        }
    }
    if (first <= 0) {
        return 0.0f;                    /* (no solid rock over it) */
    }
    return (float)first / (float)img->h;
}

/*
 * A rock picture whose foot is an empty band and no row of teeth: the caves'
 * d0gake_001 (32 x 16: its last row is see-through from end to end, the row
 * over it has 9 see-through pixels, the next one 1).  A wall drawn with it
 * ends over the floor, and the floor goes on under it, so the face behind
 * its foot shows the nearest ground under the foot at any depth
 * (bmap_back_cliff_feet).
 */
static int foot_is_band(const char *name)
{
    return strcmp(name, "d0gake_001") == 0;
}

/* A decoded texture, cached by (set, name, palette). */
int bmap_tex_ent(Ctx *c, const char *setkey, Buf set, const Mat *mt)
{
    char key[96];
    size_t i;
    Image img;
    float foot = 0.0f;
    int r;

    snprintf(key, sizeof key, "%s|%s|%s", setkey, mt->tex, mt->has_pal ? mt->pal : "");
    for (i = 0; i < c->nents; i++) {
        if (strcmp(c->ents[i].key, key) == 0) {
            return c->ents[i].rgba != NULL ? (int)i : -1;
        }
    }
    {
        TexEnt *ne = (TexEnt *)grow(c->ents, &c->ent_cap, c->nents, sizeof *ne);

        if (ne == NULL) {
            return -1;
        }
        c->ents = ne;
    }
    memset(&img, 0, sizeof img);
    r = bmap_decode_in(set, mt->tex, mt->has_pal ? mt->pal : NULL, &img);
    if (r == 0 && setkey[0] == 'g') {
        /* (a ground texture set, key "g<id>": the map's own pictures, on the map's chunks and on their remade forms
         * alike; the other sets' keys start with b, L, m, n, r or s) */
        foot = ragged_foot(&img, mt->tex);
    }
    memset(&c->ents[c->nents], 0, sizeof c->ents[0]);
    snprintf(c->ents[c->nents].key, sizeof c->ents[0].key, "%s", key);
    if (r == 0) {
        c->ents[c->nents].w = img.w;
        c->ents[c->nents].h = img.h;
        c->ents[c->nents].rgba = img.rgba;
        c->ents[c->nents].partial = img.partial;
        c->ents[c->nents].cutout = img.cutout;
        c->ents[c->nents].foot = foot;
        c->ents[c->nents].foot_band = (u8)(foot > 0.0f && foot_is_band(mt->tex));
    }
    c->nents++;
    return r == 0 ? (int)(c->nents - 1u) : -1;
}

/* The scene texture for (entry, wrap flags). */
int bmap_tex_ref(Ctx *c, int ent, const Mat *mt)
{
    u8 flags = (u8)((mt->repeat[0] ? 1 : 0) | (mt->repeat[1] ? 2 : 0) |
                    (mt->flip[0] ? 4 : 0) | (mt->flip[1] ? 8 : 0));
    size_t i;
    BmapTexture *nt;
    TexRef *nr;
    TexEnt *e = &c->ents[ent];

    for (i = 0; i < c->ntex; i++) {
        if (c->texrefs[i].ent == ent && c->texrefs[i].flags == flags) {
            return (int)i;
        }
    }
    {
        size_t cap1 = c->tex_cap, cap2 = c->tex_cap;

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
    }
    c->tex[c->ntex].w = e->w;
    c->tex[c->ntex].h = e->h;
    c->tex[c->ntex].rgba = (u8 *)malloc((size_t)e->w * (size_t)e->h * 4u);
    if (c->tex[c->ntex].rgba == NULL) {
        return -1;
    }
    memcpy(c->tex[c->ntex].rgba, e->rgba, (size_t)e->w * (size_t)e->h * 4u);
    c->tex[c->ntex].repeat_s = (u8)mt->repeat[0];
    c->tex[c->ntex].repeat_t = (u8)mt->repeat[1];
    c->tex[c->ntex].flip_s = (u8)mt->flip[0];
    c->tex[c->ntex].flip_t = (u8)mt->flip[1];
    snprintf(c->tex[c->ntex].name, sizeof c->tex[0].name, "%s", mt->tex);
    c->texrefs[c->ntex].ent = ent;
    c->texrefs[c->ntex].flags = flags;
    return (int)c->ntex++;
}
