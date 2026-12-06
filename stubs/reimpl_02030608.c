/*
 * sub_02030608 -- build the heap environment or stop.  REIMPLEMENTATION of
 * aletheia's EXACT src/matched/arm9/sub_02030608.c, for the reason
 * stubs/reimpl_0203064C.c gives: a register-forwarded argument.
 *
 * The matched source is
 *
 *     void sub_02030608(u32 a, u32 b, u32 c)
 *     {
 *         int ok = sub_0202FC48(a, b, c);
 *         sub_02086580(0);                  OS_GetArenaLo, result unused
 *         sub_0208656C(0);                  OS_GetArenaHi, result unused
 *         if (ok != 0) return;
 *         sub_02088234(sub_02030524());     OS_Terminate
 *     }
 *
 * while its caller passes four arguments (src/matched/arm9/sub_0200545C.c:
 * `(d_0209D8B0, 2, 0xAD, 0)`, the resource table, the heap count, the id
 * count and an extra reservation) and the constructor
 * (src/matched/arm9/sub_0202FC48.c) takes four: the fourth reaches it in r3,
 * which nothing in between writes.  On the host it is said out loud; an
 * indeterminate fourth argument would carve that many bytes off arena 0
 * before the heaps.  cmake/boot.cmake lists the matched file as replaced.
 *
 * One addition: room for the two more map blocks the one-screen layout
 * loads on wide screens (sdk/map_edges.c).  Heap 1, which the field heap
 * is carved from, grows by that room.  The game's heaps leave about 150 KB
 * of arena 0 free, short of it, so arena 0 first reaches up to 0x023FF000
 * instead of 0x023E0000.  On the DS that 124 KB is the ARM7's part of main
 * RAM, which the port does not run; it stops short of the last 4 KB, the
 * mirror of the system area.  All of it stays in the 4 MB the NTR sees,
 * where the port's checks for a game pointer (bw_ds_game_ptr) look.  Only
 * when the heaps still fit is the room taken; map_edges hears whether it
 * was, and otherwise keeps the game's 2 x 2 window.
 */

#include "stubs.h"
#include "dsmem.h"

/* The resource record sub_0202FC48 reads, per heap (sdk/game_globals.c). */
struct BwEnvRes {
    u32 size;
    u32 unk_04;
};

int   sub_0202FC48(const struct BwEnvRes *res, u16 count, u16 idCount, u32 extra);
void *OS_GetArenaLo(u32 id);
void *OS_GetArenaHi(u32 id);
void  OS_SetArenaHi(u32 id, void *hi);
int   OS_IsRunOnTwl(void);
u16   sub_02030524(void);
void  OS_Terminate(void);
void  sub_02030608(const struct BwEnvRes *res, u32 count, u32 idCount, u32 extra);
/* sdk/map_edges.c: the room of the two more map blocks, and whether heap 1 has it */
unsigned eidos_map_edges_game_heap(void);
void     eidos_map_edges_grant(int granted);

#define ARENA_HI_NTR   0x023E0000u      /* arena 0's end on the NTR (OS_GetInitArenaHi) */
#define ARENA_HI_MORE  0x023FF000u      /* ... with the ARM7's part, short of the system area's mirror */

/* What the constructor takes from arena 0 (sdk/game_globals.c bw_heap_init_sizes, and 0x100 for alignment). */
static u32 heaps_need(const struct BwEnvRes *res, u32 count, u32 idCount, u32 extra)
{
    u32 spares = count + 0x18u, ids = idCount < spares ? spares : idCount, total, i;

    total = spares * 16u + ((ids + 3u) & ~3u) + extra + 0x100u;
    for (i = 0; i < count; i++) {
        total += (res[i].size + 3u) & ~3u;
    }
    return total;
}

void sub_02030608(const struct BwEnvRes *res, u32 count, u32 idCount, u32 extra)
{
    struct BwEnvRes grown[4];
    const struct BwEnvRes *use = res;
    u32 more = eidos_map_edges_game_heap();
    int ok;

    if (more != 0u && count >= 2u && count <= 4u && !OS_IsRunOnTwl()
        && OS_GetArenaHi(0) == bw_ds_try_ptr(ARENA_HI_NTR) && bw_ds_try_ptr(ARENA_HI_MORE) != NULL) {
        u32 i;

        for (i = 0; i < count; i++) {
            grown[i] = res[i];
        }
        grown[1].size += more;
        if ((u32)((char *)bw_ds_try_ptr(ARENA_HI_MORE) - (char *)OS_GetArenaLo(0))
            >= heaps_need(grown, count, idCount, extra)) {
            OS_SetArenaHi(0, bw_ds_try_ptr(ARENA_HI_MORE));
            use = grown;
        }
    }
    ok = sub_0202FC48(use, (u16)count, (u16)idCount, extra);
    eidos_map_edges_grant(ok != 0 && use == grown);
    (void)OS_GetArenaLo(0);
    (void)OS_GetArenaHi(0);
    if (ok != 0) {
        return;
    }
    (void)sub_02030524();
    OS_Terminate();
}
