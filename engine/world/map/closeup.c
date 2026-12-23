/*
 * engine/world/map/closeup.c -- the wide backgrounds of N's close-up (#99).
 *
 * The game's close-up (ov082 fld_faceup.c) is a blurred picture of the DS
 * screen's size with N drawn over it on a layer of its own.  Its three
 * pictures show places the game has as models: 0 the Ferris Wheel, with the
 * models of its ride (a/1/6/0), 1 the hall of N's Castle (zone 278), 2 the
 * same hall in white light.  Here each is drawn once from those models, four
 * DS screens' heights wide, blurred, and kept in the remade models' store:
 * the game then only shows a finished picture.
 *
 * The places and the lenses are matched to the game's pictures by eye and by
 * a search (level cameras, the picture slid up or down); so are the light
 * that spills over in 1 and the white of 2, which are not in the models.
 */

#include "map.h"

#define CW BMAP_CLOSEUP_W
#define CH BMAP_CLOSEUP_H
#define VERSION 1u                      /* another number: the kept pictures are made again */

typedef struct {
    float x, y, z;                      /* the eye; it looks north, level */
    float fovy;                         /* degrees, over the DS screen's height */
    float slide;                        /* the picture moved down, in heights */
    float scale;                        /* the models' own unit to the eye's */
} View;

static const View k_view[BMAP_CLOSEUPS] = {
    { 0.0f, 35.1f, 146.5f, 28.2f, -0.03f, 20.0f },
    { 264.0f, 75.0f, 800.0f, 14.2f, -0.06f, 1.0f },
    { 264.0f, 75.0f, 800.0f, 18.5f, -0.05f, 1.0f },
};
#define HALL_ZONE 278u

typedef struct { float x, y, z, u, v, r, g, b; } Corner;

static Corner between(const Corner *a, const Corner *b, float t)
{
    Corner o;

    o.x = a->x + (b->x - a->x) * t;
    o.y = a->y + (b->y - a->y) * t;
    o.z = a->z + (b->z - a->z) * t;
    o.u = a->u + (b->u - a->u) * t;
    o.v = a->v + (b->v - a->v) * t;
    o.r = a->r + (b->r - a->r) * t;
    o.g = a->g + (b->g - a->g) * t;
    o.b = a->b + (b->b - a->b) * t;
    return o;
}

static int texel_at(float t, int n, int repeat, int flip)
{
    int i = (int)floorf(t * (float)n), m;

    if (!repeat) {
        return i < 0 ? 0 : i >= n ? n - 1 : i;
    }
    m = ((i % (2 * n)) + 2 * n) % (2 * n);
    return m < n ? m : flip ? 2 * n - 1 - m : m - n;
}

/* One triangle in front of the eye, into the picture (floats, RGB) and its depths (1 / distance). */
static void fill(float *img, float *zb, const Corner c[3], float k, float mid, const BmapTexture *t, int cull)
{
    float X[3], Y[3], w[3], area;
    int i, x, y, x0, x1, y0, y1;

    for (i = 0; i < 3; i++) {
        w[i] = 1.0f / c[i].z;
        X[i] = 0.5f * CW + k * c[i].x * w[i];
        Y[i] = mid - k * c[i].y * w[i];
    }
    area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
    if (fabsf(area) < 1e-6f || (cull == 1 && area > 0.0f) || (cull == 2 && area < 0.0f)) {
        return;
    }
    x0 = (int)fmaxf(fminf(fminf(X[0], X[1]), X[2]), 0.0f);
    y0 = (int)fmaxf(fminf(fminf(Y[0], Y[1]), Y[2]), 0.0f);
    x1 = (int)fminf(fmaxf(fmaxf(X[0], X[1]), X[2]) + 1.0f, (float)CW);
    y1 = (int)fminf(fmaxf(fmaxf(Y[0], Y[1]), Y[2]) + 1.0f, (float)CH);
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const float px = (float)x + 0.5f - X[0], py = (float)y + 0.5f - Y[0];
            const float b = (px * (Y[2] - Y[0]) - (X[2] - X[0]) * py) / area;
            const float g = ((X[1] - X[0]) * py - px * (Y[1] - Y[0])) / area;
            const float a = 1.0f - b - g;
            const float iz = a * w[0] + b * w[1] + g * w[2];
            float q[3], col[3], alpha = 1.0f, *o = &img[(y * CW + x) * 3];

            if (a < 0.0f || b < 0.0f || g < 0.0f || iz <= zb[y * CW + x] * 1.0001f) {
                continue;
            }
            q[0] = a * w[0] / iz;
            q[1] = b * w[1] / iz;
            q[2] = g * w[2] / iz;
            col[0] = q[0] * c[0].r + q[1] * c[1].r + q[2] * c[2].r;
            col[1] = q[0] * c[0].g + q[1] * c[1].g + q[2] * c[2].g;
            col[2] = q[0] * c[0].b + q[1] * c[1].b + q[2] * c[2].b;
            if (t != NULL && t->rgba != NULL) {
                const int tx = texel_at(q[0] * c[0].u + q[1] * c[1].u + q[2] * c[2].u, t->w, t->repeat_s, t->flip_s);
                const int ty = texel_at(q[0] * c[0].v + q[1] * c[1].v + q[2] * c[2].v, t->h, t->repeat_t, t->flip_t);
                const unsigned char *p = &t->rgba[(ty * t->w + tx) * 4];

                alpha = (float)p[3] / 255.0f;
                for (i = 0; i < 3; i++) {
                    col[i] *= (float)p[i] / 255.0f;
                }
            }
            if (alpha <= 0.3f) {
                continue;
            }
            for (i = 0; i < 3; i++) {
                o[i] += (col[i] - o[i]) * alpha;
            }
            zb[y * CW + x] = iz;
        }
    }
}

