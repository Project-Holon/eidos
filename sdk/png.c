/*
 * sdk/png.c -- reading a mod's PNG pictures, and writing indexed ones
 * (sdk/png.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "inflate.h"
#include "png.h"

static const u8 k_sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };

static u32 be32(const u8 *p)
{
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | (u32)p[3];
}

static int fail(char *err, size_t err_len, const char *text)
{
    if (err != NULL && err_len > 0) {
        snprintf(err, err_len, "%s", text);
    }
    return -1;
}

static u8 paeth(u8 a, u8 b, u8 c)
{
    int p = (int)a + (int)b - (int)c;
    int pa = abs(p - (int)a), pb = abs(p - (int)b), pc = abs(p - (int)c);

    if (pa <= pb && pa <= pc) {
        return a;
    }
    return pb <= pc ? b : c;
}

/* Undo the per-row filters in place: raw holds height rows of 1 + stride
 * bytes; `unit` is the bytes of one pixel (1 under 8 bits). */
static int unfilter(u8 *raw, u32 height, size_t stride, size_t unit)
{
    u32 y;
    size_t x;

    for (y = 0; y < height; y++) {
        u8 *row = raw + (size_t)y * (stride + 1u);
        u8 kind = row[0];
        u8 *cur = row + 1;
        const u8 *up = y > 0 ? raw + (size_t)(y - 1u) * (stride + 1u) + 1 : NULL;

        for (x = 0; x < stride; x++) {
            u8 a = x >= unit ? cur[x - unit] : 0;
            u8 b = up != NULL ? up[x] : 0;
            u8 c = up != NULL && x >= unit ? up[x - unit] : 0;

            switch (kind) {
            case 0: break;
            case 1: cur[x] = (u8)(cur[x] + a); break;
            case 2: cur[x] = (u8)(cur[x] + b); break;
            case 3: cur[x] = (u8)(cur[x] + (u8)(((u32)a + (u32)b) / 2u)); break;
            case 4: cur[x] = (u8)(cur[x] + paeth(a, b, c)); break;
            default: return -1;
            }
        }
    }
    return 0;
}

