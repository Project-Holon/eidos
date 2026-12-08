/*
 * sdk/langmap.c -- playing another cartridge than English Black
 * (sdk/langmap.h).
 *
 * A row of a map says that English Black's bytes [eng_start, eng_end) of a
 * region (the ARM9's main RAM, or one overlay) are at tgt_start in the other
 * cartridge.  Laying an image out copies each row's bytes from the
 * cartridge's place to English Black's; what no row covers stays zero.
 * The pointer words in the data still hold the cartridge's addresses: the
 * relocation (sdk/armdata.c) asks bw_lang_same_address whether a word is
 * the English address it expects, in the cartridge's layout.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "langmap.h"
#include "dsmem.h"
#include "overlay.h"
#include "port.h"

typedef struct BwLangRow {
    int region;         /* -1 the ARM9's main RAM, else the overlay id */
    u32 eng_start, eng_end, tgt_start;
    int owner;          /* the region whose run it is (a reference row:
                           another region's object this one points at);
                           -2 owned by none */
} BwLangRow;

/* One pointer word of a region no run covers: its English value and the
 * cartridge's (aletheia layout/langmap/word_pairs.tsv). */
typedef struct BwLangPair {
    int region;
    u32 eng, tgt;
} BwLangPair;

/* A data object that is longer on the cartridge than in English and holds
 * plain data, no pointer (aletheia layout/langmap/size_changed.tsv and
 * layout/data_objects.json: an easy chat word list in the cartridge's
 * language).  Its rows stop at the English length, so the English place
 * holds only its first part: a word that points into it is taken to the
 * cartridge's own bytes instead (translate_words). */
typedef struct BwLangGrown {
    int region;
    u32 eng, eng_size, tgt, tgt_size;
} BwLangGrown;

typedef struct BwLangMap {
    const char *gamecode;
    const char *target;
    const BwLangRow *rows;
    u32 count;
    const BwLangPair *pairs;
    u32 npairs;
    const BwLangGrown *grown;
    u32 ngrown;
} BwLangMap;

#include "langmap_table.h"

/* Whether row `r` is its region's own: an overlay's rows also list the
 * ARM9 and other overlays it refers to, which are not its bytes. */
static int own_row(const BwLangRow *r)
{
    const BwOverlayDesc *d;

    if (r->owner >= -1 && r->owner != r->region) {
        return 0;               /* another region's run (ref_to_english) */
    }
    if (r->region < 0) {
        return 1;
    }
    d = bw_overlay_desc((u32)r->region);
    return d != NULL && r->eng_start >= d->ram_address
        && r->eng_end <= d->ram_address + d->ram_size + d->bss_size;
}

/* The map's rows as the layout uses them.  A run of an overlay's can reach
 * past the overlay, over the window it shares with others (ov094's starts
 * in ov093's place): its part inside the overlay is still the overlay's,
 * so the row is cut to the overlay's English extent, not dropped.  Made at
 * the first use after the overlay table is read. */
static BwLangRow *g_rows;
static u32 g_nrows;
static int g_rows_ovl;          /* made with the overlay table */

/* The game's language ids (src/game/version.h). */
#define LANG_ENGLISH 2
#define LANG_FRENCH  3
#define LANG_ITALIAN 4
#define LANG_GERMAN  5
#define LANG_SPANISH 7

/* The game reads its language here (src/game/version.h, PM_LANGUAGE_RUNTIME). */
int g_pm_language = LANG_ENGLISH;
/* ... and its version (VERSION_BLACK 1, VERSION_WHITE 2), the same way. */
int g_pm_version = 1;

static const BwLangMap *g_map;
static int g_read;              /* bw_lang_init has run */

/* The cartridge's own images, as they were read: the ARM9's and each
 * overlay's (bw_lang_target_ptr). */
static u8 *g_tgt_arm9;
static u32 g_tgt_arm9_size;
#define OVL_KEEP 512
static u8 g_whole_known[OVL_KEEP], g_whole_ok[OVL_KEEP];
static u32 g_whole_eng[OVL_KEEP], g_whole_tgt[OVL_KEEP], g_whole_size[OVL_KEEP];
static u8 *g_tgt_ovl[OVL_KEEP];
static u32 g_tgt_ovl_base[OVL_KEEP], g_tgt_ovl_size[OVL_KEEP];
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
static u8 g_whole_listed;
#endif
static u32 g_npending;          /* (the words that wait for an overlay, below) */

static u8 *keep_copy(const u8 *src, u32 size)
{
    u8 *p = (u8 *)malloc(size ? size : 1);

    if (p != NULL) {
        memcpy(p, src, size);
    }
    return p;
}
static char g_code[5] = "IRBO";

