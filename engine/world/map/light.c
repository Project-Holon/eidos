/*
 * engine/world/map/light.c -- the light, the fog and the weather of a zone,
 * and the light baked into a vertex.
 */

#include "map.h"
#include "game_addr.h"

static float shade_dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void shade_in(const Lights *l, const Mat *m, const float n[3], float out[3]);
static void shade_ds(const Lights *l, const Mat *m, const float n[3], float out[3]);

/* The light on a surface.  It is summed too, for bmap_hour: [0] the surfaces that face the main light, [1] those turned
 * away from it, each by the hour's lights and by plain daylight.  The sums are the build's own: a model that is being
 * remade (bmap_remade_make) is lit by no light, and would make the hour's colour weaker. */
void bmap_shade(Lights *l, const Mat *m, const float n[3], float out[3])
{
    /* (the light of the places without a time of day: a/0/6/1 member 28) */
    static const float k_day[4][3] = {
        { 22.0f / 31.0f, 22.0f / 31.0f, 20.0f / 31.0f }, { 5.0f / 31.0f, 6.0f / 31.0f, 7.0f / 31.0f },
        { 16.0f / 31.0f, 24.0f / 31.0f, 30.0f / 31.0f }, { 0.0f, 0.0f, 0.0f }
    };
    const float d = -shade_dot(l->dir[0], n);
    const int side = d > 0.5f ? 0 : d <= 0.0f ? 1 : -1;
    Lights day;
    float lit[3], plain[3];
    int k;

    shade_in(l, m, n, lit);
    if (l->game) {
        shade_ds(l, m, n, out);
    } else {
        memcpy(out, lit, sizeof lit);
    }
    if (side < 0 || (m->light_mask & 1u) == 0u) {
        return;
    }
    day = *l;
    memcpy(day.col, k_day, sizeof day.col);
    shade_in(&day, m, n, plain);
    for (k = 0; k < 3; k++) {
        l->hour[side][k][0] += (double)lit[k];
        l->hour[side][k][1] += (double)plain[k];
    }
}

void bmap_hour(const Lights *l, float ratio[2][3])
{
    int f, k;

    for (f = 0; f < 2; f++) {
        for (k = 0; k < 3; k++) {
            ratio[f][k] = l->hour[f][k][1] > 0.0 ? (float)(l->hour[f][k][0] / l->hour[f][k][1]) : 1.0f;
        }
    }
}

/* As the DS sums it, and the field shows it (engine/g3d/light.c, g3d_light_normal): five bits a colour, a product counted
 * in parts of 32, not 31, and what is over a whole step left away.  A texture is then multiplied by that in six bits and
 * one more, of 64 (mod6 in the renderers). */
static void shade_ds(const Lights *l, const Mat *m, const float n[3], float out[3])
{
    int i, k;

    for (k = 0; k < 3; k++) {
        float sum = floorf(m->emission[k] * 31.0f + 0.5f);
        int c5;

        for (i = 0; i < 4; i++) {
            const float d = -shade_dot(l->dir[i], n), c = floorf(l->col[i][k] * 31.0f + 0.5f);

            if (((m->light_mask >> i) & 1u) != 0u) {
                sum += c * (floorf(m->diffuse[k] * 31.0f + 0.5f) * (d > 0.0f ? d : 0.0f) + floorf(m->ambient[k] * 31.0f + 0.5f)) / 32.0f;
            }
        }
        c5 = sum >= 31.0f ? 31 : (int)sum;
        out[k] = c5 == 0 ? 0.0f : (float)((c5 * 255 / 31 >> 2) + 1) / 64.0f;
    }
}

static void shade_in(const Lights *l, const Mat *m, const float n[3], float out[3])
{
    int i, k;

    for (k = 0; k < 3; k++) {
        out[k] = m->emission[k];
    }
    for (i = 0; i < 4; i++) {
        float d;

        if (((m->light_mask >> i) & 1u) == 0u) {
            continue;
        }
        d = -shade_dot(l->dir[i], n);
        if (d < 0.0f) {
            d = 0.0f;
        }
        for (k = 0; k < 3; k++) {
            out[k] += m->diffuse[k] * l->col[i][k] * d + m->ambient[k] * l->col[i][k];
        }
    }
    for (k = 0; k < 3; k++) {
        out[k] = out[k] < 0.0f ? 0.0f : out[k] > 1.0f ? 1.0f : out[k];
    }
}

