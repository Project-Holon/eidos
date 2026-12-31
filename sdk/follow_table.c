/*
 * sdk/follow_table.c -- the walking pictures of the Pokemon that follows the
 * player (sdk/follow.h).
 *
 * The games keep a list of the Pokemon that have a walking picture, for the
 * Pokemon of the Entralink forest and the Hidden Hollows (GAME_ARC_FOLLOWERS,
 * read by arm9/tpoke_data.c): entries of four u16, the species, the sex (0
 * male, 1 female, 2 either), the form and the object code.  Black and White
 * have species 1 to 493; Black 2 and White 2 have those and 53 more.  When
 * Black or White runs and the player has Black 2's or White 2's data too,
 * those 53 are taken from there, as object codes of the port's own after the
 * other players' figures (engine/avatar/avatar_field.c).
 *
 * A mod's lines come first.  They name an object code: one of the game's, or
 * one the mod made from its own PNG (overworld.txt, sdk/ow_sprites.h).
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "follow.h"
#include "game_numbers.h"
#include "port.h"
#include "vfs.h"
#ifdef GAME_FOLLOWERS_ELSEWHERE
#include "../install/setup.h"
#endif

typedef struct Entry {
    u16 species, sex, form, code;
} Entry;

typedef struct List {
    Entry *e;
    u32 n, cap;
} List;

static List g_mods, g_game;
static int g_on;

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 rd32(const u8 *p) { return rd16(p) | (rd16(p + 2) << 16); }

static int add(List *l, u32 species, u32 sex, u32 form, u32 code)
{
    Entry *e;

    if (l->n == l->cap) {
        u32 cap = l->cap != 0 ? l->cap * 2u : 64u;

        e = (Entry *)realloc(l->e, cap * sizeof *e);
        if (e == NULL) {
            return -1;
        }
        l->e = e;
        l->cap = cap;
    }
    e = &l->e[l->n++];
    e->species = (u16)species;
    e->sex = (u16)sex;
    e->form = (u16)form;
    e->code = (u16)code;
    return 0;
}

/* The last entry that fits: a later mod's line wins. */
static u32 find(const List *l, u32 species, u32 sex, u32 form)
{
    u32 i;

    for (i = l->n; i > 0; i--) {
        const Entry *e = &l->e[i - 1u];

        if (e->species == species && e->form == form && (e->sex == BW_FOLLOW_ANY || e->sex == sex)) {
            return e->code;
        }
    }
    return 0;
}

int bw_follow_on(void)
{
    return g_on;
}

u32 bw_follow_code(u32 species, u32 sex, u32 form)
{
    const List *lists[2] = { &g_mods, &g_game };
    int i;

    if (!g_on || species == 0) {
        return 0;
    }
    for (;;) {
        for (i = 0; i < 2; i++) {
            u32 code = find(lists[i], species, sex, form);

            if (code == 0 && sex > BW_FOLLOW_FEMALE) {      /* (no sex: a picture of either serves) */
                code = find(lists[i], species, BW_FOLLOW_MALE, form);
            }
            if (code != 0) {
                return code;
            }
        }
        if (form == 0) {
            return 0;
        }
        form = 0;
    }
}

void bw_follow_clear(void)
{
    g_mods.n = 0;
    g_game.n = 0;
    g_on = 0;
}

/* ---- followers.txt ---- */

static int fail(char *why, int size, const char *text)
{
    if (why != NULL && size > 0) {
        snprintf(why, (size_t)size, "%s", text);
    }
    return -1;
}

static int number(const char *s, u32 last, u32 *out)
{
    char *end;
    unsigned long v = strtoul(s, &end, 0);

    if (!isdigit((unsigned char)s[0]) || *end != '\0' || v > last) {
        return -1;
    }
    *out = (u32)v;
    return 0;
}

