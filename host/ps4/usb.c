/*
 * host/ps4/usb.c -- the files of a USB drive: the log, the game's
 * ROM (which may be in /data/eidos instead), and the saves taken in and out.  A program's sandbox
 * has no /mnt/usb*; GoldHEN's system call 500 (its Plugins SDK, MIT) takes
 * the program out of the sandbox and back.  It is out only while a file is
 * opened: /app0 is not there outside, and an open file stays open.
 *
 * Without GoldHEN that system call may end the program.  A mark in
 * /data/eidos is made before it and removed after it, so a start that finds
 * the mark does not try again (delete usb.try to).
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "install.h"
#include "picker.h"

#define MARK "/data/eidos/usb.try"
#define CMD_JAILBREAK   2
#define CMD_UNJAILBREAK 3

struct jailbreak_backup {           /* the SDK's, filled by GoldHEN */
    uint32_t cr_uid, cr_ruid, cr_rgid, cr_groups;
    uint64_t cr_paid, cr_caps[2];
    void *cr_prison, *fd_cdir, *fd_jdir, *fd_rdir;
};

static int goldhen(long cmd, void *data)
{
    long a = 0, n = 500;
    unsigned char failed;

    __asm__ volatile("syscall\n\tsetc %1"
                     : "+a"(a), "=r"(failed), "+D"(n), "+S"(cmd), "+d"(data)
                     : : "rcx", "r8", "r9", "r10", "r11", "cc", "memory");
    return failed || (int)a != 0 ? (a != 0 ? (int)a : -1) : 0;
}

/* The first drive's: an empty slot's folder is on the same device as /mnt. */
static int open_on_usb(const char *name)
{
    struct stat mnt, st;
    char p[128];
    int i, fd;

    if (stat("/mnt", &mnt) != 0) {
        return -1;
    }
    for (i = 0; i < 8; i++) {
        snprintf(p, sizeof p, "/mnt/usb%d", i);
        if (stat(p, &st) != 0 || st.st_dev == mnt.st_dev) {
            continue;
        }
        snprintf(p, sizeof p, "/mnt/usb%d/%s", i, name);
        if ((fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0666)) >= 0) {
            return fd;
        }
    }
    errno = ENOENT;
    return -1;
}

/* Does `fn` with the drives in reach; `why` says when it could not be. */
static void outside(void (*fn)(void *), void *arg, char *why, size_t n)
{
    static struct jailbreak_backup jb;
    struct stat st;
    int rc, mark;

    if (stat("/mnt/usb0", &st) == 0) {      /* (no sandbox) */
        fn(arg);
        return;
    }
    if (access(MARK, F_OK) == 0) {
        snprintf(why, n, "not tried: %s is there", MARK);
        return;
    }
    if ((mark = open(MARK, O_WRONLY | O_CREAT, 0666)) < 0) {
        snprintf(why, n, "not tried: no mark (errno %d)", errno);
        return;
    }
    fsync(mark);
    close(mark);
    memset(&jb, 0, sizeof jb);
    rc = goldhen(CMD_JAILBREAK, &jb);
    if (rc != 0) {
        unlink(MARK);
        snprintf(why, n, "GoldHEN refused (%d)", rc);
        return;
    }
    fn(arg);
    rc = goldhen(CMD_UNJAILBREAK, &jb);
    if (rc != 0) {
        snprintf(why, n, "the sandbox did not come back (%d)", rc);
    }
    unlink(MARK);
}

/* Which of the switches (empty files: main.c) a drive's root has, a bit each. */
static const char *const k_switch[] = { "slowlog.txt", "nogpu.txt" };
unsigned ps4_usb_switches;

static void read_switches(void)
{
    struct stat mnt, st;
    char p[64];
    unsigned i, k;

    if (stat("/mnt", &mnt) != 0) {
        return;
    }
    for (i = 0; i < 8; i++) {
        snprintf(p, sizeof p, "/mnt/usb%u", i);
        if (stat(p, &st) != 0 || st.st_dev == mnt.st_dev) {
            continue;
        }
        for (k = 0; k < sizeof k_switch / sizeof k_switch[0]; k++) {
            snprintf(p, sizeof p, "/mnt/usb%u/%s", i, k_switch[k]);
            if (stat(p, &st) == 0) {
                ps4_usb_switches |= 1u << k;
            }
        }
    }
}

struct log_job {
    const char *name;
    char *why;
    size_t n;
    int fd;
};

