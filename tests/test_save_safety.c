/*
 * tests/test_save_safety.c -- a save is never taken for a free slot, a save
 * another player sends writes over none, and an export leaves no mod's file
 * out (sdk/save_slots.c, sdk/mod_handoff.c, sdk/save_move.c).
 *
 * The save folder is a directory in the test's own working directory.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_handoff.h"
#include "mod_net.h"
#include "mod_state.h"
#include "plat_dir.h"
#include "plat_save.h"
#include "save.h"
#include "save_move.h"
#include "save_slots.h"
#include "types.h"

#include "port_test.h"

#ifdef _WIN32
#include <share.h>
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define T_DIR "test_save_safety_tmp"
#define T_MODS 40

static int put(const char *path, const void *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    int ok;

    if (f == NULL) {
        return -1;
    }
    ok = fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok ? 0 : -1;
}

/* 1 when the file holds this text and no more. */
static int holds(const char *path, const char *text)
{
    char buf[128];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (f == NULL) {
        return 0;
    }
    n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    return n == strlen(text) && memcmp(buf, text, n) == 0;
}

/* The network, in memory: what one side sends is kept for the other. */
static BwSessionHandler g_session;
static u8 g_piece[8][4096];
static u32 g_piece_len[8];
static int g_pieces, g_reloads;

void bw_mod_net_set_save_handler(BwSessionHandler fn)
{
    g_session = fn;
}

int bw_mod_net_save_send(u32 peer, const void *buf, u32 size)
{
    (void)peer;
    if (g_pieces < 8 && size <= sizeof g_piece[0]) {
        memcpy(g_piece[g_pieces], buf, size);
        g_piece_len[g_pieces++] = size;
    }
    return 0;
}

static int say_yes(u32 peer, const void *save, u32 size, void *user)
{
    (void)peer;
    (void)save;
    (void)size;
    (void)user;
    return 1;
}

static void reload(void)
{
    g_reloads++;
}

/* A save from another player: the slot being played goes out, and the one
 * that comes takes a slot of its own. */
static void test_handoff(void)
{
    int i;

    printf("a save from another player\n");
    (void)put(T_DIR "/pokeblack.sav", "sender 1", 8);
    (void)put(T_DIR "/slots/save3.sav", "sender 3", 8);
    (void)remove(T_DIR "/slots/save2.sav");
    BW_CHECK_EQ("the sender plays slot 3", bw_slots_take(3) && bw_slots_current() == 3, 1);
    bw_mod_handoff_set_confirm(say_yes, NULL);
    bw_mod_handoff_set_reload(reload);
    bw_mod_handoff_bind();
    BW_CHECK_EQ("the save goes out", bw_mod_handoff_send(2), 0);
    (void)put(T_DIR "/pokeblack.sav", "receiver 1", 10);
    (void)put(T_DIR "/slots/save3.sav", "receiver 3", 10);
    for (i = 0; i < g_pieces && g_session != NULL; i++) {
        g_session(1, BW_SESSION_MESSAGE, g_piece[i], g_piece_len[i]);
    }
    BW_CHECK_EQ("slot 1 is untouched", holds(T_DIR "/pokeblack.sav", "receiver 1"), 1);
    BW_CHECK_EQ("the slot in play too", holds(T_DIR "/slots/save3.sav", "receiver 3"), 1);
    BW_CHECK_EQ("the save played by the sender is in a free slot", holds(T_DIR "/slots/save2.sav", "sender 3"), 1);
    BW_CHECK_EQ("the game starts again on it", g_reloads == 1 && bw_slots_current() == 2, 1);
}

u32 bw_mod_savedata_crc(const void *data, u32 size);
const char *bw_mod_savedata_save_name(void);

/* The game's save control, for the part of the test that needs one. */
static unsigned char g_control[64];
static int g_have_control;

void *SAVE_CONTROL_Get(void)
{
    return g_have_control ? g_control : NULL;
}

int SAVE_CONTROL_Reload(void *control)
{
    (void)control;
    return 1;
}

