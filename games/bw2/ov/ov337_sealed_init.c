/*
 * games/bw2/ov/ov337_sealed_init.c -- the start of overlay 337's protection
 * library.
 *
 * SEALED_CHECK_Init (0x02180BDC) opens the library's encrypted ARM code in
 * place, with the key the overlay carries.  The port's code is native and
 * was never encrypted, so there is nothing to open and it does nothing, as
 * overlay 230's loader does in Black (stubs/ov/ov230_sealed_calls.c).
 *
 * What the library's checks answer is in games/bw2/cartridge_check.c.
 */

void func_02180BDC(void) {}
