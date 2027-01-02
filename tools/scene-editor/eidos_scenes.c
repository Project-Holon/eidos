/*
 * tools/scene-editor/eidos_scenes.c -- the scene editor: where the characters of the story's scenes walk to.
 *
 * The DS shows 4:3.  A wide screen shows more to the left and the right, so it shows what a scene hid there: a
 * character that walks off the DS screen and is removed, one that is placed just off it and walks in, one that is
 * moved from one place to another.  tools/scene_walks.py lists the game's scenes (scenes.tsv); here a character can
 * be given another walk, come in from off screen, or go on until no screen shows it.
 *
 *   left     the scenes
 *   centre   the place through the field's own camera, with the frame of each screen over it (or one screen alone);
 *            under it every screen as it would show the scene, and the timeline
 *   right    the scene's versions (the tile it starts from, the story's choices), what each character does in it, and
 *            the change of the one selected; a trigger's copy starts the scene earlier on the player's way
 *
 * No game runs.  Every change is written at once to scene_walks.tsv.
 *
 *     eidos_scenes [--data-root PATH] [--scenes FILE] [--walks FILE] [--scene N]
 *                  [--shot PATH [--at FRAME] [--screen N] [--size WxH]] [--script FILE]
 */

#define SDL_MAIN_HANDLED    /* main() is ours */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdarg.h>

#include "bmap.h"
#include "bmap_npc.h"
#include "bmap_place.h"
#include "hw3d.h"
#include "kit.h"
#include "plat_gl.h"
#include "port.h"
#include "scene_data.h"
#include "settings.h"
#include "setup.h"
#include "wizard.h"

#define C_BG      0x15171Cu
#define C_PANEL   0x1D2027u
#define C_PANEL2  0x252932u
#define C_LINE    0x323743u
#define C_TEXT    0xE6E8ECu
#define C_MUTED   0x9AA1AEu
#define C_ACCENT  0x4A94FFu
#define C_GOOD    0x63DE31u
#define C_WARN    0xFFBD29u
#define C_BAD     0xFF5231u
#define C_TRIG    0xFF4FD8u
#define C_COPY    0x4FE0FFu
#define FONT      UI_FONT_SMALL
#define VIEWS     6

/* the text's size and the layout's, by the window's: small, normal, big */
static int g_fk = 2, g_u = 4;
#define U(n) ((n) * g_u / 4)

typedef struct View3d {
    int x, y, w, h;
    unsigned tex;
    float eye[3], at[3], fsin, fcos;
} View3d;

static struct {
    SDL_Window *win;
    EidosGl *gl;
    EidosUiCanvas canvas;
    int W, H, mx, my, down, pressed, released, rpressed, wheel, quit;
    int scene, version, step, scroll, show_scene, first, show_step, filter, t, len, play, newer;
    int screen;                     /* the big picture: -1 all the frames, or one screen alone */
    Uint64 t0;
    int t_from;
    int drag;                       /* the walk's point dragged + 1, 100: the timeline, 102: a trigger's copy */
    int replan;                     /* g_plan was made for something else */
    int pt_step, pt_x, pt_z;        /* the point last touched or added (its step and its tile) */
    int fades;                      /* the scene's fades to black are shown */
    int copy, copy_moved, drag_x, drag_z;   /* the trigger's copy on show */
    float zoom;                     /* the big view: this many times the game's picture */
    BmapScene base, field;
    int have, built;                /* the scene built for (index + 1) */
    float bx, bz;                   /* around here */
    u32 gen;
    float dist, pitch, yaw, fov, lift;
    View3d big;
} A;
static EidosUiCtx C;
static float g_dens = 1.0f;

/* the kit's hooks into the interface layer (engine/ui/core/ is the game's) */
int eidos_ui_hit(EidosUiRect r) { (void)r; return 0; }
void eidos_ui_press(u32 keys, u32 frames) { (void)keys; (void)frames; }
void eidos_ui_hint_press(u32 keys) { (void)keys; }
u32 eidos_ui_data_generation(void) { return 0; }

static const struct { const char *name; float asp; u32 col; } k_view[VIEWS] = {
    { "DS 4:3", 4.0f / 3.0f, 0xFF5231u },
    { "Deck 16:10", 16.0f / 10.0f, 0xFF9F43u },
    { "TV, Switch 16:9", 16.0f / 9.0f, 0xFFE45Cu },
    { "Phone 20:9", 20.0f / 9.0f, 0x63DE31u },
    { "Ultrawide 21:9", 64.0f / 27.0f, 0x4A94FFu },
    { "Super ultrawide 32:9", 32.0f / 9.0f, 0xB36BFFu },
};

