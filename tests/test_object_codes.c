/*
 * tests/test_object_codes.c -- the rows of the field's object codes: the
 * game's own, the ones mods add (sdk/ow_sprites.c) and the other players'
 * figures (engine/avatar/avatar_field.c).
 *
 * Three places find the row of a code: the game's own function
 * (stubs/reimpl_fldmmdl_objcode.c), the mods' sprites and the figures.  They
 * must agree for every code, or a mod's sprite lands on another person's
 * row.  The two families of games have different ranges, so this test is
 * built once with the numbers of each (sdk/game_numbers.h).
 *
 * The archives are made here: a table with one row per code, each with its
 * code in it, two rows of a mod after them, a list of a kind of zone with old
 * copies of some rows, and one small sprite for all.
 */
#include <stdlib.h>

#include "types.h"
#include "port.h"
#include "vfs.h"
#include "png.h"
#include "ow_sprites.h"
#include "avatar.h"
#include "avatar_int.h"
#include "port_test.h"

#define ROW 0x1Cu
#define MOD_ROWS 2u
#define PLAIN_ROWS (BW_OW_GAME_ROWS + MOD_ROWS)

extern u32 FLDMMDL_ObjCodeToTableIndex(u32 x);

/* ---- a file layer of our own: the members as they are now ---- */

static struct Member { const char *arc; u32 index, size; u8 *data; } g_member[512];
static u32 g_members;

static struct Member *find(const char *arc, u32 index)
{
    u32 i;

    for (i = 0; i < g_members; i++) {
        if (g_member[i].index == index && strcmp(g_member[i].arc, arc) == 0) {
            return &g_member[i];
        }
    }
    return NULL;
}

int bw_vfs_mem_set(const char *root, const char *rel, u32 index, const void *data, u32 size)
{
    struct Member *m = find(rel, index);

    (void)root;
    if (m == NULL) {
        if (g_members == sizeof g_member / sizeof g_member[0]) {
            return -1;
        }
        m = &g_member[g_members++];
        m->arc = rel;
        m->index = index;
        m->data = NULL;
    }
    free(m->data);
    m->data = (u8 *)malloc(size);
    m->size = size;
    memcpy(m->data, data, size);
    return 0;
}

/* (what a run added goes with a new process here) */
u32 bw_vfs_mem_clear(const char *root, const char *rel, u32 index) { (void)root; (void)rel; (void)index; return 0; }
void bw_vfs_flush_path(const char *rel) { (void)rel; }

int bw_arc_open(BwArcFile *arc, const char *rel)
{
    u32 i;

    memset(arc, 0, sizeof *arc);
    for (i = 0; i < g_members; i++) {
        if (strcmp(g_member[i].arc, rel) == 0) {
            memcpy(arc->file, &g_member[i].arc, sizeof g_member[i].arc);
            arc->count++;
        }
    }
    return arc->count > 0 ? 0 : -1;
}

static struct Member *of(const BwArcFile *arc, u32 index)
{
    const char *rel;

    memcpy(&rel, arc->file, sizeof rel);
    return find(rel, index);
}

void bw_arc_close(BwArcFile *arc) { (void)arc; }
long bw_arc_member_size(BwArcFile *arc, u32 member) { return of(arc, member) != NULL ? (long)of(arc, member)->size : -1; }

long bw_arc_read_member(BwArcFile *arc, u32 member, void *dst, u32 dst_size)
{
    struct Member *m = of(arc, member);

    if (m == NULL || m->size > dst_size) {
        return -1;
    }
    memcpy(dst, m->data, m->size);
    return (long)m->size;
}

/* ---- no mod gives pictures here, and the looks are bytes ---- */

u32 bw_data_generation(void) { return 1; }
u32 bw_mod_count(void) { return 0; }
const char *bw_mod_root_at(u32 i) { (void)i; return NULL; }
int bw_mod_own_path(char *out, size_t size, const char *root, const char *rel) { (void)out; (void)size; (void)root; (void)rel; return -1; }
int bw_mod_table_path(char *out, size_t size, const char *root, const char *name) { (void)out; (void)size; (void)root; (void)name; return -1; }
int bw_png_load(const char *path, BwPng *out, char *err, size_t err_size) { (void)path; (void)out; (void)err; (void)err_size; return -1; }
void bw_png_free(BwPng *png) { (void)png; }
int bw_png_write_indexed(const char *path, u32 width, u32 height, const u8 *index, const u8 (*palette)[4], u32 colours)
{
    (void)path; (void)width; (void)height; (void)index; (void)palette; (void)colours;
    return -1;
}
void avatar_bump_version(void) { }
void avatar_look_from_bytes(const u8 in[AVATAR_LOOK_BYTES], AvatarLook *out) { memset(out, 0, sizeof *out); out->body = in[0]; out->hair = in[1]; }

/* ---- the archives ---- */

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static void wr16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

/* The code of the game's row `i`, the ranges one after the other. */
static u32 code_at(u32 i)
{
    if (i < GAME_OBJCODE_END_0) {
        return i;
    }
    i -= GAME_OBJCODE_END_0;
    if (i < GAME_OBJCODE_END_1000 - 0x1000u) {
        return 0x1000u + i;
    }
    return 0x2000u + (i - (GAME_OBJCODE_END_1000 - 0x1000u));
}

