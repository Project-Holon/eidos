/*
 * sdk/save_lock.c -- a save that holds Pokemon or moves the game does not know
 * (save_lock.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_numbers.h"
#include "plat_dir.h"
#include "port.h"
#include "save_lock.h"
#include "save_species.h"

#define STATS_ARCHIVE "a/0/1/6"
#define MOVES_ARCHIVE "a/0/2/1"
#define MOVE_BYTES    32            /* a move record is a little longer: a shorter member is no move */
#define STATS_BYTES   32

extern const u8 *bw_arm7_backup_image(u32 *size) __attribute__((weak));     /* sdk/arm7/fs.c */
extern u32 bw_mod_count(void) __attribute__((weak));
extern u32 bw_mod_menu_count(void) __attribute__((weak));                   /* sdk/mod_menu.h */
extern const char *bw_mod_menu_name_at(u32 index) __attribute__((weak));
extern const char *bw_mod_menu_root_at(u32 index) __attribute__((weak));
extern int bw_mod_menu_enabled_at(u32 index) __attribute__((weak));
extern const char *ui_tr(const char *en) __attribute__((weak));             /* engine/ui/ui_lang.h */
extern const char *ui_trf(const char *en) __attribute__((weak));

/* 1: a record is there, or nobody can tell. */
static int has_member(const char *archive, u32 number, long bytes)
{
    BwArcFile arc;
    int have;

    if (bw_arc_open(&arc, archive) != 0) {
        return 1;
    }
    have = bw_arc_member_size(&arc, number) >= bytes;
    bw_arc_close(&arc);
    return have;
}

static int species_there(u32 species)
{
    return species <= GAME_SPECIES_LAST || has_member(STATS_ARCHIVE, species, STATS_BYTES);
}

static int member_past(void *ctx, const char *name)
{
    if (name[0] >= '0' && name[0] <= '9' && strtoul(name, NULL, 10) >= *(const u32 *)ctx) {
        *(u32 *)ctx = 0u;                   /* found */
        return 1;
    }
    return 0;
}

static int member_is(void *ctx, const char *name)
{
    return name[0] >= '0' && name[0] <= '9' && strtoul(name, NULL, 10) == *(const u32 *)ctx;
}

/* The name of a mod of the list that is off and has the species or the move, NULL for none. */
static const char *mod_with(const BwSaveLock *l)
{
    u32 i, id = l->mons != 0u ? l->species : l->move;
    char path[1200];

    if (bw_mod_menu_count == NULL) {
        return NULL;
    }
    for (i = 0; i < bw_mod_menu_count(); i++) {
        if (!bw_mod_menu_enabled_at(i)) {
            snprintf(path, sizeof path, "%s/%s", bw_mod_menu_root_at(i), l->mons != 0u ? STATS_ARCHIVE : MOVES_ARCHIVE);
            if (bw_plat_list_dir(path, member_is, &id) > 0) {
                return bw_mod_menu_name_at(i);
            }
        }
    }
    return NULL;
}

int bw_mod_adds_mons(const char *root)
{
    u32 species = GAME_FIRST_SLOT, move = GAME_MOVE_LAST + 1u;
    char path[1200];

    snprintf(path, sizeof path, "%s/" STATS_ARCHIVE, root);
    (void)bw_plat_list_dir(path, member_past, &species);
    snprintf(path, sizeof path, "%s/" MOVES_ARCHIVE, root);
    (void)bw_plat_list_dir(path, member_past, &move);
    return species == 0u || move == 0u;
}

