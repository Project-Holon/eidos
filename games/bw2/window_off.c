/*
 * games/bw2/window_off.c -- what the shared window and picture code asks of
 * parts this program does not have: the mods' panel and the native GPU renderer.  Each
 * answer is the one Black's program gives with that part turned off.
 */

#include "boot.h"

#include "mod_panel.h"
#include "mod_panel_draw.h"
#include "plat_gpu.h"

/* The native renderer (plat_sdlgpu.c): not built, OpenGL draws. */
EidosGpu *eidos_gpu_create_sdl(SDL_Window *window, const char *driver) { (void)window; (void)driver; return NULL; }
const char *eidos_gpu_sdl_driver(const EidosGpu *g) { (void)g; return ""; }
void eidos_gpu_sdl_message(SDL_Window *window, const char *text) { (void)window; (void)text; }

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

/* The game's language (sdk/langmap.c): English. */
int bw_lang_language(void) { return 2; }

/* The frame loop's test tools and the gimmick button (engine/boot/). */
BootGimmickIcon g_boot_dsgim;
void boot_ds_gimmick_step(void) { }
void boot_ds_gimmick_paint(BootRun *run) { (void)run; }
void boot_mp_wait_saves(BootRun *run) { (void)run; }
void boot_shots(BootRun *run) { (void)run; }
int boot_flash_on(void) { return 0; }
void boot_flash_watch(BootRun *run, u64 frame) { (void)run; (void)frame; }
void boot_slow_log(const char *what, unsigned long long *t) { (void)what; (void)t; }
const char *boot_switch(BootSwitch *s, const char *name) { (void)s; (void)name; return NULL; }
