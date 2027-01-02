/*
 * engine/ui/core/frame.c -- one frame of the interface: the scene, the world behind
 * it, the recipe that draws it.
 */

#include "core.h"
#include "plat_thread.h"
#include "ui_styles.h"

int eidos_ui_battle_right_free_y(void);     /* engine/ui/battle/ */

/* The test switches (docs/test-switches.md), each read from the
 * environment once: the environment does not change while the game runs
 * (host/main.c sets its few before the start), and getenv walks all of it
 * at every call, about a hundred calls a frame here.  Keyed by the name's
 * address: every call site passes a string literal. */
static struct {
    const char *name;
    const char *value;
} seen[160];
static int n_seen;

void ui_getenv_forget(void)
{
    bw_shared_lock();
    n_seen = 0;
    bw_shared_unlock();
}

const char *ui_getenv(const char *name)
{
    const char *value = NULL;
    int i, found = 0;

    bw_shared_lock();
    for (i = 0; i < n_seen; i++) {
        if (seen[i].name == name) {
            value = seen[i].value;
            found = 1;
            break;
        }
    }
    if (!found) {
        value = getenv(name);
        if (n_seen < (int)(sizeof seen / sizeof seen[0])) {
            seen[n_seen].name = name;
            seen[n_seen].value = value;
            n_seen++;
        }
    }
    bw_shared_unlock();
    return value;
}

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

int g_ui_enabled;
EidosUiCanvas g_ui_canvas;
EidosUiCtx g_ui_ctx;
const char *g_ui_scene = "fallback";
static const EidosUiRecipe *g_last;

/* This frame's mouse, in canvas pixels. */
int g_ui_mx = -1, g_ui_my = -1, g_ui_down, g_ui_pressed, g_ui_released, g_ui_wheel;
/* The mouse highlights only while it is the device in use: it moved,
 * clicked or scrolled since the last key.  A key hands the highlight back
 * to the keys' cursor, so the two never show different things. */
int g_ui_mouse_live, g_ui_last_mx = -1, g_ui_last_my = -1;
int g_ui_down_x = -1, g_ui_down_y = -1;     /* where the button went down */
int g_ui_down_wx = -1, g_ui_down_wy = -1;   /* ... in window pixels (ui_read_mouse) */
int g_ui_right;                          /* right button this frame    */
int g_ui_want_text, g_ui_text_wanted;       /* typing asked this frame    */
int g_ui_want_objs, g_ui_objs_wanted;       /* OBJ layers asked (bits)    */
int g_ui_want_3d, g_ui_3d_wanted;           /* the 3D frame at DS size asked */
u32 g_ui_keys_prev, g_ui_keys_now, g_ui_keys_edge, g_ui_take;   /* the player's keys    */
u32 g_ui_take_last;             /* the keys the screen took on the frame before */
u32 g_ui_tap_keys;              /* tapped hints of taken keys: presses of the next frame */
u32 g_ui_tapped_keys;           /* those tapped on the frame before: presses of this one */
int g_ui_k = 2;

int eidos_ui_enabled(void)
{
    return g_ui_enabled;
}

extern void g2d_hw_hide_main_bgs(u32 mask) __attribute__((weak));
extern void g2d_hw_stand_in_main_bgs(u32 mask) __attribute__((weak));
extern void bw_ui_text_set_own(int on) __attribute__((weak));
extern void eidos_ui_field_weather_release(void) __attribute__((weak));     /* engine/ui/field/weather.c */
extern int boot_menu_coming(void) __attribute__((weak));                    /* engine/boot/pairs.c */

void eidos_ui_set_enabled(int on)
{
    if (on != g_ui_enabled) {
        g_ui_enabled = on;
        /* the game draws its own text windows again (engine/ui/textbox.c) */
        if (g2d_hw_hide_main_bgs != NULL) {
            g2d_hw_hide_main_bgs(0);
        }
        if (g2d_hw_stand_in_main_bgs != NULL) {
            g2d_hw_stand_in_main_bgs(0);
        }
        if (bw_ui_text_set_own != NULL) {
            bw_ui_text_set_own(0);
        }
        if (eidos_ui_field_weather_release != NULL) {
            eidos_ui_field_weather_release();
        }
        eidos_ui_reset();
        bw_input_set_host_mask(0);      /* every button the game's again */
    }
}

static int theme_fine(void)
{
    return ui_theme_active() != NULL && ui_theme_active()->fine;
}

static int g_fine_req;          /* a page of this frame's (at its start: of the last frame's) asked for it */

void eidos_ui_want_fine(void)
{
    g_fine_req = 1;
}

/* The buffer's pixels a canvas pixel for a canvas of w x h at scale k: 1,
 * and with a theme that draws finer the scale itself, or the largest part
 * of it up to 5 (a 4K window's 6 gives 3: each is shown as 2 x 2). */
static int canvas_sub(int w, int h, int k)
{
    int s = 1, i;

    if (!g_fine_req && (!theme_fine() || w < 640 || h < 360)) {
        return 1;
    }
    for (i = 1; i <= 5 && i <= k; i++) {
        if (k % i == 0) {
            s = i;
        }
    }
    return s;
}

