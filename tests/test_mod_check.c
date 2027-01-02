/*
 * tests/test_mod_check.c -- what a mod is in each of the four games
 * (sdk/mod_check.c), on made-up mods and made-up game folders.
 *
 * Each case is one way a mod's games can be mixed up: files of one pair of
 * games in a mod that names both, a manifest that forgets a game, a member
 * no game has, a number a game has already, parts that do not run.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_check.h"
#include "plat_dir.h"
#include "plat_save.h"
#include "port_test.h"
#include "vfs.h"

#define T "mod_check_tmp"

#define STR2(x) #x
#define STR(x) STR2(x)
#define CHECK(cond) BW_CHECK_EQ("line " STR(__LINE__), (cond) ? 1 : 0, 1)
#define CHECK_EQ_INT(got, want) BW_CHECK_EQ("line " STR(__LINE__), got, want)

static void put(const char *path, const void *bytes, size_t n)
{
    char dir[512];
    char *slash;
    FILE *f;

    snprintf(dir, sizeof dir, "%s", path);
    slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = '\0';
        (void)bw_plat_mkdirs(dir);
    }
    f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fwrite(bytes, 1, n, f);
        fclose(f);
    }
}

static void text(const char *path, const char *s) { put(path, s, strlen(s)); }

/* The head of an archive with `count` members, which is all the check reads. */
static void archive(const char *path, unsigned count)
{
    unsigned char h[0x20];

    memset(h, 0, sizeof h);
    memcpy(h, "NARC", 4);
    memcpy(h + 0x10, "BTAF", 4);
    h[0x18] = (unsigned char)count;
    h[0x19] = (unsigned char)(count >> 8);
    put(path, h, sizeof h);
}

static const BwModCheckLine *line_of(const BwModCheck *c, BwModCheckCode code, const char *path)
{
    unsigned i;

    for (i = 0; i < c->line_count; i++) {
        if (c->lines[i].code == code && (path == NULL || strcmp(c->lines[i].path, path) == 0)) {
            return &c->lines[i];
        }
    }
    return NULL;
}

static BwModCheckAll g_all;
static int g_bad;

static const char *const k_data[4] = { T "/bw", T "/bw", T "/bw2", T "/bw2" };
static const char *const k_no_data[4] = { NULL, NULL, NULL, NULL };

static void look(const char *root, const char *const *data)
{
    bw_mod_check_all_free(&g_all);
    g_bad = bw_mod_check_all(&g_all, root, data);
}

#define BLACK  (&g_all.of[0])
#define WHITE  (&g_all.of[1])
#define BLACK2 (&g_all.of[2])
#define WHITE2 (&g_all.of[3])
#define ALL_FOUR "games = black white black2 white2\n"

static void make_games(void)
{
    archive(T "/bw/a/0/0/2", 281);
    archive(T "/bw/a/0/1/6", 669);
    archive(T "/bw/a/0/2/4", 627);
    archive(T "/bw/a/0/4/9", 764);
    archive(T "/bw/a/0/9/8", 5);
    text(T "/bw/a/0/0/3", "one file, no members");
    archive(T "/bw2/a/0/0/2", 490);
    archive(T "/bw2/a/0/1/6", 710);
    archive(T "/bw2/a/0/2/4", 639);
    archive(T "/bw2/a/0/4/9", 2);
    archive(T "/bw2/a/0/9/7", 5);
}

