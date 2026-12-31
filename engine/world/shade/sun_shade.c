/*
 * sun_shade.c -- see sun_shade.h.  Only + - * / and sqrt on doubles, so every
 * machine gives the same bytes (build with -ffp-contract=off, and with SSE2 on
 * 32-bit x86).
 */
#include "sun_shade.h"

#include <math.h>
#include <string.h>

#include "inflate.h"

#define HEAD  20u
#define ENTRY 28u
#define ROW   32u
#define FUR   24u
#define ROWS  85u
#define SUNS  4096u

/* The battle's camera looks down by 12.476 degrees. */
static const double k_tilt_c = 0.9763865834804926, k_tilt_s = 0.2160306450466949;

typedef struct Dot {
    double x, y, z, o; /* fur: place from the shape's middle in x and y */
} Dot;

typedef struct Fur {
    double w, deep, cx, cy, rx, ry;
} Fur;

typedef struct Set {
    uint32_t keys, dots;
    const uint8_t *key;
    uint16_t *at;
    uint8_t *row;
    Dot *dot;
} Set;

struct SunSide {
    uint32_t n, rows, furs, sets;
    int now; /* the set in use, -1: none */
    SunPen pen[ROWS * 3];
    double e0[ROWS], e1[ROWS];
    uint8_t fur[ROWS], fixed[ROWS];
    Fur *f;
    Set *set;
    uint16_t *place;
    uint8_t *row, *row0;
    Dot *dot, *dot0;
    uint32_t suns, step;      /* a side with a table: how many suns, bytes of a dot */
    const uint8_t *sun, *table;
};

typedef struct In {
    const uint8_t *p;
    size_t n, at;
    int bad;
} In;

typedef struct Mem {
    uint8_t *p;
    size_t n, at;
} Mem;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t rd64(const uint8_t *p)
{
    return (uint64_t)rd32(p) | (uint64_t)rd32(p + 4) << 32;
}

static int rd16s(const uint8_t *p)
{
    const int v = p[0] | p[1] << 8;

    return v >= 32768 ? v - 65536 : v;
}

static double tenth(const uint8_t *p)
{
    const uint32_t v = rd32(p);

    return (v & 0x80000000u ? -(double)(0u - v) : (double)v) / 10000.0;
}

static const uint8_t *take(In *in, size_t n)
{
    const uint8_t *p = in->p + in->at;

    if (in->bad || n > in->n - in->at) {
        in->bad = 1;
        return NULL;
    }
    in->at += n;
    return p;
}

static void *room(Mem *m, size_t n)
{
    void *p = m->at <= m->n && n <= m->n - m->at ? m->p + m->at : NULL;

    m->at += (n + 7u) & ~(size_t)7u;
    return p;
}

int sun_open(SunFile *f, const uint8_t *p, size_t size)
{
    static const uint8_t magic[8] = { 'B', 'W', 'S', 'U', 'N', 0, 1, 0 };
    uint32_t i;

    memset(f, 0, sizeof *f);
    if (size < HEAD || size > 0x7FFFFFFFu || memcmp(p, magic, 8) != 0 || rd32(p + 12) != size) {
        return SUN_BAD;
    }
    if (rd32(p + 8) > (size - HEAD) / ENTRY || bw_crc32(0, p + HEAD, size - HEAD) != rd32(p + 16)) {
        return SUN_BAD;
    }
    for (i = 0; i < rd32(p + 8); i++) {
        const uint8_t *e = p + HEAD + i * ENTRY;

        if (rd32(e + 12) > size || rd32(e + 20) > size - rd32(e + 12) || rd32(e + 16) > 0x400000u
            || rd32(e + 24) > 0x400000u) {
            return SUN_BAD;
        }
    }
    f->p = p;
    f->size = (uint32_t)size;
    f->sides = rd32(p + 8);
    return SUN_OK;
}

int sun_find(const SunFile *f, uint64_t files_sum, uint32_t colours_sum)
{
    uint32_t lo = 0, hi = f->sides, i;

    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;

        if (rd64(f->p + HEAD + mid * ENTRY) < files_sum) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    for (i = lo; i < f->sides && rd64(f->p + HEAD + i * ENTRY) == files_sum; i++) {
        if (rd32(f->p + HEAD + i * ENTRY + 8) == colours_sum) {
            return (int)i;
        }
    }
    return i == lo + 1u ? (int)lo : -1;
}

