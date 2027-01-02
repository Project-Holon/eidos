/*
 * tests/test_bmap_pattern.c -- the map's pattern animations read from damaged
 * files (engine/world/map/pattern.c).
 *
 * No game data: the test writes a small file of each kind, a placed model's
 * (BTP0) and the ground's table (a member of a/0/7/0).  The checks:
 *
 *   - the whole file plays: its frames, its pictures in their order;
 *   - a number that points past the end, or past its own list, plays nothing;
 *   - the file cut short at every length, with every byte or word of it
 *     replaced, and files of random bytes are never read outside of.
 *
 * Each file lies against a page of memory nobody may touch, once with its end
 * and once with its start, so a read outside of it stops the test.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include "../engine/world/map/map.h"
#include "port_test.h"

#define ROOM  4096u
#define GUARD 65536u                    /* (whole pages on every system, and what Windows hands out) */

static u8 *g_mid;                       /* ROOM bytes, with GUARD bytes nobody may touch before and after them */

static int guard_make(void)
{
#ifdef _WIN32
    u8 *p = (u8 *)VirtualAlloc(NULL, GUARD * 3u, MEM_RESERVE, PAGE_NOACCESS);

    if (p == NULL || VirtualAlloc(p + GUARD, GUARD, MEM_COMMIT, PAGE_READWRITE) == NULL) {
        return 0;
    }
#else
    u8 *p = (u8 *)mmap(NULL, GUARD * 3u, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (p == (u8 *)MAP_FAILED || mprotect(p + GUARD, GUARD, PROT_READ | PROT_WRITE) != 0) {
        return 0;
    }
#endif
    g_mid = p + GUARD;
    return 1;
}

static void put16(u8 *b, size_t at, unsigned v)
{
    b[at] = (u8)v;
    b[at + 1u] = (u8)(v >> 8);
}

static void put32(u8 *b, size_t at, unsigned v)
{
    put16(b, at, v & 0xFFFFu);
    put16(b, at + 2u, v >> 16);
}

/* A name list at `at`: `n` records of `entry` bytes, their names name0, name1 ...  The place of the first record; *end:
 * what follows the list. */
static size_t put_dict(u8 *b, size_t at, unsigned n, unsigned entry, const char *name, size_t *end)
{
    const size_t rec = at + 8u + (n + 1u) * 4u + 4u;
    unsigned i;

    b[at + 1u] = (u8)n;
    put16(b, at + 2u, (unsigned)(rec - at) + n * entry + n * 16u);
    put16(b, at + 4u, 8u);
    put16(b, at + 6u, 8u + (n + 1u) * 4u);
    put16(b, rec - 4u, entry);
    for (i = 0; i < n; i++) {
        snprintf((char *)b + rec + n * entry + i * 16u, 16u, "%s%u", name, i);
    }
    *end = rec + n * entry + n * 16u;
    return rec;
}

/* A BTP0 file: material mat0 shows t0, t1, t0 from frames 0, 4 and 8 on, of 12. */
static size_t make_btp(u8 *b, size_t *keys)
{
    size_t rec, a, m, end;
    unsigned i;

    memset(b, 0, ROOM);
    memcpy(b, "BTP0", 4);
    put32(b, 16, 20);
    memcpy(b + 20, "PAT0", 4);
    rec = put_dict(b, 28, 1, 4, "anim", &a);
    put32(b, rec, (unsigned)(a - 20u));
    put16(b, a + 4u, 12);
    m = put_dict(b, a + 12u, 1, 8, "mat", &end);
    put16(b, m, 3);
    put16(b, m + 6u, (unsigned)(end - a));
    *keys = end;
    for (i = 0; i < 3u; i++, end += 4u) {
        put16(b, end, i * 4u);
        b[end + 2u] = b[end + 3u] = (u8)(i & 1u);
    }
    put16(b, a + 8u, (unsigned)(end - a));
    put16(b, a + 10u, (unsigned)(end - a) + 32u);
    memcpy(b + end, "t0", 2);
    memcpy(b + end + 16u, "t1", 2);
    memcpy(b + end + 32u, "p0", 2);
    memcpy(b + end + 48u, "p1", 2);
    return end + 64u;
}

/* The ground's table: one entry with the same pictures at the same frames, in one group.  *at: the entry. */
static size_t make_itp(u8 *b, size_t *at)
{
    static const u8 k_entry[] = { 3, 0, 0, 0,  0, 0, 4, 0, 8, 0, 0, 0,  0, 1, 0, 0,  0, 1, 0, 0,  1, 0, 0, 0,  0, 0, 0, 0,  12, 0, 0, 0 };
    const size_t file = 12u + sizeof k_entry, tex = file + 0x14u;
    size_t end;

    memset(b, 0, ROOM);
    put32(b, 0, 1);
    put32(b, 4, 12);
    put32(b, 8, (unsigned)file);
    *at = 12;
    memcpy(b + 12, k_entry, sizeof k_entry);
    put16(b, file + 0x0Eu, 1);
    put32(b, file + 0x10u, 0x14);
    memcpy(b + tex, "TEX0", 4);
    put16(b, tex + 14u, 0x3C);
    (void)put_dict(b, tex + 0x3Cu, 2, 8, "t", &end);
    put16(b, tex + 0x34u, (unsigned)(end - tex));
    (void)put_dict(b, end, 2, 4, "p", &end);
    put32(b, tex + 4u, (unsigned)(end - tex));
    return end;
}

/* The first n bytes of the file played, with the end and with the start against the page.  1: it plays both times. */
static int play(const u8 *file, size_t n, int ground, PatPlay *p)
{
    int side, r = 1;

    for (side = 0; side < 2; side++) {
        BldAnim an;
        Mat mt;
        Buf f;

        f.p = side == 0 ? g_mid + GUARD - n : g_mid;
        f.n = n;
        memcpy(g_mid + (side == 0 ? GUARD - n : 0u), file, n);
        memset(&an, 0, sizeof an);
        memset(&mt, 0, sizeof mt);
        memset(p, 0, sizeof *p);
        strcpy(mt.name, "mat0");
        strcpy(mt.tex, "t0");
        mt.has_tex = 1;
        if (ground) {
            an.itp = f;
        } else {
            an.btp[0] = f;
            an.nbtp = 1;
        }
        if (bmap_pat_play(&an, &mt, p)) {
            unsigned i;

            BW_CHECK_EQ("frames of a play", p->frames > 0u && p->frames <= sizeof p->at, 1);
            BW_CHECK_EQ("pictures of a play", p->npic > 1u && p->npic <= PAT_PICS, 1);
            for (i = 0; i < p->frames && i < sizeof p->at && p->at[i] < p->npic; i++) {
            }
            BW_CHECK_EQ("each frame has a picture", i, p->frames);
        } else {
            r = 0;
        }
    }
    return r;
}

static int damaged(const u8 *whole, size_t n, int ground)
{
    static const unsigned k_words[] = { 0xFFFFFFFFu, 0xFFFFFFFEu, 0xFFFFFFF0u, 0x80000000u, 0x7FFFFFFFu, 0x3FFFFFFFu, 0xFFFFu, 0u };
    u8 b[ROOM];
    PatPlay p;
    size_t i, k;

    for (i = 0; i < n; i++) {
        (void)play(whole, i, ground, &p);
    }
    BW_CHECK_EQ("half a file", play(whole, n / 2u, ground, &p), 0);
    BW_CHECK_EQ("no file", play(whole, 0, ground, &p), 0);
    for (i = 0; i < n; i++) {
        for (k = 1; k < 256u; k += k < 8u || k > 247u ? 1u : 13u) {
            memcpy(b, whole, n);
            b[i] = (u8)k;
            (void)play(b, n, ground, &p);
        }
        for (k = 0; k < sizeof k_words / sizeof k_words[0] && i + 4u <= n; k++) {
            memcpy(b, whole, n);
            put32(b, i, k_words[k]);
            (void)play(b, n, ground, &p);
        }
    }
    memset(b, 0xFF, sizeof b);
    BW_CHECK_EQ("a file of 0xFF", play(b, n, ground, &p), 0);
    srand(1);
    for (i = 0; i < 20000u; i++) {
        memcpy(b, whole, n);
        for (k = 0; k < 1u + i % 12u; k++) {
            b[(size_t)rand() % n] = (u8)rand();
        }
        (void)play(b, 1u + (size_t)rand() % n, ground, &p);
    }
    return 0;
}

/* A live object's material wears the picture of the frame it is held at; a material the file does not name, or a damaged
 * file, leaves it as it was. */
static void held(const u8 *b, size_t n, size_t keys)
{
    static const struct { int frame; const char *tex, *pal; } k_at[] = {
        { -1, "t0", "p0" }, { 0, "t0", "p0" }, { 4, "t1", "p1" }, { 8, "t0", "p0" }, { 11, "t0", "p0" }, { 99, "t0", "p0" }
    };
    Mat mt[2];
    Model md;
    Buf f;
    unsigned i;

    memset(&md, 0, sizeof md);
    md.mats = mt;
    md.nmats = 2;
    for (i = 0; i <= sizeof k_at / sizeof k_at[0]; i++) {
        const int cut = i == sizeof k_at / sizeof k_at[0];

        memset(mt, 0, sizeof mt);
        strcpy(mt[0].name, "mat0");
        strcpy(mt[1].name, "other");
        strcpy(mt[0].tex, "own");
        strcpy(mt[1].tex, "own");
        f.p = b;
        f.n = cut ? keys + 6u : n;
        bmap_pat_hold(&md, f, cut ? 4 : k_at[i].frame);
        BW_CHECK_EQ("the held picture", strcmp(mt[0].tex, cut ? "own" : k_at[i].tex), 0);
        BW_CHECK_EQ("its colours", strcmp(mt[0].pal, cut ? "" : k_at[i].pal), 0);
        BW_CHECK_EQ("a material without one", strcmp(mt[1].tex, "own"), 0);
    }
}

static void whole_plays(const char *what, const u8 *b, size_t n, int ground)
{
    PatPlay p;

    BW_CHECK_EQ(what, play(b, n, ground, &p), 1);
    BW_CHECK_EQ("frames", p.frames, 12);
    BW_CHECK_EQ("pictures", p.npic, 2);
    BW_CHECK_EQ("the first picture", strcmp(p.tex[0], "t0") == 0 && strcmp(p.pal[0], "p0") == 0, 1);
    BW_CHECK_EQ("the second picture", strcmp(p.tex[1], "t1") == 0 && strcmp(p.pal[1], "p1") == 0, 1);
    BW_CHECK_EQ("frames 3, 4, 7, 8", p.at[3] * 1000 + p.at[4] * 100 + p.at[7] * 10 + p.at[8], 110);
}

int main(void)
{
    u8 b[ROOM], c[ROOM];
    PatPlay p;
    size_t n, at;

    BW_REQUIRE("guarded memory", guard_make());

    n = make_btp(b, &at);
    whole_plays("a placed model's file", b, n, 0);
    held(b, n, at);
    memcpy(c, b, n);
    c[at + 2u] = 255;                                   /* a key's picture past the names */
    BW_CHECK_EQ("a key without its picture", play(c, n, 0, &p), 0);
    BW_CHECK_EQ("the keys cut off", play(b, at + 6u, 0, &p), 0);
    damaged(b, n, 0);

    n = make_itp(b, &at);
    whole_plays("the ground's table", b, n, 1);
    memcpy(c, b, n);
    put32(c, at, 0x7FFFFFFEu);                          /* (twice that, and 3, is over 32 bits) */
    BW_CHECK_EQ("more keys than the file holds", play(c, n, 1, &p), 0);
    memcpy(c, b, n);
    put32(c, at + 20u, 0xFFFFFFFEu);
    BW_CHECK_EQ("more groups than the file holds", play(c, n, 1, &p), 0);
    memcpy(c, b, n);
    c[at + 24u] = 200;
    BW_CHECK_EQ("a group that starts past the keys", play(c, n, 1, &p), 0);
    memcpy(c, b, n);
    c[at + 20u] = 2;
    c[at + 25u] = 200;
    BW_CHECK_EQ("a group that ends past the keys", play(c, n, 1, &p), 0);
    memcpy(c, b, n);
    c[at + 13u] = 99;
    BW_CHECK_EQ("a picture past the names", play(c, n, 1, &p), 0);
    damaged(b, n, 1);

    BW_REPORT("test_bmap_pattern");
}
