/*
 * tests/test_vfs_sdat.c -- the sound archive append merge (sdk/vfs_sdat.c).
 *
 * The synthetic half builds a tiny archive in memory (2 sequences, 2 banks,
 * 2 wave archives, 1 player, all named), merges two mods' additions and
 * parses the result with the port's own reader (engine/audio/sdat.c).  It
 * checks that the counts grew, that every original record, name and file is
 * unchanged, that new ids follow the mod load order, that the SYMB names are
 * `<mod>:<name>`, and that the only original bytes that differ are the
 * header and the two block heads.  The grammar, the error paths and the
 * no-mod copy are covered too.  Replace lines are checked on it as well:
 * whole files and single waves, the order of two mods, and each fault.
 *
 * The data half (argv[1] is the data root; skipped without the file) merges
 * one wave archive, one bank and one sequence into the real archive and runs
 * the same preservation checks over its 2076 sequences, 1986 banks and 3874
 * files.  It replaces a cry, a shared bank, a sound effect and a song in it,
 * and puts waves of the game's archives in their own places.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "mod_table.h"
#include "plat_dir.h"
#include "plat_save.h"
#include "port.h"
#include "vfs.h"
#include "vfs_sdat.h"
#include "port_test.h"

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static void put16(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static u32 get32(const u8 *p)
{
    return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

/* ------------------------------------------------------------------ */
/* The synthetic archive                                               */
/* ------------------------------------------------------------------ */

#define TINY_MAX 4096

typedef struct {
    u8  d[TINY_MAX];
    u32 size;
} Tiny;

static const char *g_names[8][2] = {
    { "SEQ_A", "SEQ_B" }, { 0, 0 }, { "BANK_A", "BANK_B" },
    { "WAVE_A", "WAVE_B" }, { "PLAYER_0", 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }
};
static const u32 g_counts[8] = { 2, 0, 2, 2, 1, 0, 0, 0 };

/* A file's bytes: 4-byte magic, then a pattern from a seed. */
static u32 make_file(u8 *dst, const char *magic, u8 seed, u32 len)
{
    u32 i;
    memcpy(dst, magic, 4);
    for (i = 4; i < len; i++) {
        dst[i] = (u8)(seed * 13u + i * 5u);
    }
    return len;
}

static void build_tiny(Tiny *t)
{
    u8 *d = t->d;
    u32 symb = 0x40, symb_size, info, info_size, fat, fat_size, file, k, i, pos, recs;
    u32 tab[8], stab[8], str, fpos;
    u32 file_len[6] = { 32, 36, 40, 44, 48, 52 };
    const char *magics[6] = { "SSEQ", "SSEQ", "SBNK", "SBNK", "SWAR", "SWAR" };

    memset(t, 0, sizeof(*t));
    /* SYMB: header, 8 tables, strings. */
    pos = symb + 8 + 8 * 4;
    for (k = 0; k < 8; k++) {
        stab[k] = pos - symb;
        put32(d + symb + 8 + k * 4, stab[k]);
        put32(d + pos, g_counts[k]);
        pos += 4 + g_counts[k] * 4;
    }
    str = pos;
    for (k = 0; k < 8; k++) {
        for (i = 0; i < g_counts[k]; i++) {
            put32(d + symb + stab[k] + 4 + i * 4, g_names[k][i] ? str - symb : 0);
            if (g_names[k][i]) {
                strcpy((char *)d + str, g_names[k][i]);
                str += (u32)strlen(g_names[k][i]) + 1;
            }
        }
    }
    str = (str + 3) & ~3u;
    memcpy(d + symb, "SYMB", 4);
    symb_size = str - symb;
    put32(d + symb + 4, symb_size);

    /* INFO. */
    info = str;
    pos = info + 8 + 8 * 4;
    for (k = 0; k < 8; k++) {
        tab[k] = pos - info;
        put32(d + info + 8 + k * 4, tab[k]);
        put32(d + pos, g_counts[k]);
        pos += 4 + g_counts[k] * 4;
    }
    recs = pos;
    for (i = 0; i < 2; i++) { /* SEQ: file i, bank i, volume, cpr, ppr, player */
        put32(d + info + tab[0] + 4 + i * 4, recs - info);
        put32(d + recs, i);
        put16(d + recs + 4, i);
        d[recs + 6] = (u8)(100 + i);
        d[recs + 7] = (u8)(10 + i);
        d[recs + 8] = (u8)(20 + i);
        d[recs + 9] = (u8)(1 + i);
        recs += 12;
    }
    for (i = 0; i < 2; i++) { /* BANK: file 2+i, wave arc i */
        put32(d + info + tab[2] + 4 + i * 4, recs - info);
        put32(d + recs, 2 + i);
        put16(d + recs + 4, i);
        put16(d + recs + 6, 0xFFFF);
        put16(d + recs + 8, 0xFFFF);
        put16(d + recs + 10, 0xFFFF);
        recs += 12;
    }
    for (i = 0; i < 2; i++) { /* WAVARC: file 4+i */
        put32(d + info + tab[3] + 4 + i * 4, recs - info);
        put32(d + recs, 4 + i);
        recs += 4;
    }
    put32(d + info + tab[4] + 4, recs - info); /* PLAYER */
    d[recs] = 8;
    put16(d + recs + 2, 0x00FF);
    put32(d + recs + 4, 10200);
    recs += 8;
    memcpy(d + info, "INFO", 4);
    info_size = recs - info;
    put32(d + info + 4, info_size);

    /* FAT then FILE. */
    fat = recs;
    fat_size = 12 + 6 * 16;
    file = fat + fat_size;
    fpos = file + 8;
    for (i = 0; i < 6; i++) {
        make_file(d + fpos, magics[i], (u8)(i + 1), file_len[i]);
        put32(d + fat + 12 + i * 16, fpos);
        put32(d + fat + 12 + i * 16 + 4, file_len[i]);
        fpos += (file_len[i] + 3) & ~3u;
    }
    memcpy(d + fat, "FAT ", 4);
    put32(d + fat + 4, fat_size);
    put32(d + fat + 8, 6);
    memcpy(d + file, "FILE", 4);
    put32(d + file + 4, fpos - file);
    t->size = fpos;

    memcpy(d, "SDAT", 4);
    put32(d + 4, 0x0100FEFFu);
    put32(d + 8, t->size);
    put16(d + 0x0C, 0x40);
    put16(d + 0x0E, 4);
    put32(d + 0x10, symb);
    put32(d + 0x14, symb_size);
    put32(d + 0x18, info);
    put32(d + 0x1C, info_size);
    put32(d + 0x20, fat);
    put32(d + 0x24, fat_size);
    put32(d + 0x28, file);
    put32(d + 0x2C, fpos - file);
}

/* ------------------------------------------------------------------ */
/* Preservation: nothing original changed                              */
/* ------------------------------------------------------------------ */

static int in_range(u32 i, u32 lo, u32 hi) { return i >= lo && i < hi; }

/* Every original byte is equal except the header's size and block fields and
 * the size and table-offset fields at the head of INFO and SYMB. */
static int bytes_preserved(const u8 *base, u32 bs, const u8 *out)
{
    u32 info = (u32)base[0x18] | ((u32)base[0x19] << 8) | ((u32)base[0x1A] << 16)
             | ((u32)base[0x1B] << 24);
    u32 symb = (u32)base[0x10] | ((u32)base[0x11] << 8) | ((u32)base[0x12] << 16)
             | ((u32)base[0x13] << 24);
    u32 i, bad = 0;

    for (i = 0; i < bs; i++) {
        if (base[i] == out[i]) {
            continue;
        }
        if (in_range(i, 0x08, 0x0C) || in_range(i, 0x10, 0x28)
            || in_range(i, info + 4, info + 0x28) || in_range(i, symb + 4, symb + 0x28)) {
            continue;
        }
        bad++;
    }
    return bad == 0;
}

