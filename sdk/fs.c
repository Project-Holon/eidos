/*
 * sdk/fs.c -- the FS module shim: the SDK's ROM file system onto the
 * host's stdio and the extracted tree.
 *
 * Why a shim and not the matched library.  aletheia matches all of TwlSDK's
 * libfs, but every path through it ends in the cartridge: FS_Init builds the
 * ROM archive over CARD_ReadRom, the archive's FAT and FNT live in the ROM
 * image, and a read is a CARD transfer the ARM7 completes.  docs/boot.md's
 * rule puts anything that waits on the cartridge in a shim.  What the shim
 * keeps from the SDK is its surface, its return values and the state the
 * game can observe (the default DMA channel, the size of the table cache);
 * what it replaces is where the bytes come from: the files tools/ndsrom.py's
 * `extract` wrote, resolved through sdk/vfs.c (mod overlay first).
 *
 * The SDK names, from aletheia's layout/symbols_sdk.txt (libfs.TWL.HYB.a):
 *
 *     020788AC  FS_InitFile              02078B44  FS_SeekFile
 *     020788D8  FS_ConvertPathToFileID   02078B70  FS_ReadFile
 *     02078964  FS_OpenFileDirect        02078C18  FS_OpenFile
 *     020789A4  FS_OpenFileFast          02078C28  FS_GetLength (*)
 *     020789FC  FS_OpenFileEx            0207A5C8  FS_LoadArchiveTables
 *     02078A80  FS_CloseFile             0207A940  FS_CreateFileFromMemory
 *     02078A94  FS_GetFileLength         0207AC64  FS_SetDefaultDMA
 *     02078AEC  FS_GetFilePosition       0207AD04  FS_Init
 *
 * (*) 0x02078C28 is not in symbols_sdk.txt; src/matched/arm9/func_02020E08.c
 * names it FS_GetLength, the SDK's compatibility wrapper over
 * FS_GetFileLength, and its 12 bytes sit between FS_OpenFile (the wrapper
 * over FS_OpenFileEx) and FS_ChangeDir, the third wrapper.
 *
 * The matched callers spell each one either by its SDK name or as
 * func_<address>; both are defined, the address spelling as a one-line
 * forwarder, so there is one implementation.  The overlay half of libfs is
 * sdk/overlay.c.
 *
 * The object.  The game's FSFile is 0x48 bytes (the matched `struct
 * ArcFile` starts with u8 file[0x48]; func_02020E08's FSFile is u8[0x48]).
 * The shim owns those bytes and lays its own record into them, under two
 * constraints: at most 0x48 bytes, and no more than 4-byte alignment,
 * because the game's structs are 4-aligned and a host FILE * wants 8.  So
 * the record stores an *index* into a table of open host files, never a
 * pointer (docs/building.md, portability rule 5), and the same struct works at
 * either pointer width.
 *
 * What one record can stand for:
 *
 *   - a host file, whole (bw_fs_open, FS_OpenFile by path, FS_OpenFileFast
 *     by file id);
 *   - a window of one (FS_OpenFileDirect: the SDK opens a ROM range
 *     [top, bottom), which the FAT turns into a file id and an offset);
 *   - a host buffer (FS_CreateFileFromMemory);
 *   - an archive some mod changes member by member: the merged NARC
 *     sdk/vfs_narc.c builds, served from memory under every open path
 *     (by path, by file id, by ROM range), so the matched readers see one
 *     consistent archive.  The slot keeps the merge cache's handle, an
 *     index, and releases it on close.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "dsmem.h"
#include "fs.h"
#include "plat_thread.h"
#include "vfs.h"

#define BW_FS_MAGIC     0x42574653u  /* 'BWFS' */
#define BW_FS_NO_ID     0xFFFFFFFFu

typedef struct BwFsRecord {
    u32 magic;
    u32 slot;      /* 1-based index into the slot table; 0 means closed    */
    u32 pos;       /* current offset inside the window                     */
    u32 size;      /* window length in bytes                               */
    u32 base;      /* window start inside the host file or buffer          */
    u32 file_id;   /* NitroFS file id, or BW_FS_NO_ID                      */
    u32 reserved[(BW_FSFILE_SIZE / 4) - 6];
} BwFsRecord;

/* The whole point of the index-not-pointer choice; check it, do not hope. */
typedef char bw_fs_record_fits[(sizeof(BwFsRecord) == BW_FSFILE_SIZE) ? 1 : -1];

typedef struct BwFsSlot {
    FILE     *fp;    /* a host file, or NULL for a memory file  */
    const u8 *mem;   /* a host buffer, or NULL for a host file  */
    u32       vfs;   /* bw_vfs_acquire handle, 0 when not merged */
    int       used;
    int       at_ok; /* the host file stands at `at`: a read from there needs no seek */
    u32       at;
    u32       page;  /* the host file's number for the pages (page_id), 0: none */
    /* A whole archive opened by its NitroFS path: the path and the game's
     * record, so a mod's member change reaches the open file (mod API v6,
     * bw_fs_archive_swap).  NULL for a window or a memory file. */
    char       *rel;
    BwFsRecord *rec;
} BwFsSlot;

/* The open files.  The DS has no limit (an FSFile is the caller's memory),
 * and one screen can hold many archives open at once (the Pokedex entry
 * keeps 35 message banks and more graphics archives open), so the table
 * grows as files open; a slot is reused once its file closes.
 *
 * Two threads open files: the game's, and the job thread that builds a
 * battle's map (sdk/battle_view.c, bw_thread_start_beside).  The table
 * grows a block at a time and a block never moves, so a slot stays where it
 * is while the other thread opens files: the file's own thread reads and
 * closes it with no lock.  Taking a slot, giving it back and the walks over
 * every slot (the mod API's open archives) hold bw_shared_lock. */
#define SLOT_BLOCK  64u
#define SLOT_BLOCKS 64u             /* 4096 files open at once */
static BwFsSlot *g_block[SLOT_BLOCKS];
static u32 g_nslots;                /* the slots the blocks hold; only grows */

static BwFsSlot *slot_at(u32 i)
{
    return &g_block[i / SLOT_BLOCK][i % SLOT_BLOCK];
}

/* ------------------------------------------------------------------ */
/* Module state                                                         */
/* ------------------------------------------------------------------ */

static int g_fs_init;
static u32 g_default_dma = 0xFFFFFFFFu;   /* FS_DMA_NOT_USE until FS_Init */

u32 bw_fs_default_dma(void)
{
    return g_default_dma;
}

int bw_fs_initialised(void)
{
    return g_fs_init;
}

/*
 * The ROM archive object.  src/matched/arm9_sdk/dwc_startutilityex.c (the
 * matched FS_TryLoadTable, filed under the name libmatch gave it) passes
 * its address to FS_LoadArchiveTables; the SDK's fs_proc_rom.o names it
 * fsi_arc_rom.  The shim never reads it, so it is plain storage of the
 * SDK's size (FSArchive, 0x5C bytes; the next ARM9 object is sDispMode at
 * 0x02150E0C), defined here because the FS module is its owner.
 */
u32 d_02150DA8[0x5C / 4];

/* ------------------------------------------------------------------ */
/* The FAT and the FNT                                                  */
/* ------------------------------------------------------------------ */

static u8  *g_fat;
static u32  g_fat_size;
static u8  *g_fnt;
static u32  g_fnt_size;
static int  g_tables_tried;

static u8 *read_whole(const char *path, u32 *size_out)
{
    FILE *fp = fopen(path, "rb");
    long end;
    u8 *buf;

    *size_out = 0;
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0 || (end = ftell(fp)) <= 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    buf = (u8 *)malloc((size_t)end);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    if (fread(buf, 1, (size_t)end, fp) != (size_t)end) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    *size_out = (u32)end;
    return buf;
}