/* n numbers of `bytes` bytes, high planes first, each plane as differences */
static void planes(In *in, uint32_t n, int bytes, uint32_t *v)
{
    int b;

    memset(v, 0, n * sizeof *v);
    for (b = 0; b < bytes; b++) {
        const uint8_t *p = take(in, n);
        uint8_t was = 0;
        uint32_t i;

        if (p == NULL) {
            return;
        }
        for (i = 0; i < n; i++) {
            was = (uint8_t)(was + p[i]);
            v[i] = v[i] << 8 | was;
        }
    }
}

/* the numbers of n dots whose rows (+ 1) are known */
static void numbers(In *in, const SunSide *s, uint32_t n, const uint8_t *row, Dot *dot, uint32_t *v)
{
    int fur, k;

    memset(dot, 0, n * sizeof *dot);
    for (fur = 0; fur < 2; fur++) {
        uint32_t i, m = 0;

        for (i = 0; i < n; i++) {
            m += row[i] != 0 && !s->fixed[row[i] - 1] && (s->fur[row[i] - 1] != 0) == fur;
        }
        for (k = 0; k < 3; k++) {
            uint32_t j = 0;

            planes(in, m, fur && k == 2 ? 3 : 2, v);
            if (in->bad) {
                return;
            }
            for (i = 0; i < n; i++) {
                if (row[i] != 0 && !s->fixed[row[i] - 1] && (s->fur[row[i] - 1] != 0) == fur) {
                    const double q = (double)v[j++];

                    if (k == 2) {
                        dot[i].o = q * (fur ? 5.0 / 16777215.0 : 5.0 / 65535.0) - 4.0;
                    } else if (k == 0) {
                        dot[i].x = q;
                    } else {
                        dot[i].y = q;
                    }
                }
            }
        }
    }
    for (k = 0; k < (int)n; k++) {
        Dot *d = &dot[k];

        if (row[k] == 0 || s->fixed[row[k] - 1]) {
            continue;
        }
        if (s->fur[row[k] - 1] != 0) {
            const Fur *f = &s->f[s->fur[row[k] - 1] - 1];

            d->x = d->x / 256.0 - f->cx;
            d->y = d->y / 256.0 - f->cy;
        } else {
            double x = (d->x - 8191.0) / 8191.0, y = (d->y - 8191.0) / 8191.0, z, t, r;

            z = 1.0 - (x < 0 ? -x : x) - (y < 0 ? -y : y);
            t = z < 0 ? -z : 0.0;
            x -= x >= 0 ? t : -t;
            y -= y >= 0 ? t : -t;
            r = sqrt(x * x + y * y + z * z);
            d->x = x / r;
            d->y = y / r;
            d->z = z / r;
        }
    }
}

/* the row (+ 1) of a dot of the sheet, told by its rank among its colour's rows */
static int row_of(const uint8_t *const list[16], const uint8_t *texels, uint32_t i, int rank)
{
    const uint8_t *l = list[texels[i >> 1] >> ((i & 1u) * 4u) & 15];

    return l == NULL || rank > l[0] ? -1 : rank == 0 ? 0 : l[rank] + 1;
}

/* The table of a record that has one.  It stays in the unpacked record. */
static int tones(SunSide *s, In *in)
{
    const uint8_t *p = take(in, 4);

    if (p == NULL || (s->suns = rd32(p)) == 0 || s->suns > SUNS) {
        return SUN_BAD;
    }
    s->step = (s->suns + 3u) / 4u;
    s->sun = take(in, s->suns * 6u);
    s->table = take(in, s->n * s->step);
    return in->bad ? SUN_BAD : SUN_OK;
}

