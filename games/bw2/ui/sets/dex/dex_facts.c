/*
 * games/bw2/ui/sets/dex/dex_facts.c -- what this game's Pokedex shows of a
 * species, read from its save.  The Pokedex's own data, with the species and
 * forms mods add, is sdk/dex_data.c's as in Black.
 */

#include "dex_data.h"
#include "types.h"

#define SPECIES_LAST    649u

/* struct ZukanSave (arm9/zukan_save.c): the gender and colour shown, four
 * rows of one bit a species (male, female, shiny male, shiny female), and
 * the form shown, two rows (not shiny, shiny) of one bit a form. */
#define VIEW_GENDER 0x1ACu
#define GENDER_ROW  0x54u
#define VIEW_FORM   0x312u
#define FORM_ROW    11u

extern u32 ZUKAN_SAVE_GetFormTableIndex(u32 species);
extern u32 ZUKAN_SAVE_GetFormBitBase(u16 species);
extern u16 ZUKAN_SAVE_GetFormCount(u32 species);

static u32 bit(const void *save, u32 row, u32 at)
{
    return ((const u8 *)save)[row + (at >> 3)] >> (at & 7u) & 1u;
}

static u32 shown(const void *save, u32 k, u32 species)
{
    return bit(save, VIEW_GENDER + k * GENDER_ROW, species - 1u);
}

/* Both as ZUKAN_SAVE_GetViewGenderAndForm finds them, without the memory
 * it takes from the Pokedex's heap: a page also asks while that closes. */
u32 bw_dex_view_form(void *save, u32 species, u32 *shiny)
{
    *shiny = 0;
    if (save == NULL || species == 0 || species > SPECIES_LAST) {
        return 0;
    }
    if (ZUKAN_SAVE_GetFormTableIndex(species) != 0xFFFFFFFFu) {
        const u32 base = ZUKAN_SAVE_GetFormBitBase((u16)species), n = ZUKAN_SAVE_GetFormCount(species);
        u32 k;

        for (k = 0; k < n; k++) {
            if (bit(save, VIEW_FORM, base + k)) {
                return k;
            }
            if (bit(save, VIEW_FORM + FORM_ROW, base + k)) {
                *shiny = 1;
                return k;
            }
        }
        return 0;
    }
    *shiny = shown(save, 2, species) | shown(save, 3, species);
    return 0;
}

u32 bw_dex_view_gender(void *save, u32 species)
{
    if (save == NULL || species == 0 || species > SPECIES_LAST) {
        return 0;
    }
    return shown(save, 1, species) | shown(save, 3, species);
}
