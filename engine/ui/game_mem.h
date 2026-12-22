/*
 * engine/ui/game_mem.h -- the numbers of the game's own records, read at a
 * DS byte offset.
 *
 * The interface shows what the game has in its memory.  Those records have
 * the DS's layout (four-byte pointers, the offsets of src/game's structs),
 * so a recipe reads them by offset and writes beside each offset which
 * struct and member it is.
 */

#ifndef EIDOS_ENGINE_UI_GAME_MEM_H
#define EIDOS_ENGINE_UI_GAME_MEM_H

#include <stdint.h>
#include <string.h>

#include "dsmem.h"
#include "types.h"

static inline u32 rd8(const void *p, u32 off)
{
    return *((const u8 *)p + off);
}

static inline u32 rd16(const void *p, u32 off)
{
    u16 v;

    memcpy(&v, (const u8 *)p + off, sizeof v);
    return v;
}

static inline u32 rd32(const void *p, u32 off)
{
    u32 v;

    memcpy(&v, (const u8 *)p + off, sizeof v);
    return v;
}

static inline int rds16(const void *p, u32 off)
{
    return (s16)rd16(p, off);
}

static inline int rds32(const void *p, u32 off)
{
    return (s32)rd32(p, off);
}

/* A pointer the record holds. */
static inline void *rdp(const void *p, u32 off)
{
    return (void *)(uintptr_t)rd32(p, off);
}

/* The same where the DS's memory may lie at another address than its own
 * (dsmem.h, bw_ds_identity: the unit tests' fixtures): the DS address is
 * looked up.  With four-byte host pointers a block of the game's heap can
 * also lie outside the DS's ranges, and is then its own address. */
static inline void *rdp_ds(const void *p, u32 off)
{
    const u32 address = rd32(p, off);
    void *host = address != 0 ? bw_ds_try_ptr(address) : NULL;

    return host != NULL || sizeof(void *) > 4 ? host : (void *)(uintptr_t)address;
}

static inline void wr32(void *p, u32 off, u32 v)
{
    memcpy((u8 *)p + off, &v, sizeof v);
}

/* The numbers of the game's files, the low byte first. */
static inline u32 le16(const u8 *p)
{
    return (u32)p[0] | (u32)p[1] << 8;
}

static inline u32 le32(const u8 *p)
{
    return le16(p) | le16(p + 2) << 16;
}

#endif /* EIDOS_ENGINE_UI_GAME_MEM_H */