static void test_games(void)
{
    /* no line: Black and White */
    text(T "/m1/eidos_mod.txt", "name = One\n");
    text(T "/m1/a/0/0/2/54.msg", "4 = Ball\n");
    look(T "/m1", k_data);
    CHECK_EQ_INT(g_bad, 0);
    CHECK(BLACK->loads && WHITE->loads && !BLACK2->loads && !WHITE2->loads);
    CHECK_EQ_INT(BLACK2->why, BW_MOD_CHECK_OTHER_GAME);
    CHECK(strstr(BLACK2->reason, "Black and White") != NULL);
    CHECK_EQ_INT(BLACK->read_count, 1);
    /* Black 2 and White 2 alone: the root is theirs */
    text(T "/m2/eidos_mod.txt", "name = Two\ngame = black2\ngames = black2 white2\n");
    text(T "/m2/a/0/0/2/64.msg", "4 = Ball\n");
    look(T "/m2", k_data);
    CHECK_EQ_INT(g_bad, 0);
    CHECK(!BLACK->loads && BLACK2->loads && WHITE2->loads);
    CHECK_EQ_INT(BLACK2->read_count, 1);
    /* all four, each with its own */
    text(T "/m3/eidos_mod.txt", "name = Three\n" ALL_FOUR);
    text(T "/m3/a/0/0/2/54.msg", "5 = Ball\n");
    text(T "/m3/games/bw2/a/0/0/2/64.msg", "5 = Ball\n");
    look(T "/m3", k_data);
    CHECK_EQ_INT(g_bad, 0);
    CHECK(line_of(BLACK, BW_MOD_CHECK_LEFT_OUT, BW_MOD_GAMES_BW2) != NULL);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_LEFT_OUT, "") != NULL);
    CHECK_EQ_INT(BLACK2->parts, 0);
    /* names Black and holds nothing but Black 2's: refused in Black, with the manifest's word or without */
    text(T "/m5/eidos_mod.txt", "name = Five\n" ALL_FOUR);
    text(T "/m5/README.md", "Five\n");
    text(T "/m5/games/bw2/a/0/0/2/64.msg", "6 = Ball\n");
    look(T "/m5", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK(!BLACK->loads && !WHITE->loads && BLACK2->loads && WHITE2->loads);
    CHECK_EQ_INT(BLACK->why, BW_MOD_CHECK_OTHER_GAME);
    CHECK(strstr(BLACK->reason, "Black 2 and White 2") != NULL);
    CHECK_EQ_INT(bw_mod_games_in(T "/m5", BW_MOD_GAME_BW, BW_MOD_GAME_BLACK), BW_MOD_GAME_BW2);
    CHECK_EQ_INT(bw_mod_games_in(T "/m5", BW_MOD_GAME_BW, BW_MOD_GAME_BLACK2), BW_MOD_GAME_BW);
    CHECK_EQ_INT(bw_mod_games_in(T "/m3", BW_MOD_GAME_BW, BW_MOD_GAME_BLACK), BW_MOD_GAME_BW);
    /* a game nobody knows, and a newer eidos */
    text(T "/m9/eidos_mod.txt", "name = Nine\ngames = emerald\n");
    look(T "/m9", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK_EQ_INT(BLACK->why, BW_MOD_CHECK_UNKNOWN_GAME);
    text(T "/m11/eidos_mod.txt", "name = Eleven\neidos = 99.0.0\n");
    look(T "/m11", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK_EQ_INT(BLACK->why, BW_MOD_CHECK_NEEDS_EIDOS);
    look(T "/nothing_here", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK_EQ_INT(BLACK->why, BW_MOD_CHECK_UNREADABLE);
}

static void test_left_out(void)
{
    const BwModCheckLine *l;

    /* names all four and has Black's files alone */
    text(T "/m4/eidos_mod.txt", "name = Four\n" ALL_FOUR);
    text(T "/m4/a/0/0/2/54.msg", "6 = Ball\n");
    text(T "/m4/a/0/4/9/300.bin", "x");
    text(T "/m4/eidos/tables/shops.txt", "x\n");
    look(T "/m4", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK), 0);
    CHECK_EQ_INT(BLACK2->read_count, 0);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_COUNTERPART, "a/0/0/2") != NULL);
    CHECK(line_of(WHITE2, BW_MOD_CHECK_COUNTERPART, "a/0/4/9") != NULL);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_COUNTERPART, "eidos/tables/shops.txt") != NULL);
    CHECK_EQ_INT(BLACK2->parts, BW_MOD_PART_FILES | BW_MOD_PART_TABLES);
    CHECK(!BLACK2->loads && !WHITE2->loads && BLACK->loads);
    CHECK_EQ_INT(BLACK2->why, BW_MOD_CHECK_IN_PART);
    CHECK(strcmp(BLACK2->reason, "Not all of it works in Black 2: tables, game files.") == 0);
    CHECK_EQ_INT(BLACK2->compared, 1);
    /* has files for them and does not name them */
    text(T "/m5/eidos_mod.txt", "name = Five\n");
    text(T "/m5/games/bw2/a/0/0/2/64.msg", "7 = Ball\n");
    look(T "/m5", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK(!BLACK2->loads && line_of(BLACK2, BW_MOD_CHECK_GAMES_LINE, BW_MOD_GAMES_BW2) != NULL);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK), 0);
    /* a part of its own for them: what is left at the root is Black's alone and
     * takes nothing from it; the Pokedex is at another path there */
    text(T "/m7/eidos_mod.txt", "name = Seven\n" ALL_FOUR);
    text(T "/m7/a/0/1/6/25.bin", "x");
    text(T "/m7/a/0/9/8/0.bin", "x");
    text(T "/m7/games/bw2/a/0/9/7/0.bin", "x");
    look(T "/m7", k_data);
    l = line_of(BLACK2, BW_MOD_CHECK_COUNTERPART, NULL);
    CHECK(l != NULL && strcmp(l->path, "a/0/1/6") == 0 && l->count == 1u);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK2), 0);
    CHECK(BLACK2->loads && WHITE2->loads && BLACK2->parts == 0u);
    CHECK_EQ_INT(g_bad, 0);
    /* the egg moves are a/1/2/3 in Black and a/1/2/4 in Black 2: a copy under
     * Black's number is no counterpart */
    text(T "/m16/eidos_mod.txt", "name = Sixteen\n" ALL_FOUR);
    text(T "/m16/a/1/2/3/10.bin", "x");
    text(T "/m16/games/bw2/a/1/2/3/10.bin", "x");
    look(T "/m16", k_no_data);
    l = line_of(BLACK2, BW_MOD_CHECK_COUNTERPART, "a/1/2/3");
    CHECK(l != NULL && strstr(l->text, "games/bw2/a/1/2/4") != NULL);
    text(T "/m16/games/bw2/a/1/2/4/10.bin", "x");
    look(T "/m16", k_no_data);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_COUNTERPART, NULL) == NULL);
}

