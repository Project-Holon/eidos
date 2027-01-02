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

/* Does the camera's clearance leave the face out at the point `p` (sdk/battle_view.c camera_clearance, the renderers' rule:
 * a steep face near the eye, between it and the battle or seen nearly edge-on)?  `n` its normal, `r` the clearance. */
static int sight_cleared(const float e[3], const float mid[3], const float p[3], const float n[3], float r, float steep)
{
    const float ln = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    const float a[3] = { e[0] - p[0], e[1] - p[1], e[2] - p[2] }, far = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    const float to_eye = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
    const float to_mid = n[0] * (mid[0] - p[0]) + n[1] * (mid[1] - p[1]) + n[2] * (mid[2] - p[2]);

    return far < r && ln > 0.0f && fabsf(n[1]) < steep * ln && (to_eye * to_mid < 0.0f || fabsf(to_eye) < 0.35f * ln * far);
}

/* Research (BMAP_SIGHT="ex ey ez x y z half height", battle units): how much of an upright picture standing at
 * (x, y, z) of the game's own stage (moved with the foe's slot as the battle does), `half` to each side and `height` tall, the placed map hides from an eye.  25 lines from the eye to the
 * picture; a line is crossed by a face that is drawn from that side and has a picture there.  Logs the count and the
 * objects in the way. */
void bmap_sight_log(const BmapScene *s)
{
    const char *want = getenv("BMAP_SIGHT");
    static const float own[3] = { 0.5f, 0.4f, 7.0f };       /* the player's own Pokemon */
    float e[3], at[3], mid[3], half, high, side[2], len, clear, near2 = 0.0f, far2 = 0.0f;
    unsigned by[8] = { 0 }, n_by[8] = { 0 };
    int gx, gy, hidden = 0;
    unsigned q;

    if (want == NULL || sscanf(want, "%f %f %f %f %f %f %f %f", &e[0], &e[1], &e[2], &at[0], &at[1], &at[2], &half, &high) != 8) {
        return;
    }
    bmap_battle_warp(at, s->foe_dy, s->foe_dz);
    for (q = 0; q < 3; q++) {
        mid[q] = 0.5f * (own[q] + at[q]);
        near2 += (own[q] - e[q]) * (own[q] - e[q]);
        far2 += (at[q] - e[q]) * (at[q] - e[q]);
    }
    clear = 0.5f * sqrtf(near2 < far2 ? near2 : far2);
    len = sqrtf((at[0] - e[0]) * (at[0] - e[0]) + (at[2] - e[2]) * (at[2] - e[2]));
    side[0] = -(at[2] - e[2]) / len;
    side[1] = (at[0] - e[0]) / len;
    for (gy = 0; gy < 5; gy++) {
        for (gx = -2; gx <= 2; gx++) {
            const float o = half * (float)gx / 2.0f;
            const float d[3] = { at[0] + side[0] * o - e[0], at[1] + high * ((float)gy + 0.5f) / 5.0f - e[1],
                                 at[2] + side[1] * o - e[2] };
            unsigned i, j, obj = 0;
            int hit = 0;

            for (i = 0; i < s->nd && !hit; i++) {
                const BmapDraw *dr = &s->d[i];
                const BmapTexture *t = dr->tex >= 0 && (unsigned)dr->tex < s->nt ? &s->t[dr->tex] : NULL;

                if (dr->billboard || dr->far || dr->alpha < 16 || dr->first + dr->count > s->nv) {
                    continue;
                }
                for (j = dr->first; j + 2 < dr->first + dr->count && !hit; j += 3) {
                    const BmapVertex *v = &s->v[j];
                    const float a[3] = { v[1].x - v[0].x, v[1].y - v[0].y, v[1].z - v[0].z };
                    const float b[3] = { v[2].x - v[0].x, v[2].y - v[0].y, v[2].z - v[0].z };
                    const float r[3] = { e[0] - v[0].x, e[1] - v[0].y, e[2] - v[0].z };
                    const float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
                    const float det = -(d[0] * n[0] + d[1] * n[1] + d[2] * n[2]);
                    float c[3], u, w, h;

                    if (fabsf(det) < 1e-6f || (dr->cull == 1 && det < 0.0f) || (dr->cull == 2 && det > 0.0f)) {
                        continue;
                    }
                    h = (r[0] * n[0] + r[1] * n[1] + r[2] * n[2]) / det;
                    if (h < 0.02f || h > 0.98f) {
                        continue;
                    }
                    c[0] = r[1] * d[2] - r[2] * d[1];
                    c[1] = r[2] * d[0] - r[0] * d[2];
                    c[2] = r[0] * d[1] - r[1] * d[0];
                    u = (b[0] * c[0] + b[1] * c[1] + b[2] * c[2]) / det;
                    w = -(a[0] * c[0] + a[1] * c[1] + a[2] * c[2]) / det;
                    if (u < 0.0f || w < 0.0f || u + w > 1.0f) {
                        continue;
                    }
                    if (t != NULL && t->rgba != NULL && t->w > 0 && t->h > 0) {
                        float tu = v[0].u + u * (v[1].u - v[0].u) + w * (v[2].u - v[0].u);
                        float tv = v[0].v + u * (v[1].v - v[0].v) + w * (v[2].v - v[0].v);
                        const int ku = (int)floorf(tu), kv = (int)floorf(tv);
                        int x, y;

                        tu = t->repeat_s ? tu - (float)ku : tu;
                        tv = t->repeat_t ? tv - (float)kv : tv;
                        tu = t->repeat_s && t->flip_s && (ku & 1) ? 1.0f - tu : tu;
                        tv = t->repeat_t && t->flip_t && (kv & 1) ? 1.0f - tv : tv;
                        x = (int)(tu * (float)t->w);
                        y = (int)(tv * (float)t->h);
                        x = x < 0 ? 0 : x >= t->w ? t->w - 1 : x;
                        y = y < 0 ? 0 : y >= t->h ? t->h - 1 : y;
                        if (t->rgba[(y * t->w + x) * 4 + 3] < 128) {
                            continue;
                        }
                    }
                    {
                        const float on[3] = { e[0] + h * d[0], e[1] + h * d[1], e[2] + h * d[2] };

                        if (sight_cleared(e, mid, on, n, clear, BMAP_STEEP(s))) {
                            continue;
                        }
                    }
                    hit = 1;
                    obj = v->obj;
                    if (gx == 0 && gy == 2) {
                        fprintf(stderr, "bmap: sight: the middle is behind draw %u (cull %u alpha %u picture %s) at %.2f %.2f %.2f, %.2f of the way, face %.2f %.2f %.2f\n",
                                i, (unsigned)dr->cull, (unsigned)dr->alpha, t != NULL ? t->name : "-", (double)(e[0] + h * d[0]), (double)(e[1] + h * d[1]),
                                (double)(e[2] + h * d[2]), (double)h, (double)n[0], (double)n[1], (double)n[2]);
                    }
                }
            }
            if (hit) {
                hidden++;
                for (q = 0; q < 8; q++) {
                    if (n_by[q] == 0 || by[q] == obj) {
                        by[q] = obj;
                        n_by[q]++;
                        break;
                    }
                }
            }
        }
    }
    fprintf(stderr, "bmap: sight at %.2f %.2f %.2f, %d of 25 hidden", (double)at[0], (double)at[1], (double)at[2], hidden);
    for (q = 0; q < 8 && n_by[q] > 0; q++) {
        fprintf(stderr, " %08X:%u", by[q], n_by[q]);
    }
    fputc('\n', stderr);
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