static int text(int x, int y, u32 col, const char *fmt, ...)
{
    char buf[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return ui_text(&C, x, y, buf, col, -1, FONT, g_fk);
}

static int text_w(const char *s)
{
    return ui_text_w(s, FONT) * g_fk;
}

/* A text cut to a width. */
static void text_fit(int x, int y, int w, u32 col, const char *s)
{
    char buf[128];
    size_t n;

    snprintf(buf, sizeof buf, "%s", s);
    n = strlen(buf);
    while (n > 0 && text_w(buf) > w) {
        buf[--n] = '\0';
        while (n > 0 && ((unsigned char)buf[n] & 0xC0) == 0x80) {
            buf[--n] = '\0';
        }
    }
    text(x, y, col, "%s", buf);
}

static int hover(int x, int y, int w, int h)
{
    return A.mx >= x && A.my >= y && A.mx < x + w && A.my < y + h;
}

static void outline(int x, int y, int w, int h, u32 col)
{
    ui_fill(&C, x, y, w, 1, col, 255);
    ui_fill(&C, x, y + h - 1, w, 1, col, 255);
    ui_fill(&C, x, y, 1, h, col, 255);
    ui_fill(&C, x + w - 1, y, 1, h, col, 255);
}

static int button(int x, int y, int w, int h, const char *label, int on)
{
    int hv = hover(x, y, w, h);

    ui_fill(&C, x, y, w, h, on ? C_ACCENT : hv ? C_LINE : C_PANEL2, 255);
    outline(x, y, w, h, on ? C_ACCENT : C_LINE);
    text(x + (w - text_w(label)) / 2, y + (h - 10 * g_fk) / 2, on ? 0x0B1220u : C_TEXT, "%s", label);
    return hv && A.pressed;
}

static void label(int x, int y, u32 col, const char *s)
{
    ui_fill(&C, x - U(5), y - U(3), text_w(s) + U(10), 10 * g_fk + U(6), 0x0E1016u, 230);
    text(x, y, col, "%s", s);
}

static void ring(float x, float y, int r, u32 col)
{
    ui_ellipse(&C, (int)x - r, (int)y - r, r * 2 + 1, r * 2 + 1, UI_NONE, col, 255);
    ui_ellipse(&C, (int)x - r + 1, (int)y - r + 1, r * 2 - 1, r * 2 - 1, UI_NONE, col, 255);
}

static void thick(float x0, float y0, float x1, float y1, u32 col)
{
    int i;

    for (i = -1; i <= 1; i++) {
        ui_line(&C, (int)x0 + i, (int)y0, (int)x1 + i, (int)y1, col, 255);
        ui_line(&C, (int)x0, (int)y0 + i, (int)x1, (int)y1 + i, col, 255);
    }
}

/* ---- the pictures -------------------------------------------------- */

typedef struct Pic { int code, cell, w, h; u8 *rgba; float wh; unsigned tex; } Pic;
static Pic g_pic[2048];
static int g_npic;

/* A cell of a character's sheet; a negative one, -1 - dir: the standing picture that way. */
static const Pic *cell_picture(int code, int cell)
{
    int i, rc;
    Pic *p;
    float ww = 0.0f;
    unsigned char *px = NULL;

    for (i = 0; i < g_npic; i++) {
        if (g_pic[i].code == code && g_pic[i].cell == cell) {
            return g_pic[i].rgba != NULL ? &g_pic[i] : NULL;
        }
    }
    if (g_npic >= (int)(sizeof g_pic / sizeof g_pic[0])) {
        return NULL;
    }
    p = &g_pic[g_npic++];
    p->code = code;
    p->cell = cell;
    rc = cell < 0 ? bmap_npc_picture((unsigned)code, -1 - cell, &px, &p->w, &p->h, &ww, &p->wh)
                  : bmap_npc_cell((unsigned)code, (unsigned)cell, &px, &p->w, &p->h, &ww, &p->wh);
    if (rc == 0 && px != NULL) {
        p->rgba = px;
        p->tex = eidos_gl_view_upload(A.gl, 0, px, p->w, p->h, 0);
    }
    return p->rgba != NULL ? p : NULL;
}

static const Pic *picture(int code, int dir)
{
    const Pic *p = cell_picture(code, -1 - (dir & 3));

    return p != NULL || code == 10 ? p : cell_picture(10, -1 - (dir & 3));
}

static int anim_id(int code)
{
    static int known[0x2100];       /* 0 not asked, else the id + 2 */

    if (code < 0 || code >= (int)(sizeof known / sizeof known[0])) {
        return -1;
    }
    if (known[code] == 0) {
        known[code] = bmap_npc_anim((unsigned)code) + 2;
    }
    return known[code] - 2;
}

/* A character as it is drawn now: the cell its walk shows. */
static const Pic *posed(const Stand *w)
{
    const int cell = cell_of(anim_id(w->code), w);
    const Pic *p = cell >= 0 ? cell_picture(w->code, cell) : NULL;

    return p != NULL ? p : picture(w->code, w->dir);
}

/* ---- the place ----------------------------------------------------- */

static Scene *cur(void) { return &g_s[A.scene]; }

static u8 *member0(const char *name, long *n)
{
    BwArcFile f;
    u8 *b = NULL;

    *n = 0;
    if (bw_arc_open(&f, name) == 0) {
        long size = bw_arc_member_size(&f, 0);

        b = size > 0 ? (u8 *)malloc((size_t)size) : NULL;
        if (b != NULL && bw_arc_read_member(&f, 0, b, (u32)size) == size) {
            *n = size;
        }
        bw_arc_close(&f);
    }
    return b;
}

/* The zone's field camera, as the spot editor reads it (field_camera.c). */
static void field_camera(unsigned zone)
{
    static u8 *zh, *cams;
    static long nzh, ncams;

    A.dist = 237.0f;
    A.pitch = 53.2f;
    A.yaw = 0.0f;
    A.fov = 20.0f;
    A.lift = 4.0f;
    if (zh == NULL) {
        zh = member0("a/0/1/2", &nzh);
        cams = member0("a/0/6/0", &ncams);
    }
    if ((long)(zone * 48u + 0x1Eu) <= nzh) {
        unsigned h = (unsigned)zh[zone * 48u + 0x1C] | ((unsigned)zh[zone * 48u + 0x1D] << 8);
        unsigned id = (h >> 9) & 0x7Fu;
        int32_t v[11];

        if ((long)(id * 0x2Cu + 0x2Cu) <= ncams) {
            const u8 *c = cams + id * 0x2Cu;

            memcpy(v, c, sizeof v);
            A.dist = (float)v[0];
            A.pitch = (float)(v[1] & 0xFFFF) * 360.0f / 65536.0f;
            A.yaw = (float)(v[2] & 0xFFFF) * 360.0f / 65536.0f;
            A.fov = (float)((unsigned)c[0x12] | ((unsigned)c[0x13] << 8)) * 360.0f / 65536.0f;
            A.lift = v[7] != 0 ? (float)v[9] / 4096.0f : 4.0f;
        }
    }
}

#define PLACES 3
typedef struct Place { int have; BmapScene base, field; float bx, bz; u32 gen; } Place;
static Place g_place[PLACES];
static int g_place_at;
static u32 g_gens;

static void build(float px, float pz)
{
    BmapPlaceSpec fs;

    /* (the map reaches two screens each way from where it was built; the areas before it stay, so going back and forth
     * on the timeline builds nothing) */
    if (A.have && A.built == A.scene + 1 && fabsf(px - A.bx) < 320.0f && fabsf(pz - A.bz) < 320.0f) {
        return;
    }
    if (A.built != A.scene + 1) {
        int k;

        for (k = 0; k < PLACES; k++) {
            if (g_place[k].have) {
                bmap_free(&g_place[k].field);
                bmap_free(&g_place[k].base);
                g_place[k].have = 0;
            }
        }
        if (A.have) {
            bmap_free(&A.field);
            bmap_free(&A.base);
            A.have = 0;
        }
    } else {
        Place now;
        int k;

        memset(&now, 0, sizeof now);
        now.have = A.have;
        now.base = A.base;
        now.field = A.field;
        now.bx = A.bx;
        now.bz = A.bz;
        now.gen = A.gen;
        for (k = 0; k < PLACES; k++) {
            if (g_place[k].have && fabsf(px - g_place[k].bx) < 320.0f && fabsf(pz - g_place[k].bz) < 320.0f) {
                const Place back = g_place[k];

                g_place[k] = now;
                A.have = back.have;
                A.base = back.base;
                A.field = back.field;
                A.bx = back.bx;
                A.bz = back.bz;
                A.gen = back.gen;
                return;
            }
        }
        if (now.have) {
            Place *old = &g_place[g_place_at++ % PLACES];

            if (old->have) {
                bmap_free(&old->field);
                bmap_free(&old->base);
            }
            *old = now;
            A.have = 0;
        }
    }
    if (A.built != A.scene + 1) {
        const Version *v = &cur()->ver[A.version];
        float x0 = px, x1 = px, z0 = pz, z1 = pz;
        int i;

        for (i = 0; i < v->nact; i++) {     /* the player's way and the camera's: their middle */
            const Act *a = &cur()->act[v->act0 + i];
            float x = (float)a->px * 16.0f + 8.0f, z = (float)a->pz * 16.0f + 8.0f;

            if (a->kind == 'C' && a->mode == 'm') {
                x = a->cam[3];
                z = a->cam[5];
            }
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
            z0 = z < z0 ? z : z0;
            z1 = z > z1 ? z : z1;
        }
        if (x1 - x0 < 640.0f && z1 - z0 < 640.0f) {
            px = (x0 + x1) * 0.5f;
            pz = (z0 + z1) * 0.5f;
        }
    }
    A.built = A.scene + 1;
    A.bx = px;
    A.bz = pz;
    field_camera((unsigned)cur()->zone);
    if (bmap_build(&A.base, (unsigned)cur()->zone, px, pz, 0, 13, 0) != 0) {
        return;
    }
    if (bmap_copy(&A.field, &A.base) != 0) {
        bmap_free(&A.base);
        return;
    }
    memset(&fs, 0, sizeof fs);
    fs.px = px;
    fs.pz = pz;
    fs.reach = -1;
    fs.field = 1;
    bmap_place_spec(&A.field, &fs);
    A.have = 1;
    A.gen = ++g_gens;
    A.replan = 1;
}

static float ground(float x, float z)
{
    return A.have ? bmap_ground_y(&A.base, x, z) : 0.0f;
}

#define OWN_Z 7.0f
static void map_to_battle(float mx, float my, float mz, float out[3])
{
    const BmapScene *s = &A.field;
    float ca = cosf(s->place_a), sa = sinf(s->place_a), k = s->place_k;
    float ux = mx - s->place_x, uz = mz - s->place_z;
    float gy = s->foe_dy != 0.0f || s->place_k == 0.0f ? s->place_g[0] : 0.5f * (s->place_g[0] + s->place_g[1]);

    out[0] = k * (ca * ux - sa * uz);
    out[2] = k * (sa * ux + ca * uz) + OWN_Z;
    out[1] = 0.4f + k * (my - gy);
}

static int project(const View3d *v, const float p[3], float *sx, float *sy, float *unit)
{
    float f[3], rt[3], u[3], d[3], len, z;
    int i;

    for (i = 0; i < 3; i++) {
        f[i] = v->at[i] - v->eye[i];
        d[i] = p[i] - v->eye[i];
    }
    len = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (i = 0; i < 3; i++) {
        f[i] /= len;
    }
    rt[0] = -f[2];
    rt[1] = 0.0f;
    rt[2] = f[0];
    len = sqrtf(rt[0] * rt[0] + rt[2] * rt[2]);
    rt[0] /= len;
    rt[2] /= len;
    u[0] = rt[1] * f[2] - rt[2] * f[1];
    u[1] = rt[2] * f[0] - rt[0] * f[2];
    u[2] = rt[0] * f[1] - rt[1] * f[0];
    z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    if (z < 0.5f) {
        return 0;
    }
    *unit = (float)v->h * 0.5f / (z * v->fsin / v->fcos);
    *sx = (float)v->x + (float)v->w * 0.5f + (d[0] * rt[0] + d[1] * rt[1] + d[2] * rt[2]) * *unit;
    *sy = (float)v->y + (float)v->h * 0.5f - (d[0] * u[0] + d[1] * u[1] + d[2] * u[2]) * *unit;
    return 1;
}

/* The height people stand at on a tile: the game's own for it (its collision tile's plane), the drawn ground where it
 * has none; kept while the map stays, a frame asks for hundreds. */
static float whole_tile_ground(int x, int z)
{
    static struct { u32 gen; int x, z; float y; } kept[8192];
    const unsigned at = ((unsigned)x * 73u + (unsigned)z * 8191u) & 8191u;
    const float mx = (float)x * 16.0f + 8.0f, mz = (float)z * 16.0f + 8.0f;

    if (!A.have) {
        return 0.0f;
    }
    if (kept[at].gen != A.gen || kept[at].x != x || kept[at].z != z) {
        kept[at].gen = A.gen;
        kept[at].x = x;
        kept[at].z = z;
        if (!bmap_tile_height(&A.base, mx, mz, &kept[at].y)) {
            kept[at].y = ground(mx, mz);
        }
    }
    return kept[at].y;
}

/* Between two tiles (somebody walking), between their heights. */
static float tile_ground(float tx, float tz)
{
    const int x = (int)floorf(tx), z = (int)floorf(tz);
    const float fx = tx - (float)x, fz = tz - (float)z;
    float a = whole_tile_ground(x, z);

    if (fx > 0.0f) {
        a += (whole_tile_ground(x + 1, z) - a) * fx;
    } else if (fz > 0.0f) {
        a += (whole_tile_ground(x, z + 1) - a) * fz;
    }
    return a;
}

static int tile_px(const View3d *v, float tx, float tz, float *sx, float *sy)
{
    float p[3], unit, x = tx * 16.0f + 8.0f, z = tz * 16.0f + 8.0f;

    map_to_battle(x, tile_ground(tx, tz), z, p);
    return project(v, p, sx, sy, &unit);
}

/* The tile under a window point: the one whose middle shows nearest. */
static int px_tile(const View3d *v, int mx, int my, int ox, int oz, int *tx, int *tz)
{
    float best = 1e9f, sx, sy;
    int x, z;

    for (z = oz - 24; z <= oz + 24; z++) {
        for (x = ox - 40; x <= ox + 40; x++) {
            if (tile_px(v, (float)x, (float)z, &sx, &sy)) {
                float d = (sx - (float)mx) * (sx - (float)mx) + (sy - (float)my) * (sy - (float)my);

                if (d < best) {
                    best = d;
                    *tx = x;
                    *tz = z;
                }
            }
        }
    }
    return best < 1e8f;
}

/* ---- the draws ----------------------------------------------------- */

typedef struct GpuOp { unsigned tex; int mode, x, y, w, h, flip, clip[4]; } GpuOp;
static GpuOp g_ops[4096];
static int g_nops;

static void gpu_op(unsigned tex, int mode, int x, int y, int w, int h, int flip, const View3d *c)
{
    GpuOp *o;

    if (tex == 0 || g_nops >= 4096) {
        return;
    }
    o = &g_ops[g_nops++];
    o->tex = tex;
    o->mode = mode;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
    o->flip = flip;
    o->clip[0] = c->x;
    o->clip[1] = c->y;
    o->clip[2] = c->w;
    o->clip[3] = c->h;
}

static void gpu_hole(const View3d *v)
{
    int y, x0 = v->x < 0 ? 0 : v->x, x1 = v->x + v->w > A.canvas.w ? A.canvas.w : v->x + v->w;

    for (y = v->y < 0 ? 0 : v->y; y < v->y + v->h && y < A.canvas.h && x1 > x0; y++) {
        memset(A.canvas.rgba + ((size_t)y * (size_t)A.canvas.w + (size_t)x0) * 4u, 0, (size_t)(x1 - x0) * 4u);
    }
}

static void gpu_flush(const char *shot)
{
    static unsigned tex;
    static int tw, th;
    int i;

    eidos_gl_view_begin(A.gl, A.W, A.H, C_BG);
    for (i = 0; i < g_nops; i++) {
        const GpuOp *o = &g_ops[i];

        eidos_gl_view_draw(A.gl, o->tex, o->mode, o->x, o->y, o->w, o->h, o->flip, o->clip);
    }
    g_nops = 0;
    tex = eidos_gl_view_upload(A.gl, tex, A.canvas.rgba, A.canvas.w, A.canvas.h, tw == A.canvas.w && th == A.canvas.h);
    tw = A.canvas.w;
    th = A.canvas.h;
    eidos_gl_view_draw(A.gl, tex, 2, 0, 0, A.W, A.H, 0, NULL);
    if (shot != NULL) {
        u8 *px = (u8 *)malloc((size_t)A.W * (size_t)A.H * 4u);
        SDL_Surface *sf = px != NULL && eidos_gl_view_read(A.gl, px) == 0
                          ? SDL_CreateSurfaceFrom(A.W, A.H, SDL_PIXELFORMAT_RGBA32, px, A.W * 4) : NULL;

        if (sf != NULL) {
            SDL_SaveBMP(sf, shot);
            SDL_DestroySurface(sf);
        }
        free(px);
    }
    eidos_gl_view_end(A.gl);
}

/* The characters through a view, the farthest first. */
static void draw_people(const View3d *v, const Stand *st, int n)
{
    int order[160], i, j;

    for (i = 0; i < n && i < 160; i++) {
        order[i] = i;
    }
    n = i;
    for (i = 1; i < n; i++) {
        for (j = i; j > 0 && st[order[j]].z < st[order[j - 1]].z; j--) {
            int o = order[j];

            order[j] = order[j - 1];
            order[j - 1] = o;
        }
    }
    for (i = 0; i < n; i++) {
        const Stand *w = &st[order[i]];
        const Pic *pc = w->on ? posed(w) : NULL;
        float x = w->x * 16.0f + 8.0f, z = w->z * 16.0f + 8.0f, p[3], sx, sy, unit, k;

        if (pc == NULL) {
            continue;
        }
        map_to_battle(x, (w->air ? whole_tile_ground(w->gx, w->gz) : tile_ground(w->x, w->z)) + w->up, z, p);
        if (!project(v, p, &sx, &sy, &unit)) {
            continue;
        }
        k = pc->wh * A.field.place_k / (float)pc->h * unit;
        gpu_op(pc->tex, 1, (int)(sx - (float)pc->w * 0.5f * k), (int)(sy - (float)pc->h * k), (int)((float)pc->w * k),
               (int)((float)pc->h * k), 0, v);
        if (w->mark && sx > (float)v->x && sx < (float)(v->x + v->w) && sy - (float)pc->h * k > (float)v->y) {
            ui_fill(&C, (int)sx - U(9), (int)(sy - (float)pc->h * k) - U(20), U(18), U(20), 0xFFFFFFu, 255);
            ui_text(&C, (int)sx - U(2), (int)(sy - (float)pc->h * k) - U(18), "!", C_BAD, -1, FONT, g_fk);
        }
    }
}

/* pitch, yaw (radians), distance, the point looked at (map units; its height is over the ground under it) */
typedef struct Cam { float v[6]; } Cam;

static void cam_player(Cam *c, float tx, float tz)
{
    c->v[0] = A.pitch * 3.14159265f / 180.0f;
    c->v[1] = A.yaw * 3.14159265f / 180.0f;
    c->v[2] = A.dist;
    c->v[3] = tx * 16.0f + 8.0f;
    c->v[4] = 0.0f;
    c->v[5] = tz * 16.0f + 8.0f;
}

static void camera_view(View3d *v, const Cam *c, float zoom)
{
    const float x = c->v[3], z = c->v[5], y = tile_ground((x - 8.0f) / 16.0f, (z - 8.0f) / 16.0f) + c->v[4] + A.lift, p = c->v[0], yw = c->v[1], d = c->v[2];
    const float tn = tanf(A.fov * 3.14159265f / 180.0f) * zoom;

    map_to_battle(x, y, z, v->at);
    map_to_battle(x + d * cosf(p) * sinf(yw), y + d * sinf(p), z + d * cosf(p) * cosf(yw), v->eye);
    v->fsin = tn / sqrtf(1.0f + tn * tn);
    v->fcos = 1.0f / sqrtf(1.0f + tn * tn);
}

static void render(View3d *v)
{
    static G3dSnapshot snap;

    memset(&snap, 0, sizeof snap);
    snap.clear_depth = 0x7FFF;          /* the far plane, as the game clears */
    snap.backdrop.valid = 1;
    memcpy(snap.backdrop.eye, v->eye, sizeof v->eye);
    memcpy(snap.backdrop.target, v->at, sizeof v->at);
    snap.backdrop.up[1] = 1.0f;
    snap.backdrop.fovy_sin = v->fsin;
    snap.backdrop.fovy_cos = v->fcos;
    snap.backdrop.aspect = (float)v->w / (float)v->h;
    snap.backdrop.znear = 1.0f;
    snap.backdrop.zfar = 512.0f;
    snap.backdrop.scene = &A.field;
    snap.backdrop.scene_gen = A.gen;
    memcpy(snap.backdrop.sky, A.field.clear, 3);
    if (eidos_gl_render3d(A.gl, &snap, v->w, v->h) == 0) {
        v->tex = eidos_gl_view_keep3d(A.gl, v->tex, v->w, v->h);
    }
}

/* ---- the scene on show --------------------------------------------- */

static Version *ver(void)
{
    Scene *s = cur();

    A.version = A.version >= s->nver ? s->nver - 1 : A.version < 0 ? 0 : A.version;
    return &s->ver[A.version];
}

static Act *act_sel(void)
{
    const Version *v = ver();

    return A.step >= 0 && A.step < v->nact ? &cur()->act[v->act0 + A.step] : NULL;
}

/* Is this act one to list: a walk somewhere, or somebody added, removed or moved? */
static int worth(const Act *a)
{
    int k;

    if (a->kind == 'C') {
        return 0;
    }
    if (a->kind != 'W') {
        return a->kind != 'J' || a->p[0].x != a->p[a->n - 1].x || a->p[0].z != a->p[a->n - 1].z;
    }
    for (k = 1; k < a->n; k++) {
        if (a->p[k].x != a->p[0].x || a->p[k].z != a->p[0].z || a->p[k].hide) {
            return 1;
        }
    }
    return 0;
}

/* Is an act changed: itself, or as the arrival of a joined pair? */
static int act_done(Scene *s, const Act *a)
{
    int i;

    if (edit_of(s, a) != NULL) {
        return 1;
    }
    for (i = 0; a->kind == 'N' && i < s->nedit; i++) {
        const Edit *e = &s->edit[i];

        if ((e->kind == 'j' || e->kind == 'J') && e->npts > 1 && e->obj != a->obj && e->pts[e->npts - 1][0] == a->p[0].x
            && e->pts[e->npts - 1][1] == a->p[0].z) {
            return 1;
        }
    }
    return 0;
}

static int scene_state(Scene *s)        /* 0 nothing to fix, 1 to fix, 2 some changed, 3 all that is marked changed */
{
    int i, marked = 0, done = 0;

    for (i = 0; i < s->nact; i++) {
        if (s->act[i].view[0] != '\0') {
            marked++;
            done += act_done(s, &s->act[i]);
        }
    }
    if (marked > 0 && done == marked) {
        return 3;
    }
    return s->nedit > 0 || s->ncopy > 0 ? 2 : marked > 0 ? 1 : 0;
}

/* ---- ways over the map ---------------------------------------------- */

/* The corners of a walk over open tiles from (x, z) to (tx, tz), or with `off` to the first tile that no screen up to
 * 32:9 shows from the camera `cam` and that no other walk of the scene begins or ends on; few turns.  0: none. */
#define WAY 48
#define OFF_W 3700                  /* the widest screen and a little (to a height of 1000) */

static const Act *g_taking;         /* the act a way is being found for */

/* Does another walk in, or another place to stand, of this scene use the tile? */
static int tile_taken(int x, int z)
{
    const Scene *s = cur();
    int i;

    for (i = 0; i < s->nedit; i++) {
        const Edit *e = &s->edit[i];

        if (e->npts > 0 && walks_in(e->kind) && e->pts[0][0] == x && e->pts[0][1] == z
            && (g_taking == NULL || e->obj != g_taking->obj)) {
            return 1;
        }
    }
    return 0;
}

/* Does somebody stand on a tile whom the scene never moves? */
static int tile_occupied(int x, int z)
{
    const Scene *s = cur();
    int i, k;

    for (i = 0; i < ver()->nwho; i++) {
        const Who *w = &s->who[ver()->who0 + i];

        if (w->x == x && w->z == z) {
            for (k = 0; k < ver()->nact && (s->act[ver()->act0 + k].kind == 'C' || s->act[ver()->act0 + k].obj != w->obj); k++) {
            }
            if (k == ver()->nact) {
                return 1;
            }
        }
    }
    return 0;
}

/* Can one who began on tile x, z stand on tile tx, tz?  (one that stands in water in the game walks through it) */
static int goes(int x, int z, int tx, int tz)
{
    const int at = bmap_tile(&A.base, (float)tx * 16.0f + 8.0f, (float)tz * 16.0f + 8.0f);

    return !tile_occupied(tx, tz)
        && (at == BMAP_TILE_OPEN || (at == BMAP_TILE_WATER && bmap_tile(&A.base, (float)x * 16.0f + 8.0f, (float)z * 16.0f + 8.0f) == at));
}

/* A way off screen: the side it has to leave by (-1, 0, 1 each; 0, 0 any) and how wide the screen is. */
static int g_side_x, g_side_z, g_off_w = OFF_W;

static int way(int x, int z, int tx, int tz, int off, const Cam *cam, int out[][2])
{
    static short cost[2 * WAY + 1][2 * WAY + 1][4];
    static signed char from[2 * WAY + 1][2 * WAY + 1][4];
    static int q[(2 * WAY + 1) * (2 * WAY + 1) * 8][3];
    static const int sx[4] = { 0, 0, -1, 1 }, sz[4] = { -1, 1, 0, 0 };
    static int heads[400], next_at[(2 * WAY + 1) * (2 * WAY + 1) * 8];
    View3d v;
    int i, j, k, c, nq = 0, gx = -1, gz = -1, gd = -1, n = 0, path[300][2], np = 0;

    memset(cost, 0x7F, sizeof cost);
    for (i = 0; i < 400; i++) {
        heads[i] = -1;
    }
    memset(&v, 0, sizeof v);
    v.w = g_off_w;
    v.h = 1000;
    if (cam != NULL) {
        camera_view(&v, cam, 1.0f);
    }
    for (k = 0; k < 4; k++) {
        cost[WAY][WAY][k] = 0;
        from[WAY][WAY][k] = -1;
        q[nq][0] = WAY;
        q[nq][1] = WAY;
        q[nq][2] = k;
        next_at[nq] = heads[0];
        heads[0] = nq++;
    }
    for (c = 0; c < 400 && gd < 0; c++) {
        while (heads[c] >= 0 && gd < 0) {
            int h = heads[c], d = q[h][2], wx, wz;
            float lx, ly, hx, hy, p[3], unit;

            heads[c] = next_at[h];
            i = q[h][0];
            j = q[h][1];
            if (cost[i][j][d] != c) {
                continue;
            }
            wx = x + i - WAY;
            wz = z + j - WAY;
            if (off && (i != WAY || j != WAY)) {
                const float mx = (float)wx * 16.0f + 8.0f, mz = (float)wz * 16.0f + 8.0f, g = whole_tile_ground(wx, wz);

                map_to_battle(mx, g, mz, p);
                lx = ly = hx = hy = -9999.0f;
                (void)project(&v, p, &lx, &ly, &unit);
                map_to_battle(mx, g + 32.0f, mz, p);
                (void)project(&v, p, &hx, &hy, &unit);
                unit = unit * 12.0f * A.field.place_k;
                if (lx + unit < 0.0f || lx - unit > (float)g_off_w || ly < 0.0f || hy > 1000.0f) {
                    const int along = (wx - x) * g_side_x + (wz - z) * g_side_z;
                    const int across = abs(wx - x) * (g_side_z != 0) + abs(wz - z) * (g_side_x != 0);

                    if (!tile_taken(wx, wz) && ((g_side_x == 0 && g_side_z == 0) || along >= across)) {
                        gx = i;
                        gz = j;
                        gd = d;
                        break;
                    }
                }
            } else if (!off && wx == tx && wz == tz) {
                gx = i;
                gz = j;
                gd = d;
                break;
            }
            for (k = 0; k < 4; k++) {
                int ni = i + sx[k], nj = j + sz[k], nc = c + 2 + (k != d ? 3 : 0);

                if (ni < 0 || nj < 0 || ni > 2 * WAY || nj > 2 * WAY || nc >= 400 || nc >= cost[ni][nj][k]
                    || (!goes(x, z, x + ni - WAY, z + nj - WAY)
                        && (off || x + ni - WAY != tx || z + nj - WAY != tz))     /* (a door's own tile may be a closed one) */
                    || nq >= (int)(sizeof next_at / sizeof next_at[0])) {
                    continue;
                }
                cost[ni][nj][k] = (short)nc;
                from[ni][nj][k] = (signed char)d;
                q[nq][0] = ni;
                q[nq][1] = nj;
                q[nq][2] = k;
                next_at[nq] = heads[nc];
                heads[nc] = nq++;
            }
        }
    }
    while (gd >= 0 && np < 300) {
        int d = gd;

        path[np][0] = x + gx - WAY;
        path[np++][1] = z + gz - WAY;
        if (gx == WAY && gz == WAY) {
            break;
        }
        gd = from[gx][gz][d];
        gx -= sx[d];
        gz -= sz[d];
    }
    if (np < 2) {
        return 0;
    }
    for (i = np - 1; i >= 0; i--) {     /* the corners only */
        if (i > 0 && i < np - 1 && path[i + 1][0] - path[i][0] == path[i][0] - path[i - 1][0]
            && path[i + 1][1] - path[i][1] == path[i][1] - path[i - 1][1]) {
            continue;
        }
        if (n == WALK_MAX) {
            return 0;
        }
        out[n][0] = path[i][0];
        out[n++][1] = path[i][1];
    }
    return n;
}

/* The way off screen of an act's walk: on the side it comes from (in) or is heading to (out), past every screen, else
 * past 21:9; else any side. */
static int way_off(const Act *a, int in, int x, int z, const Cam *cam, int out[][2])
{
    const Scene *s = cur();
    int i, n = 0, dx = 0, dz = 0;

    for (i = 0; i < ver()->nact; i++) {
        if (&s->act[ver()->act0 + i] == a) {
            const int w = a->kind == 'W' ? i : walk_beside(s, ver(), i, in ? 1 : -1);
            const Act *b = w >= 0 ? &s->act[ver()->act0 + w] : NULL;
            int k;

            for (k = 1; b != NULL && k < b->n; k++) {
                const int ex = b->p[k].x - b->p[k - 1].x, ez = b->p[k].z - b->p[k - 1].z;

                if ((ex != 0 || ez != 0) && (!in || (dx == 0 && dz == 0))) {     /* in: its first step, out: its last */
                    dx = ex != 0 ? (ex > 0 ? 1 : -1) : 0;
                    dz = ex != 0 ? 0 : ez > 0 ? 1 : -1;
                }
            }
        }
    }
    g_side_x = in ? -dx : dx;
    g_side_z = in ? -dz : dz;
    if (g_side_x != 0 || g_side_z != 0) {
        n = way(x, z, 0, 0, 1, cam, out);
        if (n == 0) {
            g_off_w = 2400;
            n = way(x, z, 0, 0, 1, cam, out);
            g_off_w = OFF_W;
        }
    }
    g_side_x = g_side_z = 0;
    return n > 0 ? n : way(x, z, 0, 0, 1, cam, out);
}

static int same_way(int tx, int tz, int x, int z, int out[][2])
{
    return way(x, z, tx, tz, 0, NULL, out);
}

/* ---- playing --------------------------------------------------------- */

static Plan g_plan;             /* the big picture's: one screen's, or every walk whole */
static Plan g_small[VIEWS];     /* each screen's own */
#define g_at g_plan.at
static int g_lead[WALK_MAX][2], g_nlead;

static int pre_roll(void)
{
    return PRE_ROLL + (g_nlead > 1 ? walk_tiles((const int (*)[2])g_lead, g_nlead) * STEP_FRAMES : 0);
}

static int total_len(void)
{
    return A.len + 60;
}

static void play_from(int t)
{
    A.t = t;
    A.t_from = t;
    A.t0 = SDL_GetTicks();
    A.play = 1;
}

/* A change shows at once, where the timeline stands (it does not play by itself). */
static void replay(void)
{
    A.newer = 1;
    A.len = plan(cur(), ver(), 1, &g_plan);
    A.replan = 1;
}

/* ---- undo ----------------------------------------------------------- */

typedef struct Snap {               /* a scene's changes */
    int scene;
    Edit *edit;
    int nedit;
    Copy copy[8];
    int ncopy;
} Snap;
#define UNDO_MAX 200
static Snap g_undo[UNDO_MAX], g_redo[UNDO_MAX];
static int g_nundo, g_nredo;
static Snap g_last;                 /* the scene on show as it was last saved */
static int g_batch;                 /* 1 the next change begins a group, 2 in it: one undo takes the whole group back */

static void snap_take(Snap *o, int scene)
{
    const Scene *q = &g_s[scene];

    o->scene = scene;
    o->edit = (Edit *)malloc((size_t)(q->nedit + 1) * sizeof *o->edit);
    if (o->edit != NULL) {
        memcpy(o->edit, q->edit, (size_t)q->nedit * sizeof *o->edit);
    }
    o->nedit = o->edit != NULL ? q->nedit : 0;
    memcpy(o->copy, q->copy, sizeof o->copy);
    o->ncopy = q->ncopy;
}

static void snap_push(Snap *stack, int *n, Snap v)
{
    if (*n == UNDO_MAX) {
        free(stack[0].edit);
        memmove(&stack[0], &stack[1], (UNDO_MAX - 1) * sizeof stack[0]);
        (*n)--;
    }
    stack[(*n)++] = v;
}

/* The scene on show is what was saved (a scene picked, or the app's own tidying of its walks). */
static void saved_now(void)
{
    free(g_last.edit);
    snap_take(&g_last, A.scene);
}

/* The scene on show is the one changed last: the app opens on it the next time. */
static void changed_last(void)
{
    g_changed[0] = cur()->file;
    g_changed[1] = cur()->sn;
    g_changed[2] = A.version;
    g_changed[3] = A.step;
}

/* A change of the user's: the scene before it can come back. */
static void commit(void)
{
    if (g_last.scene == A.scene && g_batch != 2) {
        snap_push(g_undo, &g_nundo, g_last);
        g_last.edit = NULL;
        while (g_nredo > 0) {
            free(g_redo[--g_nredo].edit);
        }
    }
    g_batch = g_batch != 0 ? 2 : 0;
    changed_last();
    share(A.scene, 0);
    saved_now();
    walks_write();
}

static void select_scene(int i);

static void undo_step(Snap *from, int *nfrom, Snap *to, int *nto)
{
    Snap v;
    Scene *q;

    if (*nfrom == 0) {
        return;
    }
    v = from[--*nfrom];
    if (v.scene != A.scene) {
        select_scene(v.scene);
        A.show_scene = 1;
    }
    snap_push(to, nto, (Snap){ 0 });
    snap_take(&to[*nto - 1], v.scene);
    q = &g_s[v.scene];
    q->nedit = 0;
    while (q->nedit < v.nedit) {
        q->edit = (Edit *)realloc(q->edit, (size_t)(q->nedit + 1) * 2u * sizeof *q->edit);
        if (q->edit == NULL) {
            exit(1);
        }
        q->edit[q->nedit] = v.edit[q->nedit];
        q->nedit++;
    }
    memcpy(q->copy, v.copy, sizeof q->copy);
    q->ncopy = v.ncopy;
    free(v.edit);
    A.copy_moved = 1;
    A.drag = 0;
    changed_last();
    share(A.scene, 0);
    saved_now();
    walks_write();
    replay();
}

static void walks_meet(void);

static void spots_take(void);

static void changed(void)
{
    spots_take();
    walks_meet();
    commit();
    replay();
}

static void select_version(int i)
{
    int k;

    A.version = i;
    A.step = -1;
    A.pt_step = -1;
    A.copy = -1;
    A.play = 0;
    A.first = 0;
    A.show_step = 1;
    for (k = 0; k < ver()->nact && A.step < 0; k++) {
        if (cur()->act[ver()->act0 + k].view[0] != '\0') {
            A.step = k;
        }
    }
    for (k = 0; k < ver()->nact && A.step < 0; k++) {
        if (worth(&cur()->act[ver()->act0 + k])) {
            A.step = k;
        }
    }
    A.len = plan(cur(), ver(), A.newer, &g_plan);
    A.replan = 1;
    A.t = A.step >= 0 ? g_at[A.step] : 0;
}

static void select_scene(int i)
{
    int k, best = 0;

    A.scene = (i % g_ns + g_ns) % g_ns;
    for (k = 0; k < cur()->nver; k++) {     /* the version that hides the most */
        if (cur()->ver[k].hidden > cur()->ver[best].hidden) {
            best = k;
        }
    }
    select_version(best);
    saved_now();
}

static int listed(int i)
{
    const int st = scene_state(&g_s[i]);

    return A.filter == 1 || (A.filter == 0 ? g_s[i].hidden : st >= 2);
}

static void draw_list(int x, int y, int w, int h)
{
    static const char *const tabs[3] = { "To fix", "All", "Changed" };
    int many[3] = { 0, 0, 0 };
    char name[32];
    int i, n = 0, row = U(50), done = 0, all = 0, tw = (w - U(28)) / 3, at = 0;

    ui_fill(&C, x, y, w, h, C_PANEL, 255);
    for (i = 0; i < g_ns; i++) {
        all += g_s[i].hidden;
        many[0] += g_s[i].hidden;
        many[1]++;
        many[2] += scene_state(&g_s[i]) >= 2;
        done += g_s[i].hidden && scene_state(&g_s[i]) >= 2;
        n += listed(i);
    }
    text(x + U(14), y + U(10), C_TEXT, "Scenes");
    text(x + U(14), y + U(32), C_MUTED, "%d of %d to fix done", done, all);
    for (i = 0; i < 3; i++) {
        snprintf(name, sizeof name, "%s %d", tabs[i], many[i]);
        if (button(x + U(10) + i * (tw + U(4)), y + U(58), tw, U(28), name, A.filter == i)) {
            A.filter = i;
            A.scroll = 0;
        }
    }
    y += U(94);
    h -= U(94);
    if (hover(x, y, w, h)) {
        A.scroll -= A.wheel * row;
    }
    if (A.show_scene) {                 /* (the scene chosen by the program: brought into the list) */
        int line = 0;

        for (i = 0; i < A.scene; i++) {
            line += listed(i);
        }
        A.scroll = line * row - h / 2;
        A.show_scene = 0;
    }
    A.scroll = A.scroll > n * row - h ? n * row - h : A.scroll;
    A.scroll = A.scroll < 0 ? 0 : A.scroll;
    for (i = 0; i < g_ns; i++) {
        Scene *s = &g_s[i];
        int ry = y + at * row - A.scroll, hv = hover(x, ry, w, row) && hover(x, y, w, h), st;

        if (!listed(i)) {
            continue;
        }
        at++;
        if (ry < y || ry + row > y + h) {
            continue;
        }
        st = scene_state(s);
        ui_fill(&C, x, ry, w, row - 2, i == A.scene ? C_LINE : hv ? C_PANEL2 : C_PANEL, 255);
        ui_fill(&C, x, ry, U(4), row - 2, st == 3 ? C_GOOD : st == 2 ? C_ACCENT : st == 1 ? C_WARN : C_LINE, 255);
        text_fit(x + U(16), ry + U(5), w - U(24), C_TEXT, s->name);
        text(x + U(16), ry + U(26), C_MUTED, "Scene %d, %d version%s", s->sn, s->nver, s->nver == 1 ? "" : "s");
        if (A.pressed && hv) {
            select_scene(i);
        }
    }
}

/* ---- the big picture -------------------------------------------------- */

static void frames_over(const View3d *v)
{
    int i;

    for (i = VIEWS - 1; i >= 0; i--) {
        int fh = (int)((float)v->h / A.zoom), fw = (int)((float)fh * k_view[i].asp);
        int x = v->x + (v->w - fw) / 2, y = v->y + (v->h - fh) / 2;

        if (fw <= v->w) {
            outline(x, y, fw, fh, k_view[i].col);
            outline(x + 1, y + 1, fw - 2, fh - 2, k_view[i].col);
        }
    }
}

static int tile_quad(const View3d *v, int x, int z, int w, int h, float q[4][2])
{
    int c, ok = 1;

    for (c = 0; c < 4; c++) {
        ok &= tile_px(v, (float)x - 0.5f + (c == 1 || c == 2 ? (float)w : 0.0f), (float)z - 0.5f + (c >= 2 ? (float)h : 0.0f),
                      &q[c][0], &q[c][1]);
    }
    return ok;
}

static void area(const View3d *v, int x, int z, int w, int h, u32 col, const char *name)
{
    float q[4][2];
    int c;

    if (!tile_quad(v, x, z, w, h, q)) {
        return;
    }
    for (c = 0; c < 4; c++) {
        thick(q[c][0], q[c][1], q[(c + 1) & 3][0], q[(c + 1) & 3][1], col);
    }
    if (name != NULL) {
        label((int)q[3][0], (int)q[3][1] + U(8), col, name);
    }
}

static int inside(const float q[4][2], int mx, int my)
{
    int c, in = 0;

    for (c = 0; c < 4; c++) {
        const float *a = q[c], *b = q[(c + 1) & 3];

        if ((a[1] > (float)my) != (b[1] > (float)my) && (float)mx < (b[0] - a[0]) * ((float)my - a[1]) / (b[1] - a[1]) + a[0]) {
            in = !in;
        }
    }
    return in;
}

/* The triggers with the tiles the versions start from (a press shows that one), and their copies (dragged). */
static void draw_triggers(const View3d *v, const Stand *me)
{
    Scene *s = cur();
    int i, k, tx, tz;
    float q[4][2];

    for (i = 0; i < s->ntrig; i++) {
        area(v, s->trig[i].x, s->trig[i].z, s->trig[i].w, s->trig[i].h, C_TRIG, "Trigger");
    }
    for (i = 0; i < s->nver && s->ntrig > 0; i++) {
        const Version *w = &s->ver[i];
        int dup = 0;

        for (k = 0; k < i; k++) {
            dup |= s->ver[k].px == w->px && s->ver[k].pz == w->pz;
        }
        if (dup || !tile_quad(v, w->px, w->pz, 1, 1, q)) {
            continue;
        }
        if (w->px == ver()->px && w->pz == ver()->pz) {
            area(v, w->px, w->pz, 1, 1, 0xFFFFFFu, NULL);
        } else if (inside((const float (*)[2])q, A.mx, A.my) && A.drag == 0) {
            area(v, w->px, w->pz, 1, 1, C_TRIG, NULL);
            if (A.pressed) {
                select_version(i);
                return;
            }
        }
    }
    for (i = 0; i < s->ncopy; i++) {
        const Trig *t = &s->trig[s->copy[i].trig];
        int x = t->x + s->copy[i].dx, z = t->z + s->copy[i].dz;

        area(v, x, z, t->w, t->h, C_COPY, g_nlead == 0 && A.copy == i ? "Copy: no way to the trigger" : "Copy");
        if (A.pressed && A.drag == 0 && tile_quad(v, x, z, t->w, t->h, q) && inside((const float (*)[2])q, A.mx, A.my)
            && px_tile(v, A.mx, A.my, (int)me->x, (int)me->z, &tx, &tz)) {
            A.copy = i;
            A.drag = 102;
            A.drag_x = tx - s->copy[i].dx;
            A.drag_z = tz - s->copy[i].dz;
        }
    }
    if (A.drag == 102 && A.down && A.copy >= 0 && A.copy < s->ncopy && px_tile(v, A.mx, A.my, (int)me->x, (int)me->z, &tx, &tz)) {
        s->copy[A.copy].dx = tx - A.drag_x;
        s->copy[A.copy].dz = tz - A.drag_z;
        A.copy_moved = 1;
    }
    for (i = 1; i < g_nlead; i++) {     /* the player's own way from the copy to the trigger */
        float ax, ay, bx, by;

        if (tile_px(v, (float)g_lead[i - 1][0], (float)g_lead[i - 1][1], &ax, &ay)
            && tile_px(v, (float)g_lead[i][0], (float)g_lead[i][1], &bx, &by)) {
            thick(ax, ay, bx, by, C_COPY);
        }
    }
}

static void mark(const View3d *v, int tx, int tz, const char *what)
{
    float sx, sy;

    if (tile_px(v, (float)tx, (float)tz, &sx, &sy)) {
        ring(sx, sy, U(9), C_BAD);
        label((int)sx - text_w(what) / 2, (int)sy + U(16), 0xFF8A70u, what);
    }
}

static int point_fixed(const Edit *e, int k);
static int same_way(int tx, int tz, int x, int z, int out[][2]);

static int open_tile(int x, int z)
{
    return bmap_tile(&A.base, (float)x * 16.0f + 8.0f, (float)z * 16.0f + 8.0f) == BMAP_TILE_OPEN;
}

/* How many closed tiles a straight leg crosses. */
static int closed_on(int ax, int az, int bx, int bz)
{
    int n = 0;

    while (ax != bx || az != bz) {
        ax += bx > ax ? 1 : bx < ax ? -1 : 0;
        az += bz > az ? 1 : bz < az ? -1 : 0;
        n += !open_tile(ax, az);
    }
    return n;
}

/* Every leg straight: a corner where two points do not line up (the side with fewer closed tiles, else along the
 * longer way first), and no two points on one tile.  1 when something changed. */
static int straighten(Edit *e)
{
    int k, made = 0;

    for (k = 1; k < e->npts; k++) {
        const int ax = e->pts[k - 1][0], az = e->pts[k - 1][1], bx = e->pts[k][0], bz = e->pts[k][1];

        if (ax == bx && az == bz && e->npts > 2) {
            /* (the fixed end stays) */
            const int gone = k == e->npts - 1 ? k - 1 : k;

            memmove(e->pts[gone], e->pts[gone + 1], (size_t)(e->npts - 1 - gone) * sizeof e->pts[0]);
            e->npts--;
            k = 0;
            made = 1;
        } else if (ax != bx && az != bz && e->npts < WALK_MAX) {
            const int x_first = closed_on(ax, az, bx, az) + closed_on(bx, az, bx, bz);
            const int z_first = closed_on(ax, az, ax, bz) + closed_on(ax, bz, bx, bz);
            const int by_x = x_first != z_first ? x_first < z_first : abs(bx - ax) >= abs(bz - az);

            memmove(e->pts[k + 1], e->pts[k], (size_t)(e->npts - k) * sizeof e->pts[0]);
            e->pts[k][0] = by_x ? bx : ax;
            e->pts[k][1] = by_x ? az : bz;
            e->npts++;
            made = 1;
        }
    }
    return made;
}

/* The act of the version on show that a change is of, NULL none. */
static const Act *act_of(const Edit *e)
{
    int i;

    for (i = 0; i < ver()->nact; i++) {
        const Act *a = &cur()->act[ver()->act0 + i];

        if (a->kind != 'C' && edit_of(cur(), a) == e) {
            return a;
        }
    }
    return NULL;
}

/* The first point of a first walk dragged away: the character stands there from the start. */
static void spots_take(void)
{
    Scene *s = cur();
    int i;

    for (i = 0; i < ver()->nact; i++) {
        const Act *a = &s->act[ver()->act0 + i];
        const Edit *e = a->kind == 'W' ? edit_of(s, a) : NULL;
        const Who *w = e != NULL && e->kind == 'w' && e->npts > 1 ? first_of(s, ver(), i) : NULL;
        Edit *spot = w != NULL ? spot_of(s, w) : NULL;
        int x, z;

        if (w == NULL || e->met) {
            continue;
        }
        x = e->pts[0][0];
        z = e->pts[0][1];
        if (spot == NULL && (x != w->x || z != w->z)) {
            Edit n;

            memset(&n, 0, sizeof n);
            n.kind = 's';
            n.obj = w->obj;
            n.fx = w->x;
            n.fz = w->z;
            n.npts = 1;
            s->edit = (Edit *)realloc(s->edit, (size_t)(s->nedit + 1) * 2u * sizeof *s->edit);
            if (s->edit == NULL) {
                exit(1);
            }
            spot = &s->edit[s->nedit++];
            *spot = n;
        }
        if (spot != NULL) {
            spot->pts[0][0] = x;
            spot->pts[0][1] = z;
            if (x == w->x && z == w->z) {
                memmove(spot, spot + 1, (size_t)(s->edit + s->nedit - (spot + 1)) * sizeof *spot);
                s->nedit--;
            }
        }
    }
}

/* Walks set by the user begin where the scene before them leaves the character; the first walk of one that arrives at
 * another spot becomes one from that spot to where the game's walk ends. */
static void walks_meet(void)
{
    Scene *s = cur();
    int vi, i, dx, dz;

    for (vi = 0; vi < s->nver; vi++) {
        const Version *v = &s->ver[vi];

        for (i = 0; i < v->nact; i++) {
            const Act *a = &s->act[v->act0 + i];
            Edit *e;
            int x, z;

            if (a->kind != 'W' || moves_for(a) == 0 || a->p[a->n - 1].pose == 'f') {
                continue;
            }
            moved_by(s, v, i, &dx, &dz);
            x = a->p[0].x + dx;
            z = a->p[0].z + dz;
            e = edit_of(s, a);
            if (e != NULL && e->met && dx == 0 && dz == 0) {
                edit_drop(s, a);        /* (it was made for a spot that is the game's own again) */
            } else if (e != NULL && !e->met && e->kind == 'w' && e->npts > 1 && (e->pts[0][0] != x || e->pts[0][1] != z)) {
                e->pts[0][0] = x;
                e->pts[0][1] = z;
                (void)straighten(e);
            } else if ((e == NULL && (dx != 0 || dz != 0)) || (e != NULL && e->met && (e->pts[0][0] != x || e->pts[0][1] != z))) {
                /* (the first walk after the arrival; a walk after another way shifts along with it) */
                int pts[WALK_MAX][2], n, k, first = 0;

                for (k = i - 1; k >= 0 && first == 0; k--) {
                    const Act *b = &s->act[v->act0 + k];

                    first = b->obj != a->obj || b->kind == 'C' || (b->kind == 'W' && moves_for(b) == 0) ? 0 : b->kind == 'N' ? 1 : 2;
                }
                if (first != 1) {
                    continue;
                }
                n = same_way(a->p[a->n - 1].x, a->p[a->n - 1].z, x, z, pts);
                if (n == 0) {
                    n = 2;
                    pts[0][0] = x;
                    pts[0][1] = z;
                    pts[1][0] = a->p[a->n - 1].x;
                    pts[1][1] = a->p[a->n - 1].z;
                }
                e = edit_make(s, a, 'w');
                e->met = 1;
                memcpy(e->pts, pts, (size_t)n * sizeof pts[0]);
                e->npts = n;
                (void)straighten(e);
            }
        }
    }
}

/* A point dragged to a tile: the points beside it slide along, so that their legs stay straight. */
static void drag_point(Edit *e, int k, int x, int z)
{
    int side;

    for (side = -1; side <= 1; side += 2) {
        const int n = k + side;

        if (n < 0 || n >= e->npts || point_fixed(e, n)) {
            continue;
        }
        if (e->pts[n][0] == e->pts[k][0] && e->pts[n][1] == e->pts[k][1]) {
            continue;
        }
        if (e->pts[n][0] == e->pts[k][0]) {
            e->pts[n][0] = x;
        } else if (e->pts[n][1] == e->pts[k][1]) {
            e->pts[n][1] = z;
        }
    }
    e->pts[k][0] = x;
    e->pts[k][1] = z;
}

/* May the point of a change be dragged: the end that is the scene's own place may not. */
static int point_fixed(const Edit *e, int k)
{
    const int last = k == e->npts - 1;
    const Act *a = walks_in(e->kind) || (e->kind == 'w' && k == 0) ? act_of(e) : NULL;

    if (a != NULL && a->kind == 'W') {  /* (where one that is there from the start stands is free too) */
        return first_of(cur(), ver(), (int)(a - &cur()->act[ver()->act0])) == NULL;
    }
    if (a != NULL && a->kind == 'N') {
        return e->kind == 'a' && last;  /* (where one that appears stands is free: its next walk starts there; one that
                                         * comes in with that walk never stands there) */
    }
    return e->kind == 'l' || e->kind == 'L' || e->kind == 'd' || e->kind == 'w' ? k == 0 : walks_in(e->kind) ? last : k == 0 || last;
}

static void edit_walk(const View3d *v, Edit *e, const Stand *me)
{
    float sx, sy, lx = 0.0f, ly = 0.0f;
    int k, tx, tz, hit = -1;

    for (k = 0; k < e->npts; k++) {
        if (k > 0 && e->pts[k][0] != e->pts[k - 1][0] && e->pts[k][1] != e->pts[k - 1][1]
            && tile_px(v, (float)e->pts[k][0], (float)e->pts[k - 1][1], &sx, &sy)) {
            thick(lx, ly, sx, sy, C_GOOD);      /* (a point being dragged: the corner the walk takes) */
            lx = sx;
            ly = sy;
        }
        if (tile_px(v, (float)e->pts[k][0], (float)e->pts[k][1], &sx, &sy)) {
            if (k > 0) {
                thick(lx, ly, sx, sy, C_GOOD);
            }
            lx = sx;
            ly = sy;
        }
    }
    for (k = e->npts - 1; k >= 0; k--) {
        if (tile_px(v, (float)e->pts[k][0], (float)e->pts[k][1], &sx, &sy)) {
            float dx = (float)A.mx - sx, dy = (float)A.my - sy;
            int fixed = point_fixed(e, k), near = dx * dx + dy * dy < (float)(U(13) * U(13));

            ui_ellipse(&C, (int)sx - U(7), (int)sy - U(7), U(15), U(15), fixed ? C_MUTED : near ? 0xFFFFFFu : C_GOOD, 0x0B1220u, 255);
            if (A.pt_step == A.step && e->pts[k][0] == A.pt_x && e->pts[k][1] == A.pt_z) {
                ring(sx, sy, U(11), 0xFFFFFFu);
            }
            if (near && !fixed) {
                hit = k;
            }
        }
    }
    for (k = 0; k < ver()->nact; k++) {     /* (one screen alone: where the walk begins or ends on it) */
        const Act *a = &cur()->act[ver()->act0 + k];

        if (A.screen >= 0 && edit_of(cur(), a) == e && g_plan.len[k] > 0) {
            static int q[400][2];
            const int n = tiles_of(e, q, 400), step = g_plan.step[k];
            int at = walks_in(e->kind) ? g_plan.skip[k] / step : e->kind == 'l' || e->kind == 'L' ? g_plan.len[k] / step : -1;

            if (at > 0 && at < n && tile_px(v, (float)q[at][0], (float)q[at][1], &sx, &sy)) {
                ring(sx, sy, U(11), 0xFFFFFFu);
            }
        }
    }
    if (hit >= 0 && A.pressed && A.drag == 0) {
        A.drag = hit + 1;
        A.pt_step = A.step;
        A.pt_x = e->pts[hit][0];
        A.pt_z = e->pts[hit][1];
    }
    if (hit >= 0 && A.rpressed && e->npts > 2) {
        memmove(e->pts[hit], e->pts[hit + 1], (size_t)(e->npts - 1 - hit) * sizeof e->pts[0]);
        e->npts--;
        changed();
        return;
    }
    if (hit < 0 && A.drag == 0 && A.pressed && hover(v->x, v->y, v->w, v->h) && e->npts > 0 && e->npts < WALK_MAX
        && (SDL_GetModState() & SDL_KMOD_SHIFT) != 0 && px_tile(v, A.mx, A.my, (int)me->x, (int)me->z, &tx, &tz)) {
        /* after the point before it: the last one touched or added (by its tile: the corners in between come and
         * go), else the walk's free end; a walk in grows at its start, a walk with both ends fixed before its last */
        const int in = walks_in(e->kind), both = e->kind == 'j' || e->kind == 'J';
        int at = in ? 0 : both ? e->npts - 1 : e->npts;

        for (k = 0; k < e->npts; k++) {
            if (A.pt_step == A.step && e->pts[k][0] == A.pt_x && e->pts[k][1] == A.pt_z) {
                at = in ? k : k + 1;
            }
        }
        at = at < 1 && !in ? 1 : both && at > e->npts - 1 ? e->npts - 1 : in && at > e->npts - 1 ? e->npts - 1 : at;
        memmove(e->pts[at + 1], e->pts[at], (size_t)(e->npts - at) * sizeof e->pts[0]);
        e->pts[at][0] = tx;
        e->pts[at][1] = tz;
        e->npts++;
        A.pt_step = A.step;
        A.pt_x = tx;
        A.pt_z = tz;
        changed();
        return;
    }
    if (A.drag > 0 && A.drag <= e->npts && A.down && px_tile(v, A.mx, A.my, (int)me->x, (int)me->z, &tx, &tz)) {
        drag_point(e, A.drag - 1, tx, tz);
        A.pt_x = tx;
        A.pt_z = tz;
    }
}

static void cam_now(const Plan *pl, const Stand *me, Cam *out);
static int black_at(const Plan *pl, int t);
static void shade(const View3d *v, int black);

static void draw_big(int x, int y, int w, int h)
{
    Cam cam;

    Scene *s = cur();
    View3d *v = &A.big;
    static Stand st[PEOPLE];
    Act *sel = act_sel();
    Edit *e = sel != NULL ? edit_of(s, sel) : NULL;
    int n, i, k;
    float sx, sy, lx = 0.0f, ly = 0.0f;
    EidosUiRect keep;

    n = stand_all(s, ver(), A.t, A.newer, &g_plan, (const int (*)[2])g_lead, A.newer ? g_nlead : 0, st);
    ui_fill(&C, x, y, w, h, 0x0E1016u, 255);
    if (A.screen >= 0) {                /* one screen alone, at its own shape */
        int vw = w, vh = (int)((float)w / k_view[A.screen].asp);

        if (vh > h) {
            vh = h;
            vw = (int)((float)h * k_view[A.screen].asp);
        }
        x += (w - vw) / 2;
        y += (h - vh) / 2;
        w = vw;
        h = vh;
    }
    v->x = x;
    v->y = y;
    v->w = w;
    v->h = h;
    build(st[0].x * 16.0f + 8.0f, st[0].z * 16.0f + 8.0f);
    if (!A.have || w < 16 || h < 16) {
        text(x + U(20), y + U(20), C_BAD, "This place's map did not load.");
        return;
    }
    cam_now(&g_plan, &st[0], &cam);
    camera_view(v, &cam, A.screen >= 0 ? 1.0f : A.zoom);
    render(v);
    gpu_hole(v);
    gpu_op(v->tex, 0, v->x, v->y, v->w, v->h, 1, v);
    shade(v, black_at(&g_plan, A.t));
    draw_people(v, st, n);
    ui_push(&C, 0, 0, &keep);
    ui_clip(&C, x, y, w, h);
    if (A.screen < 0) {
        frames_over(v);
    }
    for (i = 0; i < ver()->nact; i++) {     /* the game's own walks: the selected character's */
        const Act *a = &s->act[ver()->act0 + i];
        int mine = sel != NULL && a->obj == sel->obj, mdx = 0, mdz = 0;

        if (mine && a->kind == 'W' && A.newer) {
            moved_by(s, ver(), i, &mdx, &mdz);
        }

        for (k = 0; k < a->n && a->kind == 'W' && mine; k++) {
            if (tile_px(v, (float)(a->p[k].x + mdx), (float)(a->p[k].z + mdz), &sx, &sy)) {
                if (k > 0 && (lx != sx || ly != sy)) {
                    thick(lx, ly, sx, sy, a == sel ? C_WARN : 0x8A7A4Au);
                }
                lx = sx;
                ly = sy;
            }
        }
    }
    draw_triggers(v, &st[0]);
    sel = act_sel();                    /* (a press on a trigger's tile showed another version) */
    e = sel != NULL ? edit_of(s, sel) : NULL;
    if (sel != NULL && sel->kind != 'W') {
        int mdx = 0, mdz = 0;

        if (A.newer && sel->kind != 'N') {
            moved_by(s, ver(), A.step, &mdx, &mdz);
        }
        mark(v, sel->p[0].x + mdx, sel->p[0].z + mdz, sel->kind == 'D' ? "Vanishes" : sel->kind == 'N' ? "Appears" : "Teleports from");
        if (sel->kind == 'J') {
            mark(v, sel->p[sel->n - 1].x, sel->p[sel->n - 1].z, "Teleports to");
        }
    }
    if (e != NULL) {
        edit_walk(v, e, &st[0]);
    }
    ui_pop(&C, 0, 0, &keep);
    if (A.screen < 0 && hover(x, y, w, h) && A.wheel != 0) {
        A.zoom *= A.wheel > 0 ? 0.9f : 1.1f;
        A.zoom = A.zoom < 1.0f ? 1.0f : A.zoom > 3.0f ? 3.0f : A.zoom;
    }
}

/* The camera at frame t of a plan: on the player, or as the scene moves it (the version's first `acts` acts). */
static void cam_at(const Version *v, const Plan *pl, int acts, int t, float mx, float mz, Cam *out)
{
    Cam here, at, a, b;
    int i, k, follow = 1, from = 0, n = 0, b_player = 0;

    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    cam_player(&here, mx, mz);
    at = here;
    for (i = 0; i < acts; i++) {
        const Act *c = &cur()->act[v->act0 + i];
        Cam now = follow ? here : at;

        if (c->kind != 'C' || c->mode == 'b' || c->mode == 'c' || pl->at[i] > t) {
            continue;
        }
        if (n > 0) {                    /* where the move before this one had come to */
            float f = (float)(pl->at[i] - from) / (float)n;

            f = f > 1.0f ? 1.0f : f;
            for (k = 0; k < 6; k++) {
                now.v[k] = a.v[k] + ((b_player ? here.v[k] : b.v[k]) - a.v[k]) * f;
            }
        }
        if (follow && n == 0) {         /* (it followed the player up to here) */
            cam_player(&now, (float)c->px, (float)c->pz);
        }
        n = 0;
        if (c->mode == 'f') {
            follow = 1;
        } else {
            follow = 0;
            at = now;
            if (c->mode != 's') {
                a = now;
                b_player = c->mode == 'd';
                memcpy(b.v, c->cam, sizeof b.v);
                from = pl->at[i];
                n = c->len > 0 ? c->len : 1;
            }
        }
    }
    *out = follow ? here : at;
    if (n > 0) {
        float f = (float)(t - from) / (float)n;

        f = f > 1.0f ? 1.0f : f;
        for (k = 0; k < 6; k++) {
            out->v[k] = a.v[k] + ((b_player ? here.v[k] : b.v[k]) - a.v[k]) * f;
        }
    }
}

static void cam_now(const Plan *pl, const Stand *me, Cam *out)
{
    cam_at(ver(), pl, ver()->nact, A.t, me->x, me->z, out);
}

/* (scene_data.h) a character two tiles tall and a tile and a half wide, through the camera of that moment */
static int shown(Scene *s, const Version *v, const Plan *p, int acts, int t, float px, float pz, int x, int z)
{
    View3d w;
    Cam cam;
    const float mx = (float)x * 16.0f + 8.0f, mz = (float)z * 16.0f + 8.0f, g = whole_tile_ground(x, z);
    float q[3], lx = -9999.0f, ly = -9999.0f, hx = -9999.0f, hy = -9999.0f, unit = 0.0f;

    (void)s;
    if (!A.have) {
        return 1;
    }
    memset(&w, 0, sizeof w);
    w.h = 1000;
    w.w = (int)(1000.0f * p->aspect);
    cam_at(v, p, acts, t, px, pz, &cam);
    camera_view(&w, &cam, 1.0f);
    map_to_battle(mx, g, mz, q);
    if (!project(&w, q, &lx, &ly, &unit)) {
        return 0;
    }
    map_to_battle(mx, g + 32.0f, mz, q);
    (void)project(&w, q, &hx, &hy, &unit);
    unit *= 12.0f * A.field.place_k;
    return lx + unit > 0.0f && lx - unit < (float)w.w && ly > 0.0f && hy < 1000.0f;
}

/* How black the scene's screen is at frame t of a plan, 0 to 255. */
static int black_at(const Plan *pl, int t)
{
    const Version *v = ver();
    int i, from = 0, to = 0, at = 0, len = 1, now;

    for (i = 0; i < v->nact; i++) {
        const Act *c = &cur()->act[v->act0 + i];

        if (c->kind == 'C' && (c->mode == 'b' || c->mode == 'c') && pl->at[i] <= t) {
            now = t - at >= len ? to : from + (to - from) * (pl->at[i] - at < len ? pl->at[i] - at : len) / len;
            from = now;
            to = c->mode == 'b' ? 255 : 0;
            at = pl->at[i];
            len = c->len > 0 ? c->len : 1;
        }
    }
    return !A.fades ? 0 : t - at >= len ? to : from + (to - from) * (t - at) / len;
}

/* The fade over a view (the canvas lies over the pictures there). */
static void shade(const View3d *v, int black)
{
    const int x0 = v->x < 0 ? 0 : v->x, x1 = v->x + v->w > A.canvas.w ? A.canvas.w : v->x + v->w;
    int x, y;

    for (y = v->y < 0 ? 0 : v->y; black > 0 && y < v->y + v->h && y < A.canvas.h; y++) {
        u8 *p = A.canvas.rgba + ((size_t)y * (size_t)A.canvas.w + (size_t)x0) * 4u;

        for (x = x0; x < x1; x++, p += 4) {
            p[0] = p[1] = p[2] = 0;
            p[3] = (u8)(black * 235 / 255);     /* (the people in the dark stay just visible) */
        }
    }
}

/* ---- the screens under it --------------------------------------------- */

static int small_height(int w)
{
    return w >= U(1500) ? U(160) : U(250);
}

static void draw_small(int x, int y, int w, int h)
{
    static Stand st[PEOPLE];
    static View3d keep[VIEWS], wide;
    Cam cam, first_cam;
    int n, i, gap = U(10), lab = U(22), rows = w >= U(1500) ? 1 : 2;
    int rh = (h - (rows - 1) * gap) / rows - lab, r, first = 0;

    if (!A.have) {
        return;
    }
    wide.h = rh > 8 ? rh : 8;
    wide.w = (int)((float)wide.h * k_view[VIEWS - 1].asp) + 2;
    n = stand_all(cur(), ver(), A.t, A.newer, &g_small[VIEWS - 1], (const int (*)[2])g_lead, A.newer ? g_nlead : 0, st);
    cam_now(&g_small[VIEWS - 1], &st[0], &first_cam);
    camera_view(&wide, &first_cam, 1.0f);
    render(&wide);
    for (r = 0; r < rows; r++) {
        int last = rows == 1 ? VIEWS : r == 0 ? 4 : VIEWS, cx = x, ph = rh;
        float total = 0.0f;

        for (i = first; i < last; i++) {
            total += k_view[i].asp;
        }
        if (total * (float)ph > (float)(w - (last - first - 1) * gap)) {
            ph = (int)((float)(w - (last - first - 1) * gap) / total);
        }
        for (i = first; i < last; i++) {
            View3d *v = &keep[i];

            v->x = cx;
            v->y = y + r * (rh + lab + gap) + lab;
            v->h = ph;
            v->w = (int)((float)ph * k_view[i].asp);
            n = stand_all(cur(), ver(), A.t, A.newer, &g_small[i], (const int (*)[2])g_lead, A.newer ? g_nlead : 0, st);
            cam_now(&g_small[i], &st[0], &cam);
            camera_view(v, &cam, 1.0f);
            gpu_hole(v);
            if (memcmp(&cam, &first_cam, sizeof cam) == 0) {
                gpu_op(wide.tex, 0, v->x + v->w / 2 - wide.w * ph / wide.h / 2, v->y, wide.w * ph / wide.h, ph, 1, v);
            } else {                    /* (this screen's scene is elsewhere by now: a walk in it waits for less) */
                render(v);
                gpu_op(v->tex, 0, v->x, v->y, v->w, v->h, 1, v);
            }
            shade(v, black_at(&g_small[i], A.t));
            draw_people(v, st, n);
            text_fit(cx, v->y - lab, v->w, k_view[i].col, k_view[i].name);
            outline(v->x, v->y, v->w, v->h, k_view[i].col);
            if (A.screen == i) {
                outline(v->x + 1, v->y + 1, v->w - 2, v->h - 2, k_view[i].col);
                outline(v->x + 2, v->y + 2, v->w - 4, v->h - 4, k_view[i].col);
            }
            if (A.pressed && hover(v->x, v->y, v->w, v->h)) {
                A.screen = A.screen == i ? -1 : i;
            }
            cx += v->w + gap;
        }
        first = last;
    }
}

static void draw_time(int x, int y, int w)
{
    const Version *v = ver();
    int lead = pre_roll(), len = total_len() + lead, i, bw, h = U(34);

    A.t = A.t < -lead ? -lead : A.t;
    if (button(x, y, U(80), h, A.play ? "Stop" : "Play", A.play)) {
        if (A.play) {
            A.play = 0;
        } else {
            play_from(A.t + lead >= len - 1 ? -lead : A.t);
        }
    }
    if (button(x + U(90), y, U(90), h, "Original", !A.newer)) {
        A.newer = 0;
        A.play = 0;
    }
    if (button(x + U(184), y, U(70), h, "New", A.newer)) {
        replay();
    }
    if (button(x + U(264), y, U(120), h, "All screens", A.screen < 0)) {
        A.screen = -1;
    }
    if (button(x + U(394), y, U(70), h, "Fades", A.fades)) {
        A.fades = !A.fades;
    }
    x += U(480);
    bw = w - U(480);
    if (bw < 20) {
        return;
    }
    ui_fill(&C, x, y + h / 2 - 3, bw, 6, C_LINE, 255);
    ui_fill(&C, x + lead * bw / len - 1, y + U(2), 2, h - U(4), C_TRIG, 255);
    for (i = 0; i < v->nact; i++) {
        const Act *a = &cur()->act[v->act0 + i];
        Edit *e = edit_of(cur(), a);

        if (a->view[0] != '\0' || e != NULL || i == A.step) {
            ui_fill(&C, x + (g_at[i] + lead) * bw / len - 2, y + U(6), 4, h - U(12), i == A.step ? 0xFFFFFFu : act_done(cur(), a) ? C_GOOD : C_WARN, 255);
        }
    }
    ui_fill(&C, x + (A.t + lead) * bw / len - 4, y + 2, 8, h - 4, C_ACCENT, 255);
    if (A.pressed && hover(x - 6, y, bw + 12, h)) {
        A.drag = 100;
    }
    if (A.drag == 100 && A.down) {
        A.t = (A.mx - x) * len / bw;
        A.t = (A.t < 0 ? 0 : A.t >= len ? len - 1 : A.t) - lead;
        A.play = 0;
    }
    if (A.play) {
        A.t = A.t_from + (int)((SDL_GetTicks() - A.t0) * 30 / 1000);
        if (A.t + lead >= len) {
            A.t = len - 1 - lead;
            A.play = 0;
        }
    }
}

/* ---- the right side ---------------------------------------------------- */

static void act_text(const Act *a, char *out, size_t n)
{
    int k, tiles = 0, hide = 0;
    const char *who = a->obj == PLAYER ? "You are walked" : "Walks";

    for (k = 1; k < a->n; k++) {
        tiles += abs(a->p[k].x - a->p[k - 1].x) + abs(a->p[k].z - a->p[k - 1].z);
        hide |= a->p[k].hide;
    }
    if (a->kind == 'W' && a->p[a->n - 1].pose == 'f') {
        snprintf(out, n, "Flies");
    } else if (a->kind == 'W') {
        snprintf(out, n, "%s %d tile%s%s", who, tiles, tiles == 1 ? "" : "s", hide ? ", vanishes" : "");
    } else {
        snprintf(out, n, "%s", a->kind == 'N' ? "Appears" : a->kind == 'D' ? "Vanishes" : "Teleports");
    }
}

static void draw_face(const Act *a, int x, int y, int w, int h)
{
    const Scene *s = cur();
    const Version *v = ver();
    int i, code = a->obj == PLAYER ? 1 : 10, k;
    const Pic *pc;
    View3d o;

    for (i = v->who0; i < v->who0 + v->nwho; i++) {
        code = s->who[i].obj == a->obj ? s->who[i].code : code;
    }
    for (i = 0; i < v->nact; i++) {
        const Act *b = &s->act[v->act0 + i];

        code = b->kind == 'N' && b->obj == a->obj && b->p[0].f > 0 ? b->p[0].f : code;
    }
    pc = picture(code, 1);
    if (pc == NULL) {
        return;
    }
    memset(&o, 0, sizeof o);
    o.x = x;
    o.y = y;
    o.w = w;
    o.h = h;
    gpu_hole(&o);
    k = pc->h > 0 ? h * 16 / pc->h : 16;
    gpu_op(pc->tex, 1, x + (w - pc->w * k / 16) / 2, y + h - pc->h * k / 16, pc->w * k / 16, pc->h * k / 16, 0, &o);
}

static Uint64 say_at;               /* when something asked for could not be done, and what to say */
static const char *say_text = "";

/* An act's own points moved (a walk's all, a removal's or a move's first). */
static void edit_shift(Act *a, int dx, int dz)
{
    int i;

    for (i = 0; i < a->n && (a->kind == 'W' || i == 0) && a->kind != 'N'; i++) {
        a->p[i].x += dx;
        a->p[i].z += dz;
    }
}

/* A change begun on the selected act. */
static void edit_start(Act *a, char kind);

/* The act whose moment and camera a walk in starts at: the arrival itself, or the first walk it comes in with. */
static int in_at(int act)
{
    const int w = own_walk(cur(), ver(), act);

    return w >= 0 ? w : act;
}

/* The first screen a walk's free end is still seen on when the walk gets there (or starts there), -1 none. */
static int end_seen(int act, const Edit *e)
{
    const int in = walks_in(e->kind), k = in ? 0 : e->npts - 1, from = in ? in_at(act) : act;
    const Act *a = &cur()->act[ver()->act0 + from];
    int i, first = -1;

    for (i = VIEWS - 1; i >= 0; i--) {
        static Plan p;
        float px, pz;
        int t;

        p.aspect = 0.0f;
        (void)plan(cur(), ver(), 1, &p);
        p.aspect = k_view[i].asp;
        t = p.from[act] + (in ? 0 : p.len[act]);
        player_at(cur(), ver(), &p, t, &px, &pz);
        if (in) {
            px = (float)a->px;
            pz = (float)a->pz;
            t = p.at[from];
        }
        if (shown(cur(), ver(), &p, ver()->nact, t, px, pz, e->pts[k][0], e->pts[k][1])) {
            first = i;
        }
    }
    return first;
}

/* The walk drawn on from its free end until no screen shows it when it gets there; 0: no open way. */
static int end_extend(int act, Edit *e)
{
    static int more[WALK_MAX * 4][2];
    static Plan p;
    const int in = walks_in(e->kind), k = in ? 0 : e->npts - 1, from = in ? in_at(act) : act;
    const Act *a = &cur()->act[ver()->act0 + act], *b = &cur()->act[ver()->act0 + from];
    float px, pz;
    int n, j, t;
    Cam cam;

    p.aspect = 0.0f;
    (void)plan(cur(), ver(), 1, &p);
    t = in ? p.at[from] : p.from[act] + p.len[act];
    player_at(cur(), ver(), &p, t, &px, &pz);
    if (in) {
        px = (float)b->px;
        pz = (float)b->pz;
    }
    cam_at(ver(), &p, ver()->nact, t, px, pz, &cam);
    g_taking = a;
    n = way_off(a, in, e->pts[k][0], e->pts[k][1], &cam, more);
    for (j = 1; j < n && e->npts < WALK_MAX; j++) {
        if (in) {
            memmove(e->pts[1], e->pts[0], (size_t)e->npts * sizeof e->pts[0]);
            e->pts[0][0] = more[j][0];
            e->pts[0][1] = more[j][1];
        } else {
            e->pts[e->npts][0] = more[j][0];
            e->pts[e->npts][1] = more[j][1];
        }
        e->npts++;
    }
    return n > 1;
}

static void edit_start(Act *a, char kind)
{
    Scene *s = cur();
    int pts[WALK_MAX][2], n = 0, i, k, lx, lz, dx = 0, dz = 0;
    Edit *e;

    /* (after another way of its that ends elsewhere it stands elsewhere; the act itself keeps the game's tiles) */
    for (i = 0; i < ver()->nact; i++) {
        if (&s->act[ver()->act0 + i] == a) {
            moved_by(s, ver(), i, &dx, &dz);
        }
    }
    edit_shift(a, dx, dz);
    lx = a->p[a->n - 1].x;
    lz = a->p[a->n - 1].z;

    if (kind == 'l' || kind == 'L' || walks_in(kind)) {
        const Act *at = a;
        Cam cam;
        Stand me;
        const int keep_t = A.t;         /* (the timeline stays where it stands) */

        memset(&me, 0, sizeof me);
        for (i = 0; i < ver()->nact; i++) {
            if (&s->act[ver()->act0 + i] == a) {
                k = kind == 'a' ? walk_beside(s, ver(), i, 1) : i;
                k = k < 0 ? i : k;
                at = &s->act[ver()->act0 + k];
                A.t = g_at[k];
            }
        }
        me.x = (float)at->px;
        me.z = (float)at->pz;
        cam_now(&g_plan, &me, &cam);
        {
            /* (a teleport's walk in ends where it teleports to) */
            const Pt *to = kind == 'e' && a->kind == 'J' ? &a->p[a->n - 1] : &a->p[0];

            g_taking = a;
            n = way_off(a, walks_in(kind), to->x, to->z, &cam, pts);
        }
        A.t = keep_t;
        for (i = 0; walks_in(kind) && i < n / 2; i++) {    /* (in: the other way round) */
            for (k = 0; k < 2; k++) {
                int t = pts[i][k];

                pts[i][k] = pts[n - 1 - i][k];
                pts[n - 1 - i][k] = t;
            }
        }
        if (n == 0) {                   /* no open way: four tiles away from the player, to drag */
            say_at = SDL_GetTicks();
            say_text = "No open way off screen";
        }
        if (n == 0) {
            const Pt *to = kind == 'e' && a->kind == 'J' ? &a->p[a->n - 1] : &a->p[0];
            int out = to->x > a->px ? 4 : -4;

            n = 2;
            pts[0][0] = walks_in(kind) ? to->x + out : to->x;
            pts[1][0] = walks_in(kind) ? to->x : to->x + out;
            pts[0][1] = pts[1][1] = to->z;
        }
    } else if (kind == 'd') {
        /* the door its last walk comes to, else the nearest by the way there */
        const int last = A.step < ver()->nact && act_sel() == a ? walk_beside(s, ver(), A.step, -1) : -1;
        int best = 1 << 20, d, x, z, q[WALK_MAX][2], m;

        for (d = 0; d < s->ndoor; d++) {
            const int in = last >= 0 ? door_on(s, &s->act[ver()->act0 + last], d) : -1;

            for (z = s->door[d][1]; z < s->door[d][1] + s->door[d][3]; z++) {
                for (x = s->door[d][0]; x < s->door[d][0] + s->door[d][2]; x++) {
                    const int far = abs(x - a->p[0].x) + abs(z - a->p[0].z);

                    if (far > 40 || (far >= best && in < 0)) {
                        continue;
                    }
                    if (x == a->p[0].x && z == a->p[0].z) {
                        q[0][0] = q[1][0] = x;
                        q[0][1] = q[1][1] = z;
                        m = 2;
                    } else {
                        m = same_way(x, z, a->p[0].x, a->p[0].z, q);
                    }
                    if (m == 0 && in >= 0) {        /* (past it already) */
                        q[0][0] = a->p[0].x;
                        q[0][1] = a->p[0].z;
                        q[1][0] = x;
                        q[1][1] = z;
                        m = 2;
                    }
                    if (m > 0 && m < WALK_MAX && door_tall(s, d)) {
                        /* a tile past the doorway, coming from the side its walk came from */
                        const int from = last >= 0 ? s->act[ver()->act0 + last].p[0].x : a->p[0].x, to = door_past(s, d, from);

                        if (a->p[0].x == to && a->p[0].z == z) {
                            q[0][0] = q[1][0] = to;
                            q[0][1] = q[1][1] = z;
                            m = 2;
                        } else {
                            q[m][0] = to;
                            q[m++][1] = z;
                        }
                    }
                    if (m > 1 && (in >= 0 ? -1000 + far : far) < best) {
                        best = in >= 0 ? -1000 + far : far;
                        memcpy(pts, q, (size_t)m * sizeof q[0]);
                        n = m;
                    }
                }
            }
        }
        if (n == 0) {
            say_at = SDL_GetTicks();
            say_text = "No door near";
            edit_shift(a, -dx, -dz);
            return;
        }
    } else if (kind == 'j' || kind == 'J') {
        for (i = 0; a->kind == 'D' && i < ver()->nact; i++) {
            if (&s->act[ver()->act0 + i] == a && (k = same_person(s, ver(), i)) >= 0) {
                lx = s->act[ver()->act0 + k].p[0].x;
                lz = s->act[ver()->act0 + k].p[0].z;
            } else if (&s->act[ver()->act0 + i] == a && (k = stands_there(s, ver(), i)) >= 0) {
                lx = s->who[k].x;
                lz = s->who[k].z;
            }
        }
        n = same_way(lx, lz, a->p[0].x, a->p[0].z, pts);
    } else if (kind == 'w') {           /* the game's own corners */
        for (i = 0; i < a->n && n < WALK_MAX; i++) {
            if (i > 0 && i < a->n - 1
                && dir_of_step(a->p[i].x - a->p[i - 1].x, a->p[i].z - a->p[i - 1].z, 9)
                       == dir_of_step(a->p[i + 1].x - a->p[i].x, a->p[i + 1].z - a->p[i].z, 8)) {
                continue;
            }
            if (n > 0 && pts[n - 1][0] == a->p[i].x && pts[n - 1][1] == a->p[i].z) {
                continue;
            }
            pts[n][0] = a->p[i].x;
            pts[n++][1] = a->p[i].z;
        }
    }
    if (n == 0 && kind != 'k' && kind != 'f') {
        n = 2;
        pts[0][0] = a->p[0].x;
        pts[0][1] = a->p[0].z;
        pts[1][0] = lx;
        pts[1][1] = lz;
    }
    edit_shift(a, -dx, -dz);
    e = edit_of(s, a);
    if (e != NULL && e->npts > 1 && e->kind != kind && (e->kind | 32) == (kind | 32) && (kind | 32) != 'w') {      /* (glued or later: the way drawn stays) */
        e->kind = kind;
        changed();
        return;
    }
    e = edit_make(s, a, kind);
    memcpy(e->pts, pts, (size_t)n * sizeof pts[0]);
    e->npts = n;
    for (i = 0; i < ver()->nact && (kind == 'l' || kind == 'L'); i++) {     /* (the camera may follow while it walks) */
        if (&s->act[ver()->act0 + i] == a) {
            for (k = 0; k < 4 && e->npts < WALK_MAX && end_seen(i, e) >= 0 && end_extend(i, e); k++) {
            }
        }
    }
    changed();
}

/* The change another version has for what this act does: the same command from another tile, else (the other game's
 * version of it) the same character doing the same on the same tile. */
static const Edit *change_for(Scene *s, const Act *a)
{
    int pass, i;

    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < s->nact; i++) {
            const Act *b = &s->act[i];
            const Edit *e = b->kind == a->kind && b->obj == a->obj ? edit_of(s, b) : NULL;

            if (e != NULL && (pass == 0 ? b->off == a->off : b->p[0].x == a->p[0].x && b->p[0].z == a->p[0].z)) {
                return e;
            }
        }
    }
    return NULL;
}