#define ARM9_BASE 0x02004000u   /* arm9_dec.bin's first byte (BW_ARM9_LOAD_ADDRESS) */

/* <extract>/<rel>: the data root's parent, as sdk/narc.c finds arm9_dec.bin. */
static int extract_path(char *out, size_t cap, const char *rel)
{
    const char *root = bw_data_root();
    size_t n = root != NULL ? strlen(root) : 0;

    if (n + strlen(rel) + 2 > cap) {
        return -1;
    }
    memcpy(out, root != NULL ? root : "", n + 1);
    while (n > 0 && (out[n - 1] == '/' || out[n - 1] == '\\')) {
        n--;
    }
    while (n > 0 && out[n - 1] != '/' && out[n - 1] != '\\') {
        n--;
    }
    strcpy(out + n, rel);
    return 0;
}

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
static u8 g_y9[512u * 32u];
static u32 g_y9_size;
#endif

static int read_at(const char *rel, u32 off, void *dst, u32 size)
{
    char path[1100];
    FILE *fp;
    int ok;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    /* (the overlays' table, asked for an entry at a time: kept) */
    if (strcmp(rel, "y9.bin") == 0 && off + size <= sizeof g_y9) {
        if (g_y9_size == 0 && extract_path(path, sizeof(path), rel) == 0 && (fp = fopen(path, "rb")) != NULL) {
            g_y9_size = (u32)fread(g_y9, 1, sizeof g_y9, fp);
            fclose(fp);
        }
        if (off + size <= g_y9_size) {
            memcpy(dst, g_y9 + off, size);
            return 0;
        }
        return -1;
    }
#endif
    if (extract_path(path, sizeof(path), rel) != 0 || (fp = fopen(path, "rb")) == NULL) {
        return -1;
    }
    ok = fseek(fp, (long)off, SEEK_SET) == 0 && fread(dst, 1, size, fp) == size;
    fclose(fp);
    return ok ? 0 : -1;
}

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
#define LANG_INDEX 1
#else
#define LANG_INDEX 0
#endif

#if LANG_INDEX
/*
 * The rows that can hold an address, by the kilobyte it is in: every word of
 * an overlay that looks like an address went through all the map's rows
 * several times, which held the Vita up for seconds as a saved game loaded.
 * A list keeps the rows' order, so the first that answers is the same one.
 * `end` too: the address one past a row's last (bw_lang_same_address).
 */
#define IX_BASE  0x02000000u
#define IX_PAGES 4096u                  /* (to 0x02400000) */
typedef struct Index {
    u32 at[IX_PAGES + 1u];
    u32 *list;
    u32 all;                            /* how many rows there are */
    u8 ok;
} Index;
static Index g_ix_rt, g_ix_re, g_ix_mt, g_ix_me, g_ix_pt, g_ix_pe;  /* g_rows, the map's rows, its pairs: by the
                                                                     * cartridge's address, by the English */
static u8 *g_own;                       /* own_row, for each of g_rows */

static void index_span(int kind, u32 i, u32 *lo, u32 *hi)
{
    if (kind >= 4) {
        *lo = *hi = kind == 4 ? g_map->pairs[i].tgt : g_map->pairs[i].eng;
    } else {
        const BwLangRow *r = kind < 2 ? &g_rows[i] : &g_map->rows[i];

        *lo = (kind & 1) == 0 ? r->tgt_start : r->eng_start;
        *hi = *lo + (r->eng_end - r->eng_start);
    }
}

static void index_one(Index *x, int kind, u32 n)
{
    u32 i, p, pass, total = 0;

    free(x->list);
    x->list = NULL;
    x->all = n;
    x->ok = 0;
    for (pass = 0; pass < 2u; pass++) {
        if (pass == 0) {
            memset(x->at, 0, sizeof x->at);
        }
        for (i = 0; i < n; i++) {
            u32 lo, hi;

            index_span(kind, i, &lo, &hi);
            if (hi < lo || hi < IX_BASE || lo >= IX_BASE + IX_PAGES * 1024u) {
                continue;
            }
            lo = lo < IX_BASE ? 0u : (lo - IX_BASE) >> 10;
            hi = (hi - IX_BASE) >> 10;
            for (p = lo; p <= hi && p < IX_PAGES; p++) {
                if (pass == 0) {
                    x->at[p]++;
                } else {
                    x->list[x->at[p]++] = i;
                }
            }
        }
        if (pass == 0) {
            for (p = 0; p < IX_PAGES; p++) {
                const u32 k = x->at[p];

                x->at[p] = total;
                total += k;
            }
            x->at[IX_PAGES] = total;
            x->list = (u32 *)malloc((total ? total : 1u) * sizeof(u32));
            if (x->list == NULL) {
                return;
            }
        } else {
            /* (each start is now the next one's) */
            memmove(&x->at[1], &x->at[0], IX_PAGES * sizeof(u32));
            x->at[0] = 0;
        }
    }
    x->ok = 1;
}