int bw_follow_parse_line(const char *text, char *why, int why_size)
{
    char line[256], *hash, *eq, *w, *rest;
    u32 species = 0, sex = BW_FOLLOW_ANY, form = 0, code = 0;

    snprintf(line, sizeof line, "%s", text);
    if ((hash = strchr(line, '#')) != NULL) {
        *hash = '\0';
    }
    if (strtok(line, " \t\r\n") == NULL) {
        return 1;
    }
    snprintf(line, sizeof line, "%s", text);
    if ((hash = strchr(line, '#')) != NULL) {
        *hash = '\0';
    }
    if ((eq = strchr(line, '=')) == NULL) {
        return fail(why, why_size, "expected `following = on` or `<species> [form <n>] [male|female] = <object code>`");
    }
    *eq = '\0';
    rest = strtok(eq + 1, " \t\r\n");
    if (rest == NULL || strtok(NULL, " \t\r\n") != NULL) {
        return fail(why, why_size, "one value after the `=`");
    }
    w = strtok(line, " \t\r\n");
    if (w != NULL && strcmp(w, "following") == 0) {
        if (strtok(NULL, " \t\r\n") != NULL || (strcmp(rest, "on") != 0 && strcmp(rest, "off") != 0)) {
            return fail(why, why_size, "following is `on` or `off`");
        }
        g_on = strcmp(rest, "on") == 0;
        return 0;
    }
    if (w == NULL || number(w, 0xFFFFu, &species) != 0 || species == 0) {
        return fail(why, why_size, "the line starts with a species' number");
    }
    while ((w = strtok(NULL, " \t\r\n")) != NULL) {
        if (strcmp(w, "male") == 0) {
            sex = BW_FOLLOW_MALE;
        } else if (strcmp(w, "female") == 0) {
            sex = BW_FOLLOW_FEMALE;
        } else if (strcmp(w, "form") == 0) {
            w = strtok(NULL, " \t\r\n");
            if (w == NULL || number(w, 0xFFu, &form) != 0) {
                return fail(why, why_size, "`form` takes a number");
            }
        } else {
            return fail(why, why_size, "after the species: `form <n>`, `male` or `female`");
        }
    }
    if (number(rest, 0x3EFFu, &code) != 0 || code == 0) {
        return fail(why, why_size, "the picture is an object code, at most 0x3EFF");
    }
    return add(&g_mods, species, sex, form, code) == 0 ? 0 : fail(why, why_size, "no memory");
}

static void read_mods(void)
{
    u32 m;

    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[256], why[200];
        FILE *f;
        int n = 0;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "followers.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            n++;
            if (bw_follow_parse_line(line, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            }
        }
        fclose(f);
    }
}

/* ---- the game's own list ---- */

static u8 *read_member(const char *arc_path, u32 member, u32 *size, u32 *count)
{
    BwArcFile arc;
    long n;
    u8 *buf = NULL;

    *size = 0;
    if (bw_arc_open(&arc, arc_path) != 0) {
        return NULL;
    }
    if (count != NULL) {
        *count = arc.count;
    }
    n = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (n > 0 && (buf = (u8 *)malloc((size_t)n)) != NULL && bw_arc_read_member(&arc, member, buf, (u32)n) != n) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    *size = buf != NULL ? (u32)n : 0;
    return buf;
}

static void take_list(const u8 *d, u32 size)
{
    u32 i;

    for (i = 0; i + 8u <= size; i += 8u) {
        (void)add(&g_game, rd16(d + i), rd16(d + i + 2), rd16(d + i + 4), rd16(d + i + 6));
    }
}

#ifdef GAME_FOLLOWERS_ELSEWHERE
/* ---- Black 2's and White 2's list, for Black and White ---- */

/* stubs/reimpl_fldmmdl_objcode.c: the port's own codes */
extern u32 g_bw_objcode_extra_base;
extern u32 g_bw_objcode_extra_count;

#define PRIVATE_CODE 0x3F00u
#define PRIVATE_END  0x4000u        /* scripts read 0x4000 and up as a variable */
#define ROW          0x1Cu

typedef struct Narc {
    u8 *d;
    u32 size, count, fat, image;
} Narc;

/* A member of an archive file read whole, or NULL. */
static const u8 *narc_member(const Narc *a, u32 i, u32 *size)
{
    u32 from, to;

    if (a->d == NULL || i >= a->count) {
        return NULL;
    }
    from = rd32(a->d + a->fat + i * 8u);
    to = rd32(a->d + a->fat + i * 8u + 4u);
    if (from > to || to > a->size - a->image) {
        return NULL;
    }
    *size = to - from;
    return a->d + a->image + from;
}

static int narc_read(Narc *a, const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    u32 at;

    memset(a, 0, sizeof *a);
    if (f == NULL) {
        return -1;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0x1C && fseek(f, 0, SEEK_SET) == 0
        && (a->d = (u8 *)malloc((size_t)n)) != NULL && fread(a->d, 1, (size_t)n, f) == (size_t)n) {
        a->size = (u32)n;
    }
    fclose(f);
    if (a->size != 0 && memcmp(a->d, "NARC", 4) == 0) {
        a->count = rd16(a->d + 0x18);
        a->fat = 0x1C;
        at = 0x10 + rd32(a->d + 0x14);                      /* the names */
        if (a->count < 0x4000u && a->fat + a->count * 8u <= at && at + 8u <= a->size) {
            a->image = at + rd32(a->d + at + 4) + 8u;       /* past the pictures' own header */
            if (a->image > at && a->image <= a->size) {
                return 0;
            }
        }
    }
    free(a->d);
    memset(a, 0, sizeof *a);
    return -1;
}

static const u8 *row_of(const u8 *t, u32 size, u32 code)
{
    u32 i;

    for (i = 4; i + ROW <= size; i += ROW) {
        if (rd16(t + i) == code) {
            return t + i;
        }
    }
    return NULL;
}

