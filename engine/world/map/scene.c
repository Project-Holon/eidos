/*
 * engine/world/map/scene.c -- the overworld map as a lit, textured mesh in
 * world space (engine/world/bmap.h).
 *
 * The data path, from the game's own files:
 *
 *   zone header  a/0/1/2 member 0, 48 bytes per zone: u16 areaId at +2,
 *                u16 matrixId at +4
 *   matrix       a/0/0/9 member matrixId: u16 mode at 0, width at 4, height
 *                at 6, u32 chunk id per cell at +8 (0xFFFFFFFF = empty);
 *                mode 1 adds a u32 zone id per cell after the chunk ids
 *   area record  a/0/1/3 flat file, 10 bytes each, index areaId + season
 *                for 2 <= areaId < 0xD2: u16 modelSetId, u16 texSetId,
 *                u8 itaAnime, u8 itpAnime, u8 indoor, u8 lightType
 *   ground       a/0/0/8 member = chunk id: BMD0 at the u32 offset at +4,
 *                placed objects in the last section (u32 count, then 16
 *                bytes each: fx32 x, y, -z, u16 turns, u16 model id with
 *                its bytes swapped); textures: a/0/1/4 member texSetId
 *   buildings    a/2/3/0 (outdoor) or a/2/2/9 (indoor), member m from the
 *                area id; textures in a/1/7/7 or a/1/7/6, same member
 *   light        a/0/6/1 member lightType: 0x34-byte keyframes, the first
 *                whose time lies after "now" (FIELD_LIGHT_Create)
 *   sub-model    a building's definition holds at +4 a building id (0xFFFF: none) and at +6, +8, +10 its
 *                place from the building's (s16 x, y, z): the house's door, which the field adds beside every
 *                copy of the building (FIELD_BUILDMODEL_RegisterObjects, FIELD_BUILDMODEL_GetPlacementPosition)
 *   animations   a building's definition (the member's first table) holds
 *                its animations at +0x10: u8 kind, then four s32 offsets
 *                from there (-1: none).  Kind 1 plays every one, looping
 *                (FIELD_BUILDMODEL_InitAnimSetAll); a BTA0 among them moves
 *                its materials' texture coordinates (BmapUvAnim)
 *
 * The BMD0 reader is its own (engine/g3d/nsbmd.c guesses materials and
 * palettes; this one reads the material, texture pairing and palette
 * pairing records the model holds).  A chunk model is centred on its cell.
 * A tile is 16 map units, a cell 32 tiles.
 *
 * Lighting is baked: vertex colour = material emission + sum over the
 * lights its polygon attribute enables of ambient * light + diffuse * light
 * * max(0, -(direction . normal)).  Billboard shapes (trees, grass) are
 * built facing +z and get their own draw with the pivot, so the placer can
 * turn them to the camera.
 */

#include <time.h>
#include "map.h"

/* The cells of the map grid that load for a battle in `zone` (1 a cell): the zone's own, the cells of other zones
 * joined to them side by side through cells of real zones (a route and the city it leads to), and the filler cells
 * (no zone: open sea, the ground between places) beside a cell that loads.  An island past open filler sea is
 * another place: Liberty Garden's grid neighbour Unity Tower, reached by its own boat, is left out.  NULL (every
 * cell loads) where the grid has no zone layer or names no cell of the zone. */
