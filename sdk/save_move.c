/*
 * sdk/save_move.c -- a save brought in from a file, a save taken out to one
 * (save_move.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "save.h"
#include "inflate.h"
#include "plat_dir.h"
#include "plat_save.h"
#include "save_move.h"
#include "save_slots.h"
#include "save_tidy.h"

#if defined(__GNUC__) || defined(__clang__)
#define BW_MOVE_WEAK __attribute__((weak))
#else
#define BW_MOVE_WEAK
#endif

/* The system's dialogs (install/picker.h, bw_pick_save: weak, a test links
 * without it). */
extern int bw_pick_save(void *parent, int what, const char *title, const char *src, const char *name, char *out,
                        size_t n) BW_MOVE_WEAK;
/* sdk/mod_savedata.c: the per-save layer's rule for a namespace */
extern int bw_mod_savedata_namespace_valid(const char *ns) BW_MOVE_WEAK;
/* The game's version (sdk/langmap.c): the cartridge's game code, "IRBO" Black, "IRAO" White */
extern const char *bw_lang_gamecode(void) BW_MOVE_WEAK;

#define PATH_LEN 1200

/* The per-save layer's file header (sdk/mod_state.h, BwModStateHeader): 24
 * bytes, the magic "BWMS" first. */
#define STATE_HEADER 24u
#define STATE_MAGIC  0x534D5742u
/* Its largest payload (BW_MOD_SAVEDATA_MAX_PAYLOAD) and how many mods it
 * keeps a record of (BW_MOD_SAVEDATA_MAX_MODS). */
#define STATE_MAX    (4u * 1024u * 1024u + STATE_HEADER)
#define STATE_MODS   255         /* (with the save, a zip's ZIP_MEMBERS) */

/* The game's version ids (aletheia src/game/version.h, PM_VERSION_ID: the
 * MyStatus rom code a new game writes). */
#define VERSION_WHITE 20
#define VERSION_BLACK 21

static int g_offered;

void bw_saves_set_offered(int on)
{
    g_offered = on != 0;
}

int bw_saves_offered(void)
{
    return g_offered;
}

static void say(char *note, size_t n, const char *text)
{
    if (note != NULL && n > 0) {
        snprintf(note, n, "%s", text);
    }
}

static u32 le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static unsigned le16(const u8 *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static void put16(u8 *p, unsigned v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static void put32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* The whole file into memory: 0, or -1 (missing, unreadable, larger than
 * `limit`). */
static int read_all(const char *path, u32 limit, u8 **out, u32 *size)
{
    FILE *f = fopen(path, "rb");
    u8 *buf = NULL;
    size_t cap = 0, got = 0;

    *out = NULL;
    *size = 0;
    if (f == NULL) {
        return -1;
    }
    /* read to the end (a descriptor a phone's dialog handed over may not
     * seek) */
    for (;;) {
        size_t r;

        if (got == cap) {
            size_t ncap = cap == 0 ? 1024u * 1024u : cap * 2u;
            u8 *nb;

            if (cap >= (size_t)limit + 1u) {
                break;
            }
            if (ncap > (size_t)limit + 1u) {
                ncap = (size_t)limit + 1u;
            }
            nb = (u8 *)realloc(buf, ncap);
            if (nb == NULL) {
                free(buf);
                fclose(f);
                return -1;
            }
            buf = nb;
            cap = ncap;
        }
        r = fread(buf + got, 1, cap - got, f);
        got += r;
        if (r == 0) {
            break;
        }
    }
    if (ferror(f) || got > (size_t)limit) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    *out = buf;
    *size = (u32)got;
    return 0;
}

/* A new file at `dest` with `data`: written under "<dest>.part" (or
 * ".part2" and on, when a crash left one: it is left as it is), pushed to
 * the disk and moved to its name only when that is free.  0, 1 taken
 * (nothing is left behind), -1 failed. */
static int write_new(const char *dest, const u8 *data, u32 size)
{
    char tmp[PATH_LEN + 16];
    FILE *f;
    int ok, r, k;

    if (bw_plat_path_kind(dest) != BW_PATH_NONE) {
        return 1;
    }
    for (k = 1;; k++) {
        if (k > 100 || snprintf(tmp, sizeof tmp, k == 1 ? "%s.part" : "%s.part%d", dest, k) >= (int)sizeof tmp) {
            return -1;
        }
        if (bw_plat_path_kind(tmp) == BW_PATH_NONE) {
            break;
        }
    }
    if ((f = fopen(tmp, "wb")) == NULL) {
        return -1;
    }
    ok = (size == 0 || fwrite(data, 1, size, f) == size) && bw_plat_sync_file(f) == 0;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        remove(tmp);
        return -1;
    }
    r = bw_plat_move_new(tmp, dest);
    if (r != 0) {
        remove(tmp);            /* (our own copy; the file at dest is untouched) */
    }
    return r;
}

/* The folder of `path` and its parents. */
static int make_parent(const char *path)
{
    char dir[PATH_LEN];
    char *s;

    snprintf(dir, sizeof dir, "%s", path);
    s = strrchr(dir, '/');
    if (s == NULL || s == dir) {
        return 0;
    }
    *s = '\0';
    return bw_plat_mkdirs(dir);
}

/* ------------------------------------------------------------------ */
/* The per-mod files of a save                                         */
/* ------------------------------------------------------------------ */

typedef struct StateFile {
    char ns[72];
    u8 *data;
    u32 size;
} StateFile;

typedef struct StateList {
    StateFile *v;
    int n, cap;
} StateList;

static void states_free(StateList *l)
{
    int i;

    for (i = 0; i < l->n; i++) {
        free(l->v[i].data);
    }
    free(l->v);
    memset(l, 0, sizeof *l);
}

/* A file more; NULL: no memory, or more than a zip of a save holds. */
static StateFile *states_add(StateList *l)
{
    if (l->n >= STATE_MODS) {
        return NULL;
    }
    if (l->n >= l->cap) {
        int cap = l->cap == 0 ? 16 : l->cap * 2;
        StateFile *v = (StateFile *)realloc(l->v, (size_t)cap * sizeof *v);

        if (v == NULL) {
            return NULL;
        }
        l->v = v;
        l->cap = cap;
    }
    memset(&l->v[l->n], 0, sizeof l->v[0]);
    return &l->v[l->n];
}

static int ns_ok(const char *ns)
{
    size_t i, n = strlen(ns);

    if (bw_mod_savedata_namespace_valid != NULL) {
        return bw_mod_savedata_namespace_valid(ns);
    }
    /* (a test without the layer: its character set and length) */
    if (n == 0 || n > 64 || strcmp(ns, ".") == 0 || strcmp(ns, "..") == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        char c = ns[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'
              || c == '.')) {
            return 0;
        }
    }
    return 1;
}

