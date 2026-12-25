/*
 * engine/access/test/held_test.c -- EIDOS_HELD_TEST=file: while a multiplayer
 * game is held no test script runs, so this file's lines are the keys then.
 * A line that is added is done once: T, F9, START (the host starts again).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../access.h"
#include "mp.h"

void acc_held_test(void)
{
    static long at;
    const char *path = getenv("EIDOS_HELD_TEST");
    char line[32];
    FILE *f = path != NULL ? fopen(path, "rb") : NULL;

    if (f == NULL) {
        return;
    }
    if (fseek(f, at, SEEK_SET) == 0 && fgets(line, (int)sizeof line, f) != NULL && strchr(line, '\n') != NULL) {
        at = ftell(f);
        fprintf(stderr, "eidos: held test: %s", line);
        if (strncmp(line, "T", 1) == 0) {
            acc_key_event(ACC_KEY_T, 0);
        } else if (strncmp(line, "F9", 2) == 0) {
            acc_key_event(66, 0);
        } else if (strncmp(line, "START", 5) == 0) {
            (void)bw_mp_start();
        }
    }
    fclose(f);
}
