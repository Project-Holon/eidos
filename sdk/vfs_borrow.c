/*
 * sdk/vfs_borrow.c -- files a mod takes from another of the player's games
 * (sdk/vfs_borrow.h).
 *
 * borrowed.txt stands where the mod's own files for the loaded game do: at its
 * root for Black and White, in games/bw2 for Black 2 and White 2.  A line:
 *
 *     a/0/0/4/20      = bw2:a/0/0/4/20        # one member of an archive
 *     a/0/0/4/100-119 = bw2:a/0/0/4/100       # 20 members, from 100 on
 *     a/0/1/4         = bw2:a/0/1/4           # a whole file
 *
 * A path whose last part is a number and whose folder is a file of the game is
 * a member, the rest are files.  The game before the colon may be left out when
 * `uses` names one alone.
 */

#include "vfs_borrow.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat_dir.h"
#include "plat_thread.h"
#include "port.h"
#include "vfs.h"

#define WHOLE     0xFFFFFFFFu
#define PATH_MOST 128
#define BOOKS     64u

typedef struct Line {
    char rel[PATH_MOST];        /* what the game asks for */
    char from[PATH_MOST];       /* what the other game has */
    u32  index, count;          /* the members, WHOLE for a file */
    u32  from_index;
    int  game;                  /* the bits either of which will do */
} Line;

/* One mod's file, read. */
typedef struct Book {
    char root[1100];
    u32  generation;
    Line *lines;
    u32  count;
} Book;

static Book *g_books[BOOKS];
static u32 g_book_count;
static BwBorrowFindFn *g_find;

void bw_borrow_set_find(BwBorrowFindFn *fn)
{
    g_find = fn;
    bw_borrow_flush();
}

/* ------------------------------------------------------------------ */
/* The games                                                           */
/* ------------------------------------------------------------------ */

static int word_is(const char *s, size_t n, const char *word)
{
    size_t i;

    for (i = 0; i < n && word[i] != '\0' && tolower((unsigned char)s[i]) == word[i]; i++) {
    }
    return i == n && word[i] == '\0';
}

/* The bits of one word: a pair, or a game of a `games` line; 0 for neither. */
static int games_of_word(const char *s, size_t n)
{
    return n == 0 ? 0 : word_is(s, n, "bw") ? BW_MOD_GAME_BW : word_is(s, n, "bw2") ? BW_MOD_GAME_BW2 : bw_mod_games_of(s, n);
}

int bw_borrow_uses(const char *value, size_t n, int *out, int cap)
{
    size_t i = 0;
    int count = 0;

    while (i < n) {
        size_t from;
        int games;

        while (i < n && (isspace((unsigned char)value[i]) || value[i] == ',')) {
            i++;
        }
        from = i;
        while (i < n && !isspace((unsigned char)value[i]) && value[i] != ',') {
            i++;
        }
        if (i == from) {
            break;
        }
        games = games_of_word(value + from, i - from);
        if (games == 0) {
            return -1;
        }
        if (count < cap) {
            out[count++] = games;
        }
    }
    return count;
}

/* The game a mod is read for, and its data folder. */
typedef struct Here {
    int game;
    const char *data;
} Here;

static Here here(void)
{
    Here h;

    h.data = bw_data_root();
    h.game = bw_mod_game_loaded();
    return h;
}

/* The data folder of the first game of `games` the player has: 0, or -1. */
static int find_data(const Here *h, int games, char *out, size_t size)
{
    int bit;

    if ((games & h->game) != 0) {
        return (size_t)snprintf(out, size, "%s", h->data) < size ? 0 : -1;
    }
    for (bit = BW_MOD_GAME_BLACK; bit <= BW_MOD_GAME_WHITE2; bit <<= 1) {
        if ((games & bit) != 0 && g_find != NULL && g_find(bit, out, size) == 0) {
            return 0;
        }
    }
    return -1;
}

/* The manifest's `uses` line: the groups, 0 without one. */
static int uses_at(const char *root, int *out, int cap)
{
    char path[1200], line[512];
    FILE *fp;
    int count = 0;

    if ((size_t)snprintf(path, sizeof path, "%s/eidos_mod.txt", root) >= sizeof path || (fp = fopen(path, "rb")) == NULL) {
        return 0;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        char *s = line, *eq, *hash = strchr(line, '#');

        if (hash != NULL) {
            *hash = '\0';
        }
        while (isspace((unsigned char)*s)) {
            s++;
        }
        if (strncmp(s, "uses", 4) != 0 || (eq = strchr(s, '=')) == NULL || strspn(s + 4, " \t") != (size_t)(eq - s - 4)) {
            continue;
        }
        count = bw_borrow_uses(eq + 1, strlen(eq + 1), out, cap);
    }
    fclose(fp);
    return count;
}

