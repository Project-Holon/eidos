/*
 * games/bw2/window_off.c -- what the shared window and picture code asks of
 * a part this program does not have, the native GPU renderer.  Each answer is the one
 * Black's program gives with that part turned off.
 */

#include "boot.h"

#include "plat_gpu.h"

#ifndef EIDOS_PS4           /* (the PS4 has no OpenGL: the native renderer is built there, build.cmake) */
/* The native renderer (plat_sdlgpu.c): not built, OpenGL draws. */
EidosGpu *eidos_gpu_create_sdl(SDL_Window *window, const char *driver) { (void)window; (void)driver; return NULL; }
const char *eidos_gpu_sdl_driver(const EidosGpu *g) { (void)g; return ""; }
void eidos_gpu_sdl_message(SDL_Window *window, const char *text) { (void)window; (void)text; }
#endif

/* The frame loop's test tools and the gimmick button (engine/boot/). */
BootGimmickIcon g_boot_dsgim;
void boot_ds_gimmick_step(void) { }
void boot_ds_gimmick_paint(BootRun *run) { (void)run; }
void boot_shots(BootRun *run) { (void)run; }
int boot_flash_on(void) { return 0; }
void boot_discord_frame(void) { }           /* (Discord: nomods.c) */
void boot_flash_watch(BootRun *run, u64 frame) { (void)run; (void)frame; }
void boot_slow_log(const char *what, unsigned long long *t) { (void)what; (void)t; }

/* A test switch, read once (engine/boot/scripted_net.c). */
const char *boot_switch(BootSwitch *s, const char *name)
{
    if (!s->read) {
        s->value = getenv(name);
        s->read = 1;
    }
    return s->value;
}
