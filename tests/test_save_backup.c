/*
 * tests/test_save_backup.c -- each save keeps the one before it
 * (sdk/save_backup.h).  No game data.
 */

#include <stdio.h>
#include <string.h>

#include "plat_dir.h"
#include "plat_save.h"
#include "port_test.h"
#include "save.h"
#include "save_backup.h"

#define DIR_ "save_backup_work"

static int g_n;
static char g_last[300];

static int seen(void *ctx, const char *name)
{
    (void)ctx;
    g_n++;
    snprintf(g_last, sizeof g_last, "%s", name);
    return 0;
}

static int count(const char *dir)
{
    g_n = 0;
    g_last[0] = '\0';
    (void)bw_plat_list_dir(dir, seen, NULL);
    return g_n;
}

static void put(const char *path, const char *text)
{
    BW_CHECK_EQ("written", bw_save_write_atomic(path, text, (u32)strlen(text)), 0);
}

static int holds(const char *path, const char *text)
{
    u8 b[64] = { 0 };

    return bw_save_read(path, b, sizeof b) == (long)strlen(text) && memcmp(b, text, strlen(text)) == 0;
}

int main(void)
{
    const char *save = DIR_ "/pokeblack.sav", *none = DIR_ "/new.sav", *slot = DIR_ "/slots/save2.sav";
    char p[400];
    int n, had;

    (void)bw_plat_mkdirs(DIR_ "/slots");
    (void)remove(none);
    had = count(DIR_ "/backups");               /* (a run before this one's) */
    put(save, "one");
    bw_save_backup_begin();
    BW_CHECK_EQ("no file yet: nothing to keep", bw_save_backup(none), 0);
    BW_CHECK_EQ("the save is kept", bw_save_backup(save), 1);
    BW_CHECK_EQ("one more backup", count(DIR_ "/backups"), had + 1);
    BW_CHECK_EQ("its name", strncmp(g_last, "pokeblack 20", 12) == 0 && strstr(g_last, ".bak") != NULL, 1);
    BW_CHECK_EQ("the save itself stays", holds(save, "one"), 1);
    put(save, "two, half");
    BW_CHECK_EQ("the same save writes again: not kept twice", bw_save_backup(save), 0);
    put(save, "two");
    BW_CHECK_EQ("still one more", count(DIR_ "/backups"), had + 1);

    bw_save_backup_begin();                     /* (within the same second) */
    BW_CHECK_EQ("the next save keeps the last", bw_save_backup(save), 1);
    BW_CHECK_EQ("two more", count(DIR_ "/backups"), had + 2);
    put(save, "three");
    n = bw_save_backup_now(save) + bw_save_backup_now(save);
    BW_CHECK_EQ("a joined player's: each time", n, 2);
    BW_CHECK_EQ("four more", count(DIR_ "/backups"), had + 4);

    put(slot, "slot two");
    BW_CHECK_EQ("another file of the same save", bw_save_backup(slot), 1);
    snprintf(p, sizeof p, DIR_ "/slots/backups/%s", (count(DIR_ "/slots/backups"), g_last));
    BW_CHECK_EQ("beside its own folder, whole", holds(p, "slot two"), 1);
    BW_CHECK_EQ("no path", bw_save_backup(""), 0);
    BW_REPORT("test_save_backup");
}