/* Reads a record. */
static int load(SunSide *s, In *in, Mem *m, const uint8_t *texels, uint32_t *v)
{
    const uint8_t *p = take(in, 4), *r, *list[16];
    uint32_t i, j, sets, table, n = 0;

    if (p == NULL || p[0] > ROWS || p[3] > 1) {
        return SUN_BAD;
    }
    table = p[3];
    s->rows = p[0];
    s->furs = p[1];
    s->sets = sets = p[2];
    s->now = -1;
    if ((r = take(in, s->rows * ROW)) == NULL) {
        return SUN_BAD;
    }
    for (i = 0; i < s->rows; i++, r += ROW) {
        for (j = 0; j < 3; j++) {
            SunPen *q = &s->pen[i * 3 + j];

            memcpy(q, r + j * 8, 7);
            if (q->a > 15 || q->b > 15 || q->w > 64) {
                return SUN_BAD;
            }
        }
        s->e0[i] = rd16s(r + 24) / 10000.0;
        s->e1[i] = rd16s(r + 26) / 10000.0;
        s->fur[i] = r[28];
        s->fixed[i] = r[29];
        if (r[28] > s->furs) {
            return SUN_BAD;
        }
    }
    s->f = (Fur *)room(m, s->furs * sizeof(Fur));
    s->set = (Set *)room(m, sets * sizeof(Set));
    if (m->at > m->n) {
        return SUN_SMALL;
    }
    if ((r = take(in, s->furs * FUR)) == NULL) {
        return SUN_BAD;
    }
    for (i = 0; i < s->furs; i++, r += FUR) {
        Fur *f = &s->f[i];

        f->w = tenth(r);
        f->deep = tenth(r + 4);
        f->cx = tenth(r + 8);
        f->cy = tenth(r + 12);
        f->rx = tenth(r + 16);
        f->ry = tenth(r + 20);
        if (!(f->w > 0 && f->rx > 0 && f->ry > 0)) {
            return SUN_BAD;
        }
    }
    list[0] = NULL;
    for (i = 1; i < 16; i++) {
        if ((list[i] = take(in, 1)) == NULL || (r = take(in, list[i][0])) == NULL) {
            return SUN_BAD;
        }
        for (j = 0; j < list[i][0]; j++) {
            if (r[j] >= s->rows) {
                return SUN_BAD;
            }
        }
    }
    if ((p = take(in, 4)) == NULL || (s->n = rd32(p)) > SUN_TEXELS || (r = take(in, s->n)) == NULL) {
        return SUN_BAD;
    }
    s->place = (uint16_t *)room(m, s->n * sizeof(uint16_t));
    s->row = (uint8_t *)room(m, s->n);
    s->dot = (Dot *)room(m, s->n * sizeof(Dot));
    s->row0 = sets ? (uint8_t *)room(m, s->n) : s->row;
    s->dot0 = sets ? (Dot *)room(m, s->n * sizeof(Dot)) : s->dot;
    if (m->at > m->n) {
        return SUN_SMALL;
    }
    for (i = 0; i < SUN_TEXELS; i++) {
        if ((texels[i >> 1] >> ((i & 1u) * 4u) & 15) != 0) {
            if (n == s->n) {
                return SUN_OTHER;
            }
            s->place[n++] = (uint16_t)i;
        }
    }
    if (n != s->n) {
        return SUN_OTHER;
    }
    for (i = 0; i < s->n; i++) {
        const int row = row_of(list, texels, s->place[i], r[i]);

        if (row < 0) {
            return SUN_BAD;
        }
        s->row[i] = (uint8_t)row;
    }
    numbers(in, s, s->n, s->row, s->dot, v);
    if (in->bad) {
        return SUN_BAD;
    }
    if (sets) {
        memcpy(s->row0, s->row, s->n);
        memcpy(s->dot0, s->dot, s->n * sizeof(Dot));
    }
    for (i = 0; i < sets; i++) {
        Set *t = &s->set[i];

        if ((p = take(in, 8)) == NULL) {
            return SUN_BAD;
        }
        t->keys = rd32(p);
        t->dots = rd32(p + 4);
        if (t->keys > in->n / 8u || t->dots > s->n || (p = take(in, t->keys * 8u)) == NULL) {
            return SUN_BAD;
        }
        t->key = p;
        t->at = (uint16_t *)room(m, t->dots * sizeof(uint16_t));
        t->row = (uint8_t *)room(m, t->dots);
        t->dot = (Dot *)room(m, t->dots * sizeof(Dot));
        if (m->at > m->n) {
            return SUN_SMALL;
        }
        planes(in, t->dots, 2, v);
        if (in->bad || (r = take(in, t->dots)) == NULL) {
            return SUN_BAD;
        }
        for (j = 0; j < t->dots; j++) {
            const int row = v[j] < s->n ? row_of(list, texels, s->place[v[j]], r[j]) : -1;

            if (row <= 0) {
                return SUN_BAD;
            }
            t->at[j] = (uint16_t)v[j];
            t->row[j] = (uint8_t)row;
        }
        numbers(in, s, t->dots, t->row, t->dot, v);
    }
    if (!in->bad && table && tones(s, in) != SUN_OK) {
        return SUN_BAD;
    }
    return in->bad || in->at != in->n ? SUN_BAD : SUN_OK;
}

