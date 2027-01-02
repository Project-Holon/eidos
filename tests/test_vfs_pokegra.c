/*
 * tests/test_vfs_pokegra.c -- a mod's battle sprite files, checked at the
 * merge (sdk/vfs_pokegra.c).
 *
 * Without game data: a made cell bank with a 16-byte head becomes, byte for
 * byte, the one with the whole head; a whole one is left alone; a set of
 * made files is accepted, and refused with one offset or index wrong.
 *
 * A sheet of two pages is accepted, one with a picture across the edge, past
 * the end or of a page and a half is refused.
 *
 * With the data root (argv[1]): every set of the game is accepted and none
 * has a short head.  Then a mod folder over a/0/0/4: a cell bank of the
 * game's cut to a short head comes out of the merge as the game's own bytes;
 * a set with one wrong offset comes out as the game's own 20 members, and
 * an added one as the game's first set.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "vfs.h"
#include "vfs_pokegra.h"
#include "port_test.h"

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#define MKDIR(p) mkdir((p), 0777)
#define RMDIR(p) rmdir(p)
#endif

#define MOD "test_vfs_pokegra_mod"

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* A file of one block out of words. */
static u32 file_of(u8 *out, const char *kind, const char *tag, const u32 *w, u32 n)
{
    const u32 size = 24u + n * 4u;
    u32 i;

    memcpy(out, kind, 4);
    put32(out + 4, 0x0100FEFFu);
    put32(out + 8, size);
    put32(out + 12, 0x00010010u);
    memcpy(out + 16, tag, 4);
    put32(out + 20, size - 16u);
    for (i = 0; i < n; i++) {
        put32(out + 24 + i * 4, w[i]);
    }
    return size;
}

/* Two cells of one part each: the head, the cells, the parts. */
static const u32 k_whole[] = { 2, 24, 4, 0, 0, 0,   0x00120001, 0, 0x00120001, 6,   0x40004010, 0x40004010, 0x40004010 };
static const u32 k_short[] = { 2, 16, 4, 0,         0x00120001, 0, 0x00120001, 6,   0x40004010, 0x40004010, 0x40004010 };
/* One animation of two frames, cells 0 and 1. */
static const u32 k_anims[] = { 0x00020001, 24, 40, 56, 0, 0,   2, 0x10000, 2, 0,   0, 0xBEEF0006, 4, 0xBEEF0006,   0, 1 };
/* One group of one part that plays it. */
static const u32 k_groups[] = { 1, 20, 28, 0, 0,   0x00010001, 0,   0, 0x00210000 };
/* The group's animation. */
static const u32 k_plays[] = { 0x00010001, 24, 40, 48, 0, 0,   1, 0x20000, 2, 0,   0, 0xBEEF000C,   0 };

#define FILE_OF(out, kind, tag, w) file_of(out, kind, tag, w, (u32)(sizeof(w) / sizeof((w)[0])))

typedef struct Set {
    u8        bytes[5][256];
    const u8 *data[BW_POKEGRA_SET];
    u32       sizes[BW_POKEGRA_SET];
} Set;

static void make_set(Set *s)
{
    u32 i;

    memset(s, 0, sizeof(*s));
    s->sizes[4] = FILE_OF(s->bytes[0], "RECN", "KBEC", k_whole);
    s->sizes[5] = FILE_OF(s->bytes[1], "RNAN", "KNBA", k_anims);
    s->sizes[6] = FILE_OF(s->bytes[2], "RCMN", "KBCM", k_groups);
    s->sizes[7] = FILE_OF(s->bytes[3], "RAMN", "KNBA", k_plays);
    put32(s->bytes[4], 2);                      /* two rectangles, no cell stops */
    s->sizes[8] = 12 + 2 * 48 + 4;
    for (i = 0; i < 5; i++) {
        s->data[4 + i] = s->bytes[i];
        s->data[13 + i] = s->bytes[i];
        s->sizes[13 + i] = s->sizes[4 + i];
    }
}