/* A per-mod file as the layer writes it: its header's magic, and no more
 * than the layer's largest payload. */
static int state_ok(const u8 *data, u32 size)
{
    return size >= STATE_HEADER && size <= STATE_MAX && le32(data) == STATE_MAGIC;
}

typedef struct StateScan {
    const char *saves, *file;   /* the saves folder, "<save name>.bin" */
    StateList *list;
    int failed;
} StateScan;

static int scan_state_dir(void *ctx, const char *ns)
{
    StateScan *s = (StateScan *)ctx;
    char path[PATH_LEN];
    StateFile *f;

    if (ns[0] == '.'
        || snprintf(path, sizeof path, "%s/mods/%s/%s", s->saves, ns, s->file) >= (int)sizeof path
        || bw_plat_path_kind(path) != BW_PATH_FILE || strlen(ns) >= sizeof s->list->v[0].ns) {
        return 0;
    }
    if ((f = states_add(s->list)) == NULL || read_all(path, STATE_MAX, &f->data, &f->size) != 0) {
        s->failed = 1;
        return 1;
    }
    snprintf(f->ns, sizeof f->ns, "%s", ns);
    s->list->n++;
    return 0;
}

/* The per-mod files of the save named `name` ("slots-save2"): 0, or -1 when
 * one could not be read. */
static int states_of(const char *saves, const char *name, StateList *out)
{
    char path[PATH_LEN], file[96];
    StateScan s;

    memset(out, 0, sizeof *out);
    if (snprintf(path, sizeof path, "%s/mods", saves) >= (int)sizeof path
        || bw_plat_path_kind(path) != BW_PATH_DIR) {
        return 0;
    }
    snprintf(file, sizeof file, "%s.bin", name);
    s.saves = saves;
    s.file = file;
    s.list = out;
    s.failed = 0;
    (void)bw_plat_list_dir(path, scan_state_dir, &s);
    if (s.failed) {
        states_free(out);
        return -1;
    }
    return 0;
}

/* A file a gone save left at the name a new save takes (mods/<ns>/<name>.bin)
 * is moved aside, as the tidy step does (sdk/save_tidy.c): to
 * aside-<name>.bin, aside-2-<name>.bin and on.  Never removed. */
typedef struct AsideScan {
    const char *saves, *name;
    int failed;
} AsideScan;

static int aside_one(void *ctx, const char *ns)
{
    AsideScan *a = (AsideScan *)ctx;
    char from[PATH_LEN], to[PATH_LEN];
    int k;

    if (ns[0] == '.' || snprintf(from, sizeof from, "%s/mods/%s/%s.bin", a->saves, ns, a->name) >= (int)sizeof from
        || bw_plat_path_kind(from) == BW_PATH_NONE) {
        return 0;
    }
    for (k = 1; k < 10000; k++) {
        int r;

        if (k == 1) {
            snprintf(to, sizeof to, "%s/mods/%s/aside-%s.bin", a->saves, ns, a->name);
        } else {
            snprintf(to, sizeof to, "%s/mods/%s/aside-%d-%s.bin", a->saves, ns, k, a->name);
        }
        r = bw_plat_move_new(from, to);
        if (r == 0) {
            fprintf(stderr, "eidos: saves: an old per-mod file at the new save's name moved to %s\n", to);
            return 0;
        }
        if (r < 0) {
            break;
        }
    }
    a->failed = 1;
    return 1;
}