static int draw_scene(const BmapScene *s, const View *e, float *img)
{
    const float k = 0.5f * CH / tanf(e->fovy * 3.14159265f / 360.0f), mid = CH * (0.5f + e->slide), nearest = 1.0f;
    float *zb = (float *)calloc((size_t)CW * CH, sizeof *zb);
    unsigned d, v;
    int pass, i;

    if (zb == NULL) {
        return -1;
    }
    for (v = 0; v < (unsigned)CW * CH; v++) {
        for (i = 0; i < 3; i++) {
            img[v * 3u + (unsigned)i] = (float)s->clear[i];
        }
    }
    for (pass = 0; pass < 2; pass++) {
        for (d = 0; d < s->nd; d++) {
            const BmapDraw *dr = &s->d[d];
            const BmapTexture *t = dr->tex >= 0 && (unsigned)dr->tex < s->nt ? &s->t[dr->tex] : NULL;

            if (dr->billboard || (dr->translucent != 0) != pass) {
                continue;
            }
            for (v = dr->first; v + 3u <= dr->first + dr->count && v + 3u <= s->nv; v += 3u) {
                Corner c[3], poly[4];
                int n = 0;

                for (i = 0; i < 3; i++) {
                    const BmapVertex *p = &s->v[v + (unsigned)i];

                    c[i].x = p->x * e->scale - e->x;
                    c[i].y = p->y * e->scale - e->y;
                    c[i].z = e->z - p->z * e->scale;
                    c[i].u = p->u;
                    c[i].v = p->v;
                    c[i].r = (float)p->r;
                    c[i].g = (float)p->g;
                    c[i].b = (float)p->b;
                }
                for (i = 0; i < 3; i++) {       /* cut at the near plane: 4 corners at most */
                    const Corner *a = &c[i], *b = &c[(i + 1) % 3];

                    if (a->z >= nearest) {
                        poly[n++] = *a;
                    }
                    if ((a->z >= nearest) != (b->z >= nearest)) {
                        poly[n++] = between(a, b, (nearest - a->z) / (b->z - a->z));
                    }
                }
                for (i = 1; i + 1 < n; i++) {
                    const Corner tri[3] = { poly[0], poly[i], poly[i + 1] };

                    fill(img, zb, tri, k, mid, t, dr->cull);
                }
            }
        }
    }
    free(zb);
    return 0;
}

/* A Gaussian blur of the picture, the edge's pixels going on past it.  Returns 0, or -1 with no memory. */
static int blur(float *img, float sigma)
{
    float w[64], sum = 0.0f;
    float *line = (float *)malloc((size_t)(CW > CH ? CW : CH) * 3u * sizeof *line);
    int r = (int)ceilf(sigma * 3.0f), dir, i, j, k, c;

    if (line == NULL) {
        return -1;
    }
    r = r > 63 ? 63 : r;
    for (i = 0; i <= r; i++) {
        w[i] = expf(-(float)(i * i) / (2.0f * sigma * sigma));
        sum += i == 0 ? w[i] : 2.0f * w[i];
    }
    for (dir = 0; dir < 2; dir++) {
        const int n = dir ? CH : CW, m = dir ? CW : CH;
        const size_t step = dir ? (size_t)CW * 3u : 3u, next = dir ? 3u : (size_t)CW * 3u;

        for (j = 0; j < m; j++) {
            float *row = img + (size_t)j * next;

            for (i = 0; i < n; i++) {
                for (c = 0; c < 3; c++) {
                    line[i * 3 + c] = row[(size_t)i * step + (size_t)c];
                }
            }
            for (i = 0; i < n; i++) {
                for (c = 0; c < 3; c++) {
                    float a = line[i * 3 + c] * w[0];

                    for (k = 1; k <= r; k++) {
                        a += w[k] * (line[(i - k < 0 ? 0 : i - k) * 3 + c] + line[(i + k >= n ? n - 1 : i + k) * 3 + c]);
                    }
                    row[(size_t)i * step + (size_t)c] = a / sum;
                }
            }
        }
    }
    free(line);
    return 0;
}