/* extract/data/.. is extract/: the same rule sdk/narc.c uses for arm9_dec.bin. */
static int sibling_of_data_root(char *out, size_t cap, const char *name)
{
    const char *root = bw_data_root();
    size_t n = strlen(root);

    if (n + strlen(name) + 2 > cap) {
        return -1;
    }
    memcpy(out, root, n + 1);
    while (n > 0 && out[n - 1] != '/' && out[n - 1] != '\\') {
        n--;
    }
    strcpy(out + n, name);
    return 0;
}

static void free_tables(void)
{
    free(g_fat);
    free(g_fnt);
    g_fat = NULL;
    g_fnt = NULL;
    g_fat_size = 0;
    g_fnt_size = 0;
}

static void load_tables(void)
{
    char path[1100];

    g_tables_tried = 1;
    if (sibling_of_data_root(path, sizeof(path), "fat.bin") == 0) {
        g_fat = read_whole(path, &g_fat_size);
    }
    if (sibling_of_data_root(path, sizeof(path), "fnt.bin") == 0) {
        g_fnt = read_whole(path, &g_fnt_size);
    }
    /* A FAT without an FNT (or the reverse) is no file system at all. */
    if (g_fat == NULL || g_fnt == NULL || g_fnt_size < 8) {
        free_tables();
    }
}

static int tables(void)
{
    if (!g_tables_tried) {
        load_tables();
    }
    return g_fat != NULL && g_fnt != NULL;
}

int bw_fs_set_tables(const void *fat, u32 fat_size, const void *fnt, u32 fnt_size)
{
    free_tables();
    if (fat == NULL && fnt == NULL) {
        g_tables_tried = 0;
        return 0;
    }
    g_tables_tried = 1;
    if (fat == NULL || fnt == NULL || fat_size == 0 || fnt_size < 8) {
        return -1;
    }
    g_fat = (u8 *)malloc(fat_size);
    g_fnt = (u8 *)malloc(fnt_size);
    if (g_fat == NULL || g_fnt == NULL) {
        free_tables();
        return -1;
    }
    memcpy(g_fat, fat, fat_size);
    memcpy(g_fnt, fnt, fnt_size);
    g_fat_size = fat_size;
    g_fnt_size = fnt_size;
    return 0;
}

int bw_fs_tables_available(void)
{
    return tables();
}

u32 bw_fs_file_count(void)
{
    return tables() ? g_fat_size / 8u : 0u;
}

static int fat_entry(u32 id, u32 *top, u32 *bottom)
{
    if (!tables() || id >= g_fat_size / 8u) {
        return -1;
    }
    *top = bw_rd32(g_fat + id * 8u);
    *bottom = bw_rd32(g_fat + id * 8u + 4u);
    return *bottom >= *top ? 0 : -1;
}

int bw_fs_file_extent(u32 file_id, u32 *top, u32 *bottom)
{
    return fat_entry(file_id, top, bottom);
}

/*
 * FNT layout.  The main table is one 8-byte entry per directory, directory
 * id 0xF000 + index: { u32 sub-table offset; u16 first file id; u16 parent
 * directory id (the root's holds the directory count) }.  A sub-table is a
 * run of entries, each a length byte then the name: 0x01..0x7F a file of
 * that name length, 0x81..0xFF a directory of length & 0x7F followed by its
 * u16 id, 0x00 the end.  Files in one sub-table take consecutive ids from
 * the directory's first file id.
 */
static u32 fnt_dir_count(void)
{
    u32 n = bw_rd16(g_fnt + 6);

    if (n == 0 || n > 0x1000u || n * 8u > g_fnt_size) {
        return 0;
    }
    return n;
}

typedef struct FntCursor {
    u32 off;       /* next entry                          */
    u32 file_id;   /* id the next file entry will carry   */
} FntCursor;

static int fnt_open_dir(u32 dir_index, FntCursor *c)
{
    if (dir_index >= fnt_dir_count()) {
        return -1;
    }
    c->off = bw_rd32(g_fnt + dir_index * 8u);
    c->file_id = bw_rd16(g_fnt + dir_index * 8u + 4u);
    return c->off < g_fnt_size ? 0 : -1;
}

/*
 * One sub-table entry.  Returns 1 with the entry, 0 at the end, -1 on a
 * malformed table.  *is_dir is set; *id is the file id or the directory id.
 */
static int fnt_next(FntCursor *c, const u8 **name, u32 *len, int *is_dir, u32 *id)
{
    u32 t;

    if (c->off >= g_fnt_size) {
        return -1;
    }
    t = g_fnt[c->off];
    if (t == 0) {
        return 0;
    }
    if (t == 0x80) {
        return -1;
    }
    *len = t & 0x7Fu;
    if (c->off + 1u + *len + ((t & 0x80u) ? 2u : 0u) > g_fnt_size) {
        return -1;
    }
    *name = g_fnt + c->off + 1u;
    if (t & 0x80u) {
        *is_dir = 1;
        *id = bw_rd16(g_fnt + c->off + 1u + *len);
        c->off += 1u + *len + 2u;
    } else {
        *is_dir = 0;
        *id = c->file_id++;
        c->off += 1u + *len;
    }
    return 1;
}

/* Parent directory index of directory `dir_index` (not the root). */
static u32 fnt_parent(u32 dir_index)
{
    return (u32)bw_rd16(g_fnt + dir_index * 8u + 6u) - 0xF000u;
}

/* Name of directory `dir_index` inside its parent, by scanning the parent. */
static int fnt_dir_name(u32 dir_index, const u8 **name, u32 *len)
{
    FntCursor c;
    int is_dir;
    u32 id;

    if (dir_index == 0 || dir_index >= fnt_dir_count()) {
        return -1;
    }
    if (fnt_open_dir(fnt_parent(dir_index), &c) != 0) {
        return -1;
    }
    while (fnt_next(&c, name, len, &is_dir, &id) == 1) {
        if (is_dir && id == 0xF000u + dir_index) {
            return 0;
        }
    }
    return -1;
}

/* Prepend `len` bytes of `s` (and a '/' after them unless `slash` is 0) to
 * the path being built backwards in out[*at..]. */
static int prepend(char *out, u32 *at, const u8 *s, u32 len, int slash)
{
    u32 need = len + (slash ? 1u : 0u);

    if (need > *at) {
        return -1;
    }
    if (slash) {
        out[--(*at)] = '/';
    }
    *at -= len;
    memcpy(out + *at, s, len);
    return 0;
}

int bw_fs_path_of_id(u32 file_id, char *out, size_t out_size)
{
    char buf[512];
    u32 at = (u32)sizeof(buf) - 1u;
    u32 ndirs;
    u32 d;

    if (!tables() || out_size == 0) {
        return -1;
    }
    buf[at] = '\0';
    ndirs = fnt_dir_count();
    for (d = 0; d < ndirs; d++) {
        FntCursor c;
        const u8 *name;
        u32 len;
        int is_dir;
        u32 id;
        int r;

        if (fnt_open_dir(d, &c) != 0) {
            return -1;
        }
        while ((r = fnt_next(&c, &name, &len, &is_dir, &id)) == 1) {
            u32 up = d;
            u32 guard = 0;

            if (is_dir || id != file_id) {
                continue;
            }
            if (prepend(buf, &at, name, len, 0) != 0) {
                return -1;
            }
            while (up != 0) {
                const u8 *dn;
                u32 dl;

                if (fnt_dir_name(up, &dn, &dl) != 0 ||
                    prepend(buf, &at, dn, dl, 1) != 0 || ++guard > ndirs) {
                    return -1;
                }
                up = fnt_parent(up);
            }
            if ((size_t)(sizeof(buf) - at) > out_size) {
                return -1;
            }
            memcpy(out, buf + at, sizeof(buf) - at);
            return 0;
        }
        if (r < 0) {
            return -1;
        }
    }
    return -1;
}

