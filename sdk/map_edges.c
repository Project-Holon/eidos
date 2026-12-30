/*
 * The map past the DS screen's edge on wide screens (#70).
 *
 * The overworld is a grid of map blocks, 32 by 32 tiles each (the map
 * grid, archive a/0/0/9).  The game loads a window of those blocks around
 * the player (the field's 3D mapper, src/game/ov021/field_g3d_mapper.c),
 * and the DS screen never sees past it.  A wide screen does, in two ways:
 *
 *  - Blocks the game has but has not loaded.  The overworld's map type
 *    loads 2 x 2 blocks (sMapTypeTable, ov021), so the loaded edge can be
 *    16 tiles from the player.  A 16:9 screen sees 13 tiles to each side,
 *    21:9 sees 18 and 32:9 sees 26.  In the one-screen layout the window is
 *    3 blocks wide.  With an odd count the game centres the window on the
 *    player's block (FIELD_G3D_MAPPER_GetWindowStartOdd), so at least 32
 *    tiles load on each side.  The game itself runs 3 x 2 windows in other
 *    map types (7, 8, 11).
 *
 *    Two more blocks need room the game's heaps do not have: their buffers
 *    are 0x1B008 bytes each.  The field heap grows by them
 *    (eidos_map_edges_heap), and so does heap 1, which it is carved from,
 *    at boot (stubs/reimpl_02030608.c: arena 0 reaches into the ARM7's part
 *    of main RAM for it).  When that room could not be had the window stays
 *    2 x 2.
 *  - Cells of the grid with no block at all, where the sky showed.  The
 *    game fills the space around its places with blocks of no zone
 *    (forest, sea, desert: the cells between Nacrene and Pinwheel, the sea
 *    north of Route 8).  The table k_fills puts the same filler blocks into
 *    empty cells that a walkable tile's view reaches, one place at a time,
 *    each chosen by looking at it.  Only empty cells are filled, so no
 *    place's own map changes, and none of them touches a walkable tile, so
 *    no new ground can be walked on.
 *
 * The fills go into the game's own grid of blocks (MapMatrix.mapGrid) when
 * the field sets its mapper up: the mapper keeps a pointer to that grid, so
 * the map replacement the game makes there later still reaches it.  The
 * zone grid beside it is not touched, so a filled cell has no zone, as the
 * game's own filler cells.  A battle on the real map builds from the
 * mapper's grid (sdk/battle_view.c note_field_maps, bmap_set_field_matrix),
 * so the fills are in battles too.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat_thread.h"
#include "port.h"
#include "vfs.h"

extern int eidos_ui_enabled(void) __attribute__((weak));

#define NO_BLOCK 0xFFFFFFFFu
#define GRID_MAX 900u

typedef struct {
    unsigned short matrix;      /* the map grid (archive a/0/0/9 member) */
    unsigned char cx, cz;       /* the cell */
    unsigned block;             /* the map block put there */
} EdgeFill;

/*
 * The overworld's grid (matrix 0): every empty cell a 32:9 view from a reachable tile shows.  A cell beside one of
 * the game's filler blocks takes that block; the others take the filler of the ground around them: 204 the
 * north-west's (Icirrus, Twist Mountain, Route 7), 106 the open sea (Driftveil's coast, Liberty Garden's island),
 * 104 the forest (Routes 5, 10 to 16, Pinwheel Forest).  Where no block of the game goes on with what the edge
 * shows, the cell is built (k_built below).
 */
static const EdgeFill k_fills[] = {
#include "map_edges_fills.inc"
};

/*
 * Cells of the overworld's grid that are built (sdk/map_blocks.c): no block of the game goes on with what the map
 * shows at that edge (a hill that ends, a fence line, a coast), so the cell is made of copies of the tiles beside
 * it.  Each recipe is written by hand, tile by tile (tools/map_edge_recipes.py, which says why).  `replace`: the
 * cell holds one of the game's filler blocks, and the built one takes its place (the sea under a new coast needs
 * the coast's foam; a filler sea that sat higher than the water beside it left a gap).
 *
 * Skyarrow Bridge's rows (grid 133) are patches: the game's own block with triangles of its model taken out and
 * put in (sdk/map_blocks.c "p"), in place of that block.  On the south stairs the camera looks east, and a wide
 * screen saw the sea under the band of trees north of the stairs, where the DS screen ends on land (#80).  The
 * rows are made by tools/map_edge_recipes_skyarrow.py, which says what each triangle is.
 *
 * Castelia City's harbour road (grid 132) has its sky in one block, as pieces that face the camera: a patch carries
 * them on past both ends (tools/map_edge_recipes_castelia.py).
 */
typedef struct {
    unsigned short matrix;      /* the map grid */
    unsigned char cx, cz;       /* the cell */
    unsigned char replace;      /* 1: in place of the game's block there */
    const char *recipe;         /* the block built for it */
    unsigned short zone;        /* only when the field starts in this zone or another of its area, which has the same
                                 * textures (a view that a place behind a door or a gate must not see), its row before
                                 * the cell's other one; 0: always */
} BuiltCell;

static const BuiltCell k_built[] = {
#include "map_edges_recipes.inc"
#include "map_edges_skyarrow.inc"
#include "map_edges_castelia.inc"
};

/*
 * Cells outside a small map's own grid.  Some places are a map of their own, a grid of a few cells that the game
 * loads whole (layout 0), and a wide screen sees past the grid's edge.  Such a cell has no entry in the game's grid,
 * so it gets a block built here (sdk/map_blocks.c recipes), put into a spare slot of a wider window
 * (eidos_map_edges_layout).  West and east cells only (cx < 0 or cx >= the grid's width): the view sees no further
 * north or south than the DS screen.  Each recipe goes on with what the map shows at its edge, from the same block.
 */
