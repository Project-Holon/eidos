/*
 * engine/world/place/place.c -- the map in battle space: the whole placement,
 * from the spec to the placed scene.
 *
 * The battle is a small world (1 unit = 1.0 in fx32): the own side is at
 * +z, the foe's at -z, the sprites stand on y = 0.4.  A map point M maps to
 *
 *     u  = M - P                                   (P: the player)
 *     bx = k * (cos a * u.x - sin a * u.z) + sx
 *     bz = k * (sin a * u.x + cos a * u.z) + sz
 *     by = 0.4 + k * (M.y - ground(P)) - lift
 *
 * with a the player's facing as an angle, k = BMAP_PLACE_K and (sx, sz) =
 * (0, 7), the own slot's z.  That is a rotation about y by the facing: the
 * direction the player faces becomes -z, toward the foe.  Facing south
 * (0x8000) turns map +z into battle -z, facing north keeps it.  There is no
 * mirroring: +x stays to the right of the camera.
 *
 * The ground is lowered by `lift` so the shadow quad, which lies flat at the
 * sprite's own height, is not hidden by it.
 */

#include "place.h"

void bmap_take(BmapScene *dst, BmapScene *src)
{
    *dst = *src;
    dst->shared = 1;
    src->v = NULL;                      /* (what a scene owns itself, bmap_free) */
    src->nv = 0;
    src->d = NULL;
    src->nd = 0;
    src->prep = NULL;
    src->prepared = 0;
    src->bound = NULL;
    src->n_bound = 0;
    src->trees = NULL;
    src->n_trees = 0;
    src->objs = NULL;
    src->n_objs = 0;
    src->leaf = NULL;
    src->n_leaf = 0;
}

int bmap_copy(BmapScene *dst, const BmapScene *src)
{
    *dst = *src;
    dst->shared = 1;
    dst->bound = NULL;                  /* (made again when the copy is placed) */
    dst->n_bound = 0;
    dst->trees = NULL;                  /* (found again when the copy is placed) */
    dst->n_trees = 0;
    dst->objs = NULL;
    dst->n_objs = 0;
    dst->leaf = NULL;                   /* (listed again when the copy is placed) */
    dst->n_leaf = 0;
    dst->v = (BmapVertex *)malloc((src->nv > 0 ? src->nv : 1) * sizeof *dst->v);
    dst->d = (BmapDraw *)malloc((src->nd > 0 ? src->nd : 1) * sizeof *dst->d);
    dst->prep = NULL;
    if (src->prep != NULL) {
        dst->prep = (unsigned char *)malloc(src->prep_nd0 + src->prep_ntri + 1u);
    }
    if (dst->v == NULL || dst->d == NULL || (src->prep != NULL && dst->prep == NULL)) {
        free(dst->v);
        free(dst->d);
        free(dst->prep);
        dst->v = NULL;
        dst->d = NULL;
        dst->prep = NULL;
        return -1;
    }
    memcpy(dst->v, src->v, src->nv * sizeof *dst->v);
    memcpy(dst->d, src->d, src->nd * sizeof *dst->d);
    if (src->prep != NULL) {
        memcpy(dst->prep, src->prep, src->prep_nd0 + src->prep_ntri);
    }
    return 0;
}

void bmap_place(BmapScene *s, float px, float pz, unsigned facing)
{
    bmap_place_search(s, px, pz, facing, BMAP_PLACE_REACH);
}

void bmap_place_search(BmapScene *s, float px, float pz, unsigned facing, int reach)
{
    BmapPlaceSpec sp;

    memset(&sp, 0, sizeof sp);
    sp.px = px;
    sp.pz = pz;
    sp.facing = facing;
    sp.reach = reach;
    sp.turn = 1;
    sp.foe_level = 1;
    bmap_place_spec(s, &sp);
}

