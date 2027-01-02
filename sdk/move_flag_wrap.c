/*
 * sdk/move_flag_wrap.c -- a move's flags as the game asks for them, with the
 * one a mod's rule gives the move that runs (`battle move_flag`,
 * sdk/battle_more.h), and its damage class, which is the chosen move's for a
 * Z-Move or a Max Move that took its place (sdk/battle_gimmick.h).  The linker turns the game's calls here (--wrap).
 */
#include "battle_gimmick.h"
#include "battle_more.h"

u32 __real_WAZA_TOOL_GetFlag(u32 move, u32 flag);

u32 __wrap_WAZA_TOOL_GetFlag(u32 move, u32 flag)
{
    u32 value;

    return bw_bm_move_flag(move, flag, &value) ? value : __real_WAZA_TOOL_GetFlag(move, flag);
}

int __real_WAZA_TOOL_GetDamageType(u16 move);

int __wrap_WAZA_TOOL_GetDamageType(u16 move)
{
    u32 cls = bw_bm_move_class(move);

    cls = cls != 0u ? cls : bw_gimmick_class_of(move);
    return cls != 0u ? (int)cls : __real_WAZA_TOOL_GetDamageType(move);
}