/* _TimeZoneLightTable: the hour each of 5 time zones starts, per season. */
static int zone_hour(int season, unsigned tz)
{
    static const u8 k_fallback[4][5] = {
        { 5, 10, 17, 20, 0 }, { 4, 9, 19, 21, 0 }, { 6, 10, 17, 20, 0 }, { 7, 11, 17, 19, 0 }
    };
    const u8 *t = (const u8 *)bw_arm9_rodata(GA_TIME_ZONE_LIGHT, 20u);

    if (tz >= 5u) {
        return 0;
    }
    return t != NULL ? t[(season & 3) * 5 + (int)tz] : k_fallback[season & 3][tz];
}

/* ------------------------------------------------------------------ */
/* Areas and light                                                     */
/* ------------------------------------------------------------------ */

int bmap_area_record(Ctx *c, unsigned area, unsigned *texset, int *indoor, unsigned *light)
{
    unsigned index = (area >= 2u && area < 0xD2u) ? area + (unsigned)(c->season & 3) : area;
    Buf f = bb_of(&c->area_file);

    if (index >= AREA_RECORDS) {
        index = 0;
    }
    if ((size_t)(index + 1u) * 10u > f.n) {
        return -1;
    }
    *texset = rd16(f, index * 10u + 2u);
    *indoor = f.p[index * 10u + 6u] != 0u;
    *light = f.p[index * 10u + 7u];
    return 0;
}

/* The light of one table (a member of 0x34-byte keyframes) at hour:minute; 0 when it was read, -1 (and the light
 * left as it was) when the member is not there. */
int bmap_load_light_table(Ctx *c, const char *arc, unsigned member, int hour, int minute)
{
    Blob t;
    unsigned keys, k, pick = 0u;
    int seconds = hour * 3600 + minute * 60, found = 0;

    if (bmap_arc_load(c, arc, member, &t) != 0) {
        return -1;
    }
    keys = (unsigned)(t.n / 0x34u);
    for (k = 0; k < keys && !found; k++) {
        Buf r = sub(bb_of(&t), k * 0x34u);
        int when = zone_hour(c->season, rd16(r, 0)) * 3600 + rds16(r, 2) * 60;

        if (when > seconds) {
            pick = k;
            found = 1;
        }
    }
    if (keys > 0u) {
        Buf r = sub(bb_of(&t), pick * 0x34u);
        int i, k2;
        float tmp[3];

        memset(&c->lights, 0, sizeof c->lights);
        rgb555(rd16(r, 0x32), tmp);
        for (k2 = 0; k2 < 3; k2++) {
            c->lights.clear[k2] = (u8)(tmp[k2] * 255.0f);
        }
        rgb555(rd16(r, 0x30), tmp);
        for (k2 = 0; k2 < 3; k2++) {
            c->lights.fog[k2] = (u8)(tmp[k2] * 255.0f);
        }
        for (i = 0; i < 4; i++) {
            if (r.p[4 + i] == 0) {
                continue;
            }
            for (k2 = 0; k2 < 3; k2++) {
                c->lights.dir[i][k2] = (float)rds16(r, 16u + (size_t)i * 6u + (size_t)k2 * 2u) / 4096.0f;
            }
            vnorm(c->lights.dir[i]);
            rgb555(rd16(r, 8u + (size_t)i * 2u), c->lights.col[i]);
        }
        c->lights.game = 1;
    }
    blob_free(&t);
    return keys > 0u ? 0 : -1;
}

/* The area's light (a/0/6/1 member lightType). */
void bmap_load_lights(Ctx *c, unsigned light_type, int hour, int minute)
{
    lights_fixed(&c->lights);
    (void)bmap_load_light_table(c, "a/0/6/1", light_type, hour, minute);
}

/* ---- the weather (bmap_set_weather) ---- */

int g_bmap_weather_next = -1;

void bmap_set_weather(int weather_id)
{
    g_bmap_weather_next = weather_id;
}

/* What a weather kind sets when it begins at once (aletheia src/game, the kinds' BeginPlain stages): its fog's
 * slope and offset (WEATHER_TASK_InitFog) and the index of its light table (ZONEDATA_GetLightTableMember).
 *   1 snow, 2 rain, 3 and 12 the sandstorm, 4 blizzard, 5 downpour, 6 thunderstorm, 7 storm, 8 diamond dust:
 *     ov025/weather_snow_blizzard_downpour_diamond_dust.c, ov026/weather_rain_thunderstorm_storm.c,
 *     ov027/weather_sandstorm.c;
 *   9 the fog of a fixed depth, 10 11 13 14 the fogs whose depth is the camera setting's: ov028/weather_fog.c
 *     (gFogSlopeByCameraState 0x021EEA80, bytes; gFogOffsetByCameraState 0x021EEAA4, ints; overlay 28 loads at
 *     0x021EE740).
 * Returns 0 for a weather that sets none (clear, an id not known, a table that cannot be read). */