/* Metronome asks about every move there is at once: the answers are kept for the mods that are on. */
int bw_move_there(u32 move)
{
    static u8 known[0x2000 / 4];    /* two bits a move: 1 there, 2 not */
    static u32 mods = 0xFFFFFFFFu;
    const u32 now = bw_mod_count != NULL ? bw_mod_count() : 0u;
    u32 v;

    if (move <= GAME_MOVE_LAST) {
        return 1;
    }
    if (move >= 0x2000u) {
        return has_member(MOVES_ARCHIVE, move, MOVE_BYTES);
    }
    if (now != mods) {
        memset(known, 0, sizeof known);
        mods = now;
    }
    v = (known[move / 4u] >> (move % 4u * 2u)) & 3u;
    if (v == 0u) {
        v = has_member(MOVES_ARCHIVE, move, MOVE_BYTES) ? 1u : 2u;
        known[move / 4u] |= (u8)(v << (move % 4u * 2u));
    }
    return v == 1u;
}

typedef struct Look {
    BwSaveKnows species, move;
    BwSaveLock *out;
} Look;

/* One more name of the kind the question is about; the same name once. */
static void add_name(BwSaveLock *o, const u16 *name)
{
    char text[32];
    u32 n = 0, i;

    for (i = 0; name[i] != 0xFFFFu && n + 4u < sizeof text; i++) {
        const u32 c = name[i];

        if (c < 0x80u) {
            text[n++] = (char)c;
        } else if (c < 0x800u) {
            text[n++] = (char)(0xC0u | c >> 6);
            text[n++] = (char)(0x80u | (c & 0x3Fu));
        } else {
            text[n++] = (char)(0xE0u | c >> 12);
            text[n++] = (char)(0x80u | (c >> 6 & 0x3Fu));
            text[n++] = (char)(0x80u | (c & 0x3Fu));
        }
    }
    text[n] = '\0';
    for (i = 0; i < o->named && strcmp(o->name[i], text) != 0; i++) {
    }
    if (n != 0u && i == o->named && o->named < 3u) {
        memcpy(o->name[o->named++], text, n + 1u);
    }
}

static void look_at(void *ctx, const BwSaveMon *mon)
{
    const Look *l = (const Look *)ctx;
    const u32 species = mon->species;
    const u16 *moves = mon->moves;
    BwSaveLock *o = l->out;
    int i;

    if (species > GAME_SPECIES_LAST && !l->species(species)) {
        if (o->mons++ == 0u) {
            o->species = species;
            o->named = 0u;              /* (the question is about these, not about a move found before) */
        }
        add_name(o, mon->name);
    }
    for (i = 0; i < 4; i++) {
        if (moves[i] > GAME_MOVE_LAST && !l->move(moves[i])) {
            o->moves++;
            o->move = o->move == 0u ? moves[i] : o->move;
            if (o->mons == 0u) {
                add_name(o, mon->name);
            }
            break;
        }
    }
}

int bw_save_lock_of(const u8 *image, size_t size, BwSaveKnows species, BwSaveKnows move, BwSaveLock *out)
{
    Look l;

    memset(out, 0, sizeof *out);
    l.species = species != NULL ? species : species_there;
    l.move = move != NULL ? move : bw_move_there;
    l.out = out;
    if (bw_save_mons_each(image, size, look_at, &l) < 0) {
        memset(out, 0, sizeof *out);
    }
    return out->mons != 0u || out->moves != 0u;
}

/* ------------------------------------------------------------------ */
/* The save in the chip, which the title shows                         */
/* ------------------------------------------------------------------ */

static u32 g_opened;            /* the image the player opened anyway (a hash), 0 none */

/* (the two copies' footers and some of the boxes: another slot, or a save in between, is another number) */
static u32 image_hash(const u8 *p, u32 size)
{
    u32 h = 2166136261u, i;

    for (i = 0; i < size; i += 61u) {
        h = (h ^ p[i]) * 16777619u;
    }
    return h | 1u;
}