size_t sun_side_size(const SunFile *f, int side)
{
    const uint8_t *e;

    if (side < 0 || (uint32_t)side >= f->sides) {
        return 0;
    }
    e = f->p + HEAD + (uint32_t)side * ENTRY;
    return sizeof(SunSide) + rd32(e + 16) + SUN_TEXELS * sizeof(uint32_t) + rd32(e + 24) * (sizeof(Dot) + 3u)
           + 255u * (sizeof(Set) + sizeof(Fur) + 24u) + 128u;
}

int sun_side(SunSide **out, const SunFile *f, int side, const uint8_t *texels, void *mem, size_t size)
{
    const uint8_t *e;
    uint8_t *raw;
    uint32_t *v;
    SunSide *s;
    Mem m;
    In in;
    int rc;

    *out = NULL;
    if (side < 0 || (uint32_t)side >= f->sides) {
        return SUN_BAD;
    }
    e = f->p + HEAD + (uint32_t)side * ENTRY;
    m.p = (uint8_t *)mem;
    m.n = size;
    m.at = 0;
    s = (SunSide *)room(&m, sizeof *s);
    raw = (uint8_t *)room(&m, rd32(e + 16));
    v = (uint32_t *)room(&m, SUN_TEXELS * sizeof *v);
    if (mem == NULL || s == NULL || raw == NULL || v == NULL) {
        return SUN_SMALL;
    }
    memset(s, 0, sizeof *s);
    if (bw_inflate(f->p + rd32(e + 12), rd32(e + 20), raw, rd32(e + 16), NULL) != BW_INFLATE_OK) {
        return SUN_BAD;
    }
    in.p = raw;
    in.n = rd32(e + 16);
    in.at = 0;
    in.bad = 0;
    rc = load(s, &in, &m, texels, v);
    if (rc == SUN_OK) {
        *out = s;
    }
    return rc;
}

int sun_poses(const SunSide *s)
{
    return (int)s->sets;
}

void sun_pose(SunSide *s, uint64_t key)
{
    uint32_t i, j;
    int want = -1;

    for (i = 0; i < s->sets && want < 0; i++) {
        for (j = 0; j < s->set[i].keys; j++) {
            if (rd64(s->set[i].key + j * 8u) == key) {
                want = (int)i;
                break;
            }
        }
    }
    if (want == s->now) {
        return;
    }
    if (s->now >= 0) {
        const Set *t = &s->set[s->now];

        for (j = 0; j < t->dots; j++) {
            s->row[t->at[j]] = s->row0[t->at[j]];
            s->dot[t->at[j]] = s->dot0[t->at[j]];
        }
    }
    if (want >= 0) {
        const Set *t = &s->set[want];

        for (j = 0; j < t->dots; j++) {
            s->row[t->at[j]] = t->row[j];
            s->dot[t->at[j]] = t->dot[j];
        }
    }
    s->now = want;
}

static double whole(double v) /* floor, for small numbers */
{
    const double t = (double)(int)v;

    return t > v ? t - 1.0 : t;
}

/* A shape covered in tufts: steps across the light, each its own depth, on a
 * ball. */
static double tuft(const Fur *f, const Dot *d, const double l[3], double u0, double u1)
{
    const double v = (d->y * u0 - d->x * u1) / f->w + .25, k = whole(v), half = v - k - .5;
    const int odd = (((int)k * 2) % 3 + 3) % 3;
    const double z = f->deep * (1.0 + .3 * (odd - 1)) * (1.0 - 2.0 * (half < 0 ? -half : half)) - f->deep / 2.0;
    double a = (d->x + z * u0) / f->rx, b = -(d->y + z * u1) / f->ry, r = sqrt(a * a + b * b);

    r = .985 / (r > 1e-9 ? r : 1e-9);
    if (r < 1.0) {
        a *= r;
        b *= r;
    }
    return a * l[0] + b * l[1] + sqrt(1.0 - a * a - b * b) * l[2];
}