/* What the scene's versions still have to change that another version has changed already; made when make is set. */
static int fill_versions(int make)
{
    Scene *s = cur();
    const int version = A.version, step = A.step;
    int v, i, n = 0;

    for (v = 0; v < s->nver; v++) {
        for (i = 0; i < s->ver[v].nact; i++) {
            Act *a = &s->act[s->ver[v].act0 + i];
            const Edit *from;
            Edit src, *e;

            if (a->view[0] == '\0' || a->kind == 'W' || a->kind == 'C' || act_done(s, a) || (from = change_for(s, a)) == NULL) {
                continue;
            }
            n++;
            if (!make) {
                continue;
            }
            src = *from;
            g_batch = g_batch == 0 ? 1 : g_batch;
            if (A.version != v) {
                select_version(v);
            }
            A.step = i;
            edit_start(a, src.kind);
            e = edit_of(s, a);
            if (e == NULL) {
                e = edit_make(s, a, src.kind);
            }
            if (src.npts > 1 && (strchr("lLd", src.kind) != NULL || (walks_in(src.kind) && src.pts[0][0] != e->pts[0][0]))) {
                /* from its own tile to where the other version's walk ends (a walk in: the other way round) */
                const int *end = src.pts[walks_in(src.kind) ? 0 : src.npts - 1];
                int pts[WALK_MAX][2], k;
                const int m = walks_in(src.kind) ? same_way(a->p[a->n - 1].x, a->p[a->n - 1].z, end[0], end[1], pts)
                                              : same_way(end[0], end[1], a->p[0].x, a->p[0].z, pts);

                for (k = 0; k < m; k++) {
                    e->pts[k][0] = pts[k][0];
                    e->pts[k][1] = pts[k][1];
                }
                e->npts = m > 0 ? m : e->npts;
            }
            if (src.kind == 'd' && e->npts < 2) {
                e->npts = 2;
                e->pts[0][0] = a->p[0].x;
                e->pts[0][1] = a->p[0].z;
                e->pts[1][0] = src.pts[src.npts - 1][0];
                e->pts[1][1] = src.pts[src.npts - 1][1];
                (void)straighten(e);
            }
            changed();
        }
    }
    if (make) {
        g_batch = 0;
        if (A.version != version) {
            select_version(version);
        }
        A.step = step;
        replay();
    }
    return n;
}