int bmap_weather_look(int id, unsigned setting, unsigned *slope, unsigned *offset, unsigned *light)
{
    static const struct { unsigned char id, slope, light; unsigned short offset; } k[] = {
        { 1, 8, 1, 0x7F5F }, { 2, 8, 2, 0x7F5F }, { 3, 8, 3, 0x7F5E }, { 12, 8, 3, 0x7F5E }, { 4, 4, 4, 0x7B18 },
        { 5, 9, 5, 0x7F80 }, { 6, 9, 6, 0x7F80 }, { 7, 9, 7, 0x7F80 }, { 8, 8, 8, 0x7F57 }, { 9, 9, 9, 0x7F78 },
    };
    unsigned i;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if (k[i].id == id) {
            *slope = k[i].slope;
            *offset = k[i].offset;
            *light = k[i].light;
            return 1;
        }
    }
    if (id == 10 || id == 11 || id == 13 || id == 14) {
        static const char *const dirs[] = { "overlays_dec", "overlays" };
        const unsigned at_slope = GA_OV028_FOG_SLOPE - GA_WEATHER_BASE, at_offset = GA_OV028_FOG_OFFSET - GA_WEATHER_BASE;
        int d, ok = 0;

        for (d = 0; d < 2 && !ok; d++) {
            char path[1024];
            unsigned char b[4];
            FILE *f;

            snprintf(path, sizeof path, "%s/../%s/y9_0028.bin", bw_data_root(), dirs[d]);
            f = fopen(path, "rb");
            if (f == NULL) {
                continue;
            }
            /* (the slope table is one byte a camera setting, up to the offset table: 36 settings) */
            if (setting < at_offset - at_slope && fseek(f, (long)(at_slope + setting), SEEK_SET) == 0 && fread(b, 1, 1, f) == 1) {
                *slope = b[0];
                if (fseek(f, (long)(at_offset + setting * 4u), SEEK_SET) == 0 && fread(b, 1, 4, f) == 4) {
                    *offset = (unsigned)b[0] | ((unsigned)b[1] << 8) | ((unsigned)b[2] << 16) | ((unsigned)b[3] << 24);
                    ok = 1;
                }
            }
            fclose(f);
        }
        *light = (unsigned)id;
        return ok;
    }
    return 0;
}

/* The weather's light: its table's member (the arm9 table of ZONEDATA_GetLightTableMember, 0x0209E054, a word an
 * index) of archive 0x3E (a/0/6/2), at the scene's time.  The area's light stays when it cannot be read. */
void bmap_load_weather_lights(Ctx *c, unsigned light, int hour, int minute)
{
    const u8 *t = (const u8 *)bw_arm9_rodata(GA_WEATHER_LIGHT_MEMBER, 16u * 4u);

    if (t != NULL && light < 16u) {
        const unsigned member = (unsigned)t[light * 4u] | ((unsigned)t[light * 4u + 1u] << 8)
                                | ((unsigned)t[light * 4u + 2u] << 16) | ((unsigned)t[light * 4u + 3u] << 24);

        (void)bmap_load_light_table(c, "a/0/6/2", member, hour, minute);
    }
}

/* A scene whose walls the map's model paints dark (their vertex colours, no light on them), seen from a battle's
 * low camera.  The field's steep camera, under the zone's fog, never shows them so; a battle beside them does: a
 * wall running from the lit rock's colour to black across one face.  For such a scene the painted colour of the
 * ground mesh's vertices in a box is never under `floor` (each channel), so the wall is the same rock all round.
 *   97  Driftveil Gym's pit, above its lowest walkway: the north wall is painted (222, 173, 115); the west and
 *       east walls fade from a third of that to black.  The floor is six tenths of the north wall's colour.  The
 *       box is the pit's rim (outside the walkways' and lifts' own place), so the grey metal is not touched. */
void bmap_scene_wall_colours(unsigned zone, BmapScene *s)
{
    static const struct { unsigned zone; float in[4], y0; unsigned char floor[3]; } k[] = {
        { 97u, { 130.0f, 366.0f, 302.0f, 522.0f }, 400.0f, { 133, 104, 69 } },
    };
    unsigned i, j;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if (k[i].zone != zone) {
            continue;
        }
        for (j = 0; j < s->nv; j++) {
            BmapVertex *v = &s->v[j];

            /* the ground mesh and what was built onto it (the top bit), outside the inner box */
            if ((v->obj & 0x7FFFFFFFu) != 0u || v->y < k[i].y0
                || (v->x > k[i].in[0] && v->x < k[i].in[1] && v->z > k[i].in[2] && v->z < k[i].in[3])) {
                continue;
            }
            v->r = v->r < k[i].floor[0] ? k[i].floor[0] : v->r;
            v->g = v->g < k[i].floor[1] ? k[i].floor[1] : v->g;
            v->b = v->b < k[i].floor[2] ? k[i].floor[2] : v->b;
        }
    }
}