static int move_aside_states(const char *saves, const char *name)
{
    char path[PATH_LEN];
    AsideScan a;

    if (snprintf(path, sizeof path, "%s/mods", saves) >= (int)sizeof path || bw_plat_path_kind(path) != BW_PATH_DIR) {
        return 0;
    }
    a.saves = saves;
    a.name = name;
    a.failed = 0;
    (void)bw_plat_list_dir(path, aside_one, &a);
    return a.failed ? -1 : 0;
}

/* ------------------------------------------------------------------ */
/* The zip                                                             */
/* ------------------------------------------------------------------ */

#define ZIP_LOCAL   0x04034B50u
#define ZIP_CENTRAL 0x02014B50u
#define ZIP_END     0x06054B50u
#define ZIP_COMMENT "eidos-save 1"
#define ZIP_MEMBERS 256

/* The zip of a save and its per-mod files (stored members). */
static u8 *zip_make(const u8 *save, u32 save_size, const StateList *l, u32 *out_size)
{
    typedef struct Member { char name[96]; const u8 *data; u32 size, crc, off; } Member;
    Member *m = (Member *)calloc((size_t)l->n + 1u, sizeof *m);
    int n = 0, i;
    size_t total = 22 + strlen(ZIP_COMMENT);
    u8 *z, *p;

    if (m == NULL) {
        return NULL;
    }
    snprintf(m[n].name, sizeof m[0].name, "pokeblack.sav");
    m[n].data = save;
    m[n++].size = save_size;
    for (i = 0; i < l->n; i++) {
        snprintf(m[n].name, sizeof m[0].name, "mods/%s/pokeblack.bin", l->v[i].ns);
        m[n].data = l->v[i].data;
        m[n++].size = l->v[i].size;
    }
    for (i = 0; i < n; i++) {
        m[i].crc = bw_crc32(0, m[i].data, m[i].size);
        total += 30 + strlen(m[i].name) + m[i].size + 46 + strlen(m[i].name);
    }
    if ((z = (u8 *)malloc(total)) == NULL) {
        free(m);
        return NULL;
    }
    p = z;
    for (i = 0; i < n; i++) {
        size_t ln = strlen(m[i].name);

        m[i].off = (u32)(p - z);
        put32(p, ZIP_LOCAL);
        put16(p + 4, 10);           /* version needed: 1.0, stored */
        put16(p + 6, 0);
        put16(p + 8, 0);            /* stored */
        put16(p + 10, 0);           /* time 00:00 */
        put16(p + 12, 0x21);        /* date 1980-01-01 */
        put32(p + 14, m[i].crc);
        put32(p + 18, m[i].size);
        put32(p + 22, m[i].size);
        put16(p + 26, (unsigned)ln);
        put16(p + 28, 0);
        memcpy(p + 30, m[i].name, ln);
        memcpy(p + 30 + ln, m[i].data, m[i].size);
        p += 30 + ln + m[i].size;
    }
    {
        u8 *cd = p;

        for (i = 0; i < n; i++) {
            size_t ln = strlen(m[i].name);

            memset(p, 0, 46);
            put32(p, ZIP_CENTRAL);
            put16(p + 4, 10);
            put16(p + 6, 10);
            put16(p + 12, 0);
            put16(p + 14, 0x21);
            put32(p + 16, m[i].crc);
            put32(p + 20, m[i].size);
            put32(p + 24, m[i].size);
            put16(p + 28, (unsigned)ln);
            put32(p + 42, m[i].off);
            memcpy(p + 46, m[i].name, ln);
            p += 46 + ln;
        }
        memset(p, 0, 22);
        put32(p, ZIP_END);
        put16(p + 8, (unsigned)n);
        put16(p + 10, (unsigned)n);
        put32(p + 12, (u32)(p - cd));
        put32(p + 16, (u32)(cd - z));
        put16(p + 20, (unsigned)strlen(ZIP_COMMENT));
        memcpy(p + 22, ZIP_COMMENT, strlen(ZIP_COMMENT));
        p += 22 + strlen(ZIP_COMMENT);
    }
    free(m);
    *out_size = (u32)(p - z);
    return z;
}

/* The save and its per-mod files out of a zip: every member checked (its
 * name, its sum, its size) before anything is used.  0, or -1 with `why`. */
