/*
 * engine/ui/species.c -- a species' name and types, for every page (kit.h).
 */

#include <stdlib.h>

#include "kit.h"
#include "assets.h"
#include "game_text.h"

#define BANK_SPECIES 0x46       /* line = species */
#define BANK_TYPES   199        /* line = type    */

int ui_species_name(int species, char *out, int cap)
{
    return ui_bank_text(2, BANK_SPECIES, (u32)species, out, cap, 0, NULL);
}

int ui_type_game_name(int type, char *out, int cap)
{
    return ui_bank_text(2, BANK_TYPES, (u32)type, out, cap, 0, NULL);
}

void ui_species_types(int species, int *t1, int *t2)
{
    ui_species_form_types(species, 0, t1, t2);
}

/* (a form's types are its own stats record's, as the game's
 * POKE_PERSONAL_Create reads them: formStatsIndex + form - 1 when the
 * species has one, else the species') */
void ui_species_form_types(int species, int form, int *t1, int *t2)
{
    u32 size = 0;
    u8 *p = ui_arc_member(UI_ARC_PERSONAL, (u32)species, &size);

    if (form != 0 && p != NULL && size >= 0x21) {
        u32 stats = (u32)p[0x1C] | (u32)p[0x1D] << 8;

        if (stats != 0 && (u32)form < p[0x20]) {
            free(p);
            p = ui_arc_member(UI_ARC_PERSONAL, stats + (u32)form - 1u, &size);
        }
    }
    *t1 = *t2 = UI_TYPE_UNKNOWN;
    if (p != NULL && size >= 8) {
        /* the personal data numbers the types without the "???" gap */
        *t1 = p[6];
        *t2 = p[7];
    }
    free(p);
}
