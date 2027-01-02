/*
 * engine/ui/field/weather.c -- the field's weather sprites over the whole view.
 *
 * Snow, rain and a sandstorm's grains are sprites on the DS main screen, so
 * on a wide window they stopped at the DS's 256 pixels in the middle of the
 * world (#80).  The game keeps them in x -64..320 and y -64..256: this draws
 * the game's own sprites, where they are now, from the view's top left
 * corner, and that field of them again beside and below itself as often as
 * the view needs it.  The game's own unit of sprites is not drawn meanwhile
 * (CLACT_SetUnitDrawEnable, set again by every frame of the field's view).
 *
 * The weather's sheets (the small sand, the blizzard's flurry, the storms'
 * streaks) are one quad in the 3D: stubs/ov/patch_ov021_field_3dbg.c widens
 * it to the view.
 *
 * The records read (aletheia src/game/ov021/weather_task_types.h): WeatherSys,
 * WeatherTaskSys, WeatherParticle, WeatherKindDef.
 */

#include "field.h"

extern void CLACT_SetUnitDrawEnable(void *unit, u32 enable) WEAK;
extern u32 CLACT_GetActorDrawEnable(void *actor) WEAK;
extern s16 CLACT_GetActorSurfacePosAxis(void *actor, u32 space, u32 axis) WEAK;
extern u16 CLACT_GetActorAnimSeq(void *actor) WEAK;
extern u16 CLACT_GetActorAnimIndex(void *actor) WEAK;

#define FM_WEATHER      0x20u   /* FieldMap.weather */
#define WS_BANK         0x18u   /* WeatherSys.textureBank: the unit of every weather sprite */
#define WS_TASKS        0x20u   /* WeatherSys.tasks[2] */
#define WT_KIND         0x20u   /* WeatherTaskSys.kind */
#define WT_HEAD         0x774u  /* WeatherTaskSys.particleHead */
#define WP_ACTOR        0x04u   /* WeatherParticle.actor */
#define WP_NEXT         0x34u   /* WeatherParticle.next */
#define WP_MAX          32      /* WEATHER_PARTICLE_MAX */
#define SPAN_X          384     /* the game's sprites: x -64..320, */
#define SPAN_Y          320     /* y -64..256 */
#define SPAN_LO         (-64)

/* How much of the sprites shows, 0..255: the screen's master brightness and the brightness effect over the sprites
 * (a fade of the whole screen), as the world under them has it. */
static u32 shown_alpha(void)
{
    const u32 mb = bw_io_read16(0x0400006Cu), bld = bw_io_read16(0x04000050u);
    u32 off = 0, y;

    if (((mb >> 14) & 3u) == 1u || ((mb >> 14) & 3u) == 2u) {
        off = mb & 0x1Fu;
    }
    if (((bld >> 6) & 3u) >= 2u && (bld & 0x10u) != 0u) {
        y = bw_io_read16(0x04000054u) & 0x1Fu;
        off = y > off ? y : off;
    }
    return off >= 16u ? 0u : 255u * (16u - off) / 16u;
}

static void draw_at(EidosUiCtx *c, const UiImage *im, int gx, int gy, float s, u32 alpha)
{
    const int cw = c->canvas->w, ch = c->canvas->h;
    int px, py;

    if ((float)gx * s >= (float)cw || (float)gy * s >= (float)ch || (float)(gx + im->w) * s <= 0.0f
        || (float)(gy + im->h) * s <= 0.0f) {
        return;
    }
    for (py = 0; py < im->h; py++) {
        const int y0 = (int)((float)(gy + py + 1024) * s + 0.5f) - (int)(1024.0f * s + 0.5f);
        const int y1 = (int)((float)(gy + py + 1025) * s + 0.5f) - (int)(1024.0f * s + 0.5f);

        for (px = 0; px < im->w; px++) {
            const u8 *q = im->rgba + ((size_t)py * (size_t)im->w + (size_t)px) * 4u;
            const int x0 = (int)((float)(gx + px + 1024) * s + 0.5f) - (int)(1024.0f * s + 0.5f);
            const int x1 = (int)((float)(gx + px + 1025) * s + 0.5f) - (int)(1024.0f * s + 0.5f);

            if (q[3] != 0 && x1 > x0 && y1 > y0) {
                ui_fill(c, x0, y0, x1 - x0, y1 - y0, ((u32)q[0] << 16) | ((u32)q[1] << 8) | q[2], alpha);
            }
        }
    }
}