int bw_borrow_missing_at(const char *root)
{
    return bw_borrow_missing_for(root, bw_mod_game_loaded());
}

int bw_borrow_missing_for(const char *root, int game)
{
    int uses[BW_BORROW_USES_MAX], i;
    const int n = uses_at(root, uses, BW_BORROW_USES_MAX);
    char dir[1100];
    Here h;

    h.game = game;
    h.data = "";
    for (i = 0; i < n; i++) {
        if (find_data(&h, uses[i], dir, sizeof dir) != 0) {
            return uses[i];
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* borrowed.txt                                                        */
/* ------------------------------------------------------------------ */

/* A path of a game: forward slashes, nothing that leaves its folder. */
static int good_path(const char *p)
{
    const char *s = p;

    if (*p == '\0' || *p == '/' || strlen(p) >= PATH_MOST || strpbrk(p, "\\:*?\"<>|") != NULL) {
        return 0;
    }
    while (s != NULL) {
        const char *e = strchr(s, '/');
        const size_t n = e != NULL ? (size_t)(e - s) : strlen(s);

        if (n == 0 || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.')) {
            return 0;
        }
        s = e != NULL ? e + 1 : NULL;
    }
    return 1;
}

static int is_file(const char *data, const char *rel)
{
    char path[1200];

    return (size_t)snprintf(path, sizeof path, "%s/%s", data, rel) < sizeof path && bw_plat_path_kind(path) == BW_PATH_FILE;
}

/* `p` as a member: its archive stays in `p`, its number (and the last of a
 * range) is taken off.  0 when it is a file's path, -1 for a bad number. */
static int split_member(const char *data, char *p, u32 *first, u32 *last)
{
    char *cut = strrchr(p, '/'), *e;
    unsigned long a, b;

    if (cut == NULL || !isdigit((unsigned char)cut[1])) {
        return 0;
    }
    a = b = strtoul(cut + 1, &e, 10);
    if (*e == '-' && isdigit((unsigned char)e[1])) {
        b = strtoul(e + 1, &e, 10);
    }
    if (*e != '\0') {
        return 0;
    }
    *cut = '\0';
    if (!is_file(data, p)) {
        *cut = '/';
        return 0;
    }
    if (b < a || b >= 0xFFFFu) {
        return -1;
    }
    *first = (u32)a;
    *last = (u32)b;
    return 1;
}

static char *trimmed(char *s)
{
    char *e;

    while (isspace((unsigned char)*s)) {
        s++;
    }
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) {
        *--e = '\0';
    }
    return s;
}

/* One line, `text` is written to.  1 a line, 0 nothing on it, -1 wrong. */
static int parse_line(const Here *h, char *text, const int *uses, int n_uses, Line *l, const char **why)
{
    char *eq, *to, *from, *colon, data[1100];
    u32 a, b, c, d;
    int i, kind;

    *why = NULL;
    if ((eq = strchr(text, '#')) != NULL) {
        *eq = '\0';
    }
    text = trimmed(text);
    if (*text == '\0') {
        return 0;
    }
    if ((eq = strchr(text, '=')) == NULL) {
        *why = "has no =";
        return -1;
    }
    *eq = '\0';
    to = trimmed(text);
    from = trimmed(eq + 1);
    colon = strchr(from, ':');
    memset(l, 0, sizeof *l);
    if (colon != NULL) {
        l->game = games_of_word(from, (size_t)(colon - from));
        from = colon + 1;
        if (l->game == 0) {
            *why = "names no game before the colon (bw, bw2, black, white, black2, white2)";
            return -1;
        }
    } else if (n_uses == 1) {
        l->game = uses[0];
    } else {
        *why = "does not say which game (as in bw2:a/0/0/4/20)";
        return -1;
    }
    for (i = 0; i < n_uses && (uses[i] & l->game) != uses[i]; i++) {
    }
    if (i == n_uses) {
        *why = "takes from a game the manifest's uses line does not name";
        return -1;
    }
    l->game = uses[i];
    if (!good_path(to) || !good_path(from)) {
        *why = "has a path that is none of the game's";
        return -1;
    }
    if (find_data(h, l->game, data, sizeof data) != 0) {
        *why = "takes from a game that is not there";
        return -1;
    }
    kind = split_member(h->data, to, &a, &b);
    i = split_member(data, from, &c, &d);
    if (kind < 0 || i < 0) {
        *why = "has a member number that cannot be";
        return -1;
    }
    if (kind != i) {
        *why = "has a whole file on one side and a member on the other";
        return -1;
    }
    if (kind == 0 && !is_file(data, from)) {
        *why = "names a file the other game does not have";
        return -1;
    }
    if (kind != 0 && d != c && d - c != b - a) {
        *why = "has two ranges of different length";
        return -1;
    }
    snprintf(l->rel, sizeof l->rel, "%s", to);
    snprintf(l->from, sizeof l->from, "%s", from);
    l->index = kind != 0 ? a : WHOLE;
    l->count = kind != 0 ? b - a + 1u : 0u;
    l->from_index = kind != 0 ? c : WHOLE;
    return 1;
}

static u32 read_book(const Here *h, const char *root, const char *path, Book *book, BwBorrowTellFn *tell, void *ctx)
{
    char line[512];
    int uses[BW_BORROW_USES_MAX], n_uses;
    u32 cap = 0, at = 0, right = 0;
    FILE *fp;

    if ((fp = fopen(path, "rb")) == NULL) {
        return 0;
    }
    n_uses = uses_at(root, uses, BW_BORROW_USES_MAX);
    if (n_uses < 0) {
        n_uses = 0;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        const char *why;
        Line l;
        int rc;

        at++;
        if (strchr(line, '\n') == NULL && !feof(fp)) {
            int ch;

            while ((ch = fgetc(fp)) != '\n' && ch != EOF) {
            }
            why = "is too long";
            rc = -1;
        } else {
            rc = parse_line(h, at == 1u && memcmp(line, "\xEF\xBB\xBF", 3) == 0 ? line + 3 : line, uses, n_uses, &l, &why);
        }
        if (rc < 0 && tell != NULL) {
            tell(ctx, at, why);
        }
        if (rc <= 0) {
            continue;
        }
        right++;
        if (book == NULL) {
            continue;
        }
        if (book->count == cap) {
            Line *grown = (Line *)realloc(book->lines, (cap == 0 ? 16u : cap * 2u) * sizeof *grown);

            if (grown == NULL) {
                break;
            }
            book->lines = grown;
            cap = cap == 0 ? 16u : cap * 2u;
        }
        book->lines[book->count++] = l;
    }
    fclose(fp);
    return right;
}

/* The same lines, for a look at one game: where each file goes. */
u32 bw_borrow_check(const char *root, const char *folder, int game, const char *data, BwBorrowTellFn *fn,
                    BwBorrowReadFn *each, void *ctx)
{
    Here h;
    Book book;
    char path[1200];
    u32 i, right;

    h.game = game;
    h.data = data;
    memset(&book, 0, sizeof book);
    if ((size_t)snprintf(path, sizeof path, "%s/%s%s%s", root, folder, folder[0] != '\0' ? "/" : "", BW_BORROW_FILE)
        >= sizeof path) {
        return 0;
    }
    right = read_book(&h, root, path, &book, fn, ctx);
    for (i = 0; each != NULL && i < book.count; i++) {
        each(ctx, book.lines[i].rel, book.lines[i].index == WHOLE ? 1u : book.lines[i].count);
    }
    free(book.lines);
    return right;
}

static void tell_log(void *ctx, u32 line, const char *what)
{
    fprintf(stderr, "eidos: %s/%s: line %u %s: left out\n", (const char *)ctx, BW_BORROW_FILE, (unsigned)line, what);
}

/* (the battle map's job thread asks as well: a book is read outside the lock
 * and put in whole) */
static const Book *book_of(const char *root)
{
    const u32 now = bw_data_generation();
    Book *made, *found = NULL;
    const Here h = here();
    char path[1200];
    u32 i;

    bw_shared_lock();
    for (i = 0; i < g_book_count && found == NULL; i++) {
        if (g_books[i]->generation == now && strcmp(g_books[i]->root, root) == 0) {
            found = g_books[i];
        }
    }
    bw_shared_unlock();
    if (found != NULL) {
        return found;
    }
    if (strlen(root) >= sizeof made->root || (made = (Book *)calloc(1, sizeof *made)) == NULL) {
        return NULL;
    }
    strcpy(made->root, root);
    made->generation = now;
    if (bw_mod_game_path(path, sizeof path, root, BW_BORROW_FILE) == 0) {
        (void)read_book(&h, root, path, made, tell_log, made->root);
    }
    bw_shared_lock();
    for (i = 0; i < g_book_count && found == NULL; i++) {
        if (g_books[i]->generation == now && strcmp(g_books[i]->root, root) == 0) {
            found = g_books[i];
        }
    }
    if (found == NULL && g_book_count < BOOKS) {
        found = g_books[g_book_count++] = made;
        made = NULL;
    }
    bw_shared_unlock();
    if (made != NULL) {
        free(made->lines);
        free(made);
    }
    return found;
}

void bw_borrow_flush(void)
{
    u32 i;

    bw_shared_lock();
    for (i = 0; i < g_book_count; i++) {
        free(g_books[i]->lines);
        free(g_books[i]);
    }
    g_book_count = 0;
    bw_shared_unlock();
}

/* ------------------------------------------------------------------ */
/* The files                                                           */
/* ------------------------------------------------------------------ */

int bw_borrow_whole(const char *root, const char *rel, char *out, size_t size)
{
    const Book *b = book_of(root);
    char data[1100];
    Here h;
    u32 i;

    for (i = b != NULL ? b->count : 0u; i > 0u; i--) {
        const Line *l = &b->lines[i - 1u];

        if (l->index == WHOLE && strcmp(l->rel, rel) == 0) {
            h = here();
            return find_data(&h, l->game, data, sizeof data) == 0
                       && (size_t)snprintf(out, size, "%s/%s", data, l->from) < size ? 0 : -1;
        }
    }
    return -1;
}

void bw_borrow_indices(const char *root, const char *rel, BwBorrowIndexFn *fn, void *ctx)
{
    const Book *b = book_of(root);
    u32 i, k;

    for (i = 0; b != NULL && i < b->count; i++) {
        const Line *l = &b->lines[i];

        for (k = 0; l->index != WHOLE && strcmp(l->rel, rel) == 0 && k < l->count; k++) {
            fn(ctx, l->index + k);
        }
    }
}

/* An archive of the other game, open: where its table and its data are. */
typedef struct Source {
    FILE *fp;
    char path[1200];
    u32  count, table, image, image_size;
} Source;

static int read_at(FILE *fp, u32 at, void *out, u32 n)
{
    return fseek(fp, (long)at, SEEK_SET) == 0 && fread(out, 1, n, fp) == n ? 0 : -1;
}

static int source_open(Source *s, const char *path)
{
    u8 h[16];
    u32 pos, size;

    if (s->fp != NULL && strcmp(s->path, path) == 0) {
        return 0;
    }
    if (s->fp != NULL) {
        fclose(s->fp);
    }
    memset(s, 0, sizeof *s);
    snprintf(s->path, sizeof s->path, "%s", path);
    if ((s->fp = fopen(path, "rb")) == NULL || read_at(s->fp, 0, h, 16) != 0 || memcmp(h, "NARC", 4) != 0) {
        return -1;
    }
    size = bw_rd32(h + 8);
    for (pos = bw_rd16(h + 12); pos < size && size - pos >= 12u && read_at(s->fp, pos, h, 12) == 0;) {
        const u32 chunk = bw_rd32(h + 4);

        if (chunk < 8u || chunk > size - pos) {
            return -1;
        }
        if (memcmp(h, "BTAF", 4) == 0) {
            s->table = pos + 12u;
            s->count = bw_rd16(h + 8);
            if (12u + 8u * s->count > chunk) {
                return -1;
            }
        } else if (memcmp(h, "GMIF", 4) == 0) {
            s->image = pos + 8u;
            s->image_size = chunk - 8u;
        }
        pos += chunk;
    }
    return s->table != 0u && s->image != 0u ? 0 : -1;
}

static u8 *source_member(Source *s, u32 index, u32 *size)
{
    u8 h[8], *data;
    u32 from, to;

    if (index >= s->count || read_at(s->fp, s->table + 8u * index, h, 8) != 0) {
        return NULL;
    }
    from = bw_rd32(h);
    to = bw_rd32(h + 4);
    if (to < from || to > s->image_size || (data = (u8 *)malloc(to == from ? 1u : to - from)) == NULL) {
        return NULL;
    }
    if (to != from && read_at(s->fp, s->image + from, data, to - from) != 0) {
        free(data);
        return NULL;
    }
    *size = to - from;
    return data;
}

int bw_borrow_members(const char *root, const char *rel, BwBorrowMemberFn *fn, void *ctx)
{
    const Book *b = book_of(root);
    char data[1100], path[1200];
    Here h;
    Source s;
    u32 i, k;
    int rc = 0;

    memset(&s, 0, sizeof s);
    for (i = 0; b != NULL && i < b->count && rc == 0; i++) {
        const Line *l = &b->lines[i];

        if (l->index == WHOLE || strcmp(l->rel, rel) != 0) {
            continue;
        }
        h = here();
        if (find_data(&h, l->game, data, sizeof data) != 0
            || (size_t)snprintf(path, sizeof path, "%s/%s", data, l->from) >= sizeof path || source_open(&s, path) != 0) {
            fprintf(stderr, "eidos: %s: %s of the other game cannot be read\n", root, l->from);
            rc = -1;
            break;
        }
        for (k = 0; k < l->count && rc == 0; k++) {
            u32 size = 0;
            u8 *bytes = source_member(&s, l->from_index + k, &size);

            if (bytes == NULL) {
                fprintf(stderr, "eidos: %s: %s has no member %u in the other game: left out\n", root, l->from,
                        (unsigned)(l->from_index + k));
                continue;
            }
            rc = fn(ctx, l->index + k, bytes, size);
        }
    }
    if (s.fp != NULL) {
        fclose(s.fp);
    }
    return rc;
}