/* Every original record, name and file reads the same in both parses. */
static int records_preserved(const BwSdat *a, const BwSdat *b)
{
    u32 i, n;
    BwBlob fa, fb;

    n = bw_sdat_count(a, BW_SDAT_SEQ);
    for (i = 0; i < n; i++) {
        BwSdatSeqRecord x, y;
        int ra = bw_sdat_seq_record(a, i, &x), rb = bw_sdat_seq_record(b, i, &y);
        /* Field by field: the structs have padding bytes. */
        if (ra != rb) return 0;
        if (ra == 0 && (x.file_id != y.file_id || x.bank != y.bank || x.volume != y.volume
                        || x.channel_pressure != y.channel_pressure
                        || x.player_priority != y.player_priority
                        || x.player_no != y.player_no)) return 0;
    }
    n = bw_sdat_count(a, BW_SDAT_BANK);
    for (i = 0; i < n; i++) {
        BwSdatBankRecord x, y;
        int ra = bw_sdat_bank_record(a, i, &x), rb = bw_sdat_bank_record(b, i, &y);
        if (ra != rb || (ra == 0 && memcmp(&x, &y, sizeof(x)) != 0)) return 0;
    }
    n = bw_sdat_count(a, BW_SDAT_WAVARC);
    for (i = 0; i < n; i++) {
        u32 x = 0, y = 0;
        int ra = bw_sdat_wavarc_fileid(a, i, &x), rb = bw_sdat_wavarc_fileid(b, i, &y);
        if (ra != rb || x != y) return 0;
    }
    n = bw_sdat_count(a, BW_SDAT_PLAYER);
    if (bw_sdat_count(b, BW_SDAT_PLAYER) != n) return 0;
    for (i = 0; i < n; i++) {
        BwSdatPlayerRecord x, y;
        int ra = bw_sdat_player_record(a, i, &x), rb = bw_sdat_player_record(b, i, &y);
        if (ra != rb) return 0;
        if (ra == 0 && (x.seq_max != y.seq_max || x.channel_bitmask != y.channel_bitmask
                        || x.heap_size != y.heap_size)) return 0;
    }
    for (i = 0; i < 8; i++) {
        u32 j;
        n = bw_sdat_count(a, (BwSdatKind)i);
        for (j = 0; j < n; j++) {
            const char *na = bw_sdat_name(a, (BwSdatKind)i, j);
            const char *nb = bw_sdat_name(b, (BwSdatKind)i, j);
            if ((na == NULL) != (nb == NULL) || (na != NULL && strcmp(na, nb) != 0)) return 0;
        }
    }
    for (i = 0; i < a->fat_count; i++) {
        if (bw_sdat_raw_file(a, i, &fa) != 0 || bw_sdat_raw_file(b, i, &fb) != 0
            || fa.size != fb.size || memcmp(fa.data, fb.data, fa.size) != 0) return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Cases                                                               */
/* ------------------------------------------------------------------ */

static int g_failed_here;

#define CHECK(label, cond) do { bw_checks++; if (!(cond)) { bw_failures++; \
    printf("  FAIL %-40s (%s)\n", (label), #cond); g_failed_here = 1; } } while (0)

static int test_parse(void)
{
    BwSdatDecl d;
    char err[200];
    const char *good =
        "# a comment\n"
        "wavarc w1 = w1.swar   # trailing comment\r\n"
        "\n"
        "bank b1 = b1.sbnk wavarc=w1,#5,Other:w\n"
        "seq s1 = s1.sseq bank=#7 volume=100 cpr=3 ppr=4 player=5\n"
        "seq s2 = s2.sseq bank=b1\n";

    BW_REQUIRE("parse good", bw_sdat_parse_decl(good, &d, err, sizeof(err)) == 0);
    BW_CHECK_EQ("entries", d.count, 4);
    BW_CHECK_EQ("kind0", d.entries[0].kind, BW_SDATM_WAVARC);
    BW_CHECK_EQ("bank refs", d.entries[1].nrefs, 3);
    BW_CHECK_EQ("bank ref 1", strcmp(d.entries[1].refs[1], "#5"), 0);
    BW_CHECK_EQ("bank ref 2", strcmp(d.entries[1].refs[2], "Other:w"), 0);
    BW_CHECK_EQ("seq bank ref", strcmp(d.entries[2].refs[0], "#7"), 0);
    BW_CHECK_EQ("seq volume", d.entries[2].volume, 100);
    BW_CHECK_EQ("seq cpr", d.entries[2].cpr, 3);
    BW_CHECK_EQ("seq ppr", d.entries[2].ppr, 4);
    BW_CHECK_EQ("seq player", d.entries[2].player, 5);
    BW_CHECK_EQ("default volume", d.entries[3].volume, 127);
    BW_CHECK_EQ("default cpr", d.entries[3].cpr, 64);
    BW_CHECK_EQ("default player", d.entries[3].player, 0);
    bw_sdat_decl_free(&d);

    BW_CHECK_EQ("dup name", bw_sdat_parse_decl("wavarc a = a\nwavarc a = b\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("bad kind", bw_sdat_parse_decl("song a = a\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("volume range", bw_sdat_parse_decl("seq a = a bank=#0 volume=128\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("player range", bw_sdat_parse_decl("seq a = a bank=#0 player=8\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("no bank", bw_sdat_parse_decl("seq a = a\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("no wavarc", bw_sdat_parse_decl("bank a = a\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("five wavarcs", bw_sdat_parse_decl("bank a = a wavarc=a,b,c,d,e\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("key on wrong kind", bw_sdat_parse_decl("wavarc a = a volume=1\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("missing eq", bw_sdat_parse_decl("wavarc a a\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("bad name", bw_sdat_parse_decl("wavarc a:b = a\n", &d, err, sizeof(err)), -1);
    BW_CHECK_EQ("error text", strstr(err, "line 1") != NULL, 1);
    BW_CHECK_EQ("empty text", bw_sdat_parse_decl("# nothing\n", &d, err, sizeof(err)), 0);
    BW_CHECK_EQ("empty count", d.count, 0);
    bw_sdat_decl_free(&d);
    return g_failed_here;
}

static int test_synthetic(void)
{
    static Tiny t;
    u8 fa_w[40], fa_b[44], fa_s[48], fb_s2[36], fb_s3[36], bad[40];
    BwSdatDecl da, db;
    char err[200];
    BwSdatFile files_a[3], files_b[2];
    BwSdatAdd adds[2];
    u8 *out = NULL;
    u32 out_size = 0, id;
    BwSdat o, orig;
    BwSdatSeqRecord sr;
    BwSdatBankRecord br;
    BwBlob blob;
    u32 wf;
    u32 k;

    build_tiny(&t);
    make_file(fa_w, "SWAR", 21, sizeof(fa_w));
    make_file(fa_b, "SBNK", 22, sizeof(fa_b));
    make_file(fa_s, "SSEQ", 23, sizeof(fa_s));
    make_file(fb_s2, "SSEQ", 24, sizeof(fb_s2));
    make_file(fb_s3, "SSEQ", 25, sizeof(fb_s3));
    make_file(bad, "XXXX", 26, sizeof(bad));

    BW_REQUIRE("parse A", bw_sdat_parse_decl(
        "wavarc w1 = w1.swar\n"
        "seq s1 = s1.sseq bank=b1 volume=100 cpr=11 ppr=12 player=3\n"
        "bank b1 = b1.sbnk wavarc=w1,WAVE_B\n", &da, err, sizeof(err)) == 0);
    BW_REQUIRE("parse B", bw_sdat_parse_decl(
        "seq s2 = s2.sseq bank=A:b1\n"
        "seq s3 = s3.sseq bank=BANK_B volume=7\n", &db, err, sizeof(err)) == 0);
    files_a[0].name = "w1.swar"; files_a[0].data = fa_w; files_a[0].size = sizeof(fa_w);
    files_a[1].name = "b1.sbnk"; files_a[1].data = fa_b; files_a[1].size = sizeof(fa_b);
    files_a[2].name = "s1.sseq"; files_a[2].data = fa_s; files_a[2].size = sizeof(fa_s);
    files_b[0].name = "s2.sseq"; files_b[0].data = fb_s2; files_b[0].size = sizeof(fb_s2);
    files_b[1].name = "s3.sseq"; files_b[1].data = fb_s3; files_b[1].size = sizeof(fb_s3);
    adds[0].mod_name = "A"; adds[0].decl = &da; adds[0].files = files_a; adds[0].file_count = 3;
    adds[1].mod_name = "B"; adds[1].decl = &db; adds[1].files = files_b; adds[1].file_count = 2;

    BW_REQUIRE("merge", bw_vfs_sdat_merge(t.d, t.size, adds, 2, &out, &out_size) == 0);
    BW_REQUIRE("out set", out != NULL && out_size > t.size);
    BW_REQUIRE("open base", bw_sdat_open(&orig, t.d, t.size) == 0);
    BW_REQUIRE("open merged", bw_sdat_open(&o, out, out_size) == 0);

    BW_CHECK_EQ("header file size", (long)((u32)out[8] | ((u32)out[9] << 8) | ((u32)out[10] << 16)
                                          | ((u32)out[11] << 24)), (long)out_size);
    BW_CHECK_EQ("seq count", bw_sdat_count(&o, BW_SDAT_SEQ), 5);
    BW_CHECK_EQ("bank count", bw_sdat_count(&o, BW_SDAT_BANK), 3);
    BW_CHECK_EQ("wavarc count", bw_sdat_count(&o, BW_SDAT_WAVARC), 3);
    BW_CHECK_EQ("player count", bw_sdat_count(&o, BW_SDAT_PLAYER), 1);
    BW_CHECK_EQ("fat count", o.fat_count, 6 + 5);
    CHECK("original bytes", bytes_preserved(t.d, t.size, out));
    CHECK("original records", records_preserved(&orig, &o));

    /* Ids in load order: A then B. */
    BW_CHECK_EQ("A:s1 id", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "A:s1", &id), 0);
    BW_CHECK_EQ("A:s1 value", id, 2);
    BW_CHECK_EQ("B:s2 id", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "B:s2", &id), 0);
    BW_CHECK_EQ("B:s2 value", id, 3);
    BW_CHECK_EQ("B:s3 id", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "B:s3", &id), 0);
    BW_CHECK_EQ("B:s3 value", id, 4);
    BW_CHECK_EQ("A:b1", bw_sdat_lookup(out, out_size, BW_SDATM_BANK, "A:b1", &id), 0);
    BW_CHECK_EQ("A:b1 value", id, 2);
    BW_CHECK_EQ("A:w1", bw_sdat_lookup(out, out_size, BW_SDATM_WAVARC, "A:w1", &id), 0);
    BW_CHECK_EQ("A:w1 value", id, 2);
    BW_CHECK_EQ("vanilla name", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "SEQ_B", &id), 0);
    BW_CHECK_EQ("vanilla value", id, 1);
    BW_CHECK_EQ("absent", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "A:nope", &id), -1);
    BW_CHECK_EQ("wrong kind", bw_sdat_lookup(out, out_size, BW_SDATM_BANK, "A:s1", &id), -1);
    BW_CHECK_EQ("find via reader", bw_sdat_find(&o, BW_SDAT_SEQ, "B:s3"), 4);
    CHECK("name via reader", strcmp(bw_sdat_name(&o, BW_SDAT_BANK, 2), "A:b1") == 0);

    /* Records. */
    BW_REQUIRE("A:s1 record", bw_sdat_seq_record(&o, 2, &sr) == 0);
    BW_CHECK_EQ("s1 bank", sr.bank, 2);
    BW_CHECK_EQ("s1 volume", sr.volume, 100);
    BW_CHECK_EQ("s1 cpr", sr.channel_pressure, 11);
    BW_CHECK_EQ("s1 ppr", sr.player_priority, 12);
    BW_CHECK_EQ("s1 player", sr.player_no, 3);
    BW_CHECK_EQ("s1 file id", sr.file_id, 6 + 2);   /* wavarc, bank, then seq */
    BW_REQUIRE("B:s2 record", bw_sdat_seq_record(&o, 3, &sr) == 0);
    BW_CHECK_EQ("s2 bank (A:b1)", sr.bank, 2);
    BW_CHECK_EQ("s2 default volume", sr.volume, 127);
    BW_REQUIRE("B:s3 record", bw_sdat_seq_record(&o, 4, &sr) == 0);
    BW_CHECK_EQ("s3 bank (BANK_B)", sr.bank, 1);
    BW_CHECK_EQ("s3 volume", sr.volume, 7);
    BW_REQUIRE("A:b1 record", bw_sdat_bank_record(&o, 2, &br) == 0);
    BW_CHECK_EQ("b1 wave 0 (A:w1)", br.wave_arc[0], 2);
    BW_CHECK_EQ("b1 wave 1 (WAVE_B)", br.wave_arc[1], 1);
    BW_CHECK_EQ("b1 wave 2", br.wave_arc[2], 0xFFFF);
    BW_CHECK_EQ("b1 wave 3", br.wave_arc[3], 0xFFFF);
    BW_REQUIRE("A:w1 file", bw_sdat_wavarc_fileid(&o, 2, &wf) == 0);
    BW_CHECK_EQ("w1 file id", wf, 6);

    /* File bytes. */
    BW_REQUIRE("w1 bytes", bw_sdat_raw_file(&o, 6, &blob) == 0);
    BW_CHECK_EQ("w1 size", blob.size, sizeof(fa_w));
    CHECK("w1 content", memcmp(blob.data, fa_w, sizeof(fa_w)) == 0);
    BW_REQUIRE("b1 bytes", bw_sdat_raw_file(&o, 7, &blob) == 0);
    CHECK("b1 content", blob.size == sizeof(fa_b) && memcmp(blob.data, fa_b, sizeof(fa_b)) == 0);
    BW_REQUIRE("s1 bytes", bw_sdat_raw_file(&o, 8, &blob) == 0);
    CHECK("s1 content", blob.size == sizeof(fa_s) && memcmp(blob.data, fa_s, sizeof(fa_s)) == 0);
    BW_REQUIRE("s3 bytes", bw_sdat_raw_file(&o, 10, &blob) == 0);
    CHECK("s3 content", blob.size == sizeof(fb_s3) && memcmp(blob.data, fb_s3, sizeof(fb_s3)) == 0);
    for (k = 6; k < 11; k++) {
        BW_REQUIRE("new file", bw_sdat_raw_file(&o, k, &blob) == 0);
        CHECK("new file after old data", (size_t)(blob.data - out) >= t.size);
        CHECK("new file aligned", ((blob.data - out) & 3) == 0);
    }
    bw_sdat_close(&o);
    bw_sdat_close(&orig);
    free(out);

    /* Load order matters: B then A gives B's first sequence id 2. */
    {
        BwSdatAdd rev[2];
        rev[0] = adds[1];
        rev[1] = adds[0];
        /* B refers to A:b1, which a reversed list still resolves (ids are
         * assigned before references are read). */
        BW_REQUIRE("merge reversed", bw_vfs_sdat_merge(t.d, t.size, rev, 2, &out, &out_size) == 0);
        BW_CHECK_EQ("B first", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "B:s2", &id), 0);
        BW_CHECK_EQ("B:s2 now 2", id, 2);
        BW_CHECK_EQ("A:s1 now 4", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "A:s1", &id), 0);
        BW_CHECK_EQ("A:s1 value 4", id, 4);
        free(out);
        out = NULL;
    }

    /* No mods: a plain copy. */
    BW_REQUIRE("merge none", bw_vfs_sdat_merge(t.d, t.size, NULL, 0, &out, &out_size) == 0);
    CHECK("copy", out_size == t.size && memcmp(out, t.d, t.size) == 0);
    free(out);
    out = NULL;

    /* Failures: an unresolved reference, a wrong magic, a missing file. */
    {
        BwSdatDecl dx;
        BwSdatFile fx[1];
        BwSdatAdd ax;

        ax.mod_name = "X"; ax.decl = &dx; ax.files = fx; ax.file_count = 1;
        fx[0].name = "s.sseq"; fx[0].data = fa_s; fx[0].size = sizeof(fa_s);

        BW_REQUIRE("parse X1", bw_sdat_parse_decl("seq s = s.sseq bank=NoSuchBank\n", &dx, err, sizeof(err)) == 0);
        BW_CHECK_EQ("unresolved", bw_vfs_sdat_merge(t.d, t.size, &ax, 1, &out, &out_size), -1);
        CHECK("no output on failure", out == NULL);
        bw_sdat_decl_free(&dx);

        BW_REQUIRE("parse X2", bw_sdat_parse_decl("seq s = s.sseq bank=#2\n", &dx, err, sizeof(err)) == 0);
        BW_CHECK_EQ("bank id out of range", bw_vfs_sdat_merge(t.d, t.size, &ax, 1, &out, &out_size), -1);
        bw_sdat_decl_free(&dx);

        BW_REQUIRE("parse X3", bw_sdat_parse_decl("seq s = s.sseq bank=#1\n", &dx, err, sizeof(err)) == 0);
        fx[0].data = bad; fx[0].size = sizeof(bad);
        BW_CHECK_EQ("wrong magic", bw_vfs_sdat_merge(t.d, t.size, &ax, 1, &out, &out_size), -1);
        fx[0].name = "other.sseq";
        fx[0].data = fa_s; fx[0].size = sizeof(fa_s);
        BW_CHECK_EQ("missing file", bw_vfs_sdat_merge(t.d, t.size, &ax, 1, &out, &out_size), -1);
        fx[0].name = "s.sseq";
        BW_CHECK_EQ("ok after fixes", bw_vfs_sdat_merge(t.d, t.size, &ax, 1, &out, &out_size), 0);
        free(out);
        out = NULL;
        bw_sdat_decl_free(&dx);
    }
    bw_sdat_decl_free(&da);
    bw_sdat_decl_free(&db);
    return g_failed_here;
}