static int zip_read(const u8 *z, u32 size, u8 **save, u32 *save_size, StateList *l, const char **why)
{
    u32 end = 0, cd, cd_size, i, at;
    unsigned count;
    char stem[96] = "";
    int found = 0, k;
    struct {
        char name[160];
        u32 off, csize, usize, crc;
        unsigned method;
    } *m = NULL;

    *save = NULL;
    l->n = 0;
    *why = "This zip holds no save file.";
    if (size < 22) {
        return -1;
    }
    for (i = size - 22 + 1; i-- > 0 && size - i <= 22u + 65535u;) {
        if (le32(z + i) == ZIP_END) {
            end = i;
            found = 1;
            break;
        }
    }
    if (!found) {
        *why = "This zip could not be read.";
        return -1;
    }
    count = le16(z + end + 10);
    cd_size = le32(z + end + 12);
    cd = le32(z + end + 16);
    if (count == 0 || count > ZIP_MEMBERS || cd > end || cd_size > end - cd) {
        *why = count > ZIP_MEMBERS ? "This zip holds too many files." : "This zip could not be read.";
        return -1;
    }
    if ((m = calloc(count, sizeof *m)) == NULL) {
        *why = "Not enough memory to read this zip.";
        return -1;
    }
    /* the central directory */
    for (i = 0, at = cd; i < count; i++) {
        unsigned ln, le, lc;

        if (at + 46 > cd + cd_size || le32(z + at) != ZIP_CENTRAL) {
            goto bad;
        }
        m[i].method = le16(z + at + 10);
        m[i].crc = le32(z + at + 16);
        m[i].csize = le32(z + at + 20);
        m[i].usize = le32(z + at + 24);
        ln = le16(z + at + 28);
        le = le16(z + at + 30);
        lc = le16(z + at + 32);
        m[i].off = le32(z + at + 42);
        if ((le16(z + at + 8) & 1u) != 0 || ln == 0 || ln >= sizeof m[i].name || at + 46 + ln > cd + cd_size) {
            goto bad;           /* (encrypted, or a name of no use) */
        }
        memcpy(m[i].name, z + at + 46, ln);
        m[i].name[ln] = '\0';
        at += 46 + ln + le + lc;
    }
    /* the save: exactly one .sav at the root */
    found = 0;
    for (i = 0; i < count; i++) {
        size_t ln = strlen(m[i].name);

        if (ln > 4 && strchr(m[i].name, '/') == NULL && strcmp(m[i].name + ln - 4, ".sav") == 0) {
            if (found++ > 0) {
                *why = "This zip holds more than one save.";
                free(m);
                return -1;
            }
            snprintf(stem, sizeof stem, "%.*s", (int)(ln - 4), m[i].name);
        }
    }
    if (found == 0) {
        free(m);
        return -1;
    }
    /* each member used: its data, inflated when it is deflated, and its sum */
    for (i = 0; i < count; i++) {
        const char *nm = m[i].name;
        size_t ln = strlen(nm);
        char ns[72];
        int is_save = strcmp(nm + (ln > 4 ? ln - 4 : 0), ".sav") == 0 && strchr(nm, '/') == NULL;
        int is_state = 0;
        u32 lo = m[i].off, limit, data_at;
        u8 *out;

        if (!is_save && strncmp(nm, "mods/", 5) == 0) {
            const char *slash = strchr(nm + 5, '/');
            char want[128];

            if (slash != NULL && (size_t)(slash - (nm + 5)) < sizeof ns) {
                snprintf(ns, sizeof ns, "%.*s", (int)(slash - (nm + 5)), nm + 5);
                snprintf(want, sizeof want, "%s.bin", stem);
                is_state = strcmp(slash + 1, want) == 0;
                if (is_state && !ns_ok(ns)) {
                    *why = "This zip holds a file with a name that is not allowed.";
                    goto fail;
                }
            }
        }
        if (!is_save && !is_state) {
            if (ln == 0 || nm[ln - 1] != '/') {
                fprintf(stderr, "eidos: saves: import: %s in the zip is not used\n", nm);
            }
            continue;
        }
        limit = is_save ? BW_SAVEMOVE_FILE_MAX : STATE_MAX;
        if (m[i].usize > limit || (m[i].method != 0 && m[i].method != 8) || lo > cd || cd - lo < 30
            || le32(z + lo) != ZIP_LOCAL) {
            goto bad;
        }
        data_at = lo + 30 + le16(z + lo + 26) + le16(z + lo + 28);
        if (data_at > cd || m[i].csize > cd - data_at || (m[i].method == 0 && m[i].csize != m[i].usize)) {
            goto bad;
        }
        if (is_state && l->n >= STATE_MODS) {
            *why = "This zip holds too many files.";
            goto fail;
        }
        for (k = 0; is_state && k < l->n; k++) {
            if (strcmp(l->v[k].ns, ns) == 0) {
                goto bad;       /* (the same mod twice) */
            }
        }
        if (is_save && *save != NULL) {
            goto bad;
        }
        if ((out = (u8 *)malloc(m[i].usize > 0 ? m[i].usize : 1)) == NULL) {
            *why = "Not enough memory to read this zip.";
            goto fail;
        }
        if (m[i].method == 0) {
            memcpy(out, z + data_at, m[i].usize);
        } else if (bw_inflate(z + data_at, m[i].csize, out, m[i].usize, NULL) != BW_INFLATE_OK) {
            free(out);
            goto bad;
        }
        if (bw_crc32(0, out, m[i].usize) != m[i].crc) {
            free(out);
            goto bad;
        }
        if (is_save) {
            *save = out;
            *save_size = m[i].usize;
        } else {
            StateFile *f;

            if (!state_ok(out, m[i].usize)) {
                free(out);
                *why = "This zip holds a mod file that is damaged.";
                goto fail;
            }
            if ((f = states_add(l)) == NULL) {
                free(out);
                *why = "Not enough memory to read this zip.";
                goto fail;
            }
            snprintf(f->ns, sizeof f->ns, "%s", ns);
            f->data = out;
            f->size = m[i].usize;
            l->n++;
        }
    }
    free(m);
    return 0;
bad:
    *why = "This zip is damaged.";
fail:
    free(m);
    free(*save);
    *save = NULL;
    states_free(l);
    return -1;
}