static void index_make(void)
{
    u32 i;

    index_one(&g_ix_rt, 0, g_nrows);
    index_one(&g_ix_re, 1, g_nrows);
    index_one(&g_ix_mt, 2, g_map->count);
    index_one(&g_ix_me, 3, g_map->count);
    index_one(&g_ix_pt, 4, g_map->npairs);
    index_one(&g_ix_pe, 5, g_map->npairs);
    free(g_own);
    g_own = (u8 *)malloc(g_nrows ? g_nrows : 1u);
    for (i = 0; g_own != NULL && i < g_nrows; i++) {
        g_own[i] = (u8)own_row(&g_rows[i]);
    }
}

/* The rows to look at for `addr`: how many, from *list (NULL: the first ones
 * of all). */
static u32 index_for(const Index *x, u32 all, u32 addr, const u32 **list)
{
    const u32 p = (addr - IX_BASE) >> 10;

    if (!x->ok || x->all != all || addr < IX_BASE || p >= IX_PAGES) {
        *list = NULL;
        return all;
    }
    *list = x->list + x->at[p];
    return x->at[p + 1u] - x->at[p];
}

/* for each row i of those that can hold addr */
#define EACH(x, all, addr) \
    const u32 *li_; u32 k_, n_ = index_for(&x, all, addr, &li_); \
    for (k_ = 0; k_ < n_ && (i = li_ != NULL ? li_[k_] : k_, 1); k_++)
#define OWN(i, r) (g_own != NULL ? g_own[i] : own_row(r))
#else
#define EACH(x, all, addr) for (i = 0; i < (all); i++)
#define OWN(i, r) own_row(r)
#endif

static void rows_ready(void)
{
    u32 i;
    int ovl = bw_overlay_desc(0) != NULL;

    if (g_rows != NULL && (g_rows_ovl || !ovl)) {
        return;
    }
    free(g_rows);
    g_nrows = 0;
    g_rows = (BwLangRow *)malloc((g_map->count ? g_map->count : 1) * sizeof(BwLangRow));
    if (g_rows == NULL) {
        return;
    }
    g_rows_ovl = ovl;
    for (i = 0; i < g_map->count; i++) {
        BwLangRow r = g_map->rows[i];

        if (r.region >= 0) {
            const BwOverlayDesc *d = bw_overlay_desc((u32)r.region);
            u32 lo, hi;

            if (d == NULL) {
                continue;
            }
            lo = d->ram_address;
            hi = d->ram_address + d->ram_size + d->bss_size;
            if (r.eng_end <= lo || r.eng_start >= hi) {
                continue;
            }
            if (r.eng_start < lo) {
                r.tgt_start += lo - r.eng_start;
                r.eng_start = lo;
            }
            if (r.eng_end > hi) {
                r.eng_end = hi;
            }
        }
        g_rows[g_nrows++] = r;
    }
#if LANG_INDEX
    index_make();
#endif
}

void bw_lang_init(void)
{
    char code[4];
    u32 i;

    g_read = 1;
    g_map = NULL;
    free(g_rows);
    g_rows = NULL;
    g_nrows = 0;
#if LANG_INDEX
    free(g_own);
    g_own = NULL;
    g_y9_size = 0;
    g_whole_listed = 0;
    g_ix_rt.ok = g_ix_re.ok = g_ix_mt.ok = g_ix_me.ok = g_ix_pt.ok = g_ix_pe.ok = 0;
#endif
    memset(g_whole_known, 0, sizeof(g_whole_known));
    memset(g_whole_ok, 0, sizeof(g_whole_ok));
    /* the images kept from a cartridge read before (the data root can
     * change while the program runs: the other version of the game) */
    free(g_tgt_arm9);
    g_tgt_arm9 = NULL;
    g_tgt_arm9_size = 0;
    for (i = 0; i < OVL_KEEP; i++) {
        free(g_tgt_ovl[i]);
        g_tgt_ovl[i] = NULL;
        g_tgt_ovl_base[i] = 0;
        g_tgt_ovl_size[i] = 0;
    }
    g_npending = 0;
    g_pm_language = LANG_ENGLISH;
    g_pm_version = 1;
    memcpy(g_code, "IRBO", 5);
    if (read_at("header.bin", 0x0C, code, 4) != 0) {
        return;
    }
    memcpy(g_code, code, 4);
    g_code[4] = '\0';
    g_pm_version = code[2] == 'A' ? 2 : 1;      /* IRA*: White */
    switch (code[3]) {
    case 'F': g_pm_language = LANG_FRENCH; break;
    case 'D': g_pm_language = LANG_GERMAN; break;
    case 'I': g_pm_language = LANG_ITALIAN; break;
    case 'S': g_pm_language = LANG_SPANISH; break;
    default:  g_pm_language = LANG_ENGLISH; break;
    }
    for (i = 0; i < sizeof(bw_langmaps) / sizeof(bw_langmaps[0]); i++) {
        if (memcmp(bw_langmaps[i].gamecode, code, 4) == 0) {
            g_map = &bw_langmaps[i];
        }
    }
    if (g_map != NULL) {
        fprintf(stderr, "eidos: cartridge %s: laid out as English Black (%s map, %lu rows)\n",
                g_code, g_map->target, (unsigned long)g_map->count);
    }
}