static void log_job(void *p)
{
    struct log_job *j = p;

    read_switches();
    j->fd = open_on_usb(j->name);
    snprintf(j->why, j->n, j->fd >= 0 ? "open" : "no drive, or it cannot be written");
}

/* The file, or -1; `why` says what happened.  Before the program's threads. */
int ps4_usb_open(const char *name, char *why, size_t n)
{
    struct log_job j = { name, why, n, -1 };

    outside(log_job, &j, why, n);
    return j.fd;
}

/* ---- the game's ROM ---- */

int ps4_rom_fd = -1;

/* The .nds files of a folder (not its folders, nor a Mac's "._" files): how
 * many, and the path of the first. */
static int nds_in(const char *dir, char *first, size_t n)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int count = 0;

    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        size_t len = strlen(e->d_name);

        if (len > 4 && e->d_name[0] != '.' && e->d_type != DT_DIR && strcasecmp(e->d_name + len - 4, ".nds") == 0
            && count++ == 0) {
            snprintf(first, n, "%s/%s", dir, e->d_name);
        }
    }
    closedir(d);
    return count;
}

struct rom_job {
    char *path;
    size_t n;
    int count;
};

static void rom_job(void *p)
{
    struct rom_job *j = p;
    struct stat mnt, st;
    char dir[32], one[400];
    int i;

    if (stat("/mnt", &mnt) != 0) {
        return;
    }
    for (i = 0; i < 8; i++) {
        int c;

        snprintf(dir, sizeof dir, "/mnt/usb%d", i);
        if (stat(dir, &st) != 0 || st.st_dev == mnt.st_dev) {
            continue;
        }
        c = nds_in(dir, one, sizeof one);
        if (c > 0 && j->count == 0) {
            snprintf(j->path, j->n, "%s", one);
        }
        j->count += c;
    }
    if (j->count == 1) {
        ps4_rom_fd = open(j->path, O_RDONLY);
        if (ps4_rom_fd < 0) {
            j->count = -1;
        }
    }
}

/* The one .nds file at the root of a USB drive, else in /data/eidos: the path
 * to read it by in `path`, what to call it in `shown`.  Returns how many there
 * are where it looked (1: it is the one), -1 when it cannot be opened; `why`:
 * the drives were not looked at.  Before the program's threads. */
int ps4_rom_find(char *path, size_t n, char *shown, size_t m, char *why, size_t k)
{
    struct rom_job j = { shown, m, 0 };
    int c;

    why[0] = shown[0] = 0;
    if (ps4_rom_fd >= 0) {
        close(ps4_rom_fd);
        ps4_rom_fd = -1;
    }
    outside(rom_job, &j, why, k);
    if (j.count != 0) {
        snprintf(path, n, "/proc/self/fd/%d", ps4_rom_fd);      /* (host/wasi.c reads the descriptor) */
        return j.count;
    }
    c = nds_in("/data/eidos", shown, m);
    snprintf(path, n, "%s", shown);
    return c;
}

/* Whether a ROM's data was made already, by this version of the installer
 * (install/setup.c puts it in /data/eidos/extract...). */
int ps4_rom_installed(void)
{
    DIR *d = opendir("/data/eidos");
    struct dirent *e;
    int found = 0;

    if (d == NULL) {
        return 0;
    }
    while (!found && (e = readdir(d)) != NULL) {
        char p[400], b[1024];
        const char *v;
        ssize_t got;
        int fd;

        /* (with a dot: one being made, or an old one) */
        if (strncmp(e->d_name, "extract", 7) != 0 || strchr(e->d_name, '.') != NULL) {
            continue;
        }
        snprintf(p, sizeof p, "/data/eidos/%s/eidos_manifest.json", e->d_name);
        if ((fd = open(p, O_RDONLY)) < 0) {
            continue;
        }
        got = read(fd, b, sizeof b - 1);
        close(fd);
        b[got > 0 ? got : 0] = 0;
        v = strstr(b, "\"version\": ");
        found = v != NULL && atoi(v + 11) == atoi(BW_INSTALL_VERSION);
    }
    closedir(d);
    return found;
}

/* ---- the SAVES window (install/picker.h's bw_pick_save) ----
 *
 *   Eidos/export on the first drive   a save taken out; /data/eidos/export without a drive
 *   Eidos/import on it                every file there is taken in; without any, /data/eidos/import's
 *
 * The game cannot reach the drive, so its files are copied to STAGE, which
 * the game takes in as a console's import folder: those it added it moves to
 * STAGE/imported.  The next import puts their originals (the same bytes) in
 * the drive's own imported folder, so none is added twice.
 */
