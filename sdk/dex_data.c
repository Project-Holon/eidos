/*
 * sdk/dex_data.c -- the Pokedex's data for species a mod adds.
 *
 * The species limit (sdk/bw_limits.c, limit.species, up to 2047) lets a mod
 * add species past 649.  The game's Pokedex reads three things that do not
 * grow with it, and this file gives each its larger form:
 *
 *   The regional table (a/0/1/6 member 668): one u16 a species, its Unova
 *   number (Victini 0), 999 for one not in the Unova Pokedex.  The game has
 *   650 rows and every reader indexes it by species with no check.  Here it
 *   has a row for each species up to the limit (999 past the game's own),
 *   with the numbers mods give in eidos/tables/regional_dex.txt:
 *
 *       <species> = <Unova number> | unova | none
 *
 *   `unova` puts the species in the Unova Pokedex after the highest number
 *   (several of them in species order), so a mod need not pick numbers.
 *
 *   POKE_PERSONAL_LoadFormTable (arm9 poke_personal.c) hands the game this
 *   table; the one-screen interface reads it through bw_dex_regional().
 *
 *   Which ids are species: 1..649, and from 715 (the first id past the
 *   game's forms and eggs in every archive a species indexes) up to the
 *   limit, each one a mod ships a stats record for (a/0/1/6 member n) that
 *   is not the stats slot of a form.
 *
 *   The search's two values a species or form has that no record of the
 *   game holds (a/0/9/8 members 1 and 2): its body shape (0..13) and its
 *   name's letter group (the first letter, A 0 .. Z 25 in the Latin-script
 *   languages).  A mod gives them in eidos/tables/pokedex.txt:
 *
 *       <species>[.<form>] = shape <0..13> [letter <n>]
 *
 *   The letter is the species' own (a form line's is not read).  Without
 *   one the search takes it from the name (stubs/ov/patch_ov212_*.c).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bw_limits.h"
#include "game_numbers.h"
#include "port.h"
#include "types.h"
#include "vfs.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

extern void *GFL_HEAP_Alloc(u32 heapId, u32 size, int clear, const char *site, u16 tag) GAME_FN;

#define REGIONAL_MEMBER GAME_REGIONAL   /* the member of a/0/1/6 */
#define NOT_REGIONAL    999u
#define UNOVA_NEXT      0xFFFEu          /* a `unova` line, before its number is known */
#define DEX_IDS         2048u           /* the species limit's ceiling + 1 */
#define FIRST_MOD_ID    GAME_FIRST_SLOT
#define DEX_FORMS       64u             /* forms a table line can name (0..63): the forms the Pokedex lists */

static u16 *g_regional;                 /* rows: max(the game's, limit + 1) */
static u32 g_regional_rows;
static s8 g_exists[DEX_IDS];            /* 0 not worked out, 1 a species, -1 not */
static u8 *g_shape;                     /* [species * DEX_FORMS + form]: shape + 1, 0 none */
static u8 g_letter[DEX_IDS];            /* letter + 1, 0 none */
static int g_tables_done;

static char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;

    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) < 0 || n > (1L << 22) || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    if ((buf = (char *)malloc((size_t)n + 1)) == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

/* Each line of a mod's eidos/tables/<name>, comments and blanks gone,
 * in mod order (a later mod's line wins). */
static void each_line(const char *name, void (*fn)(const char *path, u32 line, char *text))
{
    u32 m;

    for (m = 0; m < bw_mod_count(); m++) {
        char path[1200], *text, *p;
        const char *root = bw_mod_root_at(m);
        u32 line = 0;

        if (root == NULL || strlen(root) + strlen(name) + 24 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, name);
        if ((text = read_text(path)) == NULL) {
            continue;
        }
        for (p = text; *p != '\0';) {
            char *s = p, *e, *h;

            while (*p != '\0' && *p != '\n') {
                p++;
            }
            e = p;
            if (*p == '\n') {
                p++;
            }
            line++;
            for (h = s; h < e && *h != '#'; h++) {
            }
            e = h;
            while (s < e && (*s == ' ' || *s == '\t' || *s == '\r')) {
                s++;
            }
            while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) {
                e--;
            }
            if (s < e) {
                char buf[160];
                size_t n = (size_t)(e - s) < sizeof buf - 1 ? (size_t)(e - s) : sizeof buf - 1;

                memcpy(buf, s, n);
                buf[n] = '\0';
                fn(path, line, buf);
            }
        }
        free(text);
    }
}