/* (read here when asked before the game's first archive: the mods' text at
 * boot, sdk/text_from.c) */
int bw_lang_language(void)
{
    if (!g_read) {
        bw_lang_init();
    }
    return g_pm_language;
}

const char *bw_lang_gamecode(void)
{
    return g_code;
}

int bw_lang_active(void)
{
    return g_map != NULL;
}

/* Lays one region out: every row of it copied from the cartridge's place
 * (`src`, its first byte at `src_base`) to English Black's (`dst`, at
 * `dst_base`). */
static void relayout(int region, u8 *dst, u32 dst_base, u32 dst_size, const u8 *src, u32 src_base,
                     u32 src_size)
{
    u32 i, pe = dst_base, pt = src_base;

    /* What lies between two rows (the padding, an object the map did not
     * pair) is taken as it is where the gap is as long in both images,
     * and so is what follows the last row: the same bytes in the same
     * order, only moved. */
    for (i = 0; i <= g_nrows; i++) {
        const BwLangRow *r = i < g_nrows ? &g_rows[i] : NULL;
        u32 ge, gt, n;

        if (r != NULL && (r->region != region || r->eng_start < dst_base
                          || r->tgt_start < src_base || !own_row(r))) {
            continue;
        }
        ge = r != NULL ? r->eng_start : dst_base + dst_size;
        gt = r != NULL ? r->tgt_start : src_base + src_size;
        if (ge > pe && gt > pt && (r == NULL || ge - pe == gt - pt)
            && pe - dst_base < dst_size && pt - src_base < src_size) {
            n = ge - pe < gt - pt ? ge - pe : gt - pt;
            if (n > dst_size - (pe - dst_base)) n = dst_size - (pe - dst_base);
            if (n > src_size - (pt - src_base)) n = src_size - (pt - src_base);
            memcpy(dst + (pe - dst_base), src + (pt - src_base), n);
        }
        if (r != NULL && r->eng_end > pe) {
            pe = r->eng_end;
            pt = r->tgt_start + (r->eng_end - r->eng_start);
        }
    }
    for (i = 0; i < g_nrows; i++) {
        const BwLangRow *r = &g_rows[i];
        u32 n, d, s;

        if (r->region != region || r->eng_start < dst_base || r->tgt_start < src_base
            || !own_row(r)) {
            continue;
        }
        n = r->eng_end - r->eng_start;
        d = r->eng_start - dst_base;
        s = r->tgt_start - src_base;
        if (d >= dst_size || s >= src_size) {
            continue;           /* past the image: .bss, or past the file */
        }
        if (n > dst_size - d) n = dst_size - d;
        if (n > src_size - s) n = src_size - s;
        memcpy(dst + d, src + s, n);
    }
}

/* The words of a laid-out image that hold one of the cartridge's own
 * addresses take the English address of the same byte: the data's
 * pointers, listed or not (an identity-mapped build relocates only the
 * words the metadata lists, and the rest are read as they are). */
static int to_english_in(u32 word, int region, u32 *out);

/* An overlay the map has no rows of, the same length in both cartridges:
 * one run from its English place to its place in the cartridge's own
 * table (y9.bin).  0 when it is not such an overlay. */

