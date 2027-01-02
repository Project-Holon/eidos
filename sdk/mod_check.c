/*
 * sdk/mod_check.c -- what a mod is in each of the four games
 * (sdk/mod_check.h).
 *
 * The rules of the paths are sdk/vfs.c's: Black and White read a mod's root,
 * Black 2 and White 2 its games/bw2 (all of it when the mod is for Black or
 * White too, docs/mods.md).  Here the folders are walked instead of asked
 * for one file, so what no file of the game asks for is found too.
 *
 * A problem is something the mod's maker did not mean: a file nobody reads, a
 * number the game has already.  A note is what belongs so, such as Black's
 * files in Black 2.
 *
 * Black 2 and White 2 load a mod only when all of it works there: one with a
 * part that does not (`parts`) is not loaded at all.  Black and White load it
 * without that part, as they always have.
 */

#include "mod_check.h"
#include "follow.h"
#include "follow_prints.h"

#include <stdlib.h>
#include <string.h>

#include "mod_api.h"
#include "mod_manifest.h"
#include "plat_dir.h"
#include "port.h"
#include "vfs.h"
#include "vfs_borrow.h"
#include "vfs_msg.h"

/* sdk/mod_manifest.c, which takes and gives the record as a void pointer */
extern void *bw_mod_manifest_new(const char *dir_name);
extern void  bw_mod_manifest_delete(void *manifest);
extern int   bw_mod_manifest_parse_dir(void *manifest, const char *root, const char *dir_name);

/* ------------------------------------------------------------------ */
/* The games                                                           */
/* ------------------------------------------------------------------ */

static const char *const k_codes[BW_MOD_CHECK_CODES] = {
    "other-game", "unknown-game", "needs-eidos", "needs-rom", "wrong-api", "unreadable",
    "games-line", "missing-counterpart", "no-archive", "gap", "number-taken", "not-supported", "missing-file", "borrow-line",
    "left-out", "unknown-table", "in-part",
};

static const struct { int bit; const char *name, *key; } k_games[4] = {
    { BW_MOD_GAME_BLACK, "Black", "black" }, { BW_MOD_GAME_WHITE, "White", "white" },
    { BW_MOD_GAME_BLACK2, "Black 2", "black2" }, { BW_MOD_GAME_WHITE2, "White 2", "white2" },
};

/* The archives whose members have the number of a species or form, an item or
 * a move: where each pair of games has them, and the first number free for a
 * mod (sdk/game_numbers.h, games/bw2/game_numbers.h; tests/test_mod_check.c
 * compares).  Members from there on may leave a gap behind the game's last:
 * the game asks for them by their number. */
enum { BY_SPECIES = 0, BY_ITEM, BY_MOVE, BY_NOTHING };

static const u32 k_first_free[3][2] = { { 715u, 754u }, { 627u, 639u }, { 560u, 560u } };
static const char *const k_what[3] = { "species or form", "item", "move" };

typedef struct Numbered {
    const char *path[2];        /* Black and White, Black 2 and White 2 */
    int  by;
    u32  each;                  /* members a number has */
    u32  from[2];               /* members before the first number's */
} Numbered;

static const Numbered k_numbered[] = {
    { { "a/0/0/4", "a/0/0/4" }, BY_SPECIES, 20u, { 0u, 0u } },  /* battle sprites */
    { { "a/0/0/7", "a/0/0/7" }, BY_SPECIES, 2u, { 7u, 8u } },   /* icons */
    { { "a/0/1/6", "a/0/1/6" }, BY_SPECIES, 1u, { 0u, 0u } },   /* stats */
    { { "a/0/1/8", "a/0/1/8" }, BY_SPECIES, 1u, { 0u, 0u } },   /* level-up moves */
    { { "a/0/1/9", "a/0/1/9" }, BY_SPECIES, 1u, { 0u, 0u } },   /* evolutions */
    { { "a/0/2/0", "a/0/2/0" }, BY_SPECIES, 1u, { 0u, 0u } },   /* the first of the family */
    { { "a/1/2/3", "a/1/2/4" }, BY_SPECIES, 1u, { 0u, 0u } },   /* egg moves */
    { { "a/1/6/7", "a/1/6/5" }, BY_SPECIES, 1u, { 5u, 5u } },   /* the Pokedex's icons */
    { { "a/1/9/4", "a/1/9/1" }, BY_SPECIES, 1u, { 0u, 0u } },   /* cry records */
    { { "a/0/2/1", "a/0/2/1" }, BY_MOVE, 1u, { 0u, 0u } },
    { { "a/0/2/4", "a/0/2/4" }, BY_ITEM, 1u, { 0u, 0u } },
};

/* Black 2 and White 2 number the archives a/<h>/<t>/<o> another way: what
 * Black and White have as archive `first` to `last` they have `shift` further
 * on.  Found by comparing the members of the two games' archives.  One in no
 * run has no archive of its own there, or none that could be told. */
static const struct { short first, last, shift; } k_shifts[] = {
    { 0, 29, 0 }, { 31, 99, -1 }, { 102, 133, 1 }, { 136, 148, 0 }, { 151, 153, -1 }, { 155, 179, -2 },
    { 181, 208, -3 }, { 212, 216, -3 }, { 218, 218, -4 }, { 221, 225, -5 }, { 228, 228, -4 }, { 233, 234, -4 },
};

/* The table files eidos reads, what the number at the start of a row is, and
 * whether Black 2 and White 2 read the file.  One that `waits` has its reader
 * there and not yet what asks for it in the game. */