/* ------------------------------------------------------------------ */
/* Replaced entries                                                    */
/* ------------------------------------------------------------------ */

/* A wave: `words` words of samples of the pattern `seed`. */
static u32 put_wave(u8 *d, u8 seed, u32 words)
{
    u32 i;

    memset(d, 0, 12);
    put16(d + 2, 16000);
    put16(d + 4, 1047);
    put16(d + 6, 1);                    /* the loop starts at word 1 */
    put32(d + 8, words - 1);
    for (i = 0; i < words * 4; i++) {
        d[12 + i] = (u8)(seed + i);
    }
    return 12 + words * 4;
}

/* A wave archive of `n` waves, wave i with i + 2 words of the pattern seed + i. */
static u32 make_swar(u8 *d, u8 seed, u32 n)
{
    u32 at = 0x3C + n * 4, i;

    memset(d, 0, at);
    memcpy(d, "SWAR", 4);
    put32(d + 4, 0x0100FEFFu);
    put16(d + 0x0C, 0x10);
    put16(d + 0x0E, 1);
    memcpy(d + 0x10, "DATA", 4);
    put32(d + 0x38, n);
    for (i = 0; i < n; i++) {
        put32(d + 0x3C + i * 4, at);
        at += put_wave(d + at, (u8)(seed + i), i + 2);
    }
    put32(d + 8, at);
    put32(d + 0x14, at - 0x10);
    return at;
}