int bw_png_read(const u8 *data, size_t n, BwPng *out, char *err, size_t err_len)
{
    size_t pos = 8, idat_len = 0, stride, raw_len, i;
    u8 *idat = NULL, *raw = NULL;
    u32 w = 0, h = 0, y, x;
    int depth = 0, ctype = -1, have_end = 0, key = 0, rc;
    u8 key_rgb[3] = { 0, 0, 0 };
    char msg[160];

    memset(out, 0, sizeof *out);
    for (i = 0; i < 256; i++) {
        out->palette[i][3] = 255;
    }
    if (n < 8 || memcmp(data, k_sig, 8) != 0) {
        return fail(err, err_len, "not a PNG file");
    }
    while (!have_end) {
        u32 len;
        const u8 *type, *body;

        if (n - pos < 12) {
            free(idat);
            return fail(err, err_len, "the file ends early");
        }
        len = be32(data + pos);
        type = data + pos + 4;
        body = data + pos + 8;
        if (len > n - pos - 12) {
            free(idat);
            return fail(err, err_len, "the file ends early");
        }
        if (memcmp(type, "IHDR", 4) == 0) {
            if (len != 13) {
                free(idat);
                return fail(err, err_len, "a bad header");
            }
            w = be32(body);
            h = be32(body + 4);
            depth = body[8];
            ctype = body[9];
            if (w == 0 || h == 0 || w > BW_PNG_MAX_SIDE || h > BW_PNG_MAX_SIDE) {
                snprintf(msg, sizeof msg, "%ux%u pixels: each side must be 1 to %u", (unsigned)w, (unsigned)h,
                         (unsigned)BW_PNG_MAX_SIDE);
                free(idat);
                return fail(err, err_len, msg);
            }
            if (body[10] != 0 || body[11] != 0) {
                free(idat);
                return fail(err, err_len, "an unknown compression or filter method");
            }
            if (body[12] != 0) {
                free(idat);
                return fail(err, err_len, "the PNG is interlaced; save it without interlacing");
            }
            if (!((ctype == 3 && (depth == 1 || depth == 2 || depth == 4 || depth == 8))
                  || ((ctype == 2 || ctype == 6) && depth == 8))) {
                snprintf(msg, sizeof msg, "colour type %d at %d bits is not read; save it as 8-bit RGBA "
                         "or with palette colours", ctype, depth);
                free(idat);
                return fail(err, err_len, msg);
            }
        } else if (ctype < 0) {
            free(idat);
            return fail(err, err_len, "no header");
        } else if (memcmp(type, "PLTE", 4) == 0) {
            if (len % 3u != 0 || len / 3u > 256u || len == 0) {
                free(idat);
                return fail(err, err_len, "a bad palette");
            }
            out->colours = len / 3u;
            for (i = 0; i < out->colours; i++) {
                memcpy(out->palette[i], body + i * 3u, 3);
            }
        } else if (memcmp(type, "tRNS", 4) == 0) {
            if (ctype == 3) {
                for (i = 0; i < len && i < 256; i++) {
                    out->palette[i][3] = body[i];
                }
            } else if (ctype == 2 && len == 6) {
                key = 1;
                key_rgb[0] = body[1];
                key_rgb[1] = body[3];
                key_rgb[2] = body[5];
            }
        } else if (memcmp(type, "IDAT", 4) == 0) {
            u8 *g = (u8 *)realloc(idat, idat_len + len + 1u);

            if (g == NULL) {
                free(idat);
                return fail(err, err_len, "out of memory");
            }
            idat = g;
            memcpy(idat + idat_len, body, len);
            idat_len += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            have_end = 1;
        } else if ((type[0] & 0x20) == 0) {
            free(idat);
            return fail(err, err_len, "a chunk this reader does not know is marked as needed");
        }
        pos += 12u + len;
    }
    if (ctype == 3 && out->colours == 0) {
        free(idat);
        return fail(err, err_len, "palette colours with no palette");
    }
    /* the zlib wrapper: method 8, a valid check, no preset dictionary */
    if (idat_len < 6 || (idat[0] & 0x0F) != 8 || ((u32)idat[0] << 8 | idat[1]) % 31u != 0 || (idat[1] & 0x20) != 0) {
        free(idat);
        return fail(err, err_len, "bad image data");
    }
    {
        size_t bits = (size_t)w * (size_t)(ctype == 6 ? 32 : ctype == 2 ? 24 : depth);

        stride = (bits + 7u) / 8u;
    }
    raw_len = (size_t)h * (stride + 1u);
    raw = (u8 *)malloc(raw_len);
    if (raw == NULL) {
        free(idat);
        return fail(err, err_len, "out of memory");
    }
    rc = bw_inflate(idat + 2, idat_len - 2, raw, raw_len, NULL);
    free(idat);
    if (rc != BW_INFLATE_OK) {
        snprintf(msg, sizeof msg, "bad image data (%s)", bw_inflate_error(rc));
        free(raw);
        return fail(err, err_len, msg);
    }
    if (unfilter(raw, h, stride, ctype == 6 ? 4u : ctype == 2 ? 3u : 1u) != 0) {
        free(raw);
        return fail(err, err_len, "bad image data (an unknown row filter)");
    }
    out->width = w;
    out->height = h;
    if (ctype == 3) {
        out->indexed = 1;
        out->index = (u8 *)malloc((size_t)w * h);
    } else {
        out->rgba = (u8 *)malloc((size_t)w * h * 4u);
    }
    if (out->index == NULL && out->rgba == NULL) {
        free(raw);
        return fail(err, err_len, "out of memory");
    }
    for (y = 0; y < h; y++) {
        const u8 *row = raw + (size_t)y * (stride + 1u) + 1;

        for (x = 0; x < w; x++) {
            size_t at = (size_t)y * w + x;

            if (ctype == 3) {
                u32 bit = x * (u32)depth;
                u32 v = (u32)(row[bit / 8u] >> (8u - (u32)depth - bit % 8u)) & ((1u << depth) - 1u);

                if (v >= out->colours) {
                    snprintf(msg, sizeof msg, "pixel (%u, %u) uses palette entry %u; the palette has %u",
                             (unsigned)x, (unsigned)y, (unsigned)v, (unsigned)out->colours);
                    free(raw);
                    bw_png_free(out);
                    return fail(err, err_len, msg);
                }
                out->index[at] = (u8)v;
            } else if (ctype == 6) {
                memcpy(out->rgba + at * 4u, row + x * 4u, 4);
            } else {
                const u8 *p = row + x * 3u;

                memcpy(out->rgba + at * 4u, p, 3);
                out->rgba[at * 4u + 3u] = key && memcmp(p, key_rgb, 3) == 0 ? 0 : 255;
            }
        }
    }
    free(raw);
    return 0;
}

