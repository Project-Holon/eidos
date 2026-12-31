/*
 * sdk/slot_calls.c -- the party record's two calls, for the stat
 * recalculation (POKE_TOOL_CalcParam).
 *
 * That function is built into the port's library, outside the link that gives
 * every other caller its slot (docs/mod-interface.md, section 2).
 * CMakeLists.txt names these two for its calls, so a mod's hook runs there too.
 */
#include "mod_slot.h"
#include "port.h"

extern u32 POKE_TOOL_GetPartyValue(void *pp, u32 id, u32 arg);
extern void POKE_TOOL_SetPartyValue(void *pp, u32 id, u32 value);

u32 bw_slot_call_GetPartyValue(void *pp, u32 id, u32 arg)
{
    return ((u32 (*)(void *, u32, u32))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02017E1Cu, (void *)POKE_TOOL_GetPartyValue))(
        pp, id, arg);
}

void bw_slot_call_SetPartyValue(void *pp, u32 id, u32 value)
{
    ((void (*)(void *, u32, u32))bw_mod_slot_or(BW_MOD_REGION_ARM9, 0x02017E40u, (void *)POKE_TOOL_SetPartyValue))(
        pp, id, value);
}
