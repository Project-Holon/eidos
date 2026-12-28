/*
 * patches: src/game/ov182/archive.c DWCi_ARClInit DWCi_ARClEnd DWCi_ARClReadEx
 * keeps declarations
 *
 * games/bw2/ov/patch_ov182_archive.c says what it is; White 2's addresses.
 *
 * symbols:
 *   DWCi_QUElFormEx  0x021BBA08  thumb  ov182
 *   DWCi_QUElPopBack  0x021BBA78  thumb  ov182
 *   DWCi_HEAPlAllocEx  0x021BC518  thumb  ov182
 *   DWCi_HEAPlFree_  0x021BC530  thumb  ov182
 *   MemArchive  0x021C41CC  data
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
