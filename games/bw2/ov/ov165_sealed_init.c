/*
 * games/bw2/ov/ov165_sealed_init.c -- overlay 165's static initialisers.
 *
 * The party screen's overlay carries its own copy of the protection library.
 * Its five initialisers (tables.py, KNOWN_SINIT) run when the overlay is
 * loaded, and each opens one range of the library's encrypted ARM code in
 * place.  The port's code is native and was never encrypted, so there is
 * nothing to open and they do nothing, as overlay 230's do in Black
 * (stubs/ov/ov230_sealed_calls.c).
 *
 * What the library's check answers is in games/bw2/cartridge_check.c.
 */

void func_021A33D4(void) {}
void func_021A378C(void) {}
void func_021A3A84(void) {}
void func_021A4458(void) {}
void func_021A4990(void) {}
