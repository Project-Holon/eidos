/*
 * games/bw2/heap_room.c -- room for the two more map blocks that a wide window
 * needs (sdk/map_edges.c), as stubs/reimpl_02030608.c makes it for Black: heap 1,
 * which the field's heap is carved from, grows by it.  Arena 0 reaches up to
 * 0x023FF000 for that, over the ARM7's part of main RAM, which the port does not
 * run.  When the heaps do not fit the game's own sizes stay, and with them its
 * window of 2 x 2 blocks.
 *
 * It wraps GFL_HEAP_Init (arm9/gfl_heap.c), which GFL_USE_InitSystem calls once.
 *
 * And it says which heap was too small when the game stops for want of memory:
 * the game's own report (GFL_HEAP_ReportOutOfMemory) prints nothing.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "types.h"
#include "dsmem.h"

typedef struct HeapSpec { u32 size, unused; } HeapSpec;

void     __real_GFL_HEAP_Init(void *specs, u32 staticCount, u32 heapIdCount, u32 extraSize);
void     __wrap_GFL_HEAP_Init(void *specs, u32 staticCount, u32 heapIdCount, u32 extraSize);
extern void *OS_GetArenaLo(u32 id);
extern void *OS_GetArenaHi(u32 id);
extern void  OS_SetArenaHi(u32 id, void *hi);
extern int   OS_IsRunOnTwl(void);
unsigned eidos_map_edges_game_heap(void);       /* sdk/map_edges.c */
void     eidos_map_edges_grant(int granted);

#define ARENA_HI_NTR   0x023E0000u      /* arena 0's end on the NTR (OS_GetInitArenaHi) */
#define ARENA_HI_MORE  0x023FF000u      /* ... with the ARM7's part, short of the system area's mirror */
#define SPARE_RECORDS  0x18u            /* GFL_HEAP_InitManager: records of 16 bytes besides the fixed heaps' */

/* What GFL_HEAP_InitManager takes from arena 0. */
static u32 heaps_need(const HeapSpec *spec, u32 count, u32 ids, u32 extra)
{
    const u32 records = count + SPARE_RECORDS;
    u32 total, i;

    ids = ids < records ? records : ids;
    total = records * 16u + ((ids + 3u) & ~3u) + extra + 0x100u;
    for (i = 0; i < count; i++) {
        total += (spec[i].size + 3u) & ~3u;
    }
    return total;
}

void __wrap_GFL_HEAP_Init(void *specs, u32 staticCount, u32 heapIdCount, u32 extraSize)
{
    HeapSpec grown[4];
    const u32 more = eidos_map_edges_game_heap();
    void *hi = bw_ds_try_ptr(ARENA_HI_MORE);
    int granted = 0;
    u32 i;

    if (more != 0u && staticCount >= 2u && staticCount <= 4u && !OS_IsRunOnTwl() && hi != NULL
        && OS_GetArenaHi(0) == bw_ds_try_ptr(ARENA_HI_NTR)) {
        for (i = 0; i < staticCount; i++) {
            grown[i] = ((const HeapSpec *)specs)[i];
        }
        grown[1].size += more;
        granted = (u32)((char *)hi - (char *)OS_GetArenaLo(0)) >= heaps_need(grown, staticCount, heapIdCount, extraSize);
    }
    if (granted) {
        OS_SetArenaHi(0, hi);
    }
    eidos_map_edges_grant(granted);
    __real_GFL_HEAP_Init(granted ? (void *)grown : specs, staticCount, heapIdCount, extraSize);
}

void *__real_GFL_HEAP_AllocMemory(u32 heapId, u32 size);
void *__wrap_GFL_HEAP_AllocMemory(u32 heapId, u32 size);
void  __real_GFL_HEAP_CreateChildHeap(u16 parent, u16 heapId, u32 size);
void  __wrap_GFL_HEAP_CreateChildHeap(u16 parent, u16 heapId, u32 size);
extern u32 GFL_HEAP_GetTotalFreeSizeChecked(u32 heapId);
extern u16 GFL_HEAP_GetLastError(void);

void *__wrap_GFL_HEAP_AllocMemory(u32 heapId, u32 size)
{
    void *p = __real_GFL_HEAP_AllocMemory(heapId, size);

    if (p == NULL) {
        const u32 error = GFL_HEAP_GetLastError();      /* 3: no room; else there is no such heap */

        fprintf(stderr, "eidos: heap 0x%X: no room for 0x%X bytes (error %u, 0x%X free)\n", (unsigned)heapId,
                (unsigned)size, (unsigned)error, error == 3u ? (unsigned)GFL_HEAP_GetTotalFreeSizeChecked(heapId & 0x7FFFu) : 0u);
    }
    return p;
}

void __wrap_GFL_HEAP_CreateChildHeap(u16 parent, u16 heapId, u32 size)
{
    const u32 room = GFL_HEAP_GetTotalFreeSizeChecked(parent & 0x7FFFu);

    if (room < size) {
        fprintf(stderr, "eidos: heap 0x%X of 0x%X bytes does not fit in heap 0x%X (0x%X free)\n", (unsigned)heapId,
                (unsigned)size, (unsigned)parent, (unsigned)room);
    }
    __real_GFL_HEAP_CreateChildHeap(parent, heapId, size);
}