static unsigned char *grid_cells_joined(Buf mb, unsigned w, unsigned h, unsigned zone)
{
    unsigned char *keep = (unsigned char *)calloc((size_t)w * h + 1u, 1);
    unsigned *stack = (unsigned *)malloc(((size_t)w * h + 1u) * sizeof *stack);
    unsigned n = 0, cell, any = 0;

    if (keep == NULL || stack == NULL || 8u + (size_t)w * h * 8u > mb.n) {
        free(keep);
        free(stack);
        return NULL;
    }
#define GZ(c_) rd32(mb, 8u + w * h * 4u + (c_) * 4u)
#define GREAL(c_) (rd32(mb, 8u + (c_) * 4u) != NO_CHUNK && GZ(c_) != 0xFFFFFFFFu)
    for (cell = 0; cell < w * h; cell++) {
        if (GREAL(cell) && GZ(cell) == zone) {
            keep[cell] = 1;
            stack[n++] = cell;
            any = 1;
        }
    }
    while (n > 0) {
        const unsigned c0 = stack[--n], x = c0 % w, z = c0 / w;
        const unsigned nb[4] = { x > 0 ? c0 - 1u : c0, x + 1 < w ? c0 + 1u : c0, z > 0 ? c0 - w : c0, z + 1 < h ? c0 + w : c0 };
        int k;

        for (k = 0; k < 4; k++) {
            if (!keep[nb[k]] && GREAL(nb[k])) {
                keep[nb[k]] = 1;
                stack[n++] = nb[k];
            }
        }
    }
    for (cell = 0; cell < w * h; cell++) {
        const int x = (int)(cell % w), z = (int)(cell / w);
        int dx, dz;

        if (keep[cell] != 1 || GZ(cell) == 0xFFFFFFFFu) {
            continue;
        }
        for (dz = -1; dz <= 1; dz++) {
            for (dx = -1; dx <= 1; dx++) {
                const int xx = x + dx, zz = z + dz;
                unsigned c2;

                if (xx < 0 || zz < 0 || xx >= (int)w || zz >= (int)h) {
                    continue;
                }
                c2 = (unsigned)(zz * (int)w + xx);
                if (!keep[c2] && rd32(mb, 8u + c2 * 4u) != NO_CHUNK && GZ(c2) == 0xFFFFFFFFu) {
                    keep[c2] = 2;      /* (filler beside a cell that loads) */
                }
            }
        }
    }
#undef GZ
#undef GREAL
    free(stack);
    if (!any) {
        free(keep);
        return NULL;
    }
    return keep;
}

/* What bmap_build knows of the place before it loads the cells. */
typedef struct {
    unsigned zone, area;        /* the player's zone and its area record           */
    float px, pz;               /* where the player stands (map units)             */
    Buf headers, matrix;        /* the zone headers (48 bytes a zone); the map grid */
    unsigned mode, w, h;        /* the grid's: mode 1 names a zone for each cell   */
    int fmat_on;                /* its maps are the field's own (bmap_set_field_matrix) */
    int swaps;                  /* ... and its area swaps hold, in whatever zone it was noted */
} Place;

/* The area a zone shows: its header's, or the one the field put in its place (BmapFieldMatrix.swap). */
static unsigned area_now(const Place *p, unsigned zone)
{
    const unsigned area = rd16(p->headers, zone * 48u + 2u);
    unsigned i;

    for (i = 0; p->swaps && i < g_bmap_fmat.nswap && i < 4u; i++) {
        if ((g_bmap_fmat.swap[i].zone == 0xFFFFu || g_bmap_fmat.swap[i].zone == zone) 
            && (g_bmap_fmat.swap[i].from == 0xFFFFu || g_bmap_fmat.swap[i].from == area)) {
            return g_bmap_fmat.swap[i].to;
        }
    }
    return area;
}

/* How far the cell (cx, cz) begins from the player along x and along z; 0 when it is out of reach. */
static int cell_near(const Place *p, int cx, int cz, float *dx, float *dz)
{
    const float x0 = (float)cx * CELL_UNITS, z0 = (float)cz * CELL_UNITS;

    *dx = x0 - p->px > p->px - (x0 + CELL_UNITS) ? x0 - p->px : p->px - (x0 + CELL_UNITS);
    *dz = z0 - p->pz > p->pz - (z0 + CELL_UNITS) ? z0 - p->pz : p->pz - (z0 + CELL_UNITS);
    return *dx <= REACH && *dz <= REACH;
}