static const struct { const char *name; int by; int bw2; } k_tables[] = {
    { "ability_handlers.txt", BY_NOTHING, 1 },
    { "balls.txt", BY_ITEM, 1 },
    { "cries.txt", BY_SPECIES, 1 },
    { "evolutions.txt", BY_NOTHING, 1 },
    { "weathers.txt", BY_NOTHING, 1 },
    { "terrains.txt", BY_NOTHING, 1 },
    { "battle_text.txt", BY_NOTHING, 1 },
    { "followers.txt", BY_SPECIES, 1 },
    { "footprints.txt", BY_SPECIES, 1 },
    { "gimmick_items.txt", BY_ITEM, 1 },
    { "grottoes.txt", BY_NOTHING, 1 },
    { "icon_palette.txt", BY_SPECIES, 1 },
    { "item_handlers.txt", BY_ITEM, 1 },
    { "item_heal.txt", BY_ITEM, 1 },
    { "item_icons.txt", BY_ITEM, 1 },
    { "machine_items.txt", BY_NOTHING, 1 },
    { "machine_moves.txt", BY_NOTHING, 1 },
    { "max_moves.txt", BY_NOTHING, 1 },
    { "mega.txt", BY_NOTHING, 1 },
    { "move_anims.txt", BY_MOVE, 1 },
    { "move_handlers.txt", BY_MOVE, 1 },
    { "move_kinds.txt", BY_NOTHING, 1 },
    { "overworld.txt", BY_NOTHING, 1 },
    { "particles.txt", BY_NOTHING, 1 },
    { "pickup.txt", BY_NOTHING, 1 },
    { "pokedex.txt", BY_SPECIES, 1 },
    { "regional_dex.txt", BY_SPECIES, 1 },
    { "shops.txt", BY_NOTHING, 1 },
    { "special_spots.txt", BY_NOTHING, 1 },
    { "species_abilities.txt", BY_SPECIES, 1 },
    { "tera.txt", BY_NOTHING, 1 },
    { "text_from.txt", BY_NOTHING, 1 },
    { "trainer_mons.txt", BY_NOTHING, 1 },
    { "trainer_sprites.txt", BY_NOTHING, 1 },
    { "type_chart.txt", BY_NOTHING, 1 },
    { "types.txt", BY_NOTHING, 1 },
    { "wild_forms.txt", BY_NOTHING, 1 },
    { "z_moves.txt", BY_NOTHING, 1 },
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define TABLES_DIR "eidos/tables"
#define MANIFEST_FILE "eidos_mod.txt"

const char *bw_mod_check_code(BwModCheckCode code)
{
    return (unsigned)code < BW_MOD_CHECK_CODES ? k_codes[code] : "";
}

const char *bw_mod_check_game(int game)
{
    u32 i;

    for (i = 0; i < 4u; i++) {
        if (k_games[i].bit == game) {
            return k_games[i].name;
        }
    }
    return "";
}

const char *bw_mod_check_game_key(int game)
{
    u32 i;

    for (i = 0; i < 4u; i++) {
        if (k_games[i].bit == game) {
            return k_games[i].key;
        }
    }
    return "";
}

const char *bw_mod_check_table(u32 i, int *in_bw2)
{
    if (i >= COUNT(k_tables)) {
        return NULL;
    }
    if (in_bw2 != NULL) {
        *in_bw2 = k_tables[i].bw2;
    }
    return k_tables[i].name;
}

/* ------------------------------------------------------------------ */
/* The result                                                          */
/* ------------------------------------------------------------------ */

static BwModCheckLine *add_line(BwModCheck *c, BwModCheckCode code, int note, u32 part, const char *path, long number,
                                u32 count)
{
    BwModCheckLine *l;

    if (c->line_count == c->line_cap) {
        const u32 cap = c->line_cap == 0u ? 8u : c->line_cap * 2u;
        BwModCheckLine *grown = (BwModCheckLine *)realloc(c->lines, cap * sizeof *grown);

        if (grown == NULL) {
            return NULL;
        }
        c->lines = grown;
        c->line_cap = cap;
    }
    l = &c->lines[c->line_count++];
    memset(l, 0, sizeof *l);
    l->code = code;
    l->note = note;
    l->part = part;
    l->number = number;
    l->count = count;
    snprintf(l->path, sizeof l->path, "%s", path);
    if (!note && (c->game & BW_MOD_GAME_BW2) != 0
        && (code == BW_MOD_CHECK_COUNTERPART || code == BW_MOD_CHECK_NOT_SUPPORTED || code == BW_MOD_CHECK_MISSING_FILE || code == BW_MOD_CHECK_BORROW_LINE
            || code == BW_MOD_CHECK_WRONG_API || code == BW_MOD_CHECK_UNREADABLE || code == BW_MOD_CHECK_NO_ARCHIVE)) {
        c->parts |= part;
    }
    return l;
}

#define SAY(line, ...)                                          \
    do {                                                        \
        BwModCheckLine *said_ = (line);                         \
        if (said_ != NULL) {                                    \
            snprintf(said_->text, sizeof said_->text, __VA_ARGS__); \
        }                                                       \
    } while (0)

static void add_read(BwModCheck *c, const char *path, u32 count)
{
    if (c->read_count == c->read_cap) {
        const u32 cap = c->read_cap == 0u ? 8u : c->read_cap * 2u;
        BwModCheckRead *grown = (BwModCheckRead *)realloc(c->reads, cap * sizeof *grown);

        if (grown == NULL) {
            return;
        }
        c->reads = grown;
        c->read_cap = cap;
    }
    snprintf(c->reads[c->read_count].path, sizeof c->reads[0].path, "%s", path);
    c->reads[c->read_count++].count = count;
}

/* A code file or rule that does not run is not among the files that are read. */
static void drop_reads(BwModCheck *c)
{
    u32 i, k, kept = 0;

    for (i = 0; i < c->read_count; i++) {
        int out = 0;

        for (k = 0; k < c->line_count && !out; k++) {
            const BwModCheckLine *l = &c->lines[k];

            out = !l->note && (l->part & (BW_MOD_PART_CODE | BW_MOD_PART_RULES)) != 0u
                  && strcmp(l->path, c->reads[i].path) == 0;
        }
        if (!out) {
            c->reads[kept++] = c->reads[i];
        }
    }
    c->read_count = kept;
}

void bw_mod_check_free(BwModCheck *c)
{
    free(c->lines);
    free(c->reads);
    memset(c, 0, sizeof *c);
}

u32 bw_mod_check_problems(const BwModCheck *c)
{
    u32 i, n = 0;

    for (i = 0; i < c->line_count; i++) {
        n += !c->lines[i].note;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Folders                                                             */
/* ------------------------------------------------------------------ */

typedef struct Names {
    char **at;
    u32 count, cap;
} Names;

static int keep_name(void *ctx, const char *name)
{
    Names *n = (Names *)ctx;
    const size_t len = strlen(name) + 1u;
    char *copy;

    if (n->count == n->cap) {
        const u32 cap = n->cap == 0u ? 32u : n->cap * 2u;
        char **grown = (char **)realloc(n->at, cap * sizeof *grown);

        if (grown == NULL) {
            return 1;
        }
        n->at = grown;
        n->cap = cap;
    }
    copy = (char *)malloc(len);
    if (copy == NULL) {
        return 1;
    }
    memcpy(copy, name, len);
    n->at[n->count++] = copy;
    return 0;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* The names in a folder, in order. */
static void list_names(const char *dir, Names *n)
{
    memset(n, 0, sizeof *n);
    (void)bw_plat_list_dir(dir, keep_name, n);
    if (n->count > 1u) {
        qsort(n->at, n->count, sizeof *n->at, by_name);
    }
}

static void free_names(Names *n)
{
    while (n->count != 0u) {
        free(n->at[--n->count]);
    }
    free(n->at);
    memset(n, 0, sizeof *n);
}

static int joined(char *out, size_t size, const char *a, const char *b)
{
    const int n = a[0] == '\0' ? snprintf(out, size, "%s", b) : b[0] == '\0' ? snprintf(out, size, "%s", a)
                : snprintf(out, size, "%s/%s", a, b);

    return n >= 0 && (size_t)n < size ? 0 : -1;
}

static int ends_in(const char *s, const char *end)
{
    const size_t n = strlen(s), e = strlen(end);

    return n > e && strcmp(s + n - e, end) == 0;
}

/* A member's file name as sdk/vfs_narc.c reads it: `12`, `0012.bin`, the
 * line files `70.msg` and `70.fr.msg` (*msg 1).  1, 0 for another name, -1
 * for a number no archive can hold. */
static int name_number(const char *name, u32 *number, int *msg)
{
    const char *p = name;
    u32 v = 0;

    if (*p < '0' || *p > '9') {
        return 0;
    }
    while (*p >= '0' && *p <= '9') {
        if (v < BW_NARC_MAX_MEMBERS) {
            v = v * 10u + (u32)(*p - '0');
        }
        p++;
    }
    *msg = strcmp(p, ".msg") == 0 || (strlen(p) == 7u && p[0] == '.' && strcmp(p + 3, ".msg") == 0);
    if (!*msg && (*p == '.' ? p[1] == '\0' || strchr(p + 1, '.') != NULL : *p != '\0')) {
        return 0;
    }
    *number = v;
    return v >= BW_NARC_MAX_MEMBERS ? -1 : 1;
}

/* How many members the archive at `path` has: -1 when it is no archive. */
static long archive_count(const char *path)
{
    unsigned char h[0x1A];
    FILE *f = fopen(path, "rb");
    size_t got;

    if (f == NULL) {
        return -1;
    }
    got = fread(h, 1, sizeof h, f);
    fclose(f);
    if (got != sizeof h || memcmp(h, "NARC", 4) != 0 || memcmp(h + 0x10, "BTAF", 4) != 0) {
        return -1;
    }
    return (long)(h[0x18] | (u32)h[0x19] << 8);
}

/* ------------------------------------------------------------------ */
/* The game's files in a mod                                           */
/* ------------------------------------------------------------------ */

/* One path of the game a mod has something for. */
typedef struct Entry {
    char path[160];             /* as the game names it: "a/0/1/6" */
    int  whole;                 /* a file in place of the game's, not a folder of members */
    u32  files;
    u32 *numbers;               /* the members' numbers, in order; the lines of text banks apart */
    u32  count, cap;
    u32 *banks;
    u32  bank_count, bank_cap;
    u32  borrowed;              /* members (1 for a file) from another game, beside `files` */
    u32  too_high;              /* names with a number no archive can hold */
} Entry;

typedef struct Part {
    Entry *at;
    u32 count, cap;
    u32 files;
} Part;

static void free_part(Part *p)
{
    u32 i;

    for (i = 0; i < p->count; i++) {
        free(p->at[i].numbers);
        free(p->at[i].banks);
    }
    free(p->at);
    memset(p, 0, sizeof *p);
}

static int by_number(const void *a, const void *b)
{
    const u32 x = *(const u32 *)a, y = *(const u32 *)b;

    return x < y ? -1 : x > y;
}

static void add_number(u32 **list, u32 *count, u32 *cap, u32 v)
{
    if (*count == *cap) {
        const u32 more = *cap == 0u ? 16u : *cap * 2u;
        u32 *grown = (u32 *)realloc(*list, more * sizeof *grown);

        if (grown == NULL) {
            return;
        }
        *list = grown;
        *cap = more;
    }
    (*list)[(*count)++] = v;
}

static Entry *add_entry(Part *p, const char *path)
{
    Entry *e;

    if (strlen(path) >= sizeof e->path) {
        return NULL;
    }
    if (p->count == p->cap) {
        const u32 cap = p->cap == 0u ? 16u : p->cap * 2u;
        Entry *grown = (Entry *)realloc(p->at, cap * sizeof *grown);

        if (grown == NULL) {
            return NULL;
        }
        p->at = grown;
        p->cap = cap;
    }
    e = &p->at[p->count++];
    memset(e, 0, sizeof *e);
    strcpy(e->path, path);
    return e;
}

/* The game's archives lie at a/<n>/<n>/<n>: how many parts a path has. */
static u32 depth_of(const char *path)
{
    u32 n = 1;

    for (; *path != '\0'; path++) {
        n += *path == '/';
    }
    return n;
}

static void walk(Part *p, const char *base, const char *rel)
{
    char dir[1400], path[1600], child[400];
    const int holder = rel[0] == 'a' && (rel[1] == '/' || rel[1] == '\0') && depth_of(rel) < 4u;
    Entry *e = NULL;
    Names names;
    u32 i;

    if (joined(dir, sizeof dir, base, rel) != 0) {
        return;
    }
    list_names(dir, &names);
    if (!holder && names.count != 0u) {
        e = add_entry(p, rel);
    }
    for (i = 0; i < names.count; i++) {
        u32 number = 0;
        int msg = 0, is;
        const int kind = joined(path, sizeof path, dir, names.at[i]) == 0 ? bw_plat_path_kind(path) : BW_PATH_NONE;

        if (holder) {
            if (joined(child, sizeof child, rel, names.at[i]) != 0) {
                continue;
            }
            if (kind == BW_PATH_DIR) {
                walk(p, base, child);
            } else if (kind == BW_PATH_FILE) {
                Entry *w = add_entry(p, child);

                if (w != NULL) {
                    w->whole = 1;
                    w->files = 1;
                    p->files++;
                }
            }
            continue;
        }
        if (e == NULL || kind != BW_PATH_FILE) {
            continue;
        }
        is = name_number(names.at[i], &number, &msg);
        if (is == 0 && !ends_in(rel, ".sdat")) {
            continue;                   /* (a readme, a hidden file: the game does not see it) */
        }
        e->files++;
        p->files++;
        if (is < 0) {
            e->too_high++;
        } else if (is > 0 && msg) {
            add_number(&e->banks, &e->bank_count, &e->bank_cap, number);
        } else if (is > 0) {
            add_number(&e->numbers, &e->count, &e->cap, number);
        }
    }
    if (e != NULL) {
        if (e->count > 1u) {
            qsort(e->numbers, e->count, sizeof *e->numbers, by_number);
        }
        if (e->bank_count > 1u) {
            qsort(e->banks, e->bank_count, sizeof *e->banks, by_number);
        }
        if (e->files == 0u) {
            free(e->numbers);
            free(e->banks);
            p->count--;                 /* (nothing in it for the game; nothing was added after it) */
        }
    }
    free_names(&names);
}

/* The game's files in the folder `base` of a mod: the folder `a`, and the
 * files the game has beside it. */
static void read_part(Part *p, const char *base)
{
    Names names;
    u32 i;

    memset(p, 0, sizeof *p);
    list_names(base, &names);
    for (i = 0; i < names.count; i++) {
        const char *n = names.at[i];
        char path[1600];
        int kind;

        if (strcmp(n, "a") != 0 && strcmp(n, "dwc") != 0 && strcmp(n, "dl_rom") != 0 && !ends_in(n, ".sdat")
            && !ends_in(n, ".narc")) {
            continue;
        }
        if (joined(path, sizeof path, base, n) != 0) {
            continue;
        }
        kind = bw_plat_path_kind(path);
        if (kind == BW_PATH_DIR) {
            walk(p, base, n);
        } else if (kind == BW_PATH_FILE && strcmp(n, "a") != 0) {
            Entry *w = add_entry(p, n);

            if (w != NULL) {
                w->whole = 1;
                w->files = 1;
                p->files++;
            }
        }
    }
    free_names(&names);
}

static const Entry *entry_of(const Part *p, const char *path)
{
    u32 i;

    for (i = 0; i < p->count; i++) {
        if (strcmp(p->at[i].path, path) == 0) {
            return &p->at[i];
        }
    }
    return NULL;
}

/* Where Black 2 and White 2 have what Black and White have at `path`; 0 when
 * that is not known. */
static int path_in_bw2(const char *path, char *out, size_t size)
{
    u32 i;
    int n;

    if (strcmp(path, "wb_sound_data.sdat") == 0) {
        snprintf(out, size, "swan_sound_data.sdat");
        return 1;
    }
    snprintf(out, size, "%s", path);
    if (strlen(path) != 7u || path[0] != 'a' || path[1] != '/' || path[3] != '/' || path[5] != '/') {
        return path[0] != 'a';          /* (skb.narc and the like have one name) */
    }
    n = (path[2] - '0') * 100 + (path[4] - '0') * 10 + (path[6] - '0');
    for (i = 0; i < COUNT(k_shifts); i++) {
        if (n >= k_shifts[i].first && n <= k_shifts[i].last) {
            n += k_shifts[i].shift;
            snprintf(out, size, "a/%d/%d/%d", n / 100 % 10, n / 10 % 10, n % 10);
            return 1;
        }
    }
    return 0;
}

static const Numbered *numbered_of(const char *path, int bw2)
{
    u32 i;

    for (i = 0; i < COUNT(k_numbered); i++) {
        if (strcmp(path, k_numbered[i].path[bw2]) == 0) {
            return &k_numbered[i];
        }
    }
    return NULL;
}

/* The number of the species, item or move member `n` belongs to. */
static u32 owner_of(const Numbered *a, int bw2, u32 n)
{
    return n < a->from[bw2] ? 0u : (n - a->from[bw2]) / a->each;
}

/* The members of one archive against the game's own. */
static void check_members(BwModCheck *c, const Entry *e, const char *shown, int bw2, long have, const u32 *list, u32 count,
                          int banks)
{
    const Numbered *a = banks ? NULL : numbered_of(e->path, bw2);
    const char *game = bw_mod_check_game(c->game);
    u32 i, next = (u32)have, n = 0, first = 0;

    for (i = 0; i < count && list[i] < (u32)have; i++) {
    }
    if (i == count) {
        return;
    }
    if (a != NULL) {
        /* past the archive's end and still a number of the game's: an Egg, a
         * form, a slot it keeps */
        const u32 free_from = k_first_free[a->by][bw2];

        for (; i < count; i++) {
            const u32 owner = owner_of(a, bw2, list[i]);

            if (owner < free_from) {
                first = n == 0u ? list[i] : first;
                n++;
            }
        }
        if (n != 0u) {
            SAY(add_line(c, BW_MOD_CHECK_NUMBER_TAKEN, 0, 0, shown, (long)first, n),
                "Member %u is of %s %u, a number %s keeps for itself. The first one free for a mod is %u.",
                (unsigned)first, k_what[a->by], (unsigned)owner_of(a, bw2, first), game, (unsigned)free_from);
        }
        return;
    }
    for (; i < count; i++) {
        if (list[i] == next) {
            next++;
        } else if (list[i] > next) {
            first = n == 0u ? list[i] : first;
            n++;
        }
    }
    if (n != 0u) {
        SAY(add_line(c, BW_MOD_CHECK_GAP, 0, 0, shown, (long)first, n),
            "%s %u is far past the end: %s has %ld here, and the ones between are empty.", banks ? "Text bank" : "Member",
            (unsigned)first, game, have);
    }
}

static void check_entry(BwModCheck *c, const Entry *e, const char *prefix, int bw2, const char *data)
{
    char shown[192], path[1600];
    const char *game = bw_mod_check_game(c->game);
    long have;
    u32 i, twice = 0, which = 0;

    if (joined(shown, sizeof shown, prefix, e->path) != 0) {
        return;
    }
    if (e->too_high != 0u) {
        SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 0, BW_MOD_PART_FILES, shown, -1, e->too_high),
            "A member number is above %u, the most an archive can hold. The archive does not open.",
            (unsigned)BW_NARC_MAX_MEMBERS - 1u);
    }
    for (i = 1; i < e->count; i++) {
        if (e->numbers[i] == e->numbers[i - 1u]) {
            which = twice == 0u ? e->numbers[i] : which;
            twice++;
        }
    }
    if (twice != 0u) {
        SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 0, BW_MOD_PART_FILES, shown, (long)which, twice),
            "Two files are member %u. The archive does not open.", (unsigned)which);
    }
    if (data == NULL || joined(path, sizeof path, data, e->path) != 0) {
        add_read(c, shown, e->files);
        return;
    }
    if (bw_plat_path_kind(path) != BW_PATH_FILE) {
        const int note = e->whole;      /* (a mod's code may open a file of its own) */

        SAY(add_line(c, BW_MOD_CHECK_NO_ARCHIVE, note, BW_MOD_PART_FILES, shown, -1, e->files), "%s has no file %s%s.", game,
            e->path,
            note ? ", only the mod's own code can read it" : ", nothing reads this");
        return;
    }
    add_read(c, shown, e->files);
    have = archive_count(path);
    if (e->whole || ends_in(e->path, ".sdat")) {
        return;                         /* (check_whole; sdk/vfs_sdat.c reads its own list) */
    }
    if (have < 0) {
        SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 0, BW_MOD_PART_FILES, shown, -1, e->files),
            "%s's %s is one file without members, so a folder of members cannot go over it.", game, e->path);
        return;
    }
    check_members(c, e, shown, bw2, have, e->numbers, e->count, 0);
    check_members(c, e, shown, bw2, have, e->banks, e->bank_count, 1);
}

