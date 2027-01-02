/*
 * function: STARTMENU_StateConfirmPrompt
 * address:  0x021BA6B0
 * packet:   pkt_ov088_021BA6B0
 * region:   ov088
 * compiler: dsi/1.1p1
 * flags:    -O4,p
 * lang:     c99
 * isa:      thumb
 * patches: src/game/ov088/startmenu.c STARTMENU_StateConfirmPrompt
 *
 * The title menu's question with a page of text, A and B: the game asks it
 * before a new game over a save.  Here it also asks before Continue on a save
 * with Pokemon or moves of a mod that is off (sdk/save_lock.h): A goes on as
 * Continue does, B back to the rows.  Without that it is the game's.
 *
 * original status:   EXACT
 *
 * symbols:
 *   KEY_GetTrg  0x020362DC  arm
 *   GFL_USE_PlaySeDefaultVolume  0x020061E4  thumb
 *   PRINTSYS_QUE_Main  0x0201C4E4  thumb
 *   PRINTSYS_QUE_IsExistTarget  0x0201C6C4  thumb
 *   PRINTSYS_QUE_IsFinished  0x0201C6B4  thumb
 *   PRINTSYS_PrintQueColor  0x0201C724  thumb
 *   BMP_WIN_Create  0x020450F0  arm
 *   BMP_WIN_GetBmp  0x02045770  arm
 *   BMP_WIN_MakeScreen  0x02045374  arm
 *   BMP_WIN_TransferChars  0x02045334  arm
 *   BG_SYS_ChangeScroll  0x02041EE4  arm
 *   BG_SYS_MarkTileDirty  0x02041B6C  arm
 *   STRBUF_Create  0x020457B0  arm
 *   STRBUF_SetStringN  0x02045994  arm
 *   STRBUF_Delete  0x02045808  arm
 *   STARTMENU_BeginFadeIn  0x021BC080  thumb  ov088
 *   STARTMENU_BeginSelectAnim  0x021BC0AC  thumb  ov088
 *   STARTMENU_PaintRowPalette  0x021BB810  thumb  ov088
 *   STARTMENU_RowTileY  0x021BB840  thumb  ov088
 *   STARTMENU_ShowRowActors  0x021BB9DC  thumb  ov088
 *   STARTMENU_DrawFrameBox  0x021BBA64  thumb  ov088
 *   STARTMENU_OpenConfirmWindow  0x021BBBAC  thumb  ov088
 *   STARTMENU_CloseDescWindow  0x021BBD10  thumb  ov088
 */

typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;

extern u32 KEY_GetTrg(void);
extern void GFL_USE_PlaySeDefaultVolume(u32 se);
extern void PRINTSYS_QUE_Main(void *que);
extern int PRINTSYS_QUE_IsExistTarget(void *que, void *bmp);
extern int PRINTSYS_QUE_IsFinished(void *que);
extern void PRINTSYS_PrintQueColor(void *que, void *bmp, int x, int y, void *text, void *font, int color);
extern void *BMP_WIN_Create(int layer, int x, int y, int w, int h, int palette, int dir);
extern void *BMP_WIN_GetBmp(void *window);
extern void BMP_WIN_MakeScreen(void *window);
extern void BMP_WIN_TransferChars(void *window);
extern void BG_SYS_ChangeScroll(u32 layer, int op, int value);
extern void BG_SYS_MarkTileDirty(unsigned layer);
extern void *STRBUF_Create(unsigned room, unsigned heap);
extern void STRBUF_SetStringN(void *to, const unsigned short *from, unsigned n);
extern void STRBUF_Delete(void *text);
extern int STARTMENU_BeginFadeIn(char *work, int next);
extern int STARTMENU_BeginSelectAnim(char *work, int next);
extern void STARTMENU_PaintRowPalette(char *work, u32 row, s8 tileY, u8 palette);
extern s8 STARTMENU_RowTileY(char *work, s8 y);
extern void STARTMENU_ShowRowActors(char *work, int flag);
extern void STARTMENU_DrawFrameBox(u8 x, u8 y, u8 w, u8 h, u8 layer);
extern void STARTMENU_OpenConfirmWindow(char *work);
extern void STARTMENU_CloseDescWindow(char *work, int mode);

extern int bw_save_lock_asking(void);
extern void bw_save_lock_ask(int on);
extern void bw_save_lock_open(void);
extern unsigned int bw_save_lock_units(int i, unsigned short *out, unsigned int room, unsigned int wide);