static u32 make_swav(u8 *d, u8 seed, u32 words)
{
    u32 n = 0x18 + put_wave(d + 0x18, seed, words);

    memset(d, 0, 0x18);
    memcpy(d, "SWAV", 4);
    put32(d + 4, 0x0100FEFFu);
    put32(d + 8, n);
    put16(d + 0x0C, 0x10);
    put16(d + 0x0E, 1);
    memcpy(d + 0x10, "DATA", 4);
    put32(d + 0x14, n - 0x10);
    return n;
}

/* The file of an entry of a merged archive. */
static BwBlob file_of_entry(const BwSdat *o, BwSdatKind kind, u32 id)
{
    BwSdatSeqRecord s;
    BwSdatBankRecord b;
    BwBlob blob;
    u32 fid = 0xFFFFFFFFu;

    memset(&blob, 0, sizeof blob);
    if (kind == BW_SDAT_SEQ && bw_sdat_seq_record(o, id, &s) == 0) {
        fid = s.file_id;
    } else if (kind == BW_SDAT_BANK && bw_sdat_bank_record(o, id, &b) == 0) {
        fid = b.file_id;
    } else if (kind == BW_SDAT_WAVARC) {
        (void)bw_sdat_wavarc_fileid(o, id, &fid);
    }
    (void)bw_sdat_raw_file(o, fid, &blob);
    return blob;
}

static int same_file(BwBlob f, const u8 *data, u32 size)
{
    return f.data != NULL && f.size == size && memcmp(f.data, data, size) == 0;
}

