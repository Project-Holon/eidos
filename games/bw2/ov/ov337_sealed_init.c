/*
 * games/bw2/ov/ov337_sealed_init.c -- the start of overlay 337's protection
 * library.
 *
 * SEALED_CHECK_Init (0x02180BDC) opens the library's encrypted ARM code in
 * place, with the key the overlay carries.  The port's code is native and
 * was never encrypted, so there is nothing to open and it does nothing, as
 * overlay 230's loader does in Black (stubs/ov/ov230_sealed_calls.c).
 *
 * Nothing else of the library is answered here.  The game sums the ARM words
 * of a check before it calls it (GAMESYSTEM_ProcInit, and the same in the
 * battle and map change events); native code never gives that sum, so the
 * game takes its own branch for a changed copy.  docs/bw2.md says what that
 * branch does.
 */

void func_02180BDC(void) {}