#define STAGE "/data/eidos/usb-import"
#define FILES_MAX 32
#define SIZE_MAX_ (32u * 1024u * 1024u)         /* (BW_SAVEMOVE_FILE_MAX) */

struct file {
    char name[256];
    char *data;
    size_t size;
};

struct files {
    struct file f[FILES_MAX];
    int n;
};

/* (no fstat: read to the end) */
static char *read_file(const char *path, size_t *size)
{
    size_t cap = 1u << 20, at = 0;
    char *b = NULL;
    int fd = open(path, O_RDONLY);

    if (fd < 0) {
        return NULL;
    }
    b = malloc(cap);
    while (b != NULL) {
        ssize_t got;

        if (at == cap) {
            char *more = cap < SIZE_MAX_ ? realloc(b, cap * 2) : NULL;

            if (more == NULL) {
                free(b);
                b = NULL;
                break;
            }
            b = more;
            cap *= 2;
        }
        got = read(fd, b + at, cap - at);
        if (got == 0) {
            break;
        }
        if (got < 0) {
            free(b);
            b = NULL;
            break;
        }
        at += (size_t)got;
    }
    close(fd);
    *size = at;
    return b;
}

/* A new file, whole or not at all. */
static int write_file(const char *path, const char *data, size_t size)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666), bad;
    size_t at = 0;

    if (fd < 0) {
        return -1;
    }
    while (at < size) {
        ssize_t put = write(fd, data + at, size - at);

        if (put <= 0) {
            break;
        }
        at += (size_t)put;
    }
    bad = at < size;
    bad |= fsync(fd) != 0;
    bad |= close(fd) != 0;
    if (bad) {
        unlink(path);
        return -1;
    }
    return 0;
}

/* Reads a folder's files (not its folders, nor the hidden ones). */
static void read_files(const char *dir, struct files *l)
{
    DIR *d = opendir(dir);
    struct dirent *e;

    l->n = 0;
    if (d == NULL) {
        return;
    }
    while (l->n < FILES_MAX && (e = readdir(d)) != NULL) {
        struct file *f = &l->f[l->n];
        char p[400];

        if (e->d_name[0] == '.' || e->d_type == DT_DIR || strlen(e->d_name) >= sizeof f->name) {
            continue;
        }
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        snprintf(f->name, sizeof f->name, "%s", e->d_name);
        if ((f->data = read_file(p, &f->size)) != NULL) {
            l->n++;
        } else {
            fprintf(stderr, "eidos: saves: %s cannot be read\n", p);
        }
    }
    closedir(d);
}

static void free_files(struct files *l)
{
    while (l->n > 0) {
        free(l->f[--l->n].data);
    }
}

/* dir/name, or "dir/stem (2).ext" and on when that is taken. */
static void free_name(const char *dir, const char *name, char *out, size_t n)
{
    const char *dot = strrchr(name, '.');
    int stem = dot != NULL ? (int)(dot - name) : (int)strlen(name), k;
    struct stat st;

    snprintf(out, n, "%s/%s", dir, name);
    for (k = 2; k < 1000 && stat(out, &st) == 0; k++) {
        snprintf(out, n, "%s/%.*s (%d)%s", dir, stem, name, k, dot != NULL ? dot : "");
    }
}

struct save_job {
    int export;
    struct file out;            /* export: the save */
    struct files done;          /* import: those the game added before */
    char settled[FILES_MAX];    /* (its original was put away now) */
    struct files in;            /* import: the new ones */
    char drive[32];             /* "" none */
    int rc;
};

