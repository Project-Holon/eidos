/*
 * tests/test_sheet_pages.c -- a battle sheet of more than one page
 * (engine/g2d/sheet_pages.c): how it is split into pages, what is refused,
 * the mosaic over one picture, and the picture our own screens make of it.
 * No game data.
 */

#include <stdlib.h>
#include <string.h>

#include "g2d.h"
#include "port_test.h"
#include "sheet_pages.h"

static void wr16(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static void wr32(u8 *p, u32 v)
{
    wr16(p, v);
    wr16(p + 2, v >> 16);
}

/* An NCGR of `tw` x `th` tiles with `bytes` of pixels (malloc'd). */
static u8 *sheet(u32 tw, u32 th, u32 fmt, u32 linear, u32 bytes, u32 *size)
{
    u8 *f = (u8 *)calloc(1, 0x30u + bytes);

    *size = 0x30u + bytes;
    memcpy(f, "RGCN", 4);
    wr32(f + 4, 0x0101FEFFu);
    wr32(f + 8, *size);
    wr16(f + 12, 16);
    wr16(f + 14, 1);
    memcpy(f + 16, "RAHC", 4);
    wr32(f + 20, 0x20u + bytes);
    wr16(f + 24, th);
    wr16(f + 26, tw);
    wr32(f + 28, fmt);
    wr32(f + 36, linear);
    wr32(f + 40, bytes);
    wr32(f + 44, 0x18);
    return f;
}

static int open_of(u32 tw, u32 th, u32 fmt, u32 linear, u32 bytes)
{
    const char *why = NULL;
    G2dPages p;
    u32 size;
    u8 *f = sheet(tw, th, fmt, linear, bytes, &size);
    int rc = g2d_pages_open(&p, f, size, &why);

    if (rc > 0 && (p.count != (u32)rc || p.px != f + 0x30)) {
        rc = -100;
    }
    if (rc < 0 && why == NULL) {
        rc = -101;                      /* a refusal says why */
    }
    free(f);
    return rc;
}

static int cell_of(s32 x, s32 y, s32 w, s32 h, s32 s, s32 t, s32 eye, u32 pages, G2dPageRect *r)
{
    const char *why = NULL;
    u8 c[48];
    int rc;

    memset(c, 0, sizeof c);
    wr32(c, (u32)x);
    wr32(c + 4, (u32)y);
    wr32(c + 8, (u32)w);
    wr32(c + 12, (u32)h);
    wr32(c + 16, (u32)s);
    wr32(c + 20, (u32)t);
    wr32(c + 32, (u32)eye);
    rc = g2d_pages_cell(c, pages, r, &why);
    return rc != 0 && why == NULL ? -101 : rc;
}

#define PX(n) ((s32)(n) << 12)

static void test_open(void)
{
    /* one page or less is the game's own sheet */
    BW_CHECK_EQ("one page", open_of(32, 16, 3, 1, 0x4000), 0);
    BW_CHECK_EQ("the small tiled sheet", open_of(18, 8, 3, 0, 0x1200), 0);
    BW_CHECK_EQ("no fixed size", open_of(0xFFFF, 0xFFFF, 3, 0, 0x4000), 0);
    BW_CHECK_EQ("two pages", open_of(32, 32, 3, 1, 0x8000), 2);
    BW_CHECK_EQ("twenty pages", open_of(32, 320, 3, 1, 0x50000), 20);
    BW_CHECK_EQ("256 pages", open_of(32, 4096, 3, 1, 0x400000), 256);
    BW_CHECK_EQ("257 pages", open_of(32, 4112, 3, 1, 0x404000), -1);
    BW_CHECK_EQ("a page and a half", open_of(32, 24, 3, 1, 0x6000), -1);
    BW_CHECK_EQ("a page and a row", open_of(32, 17, 3, 1, 0x4400), -1);
    BW_CHECK_EQ("64 tiles wide", open_of(64, 16, 3, 1, 0x8000), -1);
    BW_CHECK_EQ("256 colours", open_of(32, 16, 4, 1, 0x8000), -1);
    BW_CHECK_EQ("in tiles", open_of(32, 32, 3, 0, 0x8000), -1);
    BW_CHECK_EQ("too few pixels", open_of(32, 32, 3, 1, 0x6000), -1);
    BW_CHECK_EQ("too many pixels", open_of(32, 16, 3, 1, 0x8000), -1);
}

static void test_cells(void)
{
    G2dPageRect r;

    BW_CHECK_EQ("cell", cell_of(-0x3400, 0x3000, PX(105), PX(96), PX(105), PX(2432), 0, 20, &r), 0);
    BW_CHECK_EQ("cell page", r.page, 19);
    BW_CHECK_EQ("cell s", r.s, 105);
    BW_CHECK_EQ("cell t", r.t, 0);
    BW_CHECK_EQ("cell x", r.x, -52);
    BW_CHECK_EQ("cell y", r.y, -48);
    BW_CHECK_EQ("low in its page", cell_of(0, 0, PX(8), PX(28), 0, PX(128 * 3 + 100), 0, 4, &r), 0);
    BW_CHECK_EQ("low in its page, page", r.page, 3);
    BW_CHECK_EQ("low in its page, t", r.t, 100);
    BW_CHECK_EQ("a whole page", cell_of(0, 0, PX(256), PX(128), 0, PX(128 * 255), 0, 256, &r), 0);
    BW_CHECK_EQ("a whole page, page", r.page, 255);
    BW_CHECK_EQ("an empty cell", cell_of(0, 0, 0, 0, 0, 0, 0, 2, &r), 0);
    BW_CHECK_EQ("an empty cell, w", r.w, 0);
    BW_CHECK_EQ("over a page's end", cell_of(0, 0, PX(8), PX(29), 0, PX(100), 0, 4, &r), -1);
    BW_CHECK_EQ("over the right edge", cell_of(0, 0, PX(100), PX(8), PX(157), 0, 0, 4, &r), -1);
    BW_CHECK_EQ("past the sheet", cell_of(0, 0, PX(8), PX(8), 0, PX(512), 0, 4, &r), -1);
    BW_CHECK_EQ("before the sheet", cell_of(0, 0, PX(8), PX(8), 0, PX(-8), 0, 4, &r), -1);
    BW_CHECK_EQ("half a pixel", cell_of(0, 0, PX(8), PX(8), 0x800, 0, 0, 4, &r), -1);
    BW_CHECK_EQ("an eye", cell_of(0, 0, PX(8), PX(8), 0, 0, PX(8), 4, &r), -1);
}

static void test_mosaic(void)
{
    static u8 page[G2D_PAGE_BYTES];
    const G2dPageRect r = { 0, 2, 1, 5, 4, 0, 0 };      /* s 2, t 1, 5 x 4 */
    u32 x, y, bad = 0;

    /* column x has colour x + 1; a clear pixel at the first block's corner */
    for (y = 0; y < G2D_PAGE_H; y++) {
        for (x = 0; x < 16; x += 2) {
            page[y * G2D_PAGE_PITCH + x / 2] = (u8)(((x + 1) & 15) | ((x + 2) & 15) << 4);
        }
    }
    page[1 * G2D_PAGE_PITCH + 1] &= 0xF0;
    g2d_page_mosaic(page, &r, 1);                       /* blocks of 2 */
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 14; x++) {
            const u8 b = page[y * G2D_PAGE_PITCH + x / 2];
            const u32 v = (x & 1) != 0 ? (u32)b >> 4 : b & 15u;
            u32 want = (x + 1) & 15;

            if (y >= 1 && y < 5 && x >= 2 && x < 7) {
                want = x < 4 ? (y < 3 ? 4u : 3u) : x < 6 ? 5u : 7u;
            }
            bad += v != want;
        }
    }
    BW_CHECK_EQ("mosaic, wrong pixels", bad, 0);
}