int bw_save_locked(BwSaveLock *out)
{
    static BwSaveLock last;
    static u32 last_hash, last_mods;
    u32 size = 0, h, mods = bw_mod_count != NULL ? bw_mod_count() : 0u;
    const u8 *image = bw_arm7_backup_image != NULL ? bw_arm7_backup_image(&size) : NULL;

    memset(out, 0, sizeof *out);
    if (image == NULL || size == 0u) {
        return 0;
    }
    h = image_hash(image, size);
    if (h != last_hash || mods != last_mods) {
        last_hash = h;
        last_mods = mods;
        if (bw_save_lock_of(image, size, NULL, NULL, &last)) {
            fprintf(stderr, "eidos: save: %u Pokemon of no active mod (first species %u), %u with such a move (first %u)\n",
                    (unsigned)last.mons, (unsigned)last.species, (unsigned)last.moves, (unsigned)last.move);
        }
    }
    *out = last;
    return (last.mons != 0u || last.moves != 0u) && h != g_opened;
}

void bw_save_lock_open(void)
{
    u32 size = 0;
    const u8 *image = bw_arm7_backup_image != NULL ? bw_arm7_backup_image(&size) : NULL;

    g_opened = image != NULL && size != 0u ? image_hash(image, size) : 0u;
}

/* ------------------------------------------------------------------ */
/* The question                                                        */
/* ------------------------------------------------------------------ */

static int g_asking;

int bw_save_lock_asking(void)
{
    return g_asking;
}

void bw_save_lock_ask(int on)
{
    g_asking = on;
}

int bw_save_lock_wanted(void)
{
    BwSaveLock lock;

    g_asking = bw_save_locked(&lock);
    return g_asking;
}

static const char *words(const char *en)
{
    return ui_tr != NULL ? ui_tr(en) : en;
}

const char *bw_save_lock_line(int i)
{
    static char line[512];
    char who[160] = "";
    BwSaveLock lock;
    const char *what, *mod;
    u32 n = 0, k, all;

    if (i == 2 || i == 3) {
        return words(i == 2 ? "A: Open it anyway" : "B: Back");
    }
    (void)bw_save_locked(&lock);
    if (i == 0) {
        mod = mod_with(&lock);
        if (mod == NULL) {
            return words("This save needs a mod that is off.");
        }
        what = "This save needs the mod %s.";
        snprintf(line, sizeof line, ui_trf != NULL ? ui_trf(what) : what, mod);
        return line;
    }
    all = lock.mons != 0u ? lock.mons : lock.moves;
    for (k = 0; k < lock.named; k++) {
        n += (u32)snprintf(who + n, sizeof who - n, "%s%s", k != 0u ? ", " : "", lock.name[k]);
    }
    if (all > lock.named) {
        snprintf(who + n, sizeof who - n, "%s%u", lock.named != 0u ? " +" : "", (unsigned)(all - lock.named));
    }
    what = lock.mons != 0u ? "From the mod: %s. The game stops when it has to show one. Turn the mod on again first."
                           : "With a move from the mod: %s. The game stops when it has to show the move. Turn the mod on again first.";
    snprintf(line, sizeof line, ui_trf != NULL ? ui_trf(what) : what, who);
    return line;
}

/* (two- and three-byte UTF-8 is all the words have) */
static u32 unit_at(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    const u32 n = p[0] < 0x80u ? 1u : (p[0] & 0xE0u) == 0xC0u ? 2u : 3u;

    *s += n;
    return n == 1u ? p[0] : n == 2u ? (u32)(p[0] & 0x1Fu) << 6 | (p[1] & 0x3Fu)
                                    : (u32)(p[0] & 0x0Fu) << 12 | (u32)(p[1] & 0x3Fu) << 6 | (p[2] & 0x3Fu);
}

u32 bw_save_lock_units(int i, unsigned short *out, u32 room, u32 wide)
{
    const char *s = bw_save_lock_line(i);
    u32 n = 0, from = 0, space = 0;

    while (*s != '\0' && n + 1u < room) {
        out[n] = (unsigned short)unit_at(&s);
        if (out[n] == ' ') {
            space = n;
        }
        n++;
        if (n - from > wide && space > from) {
            out[space] = 0xFFFEu;           /* the game's new line */
            from = space + 1u;
        }
    }
    out[n++] = 0xFFFFu;
    return n;
}