/* ------------------------------------------------------------------ */
/* The regional table                                                  */
/* ------------------------------------------------------------------ */

static void regional_line(const char *path, u32 line, char *text)
{
    unsigned species, number;
    char rest[16];

    if (sscanf(text, "%u = %15s", &species, rest) == 2 && species < g_regional_rows) {
        if (strcmp(rest, "none") == 0) {
            g_regional[species] = NOT_REGIONAL;
            return;
        }
        if (strcmp(rest, "unova") == 0) {
            g_regional[species] = UNOVA_NEXT;      /* (numbered once every line is read) */
            return;
        }
        if (sscanf(rest, "%u", &number) == 1 && number < NOT_REGIONAL) {
            g_regional[species] = (u16)number;
            return;
        }
    }
    fprintf(stderr, "eidos: %s:%u: expected `<species 1..%u> = <Unova number 0..998> | unova | none`\n", path,
            (unsigned)line,
            (unsigned)(g_regional_rows - 1u));
}

static void regional_build(void)
{
    BwArcFile arc;
    u32 i, game = 0, need = bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST) + 1u;
    u8 *raw = NULL;

    if (g_regional != NULL) {
        return;
    }
    if (bw_arc_open(&arc, "a/0/1/6") == 0) {
        long n = REGIONAL_MEMBER < arc.count ? bw_arc_member_size(&arc, REGIONAL_MEMBER) : -1;

        if (n > 0 && (raw = (u8 *)malloc((size_t)n)) != NULL
            && bw_arc_read_member(&arc, REGIONAL_MEMBER, raw, (u32)n) == n) {
            game = (u32)n / 2u;
        }
        bw_arc_close(&arc);
    }
    g_regional_rows = game > need ? game : need;
    if ((g_regional = (u16 *)malloc(g_regional_rows * sizeof(u16))) == NULL) {
        free(raw);
        g_regional_rows = 0;
        return;
    }
    for (i = 0; i < g_regional_rows; i++) {
        g_regional[i] = i < game ? (u16)(raw[i * 2u] | raw[i * 2u + 1u] << 8) : (u16)NOT_REGIONAL;
    }
    free(raw);
    each_line("regional_dex.txt", regional_line);
    /* `unova`: the numbers after the highest one, in species order */
    {
        u32 high = 0;
        int any = 0;

        for (i = 0; i < g_regional_rows; i++) {
            if (g_regional[i] < NOT_REGIONAL && (!any || g_regional[i] > high)) {
                high = g_regional[i];
                any = 1;
            }
        }
        for (i = 0; i < g_regional_rows; i++) {
            if (g_regional[i] == UNOVA_NEXT) {
                high = any ? high + 1u : 0u;
                any = 1;
                g_regional[i] = high < NOT_REGIONAL ? (u16)high : (u16)NOT_REGIONAL;
            }
        }
    }
}

int bw_dex_regional(u32 species)
{
    regional_build();
    return species < g_regional_rows && g_regional[species] != NOT_REGIONAL ? (int)g_regional[species] : -1;
}

/* The game's loader of the regional table (arm9 poke_personal.c): the same
 * block on the caller's heap (it frees it), the rows above, and the count
 * of rows in the regional Pokedex. */
u16 *POKE_PERSONAL_LoadFormTable(u32 heap, u16 *countOut)
{
    u16 *table;
    u16 count = 0;
    u32 i;

    regional_build();
    table = (u16 *)GFL_HEAP_Alloc(heap, (g_regional_rows > 0 ? g_regional_rows : 1u) * 2u, 0, "dex_data.c", 0);
    for (i = 0; i < g_regional_rows; i++) {
        table[i] = g_regional[i];
        if (table[i] != NOT_REGIONAL) {
            count++;
        }
    }
    if (countOut != NULL) {
        *countOut = count;
    }
    return table;
}

