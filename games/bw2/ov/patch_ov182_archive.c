/*
 * patches: src/game/ov182/archive.c DWCi_ARClInit DWCi_ARClEnd DWCi_ARClReadEx
 * keeps declarations
 *
 * The files of the WFC settings, read from the player's own extracted files:
 * games/bw2/wfc_archive.h says how.
 *
 * symbols:
 *   DWCi_QUElFormEx  0x021BB9C8  thumb  ov182
 *   DWCi_QUElPopBack  0x021BBA38  thumb  ov182
 *   DWCi_HEAPlAllocEx  0x021BC4D8  thumb  ov182
 *   DWCi_HEAPlFree_  0x021BC4F0  thumb  ov182
 *   MemArchive  0x021C418C  data
 */
#include "../wfc_archive.h"

void DWCi_ARClInit(void)
{
    wfc_files_open();
}

void DWCi_ARClEnd(void)
{
    wfc_files_close();
}

void *DWCi_ARClReadEx(char *path, unsigned long *size, int alignment)
{
    return wfc_file_read(path, size, alignment);
}
