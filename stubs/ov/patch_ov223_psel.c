/*
 * patches: src/game/ov223/psel.c PSEL_PrintSubWindow
 * keeps declarations
 *
 * The starter screen's caption on the upper screen ("The Water-type Pokemon"
 * and the name).  The type stands in the game's text, one line for each of
 * the game's own starters, so another Pokemon in the ball had the wrong one.
 * The line comes from bw_starter_caption (sdk/starter_caption.h), which
 * writes the Pokemon's first type.  With the game's own starters and their
 * types it hands back the game's line, and the function is the game's own.
 *
 * symbols:
 *   d_021BC730 0x021BC730 data ov223 a4
 *   d_021BC710 0x021BC710 data ov223 a2
 *   PSEL_UpdateWindows 0x021BAF48 thumb ov223
 *
 * PselWork (src/game/ov223/psel_types.h) at its offsets; pointers are four
 * bytes in every build that runs the overlays.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;

struct Strbuf;
struct MsgBank;
struct WordSet;
struct Bmp;
struct BmpWin;
struct GfFont;
struct PrintQueue;

#define PW(type, at) (*(type *)(p + (at)))
#define PW_HEAP     PW(u16, 0x00)
#define PW_FONT     PW(struct GfFont *, 0x18)
#define PW_QUEUE    PW(struct PrintQueue *, 0x1C)
#define PW_BANK     PW(struct MsgBank *, 0x234)
#define PW_WINDOW   PW(struct BmpWin *, 0x240)  /* windows[2] */
#define PW_FLAG     PW(u32, 0x24C)              /* winFlags[2] */

/* sdk/starter_caption.h, spelled out (docs/hooks.md) */
extern struct Strbuf *bw_starter_caption(struct MsgBank *bank, u32 line, u32 species, u32 heap);

extern struct WordSet *WORDSET_CreateDefault(u16 heapId);
extern void WORDSET_SetSlotSpeciesName(struct WordSet *words, u32 slot, u16 speciesId);
extern void WORDSET_CopyTaggedText(struct WordSet *words, struct Strbuf *dst, struct Strbuf *src);
extern u32 WORDSET_Delete(struct WordSet *words);
extern struct Strbuf *STRBUF_Create(u32 capacity, u32 heapId);
extern void STRBUF_Delete(struct Strbuf *strbuf);
extern struct Bmp *BMP_WIN_GetBmp(struct BmpWin *win);
extern void BMP_Clear(struct Bmp *bmp, u8 value);
extern u16 BMP_GetHeight(const struct Bmp *bmp);
extern u32 PRINTSYS_MeasureTextHeight(struct Strbuf *text, struct GfFont *font);
extern void PRINTSYS_PrintQueColor(struct PrintQueue *queue, struct Bmp *bmp, u32 x, s16 y, struct Strbuf *str,
                                   struct GfFont *font, u16 color);
extern int PSEL_UpdateWindows(char *p);
extern const u32 d_021BC730[];
extern const u16 d_021BC710[];

void PSEL_PrintSubWindow(char *p, int idx)
{
    struct Bmp *bmp = BMP_WIN_GetBmp(PW_WINDOW);
    struct WordSet *words = WORDSET_CreateDefault(PW_HEAP);
    struct Strbuf *text = bw_starter_caption(PW_BANK, d_021BC730[idx], d_021BC710[idx], PW_HEAP);
    struct Strbuf *buf = STRBUF_Create(0x40, PW_HEAP);
    u32 height, room;
    s16 y = 0;

    WORDSET_SetSlotSpeciesName(words, 1, d_021BC710[idx]);
    WORDSET_CopyTaggedText(words, buf, text);
    STRBUF_Delete(text);
    WORDSET_Delete(words);
    BMP_Clear(bmp, 0);
    height = (u16)PRINTSYS_MeasureTextHeight(buf, PW_FONT);
    room = BMP_GetHeight(bmp);
    if (room > height) {
        y = (s16)((room - height) / 2u);
    }
    PRINTSYS_PrintQueColor(PW_QUEUE, bmp, 0, y, buf, PW_FONT, 0x3C40);
    STRBUF_Delete(buf);
    PW_FLAG = 0;
    PSEL_UpdateWindows(p);
}