void field_weather(EidosUiCtx *c, const FieldNow *f)
{
    u8 *ws = f->fm != NULL ? rdp(f->fm, FM_WEATHER) : NULL;
    void *bank = ws != NULL ? rdp(ws, WS_BANK) : NULL;
    const u32 dispcnt = bw_io_read32(0x04000000u);
    float s, ox, oy;
    u32 alpha;
    int t, drawn = 0;

    if (bank == NULL || CLACT_SetUnitDrawEnable == NULL || CLACT_GetActorSurfacePosAxis == NULL || !ui_dsmap_ready()) {
        return;
    }
    CLACT_SetUnitDrawEnable(bank, 0);
    alpha = shown_alpha();
    if (alpha == 0u || (dispcnt & 0x1000u) == 0u) {     /* (the sprites are off) */
        return;
    }
    field_world_place(c, &s, &ox, &oy);
    for (t = 0; t < 2; t++) {
        u8 *task = rdp(ws, WS_TASKS + 4u * (u32)t);
        const u8 *kind = task != NULL ? rdp(task, WT_KIND) : NULL;
        u8 *head = kind != NULL ? rdp(task, WT_HEAD) : NULL, *p = head;
        UiSheet sheet = { "a/0/5/6", 0, 0, 0, 0 };
        int n;

        if (head == NULL || rd16(kind, 2) == 0) {       /* WeatherKindDef.hasSprites */
            continue;
        }
        sheet.chr = rd16(kind, 6);
        sheet.clr = rd16(kind, 8);
        sheet.cer = rd16(kind, 0xA);
        sheet.anr = rd16(kind, 0xC);
        for (n = 0; n < WP_MAX && p != NULL; n++) {
            void *actor = rdp(p, WP_ACTOR);

            if (actor != NULL && CLACT_GetActorDrawEnable(actor) != 0) {
                int iox = 0, ioy = 0, x, y, x0, y0;
                const UiImage *im = ui_cell_picture(&sheet, (int)CLACT_GetActorAnimSeq(actor),
                                                    (int)CLACT_GetActorAnimIndex(actor), 4096, &iox, &ioy);

                x0 = CLACT_GetActorSurfacePosAxis(actor, 0, 0);
                y0 = CLACT_GetActorSurfacePosAxis(actor, 0, 1);
                for (y = y0; im != NULL && (float)(y + SPAN_LO) * s < (float)c->canvas->h; y += SPAN_Y) {
                    for (x = x0; (float)(x + SPAN_LO) * s < (float)c->canvas->w; x += SPAN_X) {
                        draw_at(c, im, x + iox, y + ioy, s, alpha);
                    }
                }
                drawn++;
            }
            p = rdp(p, WP_NEXT);
            if (p == head) {
                break;
            }
        }
    }
    if (getenv("EIDOS_UI_WEATHER_LOG") != NULL && (bw_input_frame_number() % 60u) == 0u) {
        fprintf(stderr, "eidos: ui field weather: frame %u, %d sprites, alpha %u\n", (unsigned)bw_input_frame_number(), drawn,
                (unsigned)alpha);
    }
}

/* The game draws its weather sprites itself again (every frame, before the scene's recipe, and when the one-screen
 * interface goes off). */
void eidos_ui_field_weather_release(void)
{
    FieldNow f;
    u8 *ws;
    void *bank;

    if (CLACT_SetUnitDrawEnable != NULL && field_now(&f) && (ws = rdp(f.fm, FM_WEATHER)) != NULL
        && (bank = rdp(ws, WS_BANK)) != NULL) {
        CLACT_SetUnitDrawEnable(bank, 1);
    }
}
