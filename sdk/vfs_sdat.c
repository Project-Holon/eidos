/*
 * sdk/vfs_sdat.c -- the sound archive append merge (sdk/vfs_sdat.h has the
 * model, the declaration grammar and the numbering rule).
 *
 * Why the old tables are left in place.  Every INFO and SYMB offset is
 * relative to its block and points at records or strings that sit anywhere
 * in the block.  Growing a record table in place would shift everything
 * behind it and every pointer would need rewriting, with a generic walk that
 * has to know the size of every record kind (PLAYER and GROUP records vary).
 * Appending a second, longer copy of the table at the end of the block needs
 * none of that: the old records and strings keep their offsets, the new
 * table repeats the old pointers and adds new ones, and one header offset
 * is redirected.  The cost is a few kilobytes of dead space per grown kind.
 *
 * Record layouts (verified against the shipped archive; the same decodes are
 * in engine/audio/sdat.c):
 *   SEQ     12 bytes: file id u32, bank u16, volume, cpr, ppr, player, 2 pad
 *   BANK    12 bytes: file id u32, four wave archive ids u16 (0xFFFF unused)
 *   WAVARC   4 bytes: file id u32
 * FAT entries are 16 bytes: absolute offset, size, two zero words.
 *
 * Reads are explicit byte shifts; no pointer casts of file bytes.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vfs_sdat.h"

#define KINDS      8
#define FILE_MAX   (16u * 1024u * 1024u)
#define IMAGE_MAX  0x7F000000u
#define ALIGN_FILE 0x20u

static u32 rd32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void wr32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

/* ------------------------------------------------------------------ */
/* The declaration parser                                              */
/* ------------------------------------------------------------------ */

static void set_err(char *err, size_t n, int line, const char *msg, const char *what)
{
    if (err != NULL && n > 0) {
        snprintf(err, n, "sdat.txt line %d: %.80s%s%.100s", line, msg,
                 what[0] != '\0' ? ": " : "", what);
    }
}

static int name_char_ok(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
        || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

void bw_sdat_mod_key(const char *mod_name, char *out, size_t size)
{
    size_t i, n = 0;

    if (out == NULL || size == 0) {
        return;
    }
    for (i = 0; mod_name != NULL && mod_name[i] != '\0' && n + 1 < size
                && n + 1 < BW_SDATM_NAME_MAX; i++) {
        out[n++] = name_char_ok(mod_name[i]) ? mod_name[i] : '_';
    }
    if (n == 0 && size > 3) {
        memcpy(out, "mod", 3);   /* (a mod has a name: its folder's at least) */
        n = 3;
    }
    out[n] = '\0';
}

/* `ref` with the part before its last ':' made a mod key, into `out` (an
 * entry's own name holds no ':', a mod's name may). */
static void key_qualified(const char *ref, char *out, size_t size)
{
    const char *colon = strrchr(ref, ':');
    char *mod;
    char key[BW_SDATM_NAME_MAX];
    size_t n;

    if (colon == NULL) {
        snprintf(out, size, "%s", ref);
        return;
    }
    n = (size_t)(colon - ref);
    mod = (char *)malloc(n + 1);
    if (mod == NULL) {
        snprintf(out, size, "%s", ref);
        return;
    }
    memcpy(mod, ref, n);
    mod[n] = '\0';
    bw_sdat_mod_key(mod, key, sizeof(key));
    free(mod);
    snprintf(out, size, "%s%s", key, colon);
}

static int name_ok(const char *s)
{
    size_t i, n = strlen(s);

    if (n == 0 || n >= BW_SDATM_NAME_MAX) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (!name_char_ok(s[i])) {
            return 0;
        }
    }
    return 1;
}

static int num_in(const char *s, u32 max, u32 *out)
{
    char *end;
    unsigned long v;

    if (s[0] < '0' || s[0] > '9') {
        return 0;
    }
    v = strtoul(s, &end, 10);
    if (*end != '\0' || v > max) {
        return 0;
    }
    *out = (u32)v;
    return 1;
}

void bw_sdat_decl_free(BwSdatDecl *decl)
{
    if (decl != NULL) {
        free(decl->entries);
        decl->entries = NULL;
        decl->count = 0;
    }
}

static int kind_of_word(const char *w, BwSdatMKind *kind)
{
    if (strcmp(w, "wavarc") == 0) {
        *kind = BW_SDATM_WAVARC;
    } else if (strcmp(w, "bank") == 0) {
        *kind = BW_SDATM_BANK;
    } else if (strcmp(w, "seq") == 0) {
        *kind = BW_SDATM_SEQ;
    } else {
        return 0;
    }
    return 1;
}

/* `replace <kind> <original> = <file>`, `replace wave <original>:<index> = <file>` */
static int parse_replace(char **tok, int n, int lineno, BwSdatEntry *e, char *err, size_t en)
{
    if (n != 5 || strcmp(tok[3], "=") != 0) {
        set_err(err, en, lineno, "expected `replace <kind> <original> = <file>`", "");
        return -1;
    }
    e->replace = 1;
    if (strcmp(tok[1], "wave") == 0) {
        char *colon = strrchr(tok[2], ':');

        if (colon == NULL || !num_in(colon + 1, 0xFFFFFFu, &e->wave_index)) {
            set_err(err, en, lineno, "expected `replace wave <wavarc>:<index> = <file>`", tok[2]);
            return -1;
        }
        *colon = '\0';
        e->kind = BW_SDATM_WAVARC;
        e->one_wave = 1;
    } else if (!kind_of_word(tok[1], &e->kind)) {
        set_err(err, en, lineno, "unknown kind", tok[1]);
        return -1;
    }
    if (tok[2][0] == '\0' || strlen(tok[2]) >= BW_SDATM_REF_MAX) {
        set_err(err, en, lineno, "bad name", tok[2]);
        return -1;
    }
    strcpy(e->refs[0], tok[2]);
    e->nrefs = 1;
    if (strlen(tok[4]) >= BW_SDATM_FILE_MAX) {
        set_err(err, en, lineno, "file name too long", tok[4]);
        return -1;
    }
    strcpy(e->file, tok[4]);
    return 0;
}

/* Where the comment of a line starts: a '#' at the line's start or after
 * white space.  The third word of a replace line can be a number (`replace
 * seq #1351 = a.sseq`): a '#' with a digit after it is no comment there. */
static size_t comment_at(const char *line)
{
    const char *p = line, *ref = NULL;
    size_t i;
    int w;

    for (w = 0; w < 3; w++) {
        size_t len;

        p += strspn(p, " \t");
        len = strcspn(p, " \t");
        if (w == 0 && (len != 7 || strncmp(p, "replace", 7) != 0)) {
            break;
        }
        if (w == 2 && p[0] == '#' && p[1] >= '0' && p[1] <= '9') {
            ref = p;
        }
        p += len;
    }
    for (i = 0; line[i] != '\0'; i++) {
        if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t') && line + i != ref) {
            break;
        }
    }
    return i;
}