/* A whole file in place of an archive of the game's has to be an archive. */
static void check_whole(BwModCheck *c, const Entry *e, const char *root, const char *prefix, const char *data)
{
    char shown[192], own[1600], path[1600], dir[1400];

    if (!e->whole || data == NULL || joined(shown, sizeof shown, prefix, e->path) != 0
        || joined(dir, sizeof dir, root, prefix) != 0 || joined(own, sizeof own, dir, e->path) != 0
        || joined(path, sizeof path, data, e->path) != 0) {
        return;
    }
    if (archive_count(path) >= 0 && archive_count(own) < 0) {
        SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 0, BW_MOD_PART_FILES, shown, -1, 1),
            "This is no archive, and %s's %s is one.", bw_mod_check_game(c->game), e->path);
    }
}

/* New numbers of the mod's part for Black and White that its part for Black 2
 * and White 2 uses as well, where the game has something of its own. */
static void check_shared_numbers(BwModCheck *c, const Part *root, const Part *own, const char *prefix)
{
    u32 k, i, j;

    for (k = 0; k < COUNT(k_numbered); k++) {
        const Numbered *a = &k_numbered[k];
        const Entry *b = entry_of(root, a->path[0]), *b2 = entry_of(own, a->path[1]);
        const u32 from = k_first_free[a->by][0], to = k_first_free[a->by][1];
        u32 n = 0, first = 0, first_owner = 0;
        char shown[192];

        if (b == NULL || b2 == NULL || joined(shown, sizeof shown, prefix, a->path[1]) != 0) {
            continue;
        }
        for (i = 0; i < b2->count; i++) {
            const u32 owner = owner_of(a, 1, b2->numbers[i]);

            if (owner < from || owner >= to) {
                continue;
            }
            for (j = 0; j < b->count && owner_of(a, 0, b->numbers[j]) != owner; j++) {
            }
            if (j < b->count) {
                first = n == 0u ? b2->numbers[i] : first;
                first_owner = n == 0u ? owner : first_owner;
                n++;
            }
        }
        if (n != 0u) {
            SAY(add_line(c, BW_MOD_CHECK_NUMBER_TAKEN, 0, 0, shown, (long)first, n),
                "%s %u is new in the mod's part for Black and White, and %s has one of its own with this number. "
                "The first one free there is %u.",
                a->by == BY_ITEM ? "Item" : a->by == BY_MOVE ? "Move" : "Species or form", (unsigned)first_owner,
                bw_mod_check_game(c->game), (unsigned)to);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Tables                                                              */
/* ------------------------------------------------------------------ */

/* The numbers the rows of a table file begin with, and their lines. */
static u32 table_rows(const char *path, u32 **rows)
{
    char line[1024];
    u32 count = 0, cap = 0;
    FILE *f = fopen(path, "rb");

    *rows = NULL;
    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        const char *p = line;

        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p >= '0' && *p <= '9') {
            add_number(rows, &count, &cap, (u32)strtoul(p, NULL, 10));
        }
    }
    fclose(f);
    return count;
}

static u32 table_index(const char *name)
{
    u32 i;

    for (i = 0; i < COUNT(k_tables) && strcmp(k_tables[i].name, name) != 0; i++) {
    }
    return i;
}

static void check_table_rows(BwModCheck *c, const char *root_file, const char *own_file, const char *shown, int by)
{
    const u32 from = k_first_free[by][0], to = k_first_free[by][1];
    u32 *a, *b;
    u32 na = table_rows(root_file, &a), nb = table_rows(own_file, &b), i, j, n = 0, first = 0;

    for (i = 0; i < nb; i++) {
        if (b[i] < from || b[i] >= to) {
            continue;
        }
        for (j = 0; j < na && a[j] != b[i]; j++) {
        }
        if (j < na) {
            first = n == 0u ? b[i] : first;
            n++;
        }
    }
    free(a);
    free(b);
    if (n != 0u) {
        SAY(add_line(c, BW_MOD_CHECK_NUMBER_TAKEN, 0, BW_MOD_PART_TABLES, shown, (long)first, n),
            "Row %u is of a new %s in the mod's part for Black and White, and %s has one of its own with this number. "
            "The first one free there is %u.", (unsigned)first, k_what[by], bw_mod_check_game(c->game), (unsigned)to);
    }
}

/* The lines of followers.txt or footprints.txt eidos leaves out. */
static void check_followers(BwModCheck *c, const char *root, const char *file, const char *shown, int prints)
{
    FILE *f = fopen(file, "rb");
    char line[512], why[200];
    long n;

    for (n = 1; f != NULL && fgets(line, sizeof line, f) != NULL; n++) {
        const int rc = prints ? bw_prints_check_line(line, why, sizeof why) : bw_follow_check_line(line, root, why, sizeof why);

        if (rc < 0) {
            SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 0, 0, shown, n, 1), "Line %ld is left out: %s.", n, why);
        } else if (rc == 2) {
            SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 1, 0, shown, n, 1), "Line %ld: %s.", n, why);
        }
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* The table files of the folder the game reads (`prefix` in the mod). */
static void check_tables(BwModCheck *c, const char *root, const char *prefix, int bw2, int from_root_too)
{
    char dir[1400], sub[256], shown[256], file[1600], other[1600];
    Names names;
    u32 i;

    if (joined(sub, sizeof sub, prefix, TABLES_DIR) != 0 || joined(dir, sizeof dir, root, sub) != 0) {
        return;
    }
    list_names(dir, &names);
    for (i = 0; i < names.count; i++) {
        const u32 t = table_index(names.at[i]);

        if (joined(file, sizeof file, dir, names.at[i]) != 0 || bw_plat_path_kind(file) != BW_PATH_FILE
            || joined(shown, sizeof shown, sub, names.at[i]) != 0) {
            continue;
        }
        if (t == COUNT(k_tables)) {
            SAY(add_line(c, BW_MOD_CHECK_UNKNOWN_TABLE, 1, 0, shown, -1, 1),
                "eidos has no table of this name, only the mod's own rules and code can read it.");
            continue;
        }
        if (bw2 && !k_tables[t].bw2) {
            SAY(add_line(c, BW_MOD_CHECK_NOT_SUPPORTED, 0, BW_MOD_PART_TABLES, shown, -1, 1),
                "This table is not read in %s yet.", bw_mod_check_game(c->game));
            continue;
        }
        add_read(c, shown, 1);
        if (strcmp(names.at[i], "followers.txt") == 0 || strcmp(names.at[i], "footprints.txt") == 0) {
            check_followers(c, root, file, shown, names.at[i][2] == 'o');
        }
        if (from_root_too && k_tables[t].by != BY_NOTHING
            && snprintf(other, sizeof other, "%s/" TABLES_DIR "/%s", root, names.at[i]) < (int)sizeof other) {
            check_table_rows(c, other, file, shown, k_tables[t].by);
        }
    }
    free_names(&names);
}