/* The cells of the grid round the player: each one's ground and its placed buildings (bmap_add_chunk). */
static int add_cells(Ctx *c, const Place *p, const BmapWfbc *wfbc)
{
    unsigned char *keep = p->mode == 1u && !p->fmat_on && getenv("BMAP_ALL_CELLS") == NULL
        ? grid_cells_joined(p->matrix, p->w, p->h, p->zone) : NULL;
    unsigned cell;
    int rc = 0;

    for (cell = 0; rc == 0 && cell < p->w * p->h; cell++) {
        const unsigned chunk = p->fmat_on ? g_bmap_fmat.grid[cell] : rd32(p->matrix, 8u + cell * 4u);
        const int cx = (int)(cell % p->w), cz = (int)(cell / p->w);
        unsigned carea = p->area;
        float dx, dz;
        Area *ar;
        clock_t t0;

        if (chunk == NO_CHUNK || (keep != NULL && !keep[cell]) || !cell_near(p, cx, cz, &dx, &dz)) {
            continue;
        }
        if (p->mode == 1u) {
            /* a cell of no zone (0xFFFFFFFF: the filler ground between
             * places, Accumula's south-west) keeps the player's area; its
             * +1 wrapped to 0 and read area 0, whose textures it lacks, so
             * the ground there was a hole */
            const unsigned cz_zone = rd32(p->matrix, 8u + p->w * p->h * 4u + cell * 4u);

            if (cz_zone != 0xFFFFFFFFu && (size_t)cz_zone * 48u + 48u <= p->headers.n) {
                carea = area_now(p, cz_zone);
            }
        }
        ar = bmap_area_get(c, carea);
        if (ar == NULL) {
            continue;
        }
        c->cur_far = (u8)(dx > NEAR_REACH || dz > NEAR_REACH);
        t0 = clock();
        rc = bmap_add_chunk(c, ar, chunk, cx, cz);
        g_bmap_bt[c->cur_far ? BT_FAR : BT_NEAR] += clock() - t0;
        g_bmap_bt_n[c->cur_far ? BT_FAR : BT_NEAR]++;
        if (rc == 0 && wfbc != NULL && cx < 2 && cz < 2) {
            rc = bmap_add_wfbc(c, ar, wfbc, cx, cz);
        }
    }
    free(keep);
    return rc;
}

/* The cells outside the field's grid that it shows on wide screens (a small map's, sdk/map_edges.c): no zone of
 * their own, so the player's area, as a filler cell of no zone. */
static int add_outside_cells(Ctx *c, const Place *p)
{
    unsigned i;

    for (i = 0; p->fmat_on && i < g_bmap_fmat.nout && i < 8u; i++) {
        Area *ar = bmap_area_get(c, p->area);
        float dx, dz;

        if (ar == NULL || g_bmap_fmat.out_block[i] == NO_CHUNK || !cell_near(p, g_bmap_fmat.out_cx[i], g_bmap_fmat.out_cz[i], &dx, &dz)) {
            continue;
        }
        c->cur_far = (u8)(dx > NEAR_REACH || dz > NEAR_REACH);
        if (bmap_add_chunk(c, ar, g_bmap_fmat.out_block[i], g_bmap_fmat.out_cx[i], g_bmap_fmat.out_cz[i]) != 0) {
            return -1;
        }
    }
    return 0;
}

/* What the field's high camera never showed and a battle's low one does, put right in the loaded map: one step
 * after another, in this order (each works on what the ones before it left).  Every step has its own file in
 * repair/, with what it looks for and the places it was made for; docs/battle-map.md lists them. */
static int (*const k_repairs[])(Ctx *c) = {
    bmap_close_coast,                /* the sea in empty cells; cliffs under a far coast's open edge */
    bmap_extend_sea,                 /* the sea's own sheet goes on to the horizon */
    bmap_close_sea_bed,              /* the sea's bed stands up to the water where it ends under a shore */
    bmap_raise_sunk_ground,          /* ground a little under the height people walk at */
    bmap_lower_shore_lips,           /* a beach's foam strips lie on the sand, seen from both sides */
    bmap_back_cliff_feet,            /* the ragged foot of a rock wall has a ground behind it */
    bmap_side_open_ledges,           /* a low ledge gets the side the map left out */
    bmap_rocks_to_water,             /* a rock in water stands in it, not over it */
    bmap_spread_water_pictures,      /* the picture under a pond reaches its banks */
};

static int repair_map(Ctx *c)
{
    const clock_t t0 = clock();
    unsigned i;
    int rc = 0;

    for (i = 0; rc == 0 && i < sizeof k_repairs / sizeof k_repairs[0]; i++) {
        rc = k_repairs[i](c);
    }
    g_bmap_bt[BT_REPAIR] += clock() - t0;
    return rc;
}

/* The weather the next build shows (bmap_set_weather), with what the game changes for it. */
typedef struct {
    int id, on;
    unsigned slope, offset, light;
} Weather;

/* The sky's colour and the fog: the zone's own, or the weather's in their place (only the clear weather sets the
 * zone's). */
