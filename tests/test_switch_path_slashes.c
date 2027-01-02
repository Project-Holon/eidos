/*
 * tests/test_switch_path_slashes.c -- one "/" between the parts of a path
 * (host/switch/path_slashes.h).
 */

#include <string.h>

#include "port_test.h"
#include "path_slashes.h"

static void expect(const char *path, const char *want)
{
    char out[256];

    strcpy(out, path);
    switch_single_slashes(out);
    BW_CHECK_EQ(path, strcmp(out, want), 0);
}

int main(void)
{
    expect("sdmc:/switch/eidos//pokewhite.us.nds", "sdmc:/switch/eidos/pokewhite.us.nds");
    expect("sdmc:/switch///eidos//", "sdmc:/switch/eidos/");
    expect("sdmc:/switch/eidos/extract", "sdmc:/switch/eidos/extract");
    expect("sdmc:/", "sdmc:/");
    expect("", "");
    BW_REPORT("test_switch_path_slashes");
}
