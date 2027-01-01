/*
 * engine/boot/vita_start.h -- the PS Vita's start and end of a program
 * (vita.c, pairs.c), for the two programs' main files.
 */
#ifndef EIDOS_BOOT_VITA_START_H
#define EIDOS_BOOT_VITA_START_H

char **boot_vita_args(int *argc);
int boot_vita_kubridge_ok(void);
void boot_vita_next(void);              /* pairs.c: the last thing a program does */

#endif
