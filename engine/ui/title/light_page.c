/*
 * engine/ui/title/light_page.c -- the shadow style and the Glow switch, asked
 * once after the style (light_page.h).
 */

#include "title.h"
#include "light_page.h"
#include "fine.h"
#include "../core/core.h"
#include "../../avatar/avatar.h"
#include "../../g3d/hw3d.h"
#include "plat_thread.h"

#define LOOKS    WORLD_LOOKS
#define FIGURES  (2 + 2 * WORLD_FIGHTS + WORLD_LAMPS)    /* the two on the field, the battles', the ones with a flame */
#define STEPS    45             /* the pictures of the sun's way: a quarter of an hour each */
#define FIELD_ON 420            /* the frames the field shows, then each battle ... */
#define FIGHT_ON 240
#define LAMP_ON  240            /* ... and each one with a flame */
#define FADE     14             /* ... and those of a change */
#define PATIENCE 120            /* frames a picture of the game may take to load */

extern int bw_battle_beside(void (*fn)(void *arg), void *arg) TT_WEAK;
extern int g3d_hw_gpu_draws(u32 snap_mask) TT_WEAK;
/* sdk/battle_shade.c: the setting Glow, of a program that has it */
extern int  eidos_shade_glow(void) TT_WEAK;
extern void eidos_shade_glow_set(int on) TT_WEAK;

typedef struct Job {
    WorldLight k;
    int (*run)(WorldLight *k);
    void (*drop)(WorldLight *k);
    int done, left;             /* left: nobody waits for it any more (both under the shared lock) */
} Job;

/* A picture as it is on the page now, and what it was made of. */
typedef struct Made {
    u32 *px;
    const void *a, *b, *over;
    int t, fade;
} Made;

static struct {
    int open, look, glow;       /* glow -1: no switch */
    int w, h, lw, lh;           /* the pictures' sizes: a card's, the lamp's */
    Job *job;
    int none, waited;
    WorldCardFigure got[FIGURES];   /* the game's pictures, until the job has them */
    int loaded;
    int shown, t, len, since, came;     /* the three on show, the way there from those before, in frames */
    int page, clock, fade;      /* what is on show, 0 the field, from 1 the battles; for how long; frames of the change to the next */
    int flame, flame_clock, flame_fade;     /* the same of the ones with a flame, from 0 */
    int battles, glows;         /* how many there are by now */
    int lamp_t;                 /* 0 off to FADE on */
    Made face[LOOKS], lamp;
} g;

/* ---- the pictures, made beside the game ---- */

static void job_free(Job *q)
{
    q->drop(&q->k);
    free(q);
}

static void job_main(void *arg)
{
    Job *q = (Job *)arg;
    int left;

    (void)q->run(&q->k);
    bw_shared_lock();
    q->done = 1;
    left = q->left;
    bw_shared_unlock();
    if (left) {
        job_free(q);
    }
}

static void pictures_drop(void)
{
    Job *q = g.job;
    int i, done;

    g.job = NULL;
    g.none = g.waited = g.shown = g.page = g.clock = g.fade = g.flame = g.flame_clock = g.flame_fade = g.battles = g.glows = 0;
    for (i = 0; i < FIGURES; i++) {
        free(g.got[i].rgba);
    }
    memset(g.got, 0, sizeof g.got);
    g.loaded = 0;
    for (i = 0; i < LOOKS; i++) {
        free(g.face[i].px);
    }
    free(g.lamp.px);
    memset(g.face, 0, sizeof g.face);
    memset(&g.lamp, 0, sizeof g.lamp);
    if (q == NULL) {
        return;
    }
    bw_shared_lock();
    done = q->done;
    q->left = 1;
    q->k.stop = 1;
    bw_shared_unlock();
    if (done) {
        job_free(q);
    }
}

static WorldCardFigure figure_of(const UiImage *im, int species, int back)
{
    WorldCardFigure f = { 0 };

    if (im != NULL && im->rgba != NULL && (f.rgba = (u8 *)malloc((size_t)im->w * (size_t)im->h * 4u)) != NULL) {
        memcpy(f.rgba, im->rgba, (size_t)im->w * (size_t)im->h * 4u);
        f.w = im->w;
        f.h = im->h;
        f.species = species;
        f.back = back;
    }
    return f;
}

