/*
 * engine/world/shade/sprite.c -- the game's battle sprites and the recipes, read into plain structures.
 */
#include "figure.h"
#include <stdlib.h>
#include <string.h>

void *shade_arena_get(Arena **a, size_t n)
{
    Arena *q = *a, *m;

    n = (n + 63u) & ~(size_t)63u;
    if (q == NULL || n > (size_t)1 << 30) {
        abort(); /* a negative size */
    }
    if (q->at + n > q->cap) {
        /* more than the block holds (its size is measured for each recipe, so this is not expected): a block of its own
         */
        m = (Arena *)malloc(sizeof *m + 64u);
        if (m == NULL) {
            abort();
        }
        memset(m, 0, sizeof *m);
        m->base = (char *)calloc(1, n);
        if (m->base == NULL) {
            abort();
        }
        m->more = q->more;
        q->more = m;
        q->over += n;
        return m->base;
    }
    q->at += n;
    if (q->at > q->most) {
        q->most = q->at;
    }
    return memset(q->base + q->at - n, 0, n);
}

/* `size` bytes for one sheet; NULL when the memory is not there.  stop: set by another thread, the work ends soon
 * after. */
Arena *shade_arena_new(size_t size, const volatile int *stop)
{
    Arena *a = (Arena *)calloc(1, sizeof *a);

    if (a == NULL) {
        return NULL;
    }
    a->base = (char *)malloc(size);
    a->cap = size;
    a->stop = stop;
    if (a->base == NULL) {
        free(a);
        return NULL;
    }
    return a;
}

void shade_arena_free(Arena *a)
{
    while (a != NULL) {
        Arena *n = a->more;
        free(a->base);
        free(a);
        a = n;
    }
}

static u32 r16(const u8 *p)
{
    return p[0] | (u32)p[1] << 8;
}

static u32 r32(const u8 *p)
{
    return r16(p) | r16(p + 2) << 16;
}

static int s16_(const u8 *p)
{
    return (int16_t)r16(p);
}

/* one of the sprite's files, unpacked when it is packed */
static const u8 *member(const ShadeFiles *f, int i, int plain, size_t *len, Arena **a)
{
    const u8 *s = f->f[i].p;
    u32 n;
    u8 *o;
    size_t k = 0;

    *len = f->f[i].n;
    if (plain || (s[0] != 0x10 && s[0] != 0x11)) {
        return s;
    }
    n = r32(s) >> 8;
    o = (u8 *)shade_arena_get(a, n + 16);
    *len = n;
    {
        const int x11 = s[0] == 0x11;
        s += 4;
        if (n == 0) {
            n = r32(s);
            s += 4;
        }
        while (k < n) {
            u8 f = *s++;
            int b;
            for (b = 0; b < 8 && k < n; b++, f <<= 1) {
                if (!(f & 0x80)) {
                    o[k++] = *s++;
                    continue;
                }
                {
                    u32 c, back;
                    if (!x11) {
                        c = (s[0] >> 4) + 3u;
                        back = ((s[0] & 15u) << 8 | s[1]) + 1u;
                        s += 2;
                    } else if (s[0] >> 4 == 0) {
                        c = ((s[0] & 15u) << 4 | s[1] >> 4) + 0x11u;
                        back = ((s[1] & 15u) << 8 | s[2]) + 1u;
                        s += 3;
                    } else if (s[0] >> 4 == 1) {
                        c = ((s[0] & 15u) << 12 | (u32)s[1] << 4 | s[2] >> 4) + 0x111u;
                        back = ((s[2] & 15u) << 8 | s[3]) + 1u;
                        s += 4;
                    } else {
                        c = (s[0] >> 4) + 1u;
                        back = ((s[0] & 15u) << 8 | s[1]) + 1u;
                        s += 2;
                    }
                    while (c-- > 0 && k < n) {
                        o[k] = o[k - back];
                        k++;
                    }
                }
            }
        }
    }
    return o;
}

static void anim(const u8 *d, Seq **out, int *nout, Arena **a)
{
    const u8 *b = d + 24;
    int n = (int)r16(b), i, k;
    Seq *q = (Seq *)shade_arena_get(a, sizeof(Seq) * (size_t)(n + 1));

    for (i = 0; i < n; i++) {
        const u8 *s = b + r32(b + 4) + 16 * i;
        u32 kind = r32(s + 4) & 0xFFFFu;
        q[i].n = (int)r16(s);
        q[i].loop = (int)r16(s + 2);
        q[i].mode = (int)r32(s + 8);
        q[i].fr = (Fr *)shade_arena_get(a, sizeof(Fr) * (size_t)(q[i].n + 1));
        for (k = 0; k < q[i].n; k++) {
            const u8 *e = b + r32(b + 8) + r32(s + 12) + 8 * k, *c = b + r32(b + 12) + r32(e);
            Fr f = {0, 0, 4096, 4096, 0, 0, 0};
            f.ix = (int)r16(c);
            f.n = (int)r16(e + 4);
            if (kind == 1) {
                f.rot = (int)r16(c + 2);
                f.sx = (int)r32(c + 4);
                f.sy = (int)r32(c + 8);
                f.x = s16_(c + 12);
                f.y = s16_(c + 14);
            } else if (kind != 0) {
                f.x = s16_(c + 4);
                f.y = s16_(c + 6);
            }
            q[i].fr[k] = f;
        }
    }
    *out = q;
    *nout = n;
}