/* The tables at the root that Black 2 and White 2 do not take from there: a
 * note (*note 1) for a mod with a part of its own for them.  How many have one
 * of their own in games/bw2. */
static u32 check_root_tables(BwModCheck *c, const char *root, int note)
{
    char dir[1400], file[1600];
    Names names;
    u32 i, both = 0;

    if (joined(dir, sizeof dir, root, TABLES_DIR) != 0) {
        return 0;
    }
    list_names(dir, &names);
    for (i = 0; i < names.count; i++) {
        char shown[256];

        if (table_index(names.at[i]) == COUNT(k_tables)
            || snprintf(file, sizeof file, "%s/" BW_MOD_GAMES_BW2 "/" TABLES_DIR "/%s", root, names.at[i])
               >= (int)sizeof file) {
            continue;
        }
        if (bw_plat_path_kind(file) == BW_PATH_FILE) {
            both++;
            continue;
        }
        if (joined(shown, sizeof shown, TABLES_DIR, names.at[i]) == 0) {
            SAY(add_line(c, BW_MOD_CHECK_COUNTERPART, note, BW_MOD_PART_TABLES, shown, -1, 1),
                "This table is for Black and White. %s reads " BW_MOD_GAMES_BW2 "/%s, which the mod does not have.",
                bw_mod_check_game(c->game), shown);
        }
    }
    free_names(&names);
    return both;
}