/* ------------------------------------------------------------------ */
/* Which ids are species                                               */
/* ------------------------------------------------------------------ */

/*
 * The ids from 715 are shared: a species a mod adds and the forms a mod puts
 * at its own stats slots (formStatsIndex + f - 1, from 715) both take one.
 * A slot that is a form is not a species, though it has a stats record: the
 * slots of the forms of every species, read from the species' records (the
 * game's 1..649 and each record from 715 that is not itself such a slot, in
 * id order; a form's own record has no forms of its own, formStatsIndex 0).
 * Worked out once, with the first question past 714.
 */
static u8 *g_form_slot;                 /* [id]: 1 the slot of a form */

static void form_slots(void)
{
    BwArcFile arc;
    u32 id, last;

    if (g_form_slot != NULL || (g_form_slot = (u8 *)calloc(DEX_IDS, 1)) == NULL) {
        return;
    }
    if (bw_arc_open(&arc, "a/0/1/6") != 0) {
        return;
    }
    last = arc.count < DEX_IDS ? arc.count : DEX_IDS;
    for (id = 1; id < last; id++) {
        u8 rec[GAME_STATS_BYTES + 4u];  /* (a read wants room for all of it) */
        u32 first, count, k;

        if ((id > 649u && id < FIRST_MOD_ID) || g_form_slot[id] || bw_arc_read_member(&arc, id, rec, sizeof rec) < 0x21) {
            continue;
        }
        first = (u32)rec[0x1C] | (u32)rec[0x1D] << 8;
        count = rec[0x20];
        if (first < FIRST_MOD_ID || count < 2u) {
            continue;
        }
        for (k = 0; k + 1u < count && first + k < DEX_IDS; k++) {
            g_form_slot[first + k] = 1;
        }
    }
    bw_arc_close(&arc);
}

int bw_dex_species_exists(u32 species)
{
    if (species == 0 || species > bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST) || species >= DEX_IDS) {
        return 0;
    }
    if (species <= 649u) {
        return 1;
    }
    if (species < FIRST_MOD_ID) {
        return 0;
    }
    if (g_exists[species] == 0) {
        BwArcFile arc;

        g_exists[species] = -1;
        form_slots();
        if (g_form_slot != NULL && g_form_slot[species]) {
            return 0;           /* a form's slot */
        }
        if (bw_arc_open(&arc, "a/0/1/6") == 0) {
            if (species < arc.count && bw_arc_member_size(&arc, species) > 0) {
                g_exists[species] = 1;
            }
            bw_arc_close(&arc);
        }
    }
    return g_exists[species] == 1;
}

/* ------------------------------------------------------------------ */
/* Dex records and the form chain                                      */
/* ------------------------------------------------------------------ */

/*
 * The dex's records (a/0/9/8 members 0 and 2, the text banks of heights and
 * weights): one a species 0..649, then one a form of the game's species
 * (651..726, in the form chain of member 0).  A species a mod adds, and each
 * of its forms (a stats slot from 715), has record 727 + (id - 715).
 */
#define GAME_RECORDS GAME_DEX_RECORDS

u32 bw_dex_record(u32 id)
{
    return id < FIRST_MOD_ID ? id : GAME_RECORDS + (id - FIRST_MOD_ID);
}

/* A species' forms past its first that are a mod's (formCount - 1, at the
 * stats slots formStatsIndex + f - 1 from 715 on), read from its stats
 * record (a/0/1/6 member n: formStatsIndex at 0x1C, formCount at 0x20). */