/* Parse one line (already cut at the comment, trimmed, non-empty). */
static int parse_line(char *line, int lineno, BwSdatEntry *e, char *err, size_t en)
{
    char *tok[16];
    int n = 0, i;
    char *p = line;

    while (*p != '\0') {
        while (*p == ' ' || *p == '\t') {
            *p++ = '\0';
        }
        if (*p == '\0') {
            break;
        }
        if (n == 16) {
            set_err(err, en, lineno, "too many words", "");
            return -1;
        }
        tok[n++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
    }
    memset(e, 0, sizeof(*e));
    e->volume = 127;
    e->cpr = 64;
    e->ppr = 64;
    e->player = 0;
    if (n > 0 && strcmp(tok[0], "replace") == 0) {
        return parse_replace(tok, n, lineno, e, err, en);
    }
    if (n < 4 || strcmp(tok[2], "=") != 0) {
        set_err(err, en, lineno, "expected `<kind> <name> = <file>`", "");
        return -1;
    }
    if (!kind_of_word(tok[0], &e->kind)) {
        set_err(err, en, lineno, "unknown kind", tok[0]);
        return -1;
    }
    if (!name_ok(tok[1])) {
        set_err(err, en, lineno, "bad name", tok[1]);
        return -1;
    }
    strcpy(e->name, tok[1]);
    if (strlen(tok[3]) >= BW_SDATM_FILE_MAX) {
        set_err(err, en, lineno, "file name too long", tok[3]);
        return -1;
    }
    strcpy(e->file, tok[3]);

    for (i = 4; i < n; i++) {
        char *eq = strchr(tok[i], '=');
        const char *key, *val;
        u32 v;

        if (eq == NULL) {
            set_err(err, en, lineno, "expected key=value", tok[i]);
            return -1;
        }
        *eq = '\0';
        key = tok[i];
        val = eq + 1;
        if (strcmp(key, "wavarc") == 0 && e->kind == BW_SDATM_BANK) {
            const char *q = val;
            while (1) {
                const char *comma = strchr(q, ',');
                size_t len = comma != NULL ? (size_t)(comma - q) : strlen(q);
                if (len == 0 || len >= BW_SDATM_REF_MAX
                    || e->nrefs == BW_SDATM_REFS_MAX) {
                    set_err(err, en, lineno, "bad wavarc list (1 to 4 refs)", val);
                    return -1;
                }
                memcpy(e->refs[e->nrefs], q, len);
                e->refs[e->nrefs][len] = '\0';
                e->nrefs++;
                if (comma == NULL) {
                    break;
                }
                q = comma + 1;
            }
        } else if (strcmp(key, "bank") == 0 && e->kind == BW_SDATM_SEQ) {
            if (val[0] == '\0' || strlen(val) >= BW_SDATM_REF_MAX) {
                set_err(err, en, lineno, "bad bank ref", val);
                return -1;
            }
            strcpy(e->refs[0], val);
            e->nrefs = 1;
        } else if (e->kind == BW_SDATM_SEQ
                   && (strcmp(key, "volume") == 0 || strcmp(key, "cpr") == 0
                       || strcmp(key, "ppr") == 0 || strcmp(key, "player") == 0)) {
            u32 max = strcmp(key, "player") == 0 ? 7u : 127u;
            if (!num_in(val, max, &v)) {
                set_err(err, en, lineno, "value out of range", val);
                return -1;
            }
            if (strcmp(key, "volume") == 0) {
                e->volume = v;
            } else if (strcmp(key, "cpr") == 0) {
                e->cpr = v;
            } else if (strcmp(key, "ppr") == 0) {
                e->ppr = v;
            } else {
                e->player = v;
            }
        } else {
            set_err(err, en, lineno, "key not valid for this kind", key);
            return -1;
        }
    }
    if (e->kind == BW_SDATM_BANK && e->nrefs == 0) {
        set_err(err, en, lineno, "bank needs wavarc=", "");
        return -1;
    }
    if (e->kind == BW_SDATM_SEQ && e->nrefs == 0) {
        set_err(err, en, lineno, "seq needs bank=", "");
        return -1;
    }
    return 0;
}

int bw_sdat_parse_decl(const char *text, BwSdatDecl *out, char *err, size_t err_size)
{
    const char *p = text;
    u32 cap = 0;
    int lineno = 0;

    out->entries = NULL;
    out->count = 0;
    if (err != NULL && err_size > 0) {
        err[0] = '\0';
    }
    while (*p != '\0') {
        const char *eol = strchr(p, '\n');
        size_t len = eol != NULL ? (size_t)(eol - p) : strlen(p);
        char *line = (char *)malloc(len + 1);
        size_t i, start = 0;
        BwSdatEntry e;
        u32 j;

        lineno++;
        if (line == NULL) {
            bw_sdat_decl_free(out);
            set_err(err, err_size, lineno, "out of memory", "");
            return -1;
        }
        memcpy(line, p, len);
        line[len] = '\0';
        p += len;
        if (*p == '\n') {
            p++;
        }
        i = comment_at(line);
        line[i] = '\0';
        while (i > 0 && (line[i - 1] == ' ' || line[i - 1] == '\t' || line[i - 1] == '\r')) {
            line[--i] = '\0';
        }
        while (line[start] == ' ' || line[start] == '\t') {
            start++;
        }
        if (line[start] == '\0') {
            free(line);
            continue;
        }
        if (parse_line(line + start, lineno, &e, err, err_size) != 0) {
            free(line);
            bw_sdat_decl_free(out);
            return -1;
        }
        e.line = lineno;
        free(line);
        for (j = 0; j < out->count; j++) {
            if (!e.replace && !out->entries[j].replace && out->entries[j].kind == e.kind
                && strcmp(out->entries[j].name, e.name) == 0) {
                set_err(err, err_size, lineno, "duplicate name", e.name);
                bw_sdat_decl_free(out);
                return -1;
            }
        }
        if (out->count == cap) {
            u32 ncap = cap == 0 ? 16 : cap * 2;
            BwSdatEntry *ne = (BwSdatEntry *)realloc(out->entries, ncap * sizeof(*ne));
            if (ne == NULL) {
                set_err(err, err_size, lineno, "out of memory", "");
                bw_sdat_decl_free(out);
                return -1;
            }
            out->entries = ne;
            cap = ncap;
        }
        out->entries[out->count++] = e;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Reading an archive image                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    const u8 *d;
    u32 size;
    u32 symb_off, symb_size, info_off, info_size, fat_off, fat_size;
    int has_symb;
    u32 fat_count;
    u32 count[KINDS];   /* INFO record counts */
    u32 tab[KINDS];     /* INFO-relative table offset, 0 = none */
    u32 stab[KINDS];    /* SYMB-relative name table offset, 0 = none */
} Image;

static const char *block_ok(const u8 *d, u32 size, u32 off, const char *magic,
                            u32 *bsize)
{
    u32 sz;

    if ((size_t)off + 12 > size || memcmp(d + off, magic, 4) != 0) {
        return "block missing";
    }
    sz = rd32(d + off + 4);
    if (sz < 12 || (size_t)off + sz > size) {
        return "block runs past the end";
    }
    *bsize = sz;
    return NULL;
}

static const char *img_parse(Image *im, const u8 *d, u32 size)
{
    const char *e;
    u32 file_off, file_sz, k;

    memset(im, 0, sizeof(*im));
    if (size < 0x40 || memcmp(d, "SDAT", 4) != 0) {
        return "not an SDAT image";
    }
    im->d = d;
    im->size = size;
    im->symb_off = rd32(d + 0x10);
    im->info_off = rd32(d + 0x18);
    im->fat_off = rd32(d + 0x20);
    file_off = rd32(d + 0x28);
    if ((e = block_ok(d, size, im->info_off, "INFO", &im->info_size)) != NULL) {
        return "INFO block bad";
    }
    if ((e = block_ok(d, size, im->fat_off, "FAT ", &im->fat_size)) != NULL) {
        return "FAT block bad";
    }
    if ((e = block_ok(d, size, file_off, "FILE", &file_sz)) != NULL) {
        return "FILE block bad";
    }
    if (rd32(d + 0x14) != 0) {
        if ((e = block_ok(d, size, im->symb_off, "SYMB", &im->symb_size)) != NULL) {
            return "SYMB block bad";
        }
        im->has_symb = 1;
    }
    if (im->fat_size < 12) {
        return "FAT block bad";
    }
    im->fat_count = rd32(d + im->fat_off + 8);
    if (im->fat_count > (im->fat_size - 12) / 16) {
        return "FAT count past its block";
    }
    for (k = 0; k < KINDS; k++) {
        u32 off = k * 4 + 8 <= im->info_size ? rd32(d + im->info_off + 8 + k * 4) : 0;

        if (off != 0 && (size_t)off + 4 <= im->info_size) {
            u32 c = rd32(d + im->info_off + off);
            if ((size_t)off + 4 + (size_t)c * 4 <= im->info_size) {
                im->count[k] = c;
                im->tab[k] = off;
            }
        }
        if (im->has_symb) {
            u32 soff = rd32(d + im->symb_off + 8 + k * 4);
            if (soff != 0 && (size_t)soff + 4 <= im->symb_size) {
                u32 sc = rd32(d + im->symb_off + soff);
                if ((size_t)soff + 4 + (size_t)sc * 4 <= im->symb_size
                    && sc == im->count[k]) {
                    im->stab[k] = soff;
                }
            }
        }
    }
    return NULL;
}

static int symb_find(const Image *im, u32 kind, const char *name, u32 *id)
{
    u32 i;

    if (kind >= KINDS || !im->has_symb || im->stab[kind] == 0) {
        return -1;
    }
    for (i = 0; i < im->count[kind]; i++) {
        u32 so = rd32(im->d + im->symb_off + im->stab[kind] + 4 + i * 4);
        const char *s;
        size_t room;

        if (so == 0 || so >= im->symb_size) {
            continue;
        }
        s = (const char *)(im->d + im->symb_off + so);
        room = im->symb_size - so;
        if (memchr(s, 0, room) != NULL && strcmp(s, name) == 0) {
            *id = i;
            return 0;
        }
    }
    return -1;
}

int bw_sdat_lookup(const u8 *sdat, u32 size, BwSdatMKind kind,
                   const char *qualified_name, u32 *id)
{
    Image im;
    char key[2 * BW_SDATM_NAME_MAX + 2];

    if (qualified_name == NULL || img_parse(&im, sdat, size) != NULL) {
        return -1;
    }
    /* a mod's names are filed under its key: "Fairy Type:zap" finds
     * "Fairy_Type:zap" */
    key_qualified(qualified_name, key, sizeof(key));
    return symb_find(&im, (u32)kind, key, id);
}

/* `n` bytes at `off` of a file `size` long. */
static int read_at(FILE *f, u32 size, u32 off, void *out, u32 n)
{
    return off <= size && n <= size - off && fseek(f, (long)off, SEEK_SET) == 0
           && fread(out, 1, n, f) == n ? 0 : -1;
}

int bw_sdat_names_read(const char *path, BwSdatMKind kind, BwSdatNames *out)
{
    FILE *f = fopen(path, "rb");
    u8 head[0x20], info[0x28], symb[0x28], word[4];
    u32 size, info_off, info_size, symb_off, tab;
    long end;
    int rc = -1;

    memset(out, 0, sizeof(*out));
    if (f == NULL) {
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (end = ftell(f)) < 0 || (unsigned long)end > 0x7FFFFFFFul) {
        goto done;
    }
    size = (u32)end;
    if (read_at(f, size, 0, head, sizeof(head)) != 0 || memcmp(head, "SDAT", 4) != 0
        || rd32(head + 0x14) == 0) {
        goto done;
    }
    symb_off = rd32(head + 0x10);
    info_off = rd32(head + 0x18);
    if (read_at(f, size, symb_off, symb, sizeof(symb)) != 0 || memcmp(symb, "SYMB", 4) != 0
        || read_at(f, size, info_off, info, sizeof(info)) != 0 || memcmp(info, "INFO", 4) != 0) {
        goto done;
    }
    out->size = rd32(symb + 4);
    info_size = rd32(info + 4);
    if (out->size < sizeof(symb) || out->size > size - symb_off || info_size < sizeof(info) || info_size > size - info_off) {
        goto done;
    }
    /* the count of the kind's entries, and the name table that has as many */
    tab = rd32(info + 8 + (u32)kind * 4);
    out->table = rd32(symb + 8 + (u32)kind * 4);
    if (tab == 0 || tab > info_size - 4 || read_at(f, size, info_off + tab, word, 4) != 0
        || out->table == 0 || out->table > out->size - 4) {
        goto done;
    }
    out->count = rd32(word);
    if (out->count > (out->size - 4 - out->table) / 4) {
        goto done;
    }
    out->symb = (u8 *)malloc(out->size);
    if (out->symb == NULL || read_at(f, size, symb_off, out->symb, out->size) != 0
        || rd32(out->symb + out->table) != out->count) {
        goto done;
    }
    rc = 0;

done:
    fclose(f);
    if (rc != 0) {
        bw_sdat_names_free(out);
    }
    return rc;
}

int bw_sdat_names_find(const BwSdatNames *names, const char *name, u32 *id)
{
    size_t len = strlen(name) + 1;
    u32 i;

    for (i = 0; i < names->count; i++) {
        u32 at = rd32(names->symb + names->table + 4 + i * 4);

        if (at != 0 && at < names->size && len <= names->size - at
            && memcmp(names->symb + at, name, len) == 0) {
            *id = i;
            return 0;
        }
    }
    return -1;
}

void bw_sdat_names_free(BwSdatNames *names)
{
    free(names->symb);
    memset(names, 0, sizeof(*names));
}

/* ------------------------------------------------------------------ */
/* The merge                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    u32 mod;
    const BwSdatEntry *e;
    u32 id;
    u32 file_id;
    u32 file_off;
    const u8 *data;
    u32 size;
    u32 ref_id[BW_SDATM_REFS_MAX];
    char qname[2 * BW_SDATM_NAME_MAX + 2];
} Item;

/* One wave put in the place of a wave of an archive. */
typedef struct {
    u32 index;
    u32 mod;
    const u8 *data;     /* the wave's head and samples */
    u32 size;
} Wave;

/* An original entry with a mod's file in its place. */
typedef struct {
    BwSdatMKind kind;
    u32 id;
    u32 mod;            /* whose whole file it is */
    u32 file_id;
    u32 file_off;
    const u8 *data;     /* NULL: the game's file, with waves to put in */
    u32 size;
    u8 *own;            /* the archive built again */
    Wave *waves;
    u32 nwaves;
    int effect;         /* a sound effect uses it */
} Repl;

/* What the merge makes of the archive. */
typedef struct {
    const Image *im;
    const Item *items;
    u32 nitems;
    const Repl *reps;
    u32 nreps;
} Sounds;

typedef struct {
    u8 *p;
    u32 len;
    u32 cap;
    int failed;
} Buf;

static void buf_need(Buf *b, u32 extra)
{
    if (b->failed) {
        return;
    }
    if (extra > IMAGE_MAX || b->len > IMAGE_MAX - extra) {
        b->failed = 1;
        return;
    }
    if (b->len + extra > b->cap) {
        u32 ncap = b->cap == 0 ? 1u << 16 : b->cap;
        u8 *np;
        while (ncap < b->len + extra) {
            ncap = ncap > IMAGE_MAX / 2 ? IMAGE_MAX : ncap * 2;
        }
        np = (u8 *)realloc(b->p, ncap);
        if (np == NULL) {
            b->failed = 1;
            return;
        }
        b->p = np;
        b->cap = ncap;
    }
}

static void buf_put(Buf *b, const void *src, u32 n)
{
    buf_need(b, n);
    if (!b->failed && n > 0) {
        memcpy(b->p + b->len, src, n);
        b->len += n;
    }
}

static void buf_zero(Buf *b, u32 n)
{
    buf_need(b, n);
    if (!b->failed && n > 0) {
        memset(b->p + b->len, 0, n);
        b->len += n;
    }
}

static void buf_align(Buf *b, u32 a)
{
    buf_zero(b, (a - (b->len & (a - 1))) & (a - 1));
}

static void buf_put32(Buf *b, u32 v)
{
    u8 t[4];
    wr32(t, v);
    buf_put(b, t, 4);
}

static void buf_set32(Buf *b, u32 at, u32 v)
{
    if (!b->failed && at + 4 <= b->len) {
        wr32(b->p + at, v);
    }
}

static const char *kind_magic(BwSdatMKind k)
{
    return k == BW_SDATM_SEQ ? "SSEQ" : k == BW_SDATM_BANK ? "SBNK" : "SWAR";
}

static const char *kind_word(BwSdatMKind k)
{
    return k == BW_SDATM_SEQ ? "seq" : k == BW_SDATM_BANK ? "bank" : "wavarc";
}

/* Resolve one reference to an id of `kind`.  `total` is the final count of
 * that kind (original plus added), the bound for a `#<id>` reference. */
static int resolve_ref(const Image *im, const Item *items, u32 nitems,
                       BwSdatMKind kind, u32 mod, const char *ref, u32 total,
                       u32 *id)
{
    u32 i;

    if (ref[0] == '#') {
        u32 v;
        if (!num_in(ref + 1, 0xFFFFFFFFu, &v) || v >= total) {
            return -1;
        }
        *id = v;
        return 0;
    }
    if (strchr(ref, ':') != NULL) {
        char key[2 * BW_SDATM_NAME_MAX + 2];

        key_qualified(ref, key, sizeof(key));
        for (i = 0; i < nitems; i++) {
            if (items[i].e->kind == kind && strcmp(items[i].qname, key) == 0) {
                *id = items[i].id;
                return 0;
            }
        }
        return -1;
    }
    for (i = 0; i < nitems; i++) {
        if (items[i].mod == mod && items[i].e->kind == kind
            && strcmp(items[i].e->name, ref) == 0) {
            *id = items[i].id;
            return 0;
        }
    }
    return symb_find(im, (u32)kind, ref, id);
}

static u32 rec_size(BwSdatMKind k)
{
    return k == BW_SDATM_WAVARC ? 4u : 12u;
}

/* ------------------------------------------------------------------ */
/* Player heaps and the sound heap                                     */
/* ------------------------------------------------------------------ */

/*
 * A sound effect plays out of its player's heap: NNSi_SndArcPlayerStartSeq
 * (arm9 nns_snd_arcplayer.c) loads the bank, the bank's wave archives and
 * the sequence into the heap NNS_SndArcPlayerSetup (nns_snd_arc.c) cut for
 * the player out of the sound heap, as large as the PLAYER record says
 * (10200 bytes for players 1, 2, 3 and 5, 2000 for player 4).  When a file
 * does not fit the start fails and the sound is silent.  So a player that
 * plays a mod's sequence gets a record as large as the largest such
 * sequence needs, and the game's own sequences play as before in a larger
 * heap.  A player with no heap (0, the music, and 6, the fanfares) plays
 * what GFL_USE_LoadBgmData loaded into the sound heap itself.
 *
 * What a file costs a heap: its size, the 0x20 bytes NNSi_SndArcLoadFile
 * asks for on top, rounded to 0x20 by NNS_SndHeapAlloc, the 0x20-byte block
 * head that function puts before it and up to 0x20 bytes of alignment in
 * the frame heap (NNS_FndAllocFromFrmHeapEx with alignment 0x20).
 * PLAYER_HEAD holds a player heap's own heads: the sound heap's 0x10, the
 * frame heap's 0x30 and the first level NNSi_SndHeapAllocLevel takes.
 *
 * Everything the merge adds to the sound heap is given back on top of the
 * game's size (bw_sdat_sound_heap_extra): the grown INFO and FAT blocks,
 * which NNS_SndArcInit loads into it, each raised player's extra bytes and
 * a mod's music past the largest the game has on that player.  The room
 * the game leaves for its music stays what it was.
 *
 * Replaced files that are larger than the game's need room in the places the
 * game's have.  A sound effect's files can lie in the sound heap itself, all
 * at once: group 0, which GFL_USE_ResetSound loads, and the sets of
 * GFL_USE_LoadSeqSet.  So each counts with all it grows.  Of the music only
 * the top of gfl_use.c's stack of SND_SLOTS has its waves loaded, and the
 * ones below keep their sequence and bank: the largest growth of one piece,
 * and for each slot below the largest growth of a sequence and bank.
 */
#define SND_SLOTS        6u
#define FILE_COST(size)  ((((size) + 0x20u + 0x1Fu) & ~0x1Fu) + 0x40u)
#define PLAYER_HEAD      0x100u
#define PLAYER_KIND      4u     /* the PLAYER record table */
#define PLAYER_REC       8u     /* playable count u8, pad, channel mask u16, heap size u32 */
#define PLAYERS_MAX      32u    /* NNS_SndArcPlayerSetup reads players 0..31 */
#define PLAYER_HEAP_HEAD 0x40u  /* NNS_SndPlayerCreateHeap's 0x14 head, rounded, and the block head */

static u32 g_heap_extra;

u32 bw_sdat_sound_heap_extra(void)
{
    return g_heap_extra;
}

/* An original record of `kind`, at least `len` bytes, or NULL. */
static const u8 *base_record(const Image *im, u32 kind, u32 id, u32 len)
{
    u32 off;

    if (kind >= KINDS || im->tab[kind] == 0 || id >= im->count[kind]) {
        return NULL;
    }
    off = rd32(im->d + im->info_off + im->tab[kind] + 4 + id * 4);
    if (off == 0 || (size_t)off + len > im->info_size) {
        return NULL;
    }
    return im->d + im->info_off + off;
}

static u32 base_file_size(const Image *im, u32 fid)
{
    return fid < im->fat_count ? rd32(im->d + im->fat_off + 12 + fid * 16 + 4) : 0;
}

static const Item *added_item(const Sounds *s, BwSdatMKind kind, u32 id)
{
    u32 i;

    for (i = 0; i < s->nitems; i++) {
        if (s->items[i].e->kind == kind && s->items[i].id == id) {
            return &s->items[i];
        }
    }
    return NULL;
}

static const Repl *replaced_entry(const Sounds *s, BwSdatMKind kind, u32 id)
{
    u32 i;

    for (i = 0; i < s->nreps; i++) {
        if (s->reps[i].kind == kind && s->reps[i].id == id) {
            return &s->reps[i];
        }
    }
    return NULL;
}

/* The size of an original entry's file, a mod's in its place or the game's;
 * `rec` is its record. */
static u32 entry_file_size(const Sounds *s, BwSdatMKind kind, u32 id, const u8 *rec)
{
    const Repl *r = replaced_entry(s, kind, id);

    if (r != NULL) {
        return r->size;
    }
    return base_file_size(s->im, kind == BW_SDATM_WAVARC ? rd32(rec) & 0xFFFFFFu : rd32(rec));
}

static u32 rec_bank(const u8 *rec)
{
    return (u32)rec[4] | (u32)rec[5] << 8;
}

static u32 rec_wavarc(const u8 *rec, u32 i)
{
    return (u32)rec[4 + i * 2] | (u32)rec[5 + i * 2] << 8;
}

static u32 wavarc_cost(const Sounds *s, u32 id)
{
    const Item *it = added_item(s, BW_SDATM_WAVARC, id);
    const u8 *rec;

    if (it != NULL) {
        return FILE_COST(it->size);
    }
    rec = base_record(s->im, BW_SDATM_WAVARC, id, 4);
    return rec != NULL ? FILE_COST(entry_file_size(s, BW_SDATM_WAVARC, id, rec)) : 0;
}

/* What a sequence on bank `bank` with a `seq_size`-byte file needs of a
 * player heap, the wave archives only with `waves`. */
static u32 seq_need(const Sounds *s, u32 seq_size, u32 bank, int waves)
{
    const Item *it = added_item(s, BW_SDATM_BANK, bank);
    u32 need = PLAYER_HEAD + FILE_COST(seq_size), r;

    if (it != NULL) {
        need += FILE_COST(it->size);
        for (r = 0; waves && r < it->e->nrefs; r++) {
            need += wavarc_cost(s, it->ref_id[r]);
        }
    } else {
        const u8 *rec = base_record(s->im, BW_SDATM_BANK, bank, 12);

        if (rec != NULL) {
            need += FILE_COST(entry_file_size(s, BW_SDATM_BANK, bank, rec));
            for (r = 0; waves && r < 4; r++) {
                if (rec_wavarc(rec, r) != 0xFFFFu) {
                    need += wavarc_cost(s, rec_wavarc(rec, r));
                }
            }
        }
    }
    return need;
}

/* The same of the game's sequence `id`, whose record is `rec`. */
static u32 game_seq_need(const Sounds *s, u32 id, const u8 *rec, int waves)
{
    return seq_need(s, entry_file_size(s, BW_SDATM_SEQ, id, rec), rec_bank(rec), waves);
}

/* The largest need of the game's own sequences on `player`. */
static u32 base_player_need(const Image *im, u32 player)
{
    const Sounds game = { im, NULL, 0, NULL, 0 };
    u32 i, best = 0;

    for (i = 0; i < im->count[BW_SDATM_SEQ]; i++) {
        const u8 *rec = base_record(im, BW_SDATM_SEQ, i, 12);
        u32 need;

        if (rec == NULL || rec[9] != player) {
            continue;
        }
        need = game_seq_need(&game, i, rec, 1);
        if (need > best) {
            best = need;
        }
    }
    return best;
}

u32 bw_sdat_whole_extra(const u8 *game, u32 game_size, const u8 *mod, u32 mod_size)
{
    Image a, b;
    u32 k, extra;

    if (img_parse(&a, game, game_size) != NULL || img_parse(&b, mod, mod_size) != NULL) {
        return 0;
    }
    extra = (b.info_size > a.info_size ? b.info_size - a.info_size : 0u) + (b.fat_size > a.fat_size ? b.fat_size - a.fat_size : 0u);
    for (k = 0; k < PLAYERS_MAX; k++) {
        const u8 *was = base_record(&a, PLAYER_KIND, k, PLAYER_REC), *is = base_record(&b, PLAYER_KIND, k, PLAYER_REC);
        const u32 heap_was = was != NULL ? rd32(was + 4) : 0, heap_is = is != NULL ? rd32(is + 4) : 0;

        extra += heap_is > heap_was ? heap_is - heap_was : 0;
        if (is != NULL && heap_is == 0) {       /* (music: its files lie in the sound heap itself) */
            const u32 need = base_player_need(&b, k), had = base_player_need(&a, k);

            extra += need > had ? need - had : 0;
        }
    }
    return extra;
}

/* The replaced entries the game's sequence `id` plays from, into `used` (6
 * at most: the sequence, its bank, four wave archives); returns how many. */
static u32 seq_replaced(const Sounds *s, u32 id, const u8 *rec, const Repl **used)
{
    const u8 *bank = base_record(s->im, BW_SDATM_BANK, rec_bank(rec), 12);
    u32 n = 0, r;

    if ((used[n] = replaced_entry(s, BW_SDATM_SEQ, id)) != NULL) {
        n++;
    }
    if (bank != NULL) {
        if ((used[n] = replaced_entry(s, BW_SDATM_BANK, rec_bank(rec))) != NULL) {
            n++;
        }
        for (r = 0; r < 4; r++) {
            if ((used[n] = replaced_entry(s, BW_SDATM_WAVARC, rec_wavarc(bank, r))) != NULL) {
                n++;
            }
        }
    }
    return n;
}

/* The players the game's own sequences need larger with the replaced files,
 * into `raise`; returns what those files add to the sound heap. */
static u32 replaced_need(const Sounds *s, Repl *reps, u32 *raise)
{
    const Sounds game = { s->im, NULL, 0, NULL, 0 };
    u32 i, k, music = 0, music_below = 0, extra = 0;

    if (s->nreps == 0) {
        return 0;
    }
    for (i = 0; i < s->im->count[BW_SDATM_SEQ]; i++) {
        const u8 *rec = base_record(s->im, BW_SDATM_SEQ, i, 12), *player;
        const Repl *used[7];
        u32 n, was, now;

        if (rec == NULL || (n = seq_replaced(s, i, rec, used)) == 0 || rec[9] >= PLAYERS_MAX
            || (player = base_record(s->im, PLAYER_KIND, rec[9], PLAYER_REC)) == NULL) {
            continue;
        }
        was = game_seq_need(&game, i, rec, 1);
        now = game_seq_need(s, i, rec, 1);
        if (rd32(player + 4) != 0) {
            if (now > was && now > rd32(player + 4) && now > raise[rec[9]]) {
                raise[rec[9]] = now;
            }
            for (k = 0; k < n; k++) {
                reps[used[k] - s->reps].effect = 1;
            }
            continue;
        }
        if (now > was && now - was > music) {
            music = now - was;
        }
        was = game_seq_need(&game, i, rec, 0);
        now = game_seq_need(s, i, rec, 0);
        if (now > was && now - was > music_below) {
            music_below = now - was;
        }
    }
    for (i = 0; i < s->nreps; i++) {
        const Repl *r = &s->reps[i];
        u32 was, now = FILE_COST(r->size);

        if (r->effect) {
            was = FILE_COST(entry_file_size(&game, r->kind, r->id, base_record(s->im, (u32)r->kind, r->id, 4)));
            extra += now > was ? now - was : 0;
        }
    }
    return extra + music + (SND_SLOTS - 1u) * music_below;
}

/* ------------------------------------------------------------------ */
/* Replaced entries                                                    */
/* ------------------------------------------------------------------ */

#define SWAR_COUNT  0x38u   /* the count of waves; their offsets follow */
#define SWAR_TABLE  0x3Cu
#define SWAV_WAVE   0x18u   /* a SWAV's wave, after its file and block heads */
#define WAVE_HEAD   12u     /* format, loop flag, rate, timer, loop start, loop length */

static const u8 *file_of(const BwSdatAdd *a, const char *name, u32 *size)
{
    u32 i;

    for (i = 0; i < a->file_count; i++) {
        if (strcmp(a->files[i].name, name) == 0) {
            *size = a->files[i].size;
            return a->files[i].data;
        }
    }
    return NULL;
}

static int file_ok(BwSdatMKind kind, const u8 *data, u32 size)
{
    return size >= 16 && size <= FILE_MAX && memcmp(data, kind_magic(kind), 4) == 0;
}

/* The length of the wave at `w`, which its head gives (the samples up to the
 * loop and the loop, in words), or 0 when it does not lie in `room` bytes. */
static u32 wave_length(const u8 *w, u32 room)
{
    u32 start, loop;

    if (room < WAVE_HEAD || w[0] > 2) {
        return 0;
    }
    start = (u32)w[6] | (u32)w[7] << 8;
    loop = rd32(w + 8);
    room = (room - WAVE_HEAD) / 4;
    return start <= room && loop <= room - start ? WAVE_HEAD + (start + loop) * 4 : 0;
}

/* Wave `i` of the archive `d`: its bytes, and its length in *len. */
static const u8 *swar_wave(const u8 *d, u32 size, u32 i, u32 *len)
{
    u32 at = rd32(d + SWAR_TABLE + i * 4);

    if (at < SWAR_TABLE || at >= size || (*len = wave_length(d + at, size - at)) == 0) {
        return NULL;
    }
    return d + at;
}

/* The count of waves of an archive, or -1 when its table is not in it. */
static long swar_count(const u8 *d, u32 size)
{
    u32 n;

    if (size < SWAR_TABLE || memcmp(d, "SWAR", 4) != 0) {
        return -1;
    }
    n = rd32(d + SWAR_COUNT);
    return n <= (size - SWAR_TABLE) / 4 ? (long)n : -1;
}

/* Wave `i` of a replaced archive: a mod's in its place, or its own. */
static const u8 *repl_wave(const Repl *r, u32 i, u32 *len)
{
    u32 k;

    for (k = 0; k < r->nwaves; k++) {
        if (r->waves[k].index == i) {
            *len = r->waves[k].size;
            return r->waves[k].data;
        }
    }
    return swar_wave(r->data, r->size, i, len);
}

/* The size of the archive with `size` bytes for its wave `index`, or 0 when
 * a wave of it is not whole. */
static u32 size_with(const Repl *r, u32 index, u32 size)
{
    const u32 count = rd32(r->data + SWAR_COUNT);
    u32 total = SWAR_TABLE + count * 4, i, len;

    for (i = 0; i < count; i++) {
        len = size;
        if (i != index && repl_wave(r, i, &len) == NULL) {
            return 0;
        }
        if (len > FILE_MAX || total > FILE_MAX) {
            return FILE_MAX + 1u;
        }
        total += len;
    }
    return total;
}

/* Whether a wave has the two values the game divides by for a cry. */
static int has_rate(const u8 *w)
{
    return (w[2] | w[3]) != 0 && (w[4] | w[5]) != 0;
}

/* The archive built again with its new waves.  0, or -1 without memory. */
static int put_waves(Repl *r)
{
    const u32 count = rd32(r->data + SWAR_COUNT);
    Buf b;
    u32 i;

    memset(&b, 0, sizeof(b));
    buf_put(&b, r->data, SWAR_TABLE);
    buf_zero(&b, count * 4);
    for (i = 0; i < count; i++) {
        u32 len = 0;
        const u8 *w = repl_wave(r, i, &len);    /* (whole: size_with looked) */

        buf_set32(&b, SWAR_TABLE + i * 4, b.len);
        buf_put(&b, w, len);
    }
    buf_set32(&b, 0x08, b.len);             /* the file's size */
    buf_set32(&b, 0x14, b.len - 0x10);      /* the DATA block's */
    if (b.failed) {
        free(b.p);
        return -1;
    }
    r->own = b.p;
    r->data = b.p;
    r->size = b.len;
    return 0;
}

static const char *mod_of(const BwSdatAdd *a)
{
    return a->mod_name != NULL ? a->mod_name : "";
}

/* The entry (kind, id) in the list, added to it when it is not there. */
static Repl *repl_get(Repl **reps, u32 *n, BwSdatMKind kind, u32 id)
{
    Repl *grown;
    u32 i;

    for (i = 0; i < *n; i++) {
        if ((*reps)[i].kind == kind && (*reps)[i].id == id) {
            return &(*reps)[i];
        }
    }
    grown = (Repl *)realloc(*reps, (*n + 1) * sizeof(Repl));
    if (grown == NULL) {
        return NULL;
    }
    *reps = grown;
    memset(&grown[*n], 0, sizeof(Repl));
    grown[*n].kind = kind;
    grown[*n].id = id;
    return &grown[(*n)++];
}

static void free_replaced(Repl *reps, u32 n)
{
    u32 i;

    for (i = 0; i < n; i++) {
        free(reps[i].own);
        free(reps[i].waves);
    }
    free(reps);
}

static const char k_cry_large[] = "the game's cries hold 23600 bytes at most";
static const char k_cry_rate[] = "a cry needs a whole wave with a rate";

/* One replace line.  0 when it is taken or left out, -1 without memory. */
static int take_line(const Image *im, const BwSdatAdd *adds, u32 mod, const BwSdatEntry *e, Repl **reps, u32 *n)
{
    const BwSdatAdd *a = &adds[mod];
    const char *why = NULL;
    const u8 *data, *rec = NULL;
    char what[BW_SDATM_REF_MAX + 40];
    u32 size = 0, id = 0, k, len;
    int cry;
    Repl *r;

    if (e->one_wave) {
        snprintf(what, sizeof(what), "wave %s:%u", e->refs[0], (unsigned)e->wave_index);
    } else {
        snprintf(what, sizeof(what), "%s %s", kind_word(e->kind), e->refs[0]);
    }
    data = file_of(a, e->file, &size);
    if (strchr(e->refs[0], ':') != NULL) {
        why = "only the game's own entries can be replaced";
    } else if (resolve_ref(im, NULL, 0, e->kind, 0, e->refs[0], im->count[e->kind], &id) != 0
               || (rec = base_record(im, (u32)e->kind, id, rec_size(e->kind))) == NULL) {
        why = "the game has no such entry";
    } else if (data == NULL) {
        why = "its file cannot be read";
    } else if (e->one_wave) {
        if (size < SWAV_WAVE || memcmp(data, "SWAV", 4) != 0
            || (size = wave_length(data + SWAV_WAVE, size - SWAV_WAVE)) == 0) {
            why = "its file is not a whole SWAV";
        }
    } else if (!file_ok(e->kind, data, size)) {
        why = "its file is not of that kind (or too big)";
    }
    cry = e->kind == BW_SDATM_WAVARC && id >= 1 && id <= BW_SDATM_CRY_LAST;
    if (why == NULL && cry && !e->one_wave) {
        const u8 *w = swar_count(data, size) > 0 ? swar_wave(data, size, 0, &len) : NULL;

        if (size > BW_SDATM_CRY_BYTES) {
            why = k_cry_large;
        } else if (w == NULL || !has_rate(w)) {
            why = k_cry_rate;
        }
    }
    if (why == NULL && (r = repl_get(reps, n, e->kind, id)) == NULL) {
        return -1;
    }
    if (why == NULL && !e->one_wave) {
        if (r->data != NULL) {
            fprintf(stderr, "sdat merge: mod `%s`: replace %s takes the place of mod `%s`'s\n", mod_of(a), what,
                    mod_of(&adds[r->mod]));
        }
        r->data = data;
        r->size = size;
        r->mod = mod;
        return 0;
    }
    if (why == NULL && r->data == NULL) {       /* the game's archive, as it is */
        const u32 fid = rd32(rec) & 0xFFFFFFu;
        const u32 at = fid < im->fat_count ? rd32(im->d + im->fat_off + 12 + fid * 16) : 0;

        r->size = base_file_size(im, fid);
        r->data = at <= im->size && r->size <= im->size - at ? im->d + at : NULL;
        r->size = r->data != NULL ? r->size : 0;
    }
    if (why == NULL && (long)e->wave_index >= swar_count(r->data, r->size)) {
        why = "the wave archive has no such wave";
    }
    if (why == NULL) {
        len = size_with(r, e->wave_index, size);
        if (len == 0) {
            why = "a wave of the archive is not whole";
        } else if (len > FILE_MAX) {
            why = "the wave archive is too big with it";
        } else if (cry && len > BW_SDATM_CRY_BYTES) {
            why = k_cry_large;
        } else if (cry && e->wave_index == 0 && !has_rate(data + SWAV_WAVE)) {
            why = k_cry_rate;
        }
    }
    if (why == NULL) {
        const Wave w = { e->wave_index, mod, data + SWAV_WAVE, size };
        Wave *grown;

        for (k = 0; k < r->nwaves; k++) {
            if (r->waves[k].index == w.index) {
                fprintf(stderr, "sdat merge: mod `%s`: replace %s takes the place of mod `%s`'s\n", mod_of(a), what,
                        mod_of(&adds[r->waves[k].mod]));
                r->waves[k] = w;
                return 0;
            }
        }
        grown = (Wave *)realloc(r->waves, (r->nwaves + 1) * sizeof(Wave));
        if (grown == NULL) {
            return -1;
        }
        r->waves = grown;
        r->waves[r->nwaves++] = w;
        return 0;
    }
    fprintf(stderr, "sdat merge: mod `%s`: sdat.txt line %d: replace %s = %s: %s, the line is left out\n", mod_of(a),
            e->line, what, e->file, why);
    return 0;
}

/* The mods' replace lines: whole files first, then single waves, each in
 * load order.  0, or -1 without memory. */
static int take_replaced(const Image *im, const BwSdatAdd *adds, u32 count, Repl **reps, u32 *n)
{
    u32 m, i, kept = 0;
    int waves;

    for (waves = 0; waves < 2; waves++) {
        for (m = 0; m < count; m++) {
            for (i = 0; i < adds[m].decl->count; i++) {
                const BwSdatEntry *e = &adds[m].decl->entries[i];

                if (e->replace && e->one_wave == waves && take_line(im, adds, m, e, reps, n) != 0) {
                    return -1;
                }
            }
        }
    }
    for (i = 0; i < *n; i++) {
        Repl *r = &(*reps)[i];
        if (r->nwaves != 0 && put_waves(r) != 0) {
            return -1;
        }
    }
    /* an entry whose lines were all left out stays the game's */
    for (i = 0; i < *n; i++) {
        Repl *r = &(*reps)[i];

        if (r->own == NULL && (r->data == NULL || (r->data >= im->d && r->data < im->d + im->size))) {
            free(r->waves);
        } else {
            (*reps)[kept++] = *r;
        }
    }
    *n = kept;
    return 0;
}

int bw_vfs_sdat_merge(const u8 *base, u32 base_size, const BwSdatAdd *adds,
                      u32 count, u8 **out, u32 *out_size)
{
    static const BwSdatMKind order[3] = { BW_SDATM_WAVARC, BW_SDATM_BANK, BW_SDATM_SEQ };
    Image im;
    Item *items = NULL;
    Repl *reps = NULL;
    Sounds snd;
    Buf b;
    u32 nitems = 0, nreps = 0, n = 0, m, k, o, i, j;
    u32 next_id[KINDS], added[KINDS], replaced[KINDS], next_file;
    u32 info_new, fat_new, symb_new;
    const char *why;
    const char *msg = NULL;
    u32 raise[PLAYERS_MAX], bgm[PLAYERS_MAX], heap_extra = 0;
    int raised = 0;
    char *keys = NULL;     /* each mod's key, BW_SDATM_NAME_MAX bytes a mod */

    *out = NULL;
    *out_size = 0;
    g_heap_extra = 0;
    memset(raise, 0, sizeof(raise));
    memset(bgm, 0, sizeof(bgm));
    memset(&b, 0, sizeof(b));
    if ((why = img_parse(&im, base, base_size)) != NULL) {
        fprintf(stderr, "sdat merge: base archive: %s\n", why);
        return -1;
    }
    for (m = 0; m < count; m++) {
        for (i = 0; i < adds[m].decl->count; i++) {
            nitems += adds[m].decl->entries[i].replace ? 0u : 1u;
        }
    }
    keys = (char *)calloc(count + 1, BW_SDATM_NAME_MAX);
    if (keys == NULL) {
        fprintf(stderr, "sdat merge: out of memory\n");
        return -1;
    }
    if (nitems > 0) {
        items = (Item *)calloc(nitems, sizeof(Item));
        if (items == NULL) {
            fprintf(stderr, "sdat merge: out of memory\n");
            free(keys);
            return -1;
        }
    }
    for (k = 0; k < KINDS; k++) {
        next_id[k] = im.count[k];
        added[k] = 0;
        replaced[k] = 0;
    }
    next_file = im.fat_count;

    /* Assign ids, file ids and bytes: per mod, wave archives, banks, then
     * sequences, each in declaration order. */
    for (m = 0; m < count; m++) {
        const BwSdatAdd *a = &adds[m];
        char *key = keys + (size_t)m * BW_SDATM_NAME_MAX;
        char first[BW_SDATM_NAME_MAX];
        u32 dup = 1;

        bw_sdat_mod_key(a->mod_name, first, sizeof(first));
        memcpy(key, first, sizeof(first));
        /* two mods with one key (`Fairy Type` and `Fairy_Type`): the later
         * one's is made unique in load order, `Fairy_Type_2` */
        for (j = 0; j < m; j++) {
            if (strcmp(keys + (size_t)j * BW_SDATM_NAME_MAX, key) == 0) {
                snprintf(key, BW_SDATM_NAME_MAX, "%.56s_%u", first, (unsigned)++dup);
                fprintf(stderr, "sdat merge: mod `%s`: its sounds are named %s:<name> (another mod has the key)\n",
                        a->mod_name != NULL ? a->mod_name : "", key);
                j = (u32)-1;    /* (check the new key against every earlier one) */
            }
        }
        for (o = 0; o < 3; o++) {
            for (i = 0; i < a->decl->count; i++) {
                const BwSdatEntry *e = &a->decl->entries[i];
                Item *it;

                if (e->replace || e->kind != order[o]) {
                    continue;
                }
                it = &items[n++];
                it->mod = m;
                it->e = e;
                it->id = next_id[e->kind]++;
                it->file_id = next_file++;
                added[e->kind]++;
                snprintf(it->qname, sizeof(it->qname), "%s:%s", key, e->name);
                it->data = file_of(a, e->file, &it->size);
                if (it->data == NULL) {
                    fprintf(stderr, "sdat merge: %s: file %s not supplied\n",
                            it->qname, e->file);
                    goto fail;
                }
                if (!file_ok(e->kind, it->data, it->size)) {
                    fprintf(stderr, "sdat merge: %s: %s is not a %s file (or too big)\n",
                            it->qname, e->file, kind_word(e->kind));
                    goto fail;
                }
            }
        }
    }
    if (next_id[BW_SDATM_BANK] > 0xFFFFu || next_id[BW_SDATM_WAVARC] >= 0xFFFFu
        || next_id[BW_SDATM_SEQ] > 0xFFFFFFu) {
        fprintf(stderr, "sdat merge: too many entries for the 16-bit record fields\n");
        goto fail;
    }

    /* Resolve references. */
    for (i = 0; i < nitems; i++) {
        Item *it = &items[i];
        const BwSdatEntry *e = it->e;
        BwSdatMKind rk;

        if (e->kind == BW_SDATM_WAVARC) {
            continue;
        }
        rk = e->kind == BW_SDATM_BANK ? BW_SDATM_WAVARC : BW_SDATM_BANK;
        for (j = 0; j < e->nrefs; j++) {
            if (resolve_ref(&im, items, nitems, rk, it->mod, e->refs[j],
                            next_id[rk], &it->ref_id[j]) != 0) {
                fprintf(stderr, "sdat merge: %s: cannot resolve %s `%s`\n",
                        it->qname, kind_word(rk), e->refs[j]);
                goto fail;
            }
        }
    }

    /* The original entries with a mod's file in their place. */
    if (take_replaced(&im, adds, count, &reps, &nreps) != 0) {
        msg = "out of memory";
        goto fail;
    }
    for (i = 0; i < nreps; i++) {
        reps[i].file_id = next_file++;
        replaced[reps[i].kind]++;
    }
    snd.im = &im;
    snd.items = items;
    snd.nitems = nitems;
    snd.reps = reps;
    snd.nreps = nreps;

    /* The players' heaps (see bw_sdat_sound_heap_extra). */
    for (i = 0; i < nitems; i++) {
        const Item *it = &items[i];
        const u8 *rec;
        u32 p = it->e->player, need;

        if (it->e->kind != BW_SDATM_SEQ || p >= PLAYERS_MAX
            || (rec = base_record(&im, PLAYER_KIND, p, PLAYER_REC)) == NULL) {
            continue;
        }
        need = seq_need(&snd, it->size, it->ref_id[0], 1);
        if (rd32(rec + 4) == 0) {
            bgm[p] = need > bgm[p] ? need : bgm[p];
        } else if (need > rd32(rec + 4) && need > raise[p]) {
            raise[p] = need;
            raised = 1;
        }
    }
    for (k = 0; k < PLAYERS_MAX; k++) {
        if (bgm[k] != 0) {
            u32 game = base_player_need(&im, k);
            heap_extra += bgm[k] > game ? bgm[k] - game : 0;
        }
    }

    heap_extra += replaced_need(&snd, reps, raise);
    for (k = 0; k < PLAYERS_MAX; k++) {
        raised |= raise[k] != 0;
    }

    /* Emit.  Start with every original byte. */
    buf_put(&b, base, base_size);
    if (nitems == 0 && nreps == 0) {
        goto done;
    }

    /* 1. New file data. */
    for (i = 0; i < nitems; i++) {
        buf_align(&b, ALIGN_FILE);
        items[i].file_off = b.len;
        buf_put(&b, items[i].data, items[i].size);
    }
    for (i = 0; i < nreps; i++) {
        buf_align(&b, ALIGN_FILE);
        reps[i].file_off = b.len;
        buf_put(&b, reps[i].data, reps[i].size);
    }

    /* 2. INFO: the old block, then new tables and records. */
    buf_align(&b, ALIGN_FILE);
    info_new = b.len;
    buf_put(&b, base + im.info_off, im.info_size);
    for (o = 0; o < 3; o++) {
        BwSdatMKind kind = order[o];
        u32 tab_rel, slot0;

        if (added[kind] == 0 && replaced[kind] == 0) {
            continue;
        }
        buf_align(&b, 4);
        tab_rel = b.len - info_new;
        buf_put32(&b, im.count[kind] + added[kind]);
        for (i = 0; i < im.count[kind]; i++) {
            buf_put32(&b, rd32(base + im.info_off + im.tab[kind] + 4 + i * 4));
        }
        slot0 = b.len;
        buf_zero(&b, added[kind] * 4);
        buf_set32(&b, info_new + 8 + (u32)kind * 4, tab_rel);
        for (i = 0; i < nitems; i++) {
            const Item *it = &items[i];
            u8 rec[12];
            u32 r;

            if (it->e->kind != kind) {
                continue;
            }
            memset(rec, 0, sizeof(rec));
            wr32(rec, it->file_id);
            if (kind == BW_SDATM_SEQ) {
                rec[4] = (u8)it->ref_id[0];
                rec[5] = (u8)(it->ref_id[0] >> 8);
                rec[6] = (u8)it->e->volume;
                rec[7] = (u8)it->e->cpr;
                rec[8] = (u8)it->e->ppr;
                rec[9] = (u8)it->e->player;
            } else if (kind == BW_SDATM_BANK) {
                for (r = 0; r < 4; r++) {
                    u32 v = r < it->e->nrefs ? it->ref_id[r] : 0xFFFFu;
                    rec[4 + r * 2] = (u8)v;
                    rec[5 + r * 2] = (u8)(v >> 8);
                }
            }
            buf_align(&b, 4);
            buf_set32(&b, slot0 + (it->id - im.count[kind]) * 4, b.len - info_new);
            buf_put(&b, rec, rec_size(kind));
        }
        /* a replaced entry: its record again with the new file */
        for (i = 0; i < nreps; i++) {
            const Repl *r = &reps[i];
            u8 rec[12];

            if (r->kind != kind) {
                continue;
            }
            memcpy(rec, base_record(&im, (u32)kind, r->id, rec_size(kind)), rec_size(kind));
            /* (a wave archive's file id has 24 bits, its flags the other 8) */
            wr32(rec, kind == BW_SDATM_WAVARC ? (rd32(rec) & 0xFF000000u) | r->file_id : r->file_id);
            buf_align(&b, 4);
            buf_set32(&b, info_new + tab_rel + 4 + r->id * 4, b.len - info_new);
            buf_put(&b, rec, rec_size(kind));
        }
    }
    if (raised) {
        /* A copy of the PLAYER table, each raised player on a new record. */
        u32 tab_rel, slot0;

        buf_align(&b, 4);
        tab_rel = b.len - info_new;
        buf_put32(&b, im.count[PLAYER_KIND]);
        slot0 = b.len;
        for (i = 0; i < im.count[PLAYER_KIND]; i++) {
            buf_put32(&b, rd32(base + im.info_off + im.tab[PLAYER_KIND] + 4 + i * 4));
        }
        buf_set32(&b, info_new + 8 + PLAYER_KIND * 4, tab_rel);
        for (k = 0; k < PLAYERS_MAX; k++) {
            const u8 *old;
            u8 rec[PLAYER_REC];

            if (raise[k] == 0) {
                continue;
            }
            old = base_record(&im, PLAYER_KIND, k, PLAYER_REC);
            memcpy(rec, old, PLAYER_REC);
            wr32(rec + 4, raise[k]);
            heap_extra += (raise[k] - rd32(old + 4) + PLAYER_HEAP_HEAD) * (old[0] != 0 ? old[0] : 1u);
            buf_set32(&b, slot0 + k * 4, b.len - info_new);
            buf_put(&b, rec, PLAYER_REC);
        }
    }
    buf_align(&b, 4);
    buf_set32(&b, info_new + 4, b.len - info_new);

    /* 3. FAT: every old entry, then the new ones. */
    buf_align(&b, ALIGN_FILE);
    fat_new = b.len;
    buf_put(&b, "FAT ", 4);
    buf_put32(&b, 12 + (im.fat_count + nitems + nreps) * 16);
    buf_put32(&b, im.fat_count + nitems + nreps);
    buf_put(&b, base + im.fat_off + 12, im.fat_count * 16);
    for (i = 0; i < nitems; i++) {
        buf_put32(&b, items[i].file_off);
        buf_put32(&b, items[i].size);
        buf_put32(&b, 0);
        buf_put32(&b, 0);
    }
    for (i = 0; i < nreps; i++) {
        buf_put32(&b, reps[i].file_off);
        buf_put32(&b, reps[i].size);
        buf_put32(&b, 0);
        buf_put32(&b, 0);
    }

    /* 4. SYMB: the old block (or an empty one), then new name tables. */
    buf_align(&b, ALIGN_FILE);
    symb_new = b.len;
    if (im.has_symb) {
        buf_put(&b, base + im.symb_off, im.symb_size);
    } else {
        buf_put(&b, "SYMB", 4);
        buf_zero(&b, 0x24);
    }
    for (o = 0; o < 3; o++) {
        BwSdatMKind kind = order[o];
        u32 tab_rel, slot0;

        if (added[kind] == 0) {
            continue;
        }
        buf_align(&b, 4);
        tab_rel = b.len - symb_new;
        buf_put32(&b, im.count[kind] + added[kind]);
        for (i = 0; i < im.count[kind]; i++) {
            buf_put32(&b, im.stab[kind] != 0
                              ? rd32(base + im.symb_off + im.stab[kind] + 4 + i * 4)
                              : 0);
        }
        slot0 = b.len;
        buf_zero(&b, added[kind] * 4);
        buf_set32(&b, symb_new + 8 + (u32)kind * 4, tab_rel);
        for (i = 0; i < nitems; i++) {
            const Item *it = &items[i];

            if (it->e->kind != kind) {
                continue;
            }
            buf_set32(&b, slot0 + (it->id - im.count[kind]) * 4, b.len - symb_new);
            buf_put(&b, it->qname, (u32)strlen(it->qname) + 1);
        }
    }
    buf_align(&b, 4);
    buf_set32(&b, symb_new + 4, b.len - symb_new);

    /* 5. The header. */
    buf_set32(&b, 0x08, b.len);
    buf_set32(&b, 0x10, symb_new);
    buf_set32(&b, 0x18, info_new);
    buf_set32(&b, 0x1C, rd32(b.p + info_new + 4));
    buf_set32(&b, 0x20, fat_new);
    buf_set32(&b, 0x24, rd32(b.p + fat_new + 4));
    buf_set32(&b, 0x14, rd32(b.p + symb_new + 4));

    /* The sound heap holds INFO and FAT (NNS_SndArcInit): their growth. */
    heap_extra += FILE_COST(rd32(b.p + info_new + 4) - im.info_size)
                + FILE_COST(rd32(b.p + fat_new + 4) - im.fat_size);

done:
    if (b.failed) {
        msg = "out of memory or image over the size limit";
        goto fail;
    }
    g_heap_extra = heap_extra;
    free_replaced(reps, nreps);
    free(items);
    free(keys);
    *out = b.p;
    *out_size = b.len;
    return 0;

fail:
    if (msg != NULL) {
        fprintf(stderr, "sdat merge: %s\n", msg);
    }
    free_replaced(reps, nreps);
    free(items);
    free(keys);
    free(b.p);
    return -1;
}
