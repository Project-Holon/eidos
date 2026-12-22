/*
 * tests/test_png.c -- the PNG reader and the indexed writer (sdk/png.h):
 * compressed files with every row filter (RGBA, 2-bit palette colours, RGB
 * with a see-through colour), the writer's files read back (4 and 8 bits),
 * and the files it refuses (interlaced, 16 bits, cut short, a palette entry
 * the palette does not have).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "png.h"
#include "test_png_data.h"

static int g_fail;

#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); g_fail = 1; } } while (0)

static void test_rgba(void)
{
    BwPng p;
    char err[160];
    u32 x, y;
    int ok = 1;

    CHECK(bw_png_read(k_rgba, sizeof k_rgba, &p, err, sizeof err) == 0, "RGBA read");
    CHECK(p.width == 7 && p.height == 6 && !p.indexed, "RGBA size");
    for (y = 0; y < 6 && p.rgba != NULL; y++) {
        for (x = 0; x < 7; x++) {
            const u8 *q = p.rgba + (y * 7 + x) * 4;

            ok &= q[0] == x * 30 && q[1] == y * 40 && q[2] == x * y * 5 && q[3] == (x == y ? 0 : 255);
        }
    }
    CHECK(ok, "RGBA pixels through filters 0 to 4");
    bw_png_free(&p);
}

static void test_pal2(void)
{
    BwPng p;
    char err[160];
    u32 x, y;
    int ok = 1;

    CHECK(bw_png_read(k_pal2, sizeof k_pal2, &p, err, sizeof err) == 0, "2-bit read");
    CHECK(p.width == 5 && p.height == 3 && p.indexed && p.colours == 4, "2-bit size and palette");
    for (y = 0; y < 3 && p.index != NULL; y++) {
        for (x = 0; x < 5; x++) {
            ok &= p.index[y * 5 + x] == (x + y) % 4;
        }
    }
    CHECK(ok, "2-bit indices");
    CHECK(p.palette[0][3] == 0 && p.palette[1][3] == 255 && p.palette[1][0] == 255, "2-bit palette and tRNS");
    bw_png_free(&p);
}

static void test_rgb_key(void)
{
    BwPng p;
    char err[160];

    CHECK(bw_png_read(k_rgbkey, sizeof k_rgbkey, &p, err, sizeof err) == 0, "RGB read");
    CHECK(p.rgba != NULL && p.rgba[3] == 0 && p.rgba[7] == 255 && p.rgba[4] == 1 && p.rgba[4 * 4 + 3] == 0,
          "RGB see-through colour");
    bw_png_free(&p);
}

static void test_refused(void)
{
    BwPng p;
    char err[160];
    u8 deep[sizeof k_rgba];

    err[0] = '\0';
    CHECK(bw_png_read(k_interlaced, sizeof k_interlaced, &p, err, sizeof err) != 0 && strstr(err, "interlaced"),
          "interlaced refused");
    CHECK(bw_png_read(k_rgba, sizeof k_rgba - 20, &p, err, sizeof err) != 0, "cut short refused");
    CHECK(bw_png_read(k_rgba, 40, &p, err, sizeof err) != 0, "cut in the header refused");
    memcpy(deep, k_rgba, sizeof deep);
    deep[24] = 16;                      /* (IHDR's bit depth) */
    CHECK(bw_png_read(deep, sizeof deep, &p, err, sizeof err) != 0 && strstr(err, "16 bits"), "16 bits refused");
    CHECK(bw_png_read((const u8 *)"GIF89a", 6, &p, err, sizeof err) != 0, "not a PNG refused");
}

static void test_write(u32 colours, const char *path)
{
    u8 idx[9 * 5], pal[256][4];
    BwPng p;
    char err[160];
    u32 i;

    for (i = 0; i < sizeof idx; i++) {
        idx[i] = (u8)((i * 7u) % colours);
    }
    for (i = 0; i < colours; i++) {
        pal[i][0] = (u8)i;
        pal[i][1] = (u8)(255 - i);
        pal[i][2] = (u8)(i * 3);
        pal[i][3] = i == 0 ? 0 : 255;
    }
    CHECK(bw_png_write_indexed(path, 9, 5, idx, (const u8(*)[4])pal, colours) == 0, "write");
    CHECK(bw_png_load(path, &p, err, sizeof err) == 0, "written file read back");
    CHECK(p.indexed && p.width == 9 && p.height == 5 && p.colours == colours, "written size");
    CHECK(p.index != NULL && memcmp(p.index, idx, sizeof idx) == 0, "written indices");
    CHECK(memcmp(p.palette, pal, colours * 4) == 0, "written palette with tRNS");
    bw_png_free(&p);
    remove(path);
}

static void test_bad_index(void)
{
    u8 idx[4] = { 0, 1, 2, 3 }, pal[4][4] = { { 0 } };
    BwPng p;
    char err[160], path[] = "test_png_bad.png";
    FILE *f;
    long n;
    u8 *d;

    /* written with 4 colours, then the palette cut to 2: entries 2 and 3 are not in it */
    CHECK(bw_png_write_indexed(path, 4, 1, idx, (const u8(*)[4])pal, 4) == 0, "bad index file");
    f = fopen(path, "rb");
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    d = (u8 *)malloc((size_t)n);
    if (fread(d, 1, (size_t)n, f) != (size_t)n) {
        g_fail = 1;
    }
    fclose(f);
    /* PLTE follows IHDR (8 + 25): its length 12 becomes 6 and the 6 bytes after it drop */
    d[33 + 3] = 6;
    memmove(d + 33 + 8 + 6, d + 33 + 8 + 12, (size_t)n - (33 + 8 + 12));
    CHECK(bw_png_read(d, (size_t)n - 6, &p, err, sizeof err) != 0 && strstr(err, "palette entry 2"),
          "a pixel past the palette refused");
    free(d);
    remove(path);
}

int main(void)
{
    test_rgba();
    test_pal2();
    test_rgb_key();
    test_refused();
    test_write(16, "test_png_4.png");
    test_write(40, "test_png_8.png");
    test_bad_index();
    printf(g_fail ? "test_png: FAILED\n" : "test_png: ok\n");
    return g_fail;
}