static int name_eq(const u8 *a, u32 alen, const char *b, u32 blen)
{
    u32 i;

    if (alen != blen) {
        return 0;
    }
    for (i = 0; i < alen; i++) {
        int x = a[i];
        int y = (u8)b[i];

        if (x >= 'A' && x <= 'Z') {
            x += 'a' - 'A';
        }
        if (y >= 'A' && y <= 'Z') {
            y += 'a' - 'A';
        }
        if (x != y) {
            return 0;
        }
    }
    return 1;
}

static int is_sep(char c)
{
    return c == '/' || c == '\\';
}

int bw_fs_id_of_path(const char *path, u32 *file_id)
{
    u32 dir = 0;            /* directory index, root = 0 */
    const char *p = path;

    if (path == NULL || !tables()) {
        return -1;
    }
    if (strncmp(p, "rom:", 4) == 0) {
        p += 4;
    }
    for (;;) {
        const char *seg;
        const char *q;
        u32 seglen;
        int last;
        FntCursor c;
        const u8 *name;
        u32 len;
        int is_dir;
        u32 id;
        int found = 0;

        while (is_sep(*p)) {
            p++;
        }
        if (*p == '\0') {
            return -1;           /* the path names a directory */
        }
        seg = p;
        while (*p != '\0' && !is_sep(*p)) {
            p++;
        }
        seglen = (u32)(p - seg);
        q = p;
        while (is_sep(*q)) {
            q++;
        }
        last = (*q == '\0');

        if (seglen == 1 && seg[0] == '.') {
            if (last) {
                return -1;
            }
            continue;
        }
        if (seglen == 2 && seg[0] == '.' && seg[1] == '.') {
            if (dir != 0) {
                dir = fnt_parent(dir);
            }
            if (last) {
                return -1;
            }
            continue;
        }
        if (fnt_open_dir(dir, &c) != 0) {
            return -1;
        }
        while (fnt_next(&c, &name, &len, &is_dir, &id) == 1) {
            if (!name_eq(name, len, seg, seglen)) {
                continue;
            }
            if (last && !is_dir) {
                *file_id = id;
                return 0;
            }
            if (!last && is_dir) {
                dir = id - 0xF000u;
                found = 1;
                break;
            }
        }
        if (!found) {
            return -1;
        }
    }
}

/* ------------------------------------------------------------------ */
/* The file object                                                     */
/* ------------------------------------------------------------------ */

static BwFsRecord *record_of(void *file)
{
    BwFsRecord *r = (BwFsRecord *)file;

    if (r == NULL || r->magic != BW_FS_MAGIC || r->slot == 0 ||
        r->slot > g_nslots || !slot_at(r->slot - 1)->used) {
        bw_panic("FS", 0, "operation on a file that is not open");
    }
    return r;
}

/* Take a free slot for an open file.  `vfs` (a bw_vfs_acquire handle) and
 * `rel` (a whole archive's NitroFS path, kept for a swap: NULL for a window
 * or a memory file) are set with the rest, so a walk over the slots on the
 * other thread never sees half a file. */
static int claim_slot(BwFsRecord *r, FILE *fp, const u8 *mem, u32 vfs, const char *rel,
                      u32 base, u32 size, u32 file_id)
{
    char *copy = NULL;
    BwFsSlot *s = NULL;
    u32 i;

    if (rel != NULL && (copy = (char *)malloc(strlen(rel) + 1)) != NULL) {
        strcpy(copy, rel);  /* (none: the file still reads; it only misses a later swap) */
    }
    bw_shared_lock();
    for (i = 0; s == NULL; i++) {
        if (i == g_nslots) {
            BwFsSlot *block;

            if (g_nslots / SLOT_BLOCK == SLOT_BLOCKS ||
                (block = (BwFsSlot *)calloc(SLOT_BLOCK, sizeof(*block))) == NULL) {
                break;
            }
            g_block[g_nslots / SLOT_BLOCK] = block;
            g_nslots += SLOT_BLOCK;
        }
        if (!slot_at(i)->used) {
            s = slot_at(i);
            s->fp = fp;
            s->mem = mem;
            s->vfs = vfs;
            s->rel = copy;
            s->rec = copy != NULL ? r : NULL;
            s->used = 1;
            s->at_ok = 0;
            s->page = 0;
            memset(r, 0, sizeof(*r));
            r->magic = BW_FS_MAGIC;
            r->slot = i + 1;
            r->size = size;
            r->base = base;
            r->file_id = file_id;
        }
    }
    bw_shared_unlock();
    if (s == NULL) {
        free(copy);
        return -1;
    }
    return 0;
}

/*
 * Small files of the game's own data, kept whole after their first read.
 *
 * A screen can open one of them every frame (the battle's experience bar
 * asks for the table of the levels' experience, a/0/1/7, for each picture),
 * and a console reads it from its SD card each time.  Only files under the
 * data folder: the game's data does not change while it runs.  A mod's
 * files can, and are opened each time.  An image is never freed, so a slot
 * may point at it (a slot with a buffer and no file).
 */
#define KEEP_MAX_FILE   0x10000u        /* a file of at most 64 KiB (a/0/1/6, the species' data, is 46) ... */
#define KEEP_MAX_BYTES  0x300000u       /* ... and 3 MiB of them */
#define KEEP_MAX        192u

typedef struct KeptFile {
    char *path;
    u32   hash;                 /* path_hash */
    u8   *data;
    u32   size;
} KeptFile;

static KeptFile g_kept[KEEP_MAX];
static u32 g_nkept, g_kept_bytes;

static u32 path_hash(const char *path)
{
    u32 h = 2166136261u;

    while (*path != '\0') {
        h = (h ^ (u8)*path++) * 16777619u;
    }
    return h;
}

static const u8 *kept_find(const char *path, u32 *size)
{
    const u32 hash = path_hash(path);
    const u8 *d = NULL;
    u32 i;

    bw_shared_lock();
    for (i = 0; i < g_nkept; i++) {
        if (g_kept[i].hash == hash && strcmp(g_kept[i].path, path) == 0) {
            d = g_kept[i].data;
            *size = g_kept[i].size;
            break;
        }
    }
    bw_shared_unlock();
    return d;
}

/*
 * The game's own data files stay open between uses.
 *
 * The game opens an archive for nearly every read and closes it again; a
 * battle that loads does that some hundred times, and on a console each open
 * costs about a millisecond.  A closed file waits here, and the next open of
 * the same path takes it (one user at a time: a second one opens its own).
 * Only files under the data folder, as for the kept ones above.
 */
#define OPEN_MAX_IDLE 48u

typedef struct OpenFile {
    char *path;
    FILE *fp;
    u32   end;                  /* its length */
    u32   tick;                 /* when it was last given back */
    u32   page;                 /* its number for the pages (page_id) */
    int   busy;
} OpenFile;

static OpenFile g_open[OPEN_MAX_IDLE];
static u32 g_open_tick;

/*
 * The pages of the game's files read last.
 *
 * The game reads an archive's member in three or four small reads with a
 * seek before each, and the C library throws its buffer away at a seek: each
 * of them was a read from a console's card.  Here a file of the data folder
 * (a table entry of open_add's, so never a mod's) is read by pages of 16 KB,
 * and the last ones read are kept.  A page's place is one of PAGE_WAYS, by
 * its file and number.  Another data folder drops them all (open_drop).
 */
#define PAGE_SIZE 16384u
#define PAGE_SETS 64u
#define PAGE_WAYS 4u
#define PAGE_BIG  65536u                /* a read from here on is not kept */