static int test_replace(void)
{
    static Tiny t;
    static u8 w2[1024], w3[1024], want[1024];
    u8 s[48], b[44], v1[128], v2[128], bad[40];
    u32 n2, n3, nv1, nv2, out_size = 0, id, k;
    BwSdatDecl da, db;
    BwSdatFile fa[8];
    BwSdatAdd adds[2];
    BwSdat o, orig;
    BwSdatSeqRecord sr, sr0;
    BwSdatBankRecord br;
    char err[200];
    u8 *out = NULL;

    printf("replaced entries\n");
    g_failed_here = 0;
    build_tiny(&t);
    make_file(s, "SSEQ", 41, sizeof(s));
    make_file(b, "SBNK", 42, sizeof(b));
    make_file(bad, "XXXX", 43, sizeof(bad));
    n2 = make_swar(w2, 50, 2);
    n3 = make_swar(w3, 60, 3);
    nv1 = make_swav(v1, 70, 9);
    nv2 = make_swav(v2, 80, 1);
    fa[0].name = "s"; fa[0].data = s; fa[0].size = sizeof(s);
    fa[1].name = "b"; fa[1].data = b; fa[1].size = sizeof(b);
    fa[2].name = "w2"; fa[2].data = w2; fa[2].size = n2;
    fa[3].name = "w3"; fa[3].data = w3; fa[3].size = n3;
    fa[4].name = "v1"; fa[4].data = v1; fa[4].size = nv1;
    fa[5].name = "v2"; fa[5].data = v2; fa[5].size = nv2;
    fa[6].name = "bad"; fa[6].data = bad; fa[6].size = sizeof(bad);
    fa[7].name = "gone"; fa[7].data = NULL; fa[7].size = 0;
    adds[0].mod_name = "A"; adds[0].decl = &da; adds[0].files = fa; adds[0].file_count = 8;
    adds[1].mod_name = "B"; adds[1].decl = &db; adds[1].files = fa; adds[1].file_count = 8;

    /* the grammar */
    BW_REQUIRE("parse", bw_sdat_parse_decl("replace wavarc #1351 = a.swar  # a comment\n"
                                           "replace wave WAVE_A:12 = a.swav #7\n"
                                           "\treplace  seq\t#3 = a\n", &da, err, sizeof(err)) == 0);
    BW_CHECK_EQ("lines", da.count, 3);
    BW_CHECK_EQ("a number", strcmp(da.entries[0].refs[0], "#1351"), 0);
    BW_CHECK_EQ("replace", da.entries[0].replace, 1);
    BW_CHECK_EQ("a whole one", da.entries[0].one_wave, 0);
    BW_CHECK_EQ("a wave's archive", strcmp(da.entries[1].refs[0], "WAVE_A"), 0);
    BW_CHECK_EQ("one wave", da.entries[1].one_wave, 1);
    BW_CHECK_EQ("its index", da.entries[1].wave_index, 12);
    BW_CHECK_EQ("its kind", da.entries[1].kind, BW_SDATM_WAVARC);
    BW_CHECK_EQ("the line of it", da.entries[2].line, 3);
    BW_CHECK_EQ("the comment is cut", strcmp(da.entries[0].file, "a.swar"), 0);
    BW_CHECK_EQ("spaces and tabs", strcmp(da.entries[2].refs[0], "#3"), 0);
    bw_sdat_decl_free(&da);
    BW_CHECK_EQ("a comment for a name", bw_sdat_parse_decl("replace wavarc # a = b\n", &da, err, sizeof(err)), -1);
    BW_CHECK_EQ("no index", bw_sdat_parse_decl("replace wave WAVE_A = a\n", &da, err, sizeof(err)), -1);
    BW_CHECK_EQ("no number", bw_sdat_parse_decl("replace wave WAVE_A:x = a\n", &da, err, sizeof(err)), -1);
    BW_CHECK_EQ("no such kind", bw_sdat_parse_decl("replace player a = a\n", &da, err, sizeof(err)), -1);
    BW_CHECK_EQ("no values", bw_sdat_parse_decl("replace seq a = a volume=3\n", &da, err, sizeof(err)), -1);
    BW_CHECK_EQ("no file", bw_sdat_parse_decl("replace seq a =\n", &da, err, sizeof(err)), -1);

    /* A replaces a wave archive, a sequence and one wave; B, later, adds a
     * bank on that archive, replaces the archive again, and other waves. */
    BW_REQUIRE("parse A", bw_sdat_parse_decl("replace wave WAVE_A:1 = v1\n"
                                             "replace wave WAVE_A:0 = v1\n"
                                             "replace wavarc WAVE_A = w2\n"
                                             "replace seq #1 = s\n"
                                             "seq s = s bank=BANK_A\n", &da, err, sizeof(err)) == 0);
    BW_REQUIRE("parse B", bw_sdat_parse_decl("replace wave #0:1 = v2\n"
                                             "replace wavarc #0 = w3\n"
                                             "bank b = b wavarc=WAVE_A\n"
                                             "replace wave WAVE_A:3 = v1\n"         /* past its end */
                                             "replace wave WAVE_B:0 = v1\n"         /* not a whole archive */
                                             "replace wavarc WAVE_X = w2\n"         /* no such entry */
                                             "replace wavarc #2 = w2\n"             /* the first id past the game's */
                                             "replace wavarc A:w = w2\n"            /* a mod's */
                                             "replace bank BANK_A = w2\n"           /* not a bank */
                                             "replace bank BANK_B = gone\n"         /* not there */
                                             "replace wave WAVE_A:2 = bad\n", &db, err, sizeof(err)) == 0);
    BW_REQUIRE("merge", bw_vfs_sdat_merge(t.d, t.size, adds, 2, &out, &out_size) == 0);
    BW_REQUIRE("open base", bw_sdat_open(&orig, t.d, t.size) == 0);
    BW_REQUIRE("open merged", bw_sdat_open(&o, out, out_size) == 0);
    CHECK("original bytes", bytes_preserved(t.d, t.size, out));
    BW_CHECK_EQ("sequences", bw_sdat_count(&o, BW_SDAT_SEQ), 3);
    BW_CHECK_EQ("banks", bw_sdat_count(&o, BW_SDAT_BANK), 3);
    BW_CHECK_EQ("no more wave archives", bw_sdat_count(&o, BW_SDAT_WAVARC), 2);
    BW_CHECK_EQ("files", o.fat_count, orig.fat_count + 4);

    /* w3 with v1 as wave 0 and v2 as wave 1 */
    {
        u32 at = 0x3C + 3 * 4;

        memcpy(want, w3, 0x3C);
        put32(want + 0x3C, at);
        at += put_wave(want + at, 70, 9);
        put32(want + 0x40, at);
        at += put_wave(want + at, 80, 1);
        put32(want + 0x44, at);
        at += put_wave(want + at, 62, 4);
        put32(want + 8, at);
        put32(want + 0x14, at - 0x10);
        CHECK("the archive with its waves", same_file(file_of_entry(&o, BW_SDAT_WAVARC, 0), want, at));
    }
    for (k = 0; k < 2; k++) {
        BwBlob x = file_of_entry(&orig, BW_SDAT_BANK, k), y = file_of_entry(&orig, BW_SDAT_WAVARC, 1);

        CHECK("banks kept", same_file(file_of_entry(&o, BW_SDAT_BANK, k), x.data, x.size));
        CHECK("the other archive kept", same_file(file_of_entry(&o, BW_SDAT_WAVARC, 1), y.data, y.size));
    }
    CHECK("the sequence", same_file(file_of_entry(&o, BW_SDAT_SEQ, 1), s, sizeof(s)));
    BW_REQUIRE("its record", bw_sdat_seq_record(&o, 1, &sr) == 0 && bw_sdat_seq_record(&orig, 1, &sr0) == 0);
    CHECK("its values", sr.bank == sr0.bank && sr.volume == sr0.volume && sr.channel_pressure == sr0.channel_pressure
                        && sr.player_priority == sr0.player_priority && sr.player_no == sr0.player_no);
    BW_CHECK_EQ("the names stay", bw_sdat_lookup(out, out_size, BW_SDATM_WAVARC, "WAVE_A", &id), 0);
    BW_CHECK_EQ("the id stays", id, 0);
    BW_CHECK_EQ("the added bank", bw_sdat_lookup(out, out_size, BW_SDATM_BANK, "B:b", &id), 0);
    BW_REQUIRE("its record", bw_sdat_bank_record(&o, id, &br) == 0);
    BW_CHECK_EQ("it plays the replaced archive", br.wave_arc[0], 0);
    bw_sdat_close(&o);
    free(out);
    out = NULL;
    bw_sdat_decl_free(&db);

    /* only lines that are left out: the archive as it was */
    BW_REQUIRE("parse", bw_sdat_parse_decl("replace wave WAVE_A:0 = v1\nreplace seq NONE = s\n", &db, err, sizeof(err)) == 0);
    BW_REQUIRE("merge", bw_vfs_sdat_merge(t.d, t.size, adds + 1, 1, &out, &out_size) == 0);
    CHECK("nothing changed", out_size == t.size && memcmp(out, t.d, t.size) == 0);
    BW_CHECK_EQ("nothing for the sound heap", bw_sdat_sound_heap_extra(), 0);
    free(out);
    bw_sdat_close(&orig);
    bw_sdat_decl_free(&da);
    bw_sdat_decl_free(&db);
    return g_failed_here;
}

/* What the archive's bytes grow by in INFO and FAT, as the sound heap counts it. */
static u32 tables_cost(const u8 *base, const u8 *out)
{
    const u32 a = get32(out + 0x1C) - get32(base + 0x1C), b = get32(out + 0x24) - get32(base + 0x24);

    return ((a + 0x3F) & ~0x1Fu) + 0x40 + ((b + 0x3F) & ~0x1Fu) + 0x40;
}

/* Merge one mod's sdat.txt into the real archive. */
static int merge_one(const u8 *base, u32 size, const char *text, const BwSdatFile *f, u32 nf, u8 **out, BwSdat *o)
{
    BwSdatDecl d;
    BwSdatAdd a;
    char err[200];
    u32 n = 0;
    int rc;

    if (bw_sdat_parse_decl(text, &d, err, sizeof(err)) != 0) {
        return -1;
    }
    a.mod_name = "m"; a.decl = &d; a.files = f; a.file_count = nf;
    rc = bw_vfs_sdat_merge(base, size, &a, 1, out, &n);
    bw_sdat_decl_free(&d);
    return rc != 0 ? -1 : bw_sdat_open(o, *out, n);
}

/* A cry of `size` bytes: an archive of one wave. */
static void make_cry(u8 *d, u8 seed, u32 size)
{
    (void)make_swar(d, seed, 1);
    put_wave(d + 0x40, seed, (size - 0x40 - 12) / 4);
    put32(d + 8, size);
    put32(d + 0x14, size - 0x10);
}

#define CRY     25u     /* Pikachu's, on no sequence */
#define EFFECT  1351u   /* a sound effect of group 0, on player 1 */
#define SONG    1130u   /* a song */
#define SHARED  1621u   /* its bank's and archive's files are 1883's too */