void bmap_place_prepare(BmapScene *s, int field)
{
    unsigned i, nd0, ntri;
    unsigned char *grass, *tmask;

    if (s == NULL) {
        return;
    }
    /* the same map for the battle and the editor's free field view */
    clock_t t0 = clock(), t1, t2;       /* research: where the time goes */

    if (!field) {
        bmap_forest_set_down(s);             /* (before anything reads where a thing stands) */
    }
    bmap_stand_cards(s);
    t1 = clock();
    if (!field) {
        bmap_plants_both_sides(s);
        bmap_drop_cave_light(s);
    }
    t2 = clock();
    nd0 = s->nd;
    ntri = s->nv / 3 + 1;
    free(s->prep);
    s->prep = (unsigned char *)calloc(nd0 + ntri + 1u, 1);
    s->prep_nd0 = nd0;
    s->prep_ntri = s->prep != NULL ? ntri : 0;
    s->prepared = field ? 2 : 1;
    grass = s->prep;
    /* The grass: each level triangle of a cut-out sheet a little above the
     * solid ground right under it, leafy or over the tiles where wild
     * Pokemon appear (dark grass is not green enough to tell by its colour;
     * a rug never lies on those tiles; the soft shadow sheet under the
     * leaves is translucent).  Triangle by triangle: one draw holds the
     * grass of every height (a hill's terraces).  Laid on the ground, and
     * the tufts grow from them (the triangle marks). */
    tmask = s->prep != NULL ? s->prep + nd0 : NULL;
    for (i = 0; tmask != NULL && !field && i < s->nd; i++) {
        BmapDraw *d = &s->d[i];
        const BmapTexture *t = d->tex >= 0 && (unsigned)d->tex < s->nt ? &s->t[d->tex] : NULL;
        unsigned j;
        int cut = d->translucent != 0, lf;

        /* (a sheet with a hand-made kind; White Forest's and the long grass's lid are grass by their kind alone) */
        const int glh = t != NULL && bmap_grass_find(t->name) != NULL;
        const int wfg = glh && strcmp(t->name, "kusa1_wf") == 0;
        const int lgt = glh && (strcmp(t->name, "nagakusa01a") == 0 || strcmp(t->name, "nagakusa02a") == 0);

        if (t != NULL && strcmp(t->name, "kusa1_wf") == 0 && d->billboard == 0 && d->count >= 3 && d->first % 3 == 0
            && d->first + d->count <= s->nv) {
            /* White Forest's grass: the game draws the forest floor (a placed model) 8 units under the height it
             * walks the player at, and the grass sheet at that walk height.  A battle stands on the drawn floor,
             * so each level triangle of the sheet is set down onto the floor under it (within GRASS_MAX_H): the
             * grass lies on the ground the Pokemon stand on, as a flat sheet or as what grows from it. */
            for (j = d->first; j + 2 < d->first + d->count; j += 3) {
                BmapVertex *v = &s->v[j];
                const float y0 = v[0].y, cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
                int hit = 0, k2;
                float fl;

                if (fabsf(v[1].y - y0) > 0.01f || fabsf(v[2].y - y0) > 0.01f) {
                    continue;
                }
                fl = bmap_floor_below(s, cx, cz, y0 - 1.0f, &hit);
                if (hit && y0 - fl <= GRASS_MAX_H) {
                    for (k2 = 0; k2 < 3; k2++) {
                        v[k2].y = fl + 0.05f;
                    }
                }
            }
        }
        if (d->billboard != 0 || d->count < 3 || d->first % 3 != 0 || d->first + d->count > s->nv || t == NULL
            || (s->v[d->first].obj != 0 && !wfg)) {
            continue;                   /* a placed object (a gym button's leaf) stays */
        }
        if (t != NULL && bmap_grass_hidden(t->name)) {
            for (j = d->first; j + 2 < d->first + d->count; j += 3) {      /* (a fringe the hand-made grass replaces) */
                s->v[j + 1] = s->v[j];
                s->v[j + 2] = s->v[j];
            }
            continue;
        }
        for (j = 0; !cut && j < (unsigned)(t->w * t->h); j++) {
            cut = t->rgba[j * 4 + 3] == 0;
        }
        cut |= wfg || lgt;
        if (getenv("BMAP_ENC_LOG") != NULL) {
            /* research: a level picture lying on a tile where wild Pokemon appear, once a draw: its name, whether it
             * has see-through pixels, how high over the ground under it, how many of its triangles lie there */
            unsigned on = 0;
            float hmax = -1e30f;

            for (j = d->first; j + 2 < d->first + d->count; j += 3) {
                const BmapVertex *v = &s->v[j];
                const float cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f;
                int hit = 0;
                float g;

                if (fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f || !bmap_tile_encounter(s, cx, cz)) {
                    continue;
                }
                g = bmap_ground_below(s, cx, cz, v[0].y - 0.6f, &hit);
                on++;
                hmax = hit && v[0].y - g > hmax ? v[0].y - g : hmax;
            }
            if (on > 0) {
                fprintf(stderr, "bmap: enc %s cut %d over %.1f tris %u\n", t->name[0] ? t->name : "-", cut, (double)hmax, on);
            }
        }
        if (!cut) {
            continue;
        }
        lf = bmap_leafy(s, d);
        for (j = d->first; j + 2 < d->first + d->count; j += 3) {
            BmapVertex *v = &s->v[j];
            float y0 = v[0].y, cx = (v[0].x + v[1].x + v[2].x) / 3.0f, cz = (v[0].z + v[1].z + v[2].z) / 3.0f, g, dh;
            int hit, k2;

            if (fabsf(v[1].y - y0) > 0.01f || fabsf(v[2].y - y0) > 0.01f || (v[0].obj != 0 && !wfg)) {
                continue;
            }
            /* (a White Forest sheet's ground is the forest floor, a placed model: it was set down onto it above) */
            g = wfg ? bmap_floor_below(s, cx, cz, y0 + 0.05f, &hit)
                    : bmap_ground_below(s, cx, cz, lgt ? y0 - 0.6f : y0 - 0.01f, &hit);
            if (wfg && (!hit || y0 - g > GRASS_MAX_H)) {
                /* (White Forest's floor is a placed model too, no ground of the map: the grass lies on the walk
                 * tile's own height, the map's ground 44 under it) */
                float pl[2];
                const int npl = bmap_tile_planes(s, cx, cz, pl);

                for (k2 = 0; k2 < npl; k2++) {
                    if (fabsf(pl[k2] - y0) < 2.0f) {
                        g = y0;
                        hit = 1;
                    }
                }
            }
            if (!hit) {
                continue;
            }
            dh = y0 - g;
            if ((wfg ? dh < -0.05f : dh <= 0.0f) || dh > GRASS_MAX_H) {
                continue;
            }
            dh = dh < 0.0f ? 0.0f : dh;
            if (!lf && !wfg && !lgt && (d->translucent || !still_pic(s, d) || !bmap_tile_encounter(s, cx, cz)
                                        || bmap_tile(s, cx, cz) == BMAP_TILE_WATER)) {
                continue;               /* (no grass sheet moves: a cave's water does, whose film grew into tufts; no
                                         * grass on water, where wild Pokemon appear too: Undella Bay's dark round
                                         * over the ruins, a sheet on the sea's bed) */
            }
            {
                /* a sheet the game walks the player on (a walk tile's height at it) is a floor, not grass: Route
                 * 7's plank footbridges over the long grass, whose gaps between the planks are see-through */
                float pl[2];
                const int npl = bmap_tile_planes(s, cx, cz, pl);
                int walked = 0;

                /* (never a sheet named as grass: White Forest's grass lies at the walk tile's height, the map's
                 * ground 2 under it) */
                for (k2 = 0; !lf && !wfg && !lgt && k2 < npl && !walked; k2++) {
                    walked = fabsf(pl[k2] - y0) < 2.0f && fabsf(pl[k2] - g) >= 2.0f;
                }
                if (walked) {
                    continue;
                }
            }
            if (getenv("BMAP_NAME_LOG") != NULL && (grass == NULL || !grass[i])) {     /* research */
                fprintf(stderr, "bmap: name grass %s leafy %d encounter %d see-through %d\n", t->name[0] ? t->name : "-", lf,
                        bmap_tile_encounter(s, cx, cz), d->translucent != 0);
            }
            tmask[j / 3] = 1;
            if (grass != NULL) {
                grass[i] = 1;
            }
            for (k2 = 0; k2 < 3; k2++) {
                v[k2].y = g + dh * 0.05f;
            }
        }
    }
    /* after the grass: a grass sheet is told by lying flat as a whole, and
     * is laid down (and grown into tufts) by its own rule */
    {
        clock_t t3 = clock();

        bmap_lay_decals(s, grass, nd0);
        bmap_rest_bodies(s);
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: prepare: cards %.0f, light and backs %.0f, grass %.0f, decals %.0f ms\n",
                    1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC, 1000.0 * (double)(t2 - t1) / CLOCKS_PER_SEC,
                    1000.0 * (double)(t3 - t2) / CLOCKS_PER_SEC, 1000.0 * (double)(clock() - t3) / CLOCKS_PER_SEC);
        }
    }
}