typedef struct {
    unsigned short matrix;      /* the map grid (archive a/0/0/9 member) */
    signed char cx, cz;         /* the cell, outside the grid */
    const char *recipe;         /* the block built for it */
} OutsideCell;

static const OutsideCell k_outside[] = {
    /* Anville Town (matrix 128, 2 x 2 cells: blocks 157 158 / 159 160) */
#include "map_edges_anville.inc"
    /* Desert Resort (matrix 103, 3 x 3 cells: blocks 347 350 353 / 348 351 354 / 349 352 355) */
#include "map_edges_desert.inc"
};

#define BLOCK_ROOM (2u * (0x1B008u + 0x1000u))   /* two block buffers of map type 0, and their slot records */

static int g_granted;                   /* heap 1 got BLOCK_ROOM at boot */

static int on(void)
{
    return eidos_ui_enabled != NULL && eidos_ui_enabled();
}

static int trace(void)
{
    const char *t = getenv("EIDOS_MAP_EDGES_TRACE");

    return t != NULL && t[0] != '\0' && t[0] != '0';
}

/* The room heap 1 asks for at boot (stubs/reimpl_02030608.c); EIDOS_MAP_EDGES_HEAP=0 asks for none. */
unsigned eidos_map_edges_game_heap(void)
{
    const char *t = getenv("EIDOS_MAP_EDGES_HEAP");

    return t != NULL && t[0] == '0' ? 0u : BLOCK_ROOM;
}

void eidos_map_edges_grant(int granted)
{
    g_granted = granted;
    if (trace()) {
        fprintf(stderr, "map edges: the game's heap 1 %s the room of two more map blocks\n",
                granted ? "has" : "does not have");
    }
}

/*
 * Camera stops.  Where the map ends at a transition (the drawbridge west of Route 5 is a map of its own,
 * entered at the cell's edge), a wide screen would show the empty grid past it.  There the view stops at
 * the edge: as the player walks on toward it, the camera no longer follows sideways, and the edge stays
 * at the screen's side.  The view is moved sideways in the clip space (g3d_mtx_set_view_shift), by what
 * the edge would come inside the screen.  At the player's distance the DS screen is 256 map units wide
 * (a tile is 16 pixels and 16 units), and the wide screen's view scale (kx) says how much more it shows.
 */
typedef struct {
    unsigned short zone;
    int side;                           /* -1: the edge is west of the player, +1: east */
    int edge_x;                         /* the edge, in map units */
    int z0, z1;                         /* the rows (map units) where the stop holds */
} CameraStop;

static const CameraStop k_stops[] = {
#include "map_edges_stops.inc"
};

typedef struct { int x, y, z; } EdgeVec;
extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) __attribute__((weak));
extern unsigned short ov021_FIELDMAP_GetZoneId(void *fieldMap) __attribute__((weak));
extern void *ov010_FLDMMDL_SysSearchPlayer(void *sys) __attribute__((weak));
extern void ov010_FLDMMDL_GetPos(const void *mmdl, EdgeVec *out) __attribute__((weak));
extern void g3d_mtx_set_view_shift(int sx);
extern void g3d_mtx_view_scale(int *kx, int *ky);

static void *g_field;                   /* the field, while it runs */
static unsigned g_field_steps;          /* its steps and pictures so far */

/* The field while it runs (NULL: none), and a count of its steps and of its pictures between two
 * ticks (sdk/field_time.c): one that moved since
 * the last frame says the field drew that frame (sdk/field_clouds.c). */
void *eidos_map_edges_field(unsigned *steps)
{
    if (steps != NULL) {
        *steps = g_field_steps;
    }
    return g_field;
}

/* stubs/ov/patch_ov021_fieldmap.c: after each step of the field (NULL: the field has ended). */
void eidos_map_edges_shift(void *fieldMap);
void eidos_map_edges_camera(void *fieldMap)
{
    g_field = fieldMap;
    eidos_map_edges_shift(fieldMap);
}

/* The field's grid of blocks, for the trace: where the view reaches a cell that has none. */
static struct {
    const unsigned *grid;
    unsigned matrix, w, h;
    int x, z;                           /* the tile it was looked at from */
} g_look;

/* EIDOS_MAP_EDGES_TRACE: each empty cell in view, when the player has gone to another tile.  The view reaches the same
 * to both sides, 17 tiles north and 6 south at the DS camera's angle. */
static void trace_empty(unsigned zone, const EdgeVec *p, int kx)
{
    const int half = kx > 0 ? (8 * 4096 + kx - 1) / kx : 8, x = p->x >> 16, z = p->z >> 16;
    int cx, cz;

    if (g_look.grid == NULL || (x == g_look.x && z == g_look.z)) {
        return;
    }
    g_look.x = x;
    g_look.z = z;
    for (cz = (z - 17) >> 5; cz <= (z + 6) >> 5; cz++) {
        for (cx = (x - half) >> 5; cx <= (x + half) >> 5; cx++) {
            if (cx < 0 || cz < 0 || cx >= (int)g_look.w || cz >= (int)g_look.h ||
                g_look.grid[(unsigned)cz * g_look.w + (unsigned)cx] == NO_BLOCK) {
                fprintf(stderr, "map edges: zone %u tile %d,%d sees grid %u cell %d,%d: empty\n", zone, x, z,
                        g_look.matrix, cx, cz);
            }
        }
    }
}