/* ------------------------------------------------------------------ */
/* Import                                                              */
/* ------------------------------------------------------------------ */

/* The version of the game that runs: VERSION_BLACK or VERSION_WHITE, 0 when
 * it is not known. */
static int running_version(void)
{
    const char *code = bw_lang_gamecode != NULL ? bw_lang_gamecode() : NULL;

    if (code == NULL || strlen(code) < 3 || code[0] != 'I' || code[1] != 'R') {
        return 0;
    }
    return code[2] == 'A' ? VERSION_WHITE : code[2] == 'B' ? VERSION_BLACK : 0;
}

/* The checks, in memory, before anything is written.  0 a save of this
 * game, else the answer (and `note`). */
static int judge(const u8 *save, u32 size, char *note, size_t note_size)
{
    int rom = -1, r, run = running_version();

    if (!bw_save_bytes_loadable(save, size)) {
        say(note, note_size, "This file is not a Pokemon Black or White save.");
        return BW_SAVEMOVE_NOT_SAVE;
    }
    /* the game's own loader, on the bytes in memory */
    r = bw_slots_judge_bytes(save, size, &rom);
    if (r == 0) {
        say(note, note_size, "This file is not a Pokemon Black or White save.");
        return BW_SAVEMOVE_NOT_SAVE;
    }
    if (r < 0) {
        fprintf(stderr, "eidos: saves: import: the game's loader is not running; the file's checksums decide\n");
    } else if (run != 0 && rom >= 0 && rom != run) {
        say(note, note_size, rom == VERSION_WHITE ? "This is a Pokemon White save."
                             : rom == VERSION_BLACK ? "This is a Pokemon Black save."
                                                    : "This save is from another game.");
        return BW_SAVEMOVE_OTHER_GAME;
    }
    return BW_SAVEMOVE_OK;
}

/* The checked save and its per-mod files as a new slot.  The folder is held
 * for the time. */
static int add_slot(const u8 *save, u32 size, const StateList *l, int *slot, char *note, size_t note_size)
{
    const char *saves = bw_save_dir();
    char path[PATH_LEN], rel[64], name[80];
    void *lock;
    int n, i, r;

    if (saves == NULL || saves[0] == '\0') {
        say(note, note_size, "There is no saves folder.");
        return BW_SAVEMOVE_WRITE;
    }
    (void)bw_plat_mkdirs(saves);
    if ((lock = bw_plat_lock_folder(saves)) == NULL) {
        say(note, note_size, "The saves folder is in use. Try again.");
        return BW_SAVEMOVE_BUSY;
    }
    n = bw_slots_free();
    if (n < 1 || bw_slots_path(n, path, sizeof path) != 0) {
        bw_plat_unlock_folder(lock);
        say(note, note_size, "The save could not be added.");
        return BW_SAVEMOVE_WRITE;
    }
    if (n == 1) {
        snprintf(rel, sizeof rel, "pokeblack.sav");
    } else {
        snprintf(rel, sizeof rel, "slots/save%d.sav", n);
    }
    if (bw_save_state_name(rel, name, sizeof name) != 0 || move_aside_states(saves, name) != 0) {
        bw_plat_unlock_folder(lock);
        say(note, note_size, "The save could not be added.");
        return BW_SAVEMOVE_WRITE;
    }
    /* the per-mod files first: a save is never there without them */
    for (i = 0; i < l->n; i++) {
        char sp[PATH_LEN];

        snprintf(sp, sizeof sp, "%s/mods/%s/%s.bin", saves, l->v[i].ns, name);
        if (make_parent(sp) != 0 || (r = write_new(sp, l->v[i].data, l->v[i].size)) != 0) {
            fprintf(stderr, "eidos: saves: import: %s could not be written\n", sp);
            bw_plat_unlock_folder(lock);
            say(note, note_size, "The save could not be added.");
            return BW_SAVEMOVE_WRITE;
        }
    }
    if (make_parent(path) != 0 || (r = write_new(path, save, size)) != 0) {
        fprintf(stderr, "eidos: saves: import: %s could not be written%s\n", path, r > 0 ? " (taken)" : "");
        bw_plat_unlock_folder(lock);
        say(note, note_size, "The save could not be added.");
        return BW_SAVEMOVE_WRITE;
    }
    bw_plat_unlock_folder(lock);
    fprintf(stderr, "eidos: saves: imported as slot %d (%s), %d per-mod file%s\n", n, path, l->n,
            l->n == 1 ? "" : "s");
    if (slot != NULL) {
        *slot = n;
    }
    return BW_SAVEMOVE_OK;
}

