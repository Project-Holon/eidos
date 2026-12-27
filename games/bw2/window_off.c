/*
 * games/bw2/window_off.c -- what the shared window and picture code asks of
 * parts this program does not have: the settings, the one-screen interface,
 * the battle's real map, the mods' panel and the native GPU renderer.  Each
 * answer is the one Black's program gives with that part turned off.
 */

#include "boot.h"

#include "../../engine/world/bmap_leaf.h"
#include "../../engine/world/sunk/sunk.h"
#include "mod_panel.h"
#include "mod_panel_draw.h"
#include "plat_gpu.h"

/* The settings: Black's defaults for what the window reads. */
int eidos_settings_get(int id)
{
    return id == EIDOS_OPT_VSYNC || id == EIDOS_OPT_GPU_2D;
}
int eidos_settings_on_toggle(EidosPlatform *p) { (void)p; return 0; }
void eidos_settings_on_quit(EidosPlatform *p) { (void)p; }
void eidos_settings_on_resize(EidosPlatform *p, int w, int h) { (void)p; (void)w; (void)h; }
void eidos_settings_on_maximize(EidosPlatform *p, int maximized) { (void)p; (void)maximized; }
void eidos_settings_idle(EidosPlatform *p, u32 now_ms) { (void)p; (void)now_ms; }

/* The native renderer (plat_sdlgpu.c): not built, OpenGL draws. */
EidosGpu *eidos_gpu_create_sdl(SDL_Window *window, const char *driver) { (void)window; (void)driver; return NULL; }
const char *eidos_gpu_sdl_driver(const EidosGpu *g) { (void)g; return ""; }

/* The mods' panel beside the screens: none. */
u32 bw_mod_panel_shown_used(void) { return 0; }
void eidos_mod_panel_space(const EidosScreenPlacement *pl, EidosModPanelSpace *space)
{
    (void)pl;
    memset(space, 0, sizeof *space);
}
int eidos_mod_panel_view(EidosModPanelView *view, const EidosViewport *vp, const EidosModPanelSpace *space,
                         int arr_w, int arr_h)
{
    (void)view; (void)vp; (void)space; (void)arr_w; (void)arr_h;
    return -1;
}

/* The battle's real map: never up. */
int bmap_mount_hidden(void) { return 0; }
int bmap_leaf_rule(void) { return 0; }
const BmapLeafItem *bmap_leaf_plan(const BmapScene *sc, unsigned gen, const BmapLeafView *v, const float r[4][4],
                                   unsigned *n)
{
    (void)sc; (void)gen; (void)v; (void)r;
    *n = 0;
    return NULL;
}
unsigned bmap_leaf_seek(const BmapLeafItem *it, unsigned n, unsigned leaf) { (void)it; (void)leaf; return n; }
const SunkFrame *sunk_frame(void) { static const SunkFrame none; return &none; }
int sunk_in_water(void) { return 0; }
const SunkLine *sunk_line_of(unsigned tex, unsigned pltt) { (void)tex; (void)pltt; return NULL; }
const unsigned char *sunk_pic(int pic, int *w, int *h) { (void)pic; *w = *h = 0; return NULL; }

/* The one-screen interface: off. */
int eidos_ui_enabled(void) { return 0; }
void eidos_ui_set_enabled(int on) { (void)on; }
void eidos_ui_frame(const EidosUiFrame *in, EidosUiView *view, const EidosUiCanvas **canvas)
{
    (void)in; (void)view;
    *canvas = NULL;
}
const EidosUiCanvas *eidos_ui_over(void) { return NULL; }
int eidos_ui_quiet(void) { return 0; }
const char *eidos_ui_scene_name(void) { return "none"; }
int eidos_ui_touch_controls(EidosTouchControl *out, int max) { (void)out; (void)max; return 0; }
int eidos_ui_text_wanted(void) { return 0; }
int eidos_ui_objs_wanted(void) { return 0; }
int eidos_ui_screens_read(void) { return 3; }
void eidos_ui_set_screen_maker(void (*make)(int screen)) { (void)make; }
int eidos_ui_3d_wanted(void) { return 0; }
void ui_set_key_names(const char *const names[12]) { (void)names; }
void ui_set_pad_family(int family) { (void)family; }
void ui_lang_set(int game_language) { (void)game_language; }
int bw_lang_language(void) { return 0; }

/* capture.c's note of the last layout is not kept (boot_last_layout_keep). */
FILE *bw_fopen_utf8(const char *path, const char *mode) { (void)path; (void)mode; return NULL; }

/* The frame loop's test tools and the gimmick button (engine/boot/). */
BootGimmickIcon g_boot_dsgim;
void boot_ds_gimmick_step(void) { }
void boot_ds_gimmick_paint(BootRun *run) { (void)run; }
int boot_flash_on(void) { return 0; }
void boot_flash_watch(BootRun *run, u64 frame) { (void)run; (void)frame; }
void boot_slow_log(const char *what, unsigned long long *t) { (void)what; (void)t; }
const char *boot_switch(BootSwitch *s, const char *name) { (void)s; (void)name; return NULL; }
