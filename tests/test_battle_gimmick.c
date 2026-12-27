/*
 * tests/test_battle_gimmick.c -- the animations and the size in the tables
 * of the battle gimmicks (sdk/battle_gimmick.c): a table's own line, a
 * line's key, two mods, and the lines that are left out.  Then the held
 * size and the change an animation shows once.
 */
#include <stdio.h>
#ifdef _WIN32
#include <direct.h>
#define MAKE_DIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MAKE_DIR(p) mkdir(p, 0755)
#endif

#include "battle_gimmick.h"
#include "port.h"
#include "port_test.h"
#include "vfs.h"

#define A "t_gimmick_a"
#define B "t_gimmick_b"

static int g_changes;

static int change(void)
{
    g_changes++;
    return 1;
}

static void write_table(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");

    if (f != NULL) {
        (void)fputs(text, f);
        fclose(f);
    }
}

static void make_mod(const char *root)
{
    char path[64];

    MAKE_DIR(root);
    snprintf(path, sizeof path, "%s/eidos", root);
    MAKE_DIR(path);
    snprintf(path, sizeof path, "%s/eidos/tables", root);
    MAKE_DIR(path);
}

static void test_tables(void)
{
    static const u16 none[4] = { 0, 0, 0, 0 };
    static const u16 knows[4] = { 0, 0, 0, 700 };
    u32 power;

    make_mod(A);
    make_mod(B);
    write_table(A "/eidos/tables/mega.txt", "anim 900\n6.0 = form=1 item=641\n6.0 = form=2 item=642 anim=901\n"
                                            "384 = form=1 move=700\nanim 0\nanim x\nanim 902 903\nsize 6000\n");
    write_table(A "/eidos/tables/z_moves.txt", "type 10 = item=650 zmove=800\ntype 11 = item=651 zmove=801 anim=911\n"
                                               "25 = item=652 move=344 zmove=802 power=210 anim=912\nanim 910\n");
    write_table(A "/eidos/tables/max_moves.txt", "type 10 = move=820\nguard = move=821\nanim 920\nanim_end 921\nsize 6144\n"
                                                 "6 = gmax=3 type=10 move=830 anim=922 size=8192\n"
                                                 "type 11 = move=822 anim=5\nsize 16385\n");
    write_table(A "/eidos/tables/tera.txt", "anim 930\n1017 = type=11\n1018 = type=5 anim=931\n");
    bw_set_mod_root("");
    bw_add_mod_root(A);
    bw_gimmick_load();
    BW_CHECK_EQ("mega: the table's animation", bw_gimmick_mega_anim(6, 0, 641, none, 4), 900);
    BW_CHECK_EQ("mega: the line's", bw_gimmick_mega_anim(6, 0, 642, none, 4), 901);
    BW_CHECK_EQ("mega: by a move", bw_gimmick_mega_anim(384, 0, 0, knows, 4), 900);
    BW_CHECK_EQ("mega: the form as before", (u32)bw_gimmick_mega_form(6, 0, 642, none, 4), 2);
    BW_CHECK_EQ("mega: no line, no form", (u32)bw_gimmick_mega_form(6, 0, 643, none, 4), 0xFFFFFFFFu);
    BW_CHECK_EQ("z: the table's", bw_gimmick_z_anim_for(4, 0, 650, 52, 10, 1), 910);
    BW_CHECK_EQ("z: a type line's", bw_gimmick_z_anim_for(7, 0, 651, 55, 11, 1), 911);
    BW_CHECK_EQ("z: a species line's", bw_gimmick_z_anim_for(25, 0, 652, 344, 13, 1), 912);
    BW_CHECK_EQ("z: a status move", bw_gimmick_z_anim_for(4, 0, 650, 261, 10, 0), 910);
    BW_CHECK_EQ("z: the move as before", bw_gimmick_z_for(25, 0, 652, 344, 13, 1, &power), 802);
    BW_CHECK_EQ("z: its power", power, 210);
    BW_CHECK_EQ("dynamax: start", bw_gimmick_max_look(9, 0, 0, BW_GIMMICK_LOOK_ANIM), 920);
    BW_CHECK_EQ("dynamax: end", bw_gimmick_max_look(9, 0, 0, BW_GIMMICK_LOOK_ANIM_END), 921);
    BW_CHECK_EQ("dynamax: size", bw_gimmick_max_look(9, 0, 0, BW_GIMMICK_LOOK_SIZE), 6144);
    BW_CHECK_EQ("gigantamax: start", bw_gimmick_max_look(6, 0, 1, BW_GIMMICK_LOOK_ANIM), 922);
    BW_CHECK_EQ("gigantamax: the table's end", bw_gimmick_max_look(6, 0, 1, BW_GIMMICK_LOOK_ANIM_END), 921);
    BW_CHECK_EQ("gigantamax: size", bw_gimmick_max_look(6, 0, 1, BW_GIMMICK_LOOK_SIZE), 8192);
    BW_CHECK_EQ("a species line without Gigantamax", bw_gimmick_max_look(6, 0, 0, BW_GIMMICK_LOOK_SIZE), 6144);
    BW_CHECK_EQ("a type line takes no animation", bw_gimmick_max_for(9, 0, 0, 11, 1), 0);
    BW_CHECK_EQ("tera: the table's", bw_gimmick_tera_anim(1017, 0), 930);
    BW_CHECK_EQ("tera: the line's", bw_gimmick_tera_anim(1018, 0), 931);
    BW_CHECK_EQ("tera: a species with no line", bw_gimmick_tera_anim(1, 0), 930);
    BW_CHECK_EQ("tera: the type as before", bw_gimmick_tera_type(1018, 0, 1), 5);
    /* a later mod's line wins */
    write_table(B "/eidos/tables/tera.txt", "anim 940\n");
    bw_add_mod_root(B);
    bw_gimmick_load();
    BW_CHECK_EQ("two mods: the later line", bw_gimmick_tera_anim(1, 0), 940);
    BW_CHECK_EQ("two mods: the other tables stay", bw_gimmick_mega_anim(6, 0, 641, none, 4), 900);
    bw_set_mod_root("");
    bw_gimmick_load();
    BW_CHECK_EQ("no mod: no animation", bw_gimmick_mega_anim(6, 0, 641, none, 4) | bw_gimmick_tera_anim(1, 0) |
                                         bw_gimmick_max_look(6, 0, 1, BW_GIMMICK_LOOK_SIZE) |
                                         bw_gimmick_z_anim_for(4, 0, 650, 52, 10, 1), 0);
}