/* ------------------------------------------------------------------ */
/* The manifest's parts                                                */
/* ------------------------------------------------------------------ */

/* A file of the mod's own that its manifest names: in games/bw2 first for
 * Black 2 and White 2, then at the root (sdk/vfs.c, bw_mod_own_path). */
static int check_named(BwModCheck *c, const char *root, const char *file, int bw2, u32 part, const char *what,
                       char *found, size_t found_size)
{
    char path[1600], shown[256];
    int there = 0;

    snprintf(shown, sizeof shown, "%s", file);
    if (bw2 && snprintf(path, sizeof path, "%s/" BW_MOD_GAMES_BW2 "/%s", root, file) < (int)sizeof path
        && bw_plat_path_kind(path) == BW_PATH_FILE) {
        there = 1;
        snprintf(shown, sizeof shown, BW_MOD_GAMES_BW2 "/%s", file);
    }
    if (!there && joined(path, sizeof path, root, file) == 0) {
        there = bw_plat_path_kind(path) == BW_PATH_FILE;
    }
    if (!there) {
        SAY(add_line(c, BW_MOD_CHECK_MISSING_FILE, 0, part, shown, -1, 1), "The manifest names this %s, and it is not there.",
            what);
        return 0;
    }
    add_read(c, shown, 1);
    if (found != NULL) {
        snprintf(found, found_size, "%s", shown);
    }
    return 1;
}

/* The one part of what a mod's code can call that does not run in all four
 * games: the game's memory by the DS's addresses, which are not the same in
 * the two pairs (docs/bw2.md, "The mods' code"). */
static const char *const k_raw_import[] = { "rd8", "rd16", "rd32", "wr8", "wr16", "wr32", "read", "write" };

/* A number of a wasm file (LEB128); 0 past the end. */
static u32 wasm_number(const u8 **p, const u8 *end)
{
    u32 v = 0, shift = 0;

    while (*p < end) {
        const u8 b = *(*p)++;

        if (shift < 32u) {
            v |= (u32)(b & 0x7Fu) << shift;
        }
        shift += 7u;
        if ((b & 0x80u) == 0u) {
            return v;
        }
    }
    return 0;
}

/* A name: its bytes in `out`, cut to fit. */
static void wasm_name(const u8 **p, const u8 *end, char *out, size_t size)
{
    const u32 n = wasm_number(p, end);
    const u32 room = (u32)(end - *p), take = n < room ? n : room;
    const u32 keep = take < size - 1u ? take : (u32)(size - 1u);

    memcpy(out, *p, keep);
    out[keep] = '\0';
    *p += take;
}

/* The line for a code file that reaches the game's memory by Black's
 * addresses.  The wasm runtime itself reads and refuses a broken file when the
 * mod loads. */
static void check_imports(BwModCheck *c, const char *shown, const u8 *file, size_t size)
{
    const u8 *p = file + 8, *end = file + size;

    while (p < end) {
        const u8 id = *p++;
        const u32 bytes = wasm_number(&p, end);
        const u8 *stop = bytes < (u32)(end - p) ? p + bytes : end;
        u32 n;

        if (id != 2u) {         /* (the import section) */
            p = stop;
            continue;
        }
        for (n = wasm_number(&p, stop); n > 0u && p < stop; n--) {
            char module[16], name[48];
            u8 kind;
            u32 i;

            wasm_name(&p, stop, module, sizeof module);
            wasm_name(&p, stop, name, sizeof name);
            kind = p < stop ? *p++ : 0u;
            if (kind != 0u) {
                return;         /* (only functions: the loader refuses the rest) */
            }
            (void)wasm_number(&p, stop);
            for (i = 0; i < COUNT(k_raw_import); i++) {
                if (strcmp(name, k_raw_import[i]) == 0) {
                    SAY(add_line(c, BW_MOD_CHECK_NOT_SUPPORTED, 0, BW_MOD_PART_CODE, shown, -1, 1),
                        "The code reads or writes the game's memory by address (%s), and %s has other addresses. "
                        "A code file of its own goes to " BW_MOD_GAMES_BW2 ".", name, bw_mod_check_game(c->game));
                    return;
                }
            }
        }
        return;
    }
}

/* A mod's code in Black 2 or White 2: a wasm module that calls nothing they
 * do not have. */
