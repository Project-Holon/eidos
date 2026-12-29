/*
 * engine/world/sunk/terrain.c -- what the sunk sprites (sunk.c) read of the player's game: the terrain id of every tile
 * near a battle, kept as the map is built, the class of a species' body, and the pictures of the field's own effects.
 */
#include <stdlib.h>
#include <string.h>

#include "../../../sdk/game_numbers.h"
#include "../../../sdk/plat_thread.h"
#include "../../g3d/hw3d.h"
#include "../map/map.h"
#include "sunk.h"

/* EIDOS_SUNK=0, a test switch: as the game draws them.  A renderer without the surface's line has them so too. */
int sunk_on(void)
{
    static int off = -1;

    if (off < 0) {
        const char *e = getenv("EIDOS_SUNK");

        off = e != NULL && e[0] == '0';
    }
    return !off && g3d_hw_gpu_draws(G3D_SNAP_SUNK);
}

/* The map is built on a thread of its own and may be built again beside the one shown: a table for
 * each. */
typedef struct { const void *priv; int ww, wh; unsigned char *t[2]; } Tiles;
typedef struct { const void *ctx; unsigned chunk; unsigned char t[2][1024]; } Chunk;
static Tiles g_tiles[24];
static Chunk *g_chunk;
static unsigned g_n_chunk, g_cap_chunk;

static void lock(void) { bw_shared_lock(); }
static void unlock(void) { bw_shared_unlock(); }

void sunk_tiles_note(const void *ctx, unsigned chunk, int plane, unsigned i, unsigned terrain)
{
    static unsigned last;
    unsigned k;

    if (!sunk_on() || plane > 1 || i >= 1024u) {
        return;
    }
    lock();
    k = last < g_n_chunk && g_chunk[last].ctx == ctx && g_chunk[last].chunk == chunk ? last : 0u;
    while (k < g_n_chunk && !(g_chunk[k].ctx == ctx && g_chunk[k].chunk == chunk)) {
        k++;
    }
    if (k == g_n_chunk) {
        if (g_n_chunk == g_cap_chunk) {
            Chunk *c = (Chunk *)realloc(g_chunk, (g_cap_chunk + 16u) * sizeof *c);

            if (c == NULL) {
                unlock();
                return;
            }
            g_chunk = c;
            g_cap_chunk += 16u;
        }
        memset(&g_chunk[k], 0, sizeof g_chunk[k]);
        g_chunk[k].ctx = ctx;
        g_chunk[k].chunk = chunk;
        g_n_chunk++;
    }
    last = k;
    g_chunk[k].t[plane][i] = (unsigned char)(terrain > 0xFFu ? 0u : terrain);
    unlock();
}

static void drop(const void *priv)
{
    unsigned i;

    lock();
    for (i = 0; i < sizeof g_tiles / sizeof *g_tiles; i++) {
        if (g_tiles[i].priv == priv) {
            free(g_tiles[i].t[0]);
            free(g_tiles[i].t[1]);
            memset(&g_tiles[i], 0, sizeof g_tiles[i]);
        }
    }
    unlock();
}

/* The chunks of `ctx`, chunk i at tile at[i], to one table for the ground index `priv`. */
void sunk_tiles_done(const void *ctx, const void *priv, unsigned n, const int (*at)[2], int ww, int wh)
{
    static unsigned next;
    Tiles t = { priv, ww, wh, { NULL, NULL } };
    unsigned i, k, r, keep = 0;

    drop(priv);
    t.t[0] = (unsigned char *)calloc((size_t)ww * (size_t)wh, 1);
    t.t[1] = (unsigned char *)calloc((size_t)ww * (size_t)wh, 1);
    lock();
    for (i = 0; i < g_n_chunk; i++) {
        const Chunk *c = &g_chunk[i];

        if (c->ctx != ctx) {
            g_chunk[keep++] = *c;
            continue;
        }
        for (k = 0; c->chunk < n && t.t[0] != NULL && t.t[1] != NULL && k < 2u; k++) {
            for (r = 0; r < 32u; r++) {
                memcpy(&t.t[k][(size_t)(at[c->chunk][1] + (int)r) * (size_t)ww + (size_t)at[c->chunk][0]], &c->t[k][r * 32u], 32);
            }
        }
    }
    g_n_chunk = keep;
    free(g_tiles[next].t[0]);           /* (the oldest: two battles' maps and the field's are kept at most) */
    free(g_tiles[next].t[1]);
    g_tiles[next] = t;
    next = (next + 1u) % (unsigned)(sizeof g_tiles / sizeof *g_tiles);
    unlock();
}

int sunk_terrain(const void *priv, int plane, int at)
{
    unsigned i;
    int v = -1;

    lock();
    for (i = 0; i < sizeof g_tiles / sizeof *g_tiles; i++) {
        const Tiles *t = &g_tiles[i];

        if (t->priv == priv && priv != NULL && t->t[plane & 1] != NULL && at >= 0 && at < t->ww * t->wh) {
            v = t->t[plane & 1][at];
        }
    }
    unlock();
    return v;
}

/* The Pokedex's own class of the species' body (its search by form: a/0/9/8 member 2, a byte a species;
 * zukan_search_engine.c), or 0. */
int sunk_body(int species)
{
    static unsigned char *all;
    static long n = -1;
    BwArcFile arc;

    if (n < 0) {
        n = 0;
        if (bw_arc_open(&arc, GAME_DEX_ARCHIVE) == 0) {
            const long size = bw_arc_member_size(&arc, 2);

            all = size > 0 ? (unsigned char *)malloc((size_t)size) : NULL;
            n = all != NULL && bw_arc_read_member(&arc, 2, all, (u32)size) == size ? size : 0;
            bw_arc_close(&arc);
        }
    }
    return species > 0 && species < n ? all[species] : 0;
}

/* A picture of the field's own effects (a/0/7/5, their resources); the caller frees *rgba. */
int sunk_picture(unsigned member, const char *name, int *w, int *h, unsigned char **rgba)
{
    BwArcFile arc;
    Image img;
    Buf b;
    u8 *raw;
    long n;
    int r = -1;

    if (bw_arc_open(&arc, "a/0/7/5") != 0) {
        return -1;
    }
    n = bw_arc_member_size(&arc, member);
    raw = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
    memset(&img, 0, sizeof img);
    if (raw != NULL && bw_arc_read_member(&arc, member, raw, (u32)n) == n) {
        b.p = raw;
        b.n = (size_t)n;
        r = bmap_decode_in(b, name, name, &img);
        if (r != 0) {
            r = bmap_decode_in(b, name, NULL, &img);
        }
    }
    free(raw);
    bw_arc_close(&arc);
    if (r != 0) {
        return -1;
    }
    *w = img.w;
    *h = img.h;
    *rgba = img.rgba;
    return 0;
}