/* Research (BMAP_CAM_YAW="command,intro" degrees): the battle's cameras
 * turned about the battle's centre, added to the row's own turn (a camera
 * on the other side of the battle line: about -40,-51). */
static BmapPlaceSpec research_spec(const BmapPlaceSpec *sp0)
{
    BmapPlaceSpec sp = *sp0;
    const char *e = getenv("BMAP_CAM_YAW");
    float c = 0.0f, i = 0.0f;

    if (e != NULL && sscanf(e, "%f,%f", &c, &i) >= 1) {
        sp.cam.yaw += c;
        sp.intro.yaw += i;
    }
    return sp;
}

/* bmap_place_where: the search's answer goes here, and the scene stays as it is */
static float *g_where;

/* The placing: a map point (x, y, z) to the battle's space (the top of this file). */
typedef struct {
    float px, pz, gy;       /* the own Pokemon's place and its ground (map units) */
    float ca, sa, k;        /* the facing's cosine and sine, the scale             */
    float fx, fz;           /* the map point under the foe's slot                  */
} Placing;

/* The zone's fog, along the field camera's line of sight from the
 * battle's own place (bmap.h, fog_k).  That camera looks at the
 * player from behind and above: its line of sight in the map is
 * v = (-cos p sin y, -sin p, -cos p cos y).  A point m of the map
 * lies dot(m - at, v) deeper than the player; the placed scene is
 * the map turned by the place's angle and scaled by k about the
 * own Pokemon's place, so in battle units the depth is
 * dot(b - o, R v) / k. */
