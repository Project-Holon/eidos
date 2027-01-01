/*
 * engine/world/map/live.c -- what stood in the field when the battle began: its
 * moving 3D objects as they were drawn, and a gym's devices.
 */

#include "map.h"

/* The models a gym's field gimmick adds on top of the map (bmap_gimmick.c:
 * curtains, doors, ...), in their initial state.  Each is a BMD0 from the
 * gimmick's archive, placed at its world position like a building. */
/* The field's 3D objects as they were when the battle began (bmap_live_set). */
#define LIVE_MAX 160
static BmapLive g_live[LIVE_MAX];
static unsigned g_live_n, g_live_zone = 0xFFFFFFFFu;

void bmap_live_set(unsigned zone, const BmapLive *list, unsigned n)
{
    n = n > LIVE_MAX ? LIVE_MAX : n;
    if (n > 0) {
        memcpy(g_live, list, n * sizeof *list);
    }
    g_live_zone = zone;
    g_live_n = n;
}

static volatile int g_mount_hidden;

void bmap_set_mount_hidden(int hidden)
{
    g_mount_hidden = hidden != 0;
}

int bmap_mount_hidden(void)
{
    return g_mount_hidden;
}

int bmap_live_has(unsigned zone)
{
    return g_live_zone == zone && g_live_n > 0u;
}

/* The name of a model file's first model ("" when it has none). */
static void live_model_name(Buf f, char out[20])
{
    Buf mdl;
    Dict d;

    out[0] = '\0';
    if (bmap_container_block(f, "MDL0", &mdl) == 0 && bmap_dict_parse(mdl, 8, &d) == 0 && d.count != 0u) {
        char nm[17];

        dict_name(&d, 0, nm);
        memcpy(out, nm, 17);
    }
}

/* Models made for the field's steep camera, by name.  Such a model is not over its place: it lies to the north
 * of it and low, and the field's camera shows it over its place, hovering.  The battle's camera is low and
 * turns, so the model goes where the field's camera shows it (over its own place, up by its offset times the
 * tangent of that camera's pitch), and rises and falls as its first animation moves it.
 *   d6_ishi_big01   Chargestone Cave's floating stone (aletheia ov021 fldeff_d06denki.c) */
static int live_field_camera_model(const char *name)
{
    return strcmp(name, "d6_ishi_big01") == 0;
}

/* The marks the field draws over a character's head (aletheia ov021 fldeff_gyoe.c: the effect takes the character
 * and follows it), by name: the four models of that effect in the field effect archive (a/0/7/5, members 50 to 53).
 * The battle's map shows no characters, so it does not show a mark drawn for one: the "!" of the cutscene before a
 * battle (the rival in the player's bedroom, a trainer who has seen the player) hung in the room's air, as large as
 * a window.
 *   sisen_ef    "!"
 *   mark_hate   "?"
 *   mark_onpu   the note
 *   mark_ten    "..."
 * The same holds for what the field draws round a character's body, each made for one character and placed on it (the
 * effects of ov021 that take the character: fldeff_splash.c, _kemuri.c, _hide.c, _bubble.c, _shadow.c, _fishing.c):
 * the foam round the player's feet in shallow water stood frozen in the air of the battle.
 *   shibuki     the foam round the feet in shallow water (not shibuki01, the wake of the surfing Pokemon)
 *   hero_kemu   the dust of running
 *   mv_hide_tsuchi, mv_hide_kusa, mv_hide_ochiba    what a hidden trainer waits under (the last in Black 2)
 *   awa         a diver's bubbles
 *   kage        the shadow
 *   fishing_lure    the player's lure */