static void set_sky(Ctx *c, const Place *p, const Weather *w, BmapScene *s)
{
    memcpy(s->clear, c->lights.clear, 3u);
    memcpy(s->fog, c->lights.fog, 3u);
    s->weather = w->on ? w->id : -1;
    if (!w->on) {
        bmap_load_fog(c, p->zone, p->headers, s);
        return;
    }
    s->fog_on = 0;
    s->fog_curve = 0.0f;
    bmap_fog_set(c, p->zone, p->headers, s, w->offset, w->slope, 1);
    s->fog_sprites = getenv("BMAP_WEATHER_SPRITE_FOG") != NULL;   /* (test switch; the setting: sdk/battle_view.c) */
    s->fog_two = 1;
    if (s->fog_on) {
        /* The sky lies beyond the fog's far end, where the fog is full: it takes the fog's colour, and no
         * clouds were made (bmap_build).  (The field shows no sky; the battle's is eidos's own.) */
        memcpy(s->clear, s->fog, 3u);
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: weather %d fog slope %u offset 0x%04X light table %u: fog %s from %.1f to %.1f of the player, curve %.2f, colour %u %u %u\n",
                w->id, w->slope, w->offset, w->light, s->fog_on ? "on" : "off", (double)s->fog_start, (double)s->fog_end,
                (double)s->fog_curve, s->fog[0], s->fog[1], s->fog[2]);
    }
}

/* The cloud dome (bmap_add_clouds) out of the draws, for the renderers' sky pass. */
static void take_clouds(BmapScene *s, int cloud_tex)
{
    unsigned i;

    for (i = 0; cloud_tex >= 0 && i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (d->tex == cloud_tex) {
            s->sky_first = d->first;
            s->sky_count = d->count;
            s->sky_tex = d->tex;
            s->sky_h = CLOUD_UP;
            s->sky_rep = (float)CLOUD_TEX * CLOUD_CELL;
            s->sky_tilt = CLOUD_TILT;
            s->sky_drift = CLOUD_DRIFT;
            memmove(&s->d[i], &s->d[i + 1u], (s->nd - i - 1u) * sizeof *s->d);
            s->nd--;
            return;
        }
    }
}

/* The mean colour of a draw's picture, 0 to 1 a channel, its see-through pixels left out; 0: it has none. */
static int picture_colour(const BmapScene *s, const BmapDraw *d, double tc[3])
{
    const BmapTexture *t;
    double a = 0.0;
    int q;

    tc[0] = tc[1] = tc[2] = 1.0;
    if (d->tex < 0 || (unsigned)d->tex >= s->nt) {
        return 1;
    }
    t = &s->t[d->tex];
    tc[0] = tc[1] = tc[2] = 0.0;
    for (q = 0; q < t->w * t->h; q++) {
        double w = t->rgba[q * 4 + 3] / 255.0;

        tc[0] += t->rgba[q * 4] * w;
        tc[1] += t->rgba[q * 4 + 1] * w;
        tc[2] += t->rgba[q * 4 + 2] * w;
        a += w;
    }
    if (a <= 0.0) {
        return 0;
    }
    tc[0] /= a * 255.0; tc[1] /= a * 255.0; tc[2] /= a * 255.0;
    return 1;
}

/* Dark halls, by their zones: the black round them is the hall itself, and what is lit in them ends in black.  Black has
 * none. */
static const unsigned k_dark_halls[] = { 0xFFFFFFFFu };

/* A room or a cave has a black "sky": nothing is drawn beyond its walls.  In battle the camera sees over them, so the
 * space around takes the place's own colour instead (the mean colour of what is near the player, darkened), and the
 * far haze fades into it.  Not where the zone's own fog is black (the sewers, Victory Road's caves): all that is far
 * goes black there, and a lighter space beyond it stood in the picture as a flat slab with a hard edge; nor in a
 * dark hall. */
static void set_room_sky(BmapScene *s, unsigned zone, float px, float pz)
{
    double sum[3] = { 0.0, 0.0, 0.0 }, wsum = 0.0;
    unsigned i, j;

    if (s->clear[0] >= 24u || s->clear[1] >= 24u || s->clear[2] >= 24u) {
        return;
    }
    if (s->fog_on && s->fog[0] < 24u && s->fog[1] < 24u && s->fog[2] < 24u) {
        return;
    }
    for (i = 0; i < sizeof k_dark_halls / sizeof k_dark_halls[0]; i++) {
        if (k_dark_halls[i] == zone) {
            return;
        }
    }
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];
        double tc[3];

        if (d->far || d->count == 0 || d->first + d->count > s->nv || !picture_colour(s, d, tc)) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            const BmapVertex *v = &s->v[j];
            double dx = v->x - px, dz = v->z - pz;

            if (dx * dx + dz * dz > 400.0 * 400.0) {
                continue;
            }
            sum[0] += v->r * tc[0];
            sum[1] += v->g * tc[1];
            sum[2] += v->b * tc[2];
            wsum += 1.0;
        }
    }
    for (i = 0; wsum > 0.0 && i < 3; i++) {
        s->clear[i] = (u8)(sum[i] / wsum * 0.55);
    }
}