static void make_archives(void)
{
    static u8 table[4 + PLAIN_ROWS * ROW], kind[4 + 4 * 2 + 3 * ROW], sprite[0x80];
    const u32 named[3] = { GAME_OBJCODE_END_0 - 1u, 0x1001u, GAME_OBJCODE_END_2000 - 1u };
    u32 i;

    wr16(table, PLAIN_ROWS);
    for (i = 0; i < PLAIN_ROWS; i++) {
        u8 *row = table + 4 + i * ROW;

        wr16(row, i < BW_OW_GAME_ROWS ? code_at(i) : 0x3100u + 0x20u * (i - BW_OW_GAME_ROWS));
        row[2] = 1;
        wr16(row + 0x14, i);                    /* the row's own mark */
    }
    bw_vfs_mem_set("", GAME_ARC_MMDL_TABLE, 0, table, sizeof table);
    wr16(kind, 3);
    for (i = 0; i < 3; i++) {
        wr16(kind + 2 + i * 2, named[i]);       /* the copies of the rows are old: all zero */
    }
    bw_vfs_mem_set("", GAME_ARC_MMDL_KINDS, 0, kind, sizeof kind);
    /* one palette of 16 colours at 0x60 */
    memcpy(sprite, "TEX0", 4);
    sprite[0x34] = 0x40;                        /* the palettes' names, one */
    sprite[0x38] = 0x60;
    sprite[0x40 + 1] = 1;
    bw_vfs_mem_set("", GAME_ARC_MMDL_PICTURES, 0, sprite, sizeof sprite);
}

static const u8 *row_now(u32 code)
{
    const struct Member *t = find(GAME_ARC_MMDL_TABLE, 0);
    const u32 at = 4 + FLDMMDL_ObjCodeToTableIndex(code) * ROW;

    return at + ROW <= t->size ? t->data + at : t->data + 4;
}

int main(void)
{
    static const u16 code_of[2][GAME_AVATAR_FORMS] = GAME_AVATAR_CODES;
    static const u8 form_of[] = GAME_AVATAR_FORM_OF_SLOT;
    u32 i, wrong = 0;
    int body, slot;

    make_archives();
    BW_REQUIRE("the figures are added", avatar_field_register() == 0);

    for (i = 0; i < BW_OW_GAME_ROWS; i++) {
        wrong += rd16(row_now(code_at(i))) != code_at(i) || FLDMMDL_ObjCodeToTableIndex(code_at(i)) != i;
    }
    BW_CHECK_EQ("the game's codes find their own rows", wrong, 0);
    for (i = 0; i < MOD_ROWS; i++) {
        BW_CHECK_EQ("a mod's code finds its row", rd16(row_now(0x3100u + 0x20u * i)), 0x3100u + 0x20u * i);
        BW_CHECK_EQ("and it is where the mod put it", bw_ow_mod_row(0x3100u + 0x20u * i), BW_OW_GAME_ROWS + i);
    }
    BW_CHECK_EQ("a code nobody adds is the game's fallback", FLDMMDL_ObjCodeToTableIndex(0x3101u), 10);
    BW_CHECK_EQ("the first code past the first range too", FLDMMDL_ObjCodeToTableIndex(GAME_OBJCODE_END_0), 10);
    {   /* the mods' side finds the same rows: each old copy is now its code's row */
        const u8 *kind = find(GAME_ARC_MMDL_KINDS, 0)->data;

        for (i = 0; i < 3; i++) {
            BW_CHECK_EQ("a zone's copy is its code's row", memcmp(kind + 4 + 4 * 2 + i * ROW, row_now(rd16(kind + 2 + i * 2)), ROW), 0);
        }
    }
    for (body = 0; body < 2; body++) {
        const u8 look[AVATAR_LOOK_BYTES] = { (u8)body, 3 };

        for (slot = 0; slot < (int)sizeof form_of; slot++) {
            const u32 code = avatar_field_code_slot(look, slot), game = code_of[body][form_of[slot]];
            AvatarLook seen;
            const u8 *row, *picture;

            BW_REQUIRE("a figure has a code of its own", avatar_field_is_code(code));
            BW_CHECK_EQ("the code stands for the game's", avatar_field_game_code(code), game);
            row = row_now(code);
            BW_CHECK_EQ("the code finds its row", rd16(row), code);
            BW_CHECK_EQ("a copy of the game's row", rd16(row + 0x14), rd16(row_now(game) + 0x14));
            picture = find(GAME_ARC_MMDL_PICTURES, rd16(row + 0x10))->data;
            BW_CHECK_EQ("whose picture names the look", avatar_field_tag_look((u16)rd16(picture + 0x60), &seen), 1);
            BW_CHECK_EQ("with its body", seen.body, body);
            BW_CHECK_EQ("and its hair", seen.hair, 3);
        }
        BW_CHECK_EQ("no figure past the last", avatar_field_code_slot(look, (int)sizeof form_of), 0);
    }
    BW_CHECK_EQ("a game's code stands for itself", avatar_field_game_code(GAME_AVATAR_CODE_LAST), GAME_AVATAR_CODE_LAST);
    BW_CHECK_EQ("a mod's too", avatar_field_game_code(0x3100u), 0x3100u);
    BW_REPORT("test_object_codes");
}
