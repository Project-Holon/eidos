/*
 * sdk/vfs_pokegra.c -- a mod's battle sprite files, checked before the game
 * reads them.
 *
 * The game trusts its archives: it turns every offset in a cell or animation
 * bank into a pointer and never looks at a size, so one wrong offset in a
 * mod's file reads or writes memory anywhere.  A merge (sdk/vfs_narc.c) is
 * the one place every such file of a mod passes, so the checks are here.
 *
 * a/0/0/4 has 20 members for each Pokemon.  The front's are 0 to 8, the
 * back's the same nine from 9 (0 to 3 and 9 to 12 are pictures, 18 and 19
 * the palettes):
 *
 *   +4 NCER  cells of OBJ tiles          +5 NANR  their animations
 *   +6 NMCR  groups of animated cells    +7 NMAR  the groups' animations
 *   +8 NCEC  the battle sprite's rectangles, one record a cell, then the
 *            count of cells that stop while the sprite waits (255: it never
 *            waits), a byte of flags and the stopping cells' numbers
 *
 * A sheet (+2, a female's +3) may have more than one page; then the
 * rectangles have to follow the pages' rules (engine/g2d/sheet_pages.c).
 *
 * An index chain runs through them: an NMAR frame names a group, a group's
 * node a sequence of the NANR, a frame of it a cell of the NCER and the NCEC.
 * Two of the game's own Pokemon have sequences that name a cell they do not
 * have, and no group plays them: only what a group plays is held to that.
 */

#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "g2d.h"
#include "sheet_pages.h"
#include "vfs_pokegra.h"

#define FOURCC(a, b, c, d) \
    ((u32)(a) | ((u32)(b) << 8) | ((u32)(c) << 16) | ((u32)(d) << 24))

#define FILE_HEAD     16u
#define BLOCK_HEAD    8u
#define CELL_HEAD     24u       /* what the game reads of a cell bank before its cells */
#define CELL_HEAD_MIN 16u       /* up to the transfer offset: no cell bank is without these */
#define NCEC_HEAD     12u
#define NCEC_CELL     48u
#define NO_LIMIT      0xFFFFFFFFu

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* A block of a file: its body, and the body's size. */
typedef struct Block {
    const u8 *p;
    u32       size;
} Block;

static int find_block(const u8 *file, u32 size, u32 kind, u32 tag, Block *out)
{
    u32 at, n, i;

    if (size < FILE_HEAD || bw_rd32(file) != kind) {
        return -1;
    }
    at = bw_rd16(file + 12);
    n = bw_rd16(file + 14);
    for (i = 0; i < n; i++) {
        u32 len;

        if (at > size || size - at < BLOCK_HEAD) {
            return -1;
        }
        len = bw_rd32(file + at + 4);
        if (len < BLOCK_HEAD || len > size - at) {
            return -1;
        }
        if (bw_rd32(file + at) == tag) {
            out->p = file + at + BLOCK_HEAD;
            out->size = len - BLOCK_HEAD;
            return 0;
        }
        at += len;
    }
    return -1;
}

/* n records of `each` bytes at `at`, inside the block. */
static int inside(const Block *b, u32 at, u32 n, u32 each)
{
    return at <= b->size && (u64)n * each <= b->size - at;
}

/* ------------------------------------------------------------------ */
/* The cell bank's short head                                          */
/* ------------------------------------------------------------------ */

/*
 * The head is a count, a kind, the cells' offset, the mapping, the transfer
 * data's offset, the strings' offset and the extended data's offset.  It ends
 * where the cells begin, so a file whose cells begin at 16 has no word for
 * the last two; the game would read them out of the first cell and turn that
 * cell's own offset into a pointer.
 */
u8 *bw_ncer_whole_head(const u8 *file, u32 size, u32 *out_size)
{
    Block b;
    u32 cells, add, at;
    u8 *out;

    if (find_block(file, size, FOURCC('R', 'E', 'C', 'N'), FOURCC('K', 'B', 'E', 'C'), &b) != 0
        || b.size < CELL_HEAD_MIN) {
        return NULL;
    }
    cells = bw_rd32(b.p + 4);
    if (cells < CELL_HEAD_MIN || cells >= CELL_HEAD || (cells & 3u) != 0 || cells > b.size) {
        return NULL;
    }
    add = CELL_HEAD - cells;
    out = (u8 *)malloc((size_t)size + add);
    if (out == NULL) {
        return NULL;
    }
    at = (u32)(b.p - file);
    memcpy(out, file, at + cells);
    memset(out + at + cells, 0, add);
    memcpy(out + at + CELL_HEAD, file + at + cells, size - at - cells);
    put32(out + 8, size + add);
    put32(out + at - 4, b.size + BLOCK_HEAD + add);
    put32(out + at + 4, CELL_HEAD);
    if (bw_rd32(b.p + 12) != 0) {
        put32(out + at + 12, bw_rd32(b.p + 12) + add);
    }
    *out_size = size + add;
    return out;
}

/* ------------------------------------------------------------------ */
/* The checks                                                          */
/* ------------------------------------------------------------------ */