/* The member a set with one word changed is refused for, or -1. */
static int refused(u32 file, u32 at, u32 value)
{
    Set s;
    u32 member = 99;
    const char *why = NULL;

    make_set(&s);
    put32(s.bytes[file] + at, value);
    if (bw_pokegra_check(s.data, s.sizes, &member, &why) == 0) {
        return -1;
    }
    BW_CHECK_EQ("a refusal says why", why != NULL, 1);
    return (int)member;
}

static void made(void)
{
    u8 whole[256], cut[256];
    const u32 whole_size = FILE_OF(whole, "RECN", "KBEC", k_whole);
    const u32 cut_size = FILE_OF(cut, "RECN", "KBEC", k_short);
    u32 n = 0;
    u8 *got = bw_ncer_whole_head(cut, cut_size, &n);
    Set s;
    u32 member;
    const char *why;

    printf("made files\n");
    BW_CHECK_EQ("the short head is made whole", got != NULL && n == whole_size && memcmp(got, whole, n) == 0, 1);
    free(got);
    BW_CHECK_EQ("a whole head is left alone", bw_ncer_whole_head(whole, whole_size, &n) == NULL, 1);
    put32(cut + 24 + 12, 40);                   /* transfer data, where it stands in the short file */
    got = bw_ncer_whole_head(cut, cut_size, &n);
    BW_CHECK_EQ("the transfer data's offset moves with it", got != NULL && bw_rd32(got + 24 + 12) == 48, 1);
    free(got);
    put32(cut + 24 + 4, 8);
    BW_CHECK_EQ("cells inside the first 16 bytes are no short head", bw_ncer_whole_head(cut, cut_size, &n) == NULL, 1);

    make_set(&s);
    BW_CHECK_EQ("the made set is good", bw_pokegra_check(s.data, s.sizes, &member, &why), 0);
    s.sizes[13] = FILE_OF(cut, "RECN", "KBEC", k_short);
    s.data[13] = cut;
    BW_CHECK_EQ("a back's short head is refused as it is", bw_pokegra_check(s.data, s.sizes, &member, &why) != 0
                && member == 13, 1);
    BW_CHECK_EQ("cells at 8", refused(0, 24 + 4, 8), 4);
    BW_CHECK_EQ("cells past the end", refused(0, 24 + 4, 0x1000), 4);
    BW_CHECK_EQ("a cell's parts past the end", refused(0, 24 + 24 + 4, 0x7FFFFFF0u), 4);
    BW_CHECK_EQ("extended data past the end", refused(0, 24 + 20, 0x120007), 4);
    BW_CHECK_EQ("frames past the end", refused(1, 24 + 24 + 12, 0x100), 5);
    BW_CHECK_EQ("a frame's data past the end", refused(1, 24 + 40, 0x100), 5);
    BW_CHECK_EQ("a cell that is not there", refused(1, 24 + 60, 2), 5);
    BW_CHECK_EQ("a sequence that is not there", refused(2, 24 + 28, 1), 6);
    BW_CHECK_EQ("a player that is not there", refused(2, 24 + 32, 0x01210000), 6);
    BW_CHECK_EQ("a group that is not there", refused(3, 24 + 48, 1), 7);
    BW_CHECK_EQ("too many rectangles", refused(4, 0, 0x01000002), 8);
    BW_CHECK_EQ("too many stopping cells", refused(4, 12 + 96, 9), 8);
    BW_CHECK_EQ("no cell ever stops", refused(4, 12 + 96, 0xFF), -1);
}