/* Picture 1: what is brighter than 150 in every colour spills over. */
static int spill(float *img)
{
    float *glow = (float *)malloc((size_t)CW * CH * 3u * sizeof *glow);
    int i, c, rc;

    if (glow == NULL) {
        return -1;
    }
    for (i = 0; i < CW * CH; i++) {
        const float *p = &img[i * 3];
        const float g = fminf(fmaxf((fminf(fminf(p[0], p[1]), p[2]) - 150.0f) * 1.1f, 0.0f), 255.0f);

        for (c = 0; c < 3; c++) {
            glow[i * 3 + c] = g;
        }
    }
    rc = blur(glow, CH * 0.0222f);
    for (i = 0; rc == 0 && i < CW * CH * 3; i++) {
        img[i] = 255.0f - (255.0f - img[i]) * (255.0f - fminf(glow[i] * 1.5f, 255.0f)) / 255.0f;
    }
    free(glow);
    return rc;
}

/* Picture 2: white in the middle, the hall's shades in the game picture's olive toward the sides. */
static void white_out(float *img)
{
    static const float ink[3] = { 128.0f, 136.0f, 112.0f };
    int x, y, c;

    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            float *p = &img[(y * CW + x) * 3];
            /* (distances as parts of a 16:9 window's width) */
            const float side = fabsf((float)x + 0.5f - 0.5f * CW) / (CH * 16.0f / 9.0f);
            const float far = fminf(fmaxf((side - 0.26f) / 0.24f, 0.0f), 1.0f);
            const float dark = 1.0f - (p[0] + p[1] + p[2]) / 765.0f;

            for (c = 0; c < 3; c++) {
                p[c] = 255.0f - (255.0f - ink[c]) * dark * 1.15f * far;
            }
        }
    }
}

/* The Ferris Wheel's ride: the ground in spring, the sky, the gondolas, the wheel. */
static int wheel_scene(BmapScene *s)
{
    static const unsigned char member[4] = { 65, 71, 76, 78 };
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    Blob b[4];
    Model md[4];
    int i, made = 0, rc = c != NULL ? 0 : -1;

    memset(b, 0, sizeof b);
    memset(md, 0, sizeof md);
    memset(s, 0, sizeof *s);
    if (rc == 0) {
        lights_fixed(&c->lights);
        c->obj = 1;
        g_bmap_done = NULL;
    }
    for (i = 0; i < 4 && rc == 0; i++) {
        const Aff base = aff_identity();
        char key[16];

        snprintf(key, sizeof key, "close%u", member[i]);
        if (bmap_arc_load(c, "a/1/6/0", member[i], &b[i]) != 0 || bmap_model_parse(bb_of(&b[i]), &md[i]) != 0) {
            rc = -1;
            break;
        }
        made = i + 1;
        rc = bmap_add_model(c, &md[i], key, bb_of(&b[i]), &base, 2, NULL);
    }
    if (rc == 0) {
        rc = bmap_finish(c, s);
    }
    if (rc == 0) {
        s->t = c->tex;                  /* (the scene's from here on) */
        s->nt = (unsigned)c->ntex;
        c->tex = NULL;
    }
    for (i = 0; i < 4; i++) {
        if (i < made) {
            model_free(&md[i]);
        }
        blob_free(&b[i]);
    }
    if (c != NULL) {
        bmap_ctx_free(c);
    }
    return rc;
}

static int hall_scene(BmapScene *s)
{
    bmap_set_wfbc(NULL);
    bmap_set_field_matrix(NULL);
    bmap_set_rider(0.0f, 0.0f, 0.0f, 0);
    bmap_set_weather(-1);
    bmap_live_set(0xFFFFFFFFu, NULL, 0);
    return bmap_build(s, HALL_ZONE, 264.0f, 232.0f, 0, 12, 0);
}

