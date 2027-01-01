/*
 * patches: src/game/ov324/pkwd_briefing.c PKWD_BRIEFING_InitWindow
 *
 * The opening and the credits of a watched Pokestar film stand between two
 * black bars, made with a window of the DS from row 16 to 176.  Such a window
 * ends at column 255 at most, so a wide picture was cut at its right side.
 * With one screen the picture goes on outside the window too: the page round
 * it covers the bars' rows (ui/sets/battle/watch.c).
 */

typedef unsigned short u16;
typedef unsigned int u32;

#define DISPCNT 0x04000000u
#define WIN0H   0x04000040u
#define WININ   0x04000048u
#define WINOUT  0x0400004Au

#define PLANES  0x3Fu           /* every plane and the blending */

extern u16 bw_io_read16(u32 addr);
extern void bw_io_write16(u32 addr, u16 v);
extern int eidos_ui_enabled(void);

void PKWD_BRIEFING_InitWindow(void)
{
    bw_io_write16(WININ, (u16)((bw_io_read16(WININ) & ~0x3F00u) | PLANES << 8));
    bw_io_write16(WINOUT, (u16)((bw_io_read16(WINOUT) & ~0x3Fu) | (eidos_ui_enabled() ? PLANES : 0u)));
    bw_io_write16(DISPCNT + 0u, (u16)((bw_io_read16(DISPCNT) & ~0xE000u) | 2u << 13));
    bw_io_write16(WIN0H + 2u, 255u);                    /* window 1: columns 0 to 255, rows 16 to 176 */
    bw_io_write16(WIN0H + 6u, 16u << 8 | 176u);
    bw_io_write16(WIN0H, 255u);
    bw_io_write16(WIN0H + 4u, 16u << 8 | 176u);
}
