/*
 * tests/test_learnsets.c -- lists a mod left out (sdk/learnsets.c): a form
 * with no level-up list has its species' own, a species with none learns
 * nothing, a list too long or without an end mark ends in the room the game
 * has, and a species with no evolutions has none.  Archives made here, no
 * game data.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "vfs.h"
#include "port_test.h"

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define MKDIR(p) mkdir((p), 0777)
#define RMDIR(p) rmdir(p)
#endif

struct EvolutionRow;
struct ArcHandle;
extern void POKE_PERSONAL_LoadLevelUpMoves(u32 species, int form, void *dst);
extern void SHINKA_CHECK_LoadData(u32 species, struct EvolutionRow *rows);
extern u32 SHINKA_CHECK_GetRowParam(struct ArcHandle *arc, u32 species, u32 rowIndex, u32 field);

#define ROOT "learnsets_tmp"

/* The game's number of a form's data, for the forms of species 1 below. */
u32 POKE_PERSONAL_GetFormDataId(u32 species, s32 form)
{
    return species == 1 && form > 0 ? 3u + (u32)form : species;
}

/* A Pokemon of species 2 (the long list) at this level, with a place free. */
static u32 g_level;
struct PokemonParam;
extern u16 POKE_TOOL_LearnLevelUpMove(struct PokemonParam *pp, u32 *tableIndex, u32 heapId);

u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 id, uintptr_t arg)
{
    (void)pp;
    (void)arg;
    return id == 5u ? 2u : id == 0x9Eu ? g_level : 0u;
}

u16 POKE_TOOL_AddMove(struct PokemonParam *pp, u16 move)
{
    (void)pp;
    return move;
}

static int write_narc(const char *path, const u8 *const *data, const u32 *sizes, u32 n)
{
    u8 *img = NULL;
    u32 size = 0;
    FILE *fp;

    if (bw_narc_pack(data, sizes, n, NULL, 0, &img, &size) != 0 || (fp = fopen(path, "wb")) == NULL) {
        return -1;
    }
    fwrite(img, 1, size, fp);
    fclose(fp);
    free(img);
    return 0;
}

#define GUARD 0x5A5Au
#define ROOM 64         /* BW_LEVEL_MOVES_MAX and the end mark */
static u16 list[ROOM * 2 + 8];

/* The moves of a list, or -1 with no end mark in the 64 pairs, or
 * -2 with something written past them. */
static int load(u32 species, int form)
{
    int i;

    for (i = 0; i < ROOM * 2 + 8; i++) {
        list[i] = GUARD;
    }
    POKE_PERSONAL_LoadLevelUpMoves(species, form, list);
    for (i = ROOM * 2; i < ROOM * 2 + 8; i++) {
        if (list[i] != GUARD) {
            return -2;
        }
    }
    for (i = 0; i < ROOM; i++) {
        if (list[i * 2] == 0xFFFFu && list[i * 2 + 1] == 0xFFFFu) {
            return i;
        }
    }
    return -1;
}