unsigned char *bmap_closeup_draw(int which)
{
    BmapScene s;
    float *img = NULL;
    unsigned char *out = NULL;
    int i, rc;

    if (which < 0 || which >= BMAP_CLOSEUPS) {
        return NULL;
    }
    rc = which == 0 ? wheel_scene(&s) : hall_scene(&s);
    if (rc != 0) {
        return NULL;
    }
    img = (float *)malloc((size_t)CW * CH * 3u * sizeof *img);
    if (img != NULL && draw_scene(&s, &k_view[which], img) == 0) {
        rc = which == 1 ? spill(img) : 0;
        rc = rc == 0 ? blur(img, CH * (which == 2 ? 0.0194f : 0.0139f)) : rc;
        if (rc == 0) {
            if (which == 2) {
                white_out(img);
            }
            out = (unsigned char *)malloc((size_t)CW * CH * 4u);
        }
    }
    for (i = 0; out != NULL && i < CW * CH; i++) {
        int c;

        for (c = 0; c < 3; c++) {
            out[i * 4 + c] = (unsigned char)(fminf(fmaxf(img[i * 3 + c], 0.0f), 255.0f) + 0.5f);
        }
        out[i * 4 + 3] = 255;
    }
    free(img);
    bmap_free(&s);
    return out;
}

/* ---- kept in the store: closeup<n>.pic, "CUP1", the version, the size, RGB ---- */

static int head_of(u32 head[4])
{
    memcpy(head, "CUP1", 4);
    head[1] = VERSION;
    head[2] = CW;
    head[3] = CH;
    return (int)(4u * sizeof head[0]);
}

static int pic_path(int which, char *path, size_t n)
{
    char name[24];

    snprintf(name, sizeof name, "closeup%d.pic", which);
    return which >= 0 && which < BMAP_CLOSEUPS ? bmap_store_file(name, path, n) : -1;
}

int bmap_closeup_kept(int which)
{
    char path[720];
    u32 want[4], head[4] = { 0 };
    FILE *f;
    int ok;

    if (pic_path(which, path, sizeof path) != 0 || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    ok = fread(head, 1, sizeof head, f) == (size_t)head_of(want) && memcmp(head, want, sizeof want) == 0
         && fseek(f, 0, SEEK_END) == 0 && ftell(f) == (long)sizeof head + (long)CW * CH * 3;
    fclose(f);
    return ok;
}

int bmap_closeup_make(int which)
{
    char path[720], part[730];
    unsigned char *pic;
    u32 head[4];
    FILE *f;
    int i, ok;

    if (bmap_closeup_kept(which)) {
        return 0;
    }
    if (pic_path(which, path, sizeof path) != 0 || (pic = bmap_closeup_draw(which)) == NULL) {
        return -1;
    }
    for (i = 0; i < CW * CH; i++) {     /* RGBA to RGB in place */
        memmove(&pic[i * 3], &pic[i * 4], 3);
    }
    snprintf(part, sizeof part, "%s.part", path);
    f = fopen(part, "wb");
    ok = f != NULL && fwrite(head, 1, (size_t)head_of(head), f) == sizeof head
         && fwrite(pic, 3, (size_t)CW * CH, f) == (size_t)CW * CH;
    if (f != NULL) {
        ok = fclose(f) == 0 && ok;
    }
    free(pic);
    if (ok) {
        remove(path);
        ok = rename(part, path) == 0;
    }
    if (!ok) {
        remove(part);
    }
    return ok ? 0 : -1;
}

unsigned char *bmap_closeup_load(int which)
{
    char path[720];
    unsigned char *pic;
    FILE *f;
    int i;

    if (!bmap_closeup_kept(which) || pic_path(which, path, sizeof path) != 0 || (f = fopen(path, "rb")) == NULL) {
        return NULL;
    }
    pic = (unsigned char *)malloc((size_t)CW * CH * 4u);
    if (pic != NULL
        && (fseek(f, (long)(4u * sizeof(u32)), SEEK_SET) != 0 || fread(pic, 3, (size_t)CW * CH, f) != (size_t)CW * CH)) {
        free(pic);
        pic = NULL;
    }
    fclose(f);
    for (i = CW * CH - 1; pic != NULL && i >= 0; i--) {
        const unsigned char r = pic[i * 3], g = pic[i * 3 + 1], b = pic[i * 3 + 2];

        pic[i * 4] = r;
        pic[i * 4 + 1] = g;
        pic[i * 4 + 2] = b;
        pic[i * 4 + 3] = 255;
    }
    return pic;
}
