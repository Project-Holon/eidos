/*
 * games/bw2/ov_white2/ov165_sealed_init.c -- overlay 165's static
 * initialisers and its cartridge check, at White 2's addresses.
 * games/bw2/ov/ov165_sealed_init.c says what they are.
 */

#include "../cartridge_check.h"

void func_021A3414(void) {}
void func_021A37CC(void) {}
void func_021A3AC4(void) {}
void func_021A4498(void) {}
void func_021A49D0(void) {}

FOLDED_ENTRY void *func_021A3368(void *(*done)(void *arg0, void *arg1), void *arg0, void *arg1)
{
    FOLDED_WORDS(bw2_check_overlay165, done, arg0, arg1);
}