static u32 crc_of_save(const char *text)
{
    u8 *chip = (u8 *)malloc(0x80000u);
    u32 crc = 0;

    if (chip != NULL) {
        memset(chip, 0xFF, 0x80000u);
        memcpy(chip, text, strlen(text));
        crc = bw_mod_savedata_crc(chip, 0x80000u);
        free(chip);
    }
    return crc;
}

/* A mod's data in a multiplayer game is that game's: not the own save's,
 * whose file it used before.  What was written with the game's save comes
 * along, what was written with another stays out. */
static void test_multiplayer_state(void)
{
    char state[BW_MOD_STATE_HEADER_SIZE + 4];
    char dir[256];

    printf("the mods' data in a multiplayer game\n");
    (void)bw_plat_mkdirs(T_DIR "/multiplayer/games/One");
    (void)bw_plat_mkdirs(T_DIR "/mods/mod-a");
    (void)bw_plat_mkdirs(T_DIR "/mods/mod-b");
    (void)put(T_DIR "/multiplayer/games/One/host.sav", "coop", 4);
    memset(state, 0, sizeof state);
    bw_wr32((u8 *)state, BW_MOD_STATE_MAGIC);
    bw_wr32((u8 *)state + 20, crc_of_save("coop"));
    (void)put(T_DIR "/mods/mod-a/pokeblack.bin", state, sizeof state);
    bw_wr32((u8 *)state + 20, crc_of_save("own 1"));
    (void)put(T_DIR "/mods/mod-b/pokeblack.bin", state, sizeof state);
    BW_CHECK_EQ("the game has a save", bw_slots_load_file(T_DIR "/multiplayer/games/One/host.sav"), 1);
    BW_CHECK_EQ("the data written with it is its own",
                bw_plat_path_kind(T_DIR "/mods/mod-a/multiplayer-games-One-host.bin"), BW_PATH_FILE);
    BW_CHECK_EQ("and still where it was", bw_plat_path_kind(T_DIR "/mods/mod-a/pokeblack.bin"), BW_PATH_FILE);
    BW_CHECK_EQ("the own save's stays out",
                bw_plat_path_kind(T_DIR "/mods/mod-b/multiplayer-games-One-host.bin"), BW_PATH_NONE);
    BW_CHECK_EQ("mods write to the game's", strcmp(bw_mod_savedata_save_name(), "multiplayer-games-One-host"), 0);
    bw_slots_own();
    snprintf(dir, sizeof dir, "%s", bw_mod_savedata_save_name());
    BW_CHECK_EQ("and after it to the own save's again", strstr(dir, "multiplayer") == NULL, 1);
    (void)bw_plat_remove_tree(T_DIR "/mods");
    (void)bw_plat_remove_tree(T_DIR "/multiplayer");
}

/* A multiplayer game's file stays in force whatever the title does with
 * the player's own saves: put back, one of them would be written over. */
static void test_multiplayer_file(void)
{
    char label[32];
    int rom;

    printf("a multiplayer game's file\n");
    (void)put(T_DIR "/pokeblack.sav", "own 1", 5);
    (void)put(T_DIR "/slots/save2.sav", "own 2", 5);
    (void)put(T_DIR "/slots/save3.sav", "own 3", 5);
    bw_slots_forget();
    g_have_control = 1;
    BW_CHECK_EQ("the player's own slot is in force", bw_slots_outside(), 0);
    BW_CHECK_EQ("a new game's file holds no save", bw_slots_load_file(T_DIR "/new.sav"), 0);
    BW_CHECK_EQ("it is in force", bw_slots_outside(), 1);
    bw_slots_settle();
    BW_CHECK_EQ("after the title listed its rows", bw_slots_outside(), 1);
    BW_CHECK_EQ("Left and Right change nothing", bw_slots_flip(1) || bw_slots_flip(-1), 0);
    BW_CHECK_EQ("and it is in force", bw_slots_outside(), 1);
    bw_slots_label(label, sizeof label);
    BW_CHECK_EQ("no count of the player's saves beside it", label[0], 0);
    (void)bw_slots_judge_bytes((const unsigned char *)"file", 4, &rom);
    BW_CHECK_EQ("after a file to import was read", bw_slots_outside(), 1);
    BW_CHECK_EQ("the save imported", bw_slots_added(3), 1);
    BW_CHECK_EQ("does not take its place", bw_slots_outside(), 1);
    bw_slots_own();
    BW_CHECK_EQ("the game over, the player's own is back", bw_slots_outside(), 0);
    test_multiplayer_state();
    BW_CHECK_EQ("the one imported", bw_slots_current(), 3);
    BW_CHECK_EQ("Left and Right work again", bw_slots_flip(1), 1);
    g_have_control = 0;
    (void)remove(T_DIR "/slots/save2.sav");
    (void)remove(T_DIR "/slots/save3.sav");
}