static int draw_actions(int x, int y, int w)
{
    Scene *s = cur();
    Act *a = act_sel();
    Edit *e = a != NULL ? edit_of(s, a) : NULL;
    const char kind = e != NULL ? e->kind : '\0';
    const int bh = U(32), gap = U(5);

    if (a != NULL) {
        struct { char kind; const char *name; } b[8];
        int n = 0, i;

        if (a->kind == 'N') {
            if (flight_next(s, ver(), A.step) >= 0) {
                b[n].kind = kind == 'e' ? 'e' : 'f';
                b[n++].name = "Appear when it flies";
            } else {
                b[n].kind = 'e';
                b[n++].name = "Walk in as it appears";
                if (walk_beside(s, ver(), A.step, 1) >= 0) {
                    b[n].kind = 'a';
                    b[n++].name = "Come in with its first walk";
                }
            }
            if (same_person(s, ver(), A.step) >= 0) {
                b[n].kind = 'j';
                b[n++].name = "Join into one walk";
            }
        } else if (a->kind == 'D') {
            b[n].kind = 'l';
            b[n++].name = "Keep walking";
            b[n].kind = 'L';
            b[n++].name = "Walk off later";
            if (s->ndoor > 0) {
                b[n].kind = 'd';
                b[n++].name = "Walk into a door";
            }
            if (same_person(s, ver(), A.step) >= 0 || stands_there(s, ver(), A.step) >= 0) {
                b[n].kind = 'j';
                b[n++].name = "Join into one walk";
                b[n].kind = 'J';
                b[n++].name = "Walk there later";
            }
        } else if (a->kind == 'J') {
            b[n].kind = 'e';
            b[n++].name = "Walk in from off screen";
            b[n].kind = 'j';
            b[n++].name = "Join into one walk";
            b[n].kind = 'J';
            b[n++].name = "Walk there later";
        } else if (a->p[a->n - 1].pose != 'f') {
            b[n].kind = 'w';
            b[n++].name = "Walk another way";
        }
        b[n].kind = 'k';
        b[n++].name = "Keep the game's own";
        for (i = 0; i < n; i++) {
            const int pair = a->kind == 'N' && b[i].kind == 'j' ? same_person(s, ver(), A.step) : -1;
            Act *other = pair >= 0 ? &s->act[ver()->act0 + pair] : NULL;
            Edit *oe = other != NULL ? edit_of(s, other) : NULL;

            if (other != NULL) {        /* (an arrival's join is its removal's change) */
                if (button(x, y, w, bh, b[i].name, oe != NULL && oe->kind == 'j')) {
                    A.step = pair;
                    A.show_step = 1;
                    if (oe != NULL && oe->kind == 'j') {
                        edit_drop(s, other);
                        changed();
                    } else {
                        edit_drop(s, a);
                        edit_start(other, 'j');
                    }
                    return y;
                }
                y += bh + gap;
                continue;
            }
            if (button(x, y, w, bh, b[i].name, kind == b[i].kind)) {
                if (kind == b[i].kind) {
                    edit_drop(s, a);
                    changed();
                } else {
                    edit_start(a, b[i].kind);
                }
                return y;
            }
            y += bh + gap;
        }
    }
    if (e != NULL) {
        const int step = A.step;
        const char to = e->kind;
        int i, n = 0;

        for (i = 0; i < ver()->nact; i++) {
            const Act *o = &s->act[ver()->act0 + i];

            n += o->kind == a->kind && o->t == a->t && worth(o);
        }
        if (n > 1 && to != 'w') {
            char b[48];

            snprintf(b, sizeof b, "Do the same for all %d", n);
            if (button(x, y, w, bh, b, 0)) {
                g_batch = 1;
                for (i = 0; i < ver()->nact; i++) {
                    Act *o = &s->act[ver()->act0 + i];

                    if (o->kind == a->kind && o->t == a->t && worth(o) && i != step) {
                        A.step = i;
                        edit_drop(s, o);
                        edit_start(o, to);
                    }
                }
                A.step = step;
                g_batch = 0;
                replay();
                return y;
            }
            y += bh + gap;
        }
    }
    if (SDL_GetTicks() - say_at < 4000u && say_at != 0u) {
        text_fit(x + U(6), y + U(2), w - U(12), C_WARN, say_text);
        y += U(24);
    }
    if (e != NULL && e->npts > 1 && (walks_in(e->kind) || e->kind == 'l' || e->kind == 'L') && A.step < ver()->nact) {
        /* its free end in view on a screen: it pops in or out there */
        const int first = end_seen(A.step, e);

        if (first >= 0) {
            char b[64];

            snprintf(b, sizeof b, "Seen on %s", k_view[first].name);
            text_fit(x + U(6), y + U(2), w - U(12), C_WARN, b);
            y += U(24);
            if (button(x, y, w, bh, "Extend past every screen", 0)) {
                int k;

                for (k = 0; k < 4 && e->npts < WALK_MAX && end_seen(A.step, e) >= 0 && end_extend(A.step, e); k++) {
                }
                if (end_seen(A.step, e) >= 0) {
                    say_at = SDL_GetTicks();
                    say_text = "No open way off screen";
                }
                changed();
                return y;
            }
            y += bh + gap;
        }
    }
    {
        const int left = fill_versions(0);

        if (left > 0) {
            char b[64];

            snprintf(b, sizeof b, "Same in the other versions (%d)", left);
            if (button(x, y, w, bh, b, 0)) {
                (void)fill_versions(1);
                return y;
            }
            y += bh + gap;
        }
    }
    if (s->ntrig > 0) {
        y += U(8);
        if (button(x, y, w, bh, A.copy >= 0 ? "Remove the trigger copy" : "Copy the trigger", 0)) {
            if (A.copy >= 0) {
                memmove(&s->copy[A.copy], &s->copy[A.copy + 1], (size_t)(s->ncopy - A.copy - 1) * sizeof s->copy[0]);
                s->ncopy--;
                A.copy = -1;
            } else if (s->ncopy < 8) {
                int k = ver()->trig < 0 ? 0 : ver()->trig;

                s->copy[s->ncopy].trig = k;
                s->copy[s->ncopy].dx = s->trig[k].w >= s->trig[k].h ? 0 : 3;
                s->copy[s->ncopy].dz = s->trig[k].w >= s->trig[k].h ? 3 : 0;
                A.copy = s->ncopy++;
            }
            A.copy_moved = 1;
            commit();
        }
        y += bh + gap;
    }
    return y + U(6);
}

