/*
 * tests/test_vfs_borrow.c -- files a mod takes from another of the player's
 * games (sdk/vfs_borrow.h), on two made-up games and made-up mods.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_check.h"
#include "plat_dir.h"
#include "plat_save.h"
#include "port.h"
#include "port_test.h"
#include "vfs.h"
#include "vfs_borrow.h"

#define T "borrow_tmp"
#define STR2(x) #x
#define STR(x) STR2(x)
#define CHECK(cond) BW_CHECK_EQ("line " STR(__LINE__), (cond) ? 1 : 0, 1)

static void put(const char *path, const void *bytes, size_t n)
{
    char dir[512], *s;
    FILE *f;

    snprintf(dir, sizeof dir, "%s", path);
    for (s = strchr(dir, '/'); s != NULL; s = strchr(s + 1, '/')) {
        *s = '\0';
        (void)bw_plat_mkdirs(dir);
        *s = '/';
    }
    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        (void)fwrite(bytes, 1, n, f);
        fclose(f);
    }
}

static void text(const char *path, const char *t)
{
    put(path, t, strlen(t));
}

/* An archive whose member i is `tag` and the number. */
static void archive(const char *path, char tag, u32 count)
{
    char body[32][4];
    const u8 *data[32];
    u32 sizes[32], i, size;
    u8 *img;

    for (i = 0; i < count; i++) {
        snprintf(body[i], sizeof body[i], "%c%02u", tag, (unsigned)i);
        data[i] = (const u8 *)body[i];
        sizes[i] = 3;
    }
    CHECK(bw_narc_pack(data, sizes, count, NULL, 0, &img, &size) == 0);
    put(path, img, size);
    free(img);
}

static void game(const char *dir, const char *code)
{
    char path[256], head[16] = { 0 };

    memcpy(head + 12, code, 4);
    snprintf(path, sizeof path, "%s/header.bin", dir);
    put(path, head, sizeof head);
}

static int g_have_bw2;

static int find(int bit, char *out, size_t size)
{
    if (bit == BW_MOD_GAME_WHITE2 && g_have_bw2) {
        snprintf(out, size, "%s", T "/w2/data");
        return 0;
    }
    return -1;
}

/* Member `index` of the merged archive starts with `want`. */
static int member_is(const char *rel, u32 index, const char *want)
{
    const u8 *data;
    u8 *img = NULL;
    u32 size, len;
    int ok = 0;

    if (bw_vfs_build_merged(rel, &img, &size) == 1 && bw_narc_member(img, size, index, &data, &len) == 0) {
        ok = len == strlen(want) && memcmp(data, want, len) == 0;
    }
    free(img);
    return ok;
}