int main(void)
{
    static const char save[] = "200 hours";
    char path[256], src[512], name[128], state[BW_MOD_STATE_HEADER_SIZE + 4];
    int i, staged = 0, bad = 0;

    (void)bw_plat_remove_tree(T_DIR);
    BW_REQUIRE("the save folder is made", bw_plat_mkdirs(T_DIR "/slots") == 0);
    bw_set_save_dir(T_DIR);

    printf("the free slot\n");
    BW_CHECK_EQ("with no save, slot 1 is free", bw_slots_free(), 1);
    BW_REQUIRE("a save", put(T_DIR "/pokeblack.sav", save, sizeof save) == 0);
    BW_CHECK_EQ("its slot is not free", bw_slots_free(), 2);
    {
        /* another program holds the file */
#ifdef _WIN32
        FILE *held = _fsopen(T_DIR "/pokeblack.sav", "rb", _SH_DENYRW);
        FILE *probe = fopen(T_DIR "/pokeblack.sav", "rb");

        BW_REQUIRE("the file is held", held != NULL && probe == NULL);
        BW_CHECK_EQ("a save that cannot be opened is not free either", bw_slots_free(), 2);
        fclose(held);
#else
        if (geteuid() != 0) {
            BW_REQUIRE("the file is held", chmod(T_DIR "/pokeblack.sav", 0) == 0);
            BW_CHECK_EQ("a save that cannot be opened is not free either", bw_slots_free(), 2);
            (void)chmod(T_DIR "/pokeblack.sav", 0644);
        }
#endif
    }
    BW_REQUIRE("an empty file", put(T_DIR "/slots/save2.sav", "", 0) == 0);
    BW_CHECK_EQ("a file with nothing in it is free", bw_slots_free(), 2);

    test_multiplayer_file();
    bw_slots_forget();
    test_handoff();
    BW_REQUIRE("slot 1 again", put(T_DIR "/pokeblack.sav", save, sizeof save) == 0);

    printf("the export\n");
    memset(state, 0, sizeof state);
    bw_wr32((u8 *)state, BW_MOD_STATE_MAGIC);
    for (i = 0; i < T_MODS; i++) {
        snprintf(path, sizeof path, T_DIR "/mods/mod-%d", i);
        bad += bw_plat_mkdirs(path) != 0;
        snprintf(path, sizeof path, T_DIR "/mods/mod-%d/pokeblack.bin", i);
        bad += put(path, state, sizeof state) != 0;
    }
    BW_REQUIRE("the mods' files", bad == 0);
    BW_CHECK_EQ("the save is exported", bw_saves_export_prepare(1, "Test", src, sizeof src, name, sizeof name, &staged),
                BW_SAVEMOVE_OK);
    BW_CHECK_EQ("as a zip", staged, 1);
    {
        FILE *f = fopen(src, "rb");
        unsigned char *z = NULL;
        long n = 0, k, members = -1;

        if (f != NULL && fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 22 && fseek(f, 0, SEEK_SET) == 0
            && (z = (unsigned char *)malloc((size_t)n)) != NULL && fread(z, 1, (size_t)n, f) == (size_t)n) {
            for (k = n - 22; k >= 0; k--) {
                if (memcmp(z + k, "PK\005\006", 4) == 0) {
                    members = z[k + 10] | z[k + 11] << 8;
                    break;
                }
            }
        }
        if (f != NULL) {
            fclose(f);
        }
        free(z);
        BW_CHECK_EQ("with the save and every mod's file", members, T_MODS + 1);
    }
    (void)bw_plat_remove_tree(T_DIR);
    BW_REPORT("test_save_safety");
}