static const UiImage *walker(int girl, int dir)
{
    AvatarLook plain;

    memset(&plain, 0, sizeof plain);
    plain.body = (u8)girl;
    return ui_overworld_look(&plain, dir, -1);
}

static const UiImage *mon(int species, int back, u32 tick, int *ground)
{
    return species != 0 ? ui_mon_front_at((u16)species, back ? UI_MON_BACK : 0, tick, ground) : NULL;
}

/* The picture i of all, NULL when it is not loaded yet; *species, *back: whose. */
static const UiImage *picture(const UiLightSample *s, int i, int *species, int *back, unsigned *tick, int *ground)
{
    static const int dir[4] = { 1, 2, 0, 3 };

    *species = *back = 0;
    *tick = 0;
    *ground = 0;
    if (i < 2) {
        return i == 0 ? walker(s->girl, dir[(s->facing / 90) & 3]) : walker(!s->girl, s->other_dir);
    }
    i -= 2;
    if (i < 2 * WORLD_FIGHTS) {
        *back = !(i & 1);
        *species = *back ? s->fight[i / 2].own : s->fight[i / 2].foe;
    } else {
        *species = g.glow >= 0 && g.lw > 0 ? s->lamp[i - 2 * WORLD_FIGHTS].foe : 0;
        *tick = s->lamp[i - 2 * WORLD_FIGHTS].tick;
    }
    return mon(*species, *back, *tick, ground);
}

static WorldFight fight_of(const UiLightFight *f, WorldCardFigure *own, WorldCardFigure *foe)
{
    WorldFight w = { 0 };

    w.zone = (unsigned)f->zone;
    w.x = f->x;
    w.z = f->z;
    w.facing = f->facing;
    w.sun = f->sun;
    w.foe = *foe;
    foe->rgba = NULL;
    if (own != NULL) {
        w.own = *own;
        own->rgba = NULL;
    }
    return w;
}

/* The game's own pictures first, a few a frame, each copied as it comes; then the job. */
static void job_ask(const UiLightSample *s)
{
    int i, species, back, ground;
    unsigned tick;
    Job *q;

    for (i = 0; i < 3 && g.loaded < FIGURES; i++) {
        const UiImage *im = picture(s, g.loaded, &species, &back, &tick, &ground);

        if (im == NULL && (g.loaded < 2 || species != 0) && ++g.waited < PATIENCE) {
            return;
        }
        g.got[g.loaded] = figure_of(im, species, back);
        g.got[g.loaded].ground = ground;
        g.got[g.loaded++].tick = tick;
        g.waited = 0;
    }
    if (g.loaded < FIGURES) {
        return;
    }
    if (bw_battle_beside == NULL || !bw_thread_beside() || (q = (Job *)calloc(1, sizeof *q)) == NULL) {
        g.none = 1;
        return;
    }
    q->run = s->run;
    q->drop = s->drop;
    q->k.zone = (unsigned)s->zone;
    q->k.px = s->px;
    q->k.pz = s->pz;
    for (i = 0; i < WORLD_FIGHTS; i++) {
        WorldCardFigure *const f = &g.got[2 + 2 * i];

        if (f[0].rgba != NULL && f[1].rgba != NULL) {
            q->k.fight[q->k.n_fight++] = fight_of(&s->fight[i], &f[0], &f[1]);
        }
    }
    for (i = 0; i < WORLD_LAMPS; i++) {
        WorldCardFigure *const f = &g.got[2 + 2 * WORLD_FIGHTS + i];

        if (f->rgba != NULL) {
            q->k.lamp[q->k.n_lamp++] = fight_of(&s->lamp[i], NULL, f);
        }
    }
    q->k.other_x = s->other_x;
    q->k.other_z = s->other_z;
    q->k.season = s->season;
    q->k.from = s->from;
    q->k.to = s->to;
    q->k.steps = STEPS;
    q->k.tall = s->tall;
    q->k.w = g.w;
    q->k.h = g.h;
    q->k.glow_w = g.lw;
    q->k.glow_h = g.lh;
    q->k.hero = g.got[0];
    q->k.other = g.got[1];
    g.got[0].rgba = g.got[1].rgba = NULL;
    if (!bw_battle_beside(job_main, q)) {
        job_free(q);                    /* (a map is being built: the pictures are asked for again) */
        g.loaded = 0;
        return;
    }
    g.job = q;
}