/* Where the view stops, from the player's place now: also for each picture between two ticks (sdk/field_time.c). */
void eidos_map_edges_shift(void *fieldMap)
{
    float shift = 0.0f;
    unsigned i;

    if (fieldMap != NULL) {
        g_field_steps++;
    }
    if (fieldMap != NULL && on() && ov021_FIELDMAP_GetMmdlSys != NULL && ov010_FLDMMDL_GetPos != NULL) {
        void *sys = ov021_FIELDMAP_GetMmdlSys(fieldMap);
        void *me = sys != NULL ? ov010_FLDMMDL_SysSearchPlayer(sys) : NULL;
        unsigned zone = ov021_FIELDMAP_GetZoneId(fieldMap);

        if (me != NULL) {
            EdgeVec p;
            int kx = 4096, ky = 4096;

            ov010_FLDMMDL_GetPos(me, &p);
            g3d_mtx_view_scale(&kx, &ky);
            if (trace()) {
                trace_empty(zone, &p, kx);
            }
            for (i = 0; i < sizeof k_stops / sizeof k_stops[0]; i++) {
                const CameraStop *c = &k_stops[i];
                float px = (float)p.x / 4096.0f, pz = (float)p.z / 4096.0f, at;

                if (c->zone != zone || pz < (float)c->z0 || pz >= (float)c->z1) {
                    continue;
                }
                /* where the edge falls on the screen, -1 (left) to 1 (right) */
                at = ((float)c->edge_x - px) / 128.0f * ((float)kx / 4096.0f);
                at -= (float)c->side * 0.03f;   /* (a little more: the rows far from the camera fall slightly further in) */
                if (c->side < 0 && at > -1.0f) {
                    shift = -1.0f - at;
                } else if (c->side > 0 && at < 1.0f) {
                    shift = 1.0f - at;
                }
            }
        }
    }
    g3d_mtx_set_view_shift((int)(shift * 4096.0f));
}

/* Does the window grow?  The clipped 2 x 2 window (layout 1) only: a linear map loads every block. */
static int widened(unsigned cols, unsigned rows, unsigned layout)
{
    return g_granted && on() && layout == 1u && cols == 2u && rows == 2u;
}

static unsigned g_window_file_max;      /* the field runs in the sliding window: the biggest block file its buffers hold */
static int outside_room(unsigned zone, unsigned cols, unsigned rows, unsigned layout, unsigned block_buffer);
static unsigned outside_window(unsigned cols, unsigned rows, unsigned layout);

unsigned eidos_map_edges_cols(unsigned cols, unsigned rows, unsigned layout)
{
    unsigned n = widened(cols, rows, layout) ? 3u : outside_window(cols, rows, layout);

    if (trace()) {
        fprintf(stderr, "map edges: window of map blocks %u x %u (layout %u), the game's %u x %u\n", n, rows, layout, cols,
                rows);
    }
    return n;
}

/* The field heap's extra room, for the map type's window, when the field starts in `zone`
 * (stubs/ov/patch_ov021_field_event_check.c). */
static unsigned g_start_zone;           /* where the field starts: k_built's rows for one zone */

unsigned eidos_map_edges_heap(unsigned cols, unsigned rows, unsigned layout, unsigned block_buffer, unsigned zone)
{
    g_start_zone = zone;
    g_window_file_max = 0;
    if (widened(cols, rows, layout)) {
        g_window_file_max = block_buffer > 8u ? block_buffer - 8u : 0u;
        return 2u * (block_buffer + 0x1000u) <= BLOCK_ROOM ? BLOCK_ROOM : 0u;
    }
    return outside_room(zone, cols, rows, layout, block_buffer) ? BLOCK_ROOM : 0u;
}

/* One fill of the test switch EIDOS_MAP_EDGES_FILL ("matrix:cx,cz=block;..."), or NULL at its end. */
static const char *test_fill(const char *s, EdgeFill *f)
{
    unsigned m, x, z, b;
    int n = 0;

    if (s == NULL || sscanf(s, "%u:%u,%u=%u%n", &m, &x, &z, &b, &n) != 4) {
        return NULL;
    }
    f->matrix = (unsigned short)m;
    f->cx = (unsigned char)x;
    f->cz = (unsigned char)z;
    f->block = b;
    s += n;
    return *s == ';' ? s + 1 : s;
}

static void put(unsigned *grid, unsigned w, unsigned h, unsigned matrix, const EdgeFill *f)
{
    unsigned i = f->cz * w + f->cx;

    if (f->matrix != matrix || f->block == NO_BLOCK || f->cx >= w || f->cz >= h || grid[i] != NO_BLOCK) {
        return;                         /* (another grid, outside it, or a cell the game uses) */
    }
    grid[i] = f->block;
    if (trace()) {
        fprintf(stderr, "map edges: grid %u cell %u,%u gets block %u\n", matrix, f->cx, f->cz, f->block);
    }
}

/* Puts the fills of this map grid into its empty cells. */
/*
 * Map blocks made here, past the end of the game's own (a/0/0/8): each is
 * put into the engine's layer of members in memory (bw_vfs_mem_set, root
 * ""), so the field's loader and the battle map's reader both read it as one
 * of the game's members.  g_made[k] is the member made from recipe k.
 */
#define MADE_MAX 256u
#define BLOCK_FILE_MAX 0x1B000u         /* the overworld's block buffer (0x1B008 bytes), less a little */
static unsigned g_made_count;           /* members made so far */
static unsigned g_made_base;            /* the first one's index: the archive's count when they were made */
static u32 g_made_size[MADE_MAX];       /* each one's size in bytes */

/* One member of the map blocks' archive, read whole (NULL when it cannot be). */
static u8 *read_block(u32 member, u32 *size, u32 *count)
{
    BwArcFile arc;
    long n;
    u8 *buf = NULL;

    *size = 0;
    if (bw_arc_open(&arc, "a/0/0/8") != 0) {
        return NULL;
    }
    if (count != NULL) {
        *count = arc.count;
    }
    n = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (n > 0 && (buf = (u8 *)malloc((size_t)n)) != NULL && bw_arc_read_member(&arc, member, buf, (u32)n) != n) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    *size = n > 0 ? (u32)n : 0u;
    return buf;
}