static void place_fog(BmapScene *s, const Placing *p)
{
    memset(s->fog_k, 0, sizeof s->fog_k);
    if (s->fog_on && s->fog_end > s->fog_start) {
        const float cp = cosf(s->fog_pitch), sp = sinf(s->fog_pitch);
        const float vx = -cp * sinf(s->fog_yaw), vy = -sp, vz = -cp * cosf(s->fog_yaw);
        const float span = (s->fog_end - s->fog_start) * p->k;
        const float o[3] = { PLACE_SX, GROUND_Y - GROUND_LIFT, PLACE_SZ };

        s->fog_k[0] = (p->ca * vx - p->sa * vz) / span;
        s->fog_k[1] = vy / span;
        s->fog_k[2] = (p->sa * vx + p->ca * vz) / span;
        s->fog_k[3] = o[0] * s->fog_k[0] + o[1] * s->fog_k[1] + o[2] * s->fog_k[2] + s->fog_start * p->k / span;
    }
}

/* The surf mount stood under the player in the field, wherever the
 * battle's slots now fall: it moves under the own Pokemon's place,
 * turned to face the foe as that Pokemon does, at the same height
 * over its ground as it had over the field's. */
static void place_mount(BmapScene *s, const Placing *p)
{
    const float fdx = p->fx - p->px, fdz = p->fz - p->pz;
    const float th = atan2f(fdz, fdx) - atan2f(s->mount_fwd[1], s->mount_fwd[0]);
    const float ct = cosf(th), st = sinf(th);
    float dy;
    unsigned i, j;

    if (!s->has_mount) {
        return;
    }
    dy = p->gy - bmap_ground_y(s, s->mount_t[0], s->mount_t[2]);
    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        if (!d->mount || d->first + d->count > s->nv) {
            continue;
        }
        for (j = d->first; j < d->first + d->count; j++) {
            BmapVertex *v = &s->v[j];
            float ux = v->x - s->mount_t[0], uz = v->z - s->mount_t[2];

            v->x = p->px + ct * ux - st * uz;
            v->z = p->pz + st * ux + ct * uz;
            v->y += dy;
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: surf mount moved from %.0f %.0f to %.0f %.0f, turned %.0f degrees\n",
                (double)s->mount_t[0], (double)s->mount_t[2], (double)p->px, (double)p->pz, (double)(th * 57.29578f));
    }
}