/* ---- the frame's clock ---- */

static void sun_step(int made, int step)
{
    WorldLight *k = &g.job->k;

    g.since++;
    if (made > g.shown && g.came == 0) {
        g.came = g.since;               /* (so long three pictures take here) */
    }
    if (g.shown > 0 && g.t < g.len) {
        g.t++;
    }
    if (made > g.shown && (g.shown == 0 || g.t >= g.len)) {
        g.len = g.shown == 0 ? 0 : ui_clamp(g.came * 5 / 4, 24, 120);
        g.t = 0;
        g.shown = made;
        g.since = g.came = 0;
        bw_shared_lock();
        k->taken = made;                /* the next three are made on the way to these */
        k->again = step == k->steps - 1;
        bw_shared_unlock();
    }
}

static int page_after(void)
{
    return g.page < g.battles ? g.page + 1 : 0;
}

static void clock_step(void)
{
    WorldLight *k = &g.job->k;
    int made, step;

    bw_shared_lock();
    made = k->made;
    step = k->step;
    g.battles = k->battles;
    g.glows = k->glows;
    bw_shared_unlock();
    if (g.page == 0 && g.fade == 0) {
        sun_step(made, step);
    }
    if (g.shown > 0) {
        g.clock++;
        if (g.fade > 0 && ++g.fade > FADE) {
            g.fade = 0;
            g.page = page_after();
            g.clock = 0;
        } else if (g.fade == 0 && page_after() != g.page && g.clock >= (g.page > 0 ? FIGHT_ON : FIELD_ON)) {
            g.fade = 1;
        }
    }
    if (g.glows > 0) {
        g.lamp_t = ui_clamp(g.lamp_t + (g.glow > 0 ? 1 : -1), 0, FADE);
        g.flame_clock++;
        if (g.flame_fade > 0 && ++g.flame_fade > FADE) {
            g.flame_fade = 0;
            g.flame = (g.flame + 1) % g.glows;
            g.flame_clock = 0;
        } else if (g.flame_fade == 0 && g.glows > 1 && g.flame_clock >= LAMP_ON) {
            g.flame_fade = 1;
        }
    }
}

/* `t` of 256 of the way from a to b, opaque both; sixteen at a time, for the compiler's wide registers. */
#if defined(__i386__)
__attribute__((target("sse2"), force_align_arg_pointer))     /* (a game's own code may call with the stack at any 4) */
#endif
static void mix(u8 *out, const u8 *a, const u8 *b, int n, int t)
{
    const u16 s = (u16)(256 - t), u = (u16)t;
    int i = 0;
#if defined(__wasm__)
    /* (no wide registers there: two pixels in one number, every other byte with room for its product) */
    const unsigned long long m = 0x00FF00FF00FF00FFull;

    for (; i + 2 <= n; i += 2) {
        unsigned long long p, q;

        memcpy(&p, a + 4 * i, 8);
        memcpy(&q, b + 4 * i, 8);
        p = (((p & m) * s + (q & m) * u) >> 8 & m) | (((p >> 8 & m) * s + (q >> 8 & m) * u) & ~m) | 0xFF000000FF000000ull;
        memcpy(out + 4 * i, &p, 8);
    }
#endif
    for (; i + 16 <= n; i += 16) {
        int j;
        u8 to[64];

        for (j = 0; j < 64; j++) {
            to[j] = (u8)((u16)((u16)(a[4 * i + j] * s) + (u16)(b[4 * i + j] * u)) >> 8);
        }
        memcpy(out + 4 * i, to, sizeof to);
    }
    for (i *= 4; i < 4 * n; i++) {
        out[i] = (u8)((a[i] * s + b[i] * u) >> 8);
    }
    for (i = 3; i < 4 * n; i += 4) {
        out[i] = 255;
    }
}

