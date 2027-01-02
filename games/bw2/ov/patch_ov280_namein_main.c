/*
 * patches: src/game/ov280/namein_graphic_main.c NAMEIN_GRAPHIC_Main
 *
 * The name entry's main step tells the one-screen interface the screen's
 * work each frame (bw_ui_namein_seen), as
 * stubs/ov/patch_ov194_namein_main.c has it for Black.  The step is the same
 * here, the work is not: display 0x00, icon 0x274, callback 0x2B4, printSys
 * 0x2C8 (NameinGraphicWork, ov280/namein_graphic_shared_types.h).
 *
 * symbols:
 *   PRINTSYS_QUE_Main  0x02021A3C  thumb  arm9
 */

typedef unsigned char u8;
typedef unsigned int u32;

struct PrintQueue;
struct NameinGraphicCallback;

extern void bw_ui_namein_seen(const void *work);

void NAMEIN_GRAPHIC_RunCallback(struct NameinGraphicCallback *callback);
void NAMEIN_GRAPHIC_DrawDisplay(u8 *display);
u32 PRINTSYS_QUE_Main(struct PrintQueue *queue);
void NAMEIN_GRAPHIC_FlushIconOam(u8 *icon);
unsigned NAMEIN_GRAPHIC_GetCallbackState(struct NameinGraphicCallback *callback);

enum { NW_DISPLAY = 0x000, NW_ICON = 0x274, NW_CALLBACK = 0x2B4, NW_PRINTSYS = 0x2C8 };

int NAMEIN_GRAPHIC_Main(int a, int b, int c, u8 *p)
{
    struct NameinGraphicCallback *callback = (struct NameinGraphicCallback *)(p + NW_CALLBACK);

    (void)a;
    (void)b;
    (void)c;
    bw_ui_namein_seen(p);
    NAMEIN_GRAPHIC_RunCallback(callback);
    NAMEIN_GRAPHIC_DrawDisplay(*(u8 **)(p + NW_DISPLAY));
    PRINTSYS_QUE_Main(*(struct PrintQueue **)(p + NW_PRINTSYS));
    NAMEIN_GRAPHIC_FlushIconOam(p + NW_ICON);
    return NAMEIN_GRAPHIC_GetCallbackState(callback) != 0;
}