static void test_archives(void)
{
    const BwModCheckLine *l;

    text(T "/m8/eidos_mod.txt", "name = Eight\ngames = black2 white2\n");
    text(T "/m8/a/9/9/9/3.bin", "x");
    text(T "/m8/a/0/4/9/300.bin", "x");
    text(T "/m8/a/0/4/9/2.bin", "x");           /* the next one: an ordinary addition */
    text(T "/m8/a/0/4/9/readme.txt", "x");
    look(T "/m8", k_data);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_NO_ARCHIVE, "a/9/9/9") != NULL);
    l = line_of(BLACK2, BW_MOD_CHECK_GAP, "a/0/4/9");
    CHECK(l != NULL && l->number == 300 && l->count == 1u);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK2), 2);
    CHECK(!BLACK2->loads && BLACK2->parts == BW_MOD_PART_FILES);
    /* without the game's data nothing is compared, and it says so */
    look(T "/m8", k_no_data);
    CHECK_EQ_INT(g_bad, 0);
    CHECK_EQ_INT(BLACK2->compared, 0);
    /* members over a file without members, and two files for one member */
    text(T "/m12/eidos_mod.txt", "name = Twelve\n");
    text(T "/m12/a/0/0/3/1.bin", "x");
    text(T "/m12/a/0/2/4/7.bin", "x");
    text(T "/m12/a/0/2/4/007.dat", "x");
    text(T "/m12/a/0/9/8", "not an archive");
    look(T "/m12", k_data);
    CHECK(line_of(BLACK, BW_MOD_CHECK_UNREADABLE, "a/0/0/3") != NULL);
    l = line_of(BLACK, BW_MOD_CHECK_UNREADABLE, "a/0/2/4");
    CHECK(l != NULL && l->number == 7);
    CHECK(line_of(BLACK, BW_MOD_CHECK_UNREADABLE, "a/0/9/8") != NULL);
    CHECK(BLACK->loads && BLACK->parts == 0u);      /* (as ever: the rest of it is loaded) */
}