/* `b` (size bytes) as a new member past the game's map blocks: its index, or NO_BLOCK. */
static unsigned make_member(const u8 *b, u32 size, const char *what)
{
    unsigned id;

    if (b == NULL || g_made_count >= MADE_MAX) {
        return NO_BLOCK;
    }
    if (g_made_count == 0u) {
        u32 n = 0, count = 0;
        u8 *probe = read_block(0, &n, &count);

        free(probe);
        g_made_base = count;
    }
    id = g_made_base + g_made_count;
    if (bw_vfs_mem_set("", "a/0/0/8", id, b, size) != 0) {
        return NO_BLOCK;
    }
    g_made_size[g_made_count] = size;
    g_made_count++;
    if (trace()) {
        fprintf(stderr, "map edges: map block %u made (%s, %u bytes)\n", id, what, (unsigned)size);
    }
    return id;
}

/* A new member that is a byte copy of block `src` (the injection test, EIDOS_MAP_EDGES_COPY). */
static unsigned make_copy(unsigned src)
{
    u32 size = 0;
    u8 *b = read_block(src, &size, NULL);
    unsigned id = make_member(b, size, "a copy");

    free(b);
    return id;
}

extern int eidos_map_blocks_build(const char *recipe, u8 **out, u32 *out_size);   /* sdk/map_blocks.c */

/*
 * The overworld's built cells made ahead.  Its grid takes them all at once when the field first opens there, and
 * the game stood still for as long as that took (17 blocks, about 80 ms on a fast PC).  So a thread beside the game
 * builds them from the run's first frames in the one-screen layout on, while the logos show.  It only builds: the
 * blocks become members on the game's thread, in the table's order, when the grid asks for them, so each has the
 * index it always had.  A field that opens before the thread is through stops it after its current block and builds
 * the others itself.
 *
 * The new members make the archive's merged image out of date, and the next open packs it again (18 MB read, 20 MB
 * written: sdk/vfs_narc.c).  The thread does that open too, once the members are in.  Not on the Vita, where the
 * title screen has no 20 MB to spare for it: there the field's first open does it.
 *
 * The host has one thread for such work and the battle's maps need it too, so it is given back as soon as the work
 * is done (eidos_map_edges_ahead_frame, each frame).  The builder keeps its state in statics: every build on the
 * game's thread waits for this one first (ahead_take).
 * EIDOS_MAP_EDGES_NO_AHEAD=1 turns it off.
 */
#define BUILT_N (sizeof k_built / sizeof k_built[0])

static struct {
    BwThread *thread;
    volatile int stop, done;
    int tried;                          /* started in this run, or not to be */
    int opening;                        /* the members are in: the thread opens the archive */
    u8 *b[BUILT_N];                     /* built, and not taken yet */
    u32 size[BUILT_N];
} g_ahead;
static unsigned g_built_block[BUILT_N];         /* each built cell's member (NO_BLOCK: it built nothing) */
static unsigned char g_built_made[BUILT_N];

static void ahead_main(void *arg)
{
    unsigned i;

    (void)arg;
    for (i = 0; i < BUILT_N && !g_ahead.stop; i++) {
        if (k_built[i].matrix == 0u && !g_built_made[i] &&
            eidos_map_blocks_build(k_built[i].recipe, &g_ahead.b[i], &g_ahead.size[i]) != 0) {
            g_ahead.b[i] = NULL;        /* (the grid's own try says so) */
        }
    }
    g_ahead.done = 1;
}

/* The archive with the new members, packed and left in the cache. */
static void ahead_open(void *arg)
{
    BwArcFile arc;

    (void)arg;
    if (bw_arc_open(&arc, "a/0/0/8") == 0) {
        bw_arc_close(&arc);
    }
    g_ahead.done = 1;
}

static void read_tests(void);
static unsigned make_built(const char *recipe, int at);

/* The blocks built, as members.  The test cells' come first, as they do when the field makes them. */
static void ahead_members(void)
{
    unsigned i, n = 0;

    read_tests();
    for (i = 0; i < BUILT_N; i++) {
        if (g_ahead.b[i] != NULL) {
            g_built_block[i] = make_built(k_built[i].recipe, (int)i);
            g_built_made[i] = 1;
            n++;
        }
    }
    if (n == 0u) {
        return;
    }
    bw_vfs_flush_path("a/0/0/8");
#if !defined(__vita__)
    g_ahead.stop = g_ahead.done = 0;
    g_ahead.opening = 1;
    g_ahead.thread = bw_thread_start_beside(ahead_open, NULL);
#endif
}

/* The thread's end, waited for. */
void eidos_map_edges_ahead_wait(void)
{
    if (g_ahead.thread != NULL) {
        bw_thread_join(g_ahead.thread);
        g_ahead.thread = NULL;
    }
}

/* A page waits for the thread's place: no crawling on a busy PC. */
void eidos_map_edges_ahead_raise(void)
{
    if (!g_ahead.done) {
        bw_thread_beside_raise(g_ahead.thread);
    }
}

/* Each frame of the game: 1 while the thread works.  Once it is through, it is given back.  `idle`: no other work
 * has the thread, so the build may start (once a run, and in the one-screen layout only: no other shows the cells). */
int eidos_map_edges_ahead_frame(int idle)
{
    if (g_ahead.thread != NULL && g_ahead.done) {
        eidos_map_edges_ahead_wait();
        if (!g_ahead.opening && !g_ahead.stop) {
            ahead_members();
        }
    }
    if (idle && !g_ahead.tried && on()) {
        g_ahead.tried = 1;
        if (bw_thread_beside() && getenv("EIDOS_MAP_EDGES_NO_AHEAD") == NULL) {
            g_ahead.stop = g_ahead.done = 0;
            g_ahead.thread = bw_thread_start_beside(ahead_main, NULL);
        }
    }
    return g_ahead.thread != NULL;
}

