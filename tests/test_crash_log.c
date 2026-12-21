/*
 * tests/test_crash_log.c -- a crash's report file (sdk/crash_log.h): the
 * header, the run's first lines and its last ones with what lies between
 * left out, lines that come in pieces, the player's folder written "~",
 * and a second report beside the first, never over it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crash_log.h"
#include "plat_dir.h"
#include "plat_save.h"

static int g_fail;

#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s\n", what); g_fail = 1; } } while (0)

static char g_text[200000];

static int collect(void *ctx, const char *name)
{
    char (*names)[256] = (char (*)[256])ctx;
    int i;

    for (i = 0; i < 4 && names[i][0] != '\0'; i++) {
    }
    if (i < 4) {
        snprintf(names[i], sizeof names[i], "%s", name);
    }
    return 0;
}

static void load(const char *path)
{
    FILE *f = fopen(path, "r");
    size_t n = f != NULL ? fread(g_text, 1, sizeof g_text - 1, f) : 0;

    g_text[n] = '\0';
    if (f != NULL) {
        fclose(f);
    }
}

int main(void)
{
    char dir[512], home[600], line[700], folder[600];
    char names[4][256];
    const char *tmp = getenv("TEMP") != NULL ? getenv("TEMP") : getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp";
    static const char head[] = "eidos crash report\neidos 9.9.9\nmods in force: one, two\n";
    int i;

#if defined(_WIN32)
    snprintf(home, sizeof home, "%s/crash_log_home", tmp);
    _putenv_s("USERPROFILE", home);
#else
    snprintf(home, sizeof home, "%s/crash_log_home", tmp);
    setenv("HOME", home, 1);
#endif
    snprintf(dir, sizeof dir, "%s/test_crash_log_%u", tmp, (unsigned)rand());
    (void)bw_plat_remove_tree(dir);
    CHECK(bw_plat_mkdirs(dir) == 0, "the test's folder is made");

    /* no folder: no file, the caller reports on stderr alone */
    CHECK(bw_crash_log_begin("nothing") == 0, "no report file before a folder is given");

    bw_crash_log_folder(dir, "eidos 9.9.9\nmods in force: one, two");
    /* 300 lines: the first 40 kept, then 300 - 40 - 80 = 180 left out,
     * then the last 80.  Line 0 names the player's folder; line 299 comes
     * in three pieces; a carriage return is dropped. */
    for (i = 0; i < 300; i++) {
        if (i == 0) {
            snprintf(line, sizeof line, "line 0 from %s/extract\r\n", home);
            bw_crash_log_line(line, strlen(line));
        } else if (i == 299) {
            bw_crash_log_line("line 2", 6);
            bw_crash_log_line("99 in", 5);
            bw_crash_log_line(" pieces\n", 8);
        } else {
            snprintf(line, sizeof line, "line %d\n", i);
            bw_crash_log_line(line, strlen(line));
        }
    }
    bw_crash_log_line("unfinished", 10);

    CHECK(bw_crash_log_begin("the game stopped (test)") == 1, "the report is made");
    bw_crash_log_say("  frame  0  exe+0x%x\n", 0x1234);
    bw_crash_log_end();
    CHECK(bw_crash_log_begin("a second stop") == 1, "a second report is made");
    bw_crash_log_end();

    memset(names, 0, sizeof names);
    snprintf(folder, sizeof folder, "%s/crashes", dir);
    CHECK(bw_plat_list_dir(folder, collect, names) == 0, "crashes/ is there");
    CHECK(names[0][0] != '\0' && names[1][0] != '\0' && names[2][0] == '\0', "two reports, one each");
    for (i = 0; i < 2; i++) {
        char path[1200];

        snprintf(path, sizeof path, "%s/%s", folder, names[i]);
        load(path);
        if (strstr(g_text, "a second stop") != NULL) {
            continue;
        }
        CHECK(strncmp(g_text, head, sizeof head - 1) == 0, "the header");
        CHECK(strstr(g_text, "  line 0 from ~/extract\n") != NULL, "the player's folder written ~");
        CHECK(strstr(g_text, "crash_log_home") == NULL, "no trace of the folder's name");
        CHECK(strstr(g_text, "  line 39\n") != NULL && strstr(g_text, "  line 40\n") == NULL,
              "the first 40 lines, not the 41st");
        CHECK(strstr(g_text, "  (180 lines left out)\n") != NULL, "what lies between is counted");
        CHECK(strstr(g_text, "  line 219\n") == NULL && strstr(g_text, "  line 220\n") != NULL,
              "the last 80 lines");
        CHECK(strstr(g_text, "  line 299 in pieces\n") != NULL, "a line in pieces is one line");
        CHECK(strstr(g_text, "  unfinished\n") != NULL, "the unfinished line is there");
        CHECK(strstr(g_text, "\r") == NULL, "no carriage return");
        CHECK(strstr(g_text, "The report:\nthe game stopped (test)\n  frame  0  exe+0x1234\n") != NULL,
              "the report itself");
    }
    (void)bw_plat_remove_tree(dir);
    if (!g_fail) {
        printf("test_crash_log: ok\n");
    }
    return g_fail;
}
