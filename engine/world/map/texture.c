/*
 * engine/world/map/texture.c -- the textures of a model file: the DS's
 * picture formats and palettes decoded to RGBA.
 */

#include "map.h"

static const int k_fmt_colors[8] = { 256, 32, 4, 16, 256, 256, 8, 256 };

static size_t fmt_bytes(int fmt, int w, int h)
{
    size_t n = (size_t)w * (size_t)h;

    switch (fmt) {
    case 2: return n / 4u;
    case 3: return n / 2u;
    case 1: case 4: case 6: return n;
    case 7: return n * 2u;
    default: return 0u;
    }
}

static void pal_color(Buf pal, unsigned i, u8 o[3])
{
    if (i * 2u + 2u <= pal.n) {
        u32 c = rd16(pal, i * 2u);

        o[0] = (u8)((c & 31u) * 255u / 31u);
        o[1] = (u8)(((c >> 5) & 31u) * 255u / 31u);
        o[2] = (u8)(((c >> 10) & 31u) * 255u / 31u);
    } else {
        o[0] = 255; o[1] = 0; o[2] = 255;
    }
}

static unsigned max_index(int fmt, int w, int h, Buf tx)
{
    size_t n = (size_t)w * (size_t)h, i;
    unsigned m = 0u, v;

    for (i = 0; i < n; i++) {
        switch (fmt) {
        case 2: v = (tx.p[i / 4u] >> ((i % 4u) * 2u)) & 3u; break;
        case 3: v = (tx.p[i / 2u] >> ((i % 2u) * 4u)) & 15u; break;
        case 4: v = tx.p[i]; break;
        case 1: v = tx.p[i] & 0x1Fu; break;
        case 6: v = tx.p[i] & 7u; break;
        default: v = 0u; break;
        }
        if (v > m) {
            m = v;
        }
    }
    return m;
}

/* Finds texture `name` in a BTX0/BMD0 file, decodes it with palette
 * `palname` (the model's pairing), else `<name>_pl`, else the palette that
 * covers every index it uses. */