/* The run starts and its mods are known (engine/boot/run.c).  Blocks of a run before this one are dropped: its mods
 * may have been others. */
void eidos_map_edges_ahead_reset(void)
{
    unsigned i;

    g_ahead.stop = 1;
    eidos_map_edges_ahead_wait();
    for (i = 0; i < BUILT_N; i++) {
        free(g_ahead.b[i]);
        g_ahead.b[i] = NULL;
    }
    g_ahead.tried = g_ahead.opening = 0;
}

/* The block of k_built[at] when it was built ahead (the caller frees it), or NULL (also for a recipe of no such cell,
 * at = -1).  The builder is free afterwards. */
static u8 *ahead_take(int at, u32 *size)
{
    u8 *b = NULL;

    if (at >= 0 && k_built[at].matrix == 0u) {
        g_ahead.stop = 1;               /* (the grid wants them all now: no waiting for a thread of low priority) */
        g_ahead.tried = 1;              /* (and builds the others itself: nothing is left for the thread) */
    }
    eidos_map_edges_ahead_wait();
    if (at >= 0) {
        b = g_ahead.b[at];
        *size = g_ahead.size[at];
        g_ahead.b[at] = NULL;
    }
    return b;
}

/* A new member built from a recipe (sdk/map_blocks.c), k_built[at]'s or (-1) another. */
static unsigned make_built(const char *recipe, int at)
{
    u32 size = 0;
    u8 *b = ahead_take(at, &size);
    const int ahead = b != NULL;
    unsigned id;

    if (!ahead && eidos_map_blocks_build(recipe, &b, &size) != 0) {
        if (trace()) {
            fprintf(stderr, "map edges: the recipe \"%s\" built nothing\n", recipe);
        }
        return NO_BLOCK;
    }
    if (size > BLOCK_FILE_MAX) {
        /* the field's block buffer holds a block's whole file: a bigger one would run past it */
        fprintf(stderr, "map edges: a recipe built %u bytes, more than a map block's %u: left out\n",
                (unsigned)size, (unsigned)BLOCK_FILE_MAX);
        free(b);
        return NO_BLOCK;
    }
    id = make_member(b, size, ahead ? "built ahead" : "built");
    {
        /* EIDOS_MAP_BLOCKS_DUMP=DIR: each built block also as DIR/<member>.bin, to look at outside the game */
        const char *dir = getenv("EIDOS_MAP_BLOCKS_DUMP");

        if (dir != NULL && dir[0] != '\0' && id != NO_BLOCK) {
            char path[1024];
            FILE *f;

            snprintf(path, sizeof path, "%s/%u.bin", dir, id);
            if ((f = fopen(path, "wb")) != NULL) {
                fwrite(b, 1, size, f);
                fclose(f);
            }
        }
    }
    free(b);
    return id;
}

/*
 * The test switches, to try blocks without a new build.  A cell is written "[MATRIX@]CX,CZ" (matrix 0 when it is
 * left out), and CX and CZ may be negative.  A cell inside the grid takes the block when the cell is empty, as
 * k_fills does.  A cell west or east of the grid is one of the map's outside cells, in place of k_outside's there.
 *   EIDOS_MAP_EDGES_COPY   "cell=src;cell=src": a byte copy of block src, as a new member
 *   EIDOS_MAP_EDGES_BUILD  "cell:recipe|cell:recipe": a block built from a recipe (sdk/map_blocks.c has its parts,
 *                          '+' for a space); "cell!:recipe" replaces a block the game has there (one of its filler
 *                          blocks), on purpose
 */
typedef struct {
    unsigned matrix;
    int cx, cz;
    unsigned block;
    int replace;                        /* 1: the cell holds one of the game's filler blocks, replaced on purpose */
} TestCell;

static TestCell g_test[MADE_MAX];       /* made once, put into each grid the field sets up */
static unsigned g_test_n;
static int g_test_read;

/* A test cell's place, "[MATRIX@]CX,CZ": the characters read, or 0 when there is none. */
static int test_cell(const char *s, TestCell *t)
{
    unsigned m = 0;
    int x = 0, z = 0, n = 0;

    if (sscanf(s, "%u@%d,%d%n", &m, &x, &z, &n) != 3) {
        m = 0;
        n = 0;
        if (sscanf(s, "%d,%d%n", &x, &z, &n) != 2) {
            return 0;
        }
    }
    t->matrix = m;
    t->cx = x;
    t->cz = z;
    t->block = NO_BLOCK;
    t->replace = 0;
    return n;
}

static void read_tests(void)
{
    static char recipe[16384];          /* (a recipe of many small parts runs to a few thousand characters) */
    const char *s;

    if (g_test_read) {
        return;
    }
    g_test_read = 1;
    s = getenv("EIDOS_MAP_EDGES_COPY");
    while (s != NULL && g_test_n < MADE_MAX) {
        TestCell *t = &g_test[g_test_n];
        int n = test_cell(s, t), k = 0;
        unsigned src;

        if (n == 0 || sscanf(s + n, "=%u%n", &src, &k) != 1) {
            break;
        }
        t->block = make_copy(src);
        g_test_n++;
        s += n + k;
        s = *s == ';' ? s + 1 : NULL;
    }
    s = getenv("EIDOS_MAP_EDGES_BUILD");
    while (s != NULL && g_test_n < MADE_MAX) {
        TestCell *t = &g_test[g_test_n];
        int n = test_cell(s, t);
        const char *end;
        size_t len;
        char *u;

        if (n == 0 || !(s[n] == ':' || (s[n] == '!' && s[n + 1] == ':'))) {
            break;
        }
        t->replace = s[n] == '!';
        n += t->replace ? 2 : 1;
        end = strchr(s + n, '|');
        len = end != NULL ? (size_t)(end - (s + n)) : strlen(s + n);
        if (len >= sizeof recipe) {
            len = sizeof recipe - 1u;
        }
        memcpy(recipe, s + n, len);
        recipe[len] = '\0';
        /* ('+' for a space: a shell splits the switch's value at its spaces; texture names hold '_') */
        for (u = recipe; *u != '\0'; u++) {
            if (*u == '+') {
                *u = ' ';
            }
        }
        t->block = make_built(recipe, -1);
        g_test_n++;
        s = end != NULL ? end + 1 : NULL;
    }
    if (g_test_n != 0u) {
        bw_vfs_flush_path("a/0/0/8");
    }
}