/* Where the build's time went (BMAP_BUILD_TIME), and the clocks back to 0. */
static void report_time(void)
{
#define MS(k_) ((long)(g_bmap_bt[k_] * 1000 / CLOCKS_PER_SEC))
    if (getenv("BMAP_BUILD_TIME") != NULL) {
        fprintf(stderr, "bmap build: remade %u models %ld ms; near chunks %u %ld ms; far chunks %u %ld ms; "
                "repairs %ld ms; finish %ld ms (the chunk times hold the remade time)\n", g_bmap_bt_n[BT_REMADE], MS(BT_REMADE),
                g_bmap_bt_n[BT_NEAR], MS(BT_NEAR), g_bmap_bt_n[BT_FAR], MS(BT_FAR), MS(BT_REPAIR), MS(BT_FINISH));
    }
#undef MS
    memset(g_bmap_bt, 0, sizeof g_bmap_bt);
    memset(g_bmap_bt_n, 0, sizeof g_bmap_bt_n);
}

/* The loader's working data.  What the scene took over is NULL here by now. */
void bmap_ctx_free(Ctx *c)
{
    size_t i;

    for (i = 0; i < c->nareas; i++) {
        bmap_area_free(&c->areas[i]);
    }
    for (i = 0; i < c->ntsets; i++) {
        blob_free(&c->tsets[i]);
    }
    for (i = 0; i < c->nents; i++) {
        free(c->ents[i].rgba);
    }
    for (i = 0; c->tex != NULL && i < c->ntex; i++) {
        free(c->tex[i].rgba);
    }
    for (i = 0; i < c->narcs; i++) {
        bw_arc_close(&c->arcs[i].f);
    }
    free(c->ents);
    free(c->tex);
    free(c->texrefs);
    free(c->v);
    free(c->tag);
    free(c->gt);
    free(c->wet);
    free(c->walk);
    for (i = 0; i < c->nuva; i++) {
        free(c->uva[i].m);
    }
    free(c->uva);
    free((void *)c->uva_key);
    for (i = 0; i < c->npat; i++) {
        free(c->pat[i].tex);
    }
    free(c->pat);
    free(c->pat_key);
    blob_free(&c->area_file);
    free(c);
}

/* The loaded map handed over to the scene: its pictures, its animations and the mount. */
static void hand_over(Ctx *c, BmapScene *s)
{
    s->t = c->tex;
    s->nt = (unsigned)c->ntex;
    s->tex_gen = bmap_tex_gen();
    c->tex = NULL;
    if (bmap_grass_count() > 0) {
        (void)bmap_grass_atlases(s);    /* (the hand-made grass layers' pictures) */
    }
    memcpy(s->bob_y, c->bob_y, sizeof s->bob_y);
    s->bob_n = c->bob_n;
    s->has_mount = c->has_mount;
    memcpy(s->mount_t, c->mount_t, sizeof s->mount_t);
    memcpy(s->mount_fwd, c->mount_fwd, sizeof s->mount_fwd);
    s->uva = c->uva;
    s->nuva = (unsigned)c->nuva;
    c->uva = NULL;
    c->nuva = 0;
    s->pat = c->pat;
    s->npat = (unsigned)c->npat;
    s->wet = c->nwet > 0u ? (float (*)[2])malloc(c->nwet * sizeof *s->wet) : NULL;
    s->wet_obj = c->nwet > 0u ? (unsigned *)malloc(c->nwet * sizeof *s->wet_obj) : NULL;
    for (s->n_wet = 0; s->wet != NULL && s->wet_obj != NULL && s->n_wet < c->nwet; s->n_wet++) {
        s->wet[s->n_wet][0] = c->wet[s->n_wet].at[0];
        s->wet[s->n_wet][1] = c->wet[s->n_wet].at[2];
        s->wet_obj[s->n_wet] = c->wet[s->n_wet].obj;
    }
    c->pat = NULL;
    c->npat = 0;
}