/* Every vertex into battle space.  Billboard draws keep their +z-facing shape: the pivot is placed, the
 * offsets from it are only scaled, and the GL pass turns them toward the camera every frame. */
static void place_vertices(BmapScene *s, const Placing *p)
{
    const float px = p->px, pz = p->pz, gy = p->gy, ca = p->ca, sa = p->sa, k = p->k;
    unsigned char *done = (unsigned char *)calloc(s->nv > 0 ? s->nv : 1, 1);
    unsigned i, j;

    for (i = 0; done != NULL && i < s->nd; i++) {
        BmapDraw *d = &s->d[i];
        float pv[3], ux, uz;

        if (d->billboard == 0 || d->first + d->count > s->nv) {
            continue;
        }
        ux = d->pivot[0] - px;
        uz = d->pivot[2] - pz;
        pv[0] = k * (ca * ux - sa * uz) + PLACE_SX;
        pv[2] = k * (sa * ux + ca * uz) + PLACE_SZ;
        pv[1] = GROUND_Y + k * (d->pivot[1] - gy) - GROUND_LIFT;
        for (j = d->first; j < d->first + d->count; j++) {
            BmapVertex *v = &s->v[j];

            if (done[j]) {
                continue;
            }
            v->x = pv[0] + k * (v->x - d->pivot[0]);
            v->y = pv[1] + k * (v->y - d->pivot[1]);
            v->z = pv[2] + k * (v->z - d->pivot[2]);
            done[j] = 1;
        }
        d->pivot[0] = pv[0];
        d->pivot[1] = pv[1];
        d->pivot[2] = pv[2];
    }
    for (i = 0; i < s->nv; i++) {
        BmapVertex *v = &s->v[i];
        float ux = v->x - px, uz = v->z - pz, my = v->y;

        if (done != NULL && done[i]) {
            continue;
        }
        v->x = k * (ca * ux - sa * uz) + PLACE_SX;
        v->z = k * (sa * ux + ca * uz) + PLACE_SZ;
        v->y = GROUND_Y + k * (my - gy) - GROUND_LIFT;
    }
    free(done);
}

/* The cloud dome round the battle, and its picture fixed to the map (bmap.h, bmap_sky_uv). */
static void place_sky(BmapScene *s, const Placing *p, double a)
{
    unsigned i;

    if (s->sky_count == 0u) {
        return;
    }
    if (s->sky_first + s->sky_count <= s->nv) {
        /* the cloud dome: round the battle, inside the camera's far limit wherever the camera stands
         * (a ball of 300 battle units about the own slot's ground; only its directions count) */
        float mc[3] = { 0.0f, 0.0f, 0.0f };

        for (i = s->sky_first; i < s->sky_first + s->sky_count; i++) {
            mc[0] += s->v[i].x;
            mc[1] += s->v[i].y;
            mc[2] += s->v[i].z;
        }
        mc[0] /= (float)s->sky_count;
        mc[1] /= (float)s->sky_count;
        mc[2] /= (float)s->sky_count;
        for (i = s->sky_first; i < s->sky_first + s->sky_count; i++) {
            BmapVertex *v = &s->v[i];
            float dx = v->x - mc[0], dy = v->y - mc[1], dz = v->z - mc[2];
            float l = sqrtf(dx * dx + dy * dy + dz * dz);

            if (l > 1e-6f) {
                v->x = 300.0f * dx / l;
                v->y = GROUND_Y + 300.0f * dy / l;
                v->z = PLACE_SZ + 300.0f * dz / l;
            }
        }
    }
    {
        /* the cloud layer fixed to the map: battle (x, z) -> map, ux = (x - PLACE_SX) / k and uz = (z - PLACE_SZ) / k
         * turned back by the placing's angle, plus the place; then one picture repeat a sky_rep */
        const double kk = p->k, r = s->sky_rep > 0.0f ? s->sky_rep : 1.0, c0 = cos(a), s0 = sin(a);
        const double cu = ((-c0 * PLACE_SX - s0 * PLACE_SZ) / kk + p->px) / r;
        const double cv = ((s0 * PLACE_SX - c0 * PLACE_SZ) / kk + p->pz) / r;

        s->sky_u[0] = (float)(c0 / kk / r);
        s->sky_u[1] = (float)(s0 / kk / r);
        s->sky_u[2] = (float)(cu - floor(cu));
        s->sky_v[0] = (float)(-s0 / kk / r);
        s->sky_v[1] = (float)(c0 / kk / r);
        s->sky_v[2] = (float)(cv - floor(cv));
    }
}