/* The test cells inside this grid. */
static void test_inside(unsigned matrix, unsigned *grid, unsigned w, unsigned h)
{
    unsigned i;

    for (i = 0; i < g_test_n; i++) {
        const TestCell *t = &g_test[i];
        EdgeFill f;

        if (t->matrix != matrix || t->block == NO_BLOCK || t->cx < 0 || t->cz < 0 || (unsigned)t->cx >= w ||
            (unsigned)t->cz >= h) {
            continue;
        }
        if (t->replace) {
            grid[(unsigned)t->cz * w + (unsigned)t->cx] = t->block;
            if (trace()) {
                fprintf(stderr, "map edges: grid %u cell %d,%d replaced by block %u\n", matrix, t->cx, t->cz,
                        t->block);
            }
            continue;
        }
        f.matrix = (unsigned short)matrix;
        f.cx = (unsigned char)t->cx;
        f.cz = (unsigned char)t->cz;
        f.block = t->block;
        put(grid, w, h, matrix, &f);
    }
}

/*
 * The outside cells of a small map (k_outside).  When the field starts in such a map (the heap's size is asked
 * for its zone, outside_room), the window gets the slots they need on one side, as long as heap 1 had the room at
 * boot (g_granted).  When the mapper is set up for that grid (eidos_map_edges_fill), their blocks go into the grid's
 * entries past the map's own: entry w * h + k for the k-th cell.  The grid's size stays the game's, so its blocks
 * are laid out as before and the player cannot walk outside it (FIELD_G3D_MAPPER_IsOutsideGrid).  After each layout
 * (eidos_map_edges_layout) the cells on the player's side of the map go into the spare slots.  One side at a time is
 * enough: from the middle of the map the 32:9 view (26 tiles to each side) reaches neither edge of a map two cells
 * (64 tiles) wide, so the cells change sides there unseen.
 *
 * A map that loads as the sliding window (layout 1: the Desert Resort, 3 x 3 cells) needs no more slots: the game
 * leaves the window's slots past the grid's edge empty, and the outside cells go there (eidos_map_edges_window).
 */
#define OUT_MAX 8u

typedef struct {
    unsigned matrix, w, h;              /* the grid (NO_BLOCK: none) */
    unsigned n;                         /* its outside cells */
    int cx[OUT_MAX], cz[OUT_MAX];
    unsigned block[OUT_MAX];
    unsigned side;                      /* the most cells on one side: the spare slots they take */
    unsigned slots;                     /* the window's slots when it was widened for them, else 0 */
    int window;                         /* the map loads as the sliding window (layout 1) */
} Outside;

static Outside g_cur = { NO_BLOCK, 0, 0, 0, { 0 }, { 0 }, { 0 }, 0, 0, 0 };    /* the grid the field set up last */
static unsigned g_tab_block[sizeof k_outside / sizeof k_outside[0]];        /* k_outside's blocks, built once */
static unsigned char g_tab_made[sizeof k_outside / sizeof k_outside[0]];

/* The window the field heap was sized for: the matrix, the game's columns and rows, the wider columns, and the
 * biggest block file the map type's block buffer holds. */
static struct {
    unsigned matrix, game_cols, rows, cols, file_max;
} g_room = { NO_BLOCK, 0, 0, 0, 0 };

extern unsigned ZONEDATA_GetMatrixId(unsigned zone) __attribute__((weak));
extern u16 ZONEDATA_GetAreaId(u16 zone) __attribute__((weak));

/* A map grid's size, from its file (a/0/0/9: u16 width at +4, u16 height at +6). */
static int matrix_size(unsigned matrix, unsigned *w, unsigned *h)
{
    BwArcFile arc;
    long n;
    u8 *buf;
    int ok = 0;

    if (bw_arc_open(&arc, "a/0/0/9") != 0) {
        return 0;
    }
    n = matrix < arc.count ? bw_arc_member_size(&arc, matrix) : -1;
    if (n >= 8 && (buf = (u8 *)malloc((size_t)n)) != NULL) {
        if (bw_arc_read_member(&arc, matrix, buf, (u32)n) == n) {
            *w = (unsigned)buf[4] | (unsigned)buf[5] << 8;
            *h = (unsigned)buf[6] | (unsigned)buf[7] << 8;
            ok = *w != 0u && *h != 0u;
        }
        free(buf);
    }
    bw_arc_close(&arc);
    return ok;
}

/* A block's file size: a member made here, or one of the game's. */
static u32 block_size(unsigned block)
{
    BwArcFile arc;
    long n = -1;

    if (block >= g_made_base && block - g_made_base < g_made_count) {
        return g_made_size[block - g_made_base];
    }
    if (bw_arc_open(&arc, "a/0/0/8") == 0) {
        n = block < arc.count ? bw_arc_member_size(&arc, block) : -1;
        bw_arc_close(&arc);
    }
    return n > 0 ? (u32)n : 0xFFFFFFFFu;
}

