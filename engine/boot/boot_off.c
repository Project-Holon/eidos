/*
 * engine/boot/boot_off.c -- the program of a build without the game's boot
 * (EIDOS_BOOT=OFF, CMakeLists.txt): it says so and exits 0.  The macOS check
 * in CI is such a build.
 */

#include <stdio.h>

#include "port.h"

int main(void)
{
    printf("eidos_boot: built with EIDOS_BOOT=OFF, so the game's boot is not linked into this program (data root '%s'). "
           "Configure with -DEIDOS_BOOT=ON; docs/boot.md has the details.\n", bw_data_root());
    return 0;
}
