/* roamer.c -- a roamer's record, for encounter.wild.  Black sets a field with
 * MOVE_POKEMON_SAVE_SetEntryField; Black 2 and White 2 fill the record in one
 * go and have no such function.  The record is MovePokemonEntry
 * (src/game/arm9/move_pokemon_save.c), the same in all four games. */
#include <stdint.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

struct MovePokemonEntry;
void bw2_roamer_set(struct MovePokemonEntry *entry, u32 field, u32 value);

/* The fields' numbers are MOVE_POKEMON_SAVE_GetEntryField's. */
void bw2_roamer_set(struct MovePokemonEntry *entry, u32 field, u32 value)
{
    u8 *p = (u8 *)entry;

    if (field == 4u) {          /* species */
        u16 species = (u16)value;

        memcpy(p + 0x0C, &species, 2);
    } else if (field == 6u) {   /* level */
        p[0x10] = (u8)value;
    }
}