/* The outside cells of grid `matrix` (w x h cells) whose blocks are at most file_max bytes. */
static void outside_collect(unsigned matrix, unsigned w, unsigned h, u32 file_max, Outside *o)
{
    const unsigned tab = sizeof k_outside / sizeof k_outside[0];
    unsigned i, k, west = 0, east = 0;
    int made = 0;

    memset(o, 0, sizeof *o);
    o->matrix = matrix;
    o->w = w;
    o->h = h;
    read_tests();
    /* the test cells first: they stand in for the table's at the same cell */
    for (i = 0; i < g_test_n + tab; i++) {
        int cx, cz, dup = 0;
        unsigned b;

        if (i < g_test_n) {
            if (g_test[i].matrix != matrix) {
                continue;
            }
            cx = g_test[i].cx;
            cz = g_test[i].cz;
            b = g_test[i].block;
        } else {
            const unsigned j = i - g_test_n;

            if (k_outside[j].matrix != matrix) {
                continue;
            }
            cx = k_outside[j].cx;
            cz = k_outside[j].cz;
            for (k = 0; k < o->n; k++) {
                dup |= o->cx[k] == cx && o->cz[k] == cz;
            }
            if (dup) {
                continue;
            }
            if (!g_tab_made[j]) {
                g_tab_made[j] = 1;
                g_tab_block[j] = make_built(k_outside[j].recipe, -1);
                made = 1;
            }
            b = g_tab_block[j];
        }
        if (cz < 0 || cz >= (int)h || (cx >= 0 && cx < (int)w)) {
            continue;                   /* (not west or east of the grid) */
        }
        if (b == NO_BLOCK || block_size(b) > file_max || o->n >= OUT_MAX) {
            continue;
        }
        o->cx[o->n] = cx;
        o->cz[o->n] = cz;
        o->block[o->n] = b;
        o->n++;
        if (cx < 0) {
            west++;
        } else {
            east++;
        }
    }
    if (made) {
        bw_vfs_flush_path("a/0/0/8");
    }
    o->side = west > east ? west : east;
    if (w * h + o->n > GRID_MAX) {
        o->n = 0;
        o->side = 0;
    }
}

/* The field starts in `zone`: does its map get outside cells, and with them a wider window?  1 when the window
 * needs more heap (BLOCK_ROOM covers it). */
static int outside_room(unsigned zone, unsigned cols, unsigned rows, unsigned layout, unsigned block_buffer)
{
    unsigned m, w = 0, h = 0, c;
    Outside o;

    g_room.matrix = NO_BLOCK;
    if (!g_granted || !on() || layout != 0u || rows == 0u || ZONEDATA_GetMatrixId == NULL || block_buffer <= 8u) {
        return 0;
    }
    m = ZONEDATA_GetMatrixId(zone);
    if (!matrix_size(m, &w, &h) || w * h > cols * rows) {
        return 0;                       /* (more blocks than slots: the game lays the map out as a window) */
    }
    outside_collect(m, w, h, block_buffer - 8u, &o);
    if (o.side == 0u) {
        return 0;
    }
    c = (w * h + o.side + rows - 1u) / rows;
    c = c > cols ? c : cols;
    if (c > 255u || (c - cols) * rows * (block_buffer + 0x1000u) > BLOCK_ROOM) {
        return 0;
    }
    g_room.matrix = m;
    g_room.game_cols = cols;
    g_room.rows = rows;
    g_room.cols = c;
    g_room.file_max = block_buffer - 8u;
    if (trace()) {
        fprintf(stderr, "map edges: zone %u, grid %u (%u x %u): %u cells outside it, window %u x %u (block buffer %u)\n",
                zone, m, w, h, o.n, c, rows, block_buffer);
    }
    return c != cols;
}

/* The mapper's window for the grid just set up: wider when the heap was sized for its outside cells. */
static unsigned outside_window(unsigned cols, unsigned rows, unsigned layout)
{
    g_cur.slots = 0;
    if (g_cur.n == 0u || g_cur.matrix != g_room.matrix || layout != 0u || cols != g_room.game_cols ||
        rows != g_room.rows) {
        return cols;
    }
    g_cur.slots = g_room.cols * rows;
    return g_room.cols;
}

typedef struct {        /* FieldG3dMapperCell */
    u32 gridIndex;
    s32 x, y, z;
} EdgeCell;

/* stubs/ov/patch_ov021_field_g3d_mapper.c: after the game's layout of a whole map (layout 0), the outside cells on
 * the player's side into the spare slots.  `cells` are FieldG3dMapperCell (the grid index, then the position). */
void eidos_map_edges_layout(void *cells, unsigned slotCount, unsigned blockCount, unsigned gridWidth,
                            unsigned gridDepth, int cellSize, int focusX)
{
    EdgeCell *c = (EdgeCell *)cells;
    unsigned k, at = blockCount;
    int west;

    if (g_cur.slots == 0u || slotCount != g_cur.slots || gridWidth != g_cur.w || gridDepth != g_cur.h ||
        blockCount != g_cur.w * g_cur.h || cellSize <= 0) {
        return;
    }
    west = (long long)focusX * 2 < (long long)g_cur.w * cellSize;
    for (k = 0; k < g_cur.n && at < slotCount; k++) {
        if ((g_cur.cx[k] < 0) != west) {
            continue;
        }
        c[at].gridIndex = blockCount + k;
        c[at].x = cellSize / 2 + g_cur.cx[k] * cellSize;
        c[at].y = 0;
        c[at].z = cellSize / 2 + g_cur.cz[k] * cellSize;
        at++;
    }
}

/* stubs/ov/patch_ov021_field_g3d_mapper.c: after the game's layout of the sliding window (layout 1), whose first cell
 * is (firstCol, firstRow) of the grid: the outside cells into the slots it left empty there. */
