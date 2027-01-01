/*
 * engine/world/map/research.c -- every building model of the game written to
 * files for the tools outside it (BMAP_MODELS_DUMP, docs/test-switches.md).
 */

#include "map.h"

/* Research (BMAP_MODELS_DUMP=dir): every building model of the game, each
 * once, as the map builder makes it (its own place and facing, the fixed
 * light): the area packs of the open air (a/2/3/0, textures a/1/7/7) and of
 * the insides (a/2/2/9, a/1/7/6).  One file a model, b<inside>_<id>.bmd, in
 * the scene dump's format (place/research.c), and a line a model in
 * models.tsv (inside, id, the first pack that holds it, how many packs do).
 * BMAP_MODELS_DONE=1: the remade ones as the battle shows them. */
void bmap_research_models(const char *dir)
{
    const int done = getenv("BMAP_MODELS_DONE") != NULL;
    int indoor;
    char path[600];
    FILE *list;

    snprintf(path, sizeof path, "%s/models.tsv", dir);
    list = fopen(path, "w");
    for (indoor = 0; indoor < 2; indoor++) {
        const char *arc = indoor ? "a/2/2/9" : "a/2/3/0", *tarc = indoor ? "a/1/7/6" : "a/1/7/7";
        Ctx *c0 = (Ctx *)calloc(1, sizeof *c0);
        ArcSlot *slot = c0 != NULL ? bmap_arc_get(c0, arc) : NULL;
        static unsigned short *packs, *first;       /* (by a model's id; not static arrays: the 32-bit program has no room for them) */
        unsigned member, count = slot != NULL ? slot->f.count : 0u, id;

        if (packs == NULL) {
            packs = (unsigned short *)calloc(65536u, sizeof *packs);
            first = (unsigned short *)calloc(65536u, sizeof *first);
        }
        if (packs == NULL || first == NULL) {
            free(c0);
            break;
        }
        memset(packs, 0, 65536u * sizeof *packs);
        for (member = 0; member < count; member++) {
            Blob bfile, btex;
            Buf m;
            unsigned n, k;

            memset(&bfile, 0, sizeof bfile);
            memset(&btex, 0, sizeof btex);
            if (bmap_arc_load(c0, arc, member, &bfile) != 0) {
                continue;
            }
            bmap_arc_load(c0, tarc, member, &btex);
            m = bb_of(&bfile);
            n = m.n > 2u ? m.p[2] / 2u : 0u;
            for (k = 0; k < n; k++) {
                u32 def = rd32(m, 4u + k * 4u), file = rd32(m, 4u + (n + k) * 4u);
                Model md;
                Ctx *c;
                BmapScene t;
                Aff base = aff_identity();
                char key[32];
                FILE *f;
                unsigned i;

                if (file >= m.n || def + 2u > m.n) {
                    continue;
                }
                id = rd16(m, def);
                if (packs[id]++ != 0) {
                    continue;                       /* dumped from an earlier pack */
                }
                first[id] = (unsigned short)member;
                if (bmap_model_parse(sub(m, file), &md) != 0) {
                    continue;
                }
                c = (Ctx *)calloc(1, sizeof *c);
                if (c == NULL) {
                    continue;
                }
                lights_fixed(&c->lights);
                c->obj = 1;
                memset(&t, 0, sizeof t);
                snprintf(key, sizeof key, "r%d_%u", indoor, member);
                g_bmap_research_ids = 1;
                snprintf(path, sizeof path, "b%d_%05u", indoor, id);
                g_bmap_done = done ? bmap_done_get_key(c, path, &md, key, bb_of(&btex)) : NULL;
                if (bmap_add_model(c, &md, key, bb_of(&btex), &base, 2, NULL) != 0 || c->ntag == 0 || bmap_finish(c, &t) != 0) {
                    g_bmap_research_ids = 0;
                    g_bmap_done = NULL;
                    continue;
                }
                g_bmap_research_ids = 0;
                g_bmap_done = NULL;
                snprintf(path, sizeof path, "%s/b%d_%05u.bmd", dir, indoor, id);
                f = fopen(path, "wb");
                if (f != NULL) {
                    float hdr[6] = { 0 }, fog[2] = { 0 };
                    unsigned nt = (unsigned)c->ntex;
                    unsigned char pad[8] = { 0 };
                    int t0[2] = { 0, 0 };
                    static unsigned char grid[128 * 128];

                    fwrite("BMD1", 1, 4, f);
                    fwrite(hdr, sizeof(float), 6, f);
                    fwrite(&t.nv, 4, 1, f);
                    fwrite(&t.nd, 4, 1, f);
                    fwrite(&nt, 4, 1, f);
                    fwrite(pad, 1, 8, f);           /* clear, fog, fog_on, pad */
                    fwrite(fog, sizeof(float), 2, f);
                    for (i = 0; i < t.nv; i++) {
                        fwrite(&t.v[i].x, sizeof(float), 5, f);
                        fwrite(&t.v[i].r, 1, 4, f);
                        fwrite(&t.v[i].obj, 4, 1, f);
                    }
                    for (i = 0; i < t.nd; i++) {
                        const BmapDraw *d = &t.d[i];
                        unsigned char b[8] = { d->alpha, d->cull, d->translucent, d->billboard, d->far, d->grass, 0, 0 };

                        fwrite(&d->tex, 4, 1, f);
                        fwrite(&d->first, 4, 1, f);
                        fwrite(&d->count, 4, 1, f);
                        fwrite(b, 1, 8, f);
                        fwrite(d->pivot, sizeof(float), 3, f);
                    }
                    for (i = 0; i < nt; i++) {
                        const BmapTexture *x = &c->tex[i];
                        int wh[2] = { x->rgba != NULL ? x->w : 0, x->rgba != NULL ? x->h : 0 };
                        unsigned char b[4] = { x->repeat_s, x->repeat_t, x->flip_s, x->flip_t };

                        fwrite(wh, 4, 2, f);
                        fwrite(b, 1, 4, f);
                        if (wh[0] > 0 && wh[1] > 0) {
                            fwrite(x->rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
                        }
                    }
                    fwrite(t0, sizeof(int), 2, f);
                    fwrite(grid, 1, sizeof grid, f);
                    fclose(f);
                }
            }
        }
        for (id = 0; list != NULL && id < 65536u; id++) {
            if (packs[id] != 0) {
                fprintf(list, "%d\t%u\t%u\t%u\n", indoor, id, first[id], packs[id]);
            }
        }
    }
    if (list != NULL) {
        fclose(list);
    }
}