u32 bw_dex_mod_forms(u32 species, u32 *firstSlot)
{
    BwArcFile arc;
    u8 rec[GAME_STATS_BYTES];
    u32 count = 0, first = 0;

    if (bw_arc_open(&arc, "a/0/1/6") == 0) {
        if (species < arc.count && bw_arc_read_member(&arc, species, rec, sizeof rec) == (long)sizeof rec) {
            first = (u32)rec[0x1C] | (u32)rec[0x1D] << 8;
            count = rec[0x20];
        }
        bw_arc_close(&arc);
    }
    *firstSlot = first;
    return count > 1u && first >= FIRST_MOD_ID ? count - 1u : 0u;
}

/* The game's form chain (a/0/9/8 member 0), read once; NULL if it cannot be. */
static u16 *g_chain;
static u32 g_chain_n;

/* The dex record of a species' form (its names, heights and weights, text
 * banks 244, 245 and 268): form 0 the species' own; a form at a mod's
 * stats slot its slot's (bw_dex_record); a game form the record the game's
 * form chain gives, `form` steps from the species. */
u32 bw_dex_form_record(u32 species, u32 form)
{
    u32 first, count, r, k;

    if (form == 0) {
        return bw_dex_record(species);
    }
    count = bw_dex_mod_forms(species, &first);
    if (count > 0) {
        return form <= count ? bw_dex_record(first + form - 1u) : bw_dex_record(species);
    }
    if (g_chain == NULL) {
        BwArcFile arc;

        if (bw_arc_open(&arc, GAME_DEX_ARCHIVE) == 0) {
            long size = arc.count > 0 ? bw_arc_member_size(&arc, 0) : -1;

            if (size > 0 && (g_chain = (u16 *)malloc((size_t)size)) != NULL) {
                if (bw_arc_read_member(&arc, 0, g_chain, (u32)size) == size) {
                    g_chain_n = (u32)size / 2u;     /* (little-endian u16s, as the host reads them) */
                } else {
                    free(g_chain);
                    g_chain = NULL;
                }
            }
            bw_arc_close(&arc);
        }
    }
    r = species;
    for (k = 0; k < form; k++) {
        if (g_chain == NULL || r >= g_chain_n || g_chain[r] == 0) {
            return bw_dex_record(species);
        }
        r = g_chain[r];
    }
    return r;
}

/* The form chain (a/0/9/8 member 0, one u16 a record: the record of the
 * next form, 0 after the last) with the added species' chains and the
 * chains of the game's species whose forms a mod moved, on the game's heap
 * (GFL_HEAP_Free).  *rows its length. */
u16 *bw_dex_links(u32 heap, u32 *rows)
{
    BwArcFile arc;
    u8 *raw = NULL;
    u32 game = 0, n, s, i, last = bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST);
    u16 *links;
    /* a species of the game's whose forms a mod put at its own stats slots
     * (Arceus with a form for an added type): its chain is its slots'
     * records (none when no mod ships a stats record) */
    static u16 moved_first[650];
    static u8 moved_count[650];
    int moved = bw_vfs_member_overrides("a/0/1/6") > 0;

    for (s = 1; s < 650u; s++) {
        u32 first = 0;

        moved_count[s] = (u8)(moved ? bw_dex_mod_forms(s, &first) : 0u);
        moved_first[s] = (u16)first;
    }

    if (bw_arc_open(&arc, GAME_DEX_ARCHIVE) == 0) {
        long size = arc.count > 0 ? bw_arc_member_size(&arc, 0) : -1;

        if (size > 0 && (raw = (u8 *)malloc((size_t)size)) != NULL
            && bw_arc_read_member(&arc, 0, raw, (u32)size) == size) {
            game = (u32)size / 2u;
        }
        bw_arc_close(&arc);
    }
    n = game > GAME_RECORDS ? game : GAME_RECORDS;
    for (s = FIRST_MOD_ID; s <= last && s < DEX_IDS; s++) {
        u32 first, count;

        if (!bw_dex_species_exists(s)) {
            continue;
        }
        count = bw_dex_mod_forms(s, &first);
        if (bw_dex_record(s) + 1u > n) {
            n = bw_dex_record(s) + 1u;
        }
        if (count > 0 && bw_dex_record(first + count - 1u) + 1u > n) {
            n = bw_dex_record(first + count - 1u) + 1u;
        }
    }
    for (s = 1; s < 650u; s++) {
        if (moved_count[s] > 0 && bw_dex_record(moved_first[s] + moved_count[s] - 1u) + 1u > n) {
            n = bw_dex_record(moved_first[s] + moved_count[s] - 1u) + 1u;
        }
    }
    links = (u16 *)GFL_HEAP_Alloc(heap, n * 2u, 0, "dex_data.c", 1);
    for (i = 0; i < n; i++) {
        links[i] = i < game ? (u16)(raw[i * 2u] | raw[i * 2u + 1u] << 8) : 0;
    }
    free(raw);
    for (s = FIRST_MOD_ID; s <= last && s < DEX_IDS; s++) {
        u32 first, count, k, r;

        if (!bw_dex_species_exists(s)) {
            continue;
        }
        count = bw_dex_mod_forms(s, &first);
        r = bw_dex_record(s);
        for (k = 1; k <= count; k++) {
            links[r] = (u16)bw_dex_record(first + k - 1u);
            r = links[r];
            links[r] = 0;
        }
    }
    for (s = 1; s < 650u; s++) {
        u32 k, r = s;

        for (k = 1; k <= moved_count[s]; k++) {
            links[r] = (u16)bw_dex_record(moved_first[s] + k - 1u);
            r = links[r];
            links[r] = 0;
        }
    }
    *rows = n;
    return links;
}