static int test_real_replace(const u8 *base, u32 size, const BwSdat *orig)
{
    static u8 big[60000], swav[0x18 + 40000];
    BwSdatFile f[1];
    BwSdat o;
    BwBlob x, y;
    BwSdatPlayerRecord p0, p1;
    BwSdatSeqRecord sr;
    BwSdatBankRecord br;
    char text[200];
    u8 *out = NULL;
    u32 i, wrong = 0, seen = 0, grown;

    g_failed_here = 0;
    f[0].name = "f";

    /* each wave of each archive of more than one put in its own place: the
     * archive built again is the game's, byte for byte */
    for (i = 0; i < bw_sdat_count(orig, BW_SDAT_WAVARC); i++) {
        u32 count, at, end;

        x = file_of_entry(orig, BW_SDAT_WAVARC, i);
        if (x.data == NULL || (count = get32(x.data + 0x38)) < 2 || seen == 8) {
            continue;
        }
        seen++;
        at = get32(x.data + 0x3C + (count - 2) * 4);
        end = get32(x.data + 0x3C + (count - 1) * 4);
        BW_REQUIRE("a wave's size", end - at <= sizeof(swav) - 0x18);
        make_swav(swav, 0, 1);
        memcpy(swav + 0x18, x.data + at, end - at);
        f[0].data = swav; f[0].size = 0x18 + end - at;
        snprintf(text, sizeof text, "replace wave #%u:%u = f\n", (unsigned)i, (unsigned)(count - 2));
        BW_REQUIRE("merge", merge_one(base, size, text, f, 1, &out, &o) == 0);
        wrong += !same_file(file_of_entry(&o, BW_SDAT_WAVARC, i), x.data, (u32)x.size);
        wrong += o.fat_count != orig->fat_count + 1;
        bw_sdat_close(&o);
        free(out);
    }
    BW_CHECK_EQ("archives built again", seen, 8);
    BW_CHECK_EQ("as the game's", wrong, 0);

    /* a cry of the largest size: only the tables grow, no player does */
    make_cry(big, 5, 23600);
    f[0].data = big; f[0].size = 23600;
    BW_REQUIRE("merge a cry", merge_one(base, size, "replace wavarc WAVE_ARC_PV025 = f\n", f, 1, &out, &o) == 0);
    CHECK("original bytes", bytes_preserved(base, size, out));
    CHECK("the cry", same_file(file_of_entry(&o, BW_SDAT_WAVARC, CRY), big, 23600));
    BW_CHECK_EQ("the sound heap", bw_sdat_sound_heap_extra(), tables_cost(base, out));
    for (i = 0; i < bw_sdat_count(orig, BW_SDAT_PLAYER); i++) {
        CHECK("players kept", bw_sdat_player_record(orig, i, &p0) == 0 && bw_sdat_player_record(&o, i, &p1) == 0
                              && p0.heap_size == p1.heap_size);
    }
    wrong = 0;
    for (i = 0; i < bw_sdat_count(orig, BW_SDAT_WAVARC); i++) {
        x = file_of_entry(orig, BW_SDAT_WAVARC, i);
        y = file_of_entry(&o, BW_SDAT_WAVARC, i);
        wrong += i != CRY && (x.size != y.size || (x.size != 0 && memcmp(x.data, y.data, x.size) != 0));
    }
    BW_CHECK_EQ("every other wave archive kept", wrong, 0);
    bw_sdat_close(&o);
    free(out);

    /* a cry the game cannot hold stays the game's: a word too large, as a
     * whole archive and as one wave, or without a rate */
    x = file_of_entry(orig, BW_SDAT_WAVARC, CRY);
    make_cry(big, 5, 23604);
    f[0].size = 23604;
    BW_REQUIRE("merge a large cry", merge_one(base, size, "replace wavarc #25 = f\n", f, 1, &out, &o) == 0);
    CHECK("the game's cry", same_file(file_of_entry(&o, BW_SDAT_WAVARC, CRY), x.data, (u32)x.size));
    bw_sdat_close(&o);
    free(out);
    f[0].data = swav;
    for (i = 0; i < 3; i++) {
        /* the head of the archive and its one offset are 0x40 bytes */
        f[0].size = make_swav(swav, 9, (23600 - 0x40 - 12) / 4 + (i == 1));
        if (i == 2) {
            put16(swav + 0x18 + 2, 0);
        }
        BW_REQUIRE("merge a cry's wave", merge_one(base, size, "replace wave #25:0 = f\n", f, 1, &out, &o) == 0);
        y = file_of_entry(&o, BW_SDAT_WAVARC, CRY);
        if (i == 0) {
            CHECK("the largest wave", y.size == 23600 && memcmp(y.data + 0x40, swav + 0x18, 23600 - 0x40) == 0);
        } else {
            CHECK("the game's cry", same_file(y, x.data, (u32)x.size));
        }
        bw_sdat_close(&o);
        free(out);
    }
    f[0].data = big;

    /* an entry whose file another has too: the other keeps it */
    make_file(big, "SBNK", 6, sizeof(big));
    f[0].size = 200;
    snprintf(text, sizeof text, "replace bank #%u = f\n", (unsigned)SHARED);
    BW_REQUIRE("merge a shared bank", merge_one(base, size, text, f, 1, &out, &o) == 0);
    x = file_of_entry(orig, BW_SDAT_BANK, SHARED);
    y = file_of_entry(orig, BW_SDAT_BANK, 1883);
    CHECK("one file in the game", x.data == y.data);
    CHECK("the replaced bank", same_file(file_of_entry(&o, BW_SDAT_BANK, SHARED), big, 200));
    CHECK("the other bank", same_file(file_of_entry(&o, BW_SDAT_BANK, 1883), y.data, (u32)y.size));
    bw_sdat_close(&o);
    free(out);

    /* a sound effect past its player's heap: the player's record grows, and
     * the sound heap by the raise and by the file */
    BW_REQUIRE("the effect", bw_sdat_seq_record(orig, EFFECT, &sr) == 0 && bw_sdat_bank_record(orig, sr.bank, &br) == 0);
    x = file_of_entry(orig, BW_SDAT_WAVARC, br.wave_arc[0]);
    make_file(big, "SWAR", 7, sizeof(big));
    f[0].size = sizeof(big);
    snprintf(text, sizeof text, "replace wavarc #%u = f\n", (unsigned)br.wave_arc[0]);
    BW_REQUIRE("merge an effect", merge_one(base, size, text, f, 1, &out, &o) == 0);
    BW_REQUIRE("its player", bw_sdat_player_record(orig, sr.player_no, &p0) == 0
                             && bw_sdat_player_record(&o, sr.player_no, &p1) == 0);
    CHECK("the player's heap holds it", p0.heap_size != 0 && p1.heap_size > sizeof(big));
    grown = bw_sdat_sound_heap_extra() - tables_cost(base, out);
    CHECK("the sound heap holds both", grown >= (p1.heap_size - p0.heap_size) + (sizeof(big) - (u32)x.size));
    bw_sdat_close(&o);
    free(out);

    /* a song: no player grows, the sound heap by what it is larger */
    BW_REQUIRE("the song", bw_sdat_seq_record(orig, SONG, &sr) == 0 && bw_sdat_bank_record(orig, sr.bank, &br) == 0);
    BW_REQUIRE("its player has no heap", bw_sdat_player_record(orig, sr.player_no, &p0) == 0 && p0.heap_size == 0);
    x = file_of_entry(orig, BW_SDAT_SEQ, SONG);
    make_file(big, "SSEQ", 8, sizeof(big));
    f[0].size = ((u32)x.size + 3200) & ~3u;
    BW_REQUIRE("the size", f[0].size <= sizeof(big));
    snprintf(text, sizeof text, "replace seq #%u = f\n", (unsigned)SONG);
    BW_REQUIRE("merge a song", merge_one(base, size, text, f, 1, &out, &o) == 0);
    grown = bw_sdat_sound_heap_extra() - tables_cost(base, out);
    CHECK("the sound heap holds six of them", grown >= 6 * 3136 && grown <= 6 * 3264);
    bw_sdat_close(&o);
    free(out);
    return g_failed_here;
}

/* ------------------------------------------------------------------ */
/* The real archive                                                    */
/* ------------------------------------------------------------------ */