void eidos_map_edges_window(void *cells, unsigned cols, unsigned rows, int firstCol, int firstRow, unsigned gridWidth,
                            unsigned gridDepth, int cellSize)
{
    EdgeCell *c = (EdgeCell *)cells;
    unsigned k;

    if (!g_cur.window || gridWidth != g_cur.w || gridDepth != g_cur.h) {
        return;
    }
    for (k = 0; k < g_cur.n; k++) {
        const int col = g_cur.cx[k] - firstCol, row = g_cur.cz[k] - firstRow;

        if (col >= 0 && col < (int)cols && row >= 0 && row < (int)rows) {
            EdgeCell *at = &c[(unsigned)col + (unsigned)row * cols];

            at->gridIndex = gridWidth * gridDepth + k;
            at->x = cellSize / 2 + g_cur.cx[k] * cellSize;
            at->y = 0;
            at->z = cellSize / 2 + g_cur.cz[k] * cellSize;
        }
    }
}

/* sdk/battle_view.c: the outside cells of grid `matrix` the field shows (all of them, both sides), for a battle on
 * the real map.  The count. */
unsigned eidos_map_edges_outside(unsigned matrix, int *cx, int *cz, unsigned *block, unsigned max)
{
    unsigned k;

    if ((g_cur.slots == 0u && !g_cur.window) || g_cur.matrix != matrix) {
        return 0;
    }
    for (k = 0; k < g_cur.n && k < max; k++) {
        cx[k] = g_cur.cx[k];
        cz[k] = g_cur.cz[k];
        block[k] = g_cur.block[k];
    }
    return k;
}

/* The field sets its mapper up for grid `matrix` (NULL grid: a map with no grid).  The fills of its empty cells,
 * and the blocks of its outside cells past its own entries. */
/* A patch ("p SRC;...") belongs to the block it was made from.  The game puts other blocks into some cells for the
 * season, the version or what has happened (a/0/1/0, MAP_REPLACE): there the patch of that block is used, or none. */
static int patch_fits(const char *recipe, unsigned block)
{
    unsigned src;

    return sscanf(recipe, "p %u", &src) != 1 || src == block;
}

/* Whether a row's view is seen from where the field started. */
static int seen_from(unsigned zone)
{
    return zone == 0u || zone == g_start_zone
           || (ZONEDATA_GetAreaId != NULL && ZONEDATA_GetAreaId((u16)zone) == ZONEDATA_GetAreaId((u16)g_start_zone));
}

/* The built cells of this grid (k_built), each built once.  A cell a test switch names is the test's. */
static void built_inside(unsigned matrix, unsigned *grid, unsigned w, unsigned h)
{
    unsigned i, j;
    int made_now = 0;

    if (g_ahead.opening) {
        eidos_map_edges_ahead_wait();   /* (the archive is nearly packed: a second pack would take longer) */
    }

    for (i = 0; i < BUILT_N; i++) {
        const BuiltCell *c = &k_built[i];
        unsigned at = c->cz * w + c->cx;

        if (c->matrix != matrix || c->cx >= w || c->cz >= h || !seen_from(c->zone)) {
            continue;
        }
        for (j = 0; j < g_test_n && !(g_test[j].matrix == matrix && g_test[j].cx == (int)c->cx &&
                                      g_test[j].cz == (int)c->cz); j++) {
        }
        if (j < g_test_n || (!c->replace && grid[at] != NO_BLOCK) || !patch_fits(c->recipe, grid[at])) {
            continue;
        }
        if (!g_built_made[i]) {
            g_built_block[i] = make_built(c->recipe, (int)i);
            g_built_made[i] = 1;
            made_now = 1;
        }
        if (g_built_block[i] == NO_BLOCK) {
            continue;                   /* (not built: the cell stays as it is) */
        }
        grid[at] = g_built_block[i];
        if (trace()) {
            fprintf(stderr, "map edges: grid %u cell %u,%u %s built block %u\n", matrix, c->cx, c->cz,
                    c->replace ? "replaced by" : "gets", g_built_block[i]);
        }
    }
    if (made_now) {
        /* (the archive's open copies do not know the new members yet: without this the game waited for a
         * block that never came, and the field never started) */
        bw_vfs_flush_path("a/0/0/8");
    }
}

void eidos_map_edges_fill(unsigned matrix, unsigned *grid, unsigned w, unsigned h)
{
    const char *s = getenv("EIDOS_MAP_EDGES_FILL");
    unsigned i;
    EdgeFill f;

    memset(&g_cur, 0, sizeof g_cur);
    g_cur.matrix = NO_BLOCK;
    g_look.grid = NULL;
    if (!on() || grid == NULL || w == 0u || h == 0u || w * h > GRID_MAX) {
        return;
    }
    g_look.grid = grid;
    g_look.matrix = matrix;
    g_look.w = w;
    g_look.h = h;
    read_tests();
    test_inside(matrix, grid, w, h);
    built_inside(matrix, grid, w, h);
    for (i = 0; i < sizeof k_fills / sizeof k_fills[0]; i++) {
        put(grid, w, h, matrix, &k_fills[i]);
    }
    while ((s = test_fill(s, &f)) != NULL) {
        put(grid, w, h, matrix, &f);
    }
    if (matrix == g_room.matrix || g_window_file_max != 0u) {
        outside_collect(matrix, w, h, matrix == g_room.matrix ? g_room.file_max : g_window_file_max, &g_cur);
        g_cur.window = matrix != g_room.matrix && g_cur.n > 0u;
        for (i = 0; i < g_cur.n; i++) {
            grid[w * h + i] = g_cur.block[i];
            if (trace()) {
                fprintf(stderr, "map edges: grid %u cell %d,%d (outside it, entry %u) gets block %u\n", matrix,
                        g_cur.cx[i], g_cur.cz[i], w * h + i, g_cur.block[i]);
            }
        }
    }
}