int bmap_decode_block(Buf blk, const char *name, const char *palname, Image *img)
{
    Dict td, pd;
    u32 tex_off = rd32(blk, 0x14), pal_off = rd32(blk, 0x24);
    unsigned i, ti = 0xFFFFu, pi = 0xFFFFu;
    char nm[17], want[40];
    size_t rec;
    u32 params, off;
    int w, h, fmt, c0, need;
    Buf tx, pal;
    size_t px, npx;

    if (tex_off > pal_off || pal_off > blk.n || bmap_dict_parse(blk, 0x3C, &td) != 0) {
        return -1;
    }
    if (bmap_dict_parse(blk, 0x3C + rd16(blk, 0x3C + 2), &pd) != 0 || td.entry != 8u) {
        return -1;
    }
    for (i = 0; i < td.count; i++) {
        dict_name(&td, i, nm);
        if (strcmp(nm, name) == 0) {
            ti = i;
            break;
        }
    }
    if (ti == 0xFFFFu) {
        return 1;                               /* not in this block */
    }
    rec = td.rec + ti * 8u;
    off = rd16(blk, rec) * 8u;
    params = rd16(blk, rec + 2);
    w = 8 << ((params >> 4) & 7u);
    h = 8 << ((params >> 7) & 7u);
    fmt = (int)((params >> 10) & 7u);
    c0 = (int)((params >> 13) & 1u);
    npx = (size_t)w * (size_t)h;
    if (fmt == 0 || fmt == 5) {
        return -1;                              /* none, and 4x4 (unused here) */
    }
    tx = sub(blk, tex_off + off);
    if (tx.n < fmt_bytes(fmt, w, h) || tex_off + off + fmt_bytes(fmt, w, h) > pal_off) {
        return -1;
    }
    memset(&pal, 0, sizeof pal);
    if (fmt != 7) {
        need = k_fmt_colors[fmt] * 2;
        if (palname != NULL && palname[0]) {
            for (i = 0; i < pd.count && pi == 0xFFFFu; i++) {
                dict_name(&pd, i, nm);
                if (strcmp(nm, palname) == 0) {
                    pi = i;
                }
            }
        }
        if (pi == 0xFFFFu) {
            snprintf(want, sizeof want, "%s_pl", name);
            for (i = 0; i < pd.count && pi == 0xFFFFu; i++) {
                dict_name(&pd, i, nm);
                if (strcmp(nm, want) == 0) {
                    pi = i;
                }
            }
        }
        if (pi == 0xFFFFu) {
            unsigned used = max_index(fmt, w, h, tx), best = 0xFFFFu;
            int bestd = 0x7FFFFFFF;

            for (i = 0; i < pd.count; i++) {
                size_t po = pal_off + rd16(blk, pd.rec + i * 4u) * 8u;
                size_t avail = po < blk.n ? blk.n - po : 0u;
                int cols = (int)((avail < (size_t)need ? avail : (size_t)need) / 2u);
                int dd = abs(cols - k_fmt_colors[fmt]);

                if ((unsigned)cols > used && dd < bestd) {
                    bestd = dd;
                    best = i;
                }
            }
            pi = best != 0xFFFFu ? best : 0u;
        }
        if (pd.count > 0u) {
            pal = sub(blk, pal_off + rd16(blk, pd.rec + pi * 4u) * 8u);
            if (pal.n > (size_t)need) {
                pal.n = (size_t)need;
            }
        }
    }
    img->w = w;
    img->h = h;
    img->rgba = (u8 *)malloc(npx * 4u);
    if (img->rgba == NULL) {
        return -1;
    }
    for (px = 0; px < npx; px++) {
        u8 c[3] = { 0, 0, 0 }, a = 255;
        unsigned idx;

        switch (fmt) {
        case 7: {
            u32 v = rd16(tx, px * 2u);

            c[0] = (u8)((v & 31u) * 255u / 31u);
            c[1] = (u8)(((v >> 5) & 31u) * 255u / 31u);
            c[2] = (u8)(((v >> 10) & 31u) * 255u / 31u);
            a = (v & 0x8000u) ? 255 : 0;
            break;
        }
        case 1:
            idx = tx.p[px] & 0x1Fu;
            a = (u8)((tx.p[px] >> 5) * 255u / 7u);
            pal_color(pal, idx, c);
            break;
        case 6:
            idx = tx.p[px] & 7u;
            a = (u8)((tx.p[px] >> 3) * 255u / 31u);
            pal_color(pal, idx, c);
            break;
        default: {
            unsigned bits = fmt == 2 ? 2u : fmt == 3 ? 4u : 8u, per = 8u / bits;

            idx = (tx.p[px / per] >> ((px % per) * bits)) & ((1u << bits) - 1u);
            a = (c0 && idx == 0u) ? 0 : 255;
            pal_color(pal, idx, c);
            break;
        }
        }
        img->rgba[px * 4u] = c[0];
        img->rgba[px * 4u + 1u] = c[1];
        img->rgba[px * 4u + 2u] = c[2];
        img->rgba[px * 4u + 3u] = a;
        if (a == 0) {
            img->cutout = 1;
        } else if (a != 255) {
            img->partial = 1;
        }
    }
    return 0;
}

/* Every TEX0 block in a file (a BTX0 or BMD0 container, possibly embedded). */
int bmap_decode_in(Buf data, const char *name, const char *palname, Image *img)
{
    size_t at = 0;

    while (at + 16u <= data.n) {
        if ((memcmp(data.p + at, "BTX0", 4) == 0 || memcmp(data.p + at, "BMD0", 4) == 0) &&
            rd16(data, at + 4) == 0xFEFFu) {
            Buf blk, c = sub(data, at);
            u32 size = rd32(data, at + 8);

            if (bmap_container_block(c, "TEX0", &blk) == 0) {
                int r = bmap_decode_block(blk, name, palname, img);

                if (r <= 0) {
                    return r;
                }
            }
            at += size > 16u ? size : 16u;
            continue;
        }
        at += 4u;
    }
    return -1;
}