int main(void)
{
    /* species 1: forms at 4 (a list), 5 (empty member), 6 (only an end mark), 7 (past the archive's end).
     * 2: 80 moves.  3: no end mark. */
    static u8 rec[8][0x3C];
    static const u16 own[] = { 10, 1, 11, 5, 12, 9, 0xFFFF, 0xFFFF };
    static const u16 formed[] = { 20, 1, 0xFFFF, 0xFFFF };
    static const u16 none[] = { 0xFFFF, 0xFFFF };
    static const u16 open_end[] = { 30, 1, 31, 2 };
    static u16 full[ROOM * 2], many[162];
    static u16 evo[21];
    const u8 *data[8];
    u32 sizes[8];
    u16 rows[21];
    int i, sum;

    MKDIR(ROOT);
    MKDIR(ROOT "/a");
    MKDIR(ROOT "/a/0");
    MKDIR(ROOT "/a/0/1");
    for (i = 0; i < 8; i++) {
        data[i] = rec[i];
        sizes[i] = 0x3C;
    }
    BW_REQUIRE("the stats archive", write_narc(ROOT "/a/0/1/6", data, sizes, 8) == 0);

    for (i = 0; i < 80; i++) {
        many[i * 2] = (u16)(100 + i);
        many[i * 2 + 1] = (u16)(1 + i);
    }
    many[160] = many[161] = 0xFFFFu;
    memcpy(full, many, (ROOM - 1) * 2 * sizeof(u16));
    full[ROOM * 2 - 2] = full[ROOM * 2 - 1] = 0xFFFFu;
    data[0] = (const u8 *)full;      sizes[0] = sizeof full;
    data[1] = (const u8 *)own;       sizes[1] = sizeof own;
    data[2] = (const u8 *)many;      sizes[2] = sizeof many;
    data[3] = (const u8 *)open_end;  sizes[3] = sizeof open_end;
    data[4] = (const u8 *)formed;    sizes[4] = sizeof formed;
    data[5] = (const u8 *)none;      sizes[5] = 0;
    data[6] = (const u8 *)none;      sizes[6] = sizeof none;
    BW_REQUIRE("the lists", write_narc(ROOT "/a/0/1/8", data, sizes, 7) == 0);

    evo[0] = 4;
    evo[1] = 16;
    evo[2] = 2;
    data[0] = data[1] = (const u8 *)evo;
    sizes[0] = sizes[1] = sizeof evo;
    data[2] = (const u8 *)evo;
    sizes[2] = 0;
    BW_REQUIRE("the evolutions", write_narc(ROOT "/a/0/1/9", data, sizes, 3) == 0);

    bw_set_data_root(ROOT);
    BW_REQUIRE("the stats archive opens", bw_open_personal_archive() == 0);

    BW_CHECK_EQ("a species' list", load(1, 0), 3);
    BW_CHECK_EQ("its last move", list[4], 12);
    BW_CHECK_EQ("a form's own list", load(1, 1), 1);
    BW_CHECK_EQ("the form's move", list[0], 20);
    BW_CHECK_EQ("an empty member: the species' list", load(1, 2), 3);
    BW_CHECK_EQ("the species' move", list[0], 10);
    BW_CHECK_EQ("only an end mark: no moves", load(1, 3), 0);
    BW_CHECK_EQ("past the archive's end: the species' list", load(1, 4), 3);
    BW_CHECK_EQ("the longest list that fits", load(0, 0), ROOM - 1);
    BW_CHECK_EQ("too long: cut to the room", load(2, 0), ROOM - 1);
    BW_CHECK_EQ("the last move kept", list[(ROOM - 2) * 2], 100 + ROOM - 2);
    {
        u32 at = 0;

        g_level = 60;
        BW_CHECK_EQ("level 60 of a long list: its move", POKE_TOOL_LearnLevelUpMove(NULL, &at, 0), 159);
        BW_CHECK_EQ("no second one", POKE_TOOL_LearnLevelUpMove(NULL, &at, 0), 0);
        g_level = 70;
        at = 0;
        BW_CHECK_EQ("past the room: none", POKE_TOOL_LearnLevelUpMove(NULL, &at, 0), 0);
    }
    BW_CHECK_EQ("no end mark: it gets one", load(3, 0), 2);
    BW_CHECK_EQ("a species with no list: no moves", load(7, 0), 0);

    memset(rows, 0x5A, sizeof rows);
    SHINKA_CHECK_LoadData(1, (struct EvolutionRow *)rows);
    BW_CHECK_EQ("an evolution", rows[0] == 4 && rows[1] == 16 && rows[2] == 2, 1);
    for (i = 2; i < 8; i += 5) {        /* an empty member, one past the end */
        int k;

        memset(rows, 0x5A, sizeof rows);
        SHINKA_CHECK_LoadData((u32)i, (struct EvolutionRow *)rows);
        for (sum = 0, k = 0; k < 21; k++) {
            sum |= rows[k];
        }
        BW_CHECK_EQ("no evolutions", sum, 0);
        BW_CHECK_EQ("no evolutions by the handle", SHINKA_CHECK_GetRowParam(NULL, (u32)i, 0, 0), 0);
    }

    bw_close_personal_archive();
    remove(ROOT "/a/0/1/6");
    remove(ROOT "/a/0/1/8");
    remove(ROOT "/a/0/1/9");
    RMDIR(ROOT "/a/0/1");
    RMDIR(ROOT "/a/0");
    RMDIR(ROOT "/a");
    RMDIR(ROOT);
    BW_REPORT("test_learnsets");
}