int bmap_build(BmapScene *s, unsigned zone, float px, float pz, int season, int hour, int minute)
{
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    Blob headers, matrix;
    Place p;
    Weather w;
    unsigned matrix_id, i;
    int rc = -1, cloud_tex = -2;
    const int fmat_given = g_bmap_fmat_set;
    Area *player_area;
    BmapWfbc wfbc;
    int wfbc_on = 0;
    clock_t t0;

    memset(s, 0, sizeof *s);
    /* Black City and White Forest: the save's blocks (bmap_set_wfbc) or a
     * full place */
    if (zone == 0u || zone == 424u) {
        if (g_bmap_wfbc_set) {
            wfbc = g_bmap_wfbc;
            wfbc_on = 1;
        } else {
            wfbc_on = bmap_wfbc_full(zone, &wfbc) == 0;
        }
    }
    g_bmap_wfbc_set = 0;
    g_bmap_fmat_set = 0;
    memset(&w, 0, sizeof w);
    w.id = g_bmap_weather_next;
    g_bmap_weather_next = -1;
    if (getenv("BMAP_MODELS_DUMP") != NULL) {
        bmap_research_models(getenv("BMAP_MODELS_DUMP"));
        fprintf(stderr, "bmap: models dumped\n");
        exit(0);
    }
    if (c == NULL) {
        return -1;
    }
    /* A new build: no kept remade model has its textures in this scene yet.  (They told a new build by the
     * build's own address, and a build often gets the address the last one had: the model kept the texture
     * numbers of the scene before and was drawn in whatever stood at those numbers in this one, a cave's
     * rock in a wall's picture.) */
    for (i = 0; i < g_bmap_ndones; i++) {
        g_bmap_dones[i].owner = NULL;
    }
    c->season = season & 3;
    memset(&headers, 0, sizeof headers);
    memset(&matrix, 0, sizeof matrix);
    memset(&p, 0, sizeof p);
    p.zone = zone;
    p.px = px;
    p.pz = pz;
    if (bmap_read_flat("a/0/1/3", &c->area_file) != 0 || bmap_arc_load(c, "a/0/1/2", 0, &headers) != 0) {
        goto out;
    }
    p.headers = bb_of(&headers);
    if ((size_t)(zone + 1u) * 48u > p.headers.n) {
        goto out;
    }
    p.swaps = fmat_given;
    p.area = area_now(&p, zone);
    matrix_id = rd16(p.headers, zone * 48u + 4u);
    /* the field's own matrix when it is this zone's (bmap_set_field_matrix): the maps the game's map replacement put
     * in (the version's, a story flag's: the bedroom after the first battle); it may be another member altogether */
    p.fmat_on = fmat_given && (g_bmap_fmat.zone == zone || g_bmap_fmat.matrix == matrix_id) && g_bmap_fmat.w * g_bmap_fmat.h <= 900u;
    if (p.fmat_on && g_bmap_fmat.matrix <= 0xFFFFu) {
        matrix_id = g_bmap_fmat.matrix;      /* (the file of the field's own matrix, for its zone grid) */
    }
    if (bmap_arc_load(c, "a/0/0/9", matrix_id, &matrix) != 0) {
        goto out;
    }
    p.matrix = bb_of(&matrix);
    p.mode = rd16(p.matrix, 0);
    p.w = rd16(p.matrix, 4);
    p.h = rd16(p.matrix, 6);
    if (p.w == 0u || p.h == 0u || 8u + (size_t)p.w * p.h * 4u > p.matrix.n) {
        goto out;
    }
    p.fmat_on = p.fmat_on && p.w == g_bmap_fmat.w && p.h == g_bmap_fmat.h;
    player_area = bmap_area_get(c, p.area);
    if (player_area == NULL) {
        goto out;
    }
    bmap_load_lights(c, player_area->light_type, hour, minute);
    /* the weather the field showed: its own light in place of the area's (bmap_set_weather) */
    w.on = w.id > 0 && bmap_weather_look(w.id, rd16(p.headers, zone * 48u + 0x1Cu) >> 9, &w.slope, &w.offset, &w.light);
    if (w.on) {
        bmap_load_weather_lights(c, w.light, hour, minute);
    }

    if (add_cells(c, &p, wfbc_on ? &wfbc : NULL) != 0 || add_outside_cells(c, &p) != 0) {
        goto out;
    }
    /* (the gym's devices from the game's files, in their starting state, only when the field's own objects were
     * not noted: a battle without a field before it, the spot editor) */
    if ((!bmap_live_has(zone) && bmap_add_gimmicks(c, zone, px, pz) != 0) || bmap_add_live(c, zone, px, pz) != 0) {
        goto out;
    }
    if (repair_map(c) != 0) {
        goto out;
    }
    /* the clouds: where the game counts the zone in the open air: Fly allowed (the zone header's word at 0x1E, bit
     * 13, flyEnabled) and the area an outer one (the area record's innerOuter byte, 1: the field named `indoor` here
     * holds it).  Not bit 12 (weatherEnabled): the caves have it (Wellspring Cave, Chargestone Cave, Relic Castle:
     * 71 inner zones), and had clouds under their roofs. */
    if ((((rd16(p.headers, zone * 48u + 0x1Eu) & 0x2000u) != 0u && player_area->indoor)
         || getenv("EIDOS_FORCE_CLOUDS") != NULL)       /* (research: clouds anywhere, to test what they change) */
        && !w.on                                        /* (a weather's fog hides the sky: set_sky) */
        && getenv("EIDOS_NO_CLOUDS") == NULL) {
        cloud_tex = bmap_add_clouds(c, px, pz, zone);
        if (cloud_tex == -1) {
            goto out;
        }
    }
    set_sky(c, &p, &w, s);
    bmap_hour(&c->lights, s->hour);

    t0 = clock();
    rc = bmap_finish(c, s);
    g_bmap_bt[BT_FINISH] += clock() - t0;
    report_time();
    if (rc != 0) {
        goto out;
    }
    free(c->tag);                       /* (the draws hold what they said) */
    c->tag = NULL;
    take_clouds(s, cloud_tex);
    hand_over(c, s);
    s->outdoors = player_area->indoor;       /* (the innerOuter byte, 1 for an outer area) */
    bmap_scene_wall_colours(zone, s);        /* (the scene's vertices are made: finish) */
    bmap_stadium_shell(s, zone);             /* (the scene has its pictures now) */
    bmap_arena_stands(s, zone);
    set_room_sky(s, zone, px, pz);
    bmap_build_ground(c, s, px, pz);
out:
    bmap_ctx_free(c);
    blob_free(&headers);
    blob_free(&matrix);
    if (rc != 0) {
        bmap_free(s);
    }
    return rc;
}