static void test_numbers(void)
{
    const BwModCheckLine *l;

    /* new species from the first free number on: the empty members before it
     * are as they should be */
    text(T "/m13/eidos_mod.txt", "name = Thirteen\n" ALL_FOUR);
    text(T "/m13/a/0/1/6/754.bin", "x");
    text(T "/m13/games/bw2/a/0/1/6/754.bin", "x");
    text(T "/m13/a/0/2/4/627.bin", "x");
    text(T "/m13/games/bw2/a/0/2/4/639.bin", "x");
    look(T "/m13", k_data);
    CHECK_EQ_INT(g_bad, 0);
    /* Black's new item 627 and species 715 under the same numbers in Black 2 */
    text(T "/m14/eidos_mod.txt", "name = Fourteen\n" ALL_FOUR);
    text(T "/m14/a/0/2/4/627.bin", "x");
    text(T "/m14/games/bw2/a/0/2/4/627.bin", "x");
    text(T "/m14/a/0/1/6/715.bin", "x");
    text(T "/m14/games/bw2/a/0/1/6/715.bin", "x");
    text(T "/m14/eidos/tables/item_icons.txt", "627 = 1 2\n");
    text(T "/m14/games/bw2/eidos/tables/item_icons.txt", "# a note\n 627 = 1 2\n");
    look(T "/m14", k_data);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK), 0);
    l = line_of(BLACK2, BW_MOD_CHECK_NUMBER_TAKEN, "games/bw2/a/0/2/4");
    CHECK(l != NULL && l->number == 627);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_NUMBER_TAKEN, "games/bw2/a/0/1/6") != NULL);
    l = line_of(BLACK2, BW_MOD_CHECK_NUMBER_TAKEN, "games/bw2/eidos/tables/item_icons.txt");
    CHECK(l != NULL && l->number == 627);
    /* a change of a species the game has is no clash */
    text(T "/m15/eidos_mod.txt", "name = Fifteen\ngames = black2\n");
    text(T "/m15/a/0/1/6/700.bin", "x");
    text(T "/m15/a/0/1/6/720.bin", "x");
    look(T "/m15", k_data);
    l = line_of(BLACK2, BW_MOD_CHECK_NUMBER_TAKEN, "a/0/1/6");
    CHECK(l != NULL && l->number == 720 && l->count == 1u);
}

static void test_parts(void)
{
    char buf[16384];
    size_t n;
    FILE *f;

    text(T "/m6/eidos_mod.txt", "name = Six \"x\"\n" ALL_FOUR
         "api = 7\nrule = battle.faint rules/x.rule\nrule = battle.faint rules/gone.rule\nrule = trade.link rules/link.rule\ncode = x.wasm\n");
    text(T "/m6/rules/x.rule", "language 1\nrule x on battle.faint\n    do message \"hello\"\n");
    text(T "/m6/rules/link.rule", "language 1\nrule link on trade.link\n    do message \"hello\"\n");
    text(T "/m6/x.wasm", "x");
    text(T "/m6/games/bw2/eidos/tables/mega.txt", "x\n");
    look(T "/m6", k_data);
    CHECK_EQ_INT(g_bad, 1);
    CHECK(line_of(BLACK, BW_MOD_CHECK_MISSING_FILE, "rules/gone.rule") != NULL);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK), 1);
    CHECK_EQ_INT(BLACK->parts, 0);
    CHECK(BLACK->loads && !BLACK2->loads);
    /* (these change as the parts come to run: sdk/mod_check.c, docs/bw2.md) */
    CHECK_EQ_INT(BLACK2->parts, BW_MOD_PART_RULES | BW_MOD_PART_CODE);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_NOT_SUPPORTED, "rules/x.rule") == NULL);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_NOT_SUPPORTED, "rules/link.rule") != NULL);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_NOT_SUPPORTED, "x.wasm") != NULL);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_NOT_SUPPORTED, "games/bw2/eidos/tables/mega.txt") == NULL);
    /* the JSON: the head, and a string with quotes in it */
    f = fopen(T "/out.json", "wb");
    CHECK(f != NULL);
    bw_mod_check_json(&g_all, "a \"b\"\\c", f);
    fclose(f);
    f = fopen(T "/out.json", "rb");
    n = fread(buf, 1, sizeof buf - 1u, f);
    fclose(f);
    buf[n] = '\0';
    CHECK(strstr(buf, "\"format\": 1,") != NULL);
    CHECK(strstr(buf, "\"mod\": \"a \\\"b\\\"\\\\c\"") != NULL);
    CHECK(strstr(buf, "\"code\": \"not-supported\"") != NULL);
    CHECK(strstr(buf, "\"ok\": false") != NULL);
}

/* The reader of rules: sdk/mod_check.c asks for it weakly, so the test does it
 * for good. */
extern int bw_mod_rule_check(const char *path, const char *base, const char *event_name, const char *ns, char *why,
                             size_t why_size, int *line);
int (*volatile g_rule_reader)(const char *, const char *, const char *, const char *, char *, size_t, int *)
    = bw_mod_rule_check;

