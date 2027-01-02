/*
 * FLDMMDL_ObjCodeToTableIndex -- the row of an object code in a/0/4/8's
 * parameter table.  REIMPLEMENTATION, not a match: the game's own three
 * ranges (src/game/arm9/fldmmdl_save.c, matched), plus the port's private
 * codes for the other players' figures (engine/avatar/avatar_field.c).
 *
 * Each other player in the field is drawn in that player's own look
 * (engine/avatar/avatar.h).  The field keys a sprite's texture and palette
 * by object code, so every figure of one code shares them: a look of its
 * own needs a code of its own.  The port adds codes 0x3F00 and up, each a
 * copy of the walking player's row whose sprite is a copy of the walking
 * sprite (both added through the port's own file layer, sdk/vfs.h, root
 * ""); this function finds their rows after the game's last one.  With no
 * private code registered the answers are the game's own.
 *
 * The codes mods add (0x3000 to 0x3EFF, sdk/ow_sprites.h: a row a mod's
 * own a/0/4/8 appends, or an overworld.txt line) have rows after the
 * game's too, found by the code each row holds; a code no mod adds is the
 * game's fallback, row 10, as any other unknown code.
 */
#include "stubs.h"
#include "../sdk/game_numbers.h"
#include "../sdk/ow_sprites.h"

/* engine/avatar/avatar_field.c: where the private rows start and how many */
u32 g_bw_objcode_extra_base;
u32 g_bw_objcode_extra_count;

#define BW_OBJCODE_PRIVATE 0x3F00u

u32 FLDMMDL_ObjCodeToTableIndex(u32 x)
{
    if (x < GAME_OBJCODE_END_0) {
        return x;
    }
    if (x >= 0x1000u && x < GAME_OBJCODE_END_1000) {
        return (u16)(x - 0x1000u + GAME_OBJCODE_END_0);
    }
    if (x >= 0x2000u && x < GAME_OBJCODE_END_2000) {
        return (u16)(x - 0x2000u + (GAME_OBJCODE_END_1000 - 0x1000u) + GAME_OBJCODE_END_0);
    }
    if (x >= BW_OBJCODE_PRIVATE && x < BW_OBJCODE_PRIVATE + g_bw_objcode_extra_count) {
        return (u16)(g_bw_objcode_extra_base + (x - BW_OBJCODE_PRIVATE));
    }
    if (x >= BW_OW_MOD_CODE_FIRST && x <= BW_OW_MOD_CODE_LAST && bw_ow_mod_row(x) != 0xFFFFFFFFu) {
        return (u16)bw_ow_mod_row(x);
    }
    return 0xa;
}