static void draw_right(int x, int y, int w, int h)
{
    Scene *s = cur();
    Version *v = ver();
    char b[96];
    int i, ry, row = U(44), list_h, at = 0, count = 0, ver_tile = 0, ver_n = 0;

    ui_fill(&C, x, y, w, h, C_PANEL, 255);
    text_fit(x + U(16), y + U(10), w - U(24), C_TEXT, s->name);
    text_fit(x + U(16), y + U(32), w - U(24), C_MUTED, s->how);
    text_fit(x + U(16), y + U(54), w - U(24), s->guess || v->note[0] != '\0' ? C_WARN : C_MUTED,
             s->guess == 2 ? "Places are wrong in this scene" : s->guess ? "The player's place is a guess" : strcmp(v->note, "camera") == 0 ? "Some camera moves are not shown" : v->note);
    /* the versions: this tile's (the story's choices), and all */
    for (i = 0; i < s->nver; i++) {
        if (s->ver[i].px == v->px && s->ver[i].pz == v->pz) {
            ver_tile += i <= A.version;
            ver_n++;
        }
    }
    ry = y + U(80);
    if (button(x + U(10), ry, U(30), U(28), "<", 0)) {
        select_version((A.version + s->nver - 1) % s->nver);
        return;
    }
    if (button(x + w - U(40), ry, U(30), U(28), ">", 0)) {
        select_version((A.version + 1) % s->nver);
        return;
    }
    if (ver_n > 1) {
        snprintf(b, sizeof b, "Version %d of %d, way %d of %d", A.version + 1, s->nver, ver_tile, ver_n);
    } else {
        snprintf(b, sizeof b, "Version %d of %d", A.version + 1, s->nver);
    }
    text_fit(x + U(50), ry + U(5), w - U(100), C_TEXT, b);
    ry += U(38);
    list_h = h - (ry - y) - U(430);
    list_h = list_h < row ? row : list_h / row * row;
    for (i = 0; i < v->nact; i++) {
        count += worth(&s->act[v->act0 + i]);
    }
    if (hover(x, ry, w, list_h)) {
        A.first -= A.wheel;
    }
    if (A.show_step) {                  /* (a step chosen by the program: brought into the list) */
        int line = 0;

        for (i = 0; i < A.step; i++) {
            line += worth(&s->act[v->act0 + i]);
        }
        A.first = line - list_h / row / 2;
        A.show_step = 0;
    }
    A.first = A.first > count - list_h / row ? count - list_h / row : A.first;
    A.first = A.first < 0 ? 0 : A.first;
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];
        int py = ry + (at - A.first) * row, hv;
        if (!worth(a)) {
            continue;
        }
        at++;
        if (py < ry || py + row > ry + list_h) {
            continue;
        }
        hv = hover(x + U(10), py, w - U(20), row);
        ui_fill(&C, x + U(10), py, w - U(20), row - 2, i == A.step ? C_LINE : hv ? C_PANEL2 : C_PANEL, 255);
        ui_fill(&C, x + U(10), py, U(4), row - 2, act_done(s, a) ? C_GOOD : a->view[0] != '\0' ? C_WARN : C_LINE, 255);
        draw_face(a, x + U(18), py + U(4), U(36), row - U(8));
        act_text(a, b, sizeof b);
        text_fit(x + U(62), py + U(3), w - U(78), C_TEXT, b);
        if (a->view[0] != '\0') {
            snprintf(b, sizeof b, "%d:%02d, seen from %s", g_at[i] / 1800, g_at[i] / 30 % 60, a->view);
        } else {
            snprintf(b, sizeof b, "%d:%02d", g_at[i] / 1800, g_at[i] / 30 % 60);
        }
        text_fit(x + U(62), py + U(22), w - U(78), a->view[0] != '\0' && !act_done(s, a) ? C_WARN : C_MUTED, b);
        if (A.pressed && hv) {
            A.step = i;
            A.t = g_at[i];
            A.play = 0;
        }
    }
    ry = draw_actions(x + U(10), ry + list_h + U(8), w - U(20));
    if (ry + U(140) <= y + h) {
        text_fit(x + U(16), ry, w - U(24), C_MUTED, "Drag a green point: move it");
        text_fit(x + U(16), ry + U(22), w - U(24), C_MUTED, "Shift and click: add a point");
        text_fit(x + U(16), ry + U(44), w - U(24), C_MUTED, "Right click a point: remove it");
        text_fit(x + U(16), ry + U(66), w - U(24), C_MUTED, "Click a trigger tile: start there");
        text_fit(x + U(16), ry + U(88), w - U(24), C_MUTED, "Drag a trigger copy: move it");
        text_fit(x + U(16), ry + U(110), w - U(24), C_MUTED, "Ctrl+Z: undo, Ctrl+Y: redo");
    }
}