/* The way from a to b, `t` of 256, and from that to `over`, `fade` of FADE.  Drawn again only when something moved. */
static const u8 *mixed(Made *m, const u8 *a, const u8 *b, int t, const u8 *over, int fade, int n)
{
    if (fade == 0 && (t >= 256 || a == b)) {
        return b;
    }
    if (m->px == NULL && (m->px = (u32 *)malloc((size_t)n * 4u)) == NULL) {
        return b;
    }
    if (m->a != a || m->b != b || m->over != over || m->t != t || m->fade != fade) {
        mix((u8 *)m->px, a, b, n, t);
        if (fade > 0) {
            mix((u8 *)m->px, (const u8 *)m->px, over, n, 256 * fade / FADE);
        }
        m->a = a;
        m->b = b;
        m->over = over;
        m->t = t;
        m->fade = fade;
    }
    return (const u8 *)m->px;
}

static int card_draw(EidosUiCtx *c, int look, int x, int y)
{
    const WorldLight *k = g.job != NULL ? &g.job->k : NULL;
    UiImage im = { g.w, g.h, NULL };
    const u8 *a, *b;
    const int next = page_after();
    int t = 256;

    if (k == NULL || g.shown == 0) {
        return 0;
    }
    b = k->field[g.shown % WORLD_KEPT][look];
    a = g.shown > 1 ? k->field[(g.shown - 1) % WORLD_KEPT][look] : b;
    if (g.len > 0) {
        t = 256 * g.t / g.len;
    }
    if (g.page == 0) {
        im.rgba = mixed(&g.face[look], a, b, t, g.battles > 0 ? k->battle[0][look] : NULL, g.fade, g.w * g.h);
    } else if (g.fade == 0) {
        im.rgba = k->battle[g.page - 1][look];
    } else if (next == 0) {
        im.rgba = mixed(&g.face[look], a, b, t, k->battle[g.page - 1][look], FADE - g.fade, g.w * g.h);
    } else {
        a = k->battle[g.page - 1][look];
        im.rgba = mixed(&g.face[look], a, a, 256, k->battle[next - 1][look], g.fade, g.w * g.h);
    }
    fx_image(c, (float)x, (float)y, &im, 1, 255, 0, 0);
    return 1;
}

static int lamp_draw(EidosUiCtx *c, int x, int y)
{
    const WorldLight *k = g.job != NULL ? &g.job->k : NULL;
    UiImage im = { g.lw, g.lh, NULL };

    if (k == NULL || g.glows == 0) {
        return 0;
    }
    im.rgba = mixed(&g.lamp, k->glow[g.flame][0], g.lamp_t == 0 ? k->glow[g.flame][0] : k->glow[g.flame][1], 256 * g.lamp_t / FADE,
                    k->glow[(g.flame + 1) % g.glows][g.glow > 0], g.flame_fade, g.lw * g.lh);
    fx_image(c, (float)x, (float)y, &im, 1, 255, 0, 0);
    return 1;
}

/* ---- the page ---- */

static const char *const k_name[LOOKS] = { "Soft", "Sharp", "Original" };

int light_page_up(void)
{
    return g.open;
}

int light_page_begin(void)
{
    const UiLightSample *s = eidos_ui_game_light_sample != NULL ? eidos_ui_game_light_sample() : NULL;

    if (eidos_settings_light_shadows()) {       /* (the game's own are the ones for that GPU: Settings has the others) */
        return 0;
    }
    if (s == NULL || g3d_hw_gpu_draws == NULL || !g3d_hw_gpu_draws(G3D_SNAP_SUN)) {
        return 0;
    }
    memset(&g, 0, sizeof g);
    g.open = 1;
    g.look = ui_clamp(eidos_settings_get(EIDOS_OPT_SHADOWS), 0, LOOKS - 1);
    g.glow = eidos_shade_glow != NULL && eidos_shade_glow_set != NULL ? eidos_shade_glow() != 0 : -1;
    g.lamp_t = g.glow > 0 ? FADE : 0;
    return 1;
}

void light_page_close(void)
{
    if (g.open) {
        pictures_drop();
        g.open = 0;
    }
}

int light_page_now(const char **name, int *glow)
{
    *name = k_name[g.look];
    *glow = g.glow;
    return g.look;
}

static void look_set(int look)
{
    if (look != g.look) {
        g.look = look;
        eidos_ui_sound(0x548);
    }
}

/* As under the style cards: which of n is on show. */
static void dots(EidosUiCtx *c, int mid, int y, int n, int now)
{
    int i;

    for (i = 0; i < n && n > 1; i++) {
        ui_fill(c, mid - (8 * n - 4) / 2 + 8 * i, y, 4, 4, UI_RAW(i == now ? 0xFFFFFFu : 0x5A6070u), 255);
    }
}