/* A sheet 32 tiles wide and `rows` tiles high, packed with nothing repeated. */
static u8 *sheet_of(u32 rows, u32 *size)
{
    const u32 px = rows * 32u * 32u, n = 0x30u + px;
    u8 *f = (u8 *)calloc(1, n), *z = (u8 *)calloc(1, 8u + n + n / 8u + 1u);
    u32 i, at = 4;

    memcpy(f, "RGCN", 4);
    put32(f + 4, 0x0100FEFFu);
    put32(f + 8, n);
    put32(f + 12, 0x00010010u);
    memcpy(f + 16, "RAHC", 4);
    put32(f + 20, n - 16u);
    put32(f + 24, rows | 32u << 16);
    put32(f + 28, 3);
    put32(f + 36, 1);
    put32(f + 40, px);
    put32(f + 44, 0x18);
    put32(z, 0x11u | n << 8);
    for (i = 0; i < n; i++) {
        if (i % 8u == 0) {
            z[at++] = 0;
        }
        z[at++] = f[i];
    }
    free(f);
    *size = at;
    return z;
}

/* The member the made set is refused for with a sheet of `rows`, its second rectangle at t with height h. */
static int refused_sheet(u32 rows, u32 t, u32 h)
{
    Set s;
    u32 member = 99;
    const char *why = NULL;
    u8 *z;
    int bad;

    make_set(&s);
    z = sheet_of(rows, &s.sizes[2]);
    s.data[2] = z;
    put32(s.bytes[4] + 12 + 48 + 8, 96u << 12);
    put32(s.bytes[4] + 12 + 48 + 12, h << 12);
    put32(s.bytes[4] + 12 + 48 + 20, t << 12);
    bad = bw_pokegra_check(s.data, s.sizes, &member, &why);
    free(z);
    return bad == 0 ? -1 : (int)member;
}

static void long_sheets(void)
{
    printf("sheets of more than one page\n");
    BW_CHECK_EQ("one page is not looked at", refused_sheet(16, 100, 96), -1);
    BW_CHECK_EQ("two pages", refused_sheet(32, 128, 96), -1);
    BW_CHECK_EQ("a picture over a page's edge", refused_sheet(32, 100, 96), 2);
    BW_CHECK_EQ("a picture past the end", refused_sheet(32, 256, 96), 2);
    BW_CHECK_EQ("a page and a half", refused_sheet(24, 128, 64), 2);
}

static u8 *slurp(const char *path, u32 *size)
{
    FILE *f = fopen(path, "rb");
    u8 *p;
    long n;

    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    p = (u8 *)malloc(n > 0 ? (size_t)n : 1);
    *size = (u32)fread(p, 1, (size_t)n, f);
    fclose(f);
    return p;
}

static void write_member(u32 index, const u8 *p, u32 n)
{
    char path[128];
    FILE *f;

    snprintf(path, sizeof(path), MOD "/" BW_POKEGRA_REL "/%u", (unsigned)index);
    f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(p, 1, n, f);
        fclose(f);
    }
}

/* Whether the merged set `set` is the game's set `own`. */
static int is_set(const u8 *img, u32 size, u32 set, const u8 *base, u32 base_size, u32 own)
{
    u32 i;

    for (i = 0; i < BW_POKEGRA_SET; i++) {
        const u8 *a, *b;
        u32 na, nb;

        if (bw_narc_member(img, size, set * BW_POKEGRA_SET + i, &a, &na) != 0
            || bw_narc_member(base, base_size, own * BW_POKEGRA_SET + i, &b, &nb) != 0
            || na != nb || memcmp(a, b, na) != 0) {
            return 0;
        }
    }
    return 1;
}