static void check_code(BwModCheck *c, const char *root, const char *shown, int games)
{
    char path[1600];
    u8 *file = NULL;
    long size = -1;
    FILE *f = joined(path, sizeof path, root, shown) == 0 ? fopen(path, "rb") : NULL;

    if (f == NULL) {
        return;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0
        && (file = (u8 *)malloc((size_t)size + 1u)) != NULL) {
        size = (long)fread(file, 1, (size_t)size, f);
    }
    fclose(f);
    if (file == NULL) {
        return;
    }
    if (size < 8 || memcmp(file, "\0asm", 4) != 0) {
        SAY(add_line(c, BW_MOD_CHECK_NOT_SUPPORTED, 0, BW_MOD_PART_CODE, shown, -1, 1),
            "%s runs code built for wasm only, and this is another kind of file.", bw_mod_check_game(c->game));
    } else if (strncmp(shown, BW_MOD_GAMES_BW2 "/", sizeof BW_MOD_GAMES_BW2) != 0
               && (games == 0 || (games & ~(BW_MOD_GAME_BLACK2 | BW_MOD_GAME_WHITE2)) != 0)) {
        check_imports(c, shown, file, (size_t)size);
    }
    free(file);
}

/* The events of parts of the program that Black 2 and White 2 do not have yet
 * (docs/bw2.md, "The mods' events"): a rule on one would never run. */
static const struct { const char *event, *waits; } k_no_event[] = {
    { "battle.link", "link battles" },
    { "trade.link", "link trades" },
};

/* sdk/mod_rule/rules.c (weak: a test of the check alone links without it) */
extern int bw_mod_rule_check(const char *path, const char *base, const char *event_name, const char *ns, char *why,
                             size_t why_size, int *line) __attribute__((weak));
extern void bw_mod_table_checked(const char *const *names, u32 count) __attribute__((weak));     /* sdk/mod_table.h */

/* A rule: its file, its event, its lines. */
static void check_rule(BwModCheck *c, const char *root, const char *event, const char *file, const char *ns, int bw2)
{
    char shown[256], path[1600], why[400];
    int line;
    u32 i;

    if (!check_named(c, root, file, bw2, BW_MOD_PART_RULES, "rule", shown, sizeof shown)) {
        return;
    }
    for (i = 0; bw2 && event != NULL && i < COUNT(k_no_event); i++) {
        if (strcmp(event, k_no_event[i].event) == 0) {
            SAY(add_line(c, BW_MOD_CHECK_NOT_SUPPORTED, 0, BW_MOD_PART_RULES, shown, -1, 1),
                "The event %s does not come in %s yet: it needs %s.", event, bw_mod_check_game(c->game),
                k_no_event[i].waits);
            return;
        }
    }
    if (bw_mod_rule_check != NULL && joined(path, sizeof path, root, shown) == 0
        && bw_mod_rule_check(path, root, event, ns, why, sizeof why, &line) != 0) {
        BwModCheckLine *l = add_line(c, BW_MOD_CHECK_UNREADABLE, 0, BW_MOD_PART_RULES, shown, -1, 1);

        if (line > 0) {
            SAY(l, "The rule does not run. Line %d: %s.", line, why);
        } else {
            SAY(l, "The rule does not run: %s.", why);
        }
    }
}

static void check_manifest(BwModCheck *c, const char *root, const BwModManifest *m, int bw2)
{
    const int code = m->code != NULL && m->code[0] != '\0';
    u32 i;

    if ((m->has_api && (m->api < BW_MOD_API_MIN || m->api > BW_MOD_API_VERSION)) || (code && !m->has_api)) {
        BwModCheckLine *l = add_line(c, BW_MOD_CHECK_WRONG_API, 0, BW_MOD_PART_CODE, MANIFEST_FILE, m->has_api ? m->api : -1, 1);

        if (m->has_api) {
            SAY(l, "`api = %d` is not one this eidos has (%d to %d). The mod's code and rules do not run.", m->api,
                BW_MOD_API_MIN, BW_MOD_API_VERSION);
        } else {
            SAY(l, "The mod has code and no `api` line. The code does not run.");
        }
    }
    if (m->settings != NULL && m->settings[0] != '\0') {
        check_named(c, root, m->settings, bw2, 0, "settings file", NULL, 0);
    }
    if (m->rule_count != 0u) {
        /* (a rule may read the mod's tables, which a look does not load: their names will do) */
        const char **names = m->table_count != 0u ? (const char **)malloc(m->table_count * sizeof *names) : NULL;

        for (i = 0; names != NULL && i < m->table_count; i++) {
            names[i] = m->tables[i].event;
        }
        if (names != NULL && bw_mod_table_checked != NULL) {
            bw_mod_table_checked(names, m->table_count);
        }
        for (i = 0; i < m->rule_count; i++) {
            check_rule(c, root, m->rules[i].event, m->rules[i].path, m->state, bw2);
        }
        if (bw_mod_table_checked != NULL) {
            bw_mod_table_checked(NULL, 0u);
        }
        free((void *)names);
    }
    for (i = 0; i < m->table_count; i++) {
        check_named(c, root, m->tables[i].path, bw2, BW_MOD_PART_TABLES, "table", NULL, 0);
    }
    if (code) {
        char shown[256];

        if (check_named(c, root, m->code, bw2, BW_MOD_PART_CODE, "code file", shown, sizeof shown) && bw2) {
            check_code(c, root, shown, bw_mod_games_at(root));
        }
    }
    if (m->ui_text != NULL && m->ui_text[0] != '\0') {
        check_named(c, root, m->ui_text, bw2, BW_MOD_PART_WORDS, "text file", NULL, 0);
    }
    if (bw2 && m->override_count != 0u) {
        SAY(add_line(c, BW_MOD_CHECK_NOT_SUPPORTED, 0, BW_MOD_PART_CODE, MANIFEST_FILE, -1, m->override_count),
            "An `override` line names an address of Black. %s does not take it.", bw_mod_check_game(c->game));
    }
}

/* ------------------------------------------------------------------ */
/* One game                                                            */
/* ------------------------------------------------------------------ */

static void refuse(BwModCheck *c, BwModCheckCode why, const char *text)
{
    c->loads = 0;
    c->compared = c->compared && why == BW_MOD_CHECK_IN_PART;       /* (the others are said before a look at the files) */
    c->why = why;
    snprintf(c->reason, sizeof c->reason, "%s", text);
}

static void games_of(int games, char *out, size_t size)
{
    size_t at = 0;
    u32 i;

    out[0] = '\0';
    for (i = 0; i < 4u; i++) {
        if ((games & k_games[i].bit) != 0 && at < size) {
            at += (size_t)snprintf(out + at, size - at, "%s%s",
                                   at == 0u ? "" : (games & ~(k_games[i].bit * 2 - 1)) == 0 ? " and " : ", ", k_games[i].name);
        }
    }
}

/* The parts by name: "rules, tables". */
static void parts_of(u32 parts, char *out, size_t size)
{
    static const struct { u32 bit; const char *name; } k_parts[] = {
        { BW_MOD_PART_RULES, "rules" }, { BW_MOD_PART_TABLES, "tables" }, { BW_MOD_PART_CODE, "code" },
        { BW_MOD_PART_WORDS, "text" }, { BW_MOD_PART_FILES, "game files" },
    };
    size_t at = 0;
    u32 i;

    out[0] = '\0';
    for (i = 0; i < COUNT(k_parts); i++) {
        if ((parts & k_parts[i].bit) != 0u && at < size) {
            at += (size_t)snprintf(out + at, size - at, "%s%s", at == 0u ? "" : ", ", k_parts[i].name);
        }
    }
}

/* The archives and files the mod takes from another game (sdk/vfs_borrow.h):
 * read like its own, and as good as its own for the other pair's. */
typedef struct Borrowed {
    BwModCheck *c;
    Part *part;
    const char *prefix;
} Borrowed;

static void borrow_wrong(void *ctx, u32 line, const char *what)
{
    Borrowed *b = (Borrowed *)ctx;
    char shown[192];

    if (joined(shown, sizeof shown, b->prefix, BW_BORROW_FILE) == 0) {
        SAY(add_line(b->c, BW_MOD_CHECK_BORROW_LINE, 0, BW_MOD_PART_FILES, shown, (long)line, 1),
            "Line %u %s. It is left out.", (unsigned)line, what);
    }
}