/* The player's way from the selected copy to the trigger, when the copy or the version changed. */
static void lead_refresh(void)
{
    static int scene = -1, version = -1, copy = -2, dx, dz;
    const Scene *s = cur();

    if (A.copy >= s->ncopy) {
        A.copy = s->ncopy - 1;
    }
    if (A.copy < 0 && s->ncopy > 0) {
        A.copy = 0;
    }
    if (scene == A.scene && version == A.version && copy == A.copy && !A.copy_moved
        && (A.copy < 0 || (dx == s->copy[A.copy].dx && dz == s->copy[A.copy].dz))) {
        return;
    }
    scene = A.scene;
    version = A.version;
    copy = A.copy;
    A.copy_moved = 0;
    g_nlead = 0;
    if (A.copy >= 0) {
        dx = s->copy[A.copy].dx;
        dz = s->copy[A.copy].dz;
        build((float)ver()->px * 16.0f + 8.0f, (float)ver()->pz * 16.0f + 8.0f);
        if (A.have && ver()->trig == s->copy[A.copy].trig) {
            g_nlead = same_way(ver()->px, ver()->pz, ver()->px + dx, ver()->pz + dz, g_lead);
        }
    }
}

/* Walkers that are the same people as ones who stand where they walk to (named one by one, by the scene's command that
 * removes them): joined unless something else was chosen.  Accumula Town, the two who walk over to the crowd. */
