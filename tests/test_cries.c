/*
 * tests/test_cries.c -- the cry a species plays (sdk/cries.c): numbers and
 * names in cries.txt, and the wave archives the game's cry buffer cannot
 * hold.  The archive's three readers are the game's; here they read a table
 * of files.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat_dir.h"
#include "plat_save.h"
#include "port.h"
#include "vfs.h"
#include "port_test.h"

extern void PM_VOICE_GetCryIndex(u32 species, u32 form, u32 *cryIndex);
extern void bw_cries_forget(void);

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* ------------------------------------------------------------------ */
/* The archive's readers                                               */
/* ------------------------------------------------------------------ */

#define FILES 1000u

static struct {
    u32 info;           /* the record: the file id */
    u32 size;           /* 0: no such entry */
    u8  head[0x4C];     /* the file's first bytes */
} g_file[FILES];

struct NNSSndArcWaveArcInfo;

struct NNSSndArcWaveArcInfo *NNS_SndArcGetWaveArcInfo(int entryNo)
{
    return (u32)entryNo < FILES && g_file[entryNo].size != 0 ? (struct NNSSndArcWaveArcInfo *)(void *)&g_file[entryNo].info
                                                             : NULL;
}

u32 NNS_SndArcGetFileSize(u32 fileId)
{
    return fileId < FILES ? g_file[fileId].size : 0;
}

int NNS_SndArcReadFile(u32 fileId, void *dst, int length, u32 offset)
{
    if (fileId >= FILES || offset + (u32)length > sizeof g_file[0].head) {
        return -1;
    }
    memcpy(dst, g_file[fileId].head + offset, (size_t)length);
    return length;
}

/* Wave archive `id`, one wave with a rate, `size` bytes. */
static void put_cry(u32 id, u32 size)
{
    u8 *h = g_file[id].head;

    memset(&g_file[id], 0, sizeof g_file[id]);
    g_file[id].info = id | 0x01000000u;     /* (a flag beside the file id) */
    g_file[id].size = size;
    put32(h + 8, size);
    put32(h + 0x38, 1);
    put32(h + 0x3C, 0x40);
    put32(h + 0x40, 0x3E80u << 16);         /* rate 16000 */
    put32(h + 0x44, 1047);                  /* timer */
}

/* ------------------------------------------------------------------ */
/* A sound archive with two named wave archives                        */
/* ------------------------------------------------------------------ */

/* SYMB, INFO, FAT and FILE with wave archives WAVE_A and WAVE_B, both the
 * file `swar`. */
static u32 make_archive(u8 *d)
{
    static const char names[] = "WAVE_A\0WAVE_B";
    const u32 symb = 0x40, info = 0xA0, fat = 0x100, file = 0x130;
    u32 k;

    memset(d, 0, 0x180);
    memcpy(d, "SDAT", 4);
    put32(d + 8, 0x180);
    put32(d + 0x10, symb);
    put32(d + 0x14, 0x60);
    put32(d + 0x18, info);
    put32(d + 0x1C, 0x60);
    put32(d + 0x20, fat);
    put32(d + 0x24, 12 + 16);
    put32(d + 0x28, file);
    put32(d + 0x2C, 0x50);
    memcpy(d + symb, "SYMB", 4);
    put32(d + symb + 4, 0x60);
    memcpy(d + info, "INFO", 4);
    put32(d + info + 4, 0x60);
    for (k = 0; k < 8; k++) {
        /* (the empty kinds share one empty table) */
        put32(d + symb + 8 + k * 4, k == 3 ? 0x2C : 0x28);
        put32(d + info + 8 + k * 4, k == 3 ? 0x2C : 0x28);
    }
    put32(d + symb + 0x2C, 2);
    put32(d + symb + 0x30, 0x40);
    put32(d + symb + 0x34, 0x47);
    memcpy(d + symb + 0x40, names, sizeof names);
    put32(d + info + 0x2C, 2);
    put32(d + info + 0x30, 0x40);
    put32(d + info + 0x34, 0x44);
    memcpy(d + fat, "FAT ", 4);
    put32(d + fat + 4, 12 + 16);
    put32(d + fat + 8, 1);
    put32(d + fat + 12, file + 0x10);
    put32(d + fat + 16, 0x40);
    memcpy(d + file, "FILE", 4);
    put32(d + file + 4, 0x50);
    memcpy(d + file + 0x10, "SWAR", 4);
    return 0x180;
}

static int put_file(const char *path, const void *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    int ok = f != NULL && fwrite(data, 1, size, f) == size;

    if (f != NULL) {
        fclose(f);
    }
    return ok;
}

static int put_mod(const char *dir, const char *name, const char *cries, const char *sounds)
{
    char path[200], text[200];

    snprintf(path, sizeof path, "cry_test/%s/eidos/tables", dir);
    if (bw_plat_mkdirs(path) != 0) {
        return 0;
    }
    snprintf(path, sizeof path, "cry_test/%s/eidos/tables/cries.txt", dir);
    if (!put_file(path, cries, strlen(cries))) {
        return 0;
    }
    snprintf(path, sizeof path, "cry_test/%s/eidos_mod.txt", dir);
    snprintf(text, sizeof text, "name = %s\n", name);
    if (!put_file(path, text, strlen(text))) {
        return 0;
    }
    if (sounds == NULL) {
        return 1;
    }
    snprintf(path, sizeof path, "cry_test/%s/wb_sound_data.sdat", dir);
    if (bw_plat_mkdirs(path) != 0) {
        return 0;
    }
    snprintf(path, sizeof path, "cry_test/%s/wb_sound_data.sdat/sdat.txt", dir);
    if (!put_file(path, sounds, strlen(sounds))) {
        return 0;
    }
    snprintf(path, sizeof path, "cry_test/%s/wb_sound_data.sdat/w", dir);
    return put_file(path, "SWAR0123456789ABCDEF", 20);
}