static struct FsPage {
    u32 id, no, len, tick;              /* id 0: empty */
    int busy;                           /* being read */
} *g_page;                              /* PAGE_SETS * PAGE_WAYS of them (pages_ready) */
static u8 *g_page_mem;                  /* a PAGE_SIZE for each */
static u32 g_page_tick;
#define PAGE_PATHS 1024u
static struct PagePath { char *path; u32 hash; } *g_page_path;     /* PAGE_PATHS */
static u32 g_page_npath;

#if defined(__vita__)
/* The Vita's C library asks the card for 1 KB at a time, however much is read:
 * read past it.  (The bytes go through our own memory: the system may not
 * write to every place the game reads to.) */
#include <unistd.h>
extern ssize_t pread(int fd, void *to, size_t n, off_t at);    /* (hidden from a strict C99 file) */
extern int fileno(FILE *f);

static u8 *g_page_big;                  /* PAGE_BIG */
static BwMutex *g_page_mx;              /* its user */

static s32 card_read(FILE *fp, void *dst, u32 len, u32 at)
{
    u32 got = 0;

    while (got < len) {
        const ssize_t n = pread(fileno(fp), (u8 *)dst + got, len - got, (off_t)(at + got));

        if (n <= 0) {
            if (n < 0 && got == 0u) {
                return -1;
            }
            break;
        }
        got += (u32)n;
    }
    return (s32)got;
}

static s32 big_read(FILE *fp, void *dst, u32 len, u32 at)
{
    s32 got;

    (void)len;
    bw_mutex_lock(g_page_mx);
    got = card_read(fp, g_page_big, PAGE_BIG, at);
    if (got > 0) {
        memcpy(dst, g_page_big, (size_t)got);
    }
    bw_mutex_unlock(g_page_mx);
    return got;
}

static int big_ready(void)
{
    g_page_big = (u8 *)malloc(PAGE_BIG);
    g_page_mx = bw_mutex_create();
    return g_page_big != NULL && g_page_mx != NULL;
}
#else
static s32 card_read(FILE *fp, void *dst, u32 len, u32 at)
{
    return fseek(fp, (long)at, SEEK_SET) != 0 ? -1 : (s32)fread(dst, 1, len, fp);
}

#define big_read(fp, dst, len, at) card_read(fp, dst, len, at)
#define big_ready() 1
#endif

/* The memory of all that, taken once; 0: none, the files are read as they come. */
static int pages_ready(void)
{
    g_page = (struct FsPage *)calloc(PAGE_SETS * PAGE_WAYS, sizeof *g_page);
    g_page_path = (struct PagePath *)calloc(PAGE_PATHS, sizeof *g_page_path);
    g_page_mem = (u8 *)malloc(PAGE_SETS * PAGE_WAYS * PAGE_SIZE);
    if (g_page != NULL && g_page_path != NULL && g_page_mem != NULL && big_ready()) {
        return 1;
    }
    free(g_page);
    free(g_page_path);
    free(g_page_mem);
    g_page = NULL;
    g_page_path = NULL;
    g_page_mem = NULL;
    return 0;
}

/* A path's number, the same whenever it is opened; 0: none.  (The lock held.) */
static u32 page_id(const char *path)
{
    static int on = -1;
    const u32 hash = path_hash(path);
    const struct PagePath *known;
    char *copy;
    u32 i;

    if (on < 0) {
        on = !(getenv("EIDOS_NO_FILE_PAGES") != NULL && getenv("EIDOS_NO_FILE_PAGES")[0] == '1') && pages_ready();
    }
    if (!on) {
        return 0;
    }
    known = g_page_path;
    for (i = 0; i < g_page_npath; i++) {
        if (known[i].hash == hash && strcmp(known[i].path, path) == 0) {
            return i + 1u;
        }
    }
    if (g_page_npath == PAGE_PATHS
        || (copy = (char *)malloc(strlen(path) + 1)) == NULL) {
        return 0;
    }
    strcpy(copy, path);
    g_page_path[g_page_npath].path = copy;
    g_page_path[g_page_npath].hash = hash;
    return ++g_page_npath;
}

/* `len` bytes at `at` of the file fp, numbered id: how many were read; -1
 * (nothing read): the caller reads by itself.  (fp is the caller's alone, and
 * stands anywhere afterwards.) */
static s32 page_read(u32 id, FILE *fp, u32 at, u8 *dst, u32 len)
{
    u32 done = 0;

    while (done < len) {
        const u32 pos = at + done, no = pos / PAGE_SIZE, off = pos % PAGE_SIZE;
        const u32 set = (id * 37u + no) % PAGE_SETS * PAGE_WAYS;
        struct FsPage *p = NULL, *old = NULL;
        u32 i, n, size;
        s32 got;

        if (len - done >= PAGE_BIG) {
            got = big_read(fp, dst + done, len - done, pos);
            if (got <= 0) {
                return done != 0u ? (s32)done : got;
            }
            done += (u32)got;
            continue;
        }
        bw_shared_lock();
        for (i = set; i < set + PAGE_WAYS; i++) {
            struct FsPage *q = &g_page[i];

            if (q->busy) {
                continue;
            }
            if (q->id == id && q->no == no) {
                p = q;
                break;
            }
            if (old == NULL || (old->id != 0u && (q->id == 0u || q->tick < old->tick))) {
                old = q;
            }
        }
        if (p == NULL) {
            if (old == NULL) {
                bw_shared_unlock();
                return done != 0u ? (s32)done : -1;
            }
            p = old;
            p->busy = 1;
            p->id = 0;
            bw_shared_unlock();
            got = card_read(fp, g_page_mem + (size_t)(p - g_page) * PAGE_SIZE, PAGE_SIZE, no * PAGE_SIZE);
            bw_shared_lock();
            p->busy = 0;
            if (got < 0) {
                bw_shared_unlock();
                return done != 0u ? (s32)done : -1;
            }
            /* (a page cut short by a failed read is not kept) */
            n = len - done < PAGE_SIZE - off ? len - done : PAGE_SIZE - off;
            p->id = (u32)got >= off + n ? id : 0u;
            p->no = no;
            p->len = (u32)got;
        }
        p->tick = ++g_page_tick;
        size = p->len > off ? p->len - off : 0u;
        n = len - done < size ? len - done : size;
        memcpy(dst + done, g_page_mem + (size_t)(p - g_page) * PAGE_SIZE + off, n);
        bw_shared_unlock();
        if (n == 0u) {
            break;                      /* the file's end */
        }
        done += n;
    }
    return (s32)done;
}

/* The first open after a change of the data folder: the files that wait open are
 * closed (Windows holds a folder with an open file in it) and the pages go. */
static void open_drop(void)
{
    static u32 gen;
    FILE *old[OPEN_MAX_IDLE];
    u32 i, n = 0;

    bw_shared_lock();
    if (gen != bw_data_generation()) {
        gen = bw_data_generation();
        for (i = 0; i < OPEN_MAX_IDLE; i++) {
            OpenFile *o = &g_open[i];

            if (o->fp != NULL && !o->busy) {
                old[n++] = o->fp;
                free(o->path);
                memset(o, 0, sizeof *o);
            }
        }
        for (i = 0; g_page != NULL && i < PAGE_SETS * PAGE_WAYS; i++) {
            g_page[i].id = 0;
        }
    }
    bw_shared_unlock();
    for (i = 0; i < n; i++) {
        fclose(old[i]);
    }
}