static int live_character_mark(const char *name)
{
    static const char *const k_name[] = {
        "sisen_ef", "mark_hate", "mark_onpu", "mark_ten", "shibuki", "hero_kemu", "mv_hide_tsuchi", "mv_hide_kusa",
        "mv_hide_ochiba",
        "awa", "kage", "fishing_lure",
    };
    unsigned i;

    for (i = 0; i < sizeof k_name / sizeof k_name[0]; i++) {
        if (strcmp(name, k_name[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/* They stand in the battle's map where the field drew them. */
int bmap_add_live(Ctx *c, unsigned zone, float px, float pz)
{
    static BmapLive live[LIVE_MAX];
    unsigned n = bmap_live_has(zone) ? g_live_n : 0u, i, shown = 0;

    memcpy(live, g_live, sizeof live);
    for (i = 0; i < n; i++) {
        Buf mb = { live[i].mdl, live[i].mdl_n }, tb = { live[i].tex, live[i].tex_n };
        Model md;
        char setkey[40], name[20];
        Aff place = aff_identity();
        int rc, fieldcam;
        unsigned a;
        u32 pose;
        size_t v0, k;

        if (mb.p == NULL || bmap_model_parse(mb, &md) != 0) {
            continue;
        }
        live_model_name(mb, name);
        if (live_character_mark(name)) {
            if (getenv("BMAP_PLACE_LOG") != NULL) {
                fprintf(stderr, "bmap: live %s belongs to a character: not shown\n", name);
            }
            continue;
        }
        fieldcam = live_field_camera_model(name) && live[i].field_tan > 0.0f;
        if (fieldcam && c->bob_n == 0u && live[i].nanim > 0u && live[i].anim[0].n >= 4u && memcmp(live[i].anim[0].p, "BCA0", 4) == 0) {
            /* its first animation's rise, a value a frame: the model is posed at each frame and built aside;
             * how much higher its lowest corner lies than at frame 0 is that frame's rise */
            Buf ab = { live[i].anim[0].p, live[i].anim[0].n }, jnt;
            unsigned nf = 0, f;
            float y0 = 0.0f;

            if (bmap_container_block(ab, "JNT0", &jnt) == 0) {
                Dict dj;

                if (bmap_dict_parse(jnt, 8, &dj) == 0 && dj.count != 0u) {
                    nf = rd16(sub(jnt, dict_off(&dj, 0)), 4);
                }
            }
            nf = nf > BMAP_BOB_MAX ? BMAP_BOB_MAX : nf;
            for (f = 0; f < nf; f++) {
                size_t sv = c->nv, st = c->ntag, sg = c->ngt;
                float lo = 1e30f;
                Aff at = aff_identity();

                bmap_model_pose(&md, ab, (int)f);
                if (bmap_add_model(c, &md, "Lbob", tb.p != NULL ? tb : mb, &at, 0, NULL) != 0) {
                    break;
                }
                for (k = sv; k < c->nv; k++) {
                    lo = fminf(lo, c->v[k].y);
                }
                c->nv = sv;
                c->ntag = st;
                c->ngt = sg;
                if (f == 0u) {
                    y0 = lo;
                }
                c->bob_y[f] = lo - y0;
            }
            c->bob_n = f;
        }
        /* the pose: each joint animation at the frame the field had it on (a model that rises and falls by
         * itself here starts from its animation's first frame) */
        pose = 0u;
        for (a = 0; a < live[i].nanim; a++) {
            Buf ab = { live[i].anim[a].p, live[i].anim[a].n };

            if (ab.p != NULL && ab.n >= 4u && memcmp(ab.p, "BCA0", 4) == 0) {
                const int fr = fieldcam && a == 0u ? 0 : live[i].anim[a].frame;

                bmap_model_pose(&md, ab, fr);
                pose = (pose ^ (u32)(a + 1u) ^ ((u32)fr << 8)) * 16777619u;   /* (which animation at which frame) */
            } else if (ab.p != NULL && ab.n >= 4u && memcmp(ab.p, "BTP0", 4) == 0) {
                bmap_pat_hold(&md, ab, live[i].anim[a].frame);
                pose = (pose ^ (u32)(a + 1u) ^ ((u32)live[i].anim[a].frame << 8)) * 16777619u;
            }
        }
        memcpy(place.t, live[i].t, sizeof place.t);
        memcpy(place.r, live[i].r, sizeof place.r);
        snprintf(setkey, sizeof setkey, "L%p", (const void *)(tb.p != NULL ? tb.p : mb.p));
        c->cur_far = (u8)(fabsf(live[i].t[0] - px) > NEAR_REACH || fabsf(live[i].t[2] - pz) > NEAR_REACH);
        c->obj++;
        v0 = c->nv;
        c->cur_bob = (u8)(fieldcam && c->bob_n > 1u);
        /* the Pokemon the player surfs on (fldeff_namipoke.c: a/0/7/5 member 0x31 "sea_ride", its wake
         * 0x36 "shibuki01"): drawn where the field had it, under the player; bmap_place moves it under the
         * player's own Pokemon, and the renderers leave it out while that Pokemon is the one surfed on */
        c->cur_mount = (u8)(strcmp(name, "sea_ride") == 0 || strcmp(name, "shibuki01") == 0);
        if (strcmp(name, "sea_ride") == 0) {
            c->has_mount = 1;
            memcpy(c->mount_t, live[i].t, sizeof c->mount_t);
            c->mount_fwd[0] = live[i].r[2][0];    /* where the model's +z (its front) goes */
            c->mount_fwd[1] = live[i].r[2][2];
        }
        /* remade by its own name (a gym gimmick's curtain or door: bmap_add_gimmicks does the same); the key names the
         * model, not its pose, so its entry must hold for every pose the field may have it in */
        {
            char okey[24];

            snprintf(okey, sizeof okey, "o%s", name);
            g_bmap_done = name[0] == '\0' ? NULL : bmap_done_get_posed(c, okey, pose, &md, setkey, tb.p != NULL ? tb : mb);
        }
        {
            /* its texture animations at the frames the field had them on (a switch's pad, a rail's lit branch) */
            BldAnim ba;

            memset(&ba, 0, sizeof ba);
            ba.has_fixed = 1u;
            for (a = 0; a < live[i].nanim && ba.n < 4u; a++) {
                if (live[i].anim[a].p != NULL && live[i].anim[a].n >= 4u && memcmp(live[i].anim[a].p, "BTA0", 4) == 0) {
                    ba.bta[ba.n].p = live[i].anim[a].p;
                    ba.bta[ba.n].n = live[i].anim[a].n;
                    ba.fixed[ba.n] = live[i].anim[a].frame;
                    ba.n++;
                }
            }
            rc = bmap_add_model(c, &md, setkey, tb.p != NULL ? tb : mb, &place, 2, ba.n > 0u ? &ba : NULL);
        }
        g_bmap_done = NULL;
        c->cur_bob = 0;
        c->cur_mount = 0;
        if (rc == 0 && fieldcam && c->nv > v0) {
            float z0 = 1e30f, z1 = -1e30f, d;

            for (k = v0; k < c->nv; k++) {
                z0 = fminf(z0, c->v[k].z);
                z1 = fmaxf(z1, c->v[k].z);
            }
            d = live[i].t[2] - 0.5f * (z0 + z1);
            for (k = v0; k < c->nv; k++) {
                c->v[k].z += d;
                c->v[k].y += d * live[i].field_tan;
            }
        }
        model_free(&md);
        if (rc != 0) {
            return rc;
        }
        shown++;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };

            for (k = v0; k < c->nv; k++) {
                lo[0] = fminf(lo[0], c->v[k].x); hi[0] = fmaxf(hi[0], c->v[k].x);
                lo[1] = fminf(lo[1], c->v[k].y); hi[1] = fmaxf(hi[1], c->v[k].y);
                lo[2] = fminf(lo[2], c->v[k].z); hi[2] = fmaxf(hi[2], c->v[k].z);
            }
            fprintf(stderr, "bmap: live %s at %.0f %.0f %.0f, %u animations (first at frame %d)%s\n", name, (double)live[i].t[0],
                    (double)live[i].t[1], (double)live[i].t[2], live[i].nanim, live[i].nanim ? live[i].anim[0].frame : -1,
                    fieldcam ? ", made for the field's camera" : "");
            fprintf(stderr, "bmap: live %s: %u triangles, x %.1f to %.1f, y %.1f to %.1f, z %.1f to %.1f\n", name,
                    (unsigned)((c->nv - v0) / 3u), (double)lo[0], (double)hi[0], (double)lo[1], (double)hi[1], (double)lo[2], (double)hi[2]);
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: live objects: %u of %u shown in zone %u (noted for zone %u)\n", shown, n, zone, g_live_zone);
    }
    return 0;
}

/* The player's own place and height (bmap_set_rider): the lift under it stands at that height. */
static struct { float x, z, y; int has; } g_rider;

void bmap_set_rider(float x, float z, float y, int has)
{
    g_rider.x = x;
    g_rider.z = z;
    g_rider.y = y;
    g_rider.has = has;
}

int bmap_add_gimmicks(Ctx *c, unsigned zone, float px, float pz)
{
    const BmapGimmickModel *gm;
    unsigned n = bmap_gimmick_models(zone, &gm), i;
    BmapGimmickFloor fl[24];
    const unsigned nfl = bmap_gimmick_floors(zone, fl, 24);

    for (i = 0; i < n; i++) {
        Blob mb, tb, ab, lb;
        Model md;
        char setkey[40], name[20], okey[24];
        float t[3];
        Aff place;
        int rc, lift_anim = -1;
        BldAnim ba;

        memset(&tb, 0, sizeof tb);
        if (bmap_arc_load(c, gm[i].arc, gm[i].model, &mb) != 0) {
            continue;
        }
        if (bmap_model_parse(bb_of(&mb), &md) != 0) {
            blob_free(&mb);
            continue;
        }
        if (gm[i].tex >= 0) {
            bmap_arc_load(c, gm[i].arc, (u32)gm[i].tex, &tb);
        }
        if (gm[i].anim >= 0 && bmap_arc_load(c, gm[i].arc, (u32)gm[i].anim, &ab) == 0) {
            bmap_model_pose(&md, bb_of(&ab), gm[i].frame);
            blob_free(&ab);
        }
        snprintf(setkey, sizeof setkey, "m%s_%d", gm[i].arc, gm[i].tex >= 0 ? gm[i].tex : (int)gm[i].model);
        t[0] = gm[i].x;
        t[1] = gm[i].y;
        t[2] = gm[i].z;
        {
            /* the lift the player rides: at the player's height (bmap_set_rider) */
            unsigned q;

            for (q = 0; q < nfl; q++) {
                const BmapGimmickFloor *f = &fl[q];
                const float x0 = (float)f->tx * 16.0f, x1 = x0 + (float)f->w * 16.0f;
                const float z0 = (float)f->tz * 16.0f, z1 = z0 + (float)f->d * 16.0f;

                if (f->lift && g_rider.has && gm[i].x >= x0 && gm[i].x < x1 && gm[i].z >= z0 && gm[i].z < z1
                    && g_rider.x >= x0 && g_rider.x < x1 && g_rider.z >= z0 && g_rider.z < z1
                    && (fabsf(f->y[0] - gm[i].y) < 1.0f || fabsf(f->y[1] - gm[i].y) < 1.0f)
                    && (fabsf(f->y[0] - g_rider.y) < 1.0f || fabsf(f->y[1] - g_rider.y) < 1.0f)) {
                    t[1] = fabsf(f->y[0] - g_rider.y) < 1.0f ? f->y[0] : f->y[1];
                }
            }
        }
        {
            /* a lift: the texture animation of its state (which of its arrow signs is lit), held at its first frame
             * as the gimmick holds it (bmap_gimmick_lift_anim) */
            unsigned q, li = 0;

            for (q = 0; q < nfl; q++) {
                const BmapGimmickFloor *f = &fl[q];
                const float x0 = (float)f->tx * 16.0f, x1 = x0 + (float)f->w * 16.0f;
                const float z0 = (float)f->tz * 16.0f, z1 = z0 + (float)f->d * 16.0f;

                if (!f->lift) {
                    continue;
                }
                if (gm[i].x >= x0 && gm[i].x < x1 && gm[i].z >= z0 && gm[i].z < z1
                    && (fabsf(f->y[0] - t[1]) < 1.0f || fabsf(f->y[1] - t[1]) < 1.0f)) {
                    lift_anim = bmap_gimmick_lift_anim(zone, li, gm[i].model, fabsf(f->y[0] - t[1]) >= 1.0f);
                }
                li++;
            }
        }
        memset(&ba, 0, sizeof ba);
        memset(&lb, 0, sizeof lb);
        if (lift_anim >= 0 && bmap_arc_load(c, gm[i].arc, (u32)lift_anim, &lb) == 0 && lb.n >= 4u && memcmp(lb.p, "BTA0", 4) == 0) {
            ba.has_fixed = 1u;
            ba.bta[0] = bb_of(&lb);
            ba.fixed[0] = 0;
            ba.n = 1u;
        }
        place = aff_yaw(gm[i].turns, t);
        c->cur_far = (u8)(fabsf(gm[i].x - px) > NEAR_REACH || fabsf(gm[i].z - pz) > NEAR_REACH);
        c->obj++;
        /* (remade by its own name, as the field's live object of the same model is: live_remade) */
        live_model_name(bb_of(&mb), name);
        snprintf(okey, sizeof okey, "o%s", name);
        g_bmap_done = bmap_done_get_key(c, okey, &md, setkey, bb_of(tb.p != NULL ? &tb : &mb));
        if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {
            fprintf(stderr, "bmap: gimmick %s (%s %u) at %.0f %.0f%s\n", okey, gm[i].arc, (unsigned)gm[i].model, (double)t[0],
                    (double)t[2], g_bmap_done != NULL ? " completed" : "");
        }
        /* The textures are the model's own unless a separate set is named. */
        rc = bmap_add_model(c, &md, setkey, bb_of(tb.p != NULL ? &tb : &mb), &place, 2, ba.n > 0u ? &ba : NULL);   /* placed */
        g_bmap_done = NULL;
        model_free(&md);
        blob_free(&tb);
        blob_free(&mb);
        blob_free(&lb);
        if (rc != 0) {
            return rc;
        }
    }
    return 0;
}