static int file_is(const char *rel, const char *want)
{
    char path[1200], got[32] = "";
    FILE *f;

    if (bw_data_path(path, sizeof path, rel) != 0 || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    (void)fread(got, 1, sizeof got - 1, f);
    fclose(f);
    return strcmp(got, want) == 0;
}

static u32 g_wrong;

static void count_wrong(void *ctx, u32 line, const char *what)
{
    (void)ctx;
    (void)line;
    CHECK(what != NULL && what[0] != '\0');
    g_wrong++;
}

int main(void)
{
    BwModCheck c;
    u32 i, seen = 0;

    (void)bw_plat_remove_tree(T);
    game(T "/b", "IRBO");
    game(T "/w2", "IRDO");
    archive(T "/b/data/a/0/0/5", 'b', 10);
    archive(T "/w2/data/a/0/0/5", 'w', 20);
    archive(T "/w2/data/a/0/0/9", 'x', 4);
    text(T "/b/data/a/0/1/4", "black's file");
    text(T "/w2/data/a/0/1/3", "white 2's file");

    text(T "/mod/eidos_mod.txt", "name = Borrows\nuses = bw2   # its sprites\n");
    text(T "/mod/borrowed.txt",
         "\xEF\xBB\xBF# a comment\r\n"
         "a/0/0/5/2 = bw2:a/0/0/5/12\r\n"
         "a/0/0/5/4-6 = a/0/0/5/14   # three of them, the game left out\n"
         "a/0/0/5/12 = bw2:a/0/0/9/3\n"
         "a/0/0/5/7 = bw2:a/0/0/5/17\n"
         "a/0/0/5/8 = bw2:a/0/0/5/99\n"
         "\n"
         "a/0/1/4 = bw2:a/0/1/3\n");
    text(T "/mod/a/0/0/5/7.bin", "own");

    bw_borrow_set_find(find);
    bw_set_data_root(T "/b/data");
    CHECK(bw_mod_game_loaded() == BW_MOD_GAME_BLACK);

    /* without the other game the mod is not loaded */
    CHECK(bw_borrow_missing_at(T "/mod") == BW_MOD_GAME_BW2);
    CHECK(bw_add_mod_root(T "/mod") != 0);
    CHECK(bw_mod_count() == 0);
    bw_mod_check_run(&c, T "/mod", BW_MOD_GAME_BLACK, T "/b/data");
    CHECK(!c.loads && c.why == BW_MOD_CHECK_NEEDS_ROM);
    bw_mod_check_free(&c);

    /* with it, each line is read */
    g_have_bw2 = 1;
    bw_borrow_flush();
    CHECK(bw_borrow_missing_at(T "/mod") == 0);
    CHECK(bw_add_mod_root(T "/mod") == 0);
    CHECK(member_is("a/0/0/5", 1, "b01"));
    CHECK(member_is("a/0/0/5", 2, "w12"));
    CHECK(member_is("a/0/0/5", 4, "w14") && member_is("a/0/0/5", 5, "w15") && member_is("a/0/0/5", 6, "w16"));
    CHECK(member_is("a/0/0/5", 7, "own"));          /* a file of the mod's own wins */
    CHECK(member_is("a/0/0/5", 8, "b08"));          /* (the other game has no member 99) */
    CHECK(member_is("a/0/0/5", 12, "x03"));         /* one added past the end */
    CHECK(file_is("a/0/1/4", "white 2's file"));

    /* a later mod wins over it */
    text(T "/later/eidos_mod.txt", "name = Later\norder = 5\n");
    text(T "/later/a/0/0/5/2", "late");
    text(T "/later/a/0/1/4", "later's file");
    CHECK(bw_add_mod_root(T "/later") == 0);
    CHECK(member_is("a/0/0/5", 2, "late") && member_is("a/0/0/5", 4, "w14"));
    CHECK(file_is("a/0/1/4", "later's file"));
    bw_clear_mods();
    CHECK(file_is("a/0/1/4", "black's file"));

    /* a whole archive from there, with members of the mod's own on it */
    text(T "/whole/eidos_mod.txt", "uses = white2\n");
    text(T "/whole/borrowed.txt", "a/0/0/5 = a/0/0/5\na/0/0/5/3 = a/0/0/9/1\n");
    text(T "/whole/a/0/0/5/1", "own");
    CHECK(bw_add_mod_root(T "/whole") == 0);
    CHECK(member_is("a/0/0/5", 0, "w00") && member_is("a/0/0/5", 1, "own") && member_is("a/0/0/5", 3, "x01"));
    CHECK(member_is("a/0/0/5", 19, "w19"));
    bw_clear_mods();

    /* lines that are wrong are told and left out, the rest stand */
    text(T "/bad/eidos_mod.txt", "uses = bw2\n");
    text(T "/bad/borrowed.txt",
         "a/0/0/5/1\n"                       /* no = */
         "a/0/0/5/1 = ruby:a/0/0/5/1\n"      /* no such game */
         "a/0/0/5/1 = black:a/0/0/5/1\n"     /* not in uses */
         "a/0/0/5/1 = bw2:../../x\n"         /* leaves the folder */
         "a/0/0/5/1 = bw2:a/0/1/3\n"         /* a file for a member */
         "a/0/0/5/1-3 = bw2:a/0/0/5/1-2\n"   /* lengths */
         "a/0/1/4 = bw2:a/9/9/9\n"           /* not there */
         "a/0/0/5/1 = bw2:a/0/0/5/1\n");
    CHECK(bw_borrow_check(T "/bad", "", BW_MOD_GAME_BLACK, T "/b/data", count_wrong, NULL, NULL) == 1);
    CHECK(g_wrong == 7);
    bw_mod_check_run(&c, T "/bad", BW_MOD_GAME_BLACK, T "/b/data");
    for (i = 0; i < c.line_count; i++) {
        seen += c.lines[i].code == BW_MOD_CHECK_BORROW_LINE;
    }
    CHECK(c.loads && seen == 7 && c.read_count == 1);
    bw_mod_check_free(&c);

    /* Black 2 and White 2 read the one in games/bw2, and a mod that takes
     * from the pair that is played needs nothing more */
    bw_set_data_root(T "/w2/data");
    text(T "/four/eidos_mod.txt", "games = black white black2 white2\nuses = bw2\n");
    text(T "/four/borrowed.txt", "a/0/0/5/1 = bw2:a/0/0/5/5\n");
    text(T "/four/games/bw2/borrowed.txt", "a/0/0/5/1 = bw2:a/0/0/5/6\n");
    g_have_bw2 = 0;
    CHECK(bw_add_mod_root(T "/four") == 0);
    CHECK(member_is("a/0/0/5", 1, "w06"));
    bw_clear_mods();

    (void)bw_plat_remove_tree(T);
    BW_REPORT("test_vfs_borrow");
}
