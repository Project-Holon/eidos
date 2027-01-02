/*
 * tests/test_switch_mod_folder.c -- a mod's folder, named in ASCII
 * (host/switch/mod_folder.h).
 */

#include <string.h>

#include "port_test.h"
#include "mod_folder.h"

static void expect(const char *path, const char *want)
{
    char out[256];

    strcpy(out, path);
    switch_ascii_mod_path(out);
    BW_CHECK_EQ(path, strcmp(out, want), 0);
}

int main(void)
{
    expect("sdmc:/switch/eidos/profiles/White/mods/Pok\xC3\xA9mon Vers\xC3\xA3o Branca",
           "sdmc:/switch/eidos/profiles/White/mods/Pok_mon Vers_o Branca");
    expect("sdmc:/switch/eidos/profiles/Black/mods/\xE2\x98\x85/a/0/0/2", "sdmc:/switch/eidos/profiles/Black/mods/_/a/0/0/2");
    expect("sdmc:/switch/eidos/profiles/Black/mods/By Hand/m\xC3\xBAsica.wav",
           "sdmc:/switch/eidos/profiles/Black/mods/By Hand/m\xC3\xBAsica.wav");
    expect("sdmc:/switch/eidos/profiles/Black/mods/\xE2\x98\x85/m\xC3\xBAsica.wav",
           "sdmc:/switch/eidos/profiles/Black/mods/_/m\xC3\xBAsica.wav");
    expect("sdmc:/switch/eidos/profiles/Black/mods", "sdmc:/switch/eidos/profiles/Black/mods");
    expect("sdmc:/switch/eidos/profiles/Black/mods/", "sdmc:/switch/eidos/profiles/Black/mods/");
    expect("sdmc:/switch/eidos/profiles/Black/mods/Nuzlocke", "sdmc:/switch/eidos/profiles/Black/mods/Nuzlocke");
    expect("sdmc:/switch/eidos/profiles/Black/saves/\xC3\xA9.sav", "sdmc:/switch/eidos/profiles/Black/saves/\xC3\xA9.sav");
    BW_REPORT("test_switch_mod_folder");
}
