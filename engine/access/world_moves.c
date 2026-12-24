/*
 * engine/access/world_moves.c -- the moves that open a way on the map: their
 * names in the game's words, and whether anybody in the party knows them; and
 * the caves that are dark until one of them is used.
 */
#include <stdint.h>
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "menus_parts.h"
#include "nav.h"
#include "offsets.h"

#define WEAK __attribute__((weak))

extern void *GAME_DATA_GetMyParty(const void *gd) WEAK;
extern u32   POKEPARTY_GetCount(const void *party) WEAK;
extern void *POKEPARTY_GetMember(void *party, u32 pos) WEAK;
extern u32   POKE_TOOL_GetPartyValue(void *mon, u32 param, uintptr_t arg) WEAK;

#define PARAM_EGG   0x4Cu
#define PARAM_MOVE  0x36u           /* the first of four */

const char *acc_world_field_move(int kind, int *known)
{
    static const u16 move[] = { [ACC_MOVE_SURF] = 57, [ACC_MOVE_WATERFALL] = 127, [ACC_MOVE_STRENGTH] = 70, [ACC_MOVE_CUT] = 15, [ACC_MOVE_FLASH] = 148, [ACC_MOVE_DIVE] = 291 };
    void *gd = acc_game_data();
    void *party = gd != NULL && GAME_DATA_GetMyParty != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    u32 i, k;

    *known = 0;
    if (kind < 0 || kind >= (int)(sizeof move / sizeof move[0])) {
        return "";
    }
    if (party != NULL && POKEPARTY_GetCount != NULL && POKEPARTY_GetMember != NULL && POKE_TOOL_GetPartyValue != NULL) {
        for (i = 0; i < POKEPARTY_GetCount(party) && i < 6u; i++) {
            void *mon = POKEPARTY_GetMember(party, i);

            for (k = 0; k < 4u && POKE_TOOL_GetPartyValue(mon, PARAM_EGG, 0) == 0u; k++) {
                *known |= POKE_TOOL_GetPartyValue(mon, PARAM_MOVE + k, 0) == move[kind];
            }
        }
    }
    return menu_move_name(move[kind]);
}

/*
 * Six caves are dark (a/1/4/9: Wellspring Cave's lower floor, Mistralton Cave,
 * Challenger's Cave).  The game lays a mask over the picture with a hole of size 3
 * (FIELD_FLASH_CmdInit), after Flash one of 10.6: about a tile and a half around
 * the player, that is the eight tiles beside them.
 */
int acc_world_dark(void)
{
    const u8 *field = (const u8 *)ui_game_field(), *eff = field != NULL ? (const u8 *)rdp(field, FIELD_MAPEFF) : NULL;
    const u8 *flash = eff != NULL ? (const u8 *)rdp(eff, 0) : NULL;

    return flash != NULL && rd16(flash, FLASH_STATE) == 1u;
}

int acc_world_unseen(const AccThing *t)
{
    AccPlayer p;
    int dx, dz;

    if (!acc_world_dark() || t->key == ACC_KEY_HIDDEN || !acc_world_player(&p)) {
        return 0;                   /* (the Dowsing Machine has a screen of its own) */
    }
    if (t->hops > 0 || t->nowhere || !ACC_SAME_MAP(t->at.map, p.at.map)) {
        return 1;
    }
    dx = p.at.x < t->at.x ? t->at.x - p.at.x : p.at.x >= t->at.x + t->w ? p.at.x - (t->at.x + t->w - 1) : 0;
    dz = p.at.z < t->at.z ? t->at.z - p.at.z : p.at.z >= t->at.z + t->d ? p.at.z - (t->at.z + t->d - 1) : 0;
    return dx > 1 || dz > 1;
}
