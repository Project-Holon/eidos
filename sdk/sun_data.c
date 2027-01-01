/*
 * sdk/sun_data.c -- the bytes of assets/battle-sun.dat, the numbers for the light on the battle's Pokemon.
 *
 * The 64-bit program has them once, in the program itself, and its game modules ask it.  A build that is one program has
 * them in it as well (EIDOS_SUN_BUILT_IN).  The 32-bit Windows program has no room for them, its code has to end below
 * the DS's memory (cmake/check_image.cmake): it reads the file beside it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sun_data.h"

#if defined(__wasm__)
#include "wasm_host.h"

int bw_sun_data(u32 at, void *out, u32 n)
{
    return bw_host_sun_data(at, out, n);
}

#elif defined(EIDOS_SUN_BUILT_IN)

#include "sun_words.h"

int bw_sun_data(u32 at, void *out, u32 n)
{
    if (at > eidos_sun_size || n > eidos_sun_size - at) {
        return -1;
    }
    memcpy(out, (const u8 *)eidos_sun_words + at, n);
    return 0;
}

#else

extern int bw_os_exe_dir(char *out, size_t n) __attribute__((weak));

int bw_sun_data(u32 at, void *out, u32 n)
{
    const char *own = getenv("EIDOS_SUN_DATA");         /* (tests) */
    char path[1200], dir[1024];
    FILE *f;
    int ok;

    if (own == NULL && (bw_os_exe_dir == NULL || bw_os_exe_dir(dir, sizeof dir) != 0)) {
        return -1;
    }
    snprintf(path, sizeof path, "%s%s", own != NULL ? own : dir, own != NULL ? "" : "/battle-sun.dat");
    if ((f = fopen(path, "rb")) == NULL) {
        return -1;
    }
    ok = fseek(f, (long)at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
    fclose(f);
    return ok ? 0 : -1;
}

#endif