/* A waiting file of this path, its length and its number; NULL: none. */
static FILE *open_take(const char *path, u32 *end, u32 *page)
{
    FILE *fp = NULL;
    u32 i;

    bw_shared_lock();
    for (i = 0; i < OPEN_MAX_IDLE && fp == NULL; i++) {
        OpenFile *o = &g_open[i];

        if (o->fp != NULL && !o->busy && strcmp(o->path, path) == 0) {
            o->busy = 1;
            fp = o->fp;
            *end = o->end;
            *page = o->page;
        }
    }
    bw_shared_unlock();
    return fp;
}

/* A file just opened joins the table (the longest unused one leaves it when
 * it is full; with none unused it stays the caller's alone).  Its number for
 * the pages, 0: none. */
static u32 open_add(const char *path, FILE *fp, u32 end)
{
    u32 page = 0;
    OpenFile *o = NULL;
    char *copy = (char *)malloc(strlen(path) + 1), *old_path = NULL;
    FILE *old = NULL;
    u32 i;

    if (copy == NULL) {
        return 0;
    }
    strcpy(copy, path);
    bw_shared_lock();
    for (i = 0; i < OPEN_MAX_IDLE; i++) {
        OpenFile *c = &g_open[i];

        if (c->fp == NULL) {
            o = c;
            break;
        }
        if (!c->busy && (o == NULL || c->tick < o->tick)) {
            o = c;
        }
    }
    if (o != NULL) {
        old = o->fp;
        old_path = o->path;
        o->path = copy;
        o->fp = fp;
        o->end = end;
        o->busy = 1;
        o->page = page = page_id(path);
        copy = NULL;
    }
    bw_shared_unlock();
    if (old != NULL) {
        fclose(old);
    }
    free(old_path);
    free(copy);
    return page;
}

/* A slot is done with its host file: it waits for the next open, or closes.
 * (The caller may hold bw_shared_lock, which a thread may take again.) */
static void open_give(FILE *fp)
{
    u32 i;

    bw_shared_lock();
    for (i = 0; i < OPEN_MAX_IDLE; i++) {
        if (g_open[i].fp == fp) {
            g_open[i].busy = 0;
            g_open[i].tick = ++g_open_tick;
            break;
        }
    }
    bw_shared_unlock();
    if (i == OPEN_MAX_IDLE) {
        fclose(fp);
    }
}

/* Whether a file's bytes may be kept: it lies in the game's own data folder. */
static int kept_may(const char *path)
{
    static int off = -1;
    const char *root = bw_data_root();
    const size_t n = root != NULL ? strlen(root) : 0;

    if (off < 0) {
        off = getenv("EIDOS_NO_FILE_CACHE") != NULL;
    }
    return !off && n > 0 && strncmp(path, root, n) == 0
           && (path[n] == '/' || path[n] == '\\' || root[n - 1] == '/' || root[n - 1] == '\\');
}

/* Reads the `len` bytes of the open file `fp` and keeps them (NULL: no room, or a read that failed). */
static const u8 *kept_add(const char *path, FILE *fp, u32 len)
{
    const u8 *d = NULL;
    u8 *buf = (u8 *)malloc(len);
    u32 i;

    if (buf == NULL || card_read(fp, buf, len, 0u) != (s32)len) {
        free(buf);
        return NULL;
    }
    bw_shared_lock();
    for (i = 0; i < g_nkept && strcmp(g_kept[i].path, path) != 0; i++) {
    }
    if (i < g_nkept) {                  /* the other thread read it meanwhile */
        d = g_kept[i].data;
    } else if (g_nkept < KEEP_MAX && g_kept_bytes + len <= KEEP_MAX_BYTES) {
        char *copy = (char *)malloc(strlen(path) + 1);

        if (copy != NULL) {
            strcpy(copy, path);
            g_kept[g_nkept].path = copy;
            g_kept[g_nkept].hash = path_hash(path);
            g_kept[g_nkept].data = buf;
            g_kept[g_nkept].size = len;
            g_nkept++;
            g_kept_bytes += len;
            d = buf;
            buf = NULL;
        }
    }
    bw_shared_unlock();
    free(buf);
    return d;
}

/* A window over kept bytes: a slot with a buffer and no file. */
static int open_kept(BwFsRecord *r, const u8 *kept, u32 len, u32 base, u32 size, u32 file_id, const char *rel)
{
    if (size == BW_FS_NO_ID) {
        if (base > len) {
            return -1;
        }
        size = len - base;
    } else if (base > len || size > len - base) {
        return -1;
    }
    return claim_slot(r, NULL, kept, 0, rel, base, size, file_id) != 0 ? -1 : 0;
}

/* Open host file `host_path` as the window [base, base + size); a size of
 * BW_FS_NO_ID means "to the end of the file". */
static int open_window(void *file, const char *host_path, u32 base, u32 size,
                       u32 file_id, const char *rel)
{
    BwFsRecord *r = (BwFsRecord *)file;
    const u8 *kept;
    u32 klen = 0, flen = 0, page = 0;
    FILE *fp;

    const int may = kept_may(host_path);

    memset(r, 0, sizeof(*r));
    if (may) {
        open_drop();
    }
    kept = may ? kept_find(host_path, &klen) : NULL;
    if (kept != NULL) {
        return open_kept(r, kept, klen, base, size, file_id, rel);
    }
    fp = may ? open_take(host_path, &flen, &page) : NULL;
    if (fp == NULL) {
        long end;

        fp = fopen(host_path, "rb");
        if (fp == NULL) {
            return -1;
        }
#if defined(__vita__)
        (void)setvbuf(fp, NULL, _IOFBF, PAGE_SIZE);     /* (card_read) */
#endif
        if (fseek(fp, 0, SEEK_END) != 0 || (end = ftell(fp)) < 0) {
            fclose(fp);
            return -1;
        }
        flen = (u32)end;
        if (may && end > 0 && flen <= KEEP_MAX_FILE
            && (kept = kept_add(host_path, fp, flen)) != NULL) {
            fclose(fp);
            return open_kept(r, kept, flen, base, size, file_id, rel);
        }
        if (may) {
            page = open_add(host_path, fp, flen);
        }
    }
    if (size == BW_FS_NO_ID) {
        if (base > flen) {
            open_give(fp);
            return -1;
        }
        size = flen - base;
    } else if (base > flen || size > flen - base) {
        open_give(fp);
        return -1;
    }
    if (claim_slot(r, fp, NULL, 0, rel, base, size, file_id) != 0) {
        open_give(fp);
        return -1;
    }
    slot_at(r->slot - 1)->page = page;
    return 0;
}

int bw_fs_open(void *file, const char *host_path)
{
    return open_window(file, host_path, 0, BW_FS_NO_ID, BW_FS_NO_ID, NULL);
}

/*
 * Open NitroFS path `rel` through the file layer as the window [base, base +
 * size) (BW_FS_NO_ID: to the end).  When a mod changes the archive member by
 * member the window is over the merged image; otherwise over the file
 * bw_data_path names (mod overlay first).
 */
static int open_rel_window(void *file, const char *rel, u32 base, u32 size,
                           u32 file_id)
{
    BwFsRecord *r = (BwFsRecord *)file;
    char host[1200];
    const u8 *data;
    u32 total;
    u32 handle;
    int merged;
    /* a whole archive by path keeps the path and the record for a swap */
    const char *keep = base == 0 && size == BW_FS_NO_ID ? rel : NULL;

    memset(r, 0, sizeof(*r));
    merged = bw_vfs_acquire(rel, &data, &total, &handle);
    if (merged < 0) {
        return -1;
    }
    if (merged > 0) {
        if (size == BW_FS_NO_ID) {
            size = base <= total ? total - base : 0;
        }
        if (base > total || size > total - base ||
            claim_slot(r, NULL, data, handle, keep, base, size, file_id) != 0) {
            bw_vfs_release(handle);
            memset(r, 0, sizeof(*r));
            return -1;
        }
        return 0;
    }
    if (bw_data_path(host, sizeof(host), rel) != 0) {
        return -1;
    }
    return open_window(file, host, base, size, file_id, keep);
}

