/*
 * engine/world/map/walk.c -- the walk tiles of a map chunk: what each tile is
 * and the heights the game has for it.
 */

#include "map.h"
#include "../sunk/sunk.h"
#include "game_addr.h"

/* Overlay 21's two tables the game's tile planes index (field_g3d_tile_plane.c: gTileNormalTable at 0x021DB9A0,
 * s16 triples; gTilePlaneDistTable at 0x021DC158, fx32), read once from the extract beside the data root (the
 * overlay loads at 0x02187F00).  NULL where there is no extract: the heights are then not known. */
#define OV21_BASE GA_OV021_BASE
#define OV21_NORMALS (GA_OV021_TILE_NORMALS - OV21_BASE)
#define OV21_DISTS (GA_OV021_TILE_DISTS - OV21_BASE)
static const u8 *tile_tables(size_t *len)
{
    static u8 *ov;
    static size_t n;
    static int tried;
    static u32 seen;

    if (seen != bw_data_generation()) {
        seen = bw_data_generation();    /* the other version's data: its own overlay file */
        free(ov);
        ov = NULL;
        n = 0;
        tried = 0;
    }
    if (!tried) {
        static const char *const dirs[] = { "overlays_dec", "overlays" };
        int i;

        tried = 1;
        for (i = 0; i < 2 && ov == NULL; i++) {
            char path[1024];
            FILE *f;
            long sz;

            snprintf(path, sizeof path, "%s/../%s/y9_0021.bin", bw_data_root(), dirs[i]);
            f = fopen(path, "rb");
            if (f == NULL) {
                continue;
            }
            fseek(f, 0, SEEK_END);
            sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > (long)OV21_DISTS && (ov = (u8 *)malloc((size_t)sz)) != NULL) {
                if (fread(ov, 1, (size_t)sz, f) != (size_t)sz) {
                    free(ov);
                    ov = NULL;
                } else {
                    n = (size_t)sz;
                }
            }
            fclose(f);
        }
    }
    *len = n;
    return ov;
}

/* The height of the plane (normal index ni, distance index di) at the block's own (x, z), as the game solves it:
 * -(dist + nx x + nz z) / ny, the table's z negated.  0 when the tables do not hold it. */
static int tile_plane_y(const u8 *ov, size_t n, unsigned ni, unsigned di, float x, float z, float *y)
{
    Buf b;
    float nx, ny, nz, dist;

    b.p = ov;
    b.n = n;
    if (ov == NULL || (size_t)OV21_NORMALS + (size_t)ni * 6u + 6u > (size_t)OV21_DISTS || (size_t)OV21_DISTS + (size_t)di * 4u + 4u > n) {
        return 0;
    }
    nx = (float)rds16(b, OV21_NORMALS + ni * 6u) / 4096.0f;
    ny = (float)rds16(b, OV21_NORMALS + ni * 6u + 2u) / 4096.0f;
    nz = -(float)rds16(b, OV21_NORMALS + ni * 6u + 4u) / 4096.0f;
    dist = (float)rds32(b, OV21_DISTS + di * 4u) / 4096.0f;
    if (fabsf(ny) < 1e-6f) {
        return 0;
    }
    *y = -(dist + nx * x + nz * z) / ny;
    return 1;
}

void bmap_add_walk(Ctx *c, Buf bb, unsigned planes, int cx, int cz)
{
    WalkChunk *w = (WalkChunk *)grow(c->walk, &c->walk_cap, c->nwalk + 1u, sizeof *w);
    unsigned pl, i;
    size_t ovn = 0;
    const u8 *ov = tile_tables(&ovn);

    if (w == NULL) {
        return;
    }
    c->walk = w;
    w = &c->walk[c->nwalk];
    w->cx = cx;
    w->cz = cz;
    memset(w->cls, BMAP_TILE_NONE, sizeof w->cls);
    memset(w->enc, 0, sizeof w->enc);
    for (i = 0; i < 32u * 32u; i++) {
        w->y[0][i] = w->y[1][i] = TILE_NO_Y;
    }
    for (pl = 0; pl < planes; pl++) {
        u32 at = rd32(bb, 8u + 4u * pl);

        if ((size_t)at + 4u + 32u * 32u * 8u > bb.n || rd16(bb, at) != 32u || rd16(bb, at + 2u) != 32u) {
            continue;
        }
        for (i = 0; i < 32u * 32u; i++) {
            u32 attr = rd32(bb, at + 8u + i * 8u) & 0x7FFFFFFFu, t = attr & 0xFFFFu;
            u8 k = water_terrain(t) ? BMAP_TILE_WATER
                 : (attr >> 16) & 1u ? BMAP_TILE_BLOCKED : BMAP_TILE_OPEN;
            u8 enc = (attr >> 16) & 4u ? BMAP_TILE_ENCOUNTER : 0u;

            sunk_tiles_note(c, (unsigned)c->nwalk, (int)pl, i, t);

            if ((w->cls[i] & 3u) == BMAP_TILE_NONE || k > (w->cls[i] & 3u)) {
                w->cls[i] = (u8)((w->cls[i] & BMAP_TILE_ENCOUNTER) | k);
            }
            w->cls[i] |= enc;
            if (pl < 2u) {
                /* the tile's own plane at its middle (PackedTile: type in bits 0..1 of the first halfword, the
                 * normal's index above them, then the distance's index; type 2: a split record after the tiles,
                 * a plane a triangle, the middle's by the game's own test; another type: flat at 0) */
                const unsigned h0 = rd16(bb, at + 4u + i * 8u), type = h0 & 3u, di = rd16(bb, at + 6u + i * 8u);
                const float lx = ((float)(i % 32u) + 0.5f) * 16.0f - 256.0f, lz = ((float)(i / 32u) + 0.5f) * 16.0f - 256.0f;
                float y = 0.0f;
                int ok = 1;

                if (type == 0u) {
                    ok = tile_plane_y(ov, ovn, h0 >> 2, di, lx, lz, &y);
                } else if (type == 2u) {
                    const u32 sp = at + 4u + 32u * 32u * 8u + di * 8u;

                    /* (the middle: fracX + fracZ is not under a tile, fracX is not over fracZ: the B triangle either way) */
                    ok = (size_t)sp + 8u <= bb.n && tile_plane_y(ov, ovn, rd16(bb, sp + 2u), rd16(bb, sp + 6u), lx, lz, &y);
                }
                if (ok) {
                    w->y[pl][i] = y;
                    w->enc[pl][i] = (u8)((enc != 0u ? LEVEL_WILD : 0) | (k == BMAP_TILE_WATER ? LEVEL_WATER : 0));
                }
            }
        }
    }
    c->nwalk++;
}