unsigned bmap_tex_gen(void)
{
    static unsigned gen;

    if (++gen == 0) {
        gen = 1;
    }
    return gen;
}

void bmap_only_pictures(BmapScene *s)
{
    BmapScene t = *s;

    /* (the rest is freed as a scene with no pictures) */
    s->t = NULL;
    s->nt = 0;
    s->mips = NULL;
    s->n_mips = 0;
    s->tex_key = NULL;
    bmap_free(s);
    s->t = t.t;
    s->nt = t.nt;
    s->mips = t.mips;
    s->n_mips = t.n_mips;
    s->tex_key = t.tex_key;
    s->tex_gen = t.tex_gen;
}

void bmap_free(BmapScene *s)
{
    unsigned i;
    Priv *g = (Priv *)s->priv;

    free(s->v);
    free(s->d);
    free(s->prep);
    free(s->trees);
    free(s->objs);
    free(s->leaf);
    free(s->bound);
    if (s->shared) {                    /* a copy (bmap_copy): the rest is the original's */
        memset(s, 0, sizeof *s);
        return;
    }
    for (i = 0; i < s->n_mips; i++) {
        free(s->mips[i]);
    }
    free(s->mips);
    free(s->tex_key);
    for (i = 0; i < s->nt; i++) {
        free(s->t[i].rgba);
    }
    free(s->t);
    for (i = 0; i < s->nuva; i++) {
        free(s->uva[i].m);
    }
    free(s->uva);
    free(s->wet);
    free(s->wet_obj);
    for (i = 0; i < s->npat; i++) {
        free(s->pat[i].tex);
    }
    free(s->pat);
    if (g != NULL) {
        free(g->tri);
        free(g->start);
        free(g->idx);
        bmap_ground_shoal_free(g);
        free(g->walk);
        free(g->wy[0]);
        free(g->wy[1]);
        free(g->wenc[0]);
        free(g->wenc[1]);
        free(g);
    }
    memset(s, 0, sizeof *s);
}