/* The table's sun nearest to d. */
static uint32_t nearest(const SunSide *s, const double d[3])
{
    double most = 0.0;
    uint32_t i, at = 0;

    for (i = 0; i < s->suns; i++) {
        const uint8_t *p = s->sun + i * 6u;
        const double v = rd16s(p) * d[0] + rd16s(p + 2) * d[1] + rd16s(p + 4) * d[2];

        if (i == 0 || v > most) {
            most = v;
            at = i;
        }
    }
    return at;
}

void sun_light(const SunSide *s, const double d[3], uint8_t pen[SUN_TEXELS])
{
    const double len = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    double l[3], flat, u0 = 1.0, u1 = 0.0;
    uint32_t i;

    l[0] = 0.0;
    l[1] = -k_tilt_s;
    l[2] = k_tilt_c;
    if (len > 1e-9) {
        l[0] = d[0] / len;
        l[1] = (d[1] * k_tilt_c - d[2] * k_tilt_s) / len;
        l[2] = (d[1] * k_tilt_s + d[2] * k_tilt_c) / len;
    }
    flat = sqrt(l[0] * l[0] + l[1] * l[1]);
    if (flat > 1e-9) {
        u0 = l[0] / flat;
        u1 = -l[1] / flat;
    }
    memset(pen, SUN_NONE, SUN_TEXELS);
    if (s->suns != 0) {
        const uint32_t sun = nearest(s, d);
        const uint8_t *t = s->table + (sun >> 2);

        for (i = 0; i < s->n; i++) {
            const uint32_t row = s->row[i], tone = t[i * s->step] >> (sun & 3u) * 2u & 3u;

            if (row != 0) {
                pen[s->place[i]] = (uint8_t)((row - 1u) * 3u + (s->fixed[row - 1u] ? 0u : tone > 2u ? 2u : tone));
            }
        }
        return;
    }
    for (i = 0; i < s->n; i++) {
        const uint32_t row = s->row[i];
        const Dot *q = &s->dot[i];
        uint32_t tone = 0;
        double v;

        if (row == 0) {
            continue;
        }
        if (!s->fixed[row - 1]) {
            v = q->o + (s->fur[row - 1] ? tuft(&s->f[s->fur[row - 1] - 1], q, l, u0, u1)
                                        : q->x * l[0] + q->y * l[1] + q->z * l[2]);
            tone = v > s->e0[row - 1] ? 0u : v > s->e1[row - 1] ? 1u : 2u;
        }
        pen[s->place[i]] = (uint8_t)((row - 1) * 3 + tone);
    }
}

void sun_facing(const SunSide *s, float face[SUN_TEXELS][3])
{
    uint32_t i;

    memset(face, 0, SUN_TEXELS * sizeof face[0]);
    for (i = 0; i < SUN_TEXELS; i++) {
        face[i][2] = 1.0f;
    }
    for (i = 0; i < s->n; i++) {
        const uint32_t row = s->row[i];
        const Dot *q = &s->dot[i];
        float *to = face[s->place[i]];

        if (row == 0 || s->fixed[row - 1]) {
            continue;
        }
        if (s->fur[row - 1]) {          /* the ball below the tufts */
            const Fur *f = &s->f[s->fur[row - 1] - 1];
            double a = q->x / f->rx, b = -q->y / f->ry, r = sqrt(a * a + b * b);

            r = .985 / (r > 1e-9 ? r : 1e-9);
            if (r < 1.0) {
                a *= r;
                b *= r;
            }
            to[0] = (float)a;
            to[1] = (float)b;
            to[2] = (float)sqrt(1.0 - a * a - b * b);
        } else {
            to[0] = (float)q->x;
            to[1] = (float)q->y;
            to[2] = (float)q->z;
        }
    }
}

int sun_pens(const SunSide *s, const SunPen **pens)
{
    *pens = s->pen;
    return (int)s->rows * 3;
}

int sun_tone(const SunSide *s, int pen)
{
    return s->fixed[pen / 3] ? SUN_FIXED : pen % 3;
}

int sun_as(int pen, int tone)
{
    return pen - pen % 3 + tone;
}

void sun_colour(const SunPen *p, const uint8_t pal[16][3], uint8_t rgb[3])
{
    int c;

    for (c = 0; c < 3; c++) {
        const int v = (((pal[p->a][c] * (64 - p->w) + pal[p->b][c] * p->w) * p->k + 4096) >> 13) + p->d[c];

        rgb[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
}
