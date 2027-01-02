/*
 * sdk/preview.c -- what the battle view asks of --preview-serve (preview.h):
 * the overlays may call the port's sdk/ alone, so the two parts that answer
 * (engine/ui/core/preview_scene.c, engine/boot/serve.c) say here who they
 * are.  With no preview every question has its plain answer.
 */
#include "preview.h"

#include <stddef.h>

static BwPreviewView g_view;
static BwPreviewServe g_serve;

void bw_preview_set_view(const BwPreviewView *v)
{
    g_view = *v;
}

void bw_preview_set_serve(const BwPreviewServe *s)
{
    g_serve = *s;
}

int bw_preview_serving(void)
{
    return g_serve.frame != NULL;
}

const u8 *bw_preview_script(u32 *size)
{
    *size = 0;
    return g_view.script != NULL ? g_view.script(size) : NULL;
}

int bw_preview_ticks(void)
{
    return g_view.ticks != NULL ? g_view.ticks() : -1;
}

static int g_made;

void bw_preview_made(void)
{
    g_made = 1;
}

int bw_preview_new(void)
{
    const int was = g_made;

    g_made = 0;
    return was;
}

int bw_preview_ticked(void)
{
    return g_view.ticked != NULL && g_view.ticked();
}

int bw_preview_frame(void)
{
    return g_serve.frame != NULL ? g_serve.frame() : 1;
}

int bw_preview_tick_over(int busy)
{
    return g_serve.tick != NULL ? g_serve.tick(busy) : 1;
}

void bw_preview_command(u32 at, int op)
{
    if (g_serve.command != NULL) {
        g_serve.command(at, op);
    }
}

void bw_preview_sound(u32 id)
{
    if (g_serve.sound != NULL) {
        g_serve.sound(id);
    }
}

void bw_preview_drawn(int ticks)
{
    if (g_serve.drawn != NULL) {
        g_serve.drawn(ticks);
    }
}
