/*
 * engine/world/shade/record.c -- a finished sheet, packed: in memory while a game runs, and the file the store keeps
 * (sdk/battle_shade.c).
 *
 * The head, 80 bytes, little endian:
 *   0 "SHD2"        4 u32 how many directions (1 or 64)    8 u64 the builder's stamp
 *  16 u64 the sum of the sprite's files                   24 u64 the key of its texels (shade_key)
 *  32 u32 pens     36 u32 texels that are drawn           40 u32 those whose pen is not the same for every direction
 *  44 i32 the direction, -1: all                          48 u32 glow_most          52 3 floats, the glow's hue
 *  64 u32 bytes of the body     68 u32 ... packed         72 u32 CRC-32 of the packed body           76 0
 *
 * The body, unpacked: which texels are drawn (a bit each), the pens (4 bytes each), the pen of each drawn texel in the
 * first direction, a bit for each drawn texel that changes, for every direction the pens of those (exclusive-or with the
 * direction before: neighbours are mostly alike, and what is left packs well), and with a glow the strength of each drawn
 * texel.
 *
 * Packing: a byte c below 128: c + 1 bytes follow as they are.  From 128 on: (c & 127) + 4 bytes are the same as those
 * the next two bytes say how far back (less one); c = 255: a third byte adds up to 255 more, and more follow while it is 255.
 */

#include <stdlib.h>
#include <string.h>

#include "inflate.h"
#include "record.h"
#include "shade_recipes.inc"

#define FLAMES 0x80000000u      /* the record says which texels shine themselves */
#define HEAD 80u
#define MASK (SHADE_TEXELS / 8u)

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static void put64(u8 *p, u64 v)
{
    put32(p, (u32)v);
    put32(p + 4, (u32)(v >> 32));
}

