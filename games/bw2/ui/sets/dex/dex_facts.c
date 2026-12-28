/*
 * games/bw2/ui/sets/dex/dex_facts.c -- the Pokedex's data as this game's
 * files hold it, for the pages that ask sdk/dex_data.h.  Black's file
 * (sdk/dex_data.c) also adds the species and forms of mods; this game has
 * no mods yet, so these are the game's own tables, read once.
 *
 *   The regional table: a/0/1/6 member 709, one u16 a species, its Unova
 *   number (Victini 0), 999 for one not in the Unova Pokedex
 *   (POKE_PERSONAL_LoadFormTable).
 *   The form chain: a/0/9/7 member 0, one u16 a record, the record of the
 *   next form, 0 at the end (ov298 zukan_detail_form.c, archive 0x61).
 */

#include <stdlib.h>

#include "dex_data.h"
#include "port.h"
#include "types.h"

#define REGIONAL_ARC    "a/0/1/6"
#define REGIONAL_MEMBER 0x2C5u
#define NOT_REGIONAL    999u
#define CHAIN_ARC       "a/0/9/7"
#define SPECIES_LAST    649u

typedef struct {
    u16 *rows;
    u32 count;
    int asked;
} Table;

static const Table *table(Table *t, const char *archive, u32 member)
{
    BwArcFile arc;
    long size;

    if (t->asked) {
        return t;
    }
    t->asked = 1;
    if (bw_arc_open(&arc, archive) != 0) {
        return t;
    }
    size = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (size > 0 && (t->rows = (u16 *)malloc((size_t)size)) != NULL) {
        if (bw_arc_read_member(&arc, member, t->rows, (u32)size) == size) {
            t->count = (u32)size / 2u;      /* (little-endian u16s, as the host reads them) */
        } else {
            free(t->rows);
            t->rows = NULL;
        }
    }
    bw_arc_close(&arc);
    return t;
}

int bw_dex_regional(u32 species)
{
    static Table t;
    const Table *r = table(&t, REGIONAL_ARC, REGIONAL_MEMBER);

    return species < r->count && r->rows[species] != NOT_REGIONAL ? (int)r->rows[species] : -1;
}

int bw_dex_species_exists(u32 species)
{
    return species >= 1u && species <= SPECIES_LAST;
}

u32 bw_dex_record(u32 id)
{
    return id;
}

u32 bw_dex_form_record(u32 species, u32 form)
{
    static Table t;
    const Table *c = table(&t, CHAIN_ARC, 0);
    u32 r = species, k;

    for (k = 0; k < form; k++) {
        if (r >= c->count || c->rows[r] == 0) {
            return species;
        }
        r = c->rows[r];
    }
    return r;
}

/* no mod gives a shape or a letter: the game's own search tables count */
int bw_dex_shape(u32 species, u32 form)
{
    (void)species;
    (void)form;
    return -1;
}

int bw_dex_letter(u32 species)
{
    (void)species;
    return -1;
}