/* A rule's lines are read here as the game reads them. */
static void test_rules(void)
{
    const BwModCheckLine *l;

    text(T "/m17/eidos_mod.txt", "name = Seven\n" ALL_FOUR "api = 7\nrule = battle.faint x.rule\nrule = no.event y.rule\n"
         "rule = battle.faint z.rule\n");
    text(T "/m17/x.rule", "language 1\nrule x on battle.faint\n    do set nothing 1\n");
    text(T "/m17/y.rule", "language 1\nrule y on battle.faint\n    do message \"y\"\n");
    text(T "/m17/z.rule", "language 1\nrule z on battle.faint\n    do set state.n 1\n");
    look(T "/m17", k_data);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_UNREADABLE, "z.rule") == NULL);     /* (cells need a namespace, and a mod always has one) */
    l = line_of(BLACK2, BW_MOD_CHECK_UNREADABLE, "x.rule");
    CHECK(l != NULL && strstr(l->text, "Line 3") != NULL);
    CHECK(line_of(BLACK, BW_MOD_CHECK_UNREADABLE, "x.rule") != NULL);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_UNREADABLE, "y.rule") != NULL);
    CHECK(!BLACK2->loads);
    /* a rule that reads a table of the mod, with a `state` line and without, and one the mod does not have */
    text(T "/m18/eidos_mod.txt", "name = Eight\n" ALL_FOUR "table = music t.txt\nrule = encounter.trainer t.rule\n");
    text(T "/m18/t.txt", "default = 0\n5 = 1100\n");
    text(T "/m18/t.rule", "language 1\nrule t on encounter.trainer\n    when table.music[event.trainer_id] != 0\n    do set event.music table.music[event.trainer_id]\n");
    look(T "/m18", k_data);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_UNREADABLE, "t.rule") == NULL);
    CHECK(line_of(BLACK, BW_MOD_CHECK_UNREADABLE, "t.rule") == NULL);
    CHECK(g_all.of[2].loads && g_all.of[3].loads);
    text(T "/m18/eidos_mod.txt", "name = Eight\n" ALL_FOUR "table = other t.txt\nrule = encounter.trainer t.rule\nstate = e\n");
    look(T "/m18", k_data);
    CHECK(line_of(BLACK2, BW_MOD_CHECK_UNREADABLE, "t.rule") != NULL);
}

/* A code file: Black 2 takes one that does not use Black's addresses. */
static void test_code(void)
{
    static const char hello[] = "\0asm\1\0\0\0" "\1\4\1\x60\0\0" "\2\x0d\1\5" "eidos\3" "log\0";
    static const char hook[] = "\0asm\1\0\0\0" "\1\4\1\x60\0\0" "\2\x12\1\5" "eidos\x08" "override\0";
    static const char hooks[] = "\0asm\1\0\0\0" "\1\4\1\x60\0\0"
                                "\2\x2a\3\5" "eidos\3" "log\0\0" "\5" "eidos\x08" "override\0\0" "\5" "eidos\3" "rd8\0";
    const BwModCheckLine *l;

    text(T "/m18/eidos_mod.txt", "name = Eight\n" ALL_FOUR "api = 7\ncode = m.wasm\n");
    put(T "/m18/m.wasm", hello, sizeof hello);
    look(T "/m18", k_data);
    CHECK(BLACK->loads && BLACK2->loads && WHITE2->loads);
    put(T "/m18/m.wasm", hook, sizeof hook);
    look(T "/m18", k_data);
    CHECK(BLACK->loads && BLACK2->loads && WHITE2->loads);
    put(T "/m18/m.wasm", hooks, sizeof hooks);
    look(T "/m18", k_data);
    CHECK(BLACK->loads && !BLACK2->loads && !WHITE2->loads);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK2), 1);
    l = line_of(BLACK2, BW_MOD_CHECK_NOT_SUPPORTED, "m.wasm");
    CHECK(l != NULL && strstr(l->text, "(rd8)") != NULL);
    CHECK_EQ_INT(BLACK->read_count, 1);
    CHECK_EQ_INT(BLACK2->read_count, 0);
    /* its own file for these two may use their addresses */
    put(T "/m18/games/bw2/m.wasm", hooks, sizeof hooks);
    look(T "/m18", k_data);
    CHECK_EQ_INT(bw_mod_check_problems(BLACK2), 0);
}

int main(void)
{
    (void)bw_plat_remove_tree(T);
    make_games();
    test_games();
    test_left_out();
    test_archives();
    test_numbers();
    test_parts();
    test_rules();
    test_code();
    bw_mod_check_all_free(&g_all);
    (void)bw_plat_remove_tree(T);
    BW_REPORT("test_mod_check");
}