static const struct { int file, sn, obj; } k_joined[] = { { 794, 13, 9 }, { 794, 13, 12 } };

static void join_known(void)
{
    static int done[sizeof k_joined / sizeof k_joined[0]];
    const int step = A.step, undo = g_nundo;
    int i, k, made = 0;

    for (k = 0; k < (int)(sizeof k_joined / sizeof k_joined[0]); k++) {
        if (done[k] || cur()->file != k_joined[k].file || cur()->sn != k_joined[k].sn) {
            continue;
        }
        done[k] = 1;
        for (i = 0; i < ver()->nact; i++) {
            Act *a = &cur()->act[ver()->act0 + i];

            if (a->kind == 'D' && a->obj == k_joined[k].obj && edit_of(cur(), a) == NULL) {
                A.step = i;
                edit_start(a, 'j');
                made = 1;
            }
        }
    }
    A.step = step;
    while (made && g_nundo > undo) {    /* (not a change of the user's) */
        free(g_undo[--g_nundo].edit);
    }
}

static void frame(const char *shot)
{
    int lw, rw, cw, smh, th, bh, i;

    SDL_GetWindowSize(A.win, &A.W, &A.H);
    {
        int pw = 0, ph = 0;

        if (SDL_GetWindowSizeInPixels(A.win, &pw, &ph) && A.W > 0 && pw > 0 && ph > 0) {
            g_dens = (float)pw / (float)A.W;
            A.W = pw;
            A.H = ph;
        }
    }
    g_fk = A.H >= 1300 && A.W >= 2200 ? 3 : 2;
    g_u = g_fk == 3 ? 6 : A.W < 1300 || A.H < 760 ? 3 : 4;
    g_fk = g_u == 3 ? 1 : g_fk;
    ui_begin(&C, &A.canvas, A.W, A.H, 1);
    lead_refresh();
    if (A.have && A.built == A.scene + 1 && A.drag == 0) {
        static int met = -1;
        int made = 0;

        join_known();

        for (i = 0; i < ver()->nact; i++) {
            Act *a = &cur()->act[ver()->act0 + i];
            Edit *o = a->kind != 'N' && a->kind != 'C' ? edit_of(cur(), a) : NULL;
            int dx, dz;

            if (o != NULL && o->npts > 1 && strchr("lLdjJw", o->kind) != NULL) {
                moved_by(cur(), ver(), i, &dx, &dz);
                if (o->pts[0][0] != a->p[0].x + dx || o->pts[0][1] != a->p[0].z + dz) {
                    o->pts[0][0] = a->p[0].x + dx;
                    o->pts[0][1] = a->p[0].z + dz;
                    made = 1;
                }
            }
        }
        if (met != A.scene) {     /* (the map is there: the walks from moved spots can be found) */
            met = A.scene;
            walks_meet();
            made = 1;
        }
        for (i = 0; i < cur()->nedit; i++) {
            made |= straighten(&cur()->edit[i]);
        }
        if (made) {
            walks_write();
            saved_now();
        }
    }
    {
        /* the plans stand while nothing they come from changes */
        static u32 made;
        const Scene *s = cur();
        const u8 *b = (const u8 *)s->edit;
        u32 sum = 2166136261u;
        size_t k;

        (void)ver();
        for (k = 0; k < (size_t)s->nedit * sizeof *s->edit; k++) {
            sum = (sum ^ b[k]) * 16777619u;
        }
        sum = (sum ^ (u32)A.scene) * 16777619u;
        sum = (sum ^ (u32)A.version) * 16777619u;
        sum = (sum ^ (u32)(A.newer * 64 + A.screen + 1)) * 16777619u;
        sum = (sum ^ (u32)(A.have && A.built == A.scene + 1)) * 16777619u;
        sum = sum == 0u ? 1u : sum;
        if (sum != made || A.replan) {
            made = sum;
            A.replan = 0;
            for (i = 0; i < VIEWS; i++) {
                g_small[i].aspect = k_view[i].asp;
                (void)plan(cur(), ver(), A.newer, &g_small[i]);
            }
            g_plan.aspect = A.screen >= 0 ? k_view[A.screen].asp : 0.0f;
            A.len = plan(cur(), ver(), A.newer, &g_plan);
        }
    }
    lw = A.W * 18 / 100;
    lw = lw < U(220) ? U(220) : lw > U(290) ? U(290) : lw;
    rw = A.W * 22 / 100;
    rw = rw < U(270) ? U(270) : rw > U(340) ? U(340) : rw;
    cw = A.W - lw - rw;
    smh = small_height(cw);
    th = U(34);
    bh = A.H - smh - th - U(30);
    draw_big(lw, 0, cw, bh);
    draw_small(lw + U(10), bh + U(10), cw - U(20), smh);
    draw_time(lw + U(10), A.H - th - U(8), cw - U(20));
    draw_right(A.W - rw, 0, rw, A.H);
    draw_list(0, 0, lw, A.H);
    if (A.released) {
        if (A.drag > 0 && A.drag < 100) {
            changed();
        } else if (A.drag == 102) {
            commit();
        }
        A.drag = 0;
    }
    gpu_flush(shot);
}

static void pump(void)
{
    SDL_Event ev;

    A.pressed = A.released = A.rpressed = A.wheel = 0;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            A.quit = 1;
            break;
        case SDL_EVENT_MOUSE_MOTION:
            A.mx = (int)(ev.motion.x * g_dens);
            A.my = (int)(ev.motion.y * g_dens);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            A.mx = (int)(ev.button.x * g_dens);
            A.my = (int)(ev.button.y * g_dens);
            if (ev.button.button == SDL_BUTTON_LEFT) {
                A.down = ev.button.down;
                A.pressed |= ev.button.down;
                A.released |= !ev.button.down;
            } else if (ev.button.button == SDL_BUTTON_RIGHT && ev.button.down) {
                A.rpressed = 1;
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            A.wheel += ev.wheel.integer_y;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (ev.key.key == SDLK_DOWN || ev.key.key == SDLK_UP) {
                int d = ev.key.key == SDLK_DOWN ? 1 : g_ns - 1, i = A.scene, k;

                for (k = 0; k < g_ns; k++) {
                    i = (i + d) % g_ns;
                    if (listed(i)) {
                        select_scene(i);
                        break;
                    }
                }
            } else if ((ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0 && (ev.key.key == SDLK_Z || ev.key.key == SDLK_Y)) {
                if (ev.key.key == SDLK_Z && (ev.key.mod & SDL_KMOD_SHIFT) == 0) {
                    undo_step(g_undo, &g_nundo, g_redo, &g_nredo);
                } else {
                    undo_step(g_redo, &g_nredo, g_undo, &g_nundo);
                }
            } else if (ev.key.key == SDLK_SPACE) {
                if (A.play) {
                    A.play = 0;
                } else {
                    play_from(A.t >= total_len() - 1 ? -pre_roll() : A.t);
                }
            }
            break;
        default:
            break;
        }
    }
}

/* --script FILE (tests): press X Y | release X Y | move X Y | frames N | shot PATH | act KIND | step N | at T */
static void push_mouse(int type, int x, int y)
{
    SDL_Event ev;

    memset(&ev, 0, sizeof ev);
    ev.type = (Uint32)type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        ev.motion.x = (float)x;
        ev.motion.y = (float)y;
    } else {
        ev.button.button = SDL_BUTTON_LEFT;
        ev.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        ev.button.x = (float)x;
        ev.button.y = (float)y;
    }
    SDL_PushEvent(&ev);
}

static int preload_one(void);

/* ---- what the game does with the changes ----------------------------- */

static char (*g_out)[640];
static int g_nout;

static void out_line(const char *line)
{
    int i;

    for (i = 0; i < g_nout; i++) {
        if (strcmp(g_out[i], line) == 0) {
            return;
        }
    }
    g_out = (char (*)[640])realloc(g_out, (size_t)(g_nout + 1) * sizeof *g_out);
    if (g_out == NULL) {
        exit(1);
    }
    snprintf(g_out[g_nout++], sizeof *g_out, "%s", line);
}

static const char *out_points(const Edit *e)
{
    static char b[4][480];
    static int next;
    char *o = b[next = (next + 1) & 3];
    int k, n = 0;

    o[0] = '\0';
    for (k = 0; k < e->npts && n < 460; k++) {
        n += snprintf(o + n, 480u - (size_t)n, "%s%d,%d", k > 0 ? ";" : "", e->pts[k][0], e->pts[k][1]);
    }
    return o;
}

/* Every line: zone, script file, its CRC, script, then
 *   w command, character, its tile, pace, draw status, points: another way in place of the list's steps
 *   g command, character, its tile, the removal or move it walks on to, l j d J, pace, status, its own steps used (-1
 *     all), points: it walks on after its last step
 *   d command, character, its tile, kind, pace, status, points: the removal begins the walk
 *   p command, character, command, character: a removal and the arrival it is joined with
 *   t command, character, character: a removal joined with one that stands there
 *   e command, character, its tile, pace, status, hold, points: an arrival walks in
 *   a its first walk's command, character, its tile, pace, status, the first command of those who come in at that moment,
 *     the frames the walk only waits before its first step, the arrival's command, points: it comes in with that walk
 *   f command, character: an arrival is not seen before it flies
 *   i command, character, pace, status, facing, points: a move into view walks in
 *   j command, character, its tile, pace, status, points: a move is walked
 *   s character, its tile, spot */
static void export_rows(const char *path)
{
    const int keep = A.scene, keepv = A.version;
    FILE *fp;
    int k, v, i;

    g_nout = 0;
    for (k = 0; k < g_ns; k++) {
        Scene *q = &g_s[k];
        char at[96], b[640];
        static Plan p;

        if (q->nedit == 0 && q->ncopy == 0) {
            continue;
        }
        A.scene = k;
        snprintf(at, sizeof at, "%d\t%d\t%08x\t%d", q->zone, q->file, q->crc, q->sn);
        for (v = 0; v < q->nver; v++) {
            const Version *u = &q->ver[v];

            A.version = v;
            p.aspect = 0.0f;
            (void)plan(q, u, 1, &p);
            for (i = u->who0; i < u->who0 + u->nwho; i++) {
                const Edit *e = spot_of(q, &q->who[i]);

                if (e != NULL) {
                    snprintf(b, sizeof b, "%s\ts\t%d\t%d\t%d\t%d\t%d", at, e->obj, e->fx, e->fz, e->pts[0][0], e->pts[0][1]);
                    out_line(b);
                }
            }
            for (i = 0; i < u->nact; i++) {
                const Act *a = &q->act[u->act0 + i];
                const Edit *e = a->kind != 'C' ? edit_of(q, a) : NULL;
                int dx, dz, x, z, g;

                if (a->kind == 'C') {
                    continue;
                }
                moved_by(q, u, i, &dx, &dz);
                x = a->p[0].x + dx;
                z = a->p[0].z + dz;
                g = p.glue[i];
                if (a->kind == 'W') {
                    if (e != NULL && e->kind == 'w' && e->npts > 1) {
                        snprintf(b, sizeof b, "%s\tw\t%d\t%d\t%d\t%d\t%d\t%d\t%s", at, a->off, a->obj, x, z, p.step[i], p.speed[i],
                                 out_points(e));
                        out_line(b);
                    }
                    if (g >= 0) {
                        const Act *d = &q->act[u->act0 + g];
                        const Edit *o = edit_of(q, d);
                        int steps = -1;

                        if (o == NULL) {
                            continue;
                        }
                        if (p.len[g] == 0) {            /* (its own walk comes to the door) */
                            int f = p.from[g] - p.at[i], n, t = 0;

                            for (n = 1, steps = 0; n < a->n; n++) {
                                t += a->p[n].f;
                                steps += t <= f && (a->p[n].x != a->p[n - 1].x || a->p[n].z != a->p[n - 1].z);
                            }
                        }
                        snprintf(b, sizeof b, "%s\tg\t%d\t%d\t%d\t%d\t%d\t%c\t%d\t%d\t%d\t%s", at, a->off, a->obj, x, z, d->off,
                                 d->kind == 'J' ? 'J' : o->kind, p.step[g], p.speed[g], steps, out_points(o));
                        out_line(b);
                    }
                    continue;
                }
                if (a->kind == 'D' && p.pair[i] >= 0) {
                    const Act *o = &q->act[u->act0 + p.pair[i]];

                    snprintf(b, sizeof b, "%s\tp\t%d\t%d\t%d\t%d", at, a->off, a->obj, o->off, o->obj);
                    out_line(b);
                }
                if (a->kind == 'D' && p.twin[i] >= 0) {
                    snprintf(b, sizeof b, "%s\tt\t%d\t%d\t%d", at, a->off, a->obj, q->who[p.twin[i]].obj);
                    out_line(b);
                }
                if (e == NULL || e->kind == 'k') {
                    continue;
                }
                if (a->kind == 'D' && g < 0 && e->npts > 1) {
                    snprintf(b, sizeof b, "%s\td\t%d\t%d\t%d\t%d\t%c\t%d\t%d\t%s", at, a->off, a->obj, x, z, e->kind, p.step[i],
                             p.speed[i], out_points(e));
                } else if (a->kind == 'N' && flight_next(q, u, i) >= 0 && (e->kind == 'f' || e->kind == 'e')) {
                    snprintf(b, sizeof b, "%s\tf\t%d\t%d", at, a->off, a->obj);
                } else if (a->kind == 'N' && e->kind == 'e') {
                    /* the last of those that arrive at that moment holds the scene when one of them has no walk of its own */
                    int m, last = i, hold = 0;

                    for (m = 0; m < u->nact; m++) {
                        const Act *c = &q->act[u->act0 + m];

                        if (c->kind == 'N' && c->t == a->t) {
                            const Edit *ce = edit_of(q, c);

                            last = m > last ? m : last;
                            hold |= ce != NULL && ce->kind == 'e' && walk_beside(q, u, m, 1) < 0;
                        }
                    }
                    snprintf(b, sizeof b, "%s\te\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s", at, a->off, a->obj, a->p[0].x, a->p[0].z, p.step[i],
                             p.speed[i], hold && last == i, out_points(e));
                } else if (a->kind == 'N' && own_walk(q, u, i) >= 0) {
                    const int w = own_walk(q, u, i);
                    int m = 0;

                    while (q->act[u->act0 + m].t != q->act[u->act0 + w].t || comes_with(q, u, m) < 0) {
                        m++;
                    }
                    snprintf(b, sizeof b, "%s\ta\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s", at, q->act[u->act0 + w].off, a->obj, a->p[0].x,
                             a->p[0].z, p.step[i], p.speed[i], q->act[u->act0 + m].off, head_free(&q->act[u->act0 + w]), a->off, out_points(e));
                } else if (a->kind == 'J' && e->kind == 'e') {
                    snprintf(b, sizeof b, "%s\ti\t%d\t%d\t%d\t%d\t%d\t%s", at, a->off, a->obj, p.step[i], p.speed[i],
                             a->p[a->n - 1].dir, out_points(e));
                } else if (a->kind == 'J' && g < 0 && e->npts > 1) {
                    snprintf(b, sizeof b, "%s\tj\t%d\t%d\t%d\t%d\t%d\t%d\t%s", at, a->off, a->obj, x, z, p.step[i], p.speed[i],
                             out_points(e));
                } else {
                    continue;
                }
                out_line(b);
            }
        }
    }
    A.scene = keep;
    A.version = keepv;
    fp = fopen(path, "wb");
    for (i = 0; fp != NULL && i < g_nout; i++) {
        fprintf(fp, "%s\n", g_out[i]);
    }
    if (fp != NULL) {
        fclose(fp);
    }
    printf("exported %d lines\n", g_nout);
}

