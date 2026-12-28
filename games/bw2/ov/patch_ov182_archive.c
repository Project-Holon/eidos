/*
 * patches: src/game/ov182/archive.c DWCi_ARClInit DWCi_ARClEnd DWCi_ARClReadEx
 * keeps declarations
 *
 * NINTENDO WFC SETTINGS keeps its pictures and texts in one file,
 * dwc/utility.bin, which is a file system of its own: the regions of its
 * name table and of its allocation table, then both, then the files.  The
 * game mounts it as an archive whose reads go to the cartridge at the
 * file's place in the ROM, and makes it the current directory.  The port
 * has no cartridge to read from (sdk/fs.c opens the player's extracted
 * files), so a read waited for the cartridge's registers for ever.  Here
 * the two tables are read from the file once, into the same memory, and a
 * file is found in them by its path and read from its place in the file.
 * What the screens get is the same: the file, unpacked when its name ends
 * in ".l", in the memory they ask for.
 *
 * symbols:
 *   DWCi_QUElFormEx  0x021BB9C8  thumb  ov182
 *   DWCi_QUElPopBack  0x021BBA38  thumb  ov182
 *   DWCi_HEAPlAllocEx  0x021BC4D8  thumb  ov182
 *   DWCi_HEAPlFree_  0x021BC4F0  thumb  ov182
 *   MemArchive  0x021C418C  data
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int BOOL;

typedef struct {
    u32 offset, length;
} Region;

/* The game's record (archive.c, MEMARCHIVE); its archive object is not used here. */
typedef struct {
    u8 *table;                  /* the name table, then the allocation table */
    void *file[32];
    void *queue;
    u32 archive[0x5C / 4];
    u16 lockId;
} MemArchiveWork;

typedef struct {
    u32 words[32];              /* FSFile (sdk/fs.h, BW_FSFILE_SIZE) */
} File;

extern MemArchiveWork *MemArchive;

void *DWCi_QUElFormEx(long size, void *data, long dataSize);
void *DWCi_QUElPopBack(void *queue);
void *DWCi_HEAPlAllocEx(unsigned long size, int alignment);
void DWCi_HEAPlFree_(void **mem);
void OS_Terminate(void);
void FS_InitFile(void *file);
BOOL FS_OpenFile(void *file, const char *path);
BOOL FS_SeekFile(void *file, int offset, int origin);
int FS_ReadFile(void *file, void *dst, int len);
BOOL FS_CloseFile(void *file);
void MI_UncompressLZ8(const void *src, void *dst);

#define UTILITY "rom:/dwc/utility.bin"

static Region s_names, s_places;

static u32 word_at(const u8 *p)
{
    return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

/* The file a path names, from the archive's root: 1 and where it lies in utility.bin, or 0. */
static int find(const char *path, u32 *start, u32 *end)
{
    const u8 *names = MemArchive->table, *places = names + s_names.length;
    const char *c;
    u32 dir = 0;

    for (c = path; *c != '\0'; c++) {       /* ("NAME:/": the archive's own name) */
        if (*c == ':') {
            path = c + 1;
            break;
        }
    }
    for (;;) {
        const u8 *p;
        u32 id;
        int len = 0, found = 0;

        while (*path == '/') {
            path++;
        }
        while (path[len] != '\0' && path[len] != '/') {
            len++;
        }
        if (len == 0) {
            return 0;
        }
        p = names + word_at(names + 8u * dir);
        id = names[8u * dir + 4u] | (u32)names[8u * dir + 5u] << 8;
        while (*p != 0u && !found) {
            const int n = *p & 0x7F, is_dir = *p >> 7;
            int i = 0;

            while (i < n && n == len && lower(p[1 + i]) == lower((u8)path[i])) {
                i++;
            }
            found = n == len && i == n && is_dir == (path[len] == '/');
            if (found && !is_dir) {
                *start = word_at(places + 8u * id);
                *end = word_at(places + 8u * id + 4u);
                return 8u * id + 8u <= s_places.length;
            }
            if (found) {
                dir = (p[1 + n] | (u32)p[2 + n] << 8) & 0xFFFu;
            }
            id += !is_dir;
            p += 1 + n + (is_dir ? 2 : 0);
        }
        if (!found) {
            return 0;
        }
        path += len;
    }
}

void DWCi_ARClInit(void)
{
    File file;

    MemArchive = DWCi_HEAPlAllocEx(sizeof *MemArchive, 4);
    FS_InitFile(&file);
    if (!FS_OpenFile(&file, UTILITY)) {
        OS_Terminate();
    }
    FS_ReadFile(&file, &s_names, sizeof s_names);
    FS_ReadFile(&file, &s_places, sizeof s_places);
    /* (the size FS_LoadArchiveTables asks for, so that the screens' heap is as full as on the DS) */
    MemArchive->table = DWCi_HEAPlAllocEx((s_names.length + s_places.length + 32u + 31u) & ~31u, 4);
    FS_SeekFile(&file, (int)s_names.offset, 0);
    FS_ReadFile(&file, MemArchive->table, (int)s_names.length);
    FS_SeekFile(&file, (int)s_places.offset, 0);
    FS_ReadFile(&file, MemArchive->table + s_names.length, (int)s_places.length);
    FS_CloseFile(&file);
    MemArchive->queue = DWCi_QUElFormEx(32, MemArchive->file, 4);
}

void DWCi_ARClEnd(void)
{
    DWCi_HEAPlFree_((void **)&MemArchive->table);
    MemArchive->table = 0;
    DWCi_HEAPlFree_((void **)&MemArchive);
}

void *DWCi_ARClReadEx(char *path, unsigned long *size, int alignment)
{
    File file;
    u32 start = 0, end = 0, len, n = 0;
    int packed;
    void *buf, *out;

    DWCi_QUElPopBack(MemArchive->queue);
    FS_InitFile(&file);
    if (!find(path, &start, &end) || end < start || !FS_OpenFile(&file, UTILITY)) {
        OS_Terminate();
    }
    len = end - start;
    while (path[n] != '\0') {
        n++;
    }
    packed = n >= 2u && path[n - 2u] == '.' && path[n - 1u] == 'l';
    buf = DWCi_HEAPlAllocEx(len, packed ? -4 : alignment);
    FS_SeekFile(&file, (int)start, 0);
    FS_ReadFile(&file, buf, (int)len);
    FS_CloseFile(&file);
    if (packed) {
        len = word_at(buf) >> 8;
        out = DWCi_HEAPlAllocEx(len, alignment);
        MI_UncompressLZ8(buf, out);
        DWCi_HEAPlFree_(&buf);
        buf = out;
    }
    if (size != 0) {
        *size = len;
    }
    return buf;
}