static int whole_overlay(int id, u32 *eng, u32 *tgt, u32 *size)
{
    if (id < 0 || id >= OVL_KEEP) {
        return 0;
    }
    if (!g_whole_known[id]) {
        const BwOverlayDesc *d = bw_overlay_desc((u32)id);
        u8 e[16];
        u32 i, rows = 0;

        g_whole_known[id] = 1;
        for (i = 0; i < g_nrows; i++) {
            if (g_rows[i].region == id && own_row(&g_rows[i])) {
                rows++;
            }
        }
        if (d != NULL && rows == 0 && read_at("y9.bin", (u32)id * 32u, e, sizeof(e)) == 0) {
            u32 tb = (u32)e[4] | (u32)e[5] << 8 | (u32)e[6] << 16 | (u32)e[7] << 24;
            u32 ts = (u32)e[8] | (u32)e[9] << 8 | (u32)e[10] << 16 | (u32)e[11] << 24;
            u32 tz = (u32)e[12] | (u32)e[13] << 8 | (u32)e[14] << 16 | (u32)e[15] << 24;

            if (ts == d->ram_size && tz == d->bss_size) {
                g_whole_ok[id] = 1;
                g_whole_eng[id] = d->ram_address;
                g_whole_tgt[id] = tb;
                g_whole_size[id] = ts + tz;
            }
        }
    }
    if (!g_whole_ok[id]) {
        return 0;
    }
    *eng = g_whole_eng[id];
    *tgt = g_whole_tgt[id];
    *size = g_whole_size[id];
    return 1;
}

#if LANG_INDEX
/* (the few overlays whole_overlay takes; g_whole_next: from each, the next) */
static u16 g_whole_next[OVL_KEEP + 1u];

static u32 whole_first(void)
{
    if (!g_whole_listed) {
        u32 i, e, t, z, next = OVL_KEEP;

        for (i = OVL_KEEP; i-- > 0;) {
            g_whole_next[i + 1u] = (u16)next;
            if (whole_overlay((int)i, &e, &t, &z)) {
                next = i;
            }
        }
        g_whole_next[0] = (u16)next;
        g_whole_listed = 1;
    }
    return g_whole_next[0];
}
#define WHOLE_FIRST whole_first()
#define WHOLE_NEXT(i) g_whole_next[(i) + 1u]
#else
#define WHOLE_FIRST 0
#define WHOLE_NEXT(i) ((i) + 1u)
#endif

/* An address in the overlays' windows, from another image (the ARM9's
 * table of a resident overlay's functions): the English address when every
 * overlay that holds it agrees on one. */
static int to_english_any_overlay(u32 word, u32 *out)
{
    u32 i, found = 0, e = 0, span = 0xFFFFFFFFu;

    /* overlays share windows: where two disagree, the shorter run is the
     * more exact (a long run spans objects the overlay merely refers to) */
    {
    EACH(g_ix_rt, g_nrows, word) {
        const BwLangRow *r = &g_rows[i];

        if (r->region >= 0 && word >= r->tgt_start
            && word - r->tgt_start < r->eng_end - r->eng_start
            && r->eng_end - r->eng_start < span && OWN(i, r)) {
            e = word - r->tgt_start + r->eng_start;
            span = r->eng_end - r->eng_start;
            found = 1;
        }
    }
    }
    if (found) {
        *out = e;
        return 1;
    }
    for (i = WHOLE_FIRST; i < OVL_KEEP; i = WHOLE_NEXT(i)) {
        u32 eb, tb, sz;

        if (whole_overlay((int)i, &eb, &tb, &sz) && word >= tb && word - tb < sz) {
            u32 x = word - tb + eb;

            if (found && x != e) {
                return 0;
            }
            e = x;
            found = 1;
        }
    }
    if (found) {
        *out = e;
    }
    return (int)found;
}

#include "langmap_bytes.h"

/* EIDOS_LANG_AUDIT=<English Black's extract> (tools/langmap_bytes.py): the
 * English image of the region translate_words is working on, so a word the
 * translation would change while English Black holds the very same bytes
 * there is reported (and left alone): data that only looks like an
 * address. */
static u8 *g_audit_eng;
static u32 g_audit_size;