static u32 cry(u32 species, u32 form)
{
    u32 wave = 0xFFFFFFFFu;

    PM_VOICE_GetCryIndex(species, form, &wave);
    return wave;
}

static int test_names(void)
{
    static u8 d[0x180];

    BW_REQUIRE("the folder", bw_plat_mkdirs("cry_test/data") == 0);
    BW_REQUIRE("the archive", put_file("cry_test/data/wb_sound_data.sdat", d, make_archive(d)));
    BW_REQUIRE("mod one", put_mod("one", "Song One",
                                  "715 = 25  # a number\n"
                                  "716 = Song One:zap\n"
                                  "716.1 = two:zap\n"
                                  "717=WAVE_B\n"
                                  "718 = 9\n"
                                  "719 = 7\n"
                                  "720 = 1x\n"
                                  "721 =\n"
                                  "722 = 70000\n"
                                  "9 = 2\n"
                                  "723 = 2\n", "wavarc zap = w\n"));
    BW_REQUIRE("mod two", put_mod("two", "two",
                                  "718 = Song_One:zap\n"
                                  "719 = gone:zap\n"
                                  "724 = zap\n", "wavarc zap = w\n"));
    bw_set_data_root("cry_test/data");

    bw_set_mod_root("cry_test/one;cry_test/two");
    bw_cries_forget();
    BW_CHECK_EQ("a number", cry(715, 0), 25);
    BW_CHECK_EQ("a mod's archive", cry(716, 0), 2);
    BW_CHECK_EQ("a form's, of the mod after it", cry(716, 1), 3);
    BW_CHECK_EQ("a form with no line", cry(716, 2), 2);
    BW_CHECK_EQ("the game's by name", cry(717, 0), 1);
    BW_CHECK_EQ("a later mod's line, by key", cry(718, 0), 2);
    BW_CHECK_EQ("an unknown name leaves the line before it", cry(719, 0), 7);
    BW_CHECK_EQ("neither number nor name", cry(720, 0), 651);
    BW_CHECK_EQ("no value", cry(721, 0), 651);
    BW_CHECK_EQ("a number past 65535", cry(722, 0), 651);
    BW_CHECK_EQ("a plain name is no mod's", cry(724, 0), 651);
    BW_CHECK_EQ("a species of the game", cry(25, 0), 25);

    bw_set_mod_root("cry_test/two;cry_test/one");
    bw_cries_forget();
    BW_CHECK_EQ("the number follows the name", cry(716, 0), 3);
    BW_CHECK_EQ("and the other's", cry(716, 1), 2);

    /* no mod adds a sound: the names of the game's file */
    remove("cry_test/one/wb_sound_data.sdat/sdat.txt");
    bw_set_mod_root("cry_test/one");
    bw_cries_forget();
    BW_CHECK_EQ("the game's by name in the file", cry(717, 0), 1);
    BW_CHECK_EQ("no such mod's", cry(716, 0), 651);
    BW_CHECK_EQ("a number", cry(715, 0), 25);
    bw_set_mod_root(NULL);
    bw_cries_forget();
    return 0;
}

static int test_buffer(void)
{
    put_cry(1, 0x5C30);
    put_cry(2, 0x5C31);
    put_cry(3, 0x5C30);
    put32(g_file[3].head + 0x38, 0);
    put_cry(4, 0x5C30);
    put32(g_file[4].head + 0x44, 0);
    put_cry(5, 0x100);
    put32(g_file[5].head + 8, 0x200);
    put_cry(6, 0x100);
    put32(g_file[6].head + 0x3C, 0xF8);
    put_cry(7, 0x20);
    put_cry(9, 0x100);
    BW_CHECK_EQ("the largest cry", cry(1, 0), 1);
    BW_CHECK_EQ("one byte more", cry(2, 0), 651);
    BW_CHECK_EQ("the same again", cry(2, 0), 651);
    BW_CHECK_EQ("no wave", cry(3, 0), 651);
    BW_CHECK_EQ("no timer", cry(4, 0), 651);
    BW_CHECK_EQ("a size past the file", cry(5, 0), 651);
    BW_CHECK_EQ("a wave past the file", cry(6, 0), 651);
    BW_CHECK_EQ("a file without a head", cry(7, 0), 651);
    BW_CHECK_EQ("no such entry is the game's case", cry(8, 0), 8);
    bw_set_mod_root("cry_test/one");
    bw_cries_forget();
    BW_CHECK_EQ("a line's cry that is too large: the game's own", cry(9, 0), 9);
    BW_CHECK_EQ("an added species has none", cry(723, 0), 651);
    bw_set_mod_root(NULL);
    return 0;
}

int main(void)
{
    int rc = test_names();

    rc |= test_buffer();
    if (rc != 0) {
        bw_failures++;
    }
    BW_REPORT("cries");
}
