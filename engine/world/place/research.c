/*
 * engine/world/place/research.c -- pictures and dumps of a placement for the tools
 * outside it (docs/test-switches.md).
 */

#include "place.h"

/* Tests (BMAP_TOPVIEW=file): the scene in map units, the player's
 * spot and the chosen placement, for tools/topview.py.  Called with
 * gone == 0 before the placement moves anything, then with gone == 1 after
 * clear_camera_space to append one byte per triangle (1 = left out). */
void bmap_topview_dump(const BmapScene *s, unsigned nd0, int gone, const float hdr[6])
{
    const char *path = getenv("BMAP_TOPVIEW");
    FILE *f;
    unsigned i, j, n = 0;

    if (path == NULL || (f = fopen(path, gone ? "ab" : "wb")) == NULL) {
        return;
    }
    for (i = 0; i < nd0; i++) {
        if (s->d[i].first + s->d[i].count <= s->nv) n += s->d[i].count / 3;
    }
    if (!gone) {
        fwrite("BTV2", 1, 4, f);
        fwrite(hdr, sizeof(float), 6, f);
        fwrite(&n, 4, 1, f);
    }
    for (i = 0; i < nd0; i++) {
        const BmapDraw *d = &s->d[i];
        const BmapTexture *t = d->tex >= 0 && (unsigned)d->tex < s->nt ? &s->t[d->tex] : NULL;
        float tc[3] = { 255.0f, 255.0f, 255.0f };

        if (d->first + d->count > s->nv) continue;
        if (!gone && t != NULL) {
            double sum[3] = { 0, 0, 0 }, m = 0;

            for (j = 0; j < (unsigned)(t->w * t->h); j++) {
                if (t->rgba[j * 4 + 3] < 128) continue;
                sum[0] += t->rgba[j * 4]; sum[1] += t->rgba[j * 4 + 1]; sum[2] += t->rgba[j * 4 + 2];
                m += 1;
            }
            if (m > 0) {
                tc[0] = (float)(sum[0] / m); tc[1] = (float)(sum[1] / m); tc[2] = (float)(sum[2] / m);
            }
        }
        for (j = d->first; j + 2 < d->first + d->count; j += 3) {
            const BmapVertex *v = &s->v[j];
            unsigned char c[4];
            float p[9];
            int q;

            if (gone) {
                c[0] = v->obj != 0 && v->y <= -999.0f;
                fwrite(c, 1, 1, f);
                continue;
            }
            for (q = 0; q < 3; q++) {
                p[q * 3] = v[q].x; p[q * 3 + 1] = v[q].y; p[q * 3 + 2] = v[q].z;
            }
            c[0] = (unsigned char)(tc[0] * v->r / 255.0f);
            c[1] = (unsigned char)(tc[1] * v->g / 255.0f);
            c[2] = (unsigned char)(tc[2] * v->b / 255.0f);
            c[3] = (unsigned char)((d->billboard ? 1 : 0) | (d->far ? 4 : 0) | (v->obj == 0 ? 8 : 0));
            if (d->billboard) {             /* a billboard: its pivot, as a point */
                for (q = 0; q < 3; q++) {
                    p[q * 3] = d->pivot[0]; p[q * 3 + 1] = d->pivot[1]; p[q * 3 + 2] = d->pivot[2];
                }
            }
            fwrite(p, sizeof(float), 9, f);
            fwrite(c, 1, 4, f);
        }
    }
    if (!gone) {                        /* the walk grid, 64 x 64 tiles */
        int t0[2], x, z;

        t0[0] = (int)floorf(hdr[0] / 16.0f) - 32;
        t0[1] = (int)floorf(hdr[1] / 16.0f) - 32;
        fwrite(t0, sizeof(int), 2, f);
        for (z = 0; z < 64; z++) {
            for (x = 0; x < 64; x++) {
                unsigned char t = (unsigned char)bmap_tile(s, (float)(t0[0] + x) * 16.0f + 8.0f,
                                                           (float)(t0[1] + z) * 16.0f + 8.0f);

                fwrite(&t, 1, 1, f);
            }
        }
    }
    fclose(f);
}

/* Research (BMAP_DEBUG_IDS=1): every draw in a flat colour of its own, one a
 * draw and placed object, untextured, and the colours listed on stderr
 * ("bmap: id RRGGBB draw D texture T object O"), so a pixel of a picture says
 * what the battle drew there. */
void bmap_debug_ids(BmapScene *s)
{
    unsigned i, j;

    if (getenv("BMAP_DEBUG_IDS") == NULL) {
        return;
    }
    for (i = 0; i < s->nd; i++) {
        BmapDraw *d = &s->d[i];
        unsigned last = 0xFFFFFFFFu;

        if (d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            BmapVertex *v = &s->v[j];
            const unsigned key = (i * 2654435761u) ^ ((v->obj & 0x3FFFFFFFu) * 40503u) ^ (v->obj >> 30) * 977u;
            const unsigned char r = (unsigned char)(40 + (key >> 3) % 216), g = (unsigned char)(40 + (key >> 11) % 216),
                                b = (unsigned char)(40 + (key >> 19) % 216);

            if (v->obj != last) {
                fprintf(stderr, "bmap: id %02X%02X%02X draw %u texture %d object %08X\n", r, g, b, i, d->tex, v->obj);
                last = v->obj;
            }
            v->r = r;
            v->g = g;
            v->b = b;
            v->a = 255;
        }
        d->tex = -1;
        d->alpha = 31;
        d->translucent = 0;
        d->uvanim = 0;
    }
}