static void real_data(const char *root)
{
    char path[1200];
    u8 *base, *img, *cut;
    const u8 *d[BW_POKEGRA_SET], *m;
    u32 z[BW_POKEGRA_SET];
    u32 size, img_size, len, n, i, s, member, good = 0, cut_heads = 0;
    const char *why;

    snprintf(path, sizeof(path), "%s/" BW_POKEGRA_REL, root);
    base = slurp(path, &size);
    if (base == NULL) {
        printf("real data: skipped (no %s)\n", path);
        return;
    }
    printf("real data: the game's own sets\n");
    for (s = 0; s < BW_POKEGRA_SETS; s++) {
        for (i = 0; i < BW_POKEGRA_SET; i++) {
            BW_CHECK_EQ("the member is there", bw_narc_member(base, size, s * BW_POKEGRA_SET + i, &d[i], &z[i]), 0);
            cut = bw_ncer_whole_head(d[i], z[i], &n);
            cut_heads += cut != NULL;
            free(cut);
        }
        good += bw_pokegra_check(d, z, &member, &why) == 0;
    }
    BW_CHECK_EQ("all of them are accepted", good, BW_POKEGRA_SETS);
    BW_CHECK_EQ("none has a short head", cut_heads, 0);

    printf("real data: a mod's files over them\n");
    MKDIR(MOD);
    MKDIR(MOD "/a");
    MKDIR(MOD "/a/0");
    MKDIR(MOD "/a/0/0");
    MKDIR(MOD "/a/0/0/4");
    /* 25: the front's cell bank with its head cut to 16 bytes */
    (void)bw_narc_member(base, size, 25 * BW_POKEGRA_SET + 4, &m, &len);
    cut = (u8 *)malloc(len);
    memcpy(cut, m, 40);
    memcpy(cut + 40, m + 48, len - 48);
    put32(cut + 8, len - 8);
    put32(cut + 20, bw_rd32(m + 20) - 8);
    put32(cut + 28, 16);
    write_member(25 * BW_POKEGRA_SET + 4, cut, len - 8);
    /* 26 and 715: the same, with the cells' offset past the end */
    put32(cut + 28, 0x4000);
    write_member(26 * BW_POKEGRA_SET + 4, cut, len - 8);
    write_member(26 * BW_POKEGRA_SET + 2, cut, 16);
    for (i = 0; i < BW_POKEGRA_SET; i++) {
        (void)bw_narc_member(base, size, 25 * BW_POKEGRA_SET + i, &m, &n);
        write_member(BW_POKEGRA_MOD_SET * BW_POKEGRA_SET + i, m, n);
    }
    write_member(BW_POKEGRA_MOD_SET * BW_POKEGRA_SET + 13, cut, len - 8);
    free(cut);
    bw_set_data_root(root);
    bw_set_mod_root(MOD);
    if (bw_vfs_build_merged(BW_POKEGRA_REL, &img, &img_size) == 1) {
        BW_CHECK_EQ("the cut head comes out whole", is_set(img, img_size, 25, base, size, 25), 1);
        BW_CHECK_EQ("the broken set is the game's own", is_set(img, img_size, 26, base, size, 26), 1);
        BW_CHECK_EQ("the broken added set is the game's first",
                    is_set(img, img_size, BW_POKEGRA_MOD_SET, base, size, 0), 1);
        free(img);
    } else {
        BW_CHECK_EQ("the archive merges", 0, 1);
    }
    bw_set_mod_root(NULL);
    for (i = 0; i < (BW_POKEGRA_MOD_SET + 1) * BW_POKEGRA_SET; i++) {
        if (i >= BW_POKEGRA_MOD_SET * BW_POKEGRA_SET || (i >= 25 * BW_POKEGRA_SET && i < 27 * BW_POKEGRA_SET)) {
            snprintf(path, sizeof(path), MOD "/" BW_POKEGRA_REL "/%u", (unsigned)i);
            remove(path);
        }
    }
    RMDIR(MOD "/a/0/0/4");
    RMDIR(MOD "/a/0/0");
    RMDIR(MOD "/a/0");
    RMDIR(MOD "/a");
    RMDIR(MOD);
    free(base);
}

int main(int argc, char **argv)
{
    made();
    long_sheets();
    if (argc > 1 && argv[1] != NULL && argv[1][0] != '\0') {
        real_data(argv[1]);
    } else {
        printf("real data: skipped (no data root given)\n");
    }
    BW_REPORT("test_vfs_pokegra");
}