static const char *check_cells(const u8 *file, u32 size, u32 *count)
{
    Block b;
    u32 n, each, at, oam, i;

    if (find_block(file, size, FOURCC('R', 'E', 'C', 'N'), FOURCC('K', 'B', 'E', 'C'), &b) != 0
        || b.size < CELL_HEAD) {
        return "it is no cell bank, or cut off";
    }
    n = bw_rd16(b.p);
    each = (bw_rd16(b.p + 2) & 1u) != 0 ? 16u : 8u;
    at = bw_rd32(b.p + 4);
    if (at < CELL_HEAD || (at & 3u) != 0 || !inside(&b, at, n, each)) {
        return "the cells' offset is not inside the file";
    }
    oam = at + n * each;
    for (i = 0; i < n; i++) {
        const u32 o = bw_rd32(b.p + at + i * each + 4);

        if (o > b.size - oam || !inside(&b, oam + o, bw_rd16(b.p + at + i * each), 6u)) {
            return "a cell's parts are not inside the file";
        }
    }
    if (bw_rd32(b.p + 12) >= b.size || bw_rd32(b.p + 20) >= b.size) {
        return "the transfer or extended data's offset is not inside the file";
    }
    *count = n;
    return NULL;
}

/* An animation bank (cells: NANR, groups: NMAR), whose frames name something
 * below `limit`; with `used`, only those of a sequence whose bit is set. */
static const char *check_anims(const u8 *file, u32 size, u32 kind, u32 limit, const u8 *used, u32 *count)
{
    Block b;
    u32 n, seqs, frames, pool, i, k;

    if (find_block(file, size, kind, FOURCC('K', 'N', 'B', 'A'), &b) != 0 || b.size < 24u) {
        return "it is no animation bank, or cut off";
    }
    n = bw_rd16(b.p);
    seqs = bw_rd32(b.p + 4);
    frames = bw_rd32(b.p + 8);
    pool = bw_rd32(b.p + 12);
    if (n == 0 || (seqs & 3u) != 0 || (frames & 3u) != 0 || !inside(&b, seqs, n, 16u)
        || frames > b.size || pool > b.size || bw_rd32(b.p + 20) >= b.size) {
        return "an offset of its head is not inside the file";
    }
    for (i = 0; i < n; i++) {
        const u8 *s = b.p + seqs + i * 16u;
        const u32 len = bw_rd16(s), type = bw_rd32(s + 4) & 0xFFu, at = bw_rd32(s + 12);
        const u32 each = type == 0 ? 2u : type == 1 ? 16u : 8u;

        if (type > 2u) {
            return "an animation is of no known kind";
        }
        if ((at & 3u) != 0 || at > b.size - frames || !inside(&b, frames + at, len, 8u)) {
            return "an animation's frames are not inside the file";
        }
        for (k = 0; k < len; k++) {
            const u32 o = bw_rd32(b.p + frames + at + k * 8u);

            if (o > b.size - pool || !inside(&b, pool + o, 1u, each)) {
                return "a frame's data is not inside the file";
            }
            if (bw_rd16(b.p + pool + o) >= limit && (used == NULL || (used[i / 8u] >> (i & 7u) & 1u) != 0)) {
                return "a frame names a picture that is not there";
            }
        }
    }
    *count = n;
    return NULL;
}

/* The groups, whose nodes name a sequence below `limit`; its bit in `used` is set. */
static const char *check_groups(const u8 *file, u32 size, u32 limit, u8 *used, u32 *count)
{
    Block b;
    u32 n, groups, nodes, i, k;

    if (find_block(file, size, FOURCC('R', 'C', 'M', 'N'), FOURCC('K', 'B', 'C', 'M'), &b) != 0
        || b.size < 20u) {
        return "it is no bank of groups, or cut off";
    }
    n = bw_rd16(b.p);
    groups = bw_rd32(b.p + 4);
    nodes = bw_rd32(b.p + 8);
    if ((groups & 3u) != 0 || (nodes & 1u) != 0 || !inside(&b, groups, n, 8u) || nodes > b.size) {
        return "an offset of its head is not inside the file";
    }
    for (i = 0; i < n; i++) {
        const u8 *g = b.p + groups + i * 8u;
        const u32 len = bw_rd16(g), cells = bw_rd16(g + 2), at = bw_rd32(g + 4);

        if (at > b.size - nodes || !inside(&b, nodes + at, len, 8u)) {
            return "a group's parts are not inside the file";
        }
        for (k = 0; k < len; k++) {
            const u8 *q = b.p + nodes + at + k * 8u;

            if (bw_rd16(q) >= limit) {
                return "a part names an animation that is not there";
            }
            if (q[7] >= cells) {
                return "a part names a player its group does not have";
            }
            used[bw_rd16(q) / 8u] |= (u8)(1u << (bw_rd16(q) & 7u));
        }
    }
    *count = n;
    return NULL;
}

