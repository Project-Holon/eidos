/*
 * sdk/save_backup.c -- the save before the one being written is kept
 * (save_backup.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "plat_dir.h"
#include "plat_save.h"
#include "plat_thread.h"
#include "save.h"
#include "save_backup.h"

#define PATH_LEN  1200
#define KEPT_MOST 64u           /* files of one save: itself and its mods' */
#define SIZE_MOST (8u * 1024u * 1024u)

static u32 g_kept[KEPT_MOST];   /* the paths this save has kept (hashes) */
static u32 g_kept_n;
static long long g_when;        /* the moment the game began to save, 0 none yet */

static u32 path_hash(const char *s)
{
    u32 h = 2166136261u;

    while (*s != '\0') {
        h = (h ^ (u8)*s++) * 16777619u;
    }
    return h;
}

void bw_save_backup_begin(void)
{
    g_kept_n = 0;
    g_when = (long long)time(NULL);
}

/* "<folder>/backups/<name> <time>.bak", a number behind the time when that file is there. */
static int backup_path(const char *path, long long when, int n, char *dir, char *out, size_t size)
{
    const char *name = path, *dot, *p;
    struct tm t;
    char stamp[32], more[16] = "";
    int len;

    for (p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    dot = strrchr(name, '.');
    len = dot != NULL && dot != name ? (int)(dot - name) : (int)strlen(name);
    if (bw_localtime(when, &t) == 0) {
        snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour,
                 t.tm_min, t.tm_sec);
    } else {
        snprintf(stamp, sizeof stamp, "%lld", when);
    }
    if (n > 1) {
        snprintf(more, sizeof more, "-%d", n);
    }
    if (snprintf(dir, size, "%.*sbackups", (int)(name - path), path) >= (int)size) {
        return -1;
    }
    return snprintf(out, size, "%s/%.*s %s%s.bak", dir, len, name, stamp, more) < (int)size ? 0 : -1;
}

static int there(const char *path)
{
    FILE *f = fopen(path, "rb");

    if (f == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}

static int keep(const char *path, long long when)
{
    char dir[PATH_LEN], to[PATH_LEN];
    long size;
    u8 *data;
    int n, rc;

    if (path == NULL || path[0] == '\0' || (size = bw_save_read(path, NULL, 0)) <= 0) {
        return 0;               /* (the first save: nothing is written over) */
    }
    data = (unsigned long)size <= SIZE_MOST ? (u8 *)malloc((size_t)size) : NULL;
    rc = data != NULL && bw_save_read(path, data, (u32)size) == size ? 0 : -1;
    for (n = 1; rc == 0; n++) {
        rc = backup_path(path, when, n, dir, to, sizeof to);
        if (rc == 0 && !there(to)) {
            rc = bw_plat_mkdirs(dir) == 0 ? bw_save_write_atomic(to, data, (u32)size) : -1;
            break;
        }
    }
    free(data);
    if (rc != 0) {
        fprintf(stderr, "eidos: save: no backup of %s could be made (is the disk full?)\n", path);
        return -1;
    }
    return 1;
}

int bw_save_backup_now(const char *path)
{
    return keep(path, (long long)time(NULL));
}

int bw_save_backup(const char *path)
{
    u32 h, i;
    int rc;

    if (path == NULL) {
        return 0;
    }
    if (g_when == 0) {
        bw_save_backup_begin();
    }
    h = path_hash(path);
    for (i = 0; i < g_kept_n; i++) {
        if (g_kept[i] == h) {
            return 0;
        }
    }
    rc = keep(path, g_when);
    /* (a new file too: what this save itself wrote first is no older save) */
    if (rc >= 0 && g_kept_n < KEPT_MOST) {
        g_kept[g_kept_n++] = h;
    }
    return rc;
}

typedef struct Newest {
    const char *name;                   /* the save's, without its ending */
    size_t len;
    char best[160];                     /* without ".bak", so "-2" comes after the plain one */
} Newest;

static int newer(void *ctx, const char *name)
{
    Newest *w = (Newest *)ctx;
    const size_t n = strlen(name);

    if (n > w->len + 5u && n - 4u < sizeof w->best && strncmp(name, w->name, w->len) == 0 && name[w->len] == ' '
        && name[w->len + 1u] >= '0' && name[w->len + 1u] <= '9' && strcmp(name + n - 4u, ".bak") == 0) {
        char bare[160];

        memcpy(bare, name, n - 4u);
        bare[n - 4u] = '\0';
        if (strcmp(bare, w->best) > 0) {
            memcpy(w->best, bare, n - 3u);
        }
    }
    return 0;
}

int bw_save_backup_newest(const char *path, char *out, size_t size)
{
    char dir[PATH_LEN];
    const char *name = path, *p, *dot;
    Newest w;

    for (p = path; *p != '\0'; p++) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    dot = strrchr(name, '.');
    memset(&w, 0, sizeof w);
    w.name = name;
    w.len = dot != NULL && dot != name ? (size_t)(dot - name) : strlen(name);
    if (snprintf(dir, sizeof dir, "%.*sbackups", (int)(name - path), path) >= (int)sizeof dir) {
        return -1;
    }
    (void)bw_plat_list_dir(dir, newer, &w);
    return w.best[0] != '\0' && snprintf(out, size, "%s/%s.bak", dir, w.best) < (int)size ? 0 : -1;
}