static u8 *read_file(const char *path, u32 *size)
{
    FILE *fp = fopen(path, "rb");
    long n;
    u8 *b;

    if (fp == NULL) {
        return NULL;
    }
    fseek(fp, 0, SEEK_END);
    n = ftell(fp);
    rewind(fp);
    b = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
    if (b != NULL && fread(b, 1, (size_t)n, fp) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(fp);
    *size = b != NULL ? (u32)n : 0;
    return b;
}

static void audit_load(int region)
{
    const char *root = getenv("EIDOS_LANG_AUDIT");
    char path[1100];

    free(g_audit_eng);
    g_audit_eng = NULL;
    g_audit_size = 0;
    if (root == NULL) {
        return;
    }
    if (region < 0) {
        snprintf(path, sizeof path, "%s/arm9_dec.bin", root);
    } else {
        snprintf(path, sizeof path, "%s/overlays_dec/y9_%04d.bin", root, region);
    }
    g_audit_eng = read_file(path, &g_audit_size);
}

/* Whether the word at English address `addr` of `region` is one of the
 * cartridge's k_byte_words (sorted by code, region, address). */
static int byte_table(int region, u32 addr)
{
    u32 lo = 0, hi = sizeof(k_byte_words) / sizeof(k_byte_words[0]);

    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        int c = memcmp(k_byte_words[mid].code, g_code, 4);

        if (c == 0) {
            c = k_byte_words[mid].region < region ? -1 : k_byte_words[mid].region > region;
        }
        if (c == 0) {
            c = k_byte_words[mid].addr < addr ? -1 : k_byte_words[mid].addr > addr;
        }
        if (c == 0) {
            return 1;
        }
        if (c < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

/*
 * A word of region `region` that points out of it, by the region's own
 * reference rows: the runs of the objects it points at, each named by the
 * region that owns it.  Overlays that share a window can each own a run
 * over the same cartridge address (ov010's script table points into ov021,
 * where ov098 and ov133 sit too, shifted otherwise): the one that is loaded
 * with the region is the one meant, else the shortest run (a long run is an
 * overlay's whole place, a short one the object itself).
 */
static int ref_to_english(u32 word, int region, u32 *out)
{
    u32 i, best = 0, span = 0xFFFFFFFFu;
    int rank = -1;

    {
    EACH(g_ix_mt, g_map->count, word) {
        const BwLangRow *r = &g_map->rows[i];
        u32 len = r->eng_end - r->eng_start;
        int k;

        if (r->region != region || r->owner == region || r->owner < -1 || word < r->tgt_start
            || word - r->tgt_start >= len) {
            continue;
        }
        k = r->owner >= 0 && bw_overlay_is_loaded((u32)r->owner) ? 1 : 0;
        if (k > rank || (k == rank && len < span)) {
            rank = k;
            span = len;
            best = word - r->tgt_start + r->eng_start;
        }
    }
    }
    if (rank < 0) {
        return 0;
    }
    *out = best;
    return 1;
}

/* Whether the region's reference rows give `word` more than one English
 * place (overlays sharing a window): the load decides (pending below). */
static int ref_ambiguous(u32 word, int region)
{
    u32 i, e = 0, n = 0;

    {
    EACH(g_ix_mt, g_map->count, word) {
        const BwLangRow *r = &g_map->rows[i];
        u32 x;

        if (r->region != region || r->owner == region || r->owner < 0 || word < r->tgt_start
            || word - r->tgt_start >= r->eng_end - r->eng_start) {
            continue;
        }
        x = word - r->tgt_start + r->eng_start;
        if (n++ > 0 && x != e) {
            return 1;
        }
        e = x;
    }
    }
    return 0;
}

/* The words whose overlay the load decides: the region holding the word,
 * its English address, its cartridge value. */
typedef struct BwLangPending { int region; u32 addr, tgt; } BwLangPending;
static BwLangPending *g_pending;
static u32 g_npending, g_cap_pending;

static void pending_add(int region, u32 addr, u32 tgt)
{
    if (g_npending == g_cap_pending) {
        u32 cap = g_cap_pending ? g_cap_pending * 2u : 256u;
        BwLangPending *p = (BwLangPending *)realloc(g_pending, cap * sizeof(*p));

        if (p == NULL) {
            return;
        }
        g_pending = p;
        g_cap_pending = cap;
    }
    g_pending[g_npending].region = region;
    g_pending[g_npending].addr = addr;
    g_pending[g_npending].tgt = tgt;
    g_npending++;
}

static void pending_forget(int region)
{
    u32 i, n = 0;

    for (i = 0; i < g_npending; i++) {
        if (g_pending[i].region != region) {
            g_pending[n++] = g_pending[i];
        }
    }
    g_npending = n;
}

void bw_lang_overlay_loaded(u32 id)
{
    u32 i;

    if (g_map == NULL) {
        return;
    }
    for (i = 0; i < g_npending; i++) {
        const BwLangPending *q = &g_pending[i];
        u32 e;
        u8 *p;

        if ((q->region >= 0 && !bw_overlay_is_loaded((u32)q->region))
            || !ref_to_english(q->tgt, q->region, &e) || (p = (u8 *)bw_ds_ptr(q->addr)) == NULL) {
            continue;
        }
        p[0] = (u8)e;
        p[1] = (u8)(e >> 8);
        p[2] = (u8)(e >> 16);
        p[3] = (u8)(e >> 24);
    }
    (void)id;
}

/* A word no run covers, listed on its own (word_pairs.tsv). */
static int pair_to_english(u32 word, int region, u32 *out)
{
    u32 i;


    EACH(g_ix_pt, g_map->npairs, word) {
        if (g_map->pairs[i].region == region && g_map->pairs[i].tgt == word) {
            *out = g_map->pairs[i].eng;
            return 1;
        }
    }
    return 0;
}

/* The host address of the cartridge's own byte `word` when it lies in one of
 * its longer plain-data objects (BwLangGrown) of `region` or of the ARM9,
 * else NULL. */
static void *grown_target(u32 word, int region)
{
    u32 i;

    for (i = 0; i < g_map->ngrown; i++) {
        const BwLangGrown *g = &g_map->grown[i];

        if ((g->region == region || g->region == -1) && word >= g->tgt && word - g->tgt < g->tgt_size) {
            return bw_lang_target_ptr(word, g->region);
        }
    }
    return NULL;
}

static void translate_words(u8 *img, u32 size, int region, u32 base)
{
    u32 i;

    pending_forget(region);

    for (i = 0; i + 4 <= size; i += 4) {
        u32 v = (u32)img[i] | (u32)img[i + 1] << 8 | (u32)img[i + 2] << 16 | (u32)img[i + 3] << 24;
        u32 e;
        void *own;

        if (v < 0x02000000u || v >= 0x02400000u || (g_audit_eng == NULL && byte_table(region, base + i))) {
            continue;
        }
        if (sizeof(uintptr_t) == 4 && (own = grown_target(v, region)) != NULL) {
            /* into a longer word list: the cartridge's own copy of it, whole (the English place holds its
             * first part only).  The relocation keeps the word (sdk/armdata.c: no English object is that
             * address).  A build whose pointers are longer than the DS's word cannot hold the copy's
             * address in it, and keeps the English place. */
            uintptr_t p = (uintptr_t)own;

            img[i] = (u8)p;
            img[i + 1] = (u8)(p >> 8);
            img[i + 2] = (u8)(p >> 16);
            img[i + 3] = (u8)(p >> 24);
            continue;
        }
        /* an exact pair first: it can point into the region's own place
         * where the own run's shift is not the word's (strings laid out
         * otherwise) */
        /* a word the map lists on its own is settled: the pair names the
         * one object it means, so an overlay loading later must not take
         * it to another region's place (word_pairs.tsv) */
        if (!pair_to_english(v, region, &e) && !(region >= 0 && to_english_in(v, region, &e))
            && ref_ambiguous(v, region)) {
            pending_add(region, base + i, v);
        }
        if (pair_to_english(v, region, &e) || (region >= 0 && to_english_in(v, region, &e))
            || ref_to_english(v, region, &e) || to_english_in(v, -1, &e)
            || to_english_any_overlay(v, &e)) {
            if (e != v && g_audit_eng != NULL && i + 4 <= g_audit_size
                && memcmp(g_audit_eng + i, img + i, 4) == 0) {
                fprintf(stderr, "langaudit %s %d 0x%08lX 0x%08lX\n", g_code, region,
                        (unsigned long)(base + i), (unsigned long)v);
                continue;
            }
            if (e != v) {
                img[i] = (u8)e;
                img[i + 1] = (u8)(e >> 8);
                img[i + 2] = (u8)(e >> 16);
                img[i + 3] = (u8)(e >> 24);
            }
        }
    }
}

u8 *bw_lang_relayout_arm9(const u8 *image, u32 image_size, u32 *size)
{
    u32 i, end = 0;
    u8 *out;

    if (g_map == NULL) {
        return NULL;
    }
    rows_ready();
    /* as far as the English image's rows whose bytes are in this file go
     * (the rest is .bss and the autoloads' places, not in the file) */
    for (i = 0; i < g_nrows; i++) {
        const BwLangRow *r = &g_rows[i];

        if (r->region == -1 && r->eng_start >= ARM9_BASE && r->tgt_start >= ARM9_BASE
            && r->tgt_start - ARM9_BASE < image_size && r->eng_end > end) {
            end = r->eng_end;
        }
    }
    if (end <= ARM9_BASE) {
        return NULL;
    }
    end -= ARM9_BASE;
    if (end < image_size) {
        end = image_size;
    }
    out = (u8 *)calloc(1, end);
    if (out == NULL) {
        return NULL;
    }
    free(g_tgt_arm9);
    g_tgt_arm9 = keep_copy(image, image_size);
    g_tgt_arm9_size = g_tgt_arm9 != NULL ? image_size : 0;
    relayout(-1, out, ARM9_BASE, end, image, ARM9_BASE, image_size);
    audit_load(-1);
    translate_words(out, end, -1, ARM9_BASE);
    *size = end;
    return out;
}

u8 *bw_lang_relayout_overlay(u32 id, u32 eng_base, u32 eng_size, const u8 *file,
                             u32 file_size, u32 *size)
{
    u8 entry[8];
    u32 tgt_base;
    u8 *out;

    if (g_map == NULL || eng_size == 0) {
        return NULL;
    }
    rows_ready();
    /* the overlay's place in the cartridge: its own table (y9.bin) */
    if (read_at("y9.bin", id * 32u, entry, sizeof(entry)) != 0) {
        return NULL;
    }
    tgt_base = (u32)entry[4] | (u32)entry[5] << 8 | (u32)entry[6] << 16 | (u32)entry[7] << 24;
    out = (u8 *)calloc(1, eng_size);
    if (out == NULL) {
        return NULL;
    }
    if (id < OVL_KEEP) {
        free(g_tgt_ovl[id]);
        g_tgt_ovl[id] = keep_copy(file, file_size);
        g_tgt_ovl_base[id] = tgt_base;
        g_tgt_ovl_size[id] = g_tgt_ovl[id] != NULL ? file_size : 0;
    }
    relayout((int)id, out, eng_base, eng_size, file, tgt_base, file_size);
    audit_load((int)id);
    translate_words(out, eng_size, (int)id, eng_base);
    *size = eng_size;
    return out;
}

int bw_lang_same_address(u32 english, u32 word)
{
    u32 i;

    if (g_map == NULL) {
        return english == word;
    }
    rows_ready();
    if (english == word) {
        return 1;
    }
    /* an English address can be in several overlays (they share windows):
     * any of them holding `word` there is the same object */
    {
    EACH(g_ix_re, g_nrows, english) {
        const BwLangRow *r = &g_rows[i];

        if (english >= r->eng_start && english < r->eng_end
            && english - r->eng_start + r->tgt_start == word && OWN(i, r)) {
            return 1;
        }
    }
    }
    /* a word listed on its own, or another region's run over the place */
    {
    EACH(g_ix_pe, g_map->npairs, english) {
        if (g_map->pairs[i].eng == english && g_map->pairs[i].tgt == word) {
            return 1;
        }
    }
    }
    {
    EACH(g_ix_me, g_map->count, english) {
        const BwLangRow *r = &g_map->rows[i];

        if (r->owner >= -1 && r->owner != r->region && english >= r->eng_start && english < r->eng_end
            && english - r->eng_start + r->tgt_start == word) {
            return 1;
        }
    }
    }
    for (i = WHOLE_FIRST; i < OVL_KEEP; i = WHOLE_NEXT(i)) {
        u32 eb, tb, sz;

        if (whole_overlay((int)i, &eb, &tb, &sz) && english >= eb && english - eb <= sz
            && english - eb + tb == word) {
            return 1;
        }
    }
    /* the end of an object (a pointer one past it) */
    {
    EACH(g_ix_re, g_nrows, english) {
        const BwLangRow *r = &g_rows[i];

        if (english == r->eng_end
            && r->eng_end - r->eng_start + r->tgt_start == word && OWN(i, r)) {
            return 1;
        }
    }
    }
    return 0;
}

static int to_english_in(u32 word, int region, u32 *out)
{
    u32 i;

    {
    EACH(g_ix_rt, g_nrows, word) {
        const BwLangRow *r = &g_rows[i];

        if (r->region == region && word >= r->tgt_start
            && word - r->tgt_start < r->eng_end - r->eng_start && OWN(i, r)) {
            *out = word - r->tgt_start + r->eng_start;
            return 1;
        }
    }
    }
    {
        u32 eb, tb, sz;

        if (whole_overlay(region, &eb, &tb, &sz) && word >= tb && word - tb < sz) {
            *out = word - tb + eb;
            return 1;
        }
    }
    return 0;
}

int bw_lang_to_english(u32 word, int region, u32 *out)
{
    if (g_map == NULL) {
        return 0;
    }
    rows_ready();
    if (pair_to_english(word, region, out) || (region >= 0 && to_english_in(word, region, out))
        || ref_to_english(word, region, out)) {
        return 1;
    }
    return to_english_in(word, -1, out);
}

void *bw_lang_target_ptr(u32 word, int region)
{
    if (g_map == NULL) {
        return NULL;
    }
    if (region >= 0 && region < OVL_KEEP && g_tgt_ovl[region] != NULL
        && word >= g_tgt_ovl_base[region] && word - g_tgt_ovl_base[region] < g_tgt_ovl_size[region]) {
        return g_tgt_ovl[region] + (word - g_tgt_ovl_base[region]);
    }
    if (g_tgt_arm9 != NULL && word >= ARM9_BASE && word - ARM9_BASE < g_tgt_arm9_size) {
        return g_tgt_arm9 + (word - ARM9_BASE);
    }
    return NULL;
}