static const char *check_rects(const u8 *file, u32 size, u32 *count)
{
    const u32 n = size >= NCEC_HEAD ? bw_rd32(file) : 0;
    u32 at;

    if (size < NCEC_HEAD || n > (size - NCEC_HEAD) / NCEC_CELL) {
        return "its rectangles are not inside the file";
    }
    at = NCEC_HEAD + n * NCEC_CELL;
    if (size - at < 2u || (file[at] != 0xFFu && file[at] > size - at - 2u)) {
        return "its list of stopping cells is not inside the file";
    }
    *count = n;
    return NULL;
}

/* A sheet of more than one page, and the rectangles in it.  A sheet of one page, or a packed file too small to be more
 * than that, is not looked at. */
static const char *check_sheet(const u8 *data, u32 size, const u8 *ncec, u32 rects)
{
    const char *why = NULL;
    G2dPages pages;
    G2dPageRect r;
    u32 full, i;
    u8 *file;

    if (size < 8u || (data[0] != 0x10 && data[0] != 0x11)) {
        return NULL;
    }
    full = bw_rd32(data) >> 8;
    if ((full != 0 ? full : bw_rd32(data + 4)) < G2D_PAGE_BYTES + G2D_PAGE_PITCH * 8u) {
        return NULL;
    }
    file = g2d_decompress(data, size, &full);
    if (file == NULL) {
        return "it does not unpack";
    }
    if (g2d_pages_open(&pages, file, full, &why) > 0) {
        for (i = 0; i < rects && why == NULL; i++) {
            (void)g2d_pages_cell(ncec + NCEC_HEAD + i * NCEC_CELL, pages.count, &r, &why);
        }
    }
    free(file);
    return why;
}

/* One of the five files of a side, unpacked.  0 with *file NULL: there is none. */
static int open_member(const u8 *data, u32 size, int packed, u8 **own, const u8 **file, u32 *len)
{
    *own = NULL;
    *file = size != 0 ? data : NULL;
    *len = size;
    if (packed && size > 4u && (data[0] == 0x10 || data[0] == 0x11)) {
        *file = *own = g2d_decompress(data, size, len);
        return *own != NULL ? 0 : -1;
    }
    return 0;
}

/* The nine members of one side.  0 to 8 of the bad one, or -1. */
static int check_side(const u8 *const *data, const u32 *sizes, const char **why)
{
    enum { NCER, NANR, NMCR, NMAR, NCEC, FILES };
    u32 cells = NO_LIMIT, rects = NO_LIMIT, seqs = NO_LIMIT, groups = NO_LIMIT, n;
    u8 *own[FILES] = { NULL };
    const u8 *f[FILES];
    u32 len[FILES], i;
    u8 *used = (u8 *)calloc(0x10000u / 8u, 1);
    int bad = -1;

    *why = NULL;
    if (used == NULL) {
        return -1;                      /* (no memory: not the file's fault) */
    }
    for (i = 0; i < FILES && bad < 0; i++) {
        if (open_member(data[4u + i], sizes[4u + i], i != NCEC, &own[i], &f[i], &len[i]) != 0) {
            *why = "it does not unpack";
            bad = (int)(4u + i);
        }
    }
    if (bad < 0 && f[NCER] != NULL && (*why = check_cells(f[NCER], len[NCER], &cells)) != NULL) {
        bad = 4;
    }
    if (bad < 0 && f[NCEC] != NULL && (*why = check_rects(f[NCEC], len[NCEC], &rects)) != NULL) {
        bad = 8;
    }
    if (bad < 0 && f[NANR] != NULL
        && (*why = check_anims(f[NANR], len[NANR], FOURCC('R', 'N', 'A', 'N'), NO_LIMIT, NULL, &seqs)) != NULL) {
        bad = 5;
    }
    if (bad < 0 && f[NMCR] != NULL && (*why = check_groups(f[NMCR], len[NMCR], seqs, used, &groups)) != NULL) {
        bad = 6;
    }
    if (bad < 0 && f[NMAR] != NULL
        && (*why = check_anims(f[NMAR], len[NMAR], FOURCC('R', 'A', 'M', 'N'), groups, NULL, &n)) != NULL) {
        bad = 7;
    }
    if (bad < 0 && f[NANR] != NULL
        && (*why = check_anims(f[NANR], len[NANR], FOURCC('R', 'N', 'A', 'N'), cells < rects ? cells : rects, used,
                               &n)) != NULL) {
        bad = 5;
    }
    for (i = 2; i < 4u && bad < 0; i++) {
        if (f[NCEC] != NULL && (*why = check_sheet(data[i], sizes[i], f[NCEC], rects)) != NULL) {
            bad = (int)i;
        }
    }
    for (i = 0; i < FILES; i++) {
        free(own[i]);
    }
    free(used);
    return bad;
}

int bw_pokegra_check(const u8 *const *data, const u32 *sizes, u32 *member, const char **why)
{
    u32 side;

    for (side = 0; side < 18u; side += 9u) {
        const int bad = check_side(data + side, sizes + side, why);

        if (bad >= 0) {
            *member = side + (u32)bad;
            return -1;
        }
    }
    return 0;
}