static int test_real(const char *root)
{
    char path[1024];
    FILE *fh;
    long n;
    u8 *base;
    u8 w[64], b[64], s[64], *out = NULL;
    u32 out_size = 0, id, nseq, nbank, nwav, nfat;
    BwSdat o, orig;
    BwSdatDecl d;
    BwSdatFile f[3];
    BwSdatAdd a;
    char err[200];
    BwSdatSeqRecord sr;
    BwBlob blob;
    int i;

    snprintf(path, sizeof(path), "%s/wb_sound_data.sdat", root);
    fh = fopen(path, "rb");
    if (fh == NULL) {
        printf("SKIP: real archive not found\n");
        return 0;
    }
    fseek(fh, 0, SEEK_END);
    n = ftell(fh);
    rewind(fh);
    base = (u8 *)malloc((size_t)n);
    BW_REQUIRE("alloc", base != NULL && fread(base, 1, (size_t)n, fh) == (size_t)n);
    fclose(fh);

    make_file(w, "SWAR", 1, sizeof(w));
    make_file(b, "SBNK", 2, sizeof(b));
    make_file(s, "SSEQ", 3, sizeof(s));
    f[0].name = "w"; f[0].data = w; f[0].size = sizeof(w);
    f[1].name = "b"; f[1].data = b; f[1].size = sizeof(b);
    f[2].name = "s"; f[2].data = s; f[2].size = sizeof(s);
    BW_REQUIRE("parse", bw_sdat_parse_decl(
        "wavarc w = w\nbank b = b wavarc=w,#1\nseq s = s bank=b volume=90 player=1\n",
        &d, err, sizeof(err)) == 0);
    a.mod_name = "modx"; a.decl = &d; a.files = f; a.file_count = 3;

    BW_REQUIRE("open real", bw_sdat_open(&orig, base, (size_t)n) == 0);
    nseq = bw_sdat_count(&orig, BW_SDAT_SEQ);
    nbank = bw_sdat_count(&orig, BW_SDAT_BANK);
    nwav = bw_sdat_count(&orig, BW_SDAT_WAVARC);
    nfat = orig.fat_count;
    BW_REQUIRE("merge real", bw_vfs_sdat_merge(base, (u32)n, &a, 1, &out, &out_size) == 0);
    BW_REQUIRE("open merged real", bw_sdat_open(&o, out, out_size) == 0);

    BW_CHECK_EQ("real seq count", bw_sdat_count(&o, BW_SDAT_SEQ), nseq + 1);
    BW_CHECK_EQ("real bank count", bw_sdat_count(&o, BW_SDAT_BANK), nbank + 1);
    BW_CHECK_EQ("real wavarc count", bw_sdat_count(&o, BW_SDAT_WAVARC), nwav + 1);
    BW_CHECK_EQ("real fat count", o.fat_count, nfat + 3);
    CHECK("real original bytes", bytes_preserved(base, (u32)n, out));
    CHECK("real original records", records_preserved(&orig, &o));
    BW_CHECK_EQ("real new seq id", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "modx:s", &id), 0);
    BW_CHECK_EQ("real new seq id value", id, nseq);
    BW_REQUIRE("real new record", bw_sdat_seq_record(&o, id, &sr) == 0);
    BW_CHECK_EQ("real new bank", sr.bank, nbank);
    BW_CHECK_EQ("real new volume", sr.volume, 90);
    BW_CHECK_EQ("real new file id", sr.file_id, nfat + 2);
    BW_REQUIRE("real new file", bw_sdat_raw_file(&o, sr.file_id, &blob) == 0);
    CHECK("real new file bytes", blob.size == sizeof(s) && memcmp(blob.data, s, sizeof(s)) == 0);

    bw_sdat_close(&o);
    bw_sdat_decl_free(&d);
    free(out);
    out = NULL;

    /* A sound past player 3's 10200-byte heap, from a mod whose name has a
     * space, and a second mod with the same key: player 3's record grows to
     * what the sound needs, the others stay, the sound heap grows by more
     * than the raise, and both mods' names are found. */
    {
        static u8 big[29168];
        BwSdatDecl d2;
        BwSdatAdd two[2];
        BwSdatPlayerRecord p0, p1;
        u32 i, id2;

        make_file(big, "SWAR", 4, sizeof(big));
        f[0].data = big; f[0].size = sizeof(big);
        BW_REQUIRE("parse big", bw_sdat_parse_decl(
            "wavarc w = w\nbank b = b wavarc=w\nseq s = s bank=b player=3\n", &d, err, sizeof(err)) == 0);
        BW_REQUIRE("parse small", bw_sdat_parse_decl("seq t = s bank=#1\n", &d2, err, sizeof(err)) == 0);
        two[0].mod_name = "Fairy Type"; two[0].decl = &d; two[0].files = f; two[0].file_count = 3;
        two[1].mod_name = "Fairy_Type"; two[1].decl = &d2; two[1].files = f + 2; two[1].file_count = 1;
        BW_REQUIRE("merge big", bw_vfs_sdat_merge(base, (u32)n, two, 2, &out, &out_size) == 0);
        BW_REQUIRE("open merged big", bw_sdat_open(&o, out, out_size) == 0);
        CHECK("big original bytes", bytes_preserved(base, (u32)n, out));
        for (i = 0; i < bw_sdat_count(&orig, BW_SDAT_PLAYER); i++) {
            BW_REQUIRE("players", bw_sdat_player_record(&orig, i, &p0) == 0
                                  && bw_sdat_player_record(&o, i, &p1) == 0);
            if (i == 3) {
                CHECK("player 3 raised", p1.heap_size > sizeof(big) && p0.heap_size == 10200);
                CHECK("heap extra covers it", bw_sdat_sound_heap_extra() > p1.heap_size - p0.heap_size);
            } else {
                CHECK("other players kept", p1.heap_size == p0.heap_size && p1.seq_max == p0.seq_max);
            }
            CHECK("channels kept", p1.channel_bitmask == p0.channel_bitmask);
        }
        BW_CHECK_EQ("key with a space", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "Fairy_Type:s", &id), 0);
        BW_CHECK_EQ("name with a space", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "Fairy Type:s", &id2), 0);
        BW_CHECK_EQ("same id", id2, id);
        BW_CHECK_EQ("second key", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "Fairy_Type_2:t", &id2), 0);
        BW_CHECK_EQ("second id", id2, id + 1);
        bw_sdat_close(&o);
        bw_sdat_decl_free(&d);
        bw_sdat_decl_free(&d2);
        free(out);
        out = NULL;

        /* small sounds raise nothing */
        BW_REQUIRE("parse tiny", bw_sdat_parse_decl("seq t = s bank=#1 player=2\n", &d2, err, sizeof(err)) == 0);
        two[1].mod_name = "A: B";
        BW_REQUIRE("merge tiny", bw_vfs_sdat_merge(base, (u32)n, &two[1], 1, &out, &out_size) == 0);
        BW_REQUIRE("open merged tiny", bw_sdat_open(&o, out, out_size) == 0);
        CHECK("tiny players kept", records_preserved(&orig, &o));
        BW_CHECK_EQ("colon in a mod name", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "A: B:t", &id), 0);
        BW_CHECK_EQ("its key", bw_sdat_lookup(out, out_size, BW_SDATM_SEQ, "A__B:t", &id2), 0);
        BW_CHECK_EQ("one id", id2, id);
        bw_sdat_close(&o);
        bw_sdat_decl_free(&d2);
        free(out);
        out = NULL;
    }

    i = g_failed_here;
    i |= test_real_replace(base, (u32)n, &orig);
    bw_sdat_close(&orig);
    free(base);
    return i;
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

/* A mod's folder with its name; `seq`: a sequence it adds; `whole`: the
 * whole archive it brings in place of the game's. */
static int put_mod(const char *root, const char *name, const char *seq, u8 seed, const Tiny *whole)
{
    char path[200], text[200];
    u8 file[48];

    if (bw_plat_mkdirs(root) != 0) {
        return 0;
    }
    snprintf(path, sizeof path, "%s/eidos_mod.txt", root);
    snprintf(text, sizeof text, "name = %s\n", name);
    if (!put_file(path, text, strlen(text))) {
        return 0;
    }
    snprintf(path, sizeof path, "%s/wb_sound_data.sdat", root);
    if (whole != NULL) {
        return put_file(path, whole->d, whole->size);
    }
    if (bw_plat_mkdirs(path) != 0) {
        return 0;
    }
    snprintf(path, sizeof path, "%s/wb_sound_data.sdat/sdat.txt", root);
    snprintf(text, sizeof text, "seq %s = s.sseq bank=BANK_A\n", seq);
    if (!put_file(path, text, strlen(text))) {
        return 0;
    }
    make_file(file, "SSEQ", seed, sizeof file);
    snprintf(path, sizeof path, "%s/wb_sound_data.sdat/s.sseq", root);
    return put_file(path, file, sizeof file);
}

/* Whether the names of the archive `t` can be read, and the number of `name`. */
static int name_in(const Tiny *t, u32 size, BwSdatMKind kind, const char *name)
{
    BwSdatNames names;
    u32 id = 0;
    int found = -1;

    if (!put_file("sdt_names/cut.sdat", t->d, size)) {
        return -3;
    }
    if (bw_sdat_names_read("sdt_names/cut.sdat", kind, &names) != 0) {
        return -2;
    }
    if (bw_sdat_names_find(&names, name, &id) == 0) {
        found = (int)id;
    }
    bw_sdat_names_free(&names);
    return found;
}