static void test_size(void)
{
    int client, server;
    void *main = NULL, *side = NULL;

    bw_gimmick_size_reset();
    bw_gimmick_size_battle_set(&client, &server);
    BW_CHECK_EQ("no size held", (u32)bw_gimmick_size_battle(&main, &side), 0);
    bw_gimmick_size_set(3, &client, 6144);
    BW_CHECK_EQ("its battle", bw_gimmick_size_battle(&main, &side) && main == &client && side == &server, 1);
    BW_CHECK_EQ("the client's copy", bw_gimmick_size(3, &client), 6144);
    BW_CHECK_EQ("another copy", bw_gimmick_size(3, &server), 4096);
    BW_CHECK_EQ("another Pokemon", bw_gimmick_size(4, &client), 4096);
    BW_CHECK_EQ("past the battle ids", bw_gimmick_size(BW_GIMMICK_POKES, &client), 4096);
    bw_gimmick_size_leave(3, &server);
    BW_CHECK_EQ("the server's copy leaves first", bw_gimmick_size(3, &client), 6144);
    bw_gimmick_size_leave(3, &client);
    BW_CHECK_EQ("the client's leaves", bw_gimmick_size(3, &client), 4096);
    bw_gimmick_size_set(3, &client, 6144);
    bw_gimmick_size_set(3, &client, 4096);
    BW_CHECK_EQ("its own size again", (u32)bw_gimmick_size_battle(&main, &side), 0);
}

static void test_change(void)
{
    bw_gimmick_change_now();
    BW_CHECK_EQ("no animation: nothing to show", (u32)g_changes, 0);
    bw_gimmick_change_set(change);
    bw_gimmick_change_now();            /* the script's command */
    bw_gimmick_change_now();            /* its end */
    BW_CHECK_EQ("shown once", (u32)g_changes, 1);
    bw_gimmick_change_set(change);
    bw_gimmick_battle_reset();
    bw_gimmick_change_now();
    BW_CHECK_EQ("a new battle forgets it", (u32)g_changes, 1);
}

int main(void)
{
    test_tables();
    test_size();
    test_change();
    BW_REPORT("test_battle_gimmick");
}