static int is_zip(const u8 *d, u32 n)
{
    return n >= 4 && le32(d) == ZIP_LOCAL;
}

/* One file in memory as a new slot.  The answer, and `note`. */
static int import_bytes(const u8 *data, u32 size, int *slot, char *note, size_t note_size)
{
    StateList l;
    u8 *save = NULL;
    u32 save_size = 0;
    int r;

    memset(&l, 0, sizeof l);
    if (is_zip(data, size)) {
        const char *why = NULL;

        if (zip_read(data, size, &save, &save_size, &l, &why) != 0) {
            say(note, note_size, why);
            return BW_SAVEMOVE_NOT_SAVE;
        }
    } else {
        save = (u8 *)data;
        save_size = size;
    }
    r = judge(save, save_size, note, note_size);
    if (r == BW_SAVEMOVE_OK) {
        r = add_slot(save, save_size, &l, slot, note, note_size);
    }
    if (save != data) {
        free(save);
    }
    states_free(&l);
    return r;
}

int bw_saves_import_file(const char *path, int *slot, char *note, size_t note_size)
{
    u8 *data;
    u32 size;
    int r, n = 0;

    if (path == NULL || read_all(path, BW_SAVEMOVE_FILE_MAX, &data, &size) != 0) {
        say(note, note_size, "The file could not be read.");
        return BW_SAVEMOVE_READ;
    }
    r = import_bytes(data, size, &n, note, note_size);
    free(data);
    if (r == BW_SAVEMOVE_OK) {
        if (slot != NULL) {
            *slot = n;
        }
        (void)bw_slots_added(n);            /* the Continue card shows it, the menu its rows again */
        say(note, note_size, "Save added.");
    }
    return r;
}

/* ---- the consoles' folder ---- */

typedef struct FolderScan {
    char (*names)[256];
    int n, cap;
} FolderScan;

static int folder_one(void *ctx, const char *name)
{
    FolderScan *s = (FolderScan *)ctx;

    if (name[0] == '.' || strlen(name) >= 256) {
        return 0;
    }
    if (s->n == s->cap) {
        int cap = s->cap ? s->cap * 2 : 16;
        char (*v)[256] = realloc(s->names, (size_t)cap * sizeof *v);

        if (v == NULL) {
            return 1;
        }
        s->names = v;
        s->cap = cap;
    }
    snprintf(s->names[s->n++], 256, "%s", name);
    return 0;
}

