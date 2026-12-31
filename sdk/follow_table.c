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
 * A mod's lines come first.  They name a picture (a PNG, which gets an object
 * code of its own, sdk/ow_sprites.h) or an object code: one of the game's, or
 * one of the mod's overworld.txt.  docs/game-tables.md has the format.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bw_limits.h"
#include "follow.h"
#include "game_numbers.h"
#include "ow_sprites.h"
#include "png.h"
#include "port.h"
#include "vfs.h"
#ifdef GAME_FOLLOWERS_ELSEWHERE
#include "../install/setup.h"
extern int bw_setup_find_game(BwGame game, char *out, size_t n) __attribute__((weak));     /* (tests link without it) */
#endif

#define ANY_FORM  0xFFFFu
#define NOBODY    0xFFFFu           /* a code: the species does not follow */

typedef struct Entry {
    u16 species, sex, form, code;
    u8  shiny;                      /* for a shiny one alone */
    u16 like;                       /* of a picture: the code it is made like */
    u32 mod, line;
    char *png;                      /* the picture, or NULL: a code */
} Entry;

typedef struct List {
    Entry *e;
    u32 n, cap;
} List;

static List g_mods, g_game;
static int g_on;
static u32 g_mod, g_line;           /* of the line that is read */

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 rd32(const u8 *p) { return rd16(p) | (rd16(p + 2) << 16); }

static Entry *add(List *l, u32 species, u32 sex, u32 form, u32 code)
{
    Entry *e;

    if (l->n == l->cap) {
        u32 cap = l->cap != 0 ? l->cap * 2u : 64u;

        e = (Entry *)realloc(l->e, cap * sizeof *e);
        if (e == NULL) {
            return NULL;
        }
        l->e = e;
        l->cap = cap;
    }
    e = &l->e[l->n++];
    memset(e, 0, sizeof *e);
    e->species = (u16)species;
    e->sex = (u16)sex;
    e->form = (u16)form;
    e->code = (u16)code;
    e->mod = g_mod;
    e->line = g_line;
    return e;
}

/* The last entry of each kind that fits: found[0] the form's for a shiny one,
 * [1] the form's, [2] form 0's for a shiny one, [3] form 0's.  A species that
 * is not to follow ends the search: 1, nothing before that line counts. */
static int find(const List *l, u32 species, u32 sex, u32 form, int shiny, u32 found[4])
{
    u32 i;

    memset(found, 0, 4 * sizeof found[0]);
    for (i = l->n; i > 0; i--) {
        const Entry *e = &l->e[i - 1u];
        u32 k;

        /* (one without a sex takes the picture of either) */
        if (e->species != species || e->code == 0 || (e->shiny && !shiny)
            || (e->sex != BW_FOLLOW_ANY && sex <= BW_FOLLOW_FEMALE && e->sex != sex)
            || (e->form != form && e->form != 0 && e->form != ANY_FORM)) {
            continue;
        }
        if (e->code == NOBODY) {
            if (e->form == ANY_FORM || e->form == form) {
                return 1;
            }
            continue;
        }
        k = (e->form == form ? 0u : 2u) + (e->shiny ? 0u : 1u);
        if (found[k] == 0) {
            found[k] = e->code;
        }
    }
    return 0;
}

int bw_follow_on(void)
{
    return g_on;
}

u32 bw_follow_code(u32 species, u32 sex, u32 form, int shiny)
{
    u32 mod[4], game[4];
    int k, stop;

    if (!g_on || species == 0) {
        return 0;
    }
    stop = find(&g_mods, species, sex, form, shiny, mod);
    memset(game, 0, sizeof game);
    if (!stop) {
        (void)find(&g_game, species, sex, form, 0, game);
    }
    for (k = 0; k < 4; k += 2) {
        if (mod[k] != 0 || mod[k + 1] != 0) {
            return mod[k] != 0 ? mod[k] : mod[k + 1];
        }
        if (game[k + 1] != 0) {
            return game[k + 1];
        }
    }
    return 0;
}