/* StartMenuWork */
#define FONT(p)        (*(void **)((p) + 0x58))
#define PRINT_SYS(p)   (*(void **)((p) + 0x68))
#define DESC(p)        (*(void **)((p) + 0xF0))
#define DESC_OPEN(p)   (*(u8 *)((p) + 0xF4))
#define ROW_IDS(p)     ((u8 *)((p) + 0x120))
#define CURSOR(p)      (*(u8 *)((p) + 0x128))
#define SELECTED(p)    (*(u8 *)((p) + 0x129))
#define SUB_STATE(p)   (*(u8 *)((p) + 0x12A))
#define CURSOR_TILE(p) (*(s8 *)((p) + 0x12F))

/* STARTMENU_OpenConfirmWindow with our words */
static void open_lock_window(char *p)
{
    static const int k_y[4] = { 0, 0x18, 0x80, 0x90 };
    u16 text[400];
    int i;

    DESC(p) = BMP_WIN_Create(0, 2, 2, 0x1e, 0x14, 5, 1);
    for (i = 0; i < 4; i++) {
        const u32 n = bw_save_lock_units(i, text, 400, 36);
        void *s = STRBUF_Create(n, 0xb);

        STRBUF_SetStringN(s, text, n);
        PRINTSYS_PrintQueColor(PRINT_SYS(p), BMP_WIN_GetBmp(DESC(p)), 0, k_y[i], s, FONT(p), i == 0 ? 0x14c0 : 0x440);
        DESC_OPEN(p) = 1;
        STRBUF_Delete(s);
    }
    BMP_WIN_MakeScreen(DESC(p));
    BG_SYS_MarkTileDirty(0);
    STARTMENU_DrawFrameBox(0x20, 1, 0x20, 0x16, 2);
    BG_SYS_ChangeScroll(1, 0, 0x100);
    BG_SYS_ChangeScroll(1, 3, 0);
    BG_SYS_ChangeScroll(2, 0, 0x100);
    BG_SYS_ChangeScroll(2, 3, 0);
    STARTMENU_ShowRowActors(p, 0);
}

int STARTMENU_StateConfirmPrompt(char *p)
{
    const int lock = bw_save_lock_asking();

    switch (SUB_STATE(p)) {
    case 0:
        if (!lock && ROW_IDS(p)[0] == 1) {
            SELECTED(p) = 1;
            SUB_STATE(p) = 0;
            return STARTMENU_BeginFadeIn(p, 1);
        }
        if (lock) {
            open_lock_window(p);
        } else {
            STARTMENU_OpenConfirmWindow(p);
        }
        SUB_STATE(p)++;
        break;
    case 1:
        if (PRINTSYS_QUE_IsFinished(PRINT_SYS(p)) == 1)
            SUB_STATE(p)++;
        break;
    case 2:
        if (!lock && (KEY_GetTrg() & 1)) {
            GFL_USE_PlaySeDefaultVolume(0x54c);
            STARTMENU_CloseDescWindow(p, 1);
            SELECTED(p) = 1;
            SUB_STATE(p) = 0;
            return STARTMENU_BeginFadeIn(p, 1);
        }
        if (KEY_GetTrg() & (lock ? 3 : 2)) {
            const int go = lock && (KEY_GetTrg() & 1);

            GFL_USE_PlaySeDefaultVolume(go ? 0x54c : 0x551);
            STARTMENU_CloseDescWindow(p, 0);
            STARTMENU_PaintRowPalette(p, ROW_IDS(p)[CURSOR(p)], STARTMENU_RowTileY(p, CURSOR_TILE(p)), 2);
            SUB_STATE(p) = 0;
            bw_save_lock_ask(0);
            if (go) {
                bw_save_lock_open();
                return STARTMENU_BeginSelectAnim(p, 7);     /* as A on Continue */
            }
            return 5;
        }
        break;
    }
    PRINTSYS_QUE_Main(PRINT_SYS(p));
    if (DESC_OPEN(p) != 0 && PRINTSYS_QUE_IsExistTarget(PRINT_SYS(p), BMP_WIN_GetBmp(DESC(p))) == 0) {
        BMP_WIN_TransferChars(DESC(p));
        DESC_OPEN(p) = 0;
    }
    return 8;
}
