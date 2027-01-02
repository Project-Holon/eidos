/*
 * host/preview_calls.c -- the module's preview_* imports (sdk/wasm_host.h),
 * answered by host/preview.c.
 */
#include "host.h"

int  preview_host_start(const char *name);
int  preview_host_take(char *out, unsigned cap);
void preview_host_say(const char *line);
void preview_host_picture(const uint8_t *rgb, unsigned w, unsigned h, unsigned frame);

u32 w2c_eidos_preview_start(struct w2c_eidos *e, u32 name)
{
    const char *s = (const char *)host_ptr(name, 1);

    (void)e;
    return (u32)(s != NULL ? preview_host_start(s) : -1);
}

u32 w2c_eidos_preview_take(struct w2c_eidos *e, u32 out, u32 cap)
{
    (void)e;
    return (u32)preview_host_take(cap != 0u ? (char *)host_ptr(out, cap) : NULL, cap);
}

void w2c_eidos_preview_say(struct w2c_eidos *e, u32 line)
{
    const char *s = (const char *)host_ptr(line, 1);

    (void)e;
    if (s != NULL) {
        preview_host_say(s);
    }
}

void w2c_eidos_preview_picture(struct w2c_eidos *e, u32 rgb, u32 w, u32 h, u32 frame)
{
    (void)e;
    if (w <= 1920u && h <= 1080u) {
        preview_host_picture((const uint8_t *)host_ptr(rgb, w * h * 3u), w, h, frame);
    }
}
