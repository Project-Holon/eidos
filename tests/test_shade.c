/*
 * tests/test_shade.c -- light and shade on the battle's sprites (engine/world/shade, docs/sprite-shading.md).
 *
 * Without game data: the 64 directions, the packed record (every direction comes back, a damaged one is refused), the
 * mosaic, the reader's colours, and what the builder says of a sprite it has no recipe for or that was changed.
 *
 * With the game's archives (DATA_ROOT): five sheets are made and compared with the sums of the approved result, and the
 * poses of two of them: none of them changes the resting picture.
 *
 *     test_shade [DATA_ROOT]
 *     SUMS=1 test_shade DATA_ROOT > engine/world/shade/sums.txt       (after a change of the recipes or the builder)
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "port_test.h"
#include "record.h"
#include "shade.h"
#include "sun_sheet.h"

#define START 0xCBF29CE484222325ull
#define PRIME 0x100000001B3ull

static ShadeSheet g_s;

static void directions(void)
{
    static const double high[4] = { 30, 42, 55, 70 };
    const float below[3] = { 0.0f, -1.0f, 0.0f };
    int k, wrong = 0;

    for (k = 0; k < SHADE_DIRS; k++) {
        const double e = high[k / 16] * 3.14159265358979 / 180.0, a = 2.0 * 3.14159265358979 * (k % 16) / 16.0;
        const float d[3] = { (float)(cos(e) * sin(a)), (float)sin(e), (float)(cos(e) * cos(a)) };

        wrong += shade_dir(d) != k;
    }
    BW_CHECK_EQ("each direction is its own nearest", wrong, 0);
    BW_CHECK_EQ("a light from below still has one", shade_dir(below) >= 0 && shade_dir(below) < SHADE_DIRS, 1);
}

/* A made-up sheet: 40 pens, a drawn disc, some texels that change with the direction, a flame. */
static int record(void)
{
    u8 *const texels = (u8 *)calloc(1, SHADE_TEXELS), *const glow = (u8 *)calloc(1, SHADE_TEXELS), *rec = NULL, *bad;
    u16 *const pens = (u16 *)calloc((size_t)SHADE_TEXELS * SHADE_DIRS, sizeof *pens);
    ShadeDraft d;
    u32 n = 0, i;
    int k, wrong = 0, glows = 0;

    BW_REQUIRE("memory", texels != NULL && glow != NULL && pens != NULL);
    for (i = 0; i < SHADE_TEXELS; i++) {
        const int x = (int)(i % SHADE_W) - 90, y = (int)(i / SHADE_W) - 60;

        texels[i] = x * x + y * y < 2500 ? (u8)(1 + i % 15u) : 0u;
        glow[i] = texels[i] != 0u && x > 20 ? (u8)(x > 40 ? 255 : 48) : 0u;
        for (k = 0; k < SHADE_DIRS; k++) {
            const u32 shade = x * (k % 16 - 8) + y * (k / 16) > 0;

            pens[(u32)k * SHADE_TEXELS + i] = (u16)((i % 5u + 1u) | (i % 4u + 6u) << 4 | (shade ? 2u : 0u) << 8 | shade << 12);
        }
    }
    memset(&d, 0, sizeof d);
    d.files_sum = 77;
    d.key = 99;
    d.dir = -1;
    d.dirs = SHADE_DIRS;
    d.texels = texels;
    d.pens = pens;
    d.glow_most = 10;
    d.hue[0] = 1.0f;
    d.glow = glow;
    BW_REQUIRE("it is packed", shade_record(&d, &rec, &n) == 0 && rec != NULL);
    BW_CHECK_EQ("the store takes it", shade_current(rec, n, 77), 1);
    BW_CHECK_EQ("not for other files", shade_current(rec, n, 78), 0);
    BW_CHECK_EQ("not cut short", shade_current(rec, n - 1u, 77), 0);
    for (k = 0; k < SHADE_DIRS; k++) {
        BW_REQUIRE("a direction opens", shade_open(rec, n, k, &g_s) == 0);
        for (i = 0; i < SHADE_TEXELS; i++) {
            const ShadePen *p = &g_s.pen[g_s.at[i]];

            if (texels[i] != 0u) {
                wrong += (p->lit | p->dark << 4 | p->how << 8 | p->light << 12) != pens[(u32)k * SHADE_TEXELS + i];
                glows += g_s.glow[i] != glow[i];
            }
        }
    }
    BW_CHECK_EQ("every texel of every direction", wrong, 0);
    BW_CHECK_EQ("and the flame's reach", glows, 0);
    BW_CHECK_EQ("no direction 64", shade_open(rec, n, SHADE_DIRS, &g_s), -1);
    /* damage: refused by the sum, and never read out of bounds without it */
    bad = (u8 *)malloc(n);
    BW_REQUIRE("memory", bad != NULL);
    for (wrong = 0, i = 80; i < n; i += 1u + n / 200u) {
        memcpy(bad, rec, n);
        bad[i] ^= 0x41;
        wrong += shade_current(bad, n, 77);
        (void)shade_open(bad, n, (int)(i % SHADE_DIRS), &g_s);
    }
    BW_CHECK_EQ("a damaged one is refused", wrong, 0);
    free(bad);
    free(rec);
    rec = NULL;
    d.dir = 5;
    d.dirs = 1;
    BW_REQUIRE("one direction is packed", shade_record(&d, &rec, &n) == 0);
    BW_CHECK_EQ("it is no store's", shade_current(rec, n, 77), 0);
    BW_CHECK_EQ("it opens for that direction", shade_open(rec, n, 5, &g_s), 0);
    BW_CHECK_EQ("and no other", shade_open(rec, n, 6, &g_s), -1);
    free(rec);
    free(texels);
    free(glow);
    free(pens);
    return 0;
}