/* ------------------------------------------------------------------ */
/* Archives that are open (mod API v6)                                 */
/* ------------------------------------------------------------------ */

int bw_fs_archive_open(const char *rel, u32 *count)
{
    u32 i;
    int n = 0;

    if (count != NULL) {
        *count = 0;
    }
    bw_shared_lock();
    for (i = 0; i < g_nslots; i++) {
        BwFsSlot *s = slot_at(i);

        if (!s->used || s->rel == NULL || strcmp(s->rel, rel) != 0) {
            continue;
        }
        if (n == 0 && count != NULL) {
            u8 head[0x20];

            if (s->fp == NULL) {
                *count = bw_narc_count(s->mem, s->rec != NULL ? s->rec->size : 0);
            } else if (s->at_ok = 0, fseek(s->fp, 0, SEEK_SET) == 0 &&
                       fread(head, 1, sizeof(head), s->fp) == sizeof(head)) {
                /* the count sits in the BTAF block right after the header */
                *count = bw_rd16(head + 0x10 + 8);
            }
        }
        n++;
    }
    bw_shared_unlock();
    return n;
}

/* The whole bytes a slot reads, malloc'd for a host file. */
static const u8 *slot_image(BwFsSlot *s, u32 size, u8 **owned)
{
    u8 *buf;

    *owned = NULL;
    if (s->fp == NULL) {
        return s->mem;
    }
    buf = (u8 *)malloc(size == 0 ? 1 : size);
    s->at_ok = 0;
    if (buf == NULL || fseek(s->fp, 0, SEEK_SET) != 0 ||
        fread(buf, 1, size, s->fp) != size) {
        free(buf);
        return NULL;
    }
    *owned = buf;
    return buf;
}

int bw_fs_archive_swap(const char *rel)
{
    u8 *fresh = NULL;
    u32 fresh_size = 0;
    int rc;
    u32 i, j;
    int swapped = 0;
    char host[1200];

    if (bw_fs_archive_open(rel, NULL) == 0) {
        return 0;
    }
    rc = bw_vfs_build_merged(rel, &fresh, &fresh_size);
    if (rc < 0) {
        return -1;
    }
    if (rc == 0) {
        if (bw_data_path(host, sizeof(host), rel) != 0 ||
            (fresh = read_whole(host, &fresh_size)) == NULL) {
            return -1;
        }
    }
    /* Each distinct image the open files read gets its own stable image:
     * the files that read one buffer share the new one, and the files that
     * read the host file share one too.  (The walk holds the lock: the job
     * thread opens and closes its own files meanwhile.) */
    bw_shared_lock();
    for (i = 0; i < g_nslots; i++) {
        BwFsSlot *s = slot_at(i);
        const u8 *old;
        u8 *owned, *img;
        u32 old_size, img_size, refs, handle;
        const u8 *old_mem;

        if (!s->used || s->rel == NULL || strcmp(s->rel, rel) != 0 ||
            s->rec == NULL || s->rec->magic != BW_FS_MAGIC || s->rec->slot != i + 1) {
            continue;
        }
        old_size = s->rec->size;
        old_mem = s->mem;
        old = slot_image(s, old_size, &owned);
        if (old == NULL) {
            continue;
        }
        rc = bw_narc_restamp(old, old_size, fresh, fresh_size, &img, &img_size);
        free(owned);
        if (rc <= 0) {
            /* nothing differs, or the open image is not one the port can
             * restamp: the file reads on as it was */
            if (rc < 0) {
                fprintf(stderr, "fs: %s: the open archive cannot take the change\n", rel);
            }
            continue;
        }
        refs = 0;
        for (j = i; j < g_nslots; j++) {
            BwFsSlot *t = slot_at(j);

            if (t->used && t->rel != NULL && strcmp(t->rel, rel) == 0 &&
                t->rec != NULL && t->rec->size == old_size &&
                ((old_mem != NULL && t->mem == old_mem) ||
                 (old_mem == NULL && t->fp != NULL))) {
                refs++;
            }
        }
        handle = bw_vfs_adopt(rel, img, img_size, refs);
        if (handle == 0) {
            free(img);
            continue;
        }
        for (j = i; j < g_nslots; j++) {
            BwFsSlot *t = slot_at(j);

            if (!(t->used && t->rel != NULL && strcmp(t->rel, rel) == 0 &&
                  t->rec != NULL && t->rec->size == old_size &&
                  ((old_mem != NULL && t->mem == old_mem) ||
                   (old_mem == NULL && t->fp != NULL)))) {
                continue;
            }
            if (t->fp != NULL) {
                open_give(t->fp);
                t->fp = NULL;
            }
            if (t->vfs != 0) {
                bw_vfs_release(t->vfs);
            }
            t->mem = img;
            t->vfs = handle;
            t->rec->size = img_size;
            swapped++;
        }
    }
    bw_shared_unlock();
    free(fresh);
    return swapped;
}

int bw_fs_open_rel(void *file, const char *rel)
{
    return open_rel_window(file, rel, 0, BW_FS_NO_ID, BW_FS_NO_ID);
}

static int open_id_window(void *file, u32 file_id, u32 base, u32 size)
{
    char rel[512];

    memset(file, 0, BW_FSFILE_SIZE);
    if (bw_fs_path_of_id(file_id, rel, sizeof(rel)) != 0) {
        return -1;
    }
    return open_rel_window(file, rel, base, size, file_id);
}

int bw_fs_open_id(void *file, u32 file_id)
{
    return open_id_window(file, file_id, 0, BW_FS_NO_ID);
}

int bw_fs_open_memory(void *file, const void *data, u32 size)
{
    BwFsRecord *r = (BwFsRecord *)file;

    memset(r, 0, sizeof(*r));
    if (data == NULL && size != 0) {
        return -1;
    }
    return claim_slot(r, NULL, (const u8 *)data, 0, NULL, 0, size, BW_FS_NO_ID);
}

u32 bw_fs_size(void *file)
{
    return record_of(file)->size;
}

/* ------------------------------------------------------------------ */
/* The SDK surface: initialisation                                     */
/* ------------------------------------------------------------------ */

extern void bw_overlay_sdk_init(void);   /* sdk/overlay.c, FSi_InitOverlay */

/*
 * FS_Init(dma) at 0x0207AD04, called once by the boot (func_02005328:
 * FS_Init(1)).  The SDK initialises the archive list, the ROM archive over
 * the card and the overlay tables, and records the DMA channel.  The port
 * has no card: the archive is the extracted tree, so what remains is the
 * channel, the overlay registry's reset and the "initialised" state
 * FS_IsAvailable reports.  A second call is a no-op, as in the SDK.
 */
void FS_Init(u32 default_dma)
{
    if (g_fs_init) {
        return;
    }
    g_fs_init = 1;
    g_default_dma = default_dma;
    bw_overlay_sdk_init();
}

BOOL FS_IsAvailable(void)
{
    return g_fs_init ? TRUE : FALSE;
}

/* FS_SetDefaultDMA(dma) at 0x0207AC64: returns the previous channel. */
u32 FS_SetDefaultDMA(u32 dma)
{
    u32 old = g_default_dma;

    g_default_dma = dma;
    return old;
}

