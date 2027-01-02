/*
 * patches: src/game/ov208/zukan_detail_area.c ZUKAN_DETAIL_AREA_LoadAreaEntryData
 *
 * symbols:
 *   ARC_UTIL_LoadHandleMemberWithSize 0x0204A39C arm
 *   ARC_TOOL_GetHandleFileCount 0x0204961C arm
 *   GFL_HEAP_Alloc 0x02030734 arm
 *
 * The Pokedex's area page of a species a mod adds.
 *
 * The page's data (a/1/7/8) has one member a species of the game's, 649.  For
 * a species past them the game asked its archive for a member that is not
 * there, which ends in its error screen: the game stood still for good, with
 * no picture and no key.  A mod that adds the members is read as before; with
 * none, the page says that the area is unknown, as it does for a Pokemon that
 * lives nowhere.  Otherwise the function is the game's own.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

#define AREA_MEMBER 0xF9u       /* the size of every member: a set for each season and more */

void *ARC_UTIL_LoadHandleMemberWithSize(void *narc, int fileID, int decompress, u32 heapID, u32 *out_size);
u16 ARC_TOOL_GetHandleFileCount(void *arc);
void *GFL_HEAP_Alloc(u16 heapId, u32 size, int clear, const char *site, u16 tag);

void *ZUKAN_DETAIL_AREA_LoadAreaEntryData(int entryId, int heapId, void *arcHandle)
{
    u32 out;
    u8 *none;

    if (entryId - 1 < (int)ARC_TOOL_GetHandleFileCount(arcHandle)) {
        return ARC_UTIL_LoadHandleMemberWithSize(arcHandle, entryId - 1, 0, (u32)heapId, &out);
    }
    /* ZukanDetailAreaEntry: allSeasons 0x00, noArea 0x01 */
    none = GFL_HEAP_Alloc((u16)heapId, AREA_MEMBER, 1, "zukan_detail_area.c", 0);
    none[0] = 1;
    none[1] = 1;
    return none;
}