static void save_job(void *p)
{
    struct save_job *j = p;
    struct stat mnt, st;
    char root[64], dir[96], from[400], to[400];
    int i, k, m;

    if (stat("/mnt", &mnt) != 0) {
        return;
    }
    for (i = 0; i < 8; i++) {
        snprintf(j->drive, sizeof j->drive, "/mnt/usb%d", i);
        if (stat(j->drive, &st) == 0 && st.st_dev != mnt.st_dev) {
            break;
        }
        j->drive[0] = 0;
    }
    if (j->drive[0] == 0) {
        return;
    }
    snprintf(root, sizeof root, "%s/Eidos", j->drive);
    (void)mkdir(root, 0777);
    snprintf(dir, sizeof dir, "%s/export", root);
    (void)mkdir(dir, 0777);
    if (j->export) {
        free_name(dir, j->out.name, to, sizeof to);
        j->rc = stat(to, &st) == 0 ? -1 : write_file(to, j->out.data, j->out.size);
        return;
    }
    snprintf(dir, sizeof dir, "%s/import", root);
    (void)mkdir(dir, 0777);
    read_files(dir, &j->in);
    for (i = k = 0; i < j->in.n; i++) {
        struct file *f = &j->in.f[i];

        for (m = 0; m < j->done.n; m++) {
            if (!j->settled[m] && j->done.f[m].size == f->size && memcmp(j->done.f[m].data, f->data, f->size) == 0) {
                break;
            }
        }
        if (m < j->done.n) {
            char put[128];

            snprintf(put, sizeof put, "%s/imported", dir);
            (void)mkdir(put, 0777);
            snprintf(from, sizeof from, "%s/%s", dir, f->name);
            free_name(put, f->name, to, sizeof to);
            j->settled[m] = rename(from, to) == 0;
            free(f->data);              /* (not again, moved or not) */
        } else {
            if (k != i) {
                j->in.f[k] = *f;
            }
            k++;
        }
    }
    j->in.n = k;
}

static int has_files(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;

    if (d == NULL) {
        return 0;
    }
    while (!found && (e = readdir(d)) != NULL) {
        found = e->d_name[0] != '.' && e->d_type != DT_DIR;
    }
    closedir(d);
    return found;
}

int ps4_pick_save(int what, const char *src, const char *name, char *out, size_t n)
{
    static struct save_job j;           /* (large; the window asks one thing at a time) */
    static struct files old;
    char why[100] = "", p[600];
    int i, rc;

    out[0] = 0;
    if (what == BW_PICK_SAVE_FOLDERS) {
        return BW_PICK_UNAVAILABLE;     /* (each is asked for when it is needed) */
    }
    memset(&j, 0, sizeof j);
    if (what == BW_PICK_SAVE_EXPORT) {
        j.export = 1;
        snprintf(j.out.name, sizeof j.out.name, "%s", name);
        snprintf(p, sizeof p, "%s%s", src[0] == '/' ? "" : "/", src);
        if ((j.out.data = read_file(p, &j.out.size)) == NULL) {
            snprintf(out, n, "The save could not be read.");
            return BW_PICK_UNAVAILABLE;
        }
        outside(save_job, &j, why, sizeof why);
        free(j.out.data);
        fprintf(stderr, "eidos: saves: export to %s: %d %s\n", j.drive[0] != 0 ? j.drive : "no drive", j.rc, why);
        if (j.drive[0] == 0) {
            snprintf(out, n, "/data/eidos/export");
            return BW_PICK_FOLDER;
        }
        if (j.rc != 0) {
            snprintf(out, n, "The USB drive could not be written.");
            return BW_PICK_UNAVAILABLE;
        }
        return BW_PICK_DONE;
    }

    read_files(STAGE "/imported", &j.done);
    outside(save_job, &j, why, sizeof why);
    fprintf(stderr, "eidos: saves: import from %s: %d new %s\n", j.drive[0] != 0 ? j.drive : "no drive", j.in.n, why);
    for (i = 0; i < j.done.n; i++) {
        if (j.settled[i]) {
            snprintf(p, sizeof p, STAGE "/imported/%s", j.done.f[i].name);
            unlink(p);
        }
    }
    free_files(&j.done);
    read_files(STAGE, &old);            /* (those refused the last time) */
    for (i = 0; i < old.n; i++) {
        snprintf(p, sizeof p, STAGE "/%s", old.f[i].name);
        unlink(p);
    }
    free_files(&old);
    (void)mkdir(STAGE, 0777);
    rc = 0;
    for (i = 0; i < j.in.n; i++) {
        snprintf(p, sizeof p, STAGE "/%s", j.in.f[i].name);
        rc |= write_file(p, j.in.f[i].data, j.in.f[i].size);
    }
    i = j.in.n;
    free_files(&j.in);
    if (rc != 0) {
        snprintf(out, n, "The files could not be copied from the USB drive.");
        return BW_PICK_UNAVAILABLE;
    }
    if (i > 0) {
        snprintf(out, n, STAGE);
        return BW_PICK_FOLDER;
    }
    if (has_files("/data/eidos/import")) {
        snprintf(out, n, "/data/eidos/import");
        return BW_PICK_FOLDER;
    }
    snprintf(out, n, j.drive[0] != 0 ? "No new saves in the USB drive's Eidos/import folder."
                                     : "No USB drive. Saves go in its Eidos/import folder.");
    return BW_PICK_UNAVAILABLE;
}