int eidos_ui_scale(int win_w, int win_h)
{
    /* The layouts are made on a canvas of 360 rows (a 1280x720 window at
     * scale 2): the whole scale nearest to the window's height / 360, so a
     * 1920x1080 window (scale 3) and a 2560x1440 one (scale 4) show what
     * 1280x720 shows.  (The largest scale that kept 270 rows drew them a
     * third and a quarter larger than 720p: scales 4 and 5.)
     *
     * The layouts need at least 270 canvas rows (the menu's six buttons,
     * the battle's plates and sheets) and about 360 columns (a 4:3 window's
     * width at that height): a scale that leaves fewer rows is one lower,
     * and a window narrower than 4:3 (a tablet held upright) gets a smaller
     * scale instead of panels cut off at its sides. */
    int k = (2 * win_h + 360) / 720;

    if (theme_fine()) {
        /* its pages stand on at least 640 x 360: the largest scale that
         * leaves them, or, where there is none, the plain arrangement */
        const int kf = win_h / 360 < win_w / 640 ? win_h / 360 : win_w / 640;

        if (kf >= 1 && kf >= k - 1) {
            return kf;
        }
    }
    if (k > 1 && win_h / k < 270) {
        k--;
    }
    if (win_w / 360 < k) {
        k = win_w / 360;
    }
    return k < 1 ? 1 : k;
}

const char *eidos_ui_scene_name(void)
{
    return g_ui_scene;
}

static u32 g_data_generation;

u32 eidos_ui_data_generation(void)
{
    return g_data_generation;
}

extern void ui_assets_reset(void) __attribute__((weak));
extern void fx_forget(void) __attribute__((weak));     /* engine/ui/fine.c */

void eidos_ui_data_changed(void)
{
    g_data_generation++;
    if (ui_assets_reset != NULL) {
        ui_assets_reset();      /* the fonts, the shared archives, the icons and the figures */
    }
    if (fx_forget != NULL) {
        fx_forget();
    }
}

void eidos_ui_reset(void)
{
    u32 i;

    for (i = 0; i < eidos_ui_group_count; i++) {
        const EidosUiRecipeGroup *g = &eidos_ui_groups[i];
        u32 j;

        for (j = 0; j < *g->count; j++) {
            if (g->recipes[j]->reset != NULL) {
                g->recipes[j]->reset();
            }
        }
    }
    g_last = NULL;
    g_ui_scene = "fallback";
    g_ui_down_x = g_ui_down_y = g_ui_down_wx = g_ui_down_wy = -1;
}

/* ------------------------------------------------------------------ */
/* Actions                                                             */
/* ------------------------------------------------------------------ */

/*
 * The game's own touch / keys mode (GFL UI): after a touch the game hides
 * its key cursor and spends the next key press on showing it again.  The
 * one-screen layout mixes the mouse and the keys freely, so once a tap is
 * over the game goes back to keys mode: the next key moves the cursor from
 * where the tap left it.
 */

extern u8   UI_GetInputMode(void) __attribute__((weak));
extern void UI_SetInputMode(u32 value) __attribute__((weak));
static u32 g_modal_age = MODAL_FADE_FRAMES;

void eidos_ui_fades_shown(void)
{
    g_modal_age = MODAL_FADE_FRAMES;
}
static int g_kept_zone = -1;            /* the map the platform's kept world picture shows */
extern int eidos_ui_field_zone(void) __attribute__((weak));     /* engine/ui/field/ */
static EidosUiView g_last_view;
static int g_last_view_ok;
/* The main engine's layers a recipe left out for a view that shows the 2D
 * (engine/ui/battle/plain.c bt_held_view): kept through a gap with no recipe. */
u32 g_ui_hidden_bgs;
static int g_gap;
static int g_hide_tail;          /* frames the game's 2D stays hidden after */

u32 eidos_ui_scene_age(void)
{
    return g_ui_scene_frames;
}

/* A kept picture resampled to w x h (nearest): the same window area at
 * another canvas scale. */
static void refit(u8 **px, int *pw, int *ph, int w, int h)
{
    u8 *n;
    int x, y;

    if (*px == NULL || *pw <= 0 || *ph <= 0 || (*pw == w && *ph == h)) {
        return;
    }
    n = (u8 *)malloc((size_t)w * (size_t)h * 4);
    if (n == NULL) {
        return;
    }
    /* each new pixel the mean of the old pixels it covers (at least one):
     * a picture made smaller keeps its letters as a blur, where one pixel
     * picked from each block dropped whole rows and columns of them */
    for (y = 0; y < h; y++) {
        int y0 = y * *ph / h, y1 = (y + 1) * *ph / h;

        if (y1 <= y0) {
            y1 = y0 + 1;
        }
        for (x = 0; x < w; x++) {
            int x0 = x * *pw / w, x1 = (x + 1) * *pw / w, sx, sy, k;
            u32 sum[4] = { 0, 0, 0, 0 }, cnt = 0;

            if (x1 <= x0) {
                x1 = x0 + 1;
            }
            for (sy = y0; sy < y1; sy++) {
                for (sx = x0; sx < x1; sx++) {
                    const u8 *s = *px + ((size_t)sy * *pw + sx) * 4;

                    for (k = 0; k < 4; k++) {
                        sum[k] += s[k];
                    }
                    cnt++;
                }
            }
            for (k = 0; k < 4; k++) {
                n[((size_t)y * w + x) * 4 + k] = (u8)(sum[k] / cnt);
            }
        }
    }
    free(*px);
    *px = n;
    *pw = w;
    *ph = h;
}

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

/* Which DS screen shows the main engine, the one that carries the 3D:
 * POWCNT1 bit 15 set puts it on the top (engine/g2d/hwcompose.c). */
/* A DS screen that is all white by the game's own settings: the display off
 * or blanked, the master brightness all the way up, or the brightness effect
 * all the way up over every layer shown and the backdrop. */