static void put(u8 *p, int v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static void mosaic(void)
{
    static u8 in[SHADE_TEXELS / 2], out[SHADE_TEXELS / 2], head[12 + 48];
    static u16 from[SHADE_TEXELS];

    /* one cell of 8 x 4 at (8, 4); one drawn texel in its second block of 4 */
    memset(in, 0, sizeof in);
    in[(5 * SHADE_W + 14) / 2] = 7;
    memset(head, 0, sizeof head);
    put(head, 1);
    put(head + 12 + 8, 8 << 12);
    put(head + 12 + 12, 4 << 12);
    put(head + 12 + 16, 8 << 12);
    put(head + 12 + 20, 4 << 12);
    shade_mosaic(in, head, sizeof head, 3, out, from);
    BW_CHECK_EQ("the block takes the texel", out[(4 * SHADE_W + 12) / 2], 0x77);
    BW_CHECK_EQ("... all of it", out[(7 * SHADE_W + 14) / 2], 0x77);
    BW_CHECK_EQ("... and says from where", from[4 * SHADE_W + 12], 5 * SHADE_W + 14);
    BW_CHECK_EQ("the empty block stays empty", out[(4 * SHADE_W + 8) / 2], 0);
    shade_mosaic(in, head, 12, 3, out, from);
    BW_CHECK_EQ("a cut header: nothing changes", memcmp(in, out, sizeof in), 0);
}

static void reader(void)
{
    static u8 texels[SHADE_TEXELS / 2], rgba[SHADE_TEXELS * 4], row[SHADE_TEXELS];
    u16 pal[16 * SHADE_ROWS];
    ShadeLight l;
    int i;

    memset(&g_s, 0, sizeof g_s);
    memset(&l, 0, sizeof l);
    memset(pal, 0, sizeof pal);
    memset(rgba, 9, sizeof rgba);
    memset(texels, 0x11, sizeof texels);
    texels[0] = 0x10;                   /* (texel 0 is see-through) */
    pal[1] = 20;                        /* red 164.5 of 255 */
    pal[2] = 10;                        /* red 82.3 */
    pal[16 + 1] = 31;
    g_s.n_pens = 4;
    g_s.pen[0] = (ShadePen){ 1, 2, SHADE_LIT, SHADE_IN_LIGHT };
    g_s.pen[1] = (ShadePen){ 1, 2, SHADE_DARK, SHADE_IN_SHADE };
    g_s.pen[2] = (ShadePen){ 1, 2, SHADE_HALF, SHADE_OF_ITS_OWN };
    g_s.pen[3] = (ShadePen){ 1, 1, SHADE_LIT, SHADE_IN_LIGHT };
    g_s.at[2] = 1;
    g_s.at[3] = 2;
    g_s.at[4] = 3;
    g_s.at[5] = 1;
    row[4] = 1;
    l.on = 1;
    l.strength = 1.0f;
    for (i = 0; i < 3; i++) {
        l.hour[0][i] = 1.0f;
        l.hour[1][i] = 0.5f;
    }
    shade_paint(&g_s, &l, texels, pal, NULL, 0, rgba);
    BW_CHECK_EQ("see-through stays", rgba[0], 9);
    BW_CHECK_EQ("in the light: its own colour", rgba[4], 165);
    BW_CHECK_EQ("in the shade: the darker slot, in the hour's shade", rgba[8], 41);
    BW_CHECK_EQ("half way, and no hour on what shines itself", rgba[12], 123);
    l.strength = 0.0f;
    shade_paint(&g_s, &l, texels, pal, NULL, 0, rgba);
    BW_CHECK_EQ("a weak light: half the way to the darker slot", rgba[8], 62);
    shade_paint(&g_s, &l, texels, pal, row, 0, rgba);
    BW_CHECK_EQ("another row of the palette", rgba[16], 255);
    BW_CHECK_EQ("... for its texels alone", rgba[4], 165);
}

/* The moon's light and a flame's on one dot. */
static void flame(void)
{
    static const SunPen k_pen[3] = { { 1, 1, 0, 128, { 0, 0, 0 } }, { 1, 2, 32, 128, { 0, 0, 0 } }, { 2, 2, 0, 128, { 0, 0, 0 } } };
    static u8 texels[SHADE_TEXELS / 2], off[SHADE_TEXELS * 4], on[SHADE_TEXELS * 4];
    u16 pal[16] = { 0 };
    ShadeLight l;
    int i;

    shade_blank(&g_s, 0);
    memset(texels, 0x11, sizeof texels);
    memset(&l, 0, sizeof l);
    pal[1] = 20 | 20 << 5 | 20 << 10;   /* grey, and darker */
    pal[2] = 8 | 8 << 5 | 8 << 10;
    g_s.sun_pen = k_pen;
    g_s.sun_tone[1] = SUN_BETWEEN;
    g_s.sun_tone[2] = SUN_SHADE;
    memset(g_s.sun, 2, sizeof g_s.sun);
    g_s.glow_most = 100;
    g_s.hue[0] = 1.0f;                  /* a red one */
    g_s.hue[1] = 0.3f;
    g_s.glow[1] = 254;
    g_s.glow[2] = 128;
    g_s.glow[3] = 255;
    l.on = 1;
    l.dark = 0.4f;
    for (i = 0; i < 6; i++) {
        l.hour[i / 3][i % 3] = i % 3 == 2 ? 1.0f : 0.6f;
    }
    shade_paint(&g_s, &l, texels, pal, NULL, 100, off);
    BW_CHECK_EQ("at night all of it is blue", off[4] < off[6], 1);
    l.glow = 1.8f;
    shade_paint(&g_s, &l, texels, pal, NULL, 100, on);
    BW_CHECK_EQ("beside a red flame it is red", on[4] > on[5] + 40 && on[4] > on[6] + 40, 1);
    BW_CHECK_EQ("... less farther out", on[8] < on[4] && on[8] > off[8] + 10, 1);
    BW_CHECK_EQ("... and where none falls as before", memcmp(on, off, 4) == 0, 1);
    BW_CHECK_EQ("the flame itself has no hour", on[12] == on[14], 1);
    shade_paint(&g_s, &l, texels, pal, NULL, 0, on);
    BW_CHECK_EQ("no flame in the picture: nothing", memcmp(on, off, 12), 0);
    l.dark = 0.0f;
    shade_paint(&g_s, &l, texels, pal, NULL, 100, on);
    BW_CHECK_EQ("by day: nothing", memcmp(on, off, 12), 0);
}

/* A pose lays its own pens over the sheet at rest. */
static void poses(void)
{
    static ShadeSheet out;
    const u16 a[2] = { 3, 4 }, b[2] = { 4, 3 };
    u64 key[3];
    u32 to[3] = { 0, 1, 1 }, at[3] = { 0, 0, 2 }, like[2] = { 0, 1 };
    u16 texel[2] = { 5, 9 };
    ShadePen pen[2] = { { 1, 2, SHADE_LIT, SHADE_IN_LIGHT }, { 7, 8, SHADE_DARK, SHADE_IN_SHADE } };
    ShadeMoves m;

    memset(&g_s, 0, sizeof g_s);
    g_s.n_pens = 2;
    g_s.pen[0] = (ShadePen){ 1, 2, SHADE_DARK, SHADE_IN_SHADE };
    g_s.pen[1] = pen[0];
    key[0] = shade_pose_key(0, 0, a, 2);
    key[1] = shade_pose_key(0, 1, a, 2);
    key[2] = shade_pose_key(0, 2, a, 2);
    memset(&m, 0, sizeof m);
    m.n = 2;
    m.keys = 3;
    m.key = key;
    m.to = to;
    m.at = at;
    m.texel = texel;
    m.pen = pen;
    m.like = like;
    BW_CHECK_EQ("a pose is found", shade_moves_find(&m, shade_pose_key(0, 1, a, 2)), 1);
    BW_CHECK_EQ("two can share one", shade_moves_find(&m, shade_pose_key(0, 2, a, 2)), 1);
    BW_CHECK_EQ("not with the nodes the other way", shade_moves_find(&m, shade_pose_key(0, 1, b, 2)), -1);
    BW_CHECK_EQ("not in another sequence", shade_moves_find(&m, shade_pose_key(1, 1, a, 2)), -1);
    shade_moves_put(&m, 0, &g_s, &out);
    BW_CHECK_EQ("the resting pose is the sheet", memcmp(&out, &g_s, sizeof out), 0);
    shade_moves_put(&m, 1, &g_s, &out);
    BW_CHECK_EQ("a pen the sheet has", out.at[5], 1);
    BW_CHECK_EQ("a new one", out.at[9] == 2u && out.n_pens == 3u && out.pen[2].dark == 8u, 1);
    BW_CHECK_EQ("the others stay", out.at[6], 0);
}

/* ---- the game's own sheets ---- */

static int read_files(const ShadeWho *w, ShadeFiles *f)
{
    static const u8 poke[SHADE_FILES] = { 2, 5, 6, 7, 8, 18 }, people[SHADE_FILES] = { 1, 3, 4, 5, 6, 0 };
    BwArcFile arc;
    int i, rc = 0;

    memset(f, 0, sizeof *f);
    if (bw_arc_open(&arc, w->kind == 0 ? "a/0/0/4" : w->back ? "a/0/7/3" : "a/0/7/2") != 0) {
        return -1;
    }
    for (i = 0; i < SHADE_FILES && rc == 0; i++) {
        const u32 m = w->kind != 0 ? w->num * 8u + people[i]
                                   : w->num * 20u + poke[i] + (i == SHADE_SHEET ? w->female : 0u) + (w->back && i < SHADE_FIGURE ? 9u : 0u);
        const long n = bw_arc_member_size(&arc, m);

        f->f[i].p = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
        f->f[i].n = n > 0 ? (u32)n : 0u;
        rc = f->f[i].p != NULL && bw_arc_read_member(&arc, m, f->f[i].p, (u32)n) == n ? 0 : -1;
    }
    bw_arc_close(&arc);
    return rc;
}

static void files_free(ShadeFiles *f)
{
    int i;

    for (i = 0; i < SHADE_FILES; i++) {
        free(f->f[i].p);
    }
}

/* `other`: the data of another game, for the second recipes of the sprites that it has drawn again. */
static int sums(const char *data, const char *other)
{
    ShadeWho w, was;
    unsigned i;

    printf("# kind num back female, the sum of the sprite's files, KB of work space, the sum of its palette (made by test_shade with SUMS=1)\n");
    for (i = 0; shade_recipe_at(i, &w); i++) {
        ShadeFiles f;
        u8 *rec = NULL;
        u32 used = 0, n;
        u64 sum;
        const int second = i > 0 && w.kind == was.kind && w.num == was.num && w.back == was.back && w.female == was.female;
        int bad;

        was = w;
        bw_set_data_root(second && other != NULL ? other : data);
        bad = read_files(&w, &f);
        if (bad != 0 && other != NULL) {                    /* (a form that only the other game has) */
            bw_set_data_root(other);
            bad = read_files(&w, &f);
        }
        if (bad != 0 || shade_make_in(&w, &f, -1, NULL, 80u << 20, &used, &rec, &n) != 0) {
            fprintf(stderr, "test_shade: %u %u %u: no sheet\n", w.kind, w.num, w.back);
            return 1;
        }
        sum = shade_files_sum(&f);
        printf("%u %u %u %u %08x%08x %u %08x\n", w.kind, w.num, w.back, w.female, (u32)(sum >> 32), (u32)sum, (used + 131071u) / 65536u * 64u, shade_colours_sum(&f));
        free(rec);
        files_free(&f);
    }
    return 0;
}

/* How a sheet's poses came out; the first is the resting one. */
static int game_poses(const ShadeWho *who, const ShadeFiles *f, u32 n, u64 sum)
{
    const int stop = 1;
    ShadeMoves *m = NULL;
    u64 h = START;
    u32 i;

    BW_CHECK_EQ("the poses can be stopped", shade_moves(who, f, 34, &stop, &m), SHADE_STOPPED);
    BW_REQUIRE("the poses are made", shade_moves(who, f, 34, NULL, &m) == 0 && m != NULL);
    BW_CHECK_EQ("at rest nothing changes", m->at[1], 0);
    for (i = 0; i < m->at[m->n]; i++) {
        h = (h ^ (m->texel[i] | (u32)m->pen[i].lit << 16 | (u32)m->pen[i].dark << 20 | (u32)m->pen[i].how << 24)) * PRIME;
    }
    if (m->n != n || h != sum) {
        printf("  poses of %u: %u, %08x%08x\n", who->num, m->n, (u32)(h >> 32), (u32)h);
    }
    BW_CHECK_EQ("as many as its animation has", m->n, n);
    BW_CHECK_EQ("the shade in them", h == sum, 1);
    free(m);
    return 0;
}

/* ---- the numbers for any place of the sun (assets/battle-sun.dat) ---- */

static int sun_bytes(u32 at, void *out, u32 n)
{
    FILE *f = fopen(SUN_DAT, "rb");
    const int ok = f != NULL && fseek(f, (long)at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;

    if (f != NULL) {
        fclose(f);
    }
    return ok ? 0 : -1;
}

static void sun_dir(int turn, double height, float d[3])
{
    const double pi = 3.14159265358979323846, e = height * pi / 180, a = turn * pi / 72;

    d[0] = (float)(cos(e) * sin(a));
    d[1] = (float)sin(e);
    d[2] = (float)(cos(e) * cos(a));
}

/* Every sprite of the game with a recipe has its numbers; the picture in a white light is the pens' own colours, dot for
 * dot; *sum: over the pens of all of them at 24 places of the sun. */
static int game_suns(u32 *sides, u64 *sum)
{
    static u8 texels[SHADE_TEXELS / 2], rgba[SHADE_TEXELS * 4];
    u32 i, j, wrong = 0, none = 0;
    ShadeLight l;
    ShadeWho who;

    shade_sun_source(sun_bytes);
    memset(&l, 0, sizeof l);
    l.on = 1;
    for (j = 0; j < 6u; j++) {
        l.hour[j / 3u][j % 3u] = 1.0f;
    }
    *sides = 0;
    *sum = START;
    for (i = 0; shade_recipe_at(i, &who); i++) {
        u16 pal[16] = { 0 };
        ShadeFiles f;
        ShadeSun *s;
        int turn, c;

        if (who.kind != 0) {
            continue;
        }
        if (read_files(&who, &f) != 0 || shade_fits(&who, &f) != SHADE_FITS) {       /* (Black 2's drawing, or another number) */
            files_free(&f);
            continue;
        }
        BW_REQUIRE("the sheet's texels", shade_texels(&f, texels) == 0);
        s = shade_sun_new(&f, texels);
        if (s == NULL) {
            printf("  no numbers for %u%s%s\n", who.num, who.back ? " back" : "", who.female ? " female" : "");
            none++;
            files_free(&f);
            continue;
        }
        ++*sides;
        for (j = 1; j < 16u; j++) {
            pal[j] = (u16)(j * 2113u & 0x7FFFu);
        }
        for (turn = 0; turn < 24; turn++) {
            static const double k_height[4] = { 30, 42, 55, 70 };
            float d[3];
            u8 own[16][3];

            sun_dir(turn * 6, k_height[turn & 3], d);
            shade_blank(&g_s, 0);
            shade_sun_light(s, d, 0, &g_s);
            for (j = 0; j < SHADE_TEXELS; j++) {
                *sum = (*sum ^ g_s.sun[j]) * PRIME;
            }
            if (turn % 8 != 0) {
                continue;
            }
            shade_paint(&g_s, &l, texels, pal, NULL, 0, rgba);
            for (j = 0; j < 16u; j++) {
                for (c = 0; c < 3; c++) {
                    own[j][c] = (u8)((float)(pal[j] >> (c * 5) & 31u) * 255.0f / 31.0f + 0.5f);
                }
            }
            for (j = 0; j < SHADE_TEXELS; j++) {
                u8 to[3];

                if (g_s.sun[j] != SUN_NONE) {
                    sun_colour(&g_s.sun_pen[g_s.sun[j]], (const uint8_t (*)[3])own, to);
                    wrong += memcmp(to, rgba + 4u * j, 3) != 0;
                }
            }
        }
        shade_sun_free(s);
        files_free(&f);
    }
    BW_CHECK_EQ("no sprite is without its numbers", none, 0);
    BW_CHECK_EQ("a white light: the pens' own colours", wrong, 0);
    return 0;
}

static int game_sheets(void)
{
    static const struct { ShadeWho who; u64 pens; u32 glow_most, glow; } k[] = {
        { { 0, 0, 0, 495 }, 0x6DECC597BEEDF2EEull, 0, 0 },              /* Snivy, both sides */
        { { 0, 1, 0, 495 }, 0xBF42B0153F77A849ull, 0, 0 },
        { { 0, 0, 0, 607 }, 0, 143, 0x57BBF995u },                             /* Litwick: a flame */
        { { 0, 1, 0, 607 }, 0, 128, 0xCD11AF30u },
        { { 1, 0, 0, 4 }, 0x4DBB88ED2E8C3065ull, 0, 0 },                /* a trainer */
    };
    const ShadeWho old = { 0, 0, 0, 25 };
    const int stop = 1;
    ShadeFiles f;
    u8 *rec = NULL;
    u32 n = 0, i, j;
    int d;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        u64 h = START, g = 0;

        BW_REQUIRE("the sprite's files", read_files(&k[i].who, &f) == 0);
        BW_CHECK_EQ("they are those of the recipe", shade_fits(&k[i].who, &f), SHADE_FITS);
        if (k[i].glow_most != 0u) {
            BW_REQUIRE("the flame's record is made", shade_make_flame(&k[i].who, &f, NULL, &rec, &n) == 0);
            BW_CHECK_EQ("... good for all lights", shade_current(rec, n, shade_files_sum(&f)), 1);
        } else {
            BW_REQUIRE("the sheet is made", shade_make(&k[i].who, &f, -1, NULL, &rec, &n) == 0);
        }
        for (d = 0; d < SHADE_DIRS; d++) {
            BW_REQUIRE("a direction opens", shade_open(rec, n, d, &g_s) == 0);
            for (j = 0; j < SHADE_TEXELS; j++) {
                const ShadePen *p = &g_s.pen[g_s.at[j]];

                h = (h ^ (u32)(p->lit | p->dark << 4 | p->how << 8 | p->light << 12)) * PRIME;
            }
        }
        for (j = 0; j < SHADE_TEXELS && k[i].glow_most != 0u; j++) {
            g = (g ^ g_s.glow[j]) * PRIME;
        }
        if (k[i].glow_most == 0u && h != k[i].pens) {
            printf("  sheet %u: %08x%08x\n", i, (u32)(h >> 32), (u32)h);
        }
        if (k[i].glow_most != 0u && (u32)g != k[i].glow) {
            printf("  sheet %u: flame %u, %08x\n", i, g_s.glow_most, (u32)g);
        }
        BW_CHECK_EQ("the approved light and shade", k[i].glow_most != 0u || h == k[i].pens, 1);
        BW_CHECK_EQ("the approved flame", g_s.glow_most == k[i].glow_most && (k[i].glow_most == 0u || (u32)g == k[i].glow), 1);
        free(rec);
        rec = NULL;
        if (i == 0) {
            f.f[SHADE_SHEET].p[f.f[SHADE_SHEET].n / 2u] ^= 1u;
            BW_CHECK_EQ("a changed picture gets the plain rule", shade_fits(&k[i].who, &f), SHADE_FITS_COLOURS);
            f.f[SHADE_PALETTE].p[f.f[SHADE_PALETTE].n - 1u] ^= 1u;
            BW_CHECK_EQ("in other colours it is refused", shade_make(&k[i].who, &f, -1, NULL, &rec, &n), SHADE_CHANGED);
            f.f[SHADE_PALETTE].p[f.f[SHADE_PALETTE].n - 1u] ^= 1u;
            f.f[SHADE_SHEET].p[f.f[SHADE_SHEET].n / 2u] ^= 1u;
            f.f[SHADE_PALETTE].p[f.f[SHADE_PALETTE].n - 1u] ^= 1u;
            BW_CHECK_EQ("other colours are not", shade_fits(&k[i].who, &f), SHADE_FITS);
            BW_CHECK_EQ("it can be stopped", shade_make(&k[i].who, &f, -1, &stop, &rec, &n), SHADE_STOPPED);
            BW_CHECK_EQ("no recipe, no shading", shade_make(&old, &f, -1, NULL, &rec, &n), SHADE_NO_RECIPE);
        }
        if (k[i].who.kind == 0) {
            ShadeMoves *m = NULL;

            BW_CHECK_EQ("the shade stays with a Pokemon in every pose", shade_moves(&k[i].who, &f, 34, NULL, &m) == SHADE_NO_MOVES && m == NULL, 1);
        } else if (game_poses(&k[i].who, &f, 1, START) != 0) {
            return 1;
        }
        files_free(&f);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (getenv("SUMS") != NULL && argc > 1) {
        return sums(argv[1], argc > 2 ? argv[2] : NULL);
    }
    directions();
    if (record() != 0) {
        return 1;
    }
    mosaic();
    reader();
    flame();
    poses();
    if (argc > 1) {
        BW_TEST_SETUP(argc, argv);
        shade_sun_source(sun_bytes);
        u32 sides;
        u64 sum;

        if (game_sheets() != 0 || game_suns(&sides, &sum) != 0) {
            return 1;
        }
        if (sides != 436u || sum != 0x91836558390DE3F7ull) {
            printf("  suns: %u sides, %08x%08x\n", sides, (u32)(sum >> 32), (u32)sum);
        }
        BW_CHECK_EQ("the same light on every machine", sides == 436u && sum == 0x91836558390DE3F7ull, 1);
    }
    BW_REPORT("test_shade");
}