/* Research (BMAP_DEBUG_BACK=1): the other side of every one-sided draw (the
 * map culls its back faces: a wall seen from behind is not drawn at all) as
 * plain magenta, so a picture shows where a camera looks at a model from the
 * side its makers never drew. */
void bmap_debug_backs(BmapScene *s)
{
    unsigned i, j, nd0 = s->nd, extra = 0, at;
    BmapVertex *v;
    BmapDraw *d;

    if (getenv("BMAP_DEBUG_BACK") == NULL) {
        return;
    }
    for (i = 0; i < nd0; i++) {
        if (s->d[i].cull == 1 && !s->d[i].billboard && s->d[i].first + s->d[i].count <= s->nv) {
            extra += s->d[i].count;
        }
    }
    v = (BmapVertex *)realloc(s->v, (s->nv + extra + 1u) * sizeof *v);
    if (v == NULL) {
        return;
    }
    s->v = v;
    d = (BmapDraw *)realloc(s->d, (s->nd * 2u + 1u) * sizeof *d);
    if (d == NULL) {
        return;
    }
    s->d = d;
    at = s->nv;
    for (i = 0; i < nd0; i++) {
        BmapDraw n = s->d[i];

        if (n.cull != 1 || n.billboard || n.first + n.count > s->nv || n.count < 3) {
            continue;
        }
        for (j = 0; j + 2 < n.count; j += 3) {
            const BmapVertex *o = &s->v[n.first + j];
            int q;

            s->v[at + j] = o[0];
            s->v[at + j + 1] = o[2];
            s->v[at + j + 2] = o[1];
            for (q = 0; q < 3; q++) {
                s->v[at + j + q].r = 255;
                s->v[at + j + q].g = 0;
                s->v[at + j + q].b = 255;
                s->v[at + j + q].a = 255;
            }
        }
        n.first = at;
        n.count = n.count / 3 * 3;
        n.tex = -1;
        n.alpha = 31;
        n.translucent = 0;
        n.grass = 0;
        n.uvanim = 0;
        s->d[s->nd++] = n;
        at += n.count;
    }
    s->nv = at;
}

/* Research (BMAP_DUMP=file): the whole scene in map units as the battle is
 * about to place it: vertices, draws and textures, with the placement chosen. */
void bmap_scene_dump(const BmapScene *s, const float hdr[6])
{
    const char *path = getenv("BMAP_DUMP");
    FILE *f;
    unsigned i;

    if (path == NULL || (f = fopen(path, "wb")) == NULL) {
        return;
    }
    fwrite("BMD1", 1, 4, f);
    fwrite(hdr, sizeof(float), 6, f);
    fwrite(&s->nv, 4, 1, f);
    fwrite(&s->nd, 4, 1, f);
    fwrite(&s->nt, 4, 1, f);
    fwrite(s->clear, 1, 3, f);
    fwrite(s->fog, 1, 3, f);
    {
        unsigned char on = (unsigned char)s->fog_on, pad = 0;

        fwrite(&on, 1, 1, f);
        fwrite(&pad, 1, 1, f);
    }
    fwrite(&s->fog_start, sizeof(float), 1, f);
    fwrite(&s->fog_end, sizeof(float), 1, f);
    for (i = 0; i < s->nv; i++) {
        const BmapVertex *v = &s->v[i];

        fwrite(&v->x, sizeof(float), 5, f);
        fwrite(&v->r, 1, 4, f);
        fwrite(&v->obj, 4, 1, f);
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        unsigned char b[8] = { d->alpha, d->cull, d->translucent, d->billboard, d->far, d->grass, 0, 0 };

        fwrite(&d->tex, 4, 1, f);
        fwrite(&d->first, 4, 1, f);
        fwrite(&d->count, 4, 1, f);
        fwrite(b, 1, 8, f);
        fwrite(d->pivot, sizeof(float), 3, f);
    }
    for (i = 0; i < s->nt; i++) {
        const BmapTexture *t = &s->t[i];
        int wh[2] = { t->rgba != NULL ? t->w : 0, t->rgba != NULL ? t->h : 0 };
        unsigned char b[4] = { t->repeat_s, t->repeat_t, t->flip_s, t->flip_t };

        fwrite(wh, 4, 2, f);
        fwrite(b, 1, 4, f);
        if (wh[0] > 0 && wh[1] > 0) {
            fwrite(t->rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
        }
    }
    {                                   /* the walk grid, 128 x 128 tiles around the start */
        int t0[2], x, z;

        t0[0] = (int)floorf(hdr[0] / 16.0f) - 64;
        t0[1] = (int)floorf(hdr[1] / 16.0f) - 64;
        fwrite(t0, sizeof(int), 2, f);
        for (z = 0; z < 128; z++) {
            for (x = 0; x < 128; x++) {
                unsigned char t = (unsigned char)bmap_tile(s, (float)(t0[0] + x) * 16.0f + 8.0f,
                                                           (float)(t0[1] + z) * 16.0f + 8.0f);

                fwrite(&t, 1, 1, f);
            }
        }
    }
    fclose(f);
}
