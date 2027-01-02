/*
 * engine/world/map/files.c -- the archives a build reads from, kept open for
 * its length.
 */

#include "map.h"

/* ------------------------------------------------------------------ */
/* G3D containers and dictionaries                                     */
/* ------------------------------------------------------------------ */

int bmap_container_block(Buf d, const char *magic, Buf *out)
{
    u32 count = rd16(d, 0x0E), i;

    for (i = 0; i < count; i++) {
        u32 off = rd32(d, 0x10u + i * 4u), size;
        Buf b = sub(d, off);

        if (b.n >= 8u && memcmp(b.p, magic, 4) == 0) {
            size = rd32(b, 4);
            out->p = b.p;
            out->n = (size == 0u || size > b.n) ? b.n : size;
            return 0;
        }
    }
    return -1;
}

int bmap_dict_parse(Buf b, size_t off, Dict *d)
{
    unsigned count;
    size_t size, subh;

    if (off + 8u > b.n || b.p[off] != 0) {
        return -1;
    }
    count = b.p[off + 1];
    size = rd16(b, off + 2);
    if (rd16(b, off + 4) != 8u || rd16(b, off + 6) != 8u + (count + 1u) * 4u ||
        size < count * 16u) {
        return -1;
    }
    subh = off + 8u + (count + 1u) * 4u;
    d->b = b;
    d->base = off;
    d->count = count;
    d->entry = rd16(b, subh);
    d->rec = subh + 4u;
    d->names = off + size - count * 16u;
    if (d->rec + count * d->entry > b.n || d->names + count * 16u > b.n) {
        return -1;
    }
    return 0;
}

ArcSlot *bmap_arc_get(Ctx *c, const char *path)
{
    unsigned i;

    for (i = 0; i < c->narcs; i++) {
        if (strcmp(c->arcs[i].path, path) == 0) {
            return &c->arcs[i];
        }
    }
    if (c->narcs >= 16u) {
        return NULL;
    }
    snprintf(c->arcs[c->narcs].path, sizeof c->arcs[0].path, "%s", path);
    if (bw_arc_open(&c->arcs[c->narcs].f, path) != 0) {
        return NULL;
    }
    return &c->arcs[c->narcs++];
}

int bmap_arc_load(Ctx *c, const char *path, u32 idx, Blob *out)
{
    ArcSlot *a = bmap_arc_get(c, path);
    long n;

    out->p = NULL;
    out->n = 0;
    if (a == NULL) {
        return -1;
    }
    n = bw_arc_member_size(&a->f, idx);
    if (n <= 0) {
        return -1;
    }
    out->p = (u8 *)malloc((size_t)n);
    if (out->p == NULL) {
        return -1;
    }
    if (bw_arc_read_member(&a->f, idx, out->p, (u32)n) != n) {
        blob_free(out);
        return -1;
    }
    out->n = (size_t)n;
    return 0;
}

int bmap_read_flat(const char *rel, Blob *out)
{
    char path[512];
    FILE *f;
    long n;

    out->p = NULL;
    out->n = 0;
    if (bw_data_path(path, sizeof path, rel) != 0 || (f = fopen(path, "rb")) == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || (out->p = (u8 *)malloc((size_t)n)) == NULL ||
        fread(out->p, 1u, (size_t)n, f) != (size_t)n) {
        blob_free(out);
        fclose(f);
        return -1;
    }
    out->n = (size_t)n;
    fclose(f);
    return 0;
}