/* ------------------------------------------------------------------ */
/* Shapes and letters                                                  */
/* ------------------------------------------------------------------ */

static void pokedex_line(const char *path, u32 line, char *text)
{
    unsigned species, form = 0, v;
    char key[16], *p = text;
    int n, any = 0;

    if (sscanf(p, "%u.%u = %n", &species, &form, &n) == 2 || (form = 0, sscanf(p, "%u = %n", &species, &n) == 1)) {
        p += n;
        while (species < DEX_IDS && form < DEX_FORMS && sscanf(p, "%15s %u%n", key, &v, &n) == 2) {
            if (strcmp(key, "shape") == 0 && v <= 13u) {
                g_shape[species * DEX_FORMS + form] = (u8)(v + 1u);
            } else if (strcmp(key, "letter") == 0 && v < 255u && form == 0) {
                g_letter[species] = (u8)(v + 1u);
            } else {
                break;
            }
            any = 1;
            p += n;
            while (*p == ' ' || *p == '\t') {
                p++;
            }
        }
        if (any && *p == '\0') {
            return;
        }
    }
    fprintf(stderr, "eidos: %s:%u: expected `<species>[.<form>] = shape <0..13> [letter <n>]`\n", path, (unsigned)line);
}

static void tables_build(void)
{
    if (g_tables_done) {
        return;
    }
    g_tables_done = 1;
    memset(g_letter, 0, sizeof g_letter);
    if (g_shape == NULL && (g_shape = (u8 *)malloc(DEX_IDS * DEX_FORMS)) == NULL) {
        return;
    }
    memset(g_shape, 0, DEX_IDS * DEX_FORMS);
    each_line("pokedex.txt", pokedex_line);
}

int bw_dex_shape(u32 species, u32 form)
{
    tables_build();
    if (g_shape == NULL || species >= DEX_IDS || form >= DEX_FORMS) {
        return -1;
    }
    return (int)g_shape[species * DEX_FORMS + form] - 1;
}

int bw_dex_letter(u32 species)
{
    tables_build();
    return species < DEX_IDS ? (int)g_letter[species] - 1 : -1;
}

/* The mod list or the limit changed (sdk/bw_limits.c): worked out again
 * when next asked. */
void bw_dex_data_forget(void)
{
    free(g_regional);
    g_regional = NULL;
    g_regional_rows = 0;
    memset(g_exists, 0, sizeof g_exists);
    free(g_form_slot);
    g_form_slot = NULL;
    g_tables_done = 0;
    free(g_chain);
    g_chain = NULL;
    g_chain_n = 0;
}