static int names_of(const Tiny *t, u32 size)
{
    return name_in(t, size, BW_SDATM_SEQ, "SEQ_B");
}

/* The names read out of an archive file, a damaged one included. */
static int test_file_names(void)
{
    static Tiny t, bad;
    BwSdatNames names;
    u32 symb, info, stab, itab, cut, at;
    int whole = 0, wrong = 0;

    printf("the names of an archive file\n");
    BW_REQUIRE("the folder", bw_plat_mkdirs("sdt_names/data") == 0);
    build_tiny(&t);
    symb = get32(t.d + 0x10);
    info = get32(t.d + 0x18);
    stab = symb + get32(t.d + symb + 8);
    itab = info + get32(t.d + info + 8);
    BW_CHECK_EQ("a name's number", names_of(&t, t.size), 1);
    BW_CHECK_EQ("a bank's", name_in(&t, t.size, BW_SDATM_BANK, "BANK_B"), 1);
    BW_CHECK_EQ("a wave archive's", name_in(&t, t.size, BW_SDATM_WAVARC, "WAVE_A"), 0);
    BW_CHECK_EQ("a name of another kind", name_in(&t, t.size, BW_SDATM_WAVARC, "SEQ_B"), -1);
    BW_CHECK_EQ("no such file", bw_sdat_names_read("sdt_names/none.sdat", BW_SDATM_SEQ, &names), -1);
    BW_CHECK_EQ("an empty file", names_of(&t, 0), -2);

    /* cut anywhere: the right number or none, never another */
    for (cut = 0; cut < t.size; cut++) {
        int got = names_of(&t, cut);

        whole += got == 1;
        wrong += got != 1 && got != -2;
    }
    BW_CHECK_EQ("a cut file never finds another", wrong, 0);
    CHECK("a file cut in the sounds still has its names", whole > 0);

    bad = t;
    put32(bad.d + 0x10, 0);
    put32(bad.d + 0x14, 0);
    BW_CHECK_EQ("no name block", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + 0x10, t.size - 4);
    BW_CHECK_EQ("the name block past the end", names_of(&bad, bad.size), -2);
    put32(bad.d + 0x10, 0xFFFFFFF8u);
    BW_CHECK_EQ("the name block far past the end", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + symb + 4, 0xFFFFFFFFu);
    BW_CHECK_EQ("a name block larger than the file", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + symb + 8, 0xFFFFFFFEu);
    BW_CHECK_EQ("the name table past its block", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + info + 8, 0xFFFFFFFEu);
    BW_CHECK_EQ("the record table past its block", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + stab, 0x40000001u);
    put32(bad.d + itab, 0x40000001u);
    BW_CHECK_EQ("a count past the block", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + itab, 1);
    BW_CHECK_EQ("two counts that differ", names_of(&bad, bad.size), -2);
    bad = t;
    put32(bad.d + stab + 8, 0xFFFFFFF0u);
    BW_CHECK_EQ("a name past its block", names_of(&bad, bad.size), -1);
    bad = t;
    at = get32(t.d + symb + 4) - 3;          /* the block's last bytes, no end */
    memcpy(bad.d + symb + at, "SEQ", 3);
    put32(bad.d + stab + 8, at);
    BW_CHECK_EQ("a name with no end", names_of(&bad, bad.size), -1);
    remove("sdt_names/cut.sdat");
    return g_failed_here;
}

static s32 song(s32 key)
{
    s32 v = 0;

    (void)bw_mod_table_get("m", "songs", key, &v);
    return v;
}

static int load_songs(void)
{
    return bw_mod_table_load("m", "songs", "sdt_names/songs.txt", "m");
}

/* A mod's table that names songs: each reads as its number in the archive
 * the game plays from, whatever the mods and their order. */
static int test_table_names(void)
{
    static const char table[] =
        "1 = Song One:battle\n"
        "2 = two:battle      # the other mod's\n"
        "3 = gone:battle\n"
        "4 = 1130\n"
        "5 = Song_One:battle\n"
        "6 = SEQ_B\n"
        "7 = battle\n"
        "8 = SEQ_X\n"
        "default = -1\n";
    static Tiny t, whole;
    u32 symb, at;

    printf("songs by name in a mod's table\n");
    build_tiny(&t);
    whole = t;      /* another archive: its second sequence is SEQ_X */
    symb = get32(t.d + 0x10);
    at = symb + get32(t.d + symb + get32(t.d + symb + 8) + 8);
    BW_REQUIRE("the second name", memcmp(whole.d + at, "SEQ_B", 6) == 0);
    whole.d[at + 4] = 'X';
    BW_REQUIRE("the folder", bw_plat_mkdirs("sdt_names/data") == 0);
    BW_REQUIRE("the archive", put_file("sdt_names/data/wb_sound_data.sdat", t.d, t.size));
    BW_REQUIRE("mod one", put_mod("sdt_names/one", "Song One", "battle", 31, NULL));
    BW_REQUIRE("mod two", put_mod("sdt_names/two", "two", "battle", 32, NULL));
    BW_REQUIRE("mod whole", put_mod("sdt_names/whole", "whole", NULL, 0, &whole));
    BW_REQUIRE("the table", put_file("sdt_names/songs.txt", table, sizeof table - 1));
    BW_REQUIRE("a bad table", put_file("sdt_names/bad.txt", "1 = 12 songs\n", 13));
    bw_set_data_root("sdt_names/data");

    bw_set_mod_root("sdt_names/one;sdt_names/two");
    BW_CHECK_EQ("the table loads", load_songs(), 0);
    BW_CHECK_EQ("a mod's song", song(1), 2);
    BW_CHECK_EQ("the other mod's", song(2), 3);
    BW_CHECK_EQ("a song that is not there reads the default", song(3), -1);
    BW_CHECK_EQ("a number", song(4), 1130);
    BW_CHECK_EQ("the mod's key names it too", song(5), 2);
    BW_CHECK_EQ("the game's own song", song(6), 1);
    BW_CHECK_EQ("a plain name finds no mod's song", song(7), -1);
    BW_CHECK_EQ("a value that is no name is refused",
                bw_mod_table_load("m", "bad", "sdt_names/bad.txt", "m"), -1);

    bw_set_mod_root("sdt_names/two;sdt_names/one");
    BW_CHECK_EQ("the other order loads", load_songs(), 0);
    BW_CHECK_EQ("the number follows the name", song(1), 3);
    BW_CHECK_EQ("and the other's", song(2), 2);

    bw_set_mod_root(NULL);
    BW_CHECK_EQ("with no mod it loads", load_songs(), 0);
    BW_CHECK_EQ("the mods' songs are left out", song(1), -1);
    BW_CHECK_EQ("the game's own is there", song(6), 1);

    bw_set_mod_root("sdt_names/whole");
    BW_CHECK_EQ("with a whole archive it loads", load_songs(), 0);
    BW_CHECK_EQ("the archive's song", song(8), 1);
    BW_CHECK_EQ("the replaced one's is gone", song(6), -1);

    bw_set_mod_root("sdt_names/whole;sdt_names/one");
    BW_CHECK_EQ("a whole archive and sounds on it", load_songs(), 0);
    BW_CHECK_EQ("the archive's song", song(8), 1);
    BW_CHECK_EQ("the added song", song(1), 2);
    BW_CHECK_EQ("the replaced one's is gone", song(6), -1);

    bw_set_mod_root("sdt_names/one;sdt_names/whole");
    BW_CHECK_EQ("sounds under a whole archive", load_songs(), 0);
    BW_CHECK_EQ("the archive's song", song(8), 1);
    BW_CHECK_EQ("the added song is lost", song(1), -1);

    bw_set_mod_root(NULL);
    bw_mod_table_reset();
    return g_failed_here;
}

int main(int argc, char **argv)
{
    int rc = 0;

    printf("test_vfs_sdat\n");
    rc |= test_parse();
    rc |= test_synthetic();
    rc |= test_replace();
    rc |= test_file_names();
    rc |= test_table_names();
    if (argc > 1) {
        rc |= test_real(argv[1]);
    } else {
        printf("SKIP: no data root given\n");
    }
    if (rc != 0) {
        bw_failures++;
    }
    BW_REPORT("vfs_sdat");
}