static void frame_line(EidosUiCtx *c, int x, int y, int w, int h, int t, u32 rgb)
{
    ui_fill(c, x - t, y - t, w + 2 * t, t, rgb, 255);
    ui_fill(c, x - t, y + h, w + 2 * t, t, rgb, 255);
    ui_fill(c, x - t, y, t, h, rgb, 255);
    ui_fill(c, x + w, y, t, h, rgb, 255);
}

/* The switch, as a row as wide as the cards with its picture at the left.  1: it was pressed. */
static int glow_row(EidosUiCtx *c, int x, int y, int w, int lw, int lh)
{
    const EidosUiRect r = { x, y, w, lh };
    const int st = eidos_ui_hit(r), tx = x + lw + 12;
    const char *on = ui_tr(g.glow > 0 ? "On" : "Off");
    const char *say[2] = { ui_tr("Flames and lamps light up the Pok\xC3\xA9mon"), ui_tr("that carries them. Clearest at night.") };
    int i, n = 0, sx;

    if (st & EIDOS_UI_HOVER) {
        frame_line(c, x, y, w, lh, 1, UI_RAW(0x8A90A0u));
    }
    ui_fill(c, x, y, w, lh, UI_RAW(0x0A0C10u), 255);
    if (!lamp_draw(c, x, y)) {
        ui_fill(c, x, y, lw, lh, UI_RAW(0x161B24u), 255);
    }
    ui_text(c, tx, y + 10, ui_tr("Glow"), UI_RAW(0xFFFFFFu), (s32)UI_RAW(0x000000u), UI_FONT_LARGE, 1);
    sx = tx + ui_text_w(ui_tr("Glow"), UI_FONT_LARGE) + 14;
    ui_toggle(c, sx, y + 12, g.glow > 0, UI_CYAN);
    ui_text(c, sx + 30, y + 10, on, UI_RAW(g.glow > 0 ? 0xFFFFFFu : 0x9AA0AEu), (s32)UI_RAW(0x000000u), UI_FONT_LARGE, 1);
    for (i = 0; i < 2; i++) {
        n += ui_text_wrapped(c, tx, y + 34 + 13 * n, x + w - tx - 6, 13, 2, say[i], UI_RAW(0xAAB0BEu), -1, UI_FONT_SMALL);
    }
    return (st & EIDOS_UI_CLICK) != 0;
}

