/*
 * sdk/update_check.c -- whether a newer eidos is out (sdk/update_check.h).
 *
 * One GET of the latest release's version file; nothing about the player or
 * the game is sent.  EIDOS_DEBUG_UPDATE=x.y.z stands for the answer
 * (docs/test-switches.md).
 */

#include "update_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net_https.h"
#include "plat_thread.h"
#include "vfs.h"

/* The file carries a signature for each system: 5 KB, and room to grow. */
#define INFO_MAX (64u * 1024u)

typedef struct Info {
    char *text;
    size_t n;
} Info;

static int  g_started;
static int  g_found;            /* g_version is whole (both under bw_shared_lock) */
static char g_version[24];

/* x.y.z, digits only, six a part at most, then `end`. */
static int version_of(const char *s, char end, unsigned long out[3])
{
    int i, d;

    for (i = 0; i < 3; i++) {
        out[i] = 0;
        for (d = 0; s[0] >= '0' && s[0] <= '9'; s++, d++) {
            if (d == 6) {
                return 0;
            }
            out[i] = out[i] * 10u + (unsigned long)(s[0] - '0');
        }
        if (d == 0 || s[0] != (i < 2 ? '.' : end)) {
            return 0;
        }
        s++;
    }
    return 1;
}

int bw_update_read(const char *json, const char *mine, char *out, size_t size)
{
    static const char key[] = "\"version\"";
    unsigned long a[3], b[3];
    const char *s = json != NULL ? strstr(json, key) : NULL;
    int i;

    if (s == NULL || mine == NULL || !version_of(mine, '\0', a)) {
        return 0;
    }
    for (s += sizeof key - 1; *s == ' ' || *s == ':' || *s == '\t'; s++) {
    }
    if (*s != '"' || !version_of(s + 1, '"', b)) {
        return 0;
    }
    for (i = 0; i < 2 && a[i] == b[i]; i++) {
    }
    if (b[i] <= a[i]) {
        return 0;
    }
    snprintf(out, size, "%lu.%lu.%lu", b[0], b[1], b[2]);
    return 1;
}

static int sink(void *user, const void *data, u32 size)
{
    Info *t = (Info *)user;

    if (t->n + size > INFO_MAX) {
        return -1;
    }
    memcpy(t->text + t->n, data, size);
    t->n += size;
    return 0;
}

static void ask(void *arg)
{
    Info t;
    BwHttpsGet g;
    char v[sizeof g_version];

    (void)arg;
    t.n = 0;
    t.text = (char *)malloc(INFO_MAX + 1u);
    if (t.text == NULL) {
        return;
    }
    memset(&g, 0, sizeof g);
    g.max = INFO_MAX;
    g.sink = sink;
    g.user = &t;
    if (bw_https_get(BW_UPDATE_INFO_URL, &g) != 0) {
        fprintf(stderr, "eidos: update check: no answer (%s)\n", g.err);
    } else {
        t.text[t.n] = '\0';
        if (bw_update_read(t.text, bw_mod_eidos_version(), v, sizeof v)) {
            fprintf(stderr, "eidos: update check: %s is out (this is %s)\n", v, bw_mod_eidos_version());
            bw_shared_lock();
            memcpy(g_version, v, sizeof g_version);
            g_found = 1;
            bw_shared_unlock();
        } else {
            fprintf(stderr, "eidos: update check: %s is the latest\n", bw_mod_eidos_version());
        }
    }
    free(t.text);
}

void bw_update_check_start(void)
{
    const char *debug;
    unsigned long v[3];

    if (g_started) {
        return;
    }
    g_started = 1;
    debug = getenv("EIDOS_DEBUG_UPDATE");
    if (debug != NULL) {
        if (version_of(debug, '\0', v)) {
            snprintf(g_version, sizeof g_version, "%s", debug);
            g_found = 1;
        }
        return;
    }
    if (version_of(bw_mod_eidos_version(), '\0', v)) {
        (void)bw_thread_start(ask, NULL);
    }
}

const char *bw_update_available(void)
{
    int found;

    bw_shared_lock();
    found = g_found;
    bw_shared_unlock();
    return found ? g_version : NULL;
}
