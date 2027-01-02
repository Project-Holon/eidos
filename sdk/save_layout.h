/*
 * sdk/save_layout.h -- where a save file holds what the port reads without
 * the game (save_tidy.c), and the two versions a save can be of
 * (save_move.c).
 *
 * The numbers here are Black's and White's.  Another game names a header
 * with its own in EIDOS_GAME_SAVE_H.
 *
 * The backup image as the game writes it (aletheia src/game/arm9/
 * backup_system.c, savedata.c, save_control.c; the launcher reads it the
 * same way, morphe crates/nds/src/save.rs): two copies of the save data,
 * at 0 and 0x24000, each 0x23F9C bytes.  A copy ends with the table of its
 * blocks' CRCs at 0x23F00 and a footer in its last 0x10 bytes: u32 save
 * count, u32 data size (0x23F9C), u32 id, u16 pad, u16 CRC of the table.
 * A block is its payload, then u16 count and u16 CRC.  The system block
 * (id 0x1B at 0x19400, 0x68 bytes) has the active flag at 0x2C: set while
 * a new game runs, cleared by its first save.
 */
#ifndef BW_PORT_SAVE_LAYOUT_H
#define BW_PORT_SAVE_LAYOUT_H

#ifdef EIDOS_GAME_SAVE_H
#include EIDOS_GAME_SAVE_H
#else

#define COPY_SIZE    0x23F9Cu
#define SECOND_COPY  0x24000u
#define CRC_TABLE    0x23F00u
#define SYSTEM_ID    0x1Bu
#define SYSTEM_AT    0x19400u
#define SYSTEM_SIZE  0x68u
#define SYSTEM_ACTIVE 0x2Cu
#define BATTLE_BOX_AT 0x20A00u
#define DAYCARE_AT   0x20E00u

/* The game's version ids (aletheia src/game/version.h, PM_VERSION_ID: the
 * MyStatus rom code a new game writes), the letter of the cartridge's game
 * code ("IRBO", "IRAO") and the names. */
#define VERSION_WHITE 20
#define VERSION_BLACK 21
#define LETTER_WHITE 'A'
#define LETTER_BLACK 'B'
#define NAME_WHITE "White"
#define NAME_BLACK "Black"

#endif

#endif
