/*
 * engine/world/map/clouds.c -- the cloud layer over an outdoor battle.
 * eidos's own: the field shows no sky.
 */

#include "map.h"

/* The clouds over an outdoor battle: a picture of square cells (white where there is cloud, clear elsewhere), the
 * zone's own pattern, lit by the zone's light at the battle's hour (white at noon, warm at dusk, dim at night).  It
 * is held by a dome round the battle that no draw holds (BmapScene.sky_*): the renderers draw the dome first, each
 * of its pixels reading the picture where its line of sight meets a layer CLOUD_UP over the camera, at that
 * point's place on the map (bmap_sky_uv).  Returns the picture's texture, -1 on a failure, -2 with no ground. */
int bmap_add_clouds(Ctx *c, float px, float pz, unsigned zone)
{
    BmapTexture *nt;
    TexRef *nr;
    float top = -1e30f, tint[3];
    unsigned i, x, y;
    int tex;
    u8 *px8;

    for (i = 0; i < c->nv; i++) {
        const BmapVertex *v = &c->v[i];

        if (fabsf(v->x - px) < 256.0f && fabsf(v->z - pz) < 256.0f && v->y > top) {
            top = v->y;
        }
    }
    if (top < -1e29f) {
        return -2;
    }
    /* the picture */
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
    px8 = (u8 *)malloc(CLOUD_TEX * CLOUD_TEX * 4u);
    if (px8 == NULL) {
        return -1;
    }
    for (y = 0; y < CLOUD_TEX; y++) {
        for (x = 0; x < CLOUD_TEX; x++) {
            const float n = cloud_at((int)x, (int)y, zone);
            u8 *o = px8 + ((size_t)y * CLOUD_TEX + x) * 4u;

            o[0] = o[1] = o[2] = 255;
            o[3] = n > CLOUD_COVER ? 255 : 0;
        }
    }
    tex = (int)c->ntex;
    memset(&c->tex[tex], 0, sizeof c->tex[0]);
    c->tex[tex].w = CLOUD_TEX;
    c->tex[tex].h = CLOUD_TEX;
    c->tex[tex].rgba = px8;
    c->tex[tex].repeat_s = 1;
    c->tex[tex].repeat_t = 1;
    c->texrefs[tex].ent = -1;
    c->texrefs[tex].flags = 0;
    c->ntex++;
    /* the light: the zone's sun and sky at the battle's hour, never darker than a quarter */
    for (i = 0; i < 3u; i++) {
        float l = c->lights.col[0][i] + 0.35f + 0.25f * (float)c->lights.clear[i] / 255.0f;

        tint[i] = l < 0.25f ? 0.25f : l > 1.0f ? 1.0f : l;
    }
    {
        /* the dome: a ball of 12 by 8 faces (its size and place: bmap_place's, round the battle) */
        TriTag tag;
        int a, b, k, q;

        memset(&tag, 0, sizeof tag);
        tag.tex = tex;
        tag.alpha = 26;
        tag.cull = 0;
        tag.translucent = 1;
        tag.far = 1;
        c->obj++;
        for (b = 0; b < 8; b++) {
            for (a = 0; a < 12; a++) {
                float p[4][3];

                for (k = 0; k < 4; k++) {
                    const double lat = (double)(b + (k >> 1)) * 3.14159265358979 / 8.0;
                    const double lon = (double)(a + (k & 1)) * 3.14159265358979 / 6.0;

                    p[k][0] = px + 1000.0f * (float)(sin(lat) * cos(lon));
                    p[k][1] = top + 1000.0f * (float)cos(lat);
                    p[k][2] = pz + 1000.0f * (float)(sin(lat) * sin(lon));
                }
                for (k = 0; k < 2; k++) {
                    static const int tri[2][3] = { { 0, 1, 3 }, { 0, 3, 2 } };
                    BmapVertex bv[3];
                    float wp[3][3];

                    for (q = 0; q < 3; q++) {
                        const float *s = p[tri[k][q]];

                        memset(&bv[q], 0, sizeof bv[q]);
                        bv[q].x = s[0];
                        bv[q].y = s[1];
                        bv[q].z = s[2];
                        bv[q].r = (u8)(255.0f * tint[0]);
                        bv[q].g = (u8)(255.0f * tint[1]);
                        bv[q].b = (u8)(255.0f * tint[2]);
                        bv[q].a = (u8)(26u * 255u / 31u);
                        bv[q].obj = c->obj;
                        wp[q][0] = s[0];
                        wp[q][1] = s[1];
                        wp[q][2] = s[2];
                    }
                    if (bmap_add_tri(c, bv, &tag, (const float (*)[3])wp, 0, 0) != 0) {
                        return -1;
                    }
                }
            }
        }
    }
    return tex;
}