int light_page_screen(EidosUiCtx *c, const EidosUiFrame *in, int W, int H, u32 k, int ready)
{
    const UiLightSample *s = eidos_ui_game_light_sample();
    const char *head = ui_tr("Choose the shadows"), *sub = ui_tr("You can change this later in Settings, under Display.");
    const int bar = ui_bar_h(c), fine = fx_px(c, 1), gap = 8, m = W >= 560 ? 14 : 8;
    const int cw = (W - 2 * m - 2 * gap) / 3, chh = cw * 9 / 16, wide = 3 * cw + 2 * gap;
    int lh = g.glow >= 0 ? ui_clamp(H - bar - (52 + chh + 20 + 14) - 6, 48, 84) : 0, lw = lh * 16 / 9;
    const int over = title_has_scene(), plate = over ? 37 : 52;
    const int block = plate + chh + 20 + (lh > 0 ? 14 + lh : 0);
    const int top = ui_max((H - bar - block) / 2, 0) + plate;
    const char *hp[8];
    u32 hk[4];
    int i, hn = 0, act = -1, swap = 0, rc = LIGHT_PAGE_UP;

    if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        look_set((g.look + ((k & BW_KEY_LEFT) ? LOOKS - 1 : 1)) % LOOKS);
    }
    {
        const int w = cw * fx_sub(c) / fine, h = chh * fx_sub(c) / fine;
        const int lpw = lw * fx_sub(c) / fine, lph = lh * fx_sub(c) / fine;

        if (g.w != w || g.h != h || g.lw != lpw || g.lh != lph) {
            pictures_drop();            /* (the window has another size) */
            g.w = w;
            g.h = h;
            g.lw = lpw;
            g.lh = lph;
        }
        if (g.job == NULL && !g.none) {
            job_ask(s);
        }
        if (g.job != NULL) {
            clock_step();
        }
    }
    if (over) {
        ui_fill(c, 0, 0, W, H, UI_RAW(0x000000u), title_dim(150));
    } else {
        title_backdrop_dim(c, W, H, (int)in->frame, title_dim(150));
    }
    if (over) {
        title_heading(c, m, top - 5, wide, head, sub);
    } else {
        ui_text(c, (W - ui_text_w(head, UI_FONT_LARGE) * 2) / 2, top - 52, head, UI_RAW(0xFFFFFFu), (s32)UI_RAW(0x101014u),
                UI_FONT_LARGE, 2);
        ui_text(c, (W - ui_text_w(sub, UI_FONT_SMALL)) / 2, top - 16, sub, UI_RAW(0xBEC4D0u), (s32)UI_RAW(0x101014u),
                UI_FONT_SMALL, 1);
    }
    for (i = 0; i < LOOKS; i++) {
        const int x = m + i * (cw + gap), lit = i == g.look;
        const EidosUiRect r = { x, top, cw, chh + 20 };
        const int st = eidos_ui_hit(r);

        if ((st & EIDOS_UI_CLICK) && ready) {
            act = i;
        }
        if (lit) {
            frame_line(c, x, top, cw, chh + 20, 2, UI_RAW(0xFFFFFFu));
        } else if (st & EIDOS_UI_HOVER) {
            frame_line(c, x, top, cw, chh + 20, 1, UI_RAW(0x8A90A0u));
        }
        ui_fill(c, x, top, cw, chh + 20, UI_RAW(0x0A0C10u), 255);
        if (!card_draw(c, i, x, top)) {
            ui_fill(c, x, top, cw, chh, UI_RAW(lit ? 0x161B24u : 0x10141Au), 255);
        } else {
            dots(c, x + cw / 2, top + chh + 23, 1 + g.battles, g.fade * 2 >= FADE ? page_after() : g.page);
        }
        ui_text(c, x + 8, top + chh + ui_text_y(20, UI_FONT_LARGE), ui_tr(k_name[i]), UI_RAW(lit ? 0xFFFFFFu : 0x9AA0AEu),
                (s32)UI_RAW(0x000000u), UI_FONT_LARGE, 1);
    }
    if (lh > 0) {
        swap = glow_row(c, m, top + chh + 20 + 14, wide, lw, lh) && ready;
        dots(c, m + lw / 2, ui_min(top + chh + 20 + 14 + lh + 3, H - bar - 5), g.glows,
             g.glows > 0 && g.flame_fade * 2 >= FADE ? (g.flame + 1) % g.glows : g.flame);
    }
    hp[2 * hn] = "A";
    hp[2 * hn + 1] = "Choose";
    hk[hn++] = BW_KEY_A;
    if (g.glow >= 0) {
        hp[2 * hn] = "Y";
        hp[2 * hn + 1] = "Glow";
        hk[hn++] = BW_KEY_Y;
    }
    hp[2 * hn] = "\xE2\x86\x90\xE2\x86\x92";
    hp[2 * hn + 1] = "Shadows";
    hk[hn++] = BW_KEY_RIGHT;
    hp[2 * hn] = "B";
    hp[2 * hn + 1] = "Back";
    hk[hn++] = BW_KEY_B;
    ui_hints(c, H - bar, W, hp, hn, hk);
    if (g.glow >= 0 && (swap || (k & (BW_KEY_Y | BW_KEY_UP | BW_KEY_DOWN)))) {
        g.glow = !g.glow;
        eidos_ui_sound(0x548);
    } else if (act >= 0 && act != g.look) {
        look_set(act);
    } else if (act >= 0 || (k & BW_KEY_A)) {
        (void)eidos_settings_set(EIDOS_OPT_SHADOWS, g.look);
        if (g.glow >= 0) {
            eidos_shade_glow_set(g.glow);
        }
        (void)eidos_settings_commit();
        eidos_ui_sound(0x54C);
        rc = LIGHT_PAGE_DONE;
    } else if ((k & BW_KEY_B) || (ready && eidos_ui_right_click())) {
        eidos_ui_sound(0x551);
        rc = LIGHT_PAGE_BACK;
    }
    if (rc != LIGHT_PAGE_UP) {
        light_page_close();
    }
    return rc;
}