/*
 * FS_LoadArchiveTables(arc, mem, max_size) at 0x0207A5C8, reached at boot
 * through the matched FS_TryLoadTable (dwc_startutilityex.c), which
 * func_02005328 calls twice: once with (0, 0) to learn the size, once with
 * an arena block of that size.
 *
 * The answer is the SDK's own formula over the real tables,
 *     (fat_size + fnt_size + 32 + 31) & ~31,
 * so the arena block the boot takes is the size it is on the DS and every
 * later arena address keeps its DS distance from the start.  When the block
 * is big enough the FAT and then the FNT are copied into it at the first
 * 32-byte boundary, as the SDK does, so the memory holds the DS's bytes.
 * The shim reads its own copies afterwards; nothing in the matched code
 * reads the cache.  Without tables on disk the answer is 0 and nothing is
 * copied, which the boot tolerates (a zero-byte arena block).
 */
u32 FS_LoadArchiveTables(void *arc, void *mem, u32 max_size)
{
    u32 total;

    (void)arc;
    if (!tables()) {
        return 0;
    }
    total = (g_fat_size + g_fnt_size + 32u + 31u) & ~31u;
    if (mem != NULL && total <= max_size) {
        u8 *p = (u8 *)mem;
        u32 mis = (u32)((uintptr_t)mem & 31u);

        if (mis != 0) {
            p += 32u - mis;
        }
        memcpy(p, g_fat, g_fat_size);
        memcpy(p + g_fat_size, g_fnt, g_fnt_size);
    }
    return total;
}

/* ------------------------------------------------------------------ */
/* The SDK surface: opening                                            */
/* ------------------------------------------------------------------ */

/*
 * FS_InitFile at 0x020788AC: bind a fresh, closed file object.  The SDK
 * clears the object's list links and state; the port's object is its own
 * record, and a cleared one is a closed one, so a read before a successful
 * open panics in record_of() rather than reading a stale slot.
 */
void FS_InitFile(void *file)
{
    memset(file, 0, BW_FSFILE_SIZE);
}

/*
 * FS_OpenFileEx(file, path, mode) at 0x020789FC and FS_OpenFile(file, path)
 * at 0x02078C18, its read-only wrapper.  `path` is a host string: the
 * callers that reach these by name (func_02020DEC through the
 * sub_0200575C_Table of `void *`, ov107_func_021F0850) hand over a char
 * pointer.  The path is resolved through the FNT when there is one, so the
 * SDK's spellings ("rom:/a/0/0/2", ".." segments, any ASCII case) all name
 * the same file, and directly through the file layer otherwise.  Mode is
 * read only (FS_FILEMODE_R, 1); a write mode fails as it does on the ROM
 * archive.  Returns TRUE or FALSE; a failed open leaves the object closed.
 */
#define BW_FS_FILEMODE_R 0x1u
#define BW_FS_FILEMODE_W 0x2u

BOOL FS_OpenFileEx(void *file, const char *path, u32 mode)
{
    const char *p;
    u32 id;

    FS_InitFile(file);
    if (path == NULL || (mode & BW_FS_FILEMODE_W) != 0) {
        return FALSE;
    }
    if (bw_fs_id_of_path(path, &id) == 0) {
        return bw_fs_open_id(file, id) == 0 ? TRUE : FALSE;
    }
    p = path;
    if (strncmp(p, "rom:", 4) == 0) {
        p += 4;
    }
    while (*p == '/') {
        p++;
    }
    if (*p == '\0') {
        return FALSE;
    }
    return bw_fs_open_rel(file, p) == 0 ? TRUE : FALSE;
}

BOOL FS_OpenFile(void *file, const char *path)
{
    return FS_OpenFileEx(file, path, BW_FS_FILEMODE_R);
}

/*
 * FS_ConvertPathToFileID(id, path) at 0x020788D8 and FS_OpenFileFast(file,
 * id) at 0x020789A4.  The SDK's FSFileID is { FSArchive *arc; u32 file_id }.
 * The game's copy (src/matched/arm9/func_02073FB8.c) is { u32 a; u32 b },
 * passed by value, so the port fills it as two u32s: the ROM archive's DS
 * address (0x02150DA8, a tag the shim checks, never a host pointer) and the
 * NitroFS file id.
 */
typedef struct BwFsFileID {
    u32 arc;
    u32 file_id;
} BwFsFileID;

#define BW_FS_ROM_ARCHIVE 0x02150DA8u

BOOL FS_ConvertPathToFileID(BwFsFileID *out, const char *path)
{
    u32 id;

    if (out == NULL || bw_fs_id_of_path(path, &id) != 0) {
        return FALSE;
    }
    out->arc = BW_FS_ROM_ARCHIVE;
    out->file_id = id;
    return TRUE;
}

BOOL FS_OpenFileFast(void *file, BwFsFileID id)
{
    FS_InitFile(file);
    if (id.arc != BW_FS_ROM_ARCHIVE) {
        return FALSE;
    }
    return bw_fs_open_id(file, id.file_id) == 0 ? TRUE : FALSE;
}

/*
 * FS_OpenFileDirect(file, arc, top, bottom, id) at 0x02078964: open the ROM
 * range [top, bottom) as a file.  The FAT says which file holds it: `id`
 * when it is a real file id, otherwise the file whose extent contains the
 * range.  The host file is that id's extracted copy, and the window is the
 * range's offset inside it.
 *
 * A range that is the whole file opens the whole file the file layer
 * serves, however long: a replacement or merged archive is rarely the
 * cartridge copy's size, and the ROM range is only the game's name for "this
 * file".  A strict sub-range keeps its offsets, which are the cartridge
 * copy's; over a replaced or merged file they are only meaningful if the
 * mod kept that layout (no matched caller opens a sub-range of an archive).
 */
BOOL FS_OpenFileDirect(void *file, void *arc, u32 top, u32 bottom, u32 id)
{
    u32 ftop;
    u32 fbot;
    u32 n;
    u32 i;

    (void)arc;
    FS_InitFile(file);
    if (bottom < top || !tables()) {
        return FALSE;
    }
    n = g_fat_size / 8u;
    if (id < n) {
        if (fat_entry(id, &ftop, &fbot) != 0 || top < ftop || bottom > fbot) {
            return FALSE;
        }
        return open_id_window(file, id, top - ftop,
                              (top == ftop && bottom == fbot) ? BW_FS_NO_ID
                                                              : bottom - top) == 0
                   ? TRUE : FALSE;
    }
    for (i = 0; i < n; i++) {
        if (fat_entry(i, &ftop, &fbot) == 0 && fbot > ftop &&
            ftop <= top && bottom <= fbot &&
            open_id_window(file, i, top - ftop,
                           (top == ftop && bottom == fbot) ? BW_FS_NO_ID
                                                           : bottom - top) == 0) {
            return TRUE;
        }
    }
    return FALSE;
}

/*
 * FS_CreateFileFromMemory(file, src, size) at 0x0207A940.  The live caller
 * is src/matched/arm9/func_0204913C.c, which hands over a host buffer
 * (`void *`).  unit_02048DDC.c's call passes a u32 and is on the arm taken
 * only when the archive table's +8 flag is set, which nothing in the
 * retail image does (that file's header); the definition follows the live
 * caller.  The buffer must outlive the file, as on the DS.
 */
BOOL FS_CreateFileFromMemory(void *file, void *src, u32 size)
{
    return bw_fs_open_memory(file, src, size) == 0 ? TRUE : FALSE;
}

/*
 * The open-by-path call at 0x02078C18 as src/matched/arm9/unit_02048DDC.c
 * spells it.  layout/symbols_sdk.txt now names 0x02078C18 FS_OpenFile; the
 * matched file still calls it CRYPTOi__BN_lshift1, the name libmatch.py's
 * first signature scan gave it.  Its call site is
 *
 *     FS_InitFile(arc);
 *     CRYPTOi__BN_lshift1(arc, g_02146A68.unk00[id]);
 *
 * where the second argument is an entry of the game's archive name table,
 * the ARM9 address of a string "a/0/0/0" .. "a/2/3/4" (aletheia's
 * docs/ASSETS.md, "the table"), held as a u32 at either pointer width
 * (sdk/game_globals.c, bw_arc_install_table).  So this spelling takes a DS
 * address, finds the string through the ARM9 window, and opens it like
 * FS_OpenFile.  Returns 1 on success and 0 on failure; an address outside
 * the image, an empty or unterminated string, or a missing file is 0.
 */
