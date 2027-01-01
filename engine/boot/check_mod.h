/*
 * engine/boot/check_mod.h -- `--check-mod PATH` (engine/boot/check_mod.c).
 */
#ifndef EIDOS_BOOT_CHECK_MOD_H
#define EIDOS_BOOT_CHECK_MOD_H

/* Called before anything of the game starts.  1 when the command line asks
 * for a check: it is done, and *status is the program's exit code. */
int boot_check_mod(int argc, char **argv, int *status);

#endif