int bw_png_load(const char *path, BwPng *out, char *err, size_t err_len)
{
    FILE *f = fopen(path, "rb");
    long size;
    u8 *data;
    int rc;

    memset(out, 0, sizeof *out);
    if (f == NULL) {
        return fail(err, err_len, "the file could not be opened");
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 64L * 1024L * 1024L || (data = (u8 *)malloc((size_t)size)) == NULL) {
        fclose(f);
        return fail(err, err_len, "the file is empty or too large");
    }
    if (fread(data, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(data);
        return fail(err, err_len, "the file could not be read");
    }
    fclose(f);
    rc = bw_png_read(data, (size_t)size, out, err, err_len);
    free(data);
    return rc;
}

void bw_png_free(BwPng *png)
{
    free(png->index);
    free(png->rgba);
    png->index = NULL;
    png->rgba = NULL;
}

/* ------------------------------------------------------------------ */
/* The writer                                                           */
/* ------------------------------------------------------------------ */

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

static int chunk(FILE *f, const char *type, const u8 *body, u32 len)
{
    u8 head[8], tail[4];
    u32 crc;

    put32(head, len);
    memcpy(head + 4, type, 4);
    crc = bw_crc32(0, head + 4, 4);
    crc = bw_crc32(crc, body, len);
    put32(tail, crc);
    return fwrite(head, 1, 8, f) == 8 && (len == 0 || fwrite(body, 1, len, f) == len) && fwrite(tail, 1, 4, f) == 4
               ? 0
               : -1;
}

int bw_png_write_indexed(const char *path, u32 width, u32 height, const u8 *index, const u8 (*palette)[4],
                         u32 colours)
{
    u32 depth = colours <= 16u ? 4u : 8u, y, x, a = 1, b = 0;
    size_t stride = ((size_t)width * depth + 7u) / 8u, raw_len = (size_t)height * (stride + 1u);
    size_t blocks = (raw_len + 65534u) / 65535u, z_len = 2u + raw_len + blocks * 5u + 4u, at = 0, zi;
    u8 hdr[13], plte[768], trns[256], *raw, *z;
    int rc = -1, alpha = 0;
    FILE *f;

    if (width == 0 || height == 0 || width > BW_PNG_MAX_SIDE || height > BW_PNG_MAX_SIDE || colours == 0
        || colours > 256u) {
        return -1;
    }
    raw = (u8 *)calloc(raw_len, 1);
    z = (u8 *)malloc(z_len);
    if (raw == NULL || z == NULL) {
        free(raw);
        free(z);
        return -1;
    }
    for (y = 0; y < height; y++) {
        u8 *row = raw + (size_t)y * (stride + 1u) + 1;

        for (x = 0; x < width; x++) {
            u32 v = index[(size_t)y * width + x];

            if (depth == 4u) {
                row[x / 2u] |= (u8)(v << (x % 2u == 0 ? 4 : 0));
            } else {
                row[x] = (u8)v;
            }
        }
    }
    /* zlib: stored blocks, then the Adler-32 of the data */
    z[0] = 0x78;
    z[1] = 0x01;
    zi = 2;
    while (at < raw_len) {
        size_t len = raw_len - at > 65535u ? 65535u : raw_len - at;

        z[zi++] = at + len == raw_len ? 1 : 0;
        z[zi++] = (u8)len;
        z[zi++] = (u8)(len >> 8);
        z[zi++] = (u8)~len;
        z[zi++] = (u8)(~len >> 8);
        memcpy(z + zi, raw + at, len);
        zi += len;
        at += len;
    }
    for (at = 0; at < raw_len; at++) {
        a = (a + raw[at]) % 65521u;
        b = (b + a) % 65521u;
    }
    put32(z + zi, b << 16 | a);
    zi += 4;
    put32(hdr, width);
    put32(hdr + 4, height);
    hdr[8] = (u8)depth;
    hdr[9] = 3;
    hdr[10] = hdr[11] = hdr[12] = 0;
    for (x = 0; x < colours; x++) {
        memcpy(plte + x * 3u, palette[x], 3);
        trns[x] = palette[x][3];
        alpha |= palette[x][3] != 255;
    }
    if ((f = fopen(path, "wb")) != NULL) {
        rc = fwrite(k_sig, 1, 8, f) == 8 && chunk(f, "IHDR", hdr, 13) == 0 && chunk(f, "PLTE", plte, colours * 3u) == 0
                     && (!alpha || chunk(f, "tRNS", trns, colours) == 0) && chunk(f, "IDAT", z, (u32)zi) == 0
                     && chunk(f, "IEND", NULL, 0) == 0
                 ? 0
                 : -1;
        if (fclose(f) != 0) {
            rc = -1;
        }
    }
    free(raw);
    free(z);
    return rc;
}