void bw_follow_clear(void)
{
    u32 i;

    for (i = 0; i < g_mods.n; i++) {
        free(g_mods.e[i].png);
    }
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

/* A line taken apart: 1 blank, 0 taken, -1 refused. */
typedef struct Line {
    int turns;                      /* it is the `following` line */
    int on;
    u32 species, sex, form, code, like;
    int shiny;
    char png[200];
} Line;

static int take_apart(const char *text, Line *l, char *why, int why_size)
{
    char line[512], *hash, *eq, *w, *value;
    int form = 0;

    memset(l, 0, sizeof *l);
    l->sex = BW_FOLLOW_ANY;
    snprintf(line, sizeof line, "%s", text);
    if ((hash = strchr(line, '#')) != NULL) {
        *hash = '\0';
    }
    if (line[strspn(line, " \t\r\n")] == '\0') {
        return 1;
    }
    if ((eq = strchr(line, '=')) == NULL) {
        return fail(why, why_size, "expected `following = on` or `<species> = <picture.png>`");
    }
    *eq = '\0';
    value = strtok(eq + 1, " \t\r\n");
    if (value == NULL) {
        return fail(why, why_size, "nothing stands after the `=`");
    }
    if ((w = strtok(NULL, " \t\r\n")) != NULL) {
        const char *like = strtok(NULL, " \t\r\n");

        if (strcmp(w, "like") != 0 || like == NULL || strtok(NULL, " \t\r\n") != NULL
            || number(like, 0x3EFFu, &l->like) != 0 || l->like == 0) {
            return fail(why, why_size, "after the picture: `like <object code>`");
        }
    }
    w = strtok(line, " \t\r\n");
    if (w != NULL && strcmp(w, "following") == 0) {
        if (strtok(NULL, " \t\r\n") != NULL || l->like != 0
            || (strcmp(value, "on") != 0 && strcmp(value, "off") != 0)) {
            return fail(why, why_size, "`following` is `on` or `off`");
        }
        l->turns = 1;
        l->on = strcmp(value, "on") == 0;
        return 0;
    }
    if (w == NULL || number(w, 0xFFFEu, &l->species) != 0 || l->species == 0) {
        return fail(why, why_size, "the line starts with a species' number");
    }
    while ((w = strtok(NULL, " \t\r\n")) != NULL) {
        if (strcmp(w, "male") == 0 || strcmp(w, "female") == 0) {
            if (l->sex != BW_FOLLOW_ANY) {
                return fail(why, why_size, "`male` or `female`, once");
            }
            l->sex = w[0] == 'm' ? BW_FOLLOW_MALE : BW_FOLLOW_FEMALE;
        } else if (strcmp(w, "shiny") == 0) {
            l->shiny = 1;
        } else if (strcmp(w, "form") == 0) {
            w = strtok(NULL, " \t\r\n");
            if (w == NULL || number(w, 0xFFu, &l->form) != 0) {
                return fail(why, why_size, "`form` takes a number");
            }
            form = 1;
        } else {
            return fail(why, why_size, "after the species: `form <n>`, `male`, `female` or `shiny`");
        }
    }
    if (strcmp(value, "none") == 0) {
        l->code = NOBODY;
        l->form = form ? l->form : ANY_FORM;
    } else if (isdigit((unsigned char)value[0]) && strpbrk(value, "./") == NULL) {
        if (number(value, 0x3EFFu, &l->code) != 0 || l->code == 0) {
            return fail(why, why_size, "an object code is 1 to 0x3EFF");
        }
    } else if (strstr(value, "..") != NULL || value[0] == '/' || strpbrk(value, "\\:") != NULL) {
        return fail(why, why_size, "the picture must be inside the mod's folder");
    } else if (strlen(value) < 5 || strcmp(value + strlen(value) - 4, ".png") != 0) {
        return fail(why, why_size, "the picture is a .png file, an object code or `none`");
    } else if (strlen(value) >= sizeof l->png) {
        return fail(why, why_size, "the picture's path is too long");
    } else {
        snprintf(l->png, sizeof l->png, "%s", value);
        l->like = l->like != 0 ? l->like : BW_FOLLOW_LIKE;
        return 0;
    }
    return l->like != 0 ? fail(why, why_size, "`like` belongs to a picture") : 0;
}

int bw_follow_parse_line(const char *text, char *why, int why_size)
{
    Line l;
    Entry *e;
    int rc = take_apart(text, &l, why, why_size);

    if (rc != 0) {
        return rc;
    }
    if (l.turns) {
        g_on = l.on;
        return 0;
    }
    if ((e = add(&g_mods, l.species, l.sex, l.form, l.code)) == NULL
        || (l.png[0] != '\0' && (e->png = (char *)malloc(strlen(l.png) + 1u)) == NULL)) {
        return fail(why, why_size, "no memory");
    }
    e->shiny = (u8)l.shiny;
    e->like = (u16)l.like;
    if (e->png != NULL) {
        strcpy(e->png, l.png);
    }
    return 0;
}

/* Is there such a species?  650 to 714 are the archives' eggs and forms. */
static int no_species(u32 species, u32 last)
{
    return species > last || (species > GAME_SPECIES_LAST && species < 715u);
}

int bw_follow_check_line(const char *text, const char *root, char *why, int why_size)
{
    char path[1400], what[200];
    BwPng png;
    Line l;
    int rc = take_apart(text, &l, why, why_size);

    if (rc != 0 || l.turns) {
        return rc;
    }
    if (no_species(l.species, 2047u)) {
        snprintf(why, (size_t)why_size, "there is no species %u", (unsigned)l.species);
        return -1;
    }
    if (l.png[0] == '\0') {
        return 0;
    }
    (void)bw_mod_own_path(path, sizeof path, root, l.png);
    if (bw_png_load(path, &png, what, sizeof what) != 0) {
        snprintf(why, (size_t)why_size, "%s: %s", l.png, what);
        return -1;
    }
    if (l.like == BW_FOLLOW_LIKE && (png.width % 32u != 0 || png.height % 32u != 0
                                     || (png.width / 32u) * (png.height / 32u) != 6u)) {
        snprintf(why, (size_t)why_size, "%s is %ux%u; it must hold 6 frames of 32x32, so 192x32", l.png,
                 (unsigned)png.width, (unsigned)png.height);
        rc = -1;
    }
    bw_png_free(&png);
    return rc;
}

void bw_follow_read(void)
{
    u32 m, i;

    bw_follow_clear();
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[512], why[200];
        FILE *f;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "followers.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        g_mod = m;
        for (g_line = 1; fgets(line, sizeof line, f) != NULL; g_line++) {
            if (bw_follow_parse_line(line, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%u: %s; left out\n", path, (unsigned)g_line, why);
            }
        }
        fclose(f);
    }
    for (i = 0; g_on && i < g_mods.n; i++) {
        Entry *e = &g_mods.e[i];

        if (e->png != NULL) {
            bw_ow_sprites_add(e->mod, e->line, "followers.txt", e->png, e->like, &e->code);
        }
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

#define ROW          0x1Cu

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
        } else if (bw_setup_find_game == NULL || bw_setup_find_game(from[k], dir, sizeof dir) != 0) {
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

/* The mods' lines whose species or object code there is not. */
static void check_mods(void)
{
    u32 size = 0, i;
    u8 *t = read_member(GAME_ARC_MMDL_TABLE, 0, &size, NULL);

    for (i = 0; i < g_mods.n; i++) {
        Entry *e = &g_mods.e[i];
        const u8 *row = e->code != 0 && e->code != NOBODY && t != NULL ? row_of(t, size, e->code) : NULL;
        char path[1200], why[80] = "";

        if (no_species(e->species, bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST))) {
            snprintf(why, sizeof why, "there is no species %u", (unsigned)e->species);
        } else if (e->png == NULL && e->code != NOBODY && (row == NULL || row[2] != 1)) {
            snprintf(why, sizeof why, "object code 0x%X is not there, or is no picture", (unsigned)e->code);
        }
        if (why[0] != '\0') {
            (void)bw_mod_table_path(path, sizeof path, bw_mod_root_at(e->mod), "followers.txt");
            fprintf(stderr, "eidos: %s:%u: %s; left out\n", path, (unsigned)e->line, why);
            e->code = 0;
        }
    }
    free(t);
}

void bw_follow_load(void)
{
    u32 size;
    u8 *d;

    g_game.n = 0;
    if (!g_on) {
        return;
    }
    check_mods();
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
