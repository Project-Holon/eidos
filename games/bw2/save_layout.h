/*
 * games/bw2/save_layout.h -- sdk/save_layout.h's numbers for Black 2 and
 * White 2: a copy is 0x25FA4 bytes and the second one begins at 0x26000,
 * the table of the CRCs is at 0x25F00, and the system block (epigonoi
 * src/game/arm9/system_data.c, struct SystemData) has 0xB0 bytes with the
 * active flag where Black's is.
 */
#ifndef EIDOS_BW2_SAVE_LAYOUT_H
#define EIDOS_BW2_SAVE_LAYOUT_H

#define COPY_SIZE    0x25FA4u
#define SECOND_COPY  0x26000u
#define CRC_TABLE    0x25F00u
#define SYSTEM_ID    0x1Bu
#define SYSTEM_AT    0x19400u
#define SYSTEM_SIZE  0xB0u
#define SYSTEM_ACTIVE 0x2Cu
#define BATTLE_BOX_AT 0x20900u       /* (checked on real saves, as the party and the boxes, which are at Black's places) */
#define DAYCARE_AT   0x20D00u

/* PM_VERSION_ID and the cartridge's game code ("IREO" Black 2, "IRDO" White 2) */
#define VERSION_WHITE 22
#define VERSION_BLACK 23
#define LETTER_WHITE 'D'
#define LETTER_BLACK 'E'
#define NAME_WHITE "White 2"
#define NAME_BLACK "Black 2"

#endif