static u32 get32(const u8 *p)
{
    return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

static u64 get64(const u8 *p)
{
    return (u64)get32(p) | (u64)get32(p + 4) << 32;
}

u64 shade_stamp(void)
{
    return SHADE_STAMP;
}

/* ---- packing ---- */

enum { HASH = 1 << 14, CHAIN = 24, FAR = 65536, SHORTEST = 4 };

static u32 hash4(const u8 *p)
{
    return get32(p) * 2654435761u >> 18;
}

/* The most the packed form of n bytes can take. */
static size_t pack_room(size_t n)
{
    return n + n / 128u + 16u;
}

static size_t put_plain(const u8 *s, size_t n, u8 *out)
{
    size_t o = 0;

    while (n > 0) {
        const size_t k = n < 128u ? n : 128u;

        out[o++] = (u8)(k - 1u);
        memcpy(out + o, s, k);
        o += k;
        s += k;
        n -= k;
    }
    return o;
}

/* s, n bytes, into out (pack_room(n)); its size, 0 with no memory */
static size_t pack(const u8 *s, size_t n, u8 *out)
{
    int *head = (int *)malloc(sizeof(int) * HASH), *prev = (int *)malloc(sizeof(int) * (n + 1u));
    size_t i = 0, from = 0, o = 0, k;

    if (head == NULL || prev == NULL) {
        free(head);
        free(prev);
        return 0;
    }
    for (k = 0; k < HASH; k++) {
        head[k] = -1;
    }
    while (i < n) {
        size_t best = 0, back = 0, run;
        int at, tries = CHAIN;

        if (i + SHORTEST <= n) {
            for (at = head[hash4(s + i)]; at >= 0 && i - (size_t)at <= FAR && tries-- > 0; at = prev[at]) {
                size_t len = 0;

                while (i + len < n && s[(size_t)at + len] == s[i + len]) {
                    len++;
                }
                if (len > best) {
                    best = len;
                    back = i - (size_t)at;
                }
            }
        }
        run = best >= SHORTEST ? best : 1u;
        if (best >= SHORTEST) {
            size_t len = best - SHORTEST;

            o += put_plain(s + from, i - from, out + o);
            out[o++] = (u8)(128u + (len < 127u ? len : 127u));
            out[o++] = (u8)(back - 1u);
            out[o++] = (u8)((back - 1u) >> 8);
            if (len >= 127u) {
                for (len -= 127u; len >= 255u; len -= 255u) {
                    out[o++] = 255u;
                }
                out[o++] = (u8)len;
            }
        }
        for (k = 0; k < run; k++, i++) {
            if (i + SHORTEST <= n) {
                const u32 h = hash4(s + i);

                prev[i] = head[h];
                head[h] = (int)i;
            }
        }
        if (best >= SHORTEST) {
            from = i;
        }
    }
    o += put_plain(s + from, i - from, out + o);
    free(head);
    free(prev);
    return o;
}

/* 0 when s unpacks to exactly n bytes */
static int unpack(const u8 *s, size_t len, u8 *out, size_t n)
{
    size_t i = 0, o = 0;

    while (i < len) {
        const u32 c = s[i++];

        if (c < 128u) {
            const size_t k = c + 1u;

            if (k > len - i || k > n - o) {
                return -1;
            }
            memcpy(out + o, s + i, k);
            i += k;
            o += k;
        } else {
            size_t k = (c & 127u) + SHORTEST, back;

            if (len - i < 2u) {
                return -1;
            }
            back = ((size_t)s[i] | (size_t)s[i + 1u] << 8) + 1u;
            i += 2u;
            if (c == 255u) {
                u32 more;

                do {
                    if (i >= len) {
                        return -1;
                    }
                    more = s[i++];
                    k += more;
                } while (more == 255u);
            }
            if (back > o || k > n - o) {
                return -1;
            }
            for (; k > 0; k--, o++) {
                out[o] = out[o - back];
            }
        }
    }
    return o == n ? 0 : -1;
}

/* ---- the record ---- */

int shade_record(const ShadeDraft *d, u8 **rec, u32 *n)
{
    const u32 dirs = (u32)d->dirs;
    u32 *number = (u32 *)malloc(sizeof(u32) * 65536u), pens = 0, on = 0, changed = 0, i, j, k, room;
    u16 list[256];
    u8 *body = NULL, *p, *first, *bits, *many, *out = NULL;
    size_t size, packed = 0;
    int rc = -1;

    if (number == NULL) {
        return -1;
    }
    for (i = 0; i < SHADE_TEXELS; i++) {
        on += d->texels[i] != 0u;
    }
    room = MASK + 256u * 4u + on + (on + 7u) / 8u + on * dirs + 2u * on;
    body = (u8 *)calloc(1, room);
    if (body == NULL) {
        goto out;
    }
    /* the pens there are */
    memset(number, 0xFF, sizeof(u32) * 65536u);
    for (i = 0; i < SHADE_TEXELS; i++) {
        if (d->texels[i] == 0u) {
            continue;
        }
        body[i >> 3] |= (u8)(1u << (i & 7u));
        for (k = 0; k < dirs; k++) {
            const u16 v = d->pens[k * SHADE_TEXELS + i];

            if (number[v] == 0xFFFFFFFFu) {
                if (pens == 256u) {
                    goto out;           /* (no recipe comes near) */
                }
                list[pens] = v;
                number[v] = pens++;
            }
        }
    }
    p = body + MASK;
    for (i = 0; i < pens; i++, p += 4) {
        p[0] = (u8)(list[i] & 15u);
        p[1] = (u8)(list[i] >> 4 & 15u);
        p[2] = (u8)(list[i] >> 8 & 15u);
        p[3] = (u8)(list[i] >> 12 & 3u);
    }
    first = p;
    bits = first + on;
    many = bits + (on + 7u) / 8u;
    for (i = j = 0; i < SHADE_TEXELS; i++) {
        if (d->texels[i] != 0u) {
            int same = 1;

            for (k = 1; k < dirs && same; k++) {
                same = d->pens[k * SHADE_TEXELS + i] == d->pens[i];
            }
            first[j] = (u8)number[d->pens[i]];
            if (!same) {
                bits[j >> 3] |= (u8)(1u << (j & 7u));
                changed++;
            }
            j++;
        }
    }
    for (k = 0; k < dirs && changed != 0u; k++) {
        for (i = j = 0; i < SHADE_TEXELS; i++) {
            if (d->texels[i] != 0u) {
                if (bits[j >> 3] >> (j & 7u) & 1u) {
                    *many = (u8)number[d->pens[k * SHADE_TEXELS + i]];
                    if (k > 0) {
                        *many ^= (u8)number[d->pens[(k - 1) * SHADE_TEXELS + i]];
                    }
                    many++;
                }
                j++;
            }
        }
    }
    if (d->glow != NULL) {
        for (i = 0; i < SHADE_TEXELS; i++) {
            if (d->texels[i] != 0u) {
                many[0] = d->glow[i];
                many[on] = d->way != NULL ? d->way[i] : 0u;
                many++;
            }
        }
        many += on;
    }
    size = (size_t)(many - body);
    out = (u8 *)malloc(HEAD + pack_room(size));
    if (out == NULL || (packed = pack(body, size, out + HEAD)) == 0) {
        goto out;
    }
    memset(out, 0, HEAD);
    memcpy(out, "SHD2", 4);
    put32(out + 4, dirs);
    put64(out + 8, shade_stamp());
    put64(out + 16, d->files_sum);
    put64(out + 24, d->key);
    put32(out + 32, pens);
    put32(out + 36, on);
    put32(out + 40, changed);
    put32(out + 44, (u32)d->dir);
    put32(out + 48, d->glow != NULL ? d->glow_most | FLAMES : 0u);
    for (i = 0; i < 3u; i++) {
        u32 v;

        memcpy(&v, &d->hue[i], 4);
        put32(out + 52 + 4u * i, v);
    }
    put32(out + 64, (u32)size);
    put32(out + 68, (u32)packed);
    put32(out + 72, bw_crc32(0, out + HEAD, packed));
    p = (u8 *)realloc(out, HEAD + packed);
    *rec = p != NULL ? p : out;
    *n = (u32)(HEAD + packed);
    out = NULL;
    rc = 0;
out:
    free(number);
    free(body);
    free(out);
    return rc;
}

static int whole(const u8 *rec, u32 n)
{
    return rec != NULL && n >= HEAD && memcmp(rec, "SHD2", 4) == 0 && get64(rec + 8) == shade_stamp()
           && get32(rec + 68) == n - HEAD;
}

int shade_current(const u8 *rec, u32 n, u64 files_sum)
{
    return whole(rec, n) && (get32(rec + 4) == SHADE_DIRS || (int)get32(rec + 44) == SHADE_ANY_DIR) && get64(rec + 16) == files_sum
           && bw_crc32(0, rec + HEAD, n - HEAD) == get32(rec + 72);
}

int shade_open(const u8 *rec, u32 n, int dir, ShadeSheet *out)
{
    u32 dirs, pens, on, changed, size, need, i, j = 0, glow;
    const u8 *mask, *first, *bits, *many, *near_;
    u8 *body;
    int have;

    if (!whole(rec, n) || dir < 0 || dir >= SHADE_DIRS) {
        return -1;
    }
    dirs = get32(rec + 4);
    pens = get32(rec + 32);
    on = get32(rec + 36);
    changed = get32(rec + 40);
    have = (int)get32(rec + 44);
    glow = get32(rec + 48) & FLAMES;
    size = get32(rec + 64);
    if ((dirs != 1u && dirs != SHADE_DIRS) || (dirs == 1u && have != dir && have != SHADE_ANY_DIR) || pens > 256u || on > SHADE_TEXELS || changed > on) {
        return -1;
    }
    need = MASK + pens * 4u + on + (on + 7u) / 8u + changed * dirs + (glow != 0u ? 2u * on : 0u);
    if (size != need || (body = (u8 *)malloc(size + 1u)) == NULL) {
        return -1;
    }
    if (unpack(rec + HEAD, n - HEAD, body, size) != 0) {
        free(body);
        return -1;
    }
    memset(out, 0, sizeof *out);
    out->key = get64(rec + 24);
    out->dir = dir;
    out->n_pens = pens;
    out->glow_most = get32(rec + 48) & ~FLAMES;
    for (i = 0; i < 3u; i++) {
        const u32 v = get32(rec + 52 + 4u * i);

        memcpy(&out->hue[i], &v, 4);
    }
    mask = body;
    for (i = 0; i < pens; i++) {
        const u8 *p = body + MASK + 4u * i;

        out->pen[i].lit = p[0] & 15u;
        out->pen[i].dark = p[1] & 15u;
        out->pen[i].how = p[2];
        out->pen[i].light = p[3];
    }
    first = body + MASK + pens * 4u;
    bits = first + on;
    many = bits + (on + 7u) / 8u;
    for (i = 1; dirs > 1u && i <= (u32)dir; i++) {
        u32 k;

        for (k = 0; k < changed; k++) {
            body[many - body + i * changed + k] ^= many[(i - 1) * changed + k];
        }
    }
    many += dirs > 1u ? changed * (u32)dir : 0u;
    near_ = bits + (on + 7u) / 8u + changed * dirs;
    for (i = 0; i < SHADE_TEXELS && j < on; i++) {
        if (mask[i >> 3] >> (i & 7u) & 1u) {
            out->at[i] = bits[j >> 3] >> (j & 7u) & 1u ? *many++ : first[j];
            if (glow != 0u) {
                out->glow[i] = near_[j];
                out->way[i] = near_[on + j];
            }
            j++;
        }
    }
    free(body);
    return 0;
}