static void borrow_right(void *ctx, const char *rel, u32 members)
{
    Borrowed *b = (Borrowed *)ctx;
    Entry *e = (Entry *)entry_of(b->part, rel);

    if (e == NULL) {
        e = add_entry(b->part, rel);
    }
    if (e != NULL) {
        e->borrowed += members;
    }
}

void bw_mod_check_run(BwModCheck *c, const char *root, int game, const char *data)
{
    const int bw2 = (game & BW_MOD_GAME_BW2) != 0;
    char dir[1400], text[200], names[64], need[16] = "";
    BwModManifest *m;
    Part at_root, own;
    int games, folder, use_own;
    u32 i;

    memset(c, 0, sizeof *c);
    c->game = game;
    c->loads = 1;
    c->compared = data != NULL && data[0] != '\0';
    data = c->compared ? data : NULL;
    if (bw_plat_path_kind(root) != BW_PATH_DIR) {
        refuse(c, BW_MOD_CHECK_UNREADABLE, "The mod's folder is not there.");
        return;
    }
    games = bw_mod_games_at(root);
    c->named = (games & game) != 0;
    folder = snprintf(dir, sizeof dir, "%s/" BW_MOD_GAMES_BW2, root) < (int)sizeof dir
             && bw_plat_path_kind(dir) == BW_PATH_DIR;
    if (games == 0) {
        refuse(c, BW_MOD_CHECK_UNKNOWN_GAME, "Its manifest names no game this eidos knows (black, white, black2, white2).");
        return;
    }
    games = bw_mod_games_in(root, games, game);
    if ((games & game) == 0) {
        games_of(games, names, sizeof names);
        snprintf(text, sizeof text, "It is made for Pokemon %s.", names);
        refuse(c, BW_MOD_CHECK_OTHER_GAME, text);
        if (bw2 && folder && (games & BW_MOD_GAME_BW2) == 0) {
            SAY(add_line(c, BW_MOD_CHECK_GAMES_LINE, 0, 0, BW_MOD_GAMES_BW2, -1, 1),
                "The mod has files for %s, and its manifest does not name the game. The line is "
                "`games = black white black2 white2`.", bw_mod_check_game(game));
        }
        return;
    }
    if (bw_mod_needs_eidos_at(root, need, sizeof need)) {
        snprintf(text, sizeof text, "It needs eidos %s or later, this is %s.", need, bw_mod_eidos_version());
        refuse(c, BW_MOD_CHECK_NEEDS_EIDOS, text);
        return;
    }
    i = (u32)bw_borrow_missing_for(root, game);
    if (i != 0u) {
        const char *first = bw_mod_check_game((int)(i & (0u - i))), *second = bw_mod_check_game((int)(i & (i - 1u)));

        snprintf(text, sizeof text, "It uses files of Pokemon %s%s%s, and there is no data of that game.", first,
                 second[0] != '\0' ? " or " : "", second);
        refuse(c, BW_MOD_CHECK_NEEDS_ROM, text);
        return;
    }
    m = (BwModManifest *)bw_mod_manifest_new(NULL);
    if (m != NULL) {
        if (bw_mod_manifest_parse_dir(m, root, NULL) != 0) {
            SAY(add_line(c, BW_MOD_CHECK_UNREADABLE, 0, 0, MANIFEST_FILE, -1, 1), "The manifest could not be read.");
        }
        check_manifest(c, root, m, bw2);
        /* (a record that goes takes the hook switches of its name along,
         * and the mod itself may be running under that name) */
        free(m->name);
        m->name = NULL;
        bw_mod_manifest_delete(m);
    }
    use_own = bw2 && bw_mod_reads_own(root, games);
    read_part(&at_root, root);
    memset(&own, 0, sizeof own);
    if (folder) {
        read_part(&own, dir);
    }
    {
        Part *p = use_own ? &own : &at_root;
        const char *prefix = use_own ? BW_MOD_GAMES_BW2 : "";
        Borrowed b;

        b.c = c;
        b.part = p;
        b.prefix = prefix;
        if (data != NULL) {
            (void)bw_borrow_check(root, prefix, game, data, borrow_wrong, borrow_right, &b);
        }
        for (i = 0; i < p->count; i++) {
            if (p->at[i].borrowed != 0u) {
                char shown[192];

                snprintf(shown, sizeof shown, "%.150s (borrowed)", p->at[i].path);
                add_read(c, shown, p->at[i].borrowed);
            }
            if (p->at[i].files == 0u) {
                continue;
            }
            check_entry(c, &p->at[i], prefix, bw2, data);
            check_whole(c, &p->at[i], root, prefix, data);
        }
        check_tables(c, root, prefix, bw2, use_own);
    }
    if (use_own) {
        u32 left = check_root_tables(c, root, folder);

        for (i = 0; i < at_root.count; i++) {
            const Entry *e = &at_root.at[i];
            char there[160];
            const int known = path_in_bw2(e->path, there, sizeof there);

            if (entry_of(&own, there) != NULL) {
                left += e->files;
                continue;
            }
            SAY(add_line(c, BW_MOD_CHECK_COUNTERPART, folder, BW_MOD_PART_FILES, e->path, -1, e->files),
                "%s for Black and White. %s%s%s%s", e->files == 1u ? "This file is" : "These files are",
                known ? "" : "The mod has nothing for it in " BW_MOD_GAMES_BW2 ".", known ? bw_mod_check_game(game) : "",
                known ? "'s belongs at " BW_MOD_GAMES_BW2 "/" : "", known ? there : "");
        }
        if (left != 0u) {
            SAY(add_line(c, BW_MOD_CHECK_LEFT_OUT, 1, 0, "", -1, left),
                "The files for Black and White are not read here: the mod has its own for %s.", bw_mod_check_game(game));
        }
        check_shared_numbers(c, &at_root, &own, BW_MOD_GAMES_BW2);
    } else if (folder && own.files != 0u) {
        SAY(add_line(c, BW_MOD_CHECK_LEFT_OUT, 1, 0, BW_MOD_GAMES_BW2, -1, own.files),
            "The files for Black 2 and White 2 are not read here.");
    }
    free_part(&at_root);
    free_part(&own);
    drop_reads(c);
    if (c->parts != 0u) {
        parts_of(c->parts, names, sizeof names);
        snprintf(text, sizeof text, "Not all of it works in %s: %s.", bw_mod_check_game(game), names);
        refuse(c, BW_MOD_CHECK_IN_PART, text);
    }
}

/* ------------------------------------------------------------------ */
/* The log and the list of mods                                        */
/* ------------------------------------------------------------------ */

/* What the log says of one kind, with the files' count and names. */
static const char *say_of(BwModCheckCode code)
{
    switch (code) {
    case BW_MOD_CHECK_NO_ARCHIVE:   return "left out, this game has no such archive";
    case BW_MOD_CHECK_GAP:          return "far past the end of this game's archive, the numbers between are empty";
    case BW_MOD_CHECK_NUMBER_TAKEN: return "with a number this game uses itself";
    case BW_MOD_CHECK_UNREADABLE:   return "not readable";
    default:                        return NULL;        /* (the loader says it) */
    }
}

