/*
 * patches: src/game/ov010/script_sys.c SCRIPT_SYS_LoadScriptFile
 * keeps declarations
 *
 * The load of a script file.  The port notes which file it is
 * (sdk/scene_walks.c): the scenes changed for wide screens go by the file
 * and the command's place in it.  The function is the game's own otherwise.
 *
 * symbols:
 *   ARC_UTIL_LoadMember  0x0204A1BC  arm
 */

typedef unsigned char u8;

extern void *ARC_UTIL_LoadMember(int archive, int member, int decompress, int heapId);
extern void eidos_scene_script_loaded(int file, const void *data);     /* sdk/scene_walks.c */

u8 *SCRIPT_SYS_LoadScriptFile(int fileId, int heapId)
{
    u8 *data = (u8 *)ARC_UTIL_LoadMember(0x39, fileId, 0, heapId);

    eidos_scene_script_loaded(fileId, data);
    return data;
}