/* A part of the ground that slopes (BmapDraw.keep: a beach's shore strips) carries the tag 254: no
 * tree's and no object's, so nothing takes it out, and not the map's own 0, so the camera's
 * clearance does not cut a ball out of it as it does out of a wall (#80: the lip of a beach
 * beside the camera went, and the sea lay against the sand in a wedge). */
static void tag_kept_ground(BmapScene *s)
{
    unsigned i, j;

    for (i = 0; i < s->nd; i++) {
        const BmapDraw *d = &s->d[i];

        for (j = d->first; d->keep && j < d->first + d->count && j < s->nv; j++) {
            s->v[j].a = 254;
        }
    }
}

/* The trees found and the tall grass grown, in the placed scene. */
static void trees_and_grass(BmapScene *s, const unsigned char *grass, unsigned nd0, float k)
{
    const clock_t t0 = clock();
    const unsigned nv_map = s->nv;
    clock_t t1;
    unsigned i;

    /* the trees first, among the map's own triangles: the grass that grows next is no tree, and its hundreds of
     * thousands of corners made this step several times as long */
    bmap_find_trees(s, NULL);
    tag_kept_ground(s);
    t1 = clock();
    if (grass != NULL) {
        bmap_grass_grow_fixed(s, grass, nd0, 16.0f * k);
    }
    for (i = nv_map; i < s->nv; i++) {
        s->v[i].a = 0;              /* (no tree: bmap_find_trees' mark, as it left the grass when it ran after it) */
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: after the search: the trees %.0f ms, the grass %.0f ms (%u draws, %u vertices)\n",
                1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC, 1000.0 * (double)(clock() - t1) / CLOCKS_PER_SEC, s->nd, s->nv);
    }
}

/* Research (BMAP_PLACE_LOG): how far the placed map's four edges lie from the own slot. */
static void log_edges(const BmapScene *s)
{
    float x0 = 0.0f, x1 = 0.0f, z0 = PLACE_SZ, z1 = PLACE_SZ;
    unsigned i;

    if (getenv("BMAP_PLACE_LOG") == NULL) {
        return;
    }
    for (i = 0; i < s->nv; i++) {
        const BmapVertex *v = &s->v[i];

        if (v->y <= -900.0f) {
            continue;
        }
        x0 = place_minf(x0, v->x); x1 = place_maxf(x1, v->x); z0 = place_minf(z0, v->z); z1 = place_maxf(z1, v->z);
    }
    fprintf(stderr, "bmap: edges left %.0f right %.0f far %.0f near %.0f (battle units from the own slot)\n",
            -x0, x1, PLACE_SZ - z0, z1 - PLACE_SZ);
}

void bmap_place_views(BmapScene *s, const BmapPlaceSpec *sp)
{
    s->view_set = !sp->field;
    s->trainer_size = sp->trainer_size > 0.0f ? sp->trainer_size : 1.0f;
    s->trainer_own_size = sp->trainer_own_size > 0.0f ? sp->trainer_own_size : 1.0f;
    s->has_ally = sp->has_ally;
    s->trainer_ally_size = sp->trainer_ally_size > 0.0f ? sp->trainer_ally_size : 1.0f;
    memset(s->trainer_ally, 0, sizeof s->trainer_ally);
    if (s->view_set) {
        s->cam = sp->cam;
        memcpy(s->trainer_foe, sp->trainer_foe, sizeof s->trainer_foe);
        memcpy(s->trainer_own, sp->trainer_own, sizeof s->trainer_own);
        memcpy(s->trainer_ally, sp->trainer_ally, sizeof s->trainer_ally);
    }
    s->intro = sp->intro;
    if (s->intro.zoom <= 0.0f) {
        s->intro.zoom = 1.0f;
    }
}