/* The zone's own fog (a/0/8/1: member 13 maps zone -> record of offset and
 * slope in depth-buffer units).  The game fogs by depth relative to the field
 * camera, so the depths turn into distances from the camera, then into
 * distances from the player (the camera looks at the player from `distance`). */
/* A fog of the DS's (offset and slope in depth-buffer units) as the zone's field camera shows it: the scene's fog
 * distances from the player.  weather: the weather's fog, which may begin in front of the player (the zone's own
 * never did here: its start is held at the player) and keeps the bend the depth buffer gives it (fog_curve). */
void bmap_fog_set(Ctx *c, unsigned zone, Buf headers, BmapScene *s, unsigned offset, unsigned slope, int weather)
{
    Blob cam;
    const unsigned setting = rd16(headers, zone * 48u + 0x1Cu) >> 9;

    if (offset < 0x7FFFu && bmap_arc_load(c, "a/0/6/0", 0u, &cam) == 0) {
        Buf cb = bb_of(&cam);

        if ((setting + 1u) * 0x2Cu <= cb.n) {
            Buf rec = sub(cb, setting * 0x2Cu);
            float dist = (float)rds32(rec, 0);
            float n = (float)rds32(rec, 0x14) / 4096.0f;
            float f = (float)rds32(rec, 0x18) / 4096.0f;
            float step = (float)(0x400u >> (slope > 10u ? 10u : slope));
            float k1, base, sl, zs, ze;

            if (n < 0.5f) {
                n = 0.5f;
            }
            if (f < n + 1.0f) {
                f = n + 1.0f;
            }
            k1 = (f + n) / (f - n);
            base = 16383.0f * (1.0f + k1);
            sl = 16383.0f * 2.0f * f * n / (f - n);
            zs = sl / (base - (float)offset);
            ze = sl / (base - (float)offset - 32.0f * step);
            if (rec.p[0x11] != 0u) {            /* W buffer: depth is 8 * distance */
                zs = (float)offset / 8.0f;
                ze = ((float)offset + 32.0f * step) / 8.0f;
            }
            if (rec.p[0x11] == 0u && (base - (float)offset - 32.0f * step <= 0.0f || ze < zs)) {
                ze = f;
            }
            s->fog_start = zs - dist;
            s->fog_end = ze - dist;
            s->fog_dist = dist;
            /* (the camera's own pitch and yaw: the fog lies along its line of sight, bmap_place) */
            s->fog_pitch = (float)(rd32(rec, 4) & 0xFFFFu) * 6.2831853f / 65536.0f;
            s->fog_yaw = (float)(rd32(rec, 8) & 0xFFFFu) * 6.2831853f / 65536.0f;
            s->fog_curve = 0.0f;
            if (weather) {
                /* The fog table rises evenly over the depth BUFFER's values (FIELD_FOG_InitFogTable: 32
                 * even steps of the slope), and a Z buffer's value is base - sl / distance: the fog at the
                 * distance z is (sl / (32 * step)) * (1/zs - 1/z).  With t = (z - zs) / zs that is
                 * (sl / (32 * step) / zs) * t / (1 + t); it need not reach 1 before the far plane (the
                 * blizzard's stops near 0.6).  (A W buffer's value is the distance itself: even.) */
                if (rec.p[0x11] == 0u && zs > 0.0f) {
                    s->fog_end = s->fog_start + zs;
                    s->fog_curve = sl / (32.0f * step) / zs;
                }
            } else if (s->fog_start < 0.0f) {
                s->fog_start = 0.0f;
            }
            if (s->fog_end < s->fog_start + 1.0f) {
                s->fog_end = s->fog_start + 1.0f;
            }
            s->fog_on = 1;
        }
        blob_free(&cam);
    }
}

void bmap_load_fog(Ctx *c, unsigned zone, Buf headers, BmapScene *s)
{
    Blob t, r;
    unsigned i;

    s->fog_on = 0;
    s->fog_curve = 0.0f;
    if (bmap_arc_load(c, "a/0/8/1", 13u, &t) != 0) {
        return;
    }
    for (i = 0; i + 4u <= t.n; i += 4u) {
        Buf tb = bb_of(&t);

        if (rd16(tb, i) == zone && bmap_arc_load(c, "a/0/8/1", rd16(tb, i + 2u), &r) == 0) {
            Buf rb = bb_of(&r);

            bmap_fog_set(c, zone, headers, s, rd32(rb, 0), rd32(rb, 4), 0);
            blob_free(&r);
            break;
        }
    }
    blob_free(&t);
}