static u32 screen_regs(int screen)
{
    return (screen & 1) == ((bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1) ? 0x04000000u : 0x04001000u;
}

static int screen_white(int screen)
{
    u32 base = screen_regs(screen), dc = bw_io_read32(base), mb = bw_io_read16(base + 0x6Cu), bld = bw_io_read16(base + 0x50u);

    if (((dc >> 16) & 3u) == 0u || (dc & 0x80u) != 0u) {
        return 1;
    }
    if (((mb >> 14) & 3u) == 1u && (mb & 0x1Fu) >= 16u) {
        return 1;
    }
    return ((bld >> 6) & 3u) == 2u && (bw_io_read16(base + 0x54u) & 0x1Fu) >= 16u
        && ((((dc >> 8) & 0x1Fu) | 0x20u) & ~bld) == 0u;
}

static int screen_with_3d(void)
{
    return (bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1;
}

static const EidosUiFrame *g_in;

/* The game's own themes added (games/bw2/themes). */
extern void eidos_ui_game_themes(void) __attribute__((weak));

/* Set by a recipe's match for this frame: the canvas takes the DS scale. */
static int g_ds_scale_req, g_ds_scale_rows = 192, g_ds_scale_cols = 256;

void eidos_ui_want_ds_scale_size(int rows, int cols)
{
    g_ds_scale_req = 1;
    if (rows > g_ds_scale_rows) {
        g_ds_scale_rows = rows;
    }
    if (cols > g_ds_scale_cols) {
        g_ds_scale_cols = cols;
    }
}

/* Set by a recipe's match for this frame: whether its page fits a canvas. */
static int (*g_fits)(struct EidosUiCtx *c);

void eidos_ui_want_fit(int (*fits)(struct EidosUiCtx *c))
{
    g_fits = fits;
}

/* Set by a match for this frame: its recipe's round_scale does not count. */
static int g_own_scale;

void eidos_ui_want_own_scale(void)
{
    g_own_scale = 1;
}

void eidos_ui_want_ds_scale(void)
{
    g_ds_scale_req = 1;
}

void eidos_ui_want_ds_scale_rows(int rows)
{
    g_ds_scale_req = 1;
    if (rows > g_ds_scale_rows) {
        g_ds_scale_rows = rows;
    }
}

const EidosUiFrame *eidos_ui_frame_in(void)
{
    return g_in;
}

/* The two DS screens are shown: the interface has no frame, and the last one's is gone. */
void ui_frame_none(void)
{
    g_in = NULL;
}

/* What the system covers on each side, in canvas pixels (rounded up, so
 * nothing to read or touch reaches under it). */
static void set_safe(const EidosUiFrame *in)
{
    g_ui_ctx.safe_l = in->safe_l > 0 ? (in->safe_l + g_ui_k - 1) / g_ui_k : 0;
    g_ui_ctx.safe_t = in->safe_t > 0 ? (in->safe_t + g_ui_k - 1) / g_ui_k : 0;
    g_ui_ctx.safe_r = in->safe_r > 0 ? (in->safe_r + g_ui_k - 1) / g_ui_k : 0;
    g_ui_ctx.safe_b = in->safe_b > 0 ? (in->safe_b + g_ui_k - 1) / g_ui_k : 0;
    g_ui_ctx.bar_top = -1;
}

/* One step of the way there, a quarter of it. */
static float world_step(float at, float to)
{
    at += (to - at) * 0.25f;
    return at - to < 0.5f && to - at < 0.5f ? to : at;
}

extern void *GAME_DATA_GetMyPlayerWork(void *gameData) __attribute__((weak));
extern void *GAME_DATA_GetPlayerPosition(void *playerWork) __attribute__((weak));
extern void *bw_dsref_g_renderState __attribute__((weak));     /* NNS_G3dGlb: the projection at 0x08 (4 by 4), the camera at 0x4C (4 by 3) */

int g_ui_world_foot = -1, g_ui_world_right[4] = { 0, 0, -1, 0 };

/* Where the player stands in the game's own picture, in DS dots from its
 * middle column and its top row, and the rows a dot of the sprite takes
 * there; 0 when that is not in the picture.  The place is the middle of the
 * sprite: its shoes are 13 of its dots below, the hair ends 14 above. */
static int player_place(float *col, float *row, float *dot)
{
    const u8 *gs = (const u8 *)ui_game_system();
    void *gd = gs != NULL ? (void *)*(const u8 *const *)(gs + 0x1C) : NULL;
    const u8 *glb = &bw_dsref_g_renderState != NULL ? (const u8 *)bw_dsref_g_renderState : NULL;
    const s32 *pos, *proj, *cam;
    float eye[3], x, y, w;
    int i;

    if (gd == NULL || GAME_DATA_GetMyPlayerWork == NULL || GAME_DATA_GetPlayerPosition == NULL || glb == NULL) {
        return 0;
    }
    proj = (const s32 *)(glb + 0x08);
    cam = (const s32 *)(glb + 0x4C);
    pos = (const s32 *)GAME_DATA_GetPlayerPosition(GAME_DATA_GetMyPlayerWork(gd));
    if (pos == NULL) {
        return 0;
    }
    /* NNS_G3dWorldPosToScrPos's sum; not the call, which uses the DS's one
     * divider, and the game may be in the middle of a division of its own */
    for (i = 0; i < 3; i++) {
        eye[i] = (((float)pos[0] * (float)cam[i] + (float)pos[1] * (float)cam[3 + i] + (float)pos[2] * (float)cam[6 + i]) / 4096.f
                  + (float)cam[9 + i]) / 4096.f;
    }
    x = (eye[0] * (float)proj[0] + eye[1] * (float)proj[4] + eye[2] * (float)proj[8] + (float)proj[12]) / 4096.f;
    y = (eye[0] * (float)proj[1] + eye[1] * (float)proj[5] + eye[2] * (float)proj[9] + (float)proj[13]) / 4096.f;
    w = (eye[0] * (float)proj[3] + eye[1] * (float)proj[7] + eye[2] * (float)proj[11] + (float)proj[15]) / 4096.f;
    if (w <= 0.f || x > w || x < -w || y > w || y < -w) {
        return 0;
    }
    *col = x / w * 128.f;
    *row = (1.f - y / w) * 96.f;
    *dot = (float)proj[5] / 4096.f / w * 96.f;
    return 1;
}

/* The canvas rows the world has to go up so that the player stands whole
 * above the page's ground (ui_page_world_foot), 0 where it does already. */
static int world_rise(int row, int h)
{
    float x, y, dot;
    int rise;

    if (!player_place(&x, &y, &dot)) {
        return 0;
    }
    /* the shoes, their shadow and a little room */
    rise = (int)((y + 20.f * dot) * (float)h / 192.f) - row;
    return rise > 0 ? rise : 0;
}

/* The canvas columns it has to go left so that the player stands whole
 * beside the page's edge (ui_page_world_right), 0 where it does already. */
static int world_left(const int edge[4], int w, int h)
{
    float x, y, dot;

    return player_place(&x, &y, &dot) ? ui_world_left(edge, w, h, x, y, dot) : 0;
}

int ui_world_left(const int edge[4], int w, int h, float x, float y, float dot)
{
    const float k = (float)h / 192.f;
    float room = 0.f;
    int i, left;

    for (i = 0; i < 2; i++) {
        /* the edge beside the shoes and beside the hair */
        float at = ((y + (i ? -16.f : 16.f) * dot) * k - (float)edge[0]) / (float)(edge[2] - edge[0]), e;

        at = at < 0.f ? 0.f : at > 1.f ? 1.f : at;
        e = (float)edge[1] + at * (float)(edge[3] - edge[1]);
        room = i == 0 || e < room ? e : room;
    }
    /* half the sprite, and a little room beside it */
    left = (int)((float)w / 2.f + (x + 15.f * dot) * k - room);
    return left > 0 ? left : 0;
}

/* EidosUiView.side and down: the world's picture goes to the side by a box
 * as wide again on that side, and down by one that begins lower; up by one
 * that begins above the window, never further than the page covers its foot;
 * left by one that begins as far again left of the window. */
static void world_side(EidosUiView *view, const EidosUiFrame *in)
{
    static float at, low, up;
    const int row = g_ui_world_foot, h = in->win_h / g_ui_k;
    int px, py, edge[4];

    memcpy(edge, g_ui_world_right, sizeof edge);
    g_ui_world_foot = g_ui_world_right[2] = -1;
    if (view->mode != EIDOS_VIEW_WORLD || view->box_w > 0 || view->hold_world || view->blur) {
        at = low = up = 0.f;
        return;
    }
    at = world_step(at, edge[2] > edge[0] ? -(float)world_left(edge, in->win_w / g_ui_k, h) : (float)view->side);
    low = world_step(low, (float)view->down);
    up = row >= 0 && row < h ? world_step(up, (float)world_rise(row, h)) : 0.f;
    if (up > (float)(h - row)) {
        up = (float)(h - row);
    }
    px = at < 0.f ? -(int)(-at * (float)g_ui_k + 0.5f) : (int)(at * (float)g_ui_k + 0.5f);
    py = (int)(low * (float)g_ui_k + 0.5f) - (int)(up * (float)g_ui_k + 0.5f);
    if (px != 0 || py != 0) {
        view->box_x = px < 0 ? 2 * px : 0;
        view->box_y = py;
        view->box_w = in->win_w + 2 * (px < 0 ? -px : px);
        view->box_h = in->win_h - (view->bottom > 0 && view->bottom < in->win_h / 2 ? view->bottom : 0);
    }
}

int eidos_shown_fps(void);   /* engine/platform/plat_fps.h */

static int g_fps_seen;          /* this frame's screen shows the pictures a second in a bar of its own */

void ui_fps_seen(void)
{
    g_fps_seen = 1;
}

static const char *const k_style_ids[] = { EIDOS_UI_STYLES(EIDOS_UI_STYLE_ID) };

/* EIDOS_UI_THEME's style: one this game offers (ui_styles.h) or a test's own; NULL without the switch, or when there is
 * no such style here (then the player's choice counts). */
static const char *asked_theme(void)
{
    const char *id = ui_getenv("EIDOS_UI_THEME");
    static int said;
    int i;

    if (id == NULL) {
        return NULL;
    }
    for (i = 0; i < EIDOS_UI_STYLE_COUNT; i++) {
        if (strcmp(k_style_ids[i], id) == 0) {
            return id;
        }
    }
    for (i = 1; i < ui_theme_count(); i++) {        /* (0 is the plain style, which every game holds and not every one offers) */
        if (strcmp(ui_theme_at(i)->id, id) == 0) {
            return id;
        }
    }
    if (!said) {
        said = 1;
        fprintf(stderr, "eidos: EIDOS_UI_THEME: this game has no style \"%s\"\n", id);
    }
    return NULL;
}

void eidos_ui_frame(const EidosUiFrame *in, EidosUiView *view,
                    const EidosUiCanvas **canvas)
{
    const EidosUiRecipe *r = NULL;
    int w, h;
    u32 i;

    g_in = in;

    {
        /* the built-in themes, and EIDOS_UI_THEME's choice (engine/ui/theme.h) */
        static int themes_ready;

        if (!themes_ready) {
            extern const UiThemeOps ui_theme_debug_outline;

            themes_ready = 1;
#if EIDOS_UI_SHARED_STYLES
            {
                extern const UiThemeOps ui_theme_plasma, ui_theme_harmonia;

                (void)ui_theme_add(&ui_theme_plasma);
                (void)ui_theme_add(&ui_theme_harmonia);
            }
#endif
            (void)ui_theme_add(&ui_theme_debug_outline);
            if (eidos_ui_game_themes != NULL) {
                eidos_ui_game_themes();
            }
            if (asked_theme() != NULL) {
                ui_theme_select(asked_theme());
            }
        }
        if (asked_theme() == NULL) {
            /* the player's choice (settings.h's EIDOS_OPT_UI_THEME) */
            static int shown = -1;
            int want = eidos_settings_get(EIDOS_OPT_UI_THEME);

            if (want != shown && want >= 0 && want < EIDOS_UI_STYLE_COUNT) {
                shown = want;
                ui_theme_select(k_style_ids[want]);
            }
        }
    }
    eidos_ui_mark_active();          /* settings.h: for game-side patches */
    g_ui_k = eidos_ui_scale(in->win_w, in->win_h);
    /* rounded up: the canvas reaches the window's right and bottom edges
     * (a bar along the bottom sits on the edge, not k - 1 pixels above it) */
    w = (in->win_w + g_ui_k - 1) / g_ui_k;
    h = (in->win_h + g_ui_k - 1) / g_ui_k;
    ui_touchpad_restore(&g_ui_canvas);  /* the canvas's own generation back */
    ui_list_canvas(&g_ui_canvas);
    bt_message_start();
    ui_begin_fine(&g_ui_ctx, &g_ui_canvas, w, h, g_ui_k, canvas_sub(w, h, g_ui_k));
    ui_hints_frame();
    set_safe(in);
    ui_read_mouse(in);
    ui_speed_button_input();
    ui_touch_scroll_update();
    g_ui_st_speed = UI_SPEED_NONE;                 /* ui_steady_over: this frame's requests */
    g_ui_st_card = NULL;
    g_ui_want_text = 0;
    g_ui_want_objs = 0;
    g_ui_want_3d = 0;
    g_ui_keys_now = bw_input_player_buttons();
    g_ui_keys_edge = (g_ui_keys_now & ~g_ui_keys_prev) | g_ui_tap_keys;     /* (with the hints tapped last frame) */
    g_ui_tapped_keys = g_ui_tap_keys;
    g_ui_tap_keys = 0;
    if (g_ui_keys_edge & BW_KEY_B) {
        g_ui_b_frame = bw_input_frame_number();
    }
    if (g_ui_mx != g_ui_last_mx || g_ui_my != g_ui_last_my) {
        /* a move (not the first sighting of the pointer) */
        if (g_ui_last_mx >= 0 && g_ui_mx >= 0) {
            g_ui_mouse_live = 1;
        }
        g_ui_last_mx = g_ui_mx;
        g_ui_last_my = g_ui_my;
    }
    if (g_ui_pressed || g_ui_down || g_ui_wheel != 0 || g_ui_right) {
        g_ui_mouse_live = 1;
    }
    if (g_ui_keys_edge != 0) {
        g_ui_mouse_live = 0;
    }
    {
        /* the arrows repeat while held, as the game's own lists do: after
         * KEY_REPEAT_WAIT frames, one step every KEY_REPEAT_STEP */
        static u32 held_frames;
        u32 arrows = g_ui_keys_now & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);

        if (arrows != 0 && arrows == (g_ui_keys_prev & arrows) && (g_ui_keys_edge & arrows) == 0) {
            held_frames++;
            if (held_frames >= KEY_REPEAT_WAIT
                && (held_frames - KEY_REPEAT_WAIT) % KEY_REPEAT_STEP == 0) {
                g_ui_keys_edge |= arrows;
            }
        } else {
            held_frames = 0;
        }
    }
    g_ui_keys_prev = g_ui_keys_now;
    g_ui_take_last = g_ui_take;
    g_ui_take = 0;

    memset(view, 0, sizeof(*view));
    view->mode = EIDOS_VIEW_FALLBACK;
    view->world_screen = screen_with_3d();
    view->zoom = 1.0f;
    g_fine_req = 0;

    for (i = 0; i < eidos_ui_group_count && r == NULL; i++) {
        const EidosUiRecipeGroup *g = &eidos_ui_groups[i];
        u32 j;

        for (j = 0; j < *g->count; j++) {
            /* For checks only: EIDOS_UI_SKIP="name,name" leaves recipes out. */
            const char *skip = ui_getenv("EIDOS_UI_SKIP");

            if (skip != NULL && strstr(skip, g->recipes[j]->name) != NULL) {
                continue;
            }
            if (g->recipes[j]->match != NULL && g->recipes[j]->match()) {
                r = g->recipes[j];
                break;
            }
        }
    }
    if (r != NULL && ((r->round_scale && !g_own_scale) || g_ds_scale_req) && !(theme_fine() && w >= 640 && h >= 360)) {
        /* round_scale: the window's height over 270, rounded; a scene that
         * shows the game's text (eidos_ui_want_ds_scale): the DS screen's
         * own scale, so the letters are as big as the game's; neither
         * wider than the window (the DS screen's 256 columns, the 360 of
         * eidos_ui_scale) */
        int k = g_ds_scale_req ? in->win_h / g_ds_scale_rows : (in->win_h + 135) / 270;
        int kw = g_ds_scale_req ? in->win_w / g_ds_scale_cols : (in->win_w + 180) / 360;

        if (kw < k) {
            k = kw;
        }

        if (k > g_ui_k) {
            g_ui_k = k;
            w = (in->win_w + g_ui_k - 1) / g_ui_k;
            h = (in->win_h + g_ui_k - 1) / g_ui_k;
            ui_begin_fine(&g_ui_ctx, &g_ui_canvas, w, h, g_ui_k, canvas_sub(w, h, g_ui_k));
            set_safe(in);
            ui_read_mouse(in);
        }
    }
    /* a page this canvas is too small for (eidos_ui_want_fit): the largest
     * scale below that leaves it the room */
    while (r != NULL && g_fits != NULL && g_ui_k > 1 && !g_fits(&g_ui_ctx)) {
        g_ui_k--;
        w = (in->win_w + g_ui_k - 1) / g_ui_k;
        h = (in->win_h + g_ui_k - 1) / g_ui_k;
        ui_begin_fine(&g_ui_ctx, &g_ui_canvas, w, h, g_ui_k, canvas_sub(w, h, g_ui_k));
        set_safe(in);
        ui_read_mouse(in);
    }
    g_fits = NULL;
    if (canvas_sub(w, h, g_ui_k) != ui_canvas_sub(&g_ui_canvas)) {
        /* a page that draws finer begins or ends (eidos_ui_want_fine) */
        ui_begin_fine(&g_ui_ctx, &g_ui_canvas, w, h, g_ui_k, canvas_sub(w, h, g_ui_k));
        set_safe(in);
        ui_read_mouse(in);
    }
    g_own_scale = 0;
    g_ds_scale_req = 0;
    g_ds_scale_rows = 192;
    g_ds_scale_cols = 256;
    /* a recipe that draws the game's text windows itself leaves them out
     * of the screen again this frame (engine/ui/textbox.c) */
    if (g2d_hw_hide_main_bgs != NULL) {
        g2d_hw_hide_main_bgs(0);
    }
    if (g2d_hw_stand_in_main_bgs != NULL) {
        g2d_hw_stand_in_main_bgs(0);
    }
    if (eidos_ui_field_weather_release != NULL) {
        eidos_ui_field_weather_release();
    }
    if (r == NULL && g_last_view_ok && g_gap < GAP_FRAMES && g_ui_leaving && ui_before_due() && g_ui_before_k > 0
        && g_ui_before_k != g_ui_k) {
        /* an app closing back to the scene before (ui_leave_picture): the
         * canvas at that scene's scale, so its picture is copied as it was */
        g_ui_k = g_ui_before_k;
        w = (in->win_w + g_ui_k - 1) / g_ui_k;
        h = (in->win_h + g_ui_k - 1) / g_ui_k;
        ui_begin_fine(&g_ui_ctx, &g_ui_canvas, w, h, g_ui_k, canvas_sub(w, h, g_ui_k));
        set_safe(in);
        ui_read_mouse(in);
    }
    if (r != NULL && r != g_ui_shown) {
        /* the scenes before this one: an app closing goes back to the last,
         * and shows it at once while the game fades and loads */
        ui_history_step(r);
        g_ui_shown = r;
    }
    /* the pictures kept from earlier frames, at this canvas's size (the
     * scale changed with the scene): the crossfades still find them */
    refit(&g_ui_prev, &g_ui_prev_w, &g_ui_prev_h, ui_canvas_pw(&g_ui_canvas), ui_canvas_ph(&g_ui_canvas));
    refit(&g_ui_fade_from, &g_ui_fade_w, &g_ui_fade_h, ui_canvas_pw(&g_ui_canvas), ui_canvas_ph(&g_ui_canvas));
    if (r != g_last) {
        if (r != NULL) {
            g_ui_leaving = 0;      /* a gap keeps it: the app is still closing */
        }
        /* a new scene: a press that began in the old one is not a click */
        g_ui_down_x = g_ui_down_y = g_ui_down_wx = g_ui_down_wy = -1;
        g_last = r;
        g_ui_scene_frames = 0;
        if (r != NULL || !g_ui_leaving) {
            ui_fade_start();       /* (a closing app's crossfade runs on) */
        }
    } else {
        g_ui_scene_frames++;
    }
    if (g_ui_intent_left > 0) {
        g_ui_intent_left--;
    }
    if (g_ui_tap_end != 0 && in->frame >= g_ui_tap_end) {
        g_ui_tap_end = 0;
        if (UI_GetInputMode != NULL && UI_SetInputMode != NULL && UI_GetInputMode() != 0) {
            UI_SetInputMode(0);
        }
    }
    if (r != NULL) {
        g_ui_scene = r->name;
        /* the phone's controller: on or off for the battle and the rest apart */
        ui_touchpad_scene(strncmp(g_ui_scene, "battle", 6) == 0);
        EidosUiFrame f = *in;
        const char *typed = ui_getenv("EIDOS_UI_TEXT");

        /* For checks only: EIDOS_UI_TEXT="frame:text" types text at that
         * frame, as if from the PC keyboard ("\" before n or b gives Return
         * or Backspace). */
        if (typed != NULL && (u32)strtoul(typed, NULL, 10) == in->frame) {
            static char buf[128];
            const char *s = strchr(typed, ':');
            int o = 0;

            for (s = s != NULL ? s + 1 : ""; *s != '\0' && o < 126; s++) {
                if (s[0] == '\\' && (s[1] == 'n' || s[1] == 'b')) {
                    buf[o++] = s[1] == 'n' ? '\n' : '\b';
                    s++;
                } else {
                    buf[o++] = *s;
                }
            }
            buf[o] = '\0';
            f.text = buf;
        }
        if (g_ui_us_type[0] != '\0') {
            /* a script's `type` step (the text then goes: a password is
             * not kept) */
            static char tbuf[sizeof g_ui_us_type];

            memcpy(tbuf, g_ui_us_type, sizeof tbuf);
            memset(g_ui_us_type, 0, sizeof g_ui_us_type);
            f.text = tbuf;
        }
        if (ui_getenv("EIDOS_UI_TRACE") != NULL) {
            fprintf(stderr, "eidos: ui trace %u run %s\n", (unsigned)in->frame, r->name);
            fflush(stderr);
        }
        g_ui_hidden_bgs = 0;
        r->run(&g_ui_ctx, view, &f);
        ui_try_overlay(&g_ui_ctx);
        ui_save_failing_notice(&g_ui_ctx);
        g_ui_badge_kn = eidos_ui_scale(in->win_w, in->win_h);
        ui_speed_note(&g_ui_ctx, r->name);
        /* a mod's pop-up, under the speed badge (engine/ui/popup.c) */
        /* (not over the title screens, whose cards reach the top right in
         * some styles: the pop-ups wait for the game) */
        if (strncmp(r->name, "title", 5) != 0 && strcmp(r->name, "boot") != 0) {
            const int battle = strncmp(r->name, "battle", 6) == 0;

            int top = ui_top_bar_h() + (ui_speed_shown(r->name) ? 28 : 6);

            if (battle) {
                /* the top right, or under the foes' plates when they stand
                 * there (Harmonia); the speed badge is at the top's middle */
                const int under = eidos_ui_battle_right_free_y();

                top = under > 0 ? under + 4 : 6;
            }
            eidos_ui_popup_draw(&g_ui_ctx, in->frame, top, 0);
        }
        if (ui_getenv("EIDOS_UI_TRACE") != NULL) {
            fprintf(stderr, "eidos: ui trace %u done\n", (unsigned)in->frame);
            fflush(stderr);
        }
        ui_leave_check(view);
        g_ui_own_reveal = 0;
        g_ui_no_hold = 0;
        if (ui_getenv("EIDOS_UI_BARE") != NULL) {
            /* For mock-ups only: the world alone, no interface and none of
             * the game's 2D, as a background to draw designs over. */
            ui_paint_touch(&g_ui_canvas);
            memset(g_ui_canvas.rgba, 0, (size_t)ui_canvas_pw(&g_ui_canvas) * (size_t)ui_canvas_ph(&g_ui_canvas) * 4);
            view->hide_2d = 1;
        }
        if (view->hide_2d) {
            g_hide_tail = HIDE_TAIL_FRAMES;
        } else if (g_hide_tail > 0) {
            g_hide_tail--;
            if (view->mode == EIDOS_VIEW_WORLD) {
                view->hide_2d = 1;
            }
        }
        g_last_view = *view;
        g_last_view_ok = 1;
        g_gap = 0;
        g_ui_fallback_run = 0;
    } else {
        g_ui_scene = "fallback";
        /* Between two scenes the game fades and loads (a menu closing, an
         * app opening): no recipe matches for a moment.  The last view
         * holds through that gap, so the window does not jump to the two
         * DS screens and back; a scene with no recipe gets the fallback
         * once the gap is over. */
        if (g_last_view_ok && g_gap < GAP_FRAMES) {
            *view = g_last_view;
            g_gap++;
            if (g_ui_hidden_bgs != 0u && g2d_hw_hide_main_bgs != NULL) {
                g2d_hw_hide_main_bgs(g_ui_hidden_bgs);
            }
            /* the last picture of the interface too: an empty canvas would
             * show the game's own DS screen under it for those frames */
            if (g_ui_prev != NULL && g_ui_prev_w == ui_canvas_pw(&g_ui_canvas) && g_ui_prev_h == ui_canvas_ph(&g_ui_canvas)) {
                eidos_ui_hold_canvas();
            }
            /* the game faded its screen to white (the flash before a
             * battle): the whole window takes it, not a DS-sized box of it
             * (a fade to black keeps the held picture: an app opening
             * over the world does not take the game's fades).  A run that
             * begins at the title menu has its screens still off, which is
             * white too: the picture held is the game's before */
            if (screen_white(view->world_screen & 1) && !(boot_menu_coming != NULL && boot_menu_coming())) {
                ui_fill(&g_ui_ctx, 0, 0, g_ui_canvas.w, g_ui_canvas.h, 0xFFFFFFu, 255);
                g_ui_fade_left = 0;        /* nothing to blend from: it is all white */
            }
            /* an app closed (its proc is ending or gone, its recipe let
             * go): the scene it goes back to (the menu) shows at once, and
             * stays while the game rebuilds the field, over a sharp world */
            if (((g_last_view.blur && app_ending()) || g_ui_leaving) && g_ui_before != NULL &&
                g_ui_before_w == ui_canvas_pw(&g_ui_canvas) && g_ui_before_h == ui_canvas_ph(&g_ui_canvas)) {
                if (!g_ui_leaving) {
                    g_ui_leaving = 1;
                    g_ui_leave_frame = bw_input_frame_number();
                    g_ui_before_shown = 0;
                }
                (void)ui_leave_picture(view);
                view->hold_world = 1;
                view->hide_2d = 1;
                view->no_fade = 1;
            }
        } else {
            g_last_view_ok = 0;
            ui_fallback_note();
        }
        if (ui_getenv("EIDOS_UI_FORCE_WORLD") != NULL) {
            view->mode = EIDOS_VIEW_WORLD;
        }
    }
    /* An app opens from a modal (the start menu, a blurred modal) with the
     * game's fade to black, and closes the same way back to the field.  The
     * one-screen world does not take those fades: the modal moves over the
     * world, which stays as it was, for a while after a modal too (the
     * field fading back in).  A full-screen app (the PC boxes) counts as a
     * modal too: the field it closes to fades in under its last picture,
     * and showed a frame of that fade between the picture and the field. */
    const int field_zone = eidos_ui_field_zone != NULL ? eidos_ui_field_zone() : -1;

    if (view->blur && view->sharp) {
        view->no_fade = 1;      /* a blurred world hides the game's fade, a sharp one must not show it */
    }
    if (view->blur || view->no_fade) {
        g_modal_age = 0;
    } else if (view->mode == EIDOS_VIEW_WORLD) {
        if (g_modal_age < MODAL_FADE_FRAMES) {
            g_modal_age++;
            view->no_fade = 1;
            if (ui_game_darkness() != 0u && field_zone >= 0 && field_zone == g_kept_zone) {
                /* the field still fading in: its kept picture covers it
                 * until the fade is over (no_fade leaves out the master
                 * brightness, not the darken blend in the field's own
                 * screen, which showed a dark frame after the PC boxes).
                 * Laid over the live world, not held in its place: a held
                 * world is not drawn, and came back black for two frames
                 * and then from an old camera. */
                view->cap_mix = 16;
            }
        }
    }
    if (view->mode == EIDOS_VIEW_WORLD && !view->blur && view->cap_mix == 0 && field_zone >= 0) {
        /* (the platform keeps the live world's picture on such frames: it
         * shows this map; after Fly or an Escape Rope the field fades in on
         * another, and is not covered with the old one) */
        g_kept_zone = field_zone;
    }
    if (ui_getenv("EIDOS_UI_FADE_LOG") != NULL && (g_modal_age < MODAL_FADE_FRAMES || view->no_fade)) {
        fprintf(stderr, "eidos: ui view: frame %u mode %d blur %d no_fade %d hold_world %d modal age %u\n",
                (unsigned)bw_input_frame_number(), (int)view->mode, view->blur, view->no_fade, view->hold_world,
                (unsigned)g_modal_age);
    }
    {
        /* the blur behind a modal eases in and out (eight frames) instead
         * of snapping on and off: view->blur becomes its strength, 1..16 */
        static int amount;
        int target = (view->blur && !view->sharp && view->mode == EIDOS_VIEW_WORLD) ? 16 : 0;

        if (amount < target) {
            amount = amount + 2 < target ? amount + 2 : target;
        } else if (amount > target) {
            amount = amount - 2 > target ? amount - 2 : target;
        }
        if (view->mode == EIDOS_VIEW_WORLD) {
            view->blur = amount;
        } else {
            amount = 0;
        }
    }
    world_side(view, in);
    if (g_ui_released) {
        g_ui_down_x = g_ui_down_y = g_ui_down_wx = g_ui_down_wy = -1;
    }
    ui_screens_done(view);
    g_ui_text_wanted = g_ui_want_text;
    g_ui_objs_wanted = g_ui_want_objs;
    g_ui_3d_wanted = g_ui_want_3d;
    bw_input_set_host_mask(g_ui_take);
    /* a phone's taller hint bar lies over the world, as on a computer: the
     * world keeps the whole window, so it does not move as bars come and
     * go (view->bottom stays 0, as the frame's start left it).  A recipe
     * that shows the game's screen in its own box sets it (the Musical's
     * dress-up, #50: it was zeroed here, so the stage's 3D was drawn at the
     * window's size behind a stage-sized box and a click landed elsewhere) */
    ui_try_frame(&g_ui_ctx);
    ui_ring_apply(&g_ui_ctx);
    ui_fade_apply(&g_ui_canvas);
    if (view->black_world) {
        ui_black_under(&g_ui_canvas);
    }
    ui_keep_prev(&g_ui_canvas);
    /* the phone's controller over all of it, never in the kept picture;
     * with the frame's steady parts on the second canvas when the canvas
     * has the game's text scale */
    ui_steady_over(in, &g_ui_canvas);
    /* in the corner, unless the screen's own bar shows it (ui_fps_seen) */
    if (eidos_settings_get(EIDOS_OPT_FPS) != 0 && !g_fps_seen) {
        char t[16];

        snprintf(t, sizeof t, "%d FPS", eidos_shown_fps());
        ui_fill(&g_ui_ctx, 0, 0, ui_text_w(t, UI_FONT_SMALL) + 6, 13, UI_RAW(0x000000u), 170);
        ui_text(&g_ui_ctx, 3, ui_text_y(13, UI_FONT_SMALL), t, UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
    }
    g_fps_seen = 0;
    *canvas = &g_ui_canvas;
}
