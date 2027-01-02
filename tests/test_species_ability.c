/*
 * tests/test_species_ability.c -- abilities past 255 of a species
 * (sdk/species_ability.h): the lines, and what the game reads out of a loaded
 * record.  The archive is the test's own.  No game data.
 */

#include <string.h>

#include "port_test.h"
#include "species_ability.h"

struct PersonalData;

void test_record(u32 id, void *dst, u32 size)
{
    u8 *p = (u8 *)dst;

    memset(p, 0, size);
    p[0x18] = 34;                               /* the record's own three */
    p[0x19] = 0;
    p[0x1A] = (u8)(id & 0xFFu);
    p[0x1C] = (u8)(id + 1u);                    /* the forms' records follow the species' own */
    p[0x20] = 3;
    p[0x38] = 0x7F;                             /* the seven tutor moves, and a bit above them */
    p[0x3B] = 0x80;
}
extern void POKE_PERSONAL_LoadData(u32 species, int form, void *dst);
extern u32 POKE_PERSONAL_GetParam(const struct PersonalData *data, u32 field);

#define EQ(a, b) BW_CHECK_EQ(#a, (long)(a), (long)(b))

static u32 get(u32 species, int form, u32 field)
{
    u32 rec[0x4C / 4];

    POKE_PERSONAL_LoadData(species, form, rec);
    return POKE_PERSONAL_GetParam((const struct PersonalData *)rec, field);
}

int main(void)
{
    char why[160];

    EQ(bw_species_ability_line("# a comment", why, sizeof why), 1);
    EQ(bw_species_ability_line("  ", why, sizeof why), 1);
    EQ(bw_species_ability_line("3 = 300 0 65534   # a comment", why, sizeof why), 0);
    EQ(bw_species_ability_line("6.1 = 256, 5, 511", why, sizeof why), 0);
    EQ(bw_species_ability_line("0 = 1 2 3", why, sizeof why), -1);
    EQ(bw_species_ability_line("2048 = 1 2 3", why, sizeof why), -1);
    EQ(bw_species_ability_line("3 = 0 2 3", why, sizeof why), -1);
    EQ(bw_species_ability_line("3 = 1 2", why, sizeof why), -1);
    EQ(bw_species_ability_line("3 = 1 2 65535", why, sizeof why), -1);
    EQ(bw_species_ability_line("3 = 1 2 3 4", why, sizeof why), -1);
    EQ(bw_species_ability_line("3 1 2 3", why, sizeof why), -1);

    EQ(get(3, 0, 26), 300);
    EQ(get(3, 0, 27), 0);
    EQ(get(3, 0, 28), 65534);
    EQ(get(3, 0, 43), 0x7F);                    /* the tutor moves alone */
    EQ(get(3, 1, 26), 34);                      /* the form has no line */
    EQ(get(6, 1, 26), 256);
    EQ(get(6, 1, 27), 5);
    EQ(get(6, 1, 28), 511);
    EQ(get(6, 0, 26), 34);                      /* nor has this one: the file's own, whole */
    EQ(get(6, 0, 28), 6);
    EQ(get(6, 0, 43), 0x8000007F);
    EQ(bw_species_ability_line("3 = 40 41 42", why, sizeof why), 0);     /* a later line wins */
    EQ(get(3, 0, 26), 40);
    EQ(get(3, 0, 28), 42);
    EQ(bw_species_ability_line("9 = 50 0 0", why, sizeof why), 0);
    EQ(bw_species_ability_line("9 = 51 0 0 if=[1 == 2]  # never", why, sizeof why), 0);
    EQ(get(9, 0, 26), 50);
    EQ(bw_species_ability_line("10 = 60 0 0 if=[1 == 2]", why, sizeof why), 0);
    EQ(bw_species_ability_line("10 = 61 0 0 if=[2 == 2]", why, sizeof why), 0);
    EQ(bw_species_ability_line("10 = 62 0 0", why, sizeof why), 0);
    EQ(get(10, 0, 26), 61);                     /* the first that holds */
    EQ(bw_species_ability_line("10 = 62 0 0 if=[2 ==", why, sizeof why), -1);
    EQ(bw_species_ability_line("10 = 62 0 0 if=[2 == 2] 5", why, sizeof why), -1);
    bw_species_ability_clear();
    EQ(get(3, 0, 26), 34);
    BW_REPORT("test_species_ability");
}