void shade_side_read(Side *s, const ShadeFiles *f, Arena **a)
{
    int i, k, x, y;
    size_t n;
    const u8 *d = member(f, SHADE_SHEET, 0, &n, a), *b = d + 24, *px;
    int h, w;

    memset(s, 0, sizeof *s);
    s->ah = 128;
    w = (int)r16(b + 2) * 8;
    px = b + r32(b + 20);
    h = (int)(r32(b + 16) * 2u / (u32)w);
    for (y = 0; y < h && y < 128; y++) {
        for (x = 0; x < w && x < 256; x++) {
            int j = (r32(b + 12) & 0xFFu) ? y * w + x : (y / 8 * (w / 8) + x / 8) * 64 + (y & 7) * 8 + (x & 7);
            s->atlas[y * AW + x] = (u8)(px[j >> 1] >> ((j & 1) * 4) & 15);
        }
    }
    anim(member(f, SHADE_CELL_ANIM, 0, &n, a), &s->cells, &s->ncells, a);
    anim(member(f, SHADE_MULTI_ANIM, 0, &n, a), &s->top, &s->ntop, a);
    d = member(f, SHADE_MULTI_CELL, 0, &n, a);
    b = d + 24;
    s->nmulti = (int)r16(b);
    s->multi = (Multi *)shade_arena_get(a, sizeof(Multi) * (size_t)(s->nmulti + 1));
    for (i = 0; i < s->nmulti; i++) {
        const u8 *q = b + r32(b + 4) + 8 * i;
        Multi *m = &s->multi[i];
        m->cnt = (int)r16(q);
        m->n = (Node *)shade_arena_get(a, sizeof(Node) * (size_t)(m->cnt + 1));
        for (k = 0; k < m->cnt; k++) {
            const u8 *e = b + r32(b + 8) + r32(q + 4) + 8 * k;
            m->n[k].sq = (int)r16(e);
            m->n[k].x = s16_(e + 2);
            m->n[k].y = s16_(e + 4);
        }
    }
    d = member(f, SHADE_HEADER, 1, &n, a);
    s->nhead = (int)r32(d);
    s->head = (int(*)[12])shade_arena_get(a, sizeof(int[12]) * (size_t)(s->nhead + 1));
    for (i = 0; i < s->nhead; i++) {
        for (k = 0; k < 12; k++) {
            s->head[i][k] = (int)r32(d + 12 + 48 * i + 4 * k);
        }
    }
}

static double num(const char **p)
{
    char *e;
    double v = strtod(*p, &e);
    *p = e;
    return v;
}

static int in(const char **p)
{
    return (int)num(p);
}

static List lst(const char **p)
{
    List l;
    int i;
    memset(&l, 0, sizeof l);
    l.n = in(p);
    for (i = 0; i < l.n; i++) {
        l.c[i] = in(p);
    }
    return l;
}