void bw_mod_check_say(const char *root, const char *label)
{
    BwModCheck c;
    int code;

    bw_mod_check_run(&c, root, bw_mod_game_loaded(), bw_data_root());
    for (code = 0; code < BW_MOD_CHECK_CODES; code++) {
        const char *say = say_of((BwModCheckCode)code);
        char list[400];
        size_t at = 0;
        u32 i, files = 0, paths = 0;

        list[0] = '\0';
        for (i = 0; say != NULL && i < c.line_count; i++) {
            const BwModCheckLine *l = &c.lines[i];

            if (l->note || l->code != (BwModCheckCode)code) {
                continue;
            }
            files += l->count;
            if (++paths <= 4u && at < sizeof list) {
                at += l->number >= 0 ? (size_t)snprintf(list + at, sizeof list - at, "%s%s number %ld", paths > 1u ? ", " : "",
                                                        l->path, l->number)
                                     : (size_t)snprintf(list + at, sizeof list - at, "%s%s", paths > 1u ? ", " : "", l->path);
            }
        }
        if (files != 0u) {
            fprintf(stderr, "eidos: mod %s: %u file%s %s: %s%s\n", label, (unsigned)files, files == 1u ? "" : "s", say, list,
                    paths > 4u ? " and others" : "");
        }
    }
    bw_mod_check_free(&c);
}

void bw_mod_check_say_not_loaded(const char *root, const char *label)
{
    BwModCheck c;
    u32 i;

    bw_mod_check_run(&c, root, bw_mod_game_loaded(), bw_data_root());
    if (!c.loads) {
        fprintf(stderr, "eidos: mod %s is on and not loaded: %s", label, c.reason);
        for (i = 0; i < c.line_count && c.why != BW_MOD_CHECK_IN_PART; i++) {
            fprintf(stderr, " %s", c.lines[i].text);
        }
        fprintf(stderr, "\n");
    }
    bw_mod_check_free(&c);
}

u32 bw_mod_check_parts(const char *root, char *reason, size_t size)
{
    const int game = bw_mod_game_loaded();
    BwModCheck c;
    u32 parts;

    if (size != 0u) {
        reason[0] = '\0';
    }
    if ((game & BW_MOD_GAME_BW2) == 0) {
        return 0;                       /* (Black and White load a mod without the part that does not work) */
    }
    bw_mod_check_run(&c, root, game, bw_data_root());
    parts = c.parts;
    if (parts != 0u && size != 0u) {
        snprintf(reason, size, "%s", c.reason);
    }
    bw_mod_check_free(&c);
    return parts;
}

/* ------------------------------------------------------------------ */
/* The command                                                         */
/* ------------------------------------------------------------------ */

int bw_mod_check_all(BwModCheckAll *all, const char *root, const char *const data[4])
{
    int bad = 0, loads = 0;
    u32 i;

    for (i = 0; i < 4u; i++) {
        bw_mod_check_run(&all->of[i], root, k_games[i].bit, data[i]);
        loads |= all->of[i].loads;
        bad |= bw_mod_check_problems(&all->of[i]) != 0u || (all->of[i].named && !all->of[i].loads);
    }
    return bad || !loads;
}

void bw_mod_check_all_free(BwModCheckAll *all)
{
    u32 i;

    for (i = 0; i < 4u; i++) {
        bw_mod_check_free(&all->of[i]);
    }
}

static void put_line(FILE *out, const BwModCheckLine *l)
{
    fprintf(out, "    %s%s", l->path, l->path[0] != '\0' ? " " : "");
    if (l->number >= 0) {
        fprintf(out, "(%ld) ", l->number);
    }
    fprintf(out, "[%s]\n        %s\n", bw_mod_check_code(l->code), l->text);
}

void bw_mod_check_text(const BwModCheckAll *all, const char *path, FILE *out)
{
    u32 g, i;

    fprintf(out, "%s, checked by eidos %s\n", path, bw_mod_eidos_version());
    for (g = 0; g < 4u; g++) {
        const BwModCheck *c = &all->of[g];
        const u32 bad = bw_mod_check_problems(c);

        fprintf(out, "\n%s: %s%s\n", bw_mod_check_game(c->game), c->loads ? "loads" : "not loaded. ",
                c->loads ? (bad != 0u ? ", with problems" : "") : c->reason);
        if ((c->loads || c->why == BW_MOD_CHECK_IN_PART) && !c->compared) {
            fprintf(out, "  This game's files are not here, so the mod was not compared with them.\n");
        }
        if (c->read_count != 0u) {
            fprintf(out, c->loads ? "  Read:\n" : "  Works:\n");
            for (i = 0; i < c->read_count; i++) {
                fprintf(out, "    %s", c->reads[i].path);
                if (c->reads[i].count != 1u) {
                    fprintf(out, " (%u files)", (unsigned)c->reads[i].count);
                }
                fprintf(out, "\n");
            }
        }
        if (bad != 0u) {
            fprintf(out, "  Problems:\n");
            for (i = 0; i < c->line_count; i++) {
                if (!c->lines[i].note) {
                    put_line(out, &c->lines[i]);
                }
            }
        }
        if (bad != c->line_count) {
            fprintf(out, "  To know:\n");
            for (i = 0; i < c->line_count; i++) {
                if (c->lines[i].note) {
                    put_line(out, &c->lines[i]);
                }
            }
        }
    }
}

/* A string in quotes. */
static void put_string(FILE *out, const char *s)
{
    fputc('"', out);
    for (; *s != '\0'; s++) {
        const unsigned char ch = (unsigned char)*s;

        if (ch == '"' || ch == '\\') {
            fprintf(out, "\\%c", ch);
        } else if (ch < 0x20u) {
            fprintf(out, "\\u%04x", ch);
        } else {
            fputc(ch, out);
        }
    }
    fputc('"', out);
}

static void put_lines(FILE *out, const BwModCheck *c, int note)
{
    u32 i, n = 0;

    for (i = 0; i < c->line_count; i++) {
        const BwModCheckLine *l = &c->lines[i];

        if (l->note != note) {
            continue;
        }
        fprintf(out, "%s\n        {\"file\": ", n++ == 0u ? "" : ",");
        put_string(out, l->path);
        if (l->number >= 0) {
            fprintf(out, ", \"number\": %ld", l->number);
        }
        fprintf(out, ", \"count\": %u, \"code\": \"%s\", \"text\": ", (unsigned)l->count, bw_mod_check_code(l->code));
        put_string(out, l->text);
        fprintf(out, "}");
    }
    fprintf(out, "%s]", n != 0u ? "\n      " : "");
}

void bw_mod_check_json(const BwModCheckAll *all, const char *path, FILE *out)
{
    u32 g, i;
    int bad = 0, loads = 0;

    for (g = 0; g < 4u; g++) {
        const BwModCheck *c = &all->of[g];

        loads |= c->loads;
        bad |= bw_mod_check_problems(c) != 0u || (c->named && !c->loads);
    }
    fprintf(out, "{\n  \"format\": %d,\n  \"eidos\": ", BW_MOD_CHECK_FORMAT);
    put_string(out, bw_mod_eidos_version());
    fprintf(out, ",\n  \"mod\": ");
    put_string(out, path);
    fprintf(out, ",\n  \"ok\": %s,\n  \"games\": [", bad || !loads ? "false" : "true");
    for (g = 0; g < 4u; g++) {
        const BwModCheck *c = &all->of[g];

        fprintf(out, "%s\n    {\n      \"game\": \"%s\",\n      \"loads\": %s,\n", g == 0u ? "" : ",",
                bw_mod_check_game_key(c->game), c->loads ? "true" : "false");
        if (!c->loads) {
            fprintf(out, "      \"reason\": {\"code\": \"%s\", \"text\": ", bw_mod_check_code(c->why));
            put_string(out, c->reason);
            fprintf(out, "},\n");
        }
        fprintf(out, "      \"compared\": %s,\n      \"read\": [", c->compared ? "true" : "false");
        for (i = 0; i < c->read_count; i++) {
            fprintf(out, "%s\n        {\"file\": ", i == 0u ? "" : ",");
            put_string(out, c->reads[i].path);
            fprintf(out, ", \"count\": %u}", (unsigned)c->reads[i].count);
        }
        fprintf(out, "%s],\n      \"problems\": [", c->read_count != 0u ? "\n      " : "");
        put_lines(out, c, 0);
        fprintf(out, ",\n      \"notes\": [");
        put_lines(out, c, 1);
        fprintf(out, "\n    }");
    }
    fprintf(out, "\n  ]\n}\n");
}