void bmap_place_where(BmapScene *s, const BmapPlaceSpec *sp, float out[5])
{
    out[0] = out[1] = out[2] = out[3] = out[4] = 0.0f;
    g_where = out;
    bmap_place_spec(s, sp);
    g_where = NULL;
}

void bmap_place_spec(BmapScene *s, const BmapPlaceSpec *sp0)
{
    const BmapPlaceSpec loc = research_spec(sp0), *sp = &loc;
    const unsigned char *grass;
    unsigned nd0;
    float k = BMAP_PLACE_K, start[2], research[6], ty;
    Placing p;
    Spot at;

    bmap_set_eyes(sp);
    bmap_place_views(s, sp);
    if (getenv("EIDOS_DEBUG_BMAP_K") != NULL) {     /* tests: another scale */
        k = (float)atof(getenv("EIDOS_DEBUG_BMAP_K"));
    }
    if (!s->prepared) {
        const clock_t t0 = clock();

        bmap_place_prepare(s, sp->field);
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: prepared in %.0f ms (%u triangles)\n", 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC,
                    s->nv / 3u);
        }
    }
    nd0 = s->prep_nd0;
    grass = s->prep;                    /* NULL when its memory ran out */
    g_bmap_tmask = s->prep != NULL ? s->prep + s->prep_nd0 : NULL;

    at = bmap_find_spot(s, sp, k, start);
    s->place_k = k;
    research[0] = start[0]; research[1] = start[1]; research[2] = at.x; research[3] = at.z; research[4] = (float)at.a; research[5] = k;
    bmap_topview_dump(s, nd0, 0, research);
    bmap_scene_dump(s, research);
    bmap_debug_backs(s);
    bmap_debug_ids(s);
    if (g_where != NULL) {
        /* (bmap_place_where: the place alone) */
        g_where[0] = at.x;
        g_where[1] = at.z;
        g_where[2] = (float)at.a;
        g_where[3] = k;
        g_where[4] = at.dz;
        g_bmap_tmask = NULL;
        return;
    }

    if (sp->spot_floor && bmap_tile_height(s, at.x, at.z, &ty)) {
        /* a fixed view of a wild area: the floor is the game's own at the spot (bmap_place.h) */
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: the view's own floor: the game's tile height %.1f at the spot (the ground by the player's height: %.1f)\n",
                    (double)ty, (double)bmap_ground_y(s, at.x, at.z));
        }
        bmap_set_ref(s, ty);
    }
    p.px = at.x;
    p.pz = at.z;
    p.ca = (float)cos(at.a);
    p.sa = (float)sin(at.a);
    p.k = k;
    p.gy = bmap_stand_y(s, at.x, at.z);
    {
        /* the map point under the foe slot: invert the rotation */
        const float bx = (FOE_SX - PLACE_SX) / k, bz = (FOE_SZ - PLACE_SZ) / k;

        p.fx = p.px + p.ca * bx + p.sa * bz;
        p.fz = p.pz - p.sa * bx + p.ca * bz;
    }
    s->place_x = p.px;
    s->place_z = p.pz;
    s->place_a = (float)at.a;
    s->place_g[0] = p.gy;
    s->place_g[1] = bmap_stand_y(s, p.fx, p.fz);
    s->foe_dz = at.dz;
    /* each Pokemon on its own ground: the own one where the map is
     * placed, the foe raised or lowered onto its own (battle_view.c
     * moves the foe's slot by foe_dy, and the cameras follow it,
     * bmap_battle_warp).  (A levelled ground left both half a step off
     * on uneven ground, the foe in it or above it.) */
    s->foe_dy = k * (s->place_g[1] - p.gy);

    place_fog(s, &p);
    place_mount(s, &p);
    place_vertices(s, &p);
    place_sky(s, &p, at.a);
    if (!sp->field) {
        bmap_stand_drift(s);
    }
    bmap_topview_dump(s, nd0, 1, research);
    trees_and_grass(s, grass, nd0, k);
    bmap_sight_log(s);
    g_bmap_tmask = NULL;                     /* the scene's own (prep) */
    log_edges(s);
}