/* A file from before had arrivals "already there", standing in view until the scene moved them, where the player walked
 * into them before it started: now they come in with their own first walk, or as they appear when they have none. */
static void there_no_more(void)
{
    int k, i, n = 0;

    for (k = 0; k < g_ns; k++) {
        int v, old = 0;

        for (i = 0; i < g_s[k].nedit; i++) {
            old |= g_s[k].edit[i].kind == 'h';
        }
        if (!old) {
            continue;
        }
        select_scene(k);
        for (v = 0; v < cur()->nver; v++) {
            select_version(v);
            for (i = 0; i < ver()->nact; i++) {
                Act *a = &cur()->act[ver()->act0 + i];
                const Edit *e = a->kind != 'C' ? edit_of(cur(), a) : NULL;

                if (e == NULL || e->kind != 'h') {
                    continue;
                }
                edit_drop(cur(), a);
                frame(NULL);            /* (its place, its camera) */
                A.step = i;
                edit_start(a, a->kind == 'N' && walk_beside(cur(), ver(), i, 1) >= 0 ? 'a' : 'e');
                n++;
            }
        }
        for (v = 0; v < cur()->nver; v++) {     /* (one way serves every start tile, and each has its own camera) */
            select_version(v);
            frame(NULL);
            for (i = 0; i < ver()->nact; i++) {
                const Act *a = &cur()->act[ver()->act0 + i];
                Edit *e = a->kind == 'N' ? edit_of(cur(), a) : NULL;
                int m;

                for (m = 0; e != NULL && e->kind == 'a' && m < 4 && e->npts < WALK_MAX && end_seen(i, e) >= 0 && end_extend(i, e); m++) {
                    changed();
                }
            }
        }
        frame(NULL);
    }
    if (n > 0) {
        printf("%d arrivals that were already there come in now\n", n);
    }
    while (g_nundo > 0) {
        free(g_undo[--g_nundo].edit);
    }
}

static void run_script(const char *path)
{
    FILE *fp = fopen(path, "r");
    char line[512];

    while (fp != NULL && fgets(line, sizeof line, fp) != NULL) {
        char cmd[16] = "", arg[480] = "";
        int x = 0, y = 0;

        line[strcspn(line, "\r\n")] = '\0';
        sscanf(line, "%15s %479[^\n]", cmd, arg);
        sscanf(arg, "%d %d", &x, &y);
        if (strcmp(cmd, "press") == 0) {
            push_mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
        } else if (strcmp(cmd, "release") == 0) {
            push_mouse(SDL_EVENT_MOUSE_BUTTON_UP, x, y);
        } else if (strcmp(cmd, "move") == 0) {
            push_mouse(SDL_EVENT_MOUSE_MOTION, x, y);
        } else if (strcmp(cmd, "act") == 0 && act_sel() != NULL) {
            edit_start(act_sel(), arg[0]);
        } else if (strcmp(cmd, "step") == 0) {
            A.step = x;
        } else if (strcmp(cmd, "scrub") == 0) {
            /* the whole timeline in N frames: the mean and the longest frame */
            int k;
            double sum = 0.0, most = 0.0;

            for (k = 0; k < x; k++) {
                Uint64 t0 = SDL_GetPerformanceCounter();
                double ms;

                A.play = 0;
                A.t = -pre_roll() + (total_len() + pre_roll()) * k / x;
                pump();
                frame(NULL);
                ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
                sum += ms;
                most = ms > most ? ms : most;
            }
            printf("scrub: %.1f ms a frame, the longest %.1f ms\n", sum / (double)x, most);
            fflush(stdout);
        } else if (strcmp(cmd, "pick") == 0) {
            int k;

            for (k = 0; k < g_ns; k++) {        /* pick ZONE SCENE */
                if (g_s[k].zone == x && g_s[k].sn == y) {
                    select_scene(k);
                }
            }
        } else if (strcmp(cmd, "audit") == 0 && arg[0] != '\0') {
            /* audit KIND: the change on every removal (l) or arrival (e) to fix: which screens see its free end */
            int k, v, i, all = 0, bad = 0;

            for (k = 0; k < g_ns; k++) {
                if (!g_s[k].hidden) {
                    continue;
                }
                select_scene(k);
                for (v = 0; v < g_s[k].nver && v < 4; v++) {
                    select_version(v);
                    pump();
                    frame(NULL);
                    for (i = 0; i < ver()->nact; i++) {
                        Act *a = &cur()->act[ver()->act0 + i];
                        const Edit *e;
                        int seen;

                        if (a->kind != (arg[0] == 'e' ? 'N' : 'D') || a->view[0] == '\0') {
                            continue;
                        }
                        A.step = i;
                        edit_drop(cur(), a);
                        edit_start(a, arg[0]);
                        e = edit_of(cur(), a);
                        seen = e != NULL && e->kind == arg[0] ? end_seen(i, e) : 99;
                        all++;
                        if (seen >= 0) {
                            bad++;
                            printf("%s file %d scene %d version %d step %d: %s (%d points)\n", g_s[k].name, g_s[k].file, g_s[k].sn, v, i,
                                   seen == 99 ? "no change" : k_view[seen].name, e != NULL ? e->npts : 0);
                        }
                        edit_drop(cur(), a);
                        changed();
                        pump();
                    }
                }
            }
            printf("audit %s: %d of %d still seen\n", arg, bad, all);
        } else if (strcmp(cmd, "export") == 0) {
            export_rows(arg);
        } else if (strcmp(cmd, "fill") == 0) {
            const int n = fill_versions(1);

            printf("filled %d, left %d\n", n, fill_versions(0));
        } else if (strcmp(cmd, "preload") == 0) {
            while (preload_one()) {
            }
        } else if (strcmp(cmd, "walks") == 0 && A.step >= 0) {
            int k;

            for (k = 0; k < VIEWS; k++) {
                printf("%s: %d tiles walked, scene %d frames\n", k_view[k].name, g_small[k].len[A.step] / g_small[k].step[A.step],
                       g_small[k].total);
            }
            fflush(stdout);
        } else if (strcmp(cmd, "all") == 0 && act_sel() != NULL) {      /* all KIND: to every act of the moment */
            const Act *a = act_sel();
            const int step = A.step;
            int k;

            for (k = 0; k < ver()->nact; k++) {
                Act *o = &cur()->act[ver()->act0 + k];

                if (o->kind == a->kind && o->t == a->t && worth(o)) {
                    A.step = k;
                    edit_start(o, arg[0]);
                }
            }
            A.step = step;
        } else if (strcmp(cmd, "shift") == 0) {
            SDL_SetModState(x != 0 ? SDL_KMOD_LSHIFT : SDL_KMOD_NONE);
        } else if (strcmp(cmd, "blink") == 0) {
            /* every changed arrival, frame by frame: the frames it is not there between two it is */
            static Stand st[PEOPLE];
            int t, k, m;

            (void)plan(cur(), ver(), 1, &g_plan);
            for (k = 0; k < ver()->nact; k++) {
                const Act *q = &cur()->act[ver()->act0 + k];
                const Edit *o = edit_of(cur(), q);
                int was = 0, gap = 0;

                if (o == NULL || !walks_in(o->kind)) {
                    continue;
                }
                for (t = -PRE_ROLL; t < g_at[k] + 200; t++) {
                    int n = stand_all(cur(), ver(), t, 1, &g_plan, NULL, 0, st), on = 0;

                    for (m = 0; m < n; m++) {
                        on |= st[m].obj == q->obj && st[m].on;
                    }
                    gap += was && !on;
                    was |= on;
                }
                printf("%s %d: %c %d missing %d frames after it was first there\n", cur()->name, cur()->sn, o->kind, q->obj, gap);
            }
            fflush(stdout);
        } else if (strcmp(cmd, "undo") == 0) {
            undo_step(g_undo, &g_nundo, g_redo, &g_nredo);
        } else if (strcmp(cmd, "redo") == 0) {
            undo_step(g_redo, &g_nredo, g_undo, &g_nundo);
        } else if (strcmp(cmd, "state") == 0) {
            int k;

            printf("%s: t %d playing %d, undo %d redo %d, %d changes", arg, A.t, A.play, g_nundo, g_nredo, cur()->nedit);
            for (k = 0; k < cur()->nedit; k++) {
                printf(" [%c %d, %d points, ends %d,%d]", cur()->edit[k].kind, cur()->edit[k].obj, cur()->edit[k].npts,
                       cur()->edit[k].npts > 0 ? cur()->edit[k].pts[cur()->edit[k].npts - 1][0] : 0,
                       cur()->edit[k].npts > 0 ? cur()->edit[k].pts[cur()->edit[k].npts - 1][1] : 0);
            }
            printf("\n");
            fflush(stdout);
        } else if (strcmp(cmd, "keyz") == 0) {
            SDL_Event ke;

            memset(&ke, 0, sizeof ke);
            ke.type = SDL_EVENT_KEY_DOWN;
            ke.key.key = SDLK_Z;
            ke.key.mod = SDL_KMOD_LCTRL;
            SDL_PushEvent(&ke);
        } else if (strcmp(cmd, "part") == 0) {      /* part PERCENT of the scene */
            A.play = 0;
            A.t = A.len * x / 100;
        } else if (strcmp(cmd, "at") == 0) {
            A.play = 0;
            A.t = x;
        }
        pump();
        frame(strcmp(cmd, "shot") == 0 ? arg : NULL);
    }
    if (fp != NULL) {
        fclose(fp);
    }
}

/* One map area the scene comes to and that is not built yet; 0: none is left. */
static int preload_one(void)
{
    const Version *v = ver();
    int i, k, used = A.have;

    if (!A.have || A.built != A.scene + 1) {
        return 0;
    }
    for (k = 0; k < PLACES; k++) {
        used += g_place[k].have;
    }
    for (i = 0; i < v->nact && used <= PLACES; i++) {
        const Act *a = &cur()->act[v->act0 + i];
        const float x = (float)a->px * 16.0f + 8.0f, z = (float)a->pz * 16.0f + 8.0f, bx = A.bx, bz = A.bz;
        int there = fabsf(x - A.bx) < 320.0f && fabsf(z - A.bz) < 320.0f;

        for (k = 0; k < PLACES; k++) {
            there |= g_place[k].have && fabsf(x - g_place[k].bx) < 320.0f && fabsf(z - g_place[k].bz) < 320.0f;
        }
        if (!there) {
            build(x, z);
            build(bx, bz);      /* (back to where the picture is) */
            return 1;
        }
    }
    return 0;
}

static void usage(void)
{
    printf("usage: eidos_scenes [--data-root PATH] [--scenes FILE] [--walks FILE] [--scene N] [--shot PATH]\n");
}

int main(int argc, char **argv)
{
    BwSetupRequest setup;
    char data_root[BW_SETUP_PATH_MAX], scenes[1024] = "";
    const char *shot = NULL, *base, *script = NULL;
    int status = 0, i, at = -9999, asked = 0, first = -1, win_w = 1680, win_h = 960;

    eidos_settings_load();
    memset(&setup, 0, sizeof setup);
    A.screen = -1;
    A.copy = -1;
    argv = bw_os_utf8_argv(&argc, argv);
    for (i = 1; i < argc; i++) {
        int used = bw_setup_parse_arg(&setup, argc, argv, &i);

        if (used > 0) {
            continue;
        }
        if (used != 0 || i + 1 >= argc) {
            usage();
            return 2;
        } else if (strcmp(argv[i], "--scenes") == 0) {
            snprintf(scenes, sizeof scenes, "%s", argv[++i]);
        } else if (strcmp(argv[i], "--walks") == 0) {
            snprintf(g_walks, sizeof g_walks, "%s", argv[++i]);
        } else if (strcmp(argv[i], "--scene") == 0) {
            first = atoi(argv[++i]);
            asked = 1;
        } else if (strcmp(argv[i], "--screen") == 0) {
            A.screen = atoi(argv[++i]) % VIEWS;
        } else if (strcmp(argv[i], "--size") == 0) {
            (void)sscanf(argv[++i], "%dx%d", &win_w, &win_h);
        } else if (strcmp(argv[i], "--at") == 0) {
            at = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--shot") == 0) {
            shot = argv[++i];
        } else if (strcmp(argv[i], "--script") == 0) {
            script = argv[++i];
        } else {
            usage();
            return 2;
        }
    }
    base = SDL_GetBasePath();
    if (scenes[0] == '\0') {
        snprintf(scenes, sizeof scenes, "%sscenes.tsv", base != NULL ? base : "");
    }
    if (g_walks[0] == '\0') {
        snprintf(g_walks, sizeof g_walks, "%sscene_walks.tsv", base != NULL ? base : "");
    }
    if (scenes_read(scenes) != 0) {
        fprintf(stderr, "eidos_scenes: no scenes in %s\n", scenes);
        return 1;
    }
    for (i = 0; i < g_ns; i++) {
        int k;

        for (k = 0; k < g_s[i].nver; k++) {
            if (g_s[i].ver[k].nact > (int)(sizeof g_at / sizeof g_at[0])) {
                fprintf(stderr, "eidos_scenes: a scene of %s is too long\n", g_s[i].name);
                return 1;
            }
        }
    }
    walks_read();
    {                                   /* changes made outside, laid beside the file: taken in once */
        char add[1100], done[1100];
        FILE *fp;

        snprintf(add, sizeof add, "%s.add", g_walks);
        snprintf(done, sizeof done, "%s.added", g_walks);
        fp = fopen(add, "rb");
        if (fp != NULL) {
            fclose(fp);
            walks_merge(add);
            walks_write();
            remove(done);
            rename(add, done);
        }
    }
    for (i = 0; i < g_ns; i++) {
        share(i, 1);
    }
    if (!eidos_firstrun(&setup, data_root, sizeof data_root, &status)) {
        return status;
    }
    bw_set_data_root(data_root);
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "eidos_scenes: %s\n", SDL_GetError());
        return 1;
    }
    A.win = SDL_CreateWindow("eidos scenes", win_w, win_h,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
                             | (shot != NULL || script != NULL ? SDL_WINDOW_HIDDEN : SDL_WINDOW_MAXIMIZED));
    A.gl = A.win != NULL ? eidos_gl_create(A.win) : NULL;
    if (A.gl == NULL) {
        fprintf(stderr, "eidos_scenes: no OpenGL 3.3: %s\n", SDL_GetError());
        return 1;
    }
    A.zoom = 1.5f;
    A.newer = 1;
    for (i = 0; first < 0 && i < g_ns; i++) {
        first = g_s[i].hidden ? i : -1;
    }
    {
        int was[4];                     /* (the scene changed last stays that) */

        memcpy(was, g_changed, sizeof was);
        there_no_more();
        if (memcmp(was, g_changed, sizeof was) != 0) {
            memcpy(g_changed, was, sizeof was);
            walks_write();
        }
    }
    {
        int last = -1;

        for (i = 0; !asked && g_changed[0] >= 0 && i < g_ns; i++) {
            if (g_s[i].file == g_changed[0] && g_s[i].sn == g_changed[1]) {
                last = i;
            }
        }
        select_scene(last >= 0 ? last : first < 0 ? 0 : first);
        if (last >= 0) {
            if (g_changed[2] > 0 && g_changed[2] < cur()->nver) {
                select_version(g_changed[2]);
            }
            if (g_changed[3] >= 0 && g_changed[3] < ver()->nact) {
                A.step = g_changed[3];
                A.t = g_at[A.step];
            }
            A.filter = cur()->hidden ? 0 : 1;
            A.show_scene = 1;
        }
    }
    if (at != -9999) {
        A.t = at;
    }
    if (shot != NULL || script != NULL) {
        frame(NULL);
        if (script != NULL) {
            run_script(script);
        }
        if (shot != NULL) {
            frame(shot);
        }
        return 0;
    }
    while (!A.quit) {
        if (!A.play) {
            if (!SDL_WaitEventTimeout(NULL, 200)) {     /* (an event is left in the queue, in its order) */
                (void)preload_one();
            }
        }
        pump();
        frame(NULL);
    }
    return 0;
}