/* What our own screens make of a long sheet: the picture of the frame's cell. */
static void test_compose(void)
{
    G2dNcgr g;
    G2dNcer e;
    G2dNanr a;
    G2dCell cells[2];
    G2dPageRect rects[2];
    G2dMcNode node;
    G2dMcGroup group;
    G2dNodeFrame at;
    G2dPose pose;
    u8 body[96];
    G2dNanrSequence seq;
    u32 size, k, bad = 0;
    u8 *f = sheet(32, 32, 3, 1, 0x8000, &size);

    /* page 1, row 10, from pixel 3: colours 1 2 3 */
    f[0x30 + 0x4000 + 10 * 128 + 1] = 0x10;
    f[0x30 + 0x4000 + 10 * 128 + 2] = 0x32;
    BW_CHECK_EQ("compose: head", g2d_ncgr_parse_head(&g, f, size), 0);
    memset(&e, 0, sizeof e);
    memset(&a, 0, sizeof a);
    memset(cells, 0, sizeof cells);
    memset(rects, 0, sizeof rects);
    memset(&node, 0, sizeof node);
    memset(&group, 0, sizeof group);
    memset(&at, 0, sizeof at);
    memset(&seq, 0, sizeof seq);
    memset(body, 0, sizeof body);
    e.num_cells = 2;
    e.cells = cells;
    e.rects = rects;
    rects[1].page = 1;
    rects[1].s = 3;
    rects[1].t = 10;
    rects[1].w = 3;
    rects[1].h = 1;
    rects[1].x = -1;
    rects[1].y = 7;
    /* one sequence of one frame: cell 1 */
    a.body = body;
    a.body_size = sizeof body;
    a.num_sequences = 1;
    a.num_elements = 1;
    a.frame_ofs = 0;
    a.frame_data_ofs = 16;
    a.sequences = &seq;
    seq.num_frames = 1;
    wr16(body + 4, 6);
    wr16(body + 6, 0xBEEF);
    wr16(body + 16, 1);
    group.num_nodes = 1;
    group.nodes = &node;
    BW_CHECK_EQ("compose: rc", g2d_compose_pose_frames(&g, &e, &a, &group, &at, 16, &pose), 0);
    BW_CHECK_EQ("compose: width", pose.width, 3 + 4);
    BW_CHECK_EQ("compose: height", pose.height, 1 + 4);
    BW_CHECK_EQ("compose: origin x", pose.ox, 1 + 2);
    BW_CHECK_EQ("compose: origin y", pose.oy, -7 + 2);
    for (k = 0; pose.width == 7 && pose.height == 5 && k < 3; k++) {
        bad += pose.indices[2 * 7 + 2 + k] != k + 1;
    }
    BW_CHECK_EQ("compose: wrong pixels", bad, 0);
    g2d_pose_free(&pose);
    free(f);
}

int main(void)
{
    test_open();
    test_cells();
    test_mosaic();
    test_compose();
    BW_REPORT("test_sheet_pages");
}
