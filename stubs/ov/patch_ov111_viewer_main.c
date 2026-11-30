/*
 * patches: src/game/ov111/viewer_main.c VIEWER_MAIN_SetupBgSlot
 * keeps declarations
 *
 * The Trainer Card's picture of its trainer in the avatar's look
 * (docs/multiplayer.md, "The intro"; engine/avatar/avatar.h).  The card
 * screen loads its background through this function first, with the card
 * it shows in its work (ViewerWork.info, the card's profile): the port is
 * told whose card it is (bw_mp_trainer_card_shown, sdk/mp_trainer.h), so
 * the picture takes the player's own look on the player's own card, the
 * other player's look on the card of another player of the multiplayer
 * game, and the game's own colours on any other card.
 *
 * After that call this is the game's own function.
 *
 * symbols:
 *   ARC_UTIL_UploadPaletteFromArchiveWhole 0x02049B40 arm
 *   ARC_UTIL_LoadPaletteBlockFromArchive 0x02049F34 arm
 *   d_021C8E20 0x021C8E20 data ov111 a4
 *
 * The game's own record
 * ---------------------
 * ViewerWork (src/game/ov111/viewer_types.h): heap 0x0 (u16), info 0x28,
 * plttRes 0x31E8, pltt 0x31EC.  ViewerInfo: kind 0x00.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* sdk/mp_trainer.h, spelled out (docs/hooks.md). */
extern void bw_mp_trainer_card_shown(const u8 *info);

void ARC_UTIL_UploadPaletteFromArchiveWhole(u32 archiveID, u32 memberIdx, u32 kind, u32 dest, u32 size, u16 flags);
void *ARC_UTIL_LoadPaletteBlockFromArchive(u32 archiveID, u32 memberIdx, void *unpackedOut, u16 flags);
extern const u32 d_021C8E20[][2];

#define VW_HEAP(p)     (*(u16 *)((u8 *)(p) + 0x0))
#define VW_INFO(p)     (*(u8 **)((u8 *)(p) + 0x28))
#define VW_PLTTRES(p)  (*(void **)((u8 *)(p) + 0x31E8))
#define VW_PLTT(p)     ((void *)((u8 *)(p) + 0x31EC))

void VIEWER_MAIN_SetupBgSlot(void *p, int k, int alt)
{
    int j = 1;
    u32 file;

    (void)alt;
    bw_mp_trainer_card_shown(VW_INFO(p));
    if (VW_INFO(p)[0] == 0x14) {
        j = 0;
    } else if (VW_INFO(p)[0] != 0x15) {
        k = 6;
    }
    file = d_021C8E20[k][j];
    ARC_UTIL_UploadPaletteFromArchiveWhole(0x28, file, 4, 0, 0x200, VW_HEAP(p));
    VW_PLTTRES(p) = ARC_UTIL_LoadPaletteBlockFromArchive(0x28, file, VW_PLTT(p), VW_HEAP(p));
}