/* The species this game has no picture of, from the other two games' data:
 * each a picture past the archive's last, a row and a code of its own. */
static void take_elsewhere(void)
{
    static const BwGame from[2] = { BW_GAME_BLACK2, BW_GAME_WHITE2 };
    Narc list, table, pics;
    const u8 *l, *t;
    u8 *own = NULL, *grown = NULL;
    u32 lsize = 0, tsize = 0, size = 0, sprites = 0, i, added = 0, have = 0, game = g_game.n;
    int k;

    memset(&list, 0, sizeof list);
    memset(&table, 0, sizeof table);
    memset(&pics, 0, sizeof pics);
    for (k = 0; k < 2 && !have; k++) {
        const char *test = getenv("EIDOS_FOLLOW_FROM");     /* (a program of one pair takes no other pair's folder) */
        char dir[1024], path[1200];

        if (test != NULL) {
            snprintf(dir, sizeof dir, "%s", test);
        } else if (bw_setup_find_game(from[k], dir, sizeof dir) != 0) {
            continue;
        }
        snprintf(path, sizeof path, "%s/data/%s", dir, GAME_FOLLOWERS_ELSEWHERE);
        have = narc_read(&list, path) == 0;
        snprintf(path, sizeof path, "%s/data/%s", dir, GAME_FOLLOWERS_ELSEWHERE_TABLE);
        have = have && narc_read(&table, path) == 0;
        snprintf(path, sizeof path, "%s/data/%s", dir, GAME_FOLLOWERS_ELSEWHERE_PICTURES);
        have = have && narc_read(&pics, path) == 0;
        if (!have) {
            free(list.d);
            free(table.d);
            free(pics.d);
        }
    }
    if (!have) {
        return;
    }
    l = narc_member(&list, 0, &lsize);
    t = narc_member(&table, 0, &tsize);
    own = read_member(GAME_ARC_MMDL_TABLE, 0, &size, NULL);
    free(read_member(GAME_ARC_MMDL_PICTURES, 0, &i, &sprites));
    if (l != NULL && t != NULL && own != NULL && g_bw_objcode_extra_count != 0
        && size == 4u + (g_bw_objcode_extra_base + g_bw_objcode_extra_count) * ROW) {
        grown = (u8 *)malloc(size + (lsize / 8u) * ROW);
    }
    for (i = 0; grown != NULL && i + 8u <= lsize; i += 8u) {
        u32 species = rd16(l + i), code = PRIVATE_CODE + g_bw_objcode_extra_count + added, psize = 0, j;
        const u8 *row = row_of(t, tsize, rd16(l + i + 6)), *pic;
        u8 *to;

        for (j = 0; j < game && g_game.e[j].species != species; j++) {
        }
        if (j < game || row == NULL || code >= PRIVATE_END
            || (pic = narc_member(&pics, rd16(row + 0x10), &psize)) == NULL
            || bw_vfs_mem_set("", GAME_ARC_MMDL_PICTURES, sprites + added, pic, psize) != 0) {
            continue;
        }
        if (added == 0) {
            memcpy(grown, own, size);
        }
        to = grown + size + added * ROW;
        memcpy(to, row, ROW);
        to[0] = (u8)code;
        to[1] = (u8)(code >> 8);
        to[0x10] = (u8)(sprites + added);
        to[0x11] = (u8)((sprites + added) >> 8);
        (void)add(&g_game, species, rd16(l + i + 2), rd16(l + i + 4), code);
        added++;
    }
    if (added > 0) {
        u32 n = g_bw_objcode_extra_base + g_bw_objcode_extra_count + added;

        for (k = 0; k < 4; k++) {
            grown[k] = (u8)(n >> (8 * k));      /* (the table's first word is its row count) */
        }
        (void)bw_vfs_mem_set("", GAME_ARC_MMDL_TABLE, 0, grown, size + added * ROW);
        bw_vfs_flush_path(GAME_ARC_MMDL_TABLE);
        bw_vfs_flush_path(GAME_ARC_MMDL_PICTURES);
        g_bw_objcode_extra_count += added;
        fprintf(stderr, "eidos: following: %u more walking pictures from Black 2 or White 2\n", (unsigned)added);
    }
    free(grown);
    free(own);
    free(list.d);
    free(table.d);
    free(pics.d);
}
#endif

void bw_follow_load(void)
{
    u32 size;
    u8 *d;

    bw_follow_clear();
    read_mods();
    if (!g_on) {
        return;
    }
    d = read_member(GAME_ARC_FOLLOWERS, 0, &size, NULL);
    if (d != NULL) {
        take_list(d, size);
        free(d);
    }
#ifdef GAME_FOLLOWERS_ELSEWHERE
    take_elsewhere();
#endif
    fprintf(stderr, "eidos: following: on, %u walking pictures, %u from mods\n", (unsigned)(g_game.n + g_mods.n),
            (unsigned)g_mods.n);
}