int shade_recipe_read(const char **p, Recipe *r, Arena **a)
{
    int i, k;
    const char *q = *p;

    while (*q == '\n' || *q == ' ') {
        q++;
    }
    if (*q == 0) {
        return 0;
    }
    memset(r, 0, sizeof *r);
    for (i = 0; *q != ' ' && i < 15;) {
        r->key[i++] = *q++;
    }
    *p = q;
    r->back = in(p);
    r->block = in(p);
    r->female = in(p);
    r->engine = in(p);
    r->old = in(p);
    r->gmat = in(p);
    r->gidx = in(p);
    for (i = 0; i < 3; i++) {
        r->A[i] = num(p);
    }
    r->fade = r->engine >= 3 ? 12 : 20;
    r->nr = in(p);
    for (i = 0; i < r->nr; i++) {
        Ramp *m = &r->r[i];
        m->l = in(p);
        m->s = in(p);
        m->ln = in(p);
        m->hi = in(p);
        m->deep = in(p);
        m->mid = in(p);
    }
    r->lines = (u32)num(p);
    r->marks = (u32)num(p);
    r->nfix = in(p);
    r->fix = (Fix *)shade_arena_get(a, sizeof(Fix) * (size_t)(r->nfix + 1));
    for (i = 0; i < r->nfix; i++) {
        Fix *f = &r->fix[i];
        f->x0 = in(p);
        f->y0 = in(p);
        f->x1 = in(p);
        f->y1 = in(p);
        f->mask = (u32)num(p);
        f->kind = in(p);
        f->mat = in(p);
        f->step = in(p);
    }
    r->nglow = in(p);
    r->glow = (Fix *)shade_arena_get(a, sizeof(Fix) * (size_t)(r->nglow + 1));
    for (i = 0; i < r->nglow; i++) {
        Fix *f = &r->glow[i];
        f->x0 = in(p);
        f->y0 = in(p);
        f->x1 = f->x0 + in(p);
        f->y1 = f->y0 + in(p);
        f->mask = (u32)num(p);
    }
    r->nforms = in(p);
    r->forms = (List *)shade_arena_get(a, sizeof(List) * (size_t)(r->nforms + 1));
    for (i = 0; i < r->nforms; i++) {
        r->forms[i] = lst(p);
    }
    r->njoin = in(p);
    r->join = (List *)shade_arena_get(a, sizeof(List) * (size_t)(r->njoin + 1));
    for (i = 0; i < r->njoin; i++) {
        r->join[i] = lst(p);
    }
    r->nsplit = in(p);
    r->split = (int(*)[2])shade_arena_get(a, sizeof(int[2]) * (size_t)(r->nsplit + 1));
    for (i = 0; i < r->nsplit; i++) {
        r->split[i][0] = in(p);
        r->split[i][1] = in(p);
    }
    r->nshape = in(p);
    r->shape = (Shape *)shade_arena_get(a, sizeof(Shape) * (size_t)(r->nshape + 1));
    for (i = 0; i < r->nshape; i++) {
        Shape *s = &r->shape[i];
        s->p = lst(p);
        s->only = lst(p);
        s->m = lst(p);
        if ((s->has_inside = in(p))) {
            for (k = 0; k < 5; k++) {
                s->in[k] = num(p);
            }
        }
        if ((s->has_e = in(p))) {
            for (k = 0; k < 5; k++) {
                s->e[k] = num(p);
            }
        }
        s->tube = in(p);
        s->tuck = num(p);
        s->crease = num(p);
        s->flat = num(p);
        s->more = num(p);
        s->cast = num(p);
        s->egg = num(p);
        s->npuff = in(p);
        s->puff = (double(*)[3])shade_arena_get(a, sizeof(double[3]) * (size_t)(s->npuff + 1));
        for (k = 0; k < s->npuff * 3; k++) {
            s->puff[k / 3][k % 3] = num(p);
        }
        if ((s->has_teeth = in(p))) {
            s->teeth[0] = num(p);
            s->teeth[1] = num(p);
        }
    }
    r->nshine = in(p);
    r->shine = (Shine *)shade_arena_get(a, sizeof(Shine) * (size_t)(r->nshine + 1));
    for (i = 0; i < r->nshine; i++) {
        Shine *s = &r->shine[i];
        int t;
        s->arc = in(p);
        if (s->arc == 2 || s->arc == 31) {
            s->one = s->arc == 31 ? 2 : 1;
            s->arc = 0;
        }
        if (s->arc) {
            for (t = 0; t < 2; t++) {
                s->na[t] = in(p);
                s->pt[t] = (int(*)[2])shade_arena_get(a, sizeof(int[2]) * (size_t)(s->na[t] + 1));
                for (k = 0; k < s->na[t] * 2; k++) {
                    s->pt[t][k / 2][k & 1] = in(p);
                }
            }
        }
        s->turn = num(p);
        for (k = 0; k < 5; k++) {
            s->e[k] = num(p);
        }
        s->col = in(p);
        s->nold = in(p);
        for (k = 0; k < s->nold; k++) {
            s->old[k][0] = in(p);
            s->old[k][1] = in(p);
        }
        s->on = (u32)num(p);
        s->p = lst(p);
        s->n = num(p);
        s->lng = num(p);
        s->clear = (u32)num(p);
        s->gap = in(p);
        s->rim = num(p);
        if ((s->has_x = in(p))) {
            s->x[0] = num(p);
            s->x[1] = num(p);
        }
        if ((s->has_low = in(p))) {
            s->low = num(p);
        }
        s->nslot = in(p);
        s->slot = (int(*)[2])shade_arena_get(a, sizeof(int[2]) * (size_t)(s->nslot + 1));
        for (k = 0; k < s->nslot * 2; k++) {
            s->slot[k / 2][k & 1] = in(p);
        }
        if ((s->has_whole = in(p))) {
            s->whole = (u32)num(p);
        }
    }
    r->notes = r->engine >= 7 ? *p : NULL;
    return 1;
}

void shade_recipe_plain(Recipe *r)
{
    r->nfix = r->nglow = r->nforms = r->njoin = r->nsplit = r->nshape = r->nshine = 0;
    r->notes = NULL;
}

/* the sixteen colours of a sprite, 0 to 1 */
void shade_side_colours(const ShadeFiles *f, double (*pal)[3], Arena **a)
{
    size_t n;
    const u8 *d = member(f, SHADE_PALETTE, 0, &n, a), *c = d + 24 + r32(d + 36);
    int i, k;
    for (i = 0; i < 16; i++) {
        for (k = 0; k < 3; k++) {
            pal[i][k] = (r16(c + 2 * i) >> (5 * k) & 31u) / 31.;
        }
    }
}