static int cmp_name(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* The file just added goes to <dir>/imported/, under a free name. */
static void put_away(const char *dir, const char *name)
{
    char from[PATH_LEN], to[PATH_LEN + 300], sub[PATH_LEN];
    int k;

    snprintf(from, sizeof from, "%s/%s", dir, name);
    snprintf(sub, sizeof sub, "%s/imported", dir);
    (void)bw_plat_mkdirs(sub);
    for (k = 1; k < 10000; k++) {
        int r;

        if (k == 1) {
            snprintf(to, sizeof to, "%s/%s", sub, name);
        } else {
            snprintf(to, sizeof to, "%s/%d-%s", sub, k, name);
        }
        r = bw_plat_move_new(from, to);
        if (r <= 0) {
            if (r < 0) {
                fprintf(stderr, "eidos: saves: import: %s could not be moved to %s\n", from, sub);
            }
            return;
        }
    }
}

int bw_saves_import_folder(const char *dir, int *added, char *note, size_t note_size)
{
    FolderScan s = { NULL, 0, 0 };
    int i, got = 0, refused = 0, last = 0, r = BW_SAVEMOVE_NONE;
    char one[200] = "";

    if (added != NULL) {
        *added = 0;
    }
    (void)bw_plat_mkdirs(dir);
    if (bw_plat_list_dir(dir, folder_one, &s) != 0 && s.n == 0) {
        if (note != NULL && note_size > 0) {
            snprintf(note, note_size, "No save files in %s", dir);
        }
        free(s.names);
        return BW_SAVEMOVE_NONE;
    }
    if (s.n > 1) {
        qsort(s.names, (size_t)s.n, sizeof *s.names, cmp_name);
    }
    for (i = 0; i < s.n; i++) {
        char path[PATH_LEN];
        u8 *data;
        u32 size;
        int slot = 0, a;

        if (snprintf(path, sizeof path, "%s/%s", dir, s.names[i]) >= (int)sizeof path
            || bw_plat_path_kind(path) != BW_PATH_FILE) {
            continue;
        }
        if (read_all(path, BW_SAVEMOVE_FILE_MAX, &data, &size) != 0) {
            refused++;
            continue;
        }
        a = import_bytes(data, size, &slot, one, sizeof one);
        free(data);
        if (a == BW_SAVEMOVE_OK) {
            got++;
            last = slot;
            put_away(dir, s.names[i]);
            r = BW_SAVEMOVE_OK;
        } else if (a == BW_SAVEMOVE_WRITE || a == BW_SAVEMOVE_BUSY) {
            r = a;
            break;              /* the folder cannot take more now */
        } else {
            fprintf(stderr, "eidos: saves: import: %s: %s\n", path, one);
            refused++;
        }
    }
    free(s.names);
    if (added != NULL) {
        *added = got;
    }
    if (got > 0) {
        (void)bw_slots_added(last);
    }
    {
        char a[64] = "", b[64] = "", line[300];

        if (got == 1) {
            snprintf(a, sizeof a, "Save added.");
        } else if (got > 1) {
            snprintf(a, sizeof a, "%d saves added.", got);
        }
        if (refused == 1 && got > 0) {
            snprintf(b, sizeof b, "1 file is not a save.");
        } else if (refused > 1) {
            snprintf(b, sizeof b, "%d files are not saves.", refused);
        }
        if (r == BW_SAVEMOVE_WRITE || r == BW_SAVEMOVE_BUSY) {
            snprintf(line, sizeof line, "%s%s%s", a, a[0] != '\0' ? " " : "", one);
        } else if (got == 0 && refused == 0) {
            snprintf(line, sizeof line, "No save files in %s", dir);
        } else if (got == 0 && refused == 1) {
            snprintf(line, sizeof line, "%s", one);     /* (the one file's reason) */
        } else {
            snprintf(line, sizeof line, "%s%s%s", a, a[0] != '\0' && b[0] != '\0' ? " " : "", b);
        }
        if (got == 0 && refused > 0 && r == BW_SAVEMOVE_NONE) {
            r = BW_SAVEMOVE_NOT_SAVE;
        }
        say(note, note_size, line);
    }
    return r;
}

/* ------------------------------------------------------------------ */
/* Export                                                              */
/* ------------------------------------------------------------------ */

/* "Pokemon Black - Hilda.sav": the game, the player's name (letters,
 * digits, space, dot, dash and underscore kept), the extension. */
static void export_name(const char *player, const char *ext, char *out, size_t n)
{
    char who[40];
    size_t k = 0;
    const char *p;
    int run = running_version();

    for (p = player != NULL ? player : ""; *p != '\0' && k + 1 < sizeof who; p++) {
        char c = *p;

        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '.'
            || c == '-' || c == '_') {
            who[k++] = c;
        }
    }
    while (k > 0 && (who[k - 1] == ' ' || who[k - 1] == '.')) {
        k--;
    }
    who[k] = '\0';
    snprintf(out, n, "Pokemon %s%s%s%s", run == VERSION_WHITE ? "White" : "Black", k > 0 ? " - " : "", who, ext);
}

int bw_saves_export_prepare(int slot, const char *player, char *src, size_t src_size, char *name, size_t name_size,
                            int *staged)
{
    const char *saves = bw_save_dir();
    char rel[64], sname[80];
    StateList l;
    u8 *save, *zip;
    u32 size, zsize;
    int k, r;

    *staged = 0;
    if (slot < 1 || !bw_slots_used(slot) || saves == NULL || bw_slots_path(slot, src, (u32)src_size) != 0) {
        return BW_SAVEMOVE_NONE;
    }
    if (slot == 1) {
        snprintf(rel, sizeof rel, "pokeblack.sav");
    } else {
        snprintf(rel, sizeof rel, "slots/save%d.sav", slot);
    }
    if (bw_save_state_name(rel, sname, sizeof sname) != 0 || states_of(saves, sname, &l) != 0) {
        return BW_SAVEMOVE_READ;
    }
    if (l.n == 0) {
        export_name(player, ".sav", name, name_size);
        return BW_SAVEMOVE_OK;              /* the slot's own file, as it is */
    }
    if (read_all(src, BW_SAVEMOVE_FILE_MAX, &save, &size) != 0) {
        states_free(&l);
        return BW_SAVEMOVE_READ;
    }
    zip = zip_make(save, size, &l, &zsize);
    free(save);
    states_free(&l);
    if (zip == NULL) {
        return BW_SAVEMOVE_WRITE;
    }
    /* the zip beside the saves for the time of the export */
    for (k = 1, r = 1; k < 1000 && r == 1; k++) {
        snprintf(src, src_size, "%s/export-%d.zip", saves, k);
        r = write_new(src, zip, zsize);
    }
    free(zip);
    if (r != 0) {
        return BW_SAVEMOVE_WRITE;
    }
    *staged = 1;
    export_name(player, ".zip", name, name_size);
    return BW_SAVEMOVE_OK;
}