#define BW_FS_PATH_MAX 256u

u32 CRYPTOi__BN_lshift1(void *file, u32 path_address)
{
    char rel[BW_FS_PATH_MAX];
    const char *s;
    u32 i;

    FS_InitFile(file);
    if (!bw_ds_identity() && (path_address < BW_DS_MAIN_BASE ||
                              path_address - BW_DS_MAIN_BASE >= BW_DS_MAIN_SIZE)) {
        /* Movable blocks (the Vita, BW_DS_IDENTITY=0): the data scan
         * (sdk/armdata.c) has made the table's DS addresses host ones
         * already, so the entry is the string itself */
        return FS_OpenFile(file, (const char *)(uintptr_t)path_address) ? 1u : 0u;
    }
    for (i = 0; i < BW_FS_PATH_MAX; i++) {
        s = (const char *)bw_arm9_rodata(path_address + i, 1);
        if (s == NULL) {
            return 0;                   /* not an address in the image */
        }
        rel[i] = *s;
        if (*s == '\0') {
            break;
        }
    }
    if (i == BW_FS_PATH_MAX || i == 0) {
        return 0;                       /* unterminated, or empty */
    }
    return FS_OpenFile(file, rel) ? 1u : 0u;
}

/* ------------------------------------------------------------------ */
/* The SDK surface: reading                                            */
/* ------------------------------------------------------------------ */

/*
 * FS_SeekFile(file, offset, origin).  The matched callers only ever pass
 * origin 0, the SDK's FS_SEEK_SET; the other two are implemented anyway so a
 * later caller does not silently get the wrong one.  A position outside
 * [0, length] fails and leaves the position where it was.
 */
#define BW_FS_SEEK_SET 0
#define BW_FS_SEEK_CUR 1
#define BW_FS_SEEK_END 2

BOOL FS_SeekFile(void *file, s32 offset, u32 origin)
{
    BwFsRecord *r = record_of(file);
    long base;

    switch (origin) {
    case BW_FS_SEEK_SET: base = 0;            break;
    case BW_FS_SEEK_CUR: base = (long)r->pos;  break;
    case BW_FS_SEEK_END: base = (long)r->size; break;
    default:
        return FALSE;
    }
    if (base + offset < 0 || (u32)(base + offset) > r->size) {
        return FALSE;
    }
    r->pos = (u32)(base + offset);
    return TRUE;
}

/* FS_ReadFile: bytes read (short at the end of the window), or -1. */
s32 FS_ReadFile(void *file, void *dst, s32 len)
{
    BwFsRecord *r = record_of(file);
    BwFsSlot *s = slot_at(r->slot - 1);
    size_t got;

    if (len < 0) {
        return -1;
    }
    if ((u32)len > r->size - r->pos) {
        len = (s32)(r->size - r->pos);
    }
    if (len == 0) {
        return 0;
    }
    if (s->fp == NULL) {
        memcpy(dst, s->mem + r->base + r->pos, (size_t)len);
        got = (size_t)len;
    } else {
        if (s->page != 0u) {
            const s32 n = page_read(s->page, s->fp, r->base + r->pos, (u8 *)dst, (u32)len);

            s->at_ok = 0;
            if (n >= 0) {
                r->pos += (u32)n;
                return n;
            }
        }
        /* (the slot is this thread's: no lock) */
        if ((!s->at_ok || s->at != r->base + r->pos)
            && fseek(s->fp, (long)(r->base + r->pos), SEEK_SET) != 0) {
            s->at_ok = 0;
            return -1;
        }
        got = fread(dst, 1, (size_t)len, s->fp);
        s->at = r->base + r->pos + (u32)got;
        s->at_ok = got == (size_t)len;
    }
    r->pos += (u32)got;
    return (s32)got;
}

/* FS_GetFileLength at 0x02078A94, and FS_GetLength (0x02078C28), its wrapper. */
u32 FS_GetFileLength(void *file)
{
    return record_of(file)->size;
}

u32 FS_GetLength(void *file)
{
    return FS_GetFileLength(file);
}

/* FS_GetFilePosition at 0x02078AEC. */
u32 FS_GetFilePosition(void *file)
{
    return record_of(file)->pos;
}

/* FS_CloseFile: TRUE, or FALSE for an object that is not open. */
BOOL FS_CloseFile(void *file)
{
    BwFsRecord *r = (BwFsRecord *)file;
    BwFsSlot *s;
    FILE *fp;
    u32 vfs;
    char *rel;

    if (r == NULL || r->magic != BW_FS_MAGIC || r->slot == 0 ||
        r->slot > g_nslots) {
        return FALSE;
    }
    s = slot_at(r->slot - 1);
    /* the slot is given back under the lock (a walk over the slots, or the
     * other thread taking a free one, sees it whole); its file is closed
     * after, by this thread alone */
    bw_shared_lock();
    fp = s->fp;
    vfs = s->vfs;
    rel = s->rel;
    memset(s, 0, sizeof(*s));
    bw_shared_unlock();
    r->magic = 0;
    r->slot = 0;
    if (fp != NULL) {
        open_give(fp);
    }
    if (vfs != 0) {
        bw_vfs_release(vfs);
    }
    free(rel);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Address aliases the matched sources declare                          */
/* ------------------------------------------------------------------ */

/*
 * The matched C calls most of the above as func_<address> (the matcher's
 * spelling where the relocation had no name): src/matched/arm9/
 * func_02048D00.c, func_02049578.c, func_0204944C.c, func_020461F4.c,
 * func_02020DEC.c, func_02073FB8.c and the boot's dwc_startutilityex.c among
 * them.  Each forwarder returns what the SDK function returns, so a caller
 * that uses the result (func_020461F4 tests FS_OpenFile's) gets it and one
 * that declares void ignores it.
 */
void func_020788AC(void *file)
{
    FS_InitFile(file);
}

BOOL func_020788D8(BwFsFileID *out, const char *path)
{
    return FS_ConvertPathToFileID(out, path);
}

BOOL func_02078964(void *file, void *arc, u32 top, u32 bottom, u32 id)
{
    return FS_OpenFileDirect(file, arc, top, bottom, id);
}

BOOL func_020789A4(void *file, BwFsFileID id)
{
    return FS_OpenFileFast(file, id);
}

BOOL func_020789FC(void *file, const char *path, u32 mode)
{
    return FS_OpenFileEx(file, path, mode);
}

BOOL func_02078A80(void *file)
{
    return FS_CloseFile(file);
}

u32 func_02078A94(void *file)
{
    return FS_GetFileLength(file);
}

u32 func_02078AEC(void *file)
{
    return FS_GetFilePosition(file);
}

BOOL func_02078B44(void *file, s32 offset, u32 origin)
{
    return FS_SeekFile(file, offset, origin);
}

s32 func_02078B70(void *file, void *dst, s32 len)
{
    return FS_ReadFile(file, dst, len);
}

BOOL func_02078C18(void *file, const char *path)
{
    return FS_OpenFile(file, path);
}

u32 func_02078C28(void *file)
{
    return FS_GetLength(file);
}

u32 func_0207A5C8(void *arc, void *mem, u32 max_size)
{
    return FS_LoadArchiveTables(arc, mem, max_size);
}

void func_0207AD04(u32 default_dma)
{
    FS_Init(default_dma);
}