int bw_saves_export_copy(const char *src, const char *dest)
{
    u8 *data;
    u32 size;
    int r;

    if (read_all(src, BW_SAVEMOVE_FILE_MAX, &data, &size) != 0) {
        return BW_SAVEMOVE_READ;
    }
    r = write_new(dest, data, size);
    free(data);
    return r == 0 ? BW_SAVEMOVE_OK : r > 0 ? BW_SAVEMOVE_TAKEN : BW_SAVEMOVE_WRITE;
}

int bw_saves_export_to_folder(const char *src, const char *dir, const char *name, char *out, size_t out_size)
{
    const char *dot = strrchr(name, '.');
    int stem = dot != NULL ? (int)(dot - name) : (int)strlen(name), k, r = BW_SAVEMOVE_TAKEN;

    if (bw_plat_mkdirs(dir) != 0) {
        return BW_SAVEMOVE_WRITE;
    }
    for (k = 1; k < 1000 && r == BW_SAVEMOVE_TAKEN; k++) {
        if (k == 1) {
            snprintf(out, out_size, "%s/%s", dir, name);
        } else {
            snprintf(out, out_size, "%s/%.*s (%d)%s", dir, stem, name, k, dot != NULL ? dot : "");
        }
        r = bw_saves_export_copy(src, out);
    }
    return r;
}

void bw_saves_export_done(const char *src, int staged)
{
    if (staged) {
        remove(src);                        /* (the zip made for this export, not a save of the folder) */
    }
}

/* ------------------------------------------------------------------ */
/* The dialogs, or the test switches in their place                    */
/* ------------------------------------------------------------------ */

static const char *env_of(const char *name)
{
    const char *v = getenv(name);

    return v != NULL && v[0] != '\0' ? v : NULL;
}

int bw_saves_folders(char *import_dir, char *export_dir, size_t n)
{
    const char *v = env_of("EIDOS_SAVE_FOLDERS");
    char both[2 * 1024 + 2];
    char *nl;

    import_dir[0] = export_dir[0] = '\0';
    if (v != NULL) {
        snprintf(import_dir, n, "%s/import", v);
        snprintf(export_dir, n, "%s/export", v);
        return 1;
    }
    if (bw_pick_save == NULL
        || bw_pick_save(NULL, BW_SAVEPICK_ASK_FOLDERS, "", "", "", both, sizeof both) != BW_SAVEPICK_FOLDER
        || (nl = strchr(both, '\n')) == NULL) {
        return 0;
    }
    *nl = '\0';
    snprintf(import_dir, n, "%s", both);
    snprintf(export_dir, n, "%s", nl + 1);
    return 1;
}

int bw_saves_pick_import(char *out, size_t n)
{
    char exp[1024];
    const char *v;

    if (bw_saves_folders(out, exp, n)) {
        return BW_SAVEPICK_FOLDER;
    }
    if ((v = env_of("EIDOS_SAVE_IMPORT_FILE")) != NULL) {
        snprintf(out, n, "%s", v);
        return strcmp(v, "-") == 0 ? BW_SAVEPICK_CANCELLED : BW_SAVEPICK_OK;
    }
    if (env_of("EIDOS_WINDOW_HIDDEN") != NULL || bw_pick_save == NULL) {
        snprintf(out, n, "%s", "No file dialog here.");
        return BW_SAVEPICK_UNAVAILABLE;
    }
    return bw_pick_save(NULL, BW_SAVEPICK_ASK_IMPORT, "Choose a Pokemon Black or White save", "", "", out, n);
}

int bw_saves_pick_export(const char *src, const char *name, char *out, size_t n)
{
    char imp[1024];
    const char *v;

    if (bw_saves_folders(imp, out, n)) {
        return BW_SAVEPICK_FOLDER;
    }
    if ((v = env_of("EIDOS_SAVE_EXPORT_FILE")) != NULL) {
        snprintf(out, n, "%s", v);
        return strcmp(v, "-") == 0 ? BW_SAVEPICK_CANCELLED : BW_SAVEPICK_OK;
    }
    if (env_of("EIDOS_WINDOW_HIDDEN") != NULL || bw_pick_save == NULL) {
        snprintf(out, n, "%s", "No file dialog here.");
        return BW_SAVEPICK_UNAVAILABLE;
    }
    return bw_pick_save(NULL, BW_SAVEPICK_ASK_EXPORT, "Export save", src, name, out, n);
}
