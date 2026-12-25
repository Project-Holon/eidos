/*
 * sdk/discord_ipc.c -- the connection to the Discord program on this computer
 * (sdk/discord_ipc.h).
 *
 * The protocol (docs.discord.com/developers/topics/rpc, "RPC over IPC"): a
 * frame is a 32-bit operation, a 32-bit length, both little-endian, and that
 * many bytes of JSON.  The game says HANDSHAKE with its application id,
 * Discord answers with a READY event, and SET_ACTIVITY then sets the status.
 * Discord drops the status when the connection closes, so a game that ends in
 * any way leaves nothing behind.
 */

#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "discord_ipc.h"

#if defined(__wasm__)

/* The module's half: the host's own copy of this file does the work. */
#include "wasm_host.h"

int  bw_discord_available(void) { return bw_host_discord_available(); }
void bw_discord_set(const char *activity) { bw_host_discord_set(activity); }
void bw_discord_stop(void) { bw_host_discord_stop(); }

#else

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef EIDOS_DISCORD_APP_ID
#define EIDOS_DISCORD_APP_ID ""
#endif

/* The computers Discord's program with this endpoint runs on.  A phone's or a
 * console's build has the calls and does nothing in them. */
#if defined(_WIN32)
#define HAVE_DISCORD 1
#elif defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#define HAVE_DISCORD 1
#endif
#elif defined(__linux__) && !defined(__ANDROID__)
#define HAVE_DISCORD 1
#endif
#if defined(EIDOS_PS4) || defined(__SWITCH__)
#undef HAVE_DISCORD
#endif

#ifndef HAVE_DISCORD

int  bw_discord_available(void) { return 0; }
void bw_discord_set(const char *activity) { (void)activity; }
void bw_discord_stop(void) { }

#else

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#endif

#define OP_HANDSHAKE 0u
#define OP_FRAME     1u
#define OP_CLOSE     2u
#define OP_PING      3u
#define OP_PONG      4u

#define ENDPOINTS        10             /* discord-ipc-0 to discord-ipc-9       */
#define RX_MAX           (16u * 1024u)  /* a longer frame is not one of ours    */
#define TX_MAX           (BW_DISCORD_ACTIVITY_MAX + 256)
#define LOOK_EVERY_MS    15000u         /* how often a missing Discord is looked for */
#define REFUSED_WAIT_MS  120000u        /* ... after one that closed or never answered */
#define ANSWER_WAIT_MS   10000u         /* how long the READY may take          */
#define WRITE_WAIT_MS    5000u          /* how long a write may take            */
#define LEAVE_WAIT_MS    200u           /* ... the last one                     */
/* Discord's own number is five updates in twenty seconds (its older SDK's
 * reference, UpdateActivity); the IPC page names none.  Four, and the one that
 * takes the status away at the end. */
#define SEND_EVERY_MS    5000u

/* What the game and the thread share. */
static struct {
    char next[BW_DISCORD_ACTIVITY_MAX]; /* the newest status                    */
    int  running;                       /* the thread was started               */
    int  stop;
} g_shared;

/* The thread's own. */
static struct {
    unsigned char rx[RX_MAX];
    unsigned      rx_n;
    int           ready;                /* READY came                           */
    int           refused;              /* a Discord was there and did not take us */
    char          sent[BW_DISCORD_ACTIVITY_MAX];
    int           sent_any;
    unsigned long long sent_ms;
    unsigned      nonce;
    int           leaving;              /* the last write: the stop does not cut it */
} g_t;

static void say(const char *what)
{
    fprintf(stderr, "eidos: discord: %s\n", what);
}

static const char *test_endpoint(void)
{
    const char *name = getenv("EIDOS_DISCORD_TEST_ENDPOINT");

    /* never Discord's own */
    if (name == NULL || name[0] == '\0' || strstr(name, "discord-ipc") != NULL || strpbrk(name, "/\\") != NULL) {
        return NULL;
    }
    return name;
}

int bw_discord_available(void)
{
    return EIDOS_DISCORD_APP_ID[0] != '\0' || test_endpoint() != NULL;
}

/* ------------------------------------------------------------------ */
/* The computer's part: the lock, the thread, the pipe                 */
/* ------------------------------------------------------------------ */

static void run(void);
/* The game asked for the end. */
static int stopping(char *next);

#define WAIT_SLICE_MS 50u               /* a write that waits looks for the end this often */

/* wait_more's answers */
#define GOT_BYTES 1
#define GOT_WAKE  2
#define GOT_TIME  0
#define GOT_END  (-1)

#if defined(_WIN32)

static SRWLOCK g_lock = SRWLOCK_INIT;
static HANDLE  g_wake;                  /* set: something new is in g_shared    */
static HANDLE  g_thread;
static HANDLE  g_pipe = INVALID_HANDLE_VALUE;
static OVERLAPPED g_read, g_write;
static int     g_reading;
static unsigned char g_chunk[4096];

static void lock(void)   { AcquireSRWLockExclusive(&g_lock); }
static void unlock(void) { ReleaseSRWLockExclusive(&g_lock); }
static void wake(void)   { SetEvent(g_wake); }

static unsigned long long now_ms(void) { return GetTickCount64(); }
static unsigned own_pid(void) { return (unsigned)GetCurrentProcessId(); }

static int pipe_open_path(const char *path)
{
    /* (the pipe's other end learns who runs the game and can do nothing in
     * the player's name) */
    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                           FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);

    if (h == INVALID_HANDLE_VALUE) {
        return -1;
    }
    g_pipe = h;
    g_reading = 0;
    return 0;
}

static int pipe_open(int n)
{
    const char *test = test_endpoint();
    char path[256];

    if (test != NULL) {
        if (n != 0) {
            return -1;
        }
        snprintf(path, sizeof path, "\\\\.\\pipe\\%s", test);
    } else {
        snprintf(path, sizeof path, "\\\\.\\pipe\\discord-ipc-%d", n);
    }
    return pipe_open_path(path);
}

static void pipe_close(void)
{
    DWORD n;

    if (g_pipe == INVALID_HANDLE_VALUE) {
        return;
    }
    if (g_reading) {
        /* the read's buffer is ours again only once it has ended */
        CancelIoEx(g_pipe, &g_read);
        GetOverlappedResult(g_pipe, &g_read, &n, TRUE);
        g_reading = 0;
    }
    CloseHandle(g_pipe);
    g_pipe = INVALID_HANDLE_VALUE;
}

/* Waits for bytes (up to `max` into `out`), for the game or for the time. */
static int wait_more(unsigned ms, unsigned char *out, unsigned max, unsigned *got)
{
    HANDLE h[2];
    DWORD n = 0, r;

    if (g_pipe != INVALID_HANDLE_VALUE && !g_reading) {
        ResetEvent(g_read.hEvent);
        if (!ReadFile(g_pipe, g_chunk, max < sizeof g_chunk ? max : (DWORD)sizeof g_chunk, NULL, &g_read)
                && GetLastError() != ERROR_IO_PENDING) {
            return GOT_END;
        }
        g_reading = 1;
    }
    h[0] = g_wake;
    h[1] = g_read.hEvent;
    r = WaitForMultipleObjects(g_reading ? 2 : 1, h, FALSE, ms);
    if (r == WAIT_OBJECT_0) {
        return GOT_WAKE;
    }
    if (r != WAIT_OBJECT_0 + 1) {
        return GOT_TIME;
    }
    g_reading = 0;
    if (!GetOverlappedResult(g_pipe, &g_read, &n, FALSE) || n == 0) {
        return GOT_END;
    }
    memcpy(out, g_chunk, n);
    *got = n;
    return GOT_BYTES;
}

static int write_all(const unsigned char *p, unsigned n, unsigned ms)
{
    const unsigned long long end = now_ms() + ms;
    DWORD done = 0;

    ResetEvent(g_write.hEvent);
    if (!WriteFile(g_pipe, p, n, NULL, &g_write)) {
        if (GetLastError() != ERROR_IO_PENDING) {
            return -1;
        }
        while (WaitForSingleObject(g_write.hEvent, WAIT_SLICE_MS) != WAIT_OBJECT_0) {
            if (now_ms() >= end || (!g_t.leaving && stopping(NULL))) {
                CancelIoEx(g_pipe, &g_write);
                break;
            }
        }
    }
    return GetOverlappedResult(g_pipe, &g_write, &done, TRUE) && done == n ? 0 : -1;
}

static DWORD WINAPI thread_main(LPVOID unused)
{
    (void)unused;
    run();
    return 0;
}

static int thread_start(void)
{
    if (g_wake == NULL) {
        g_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
        g_read.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
        g_write.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    }
    if (g_wake == NULL || g_read.hEvent == NULL || g_write.hEvent == NULL) {
        return -1;
    }
    g_thread = CreateThread(NULL, 128u * 1024u, thread_main, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    return g_thread != NULL ? 0 : -1;
}

static void thread_join(void)
{
    WaitForSingleObject(g_thread, INFINITE);
    CloseHandle(g_thread);
    g_thread = NULL;
}

#else /* Linux, macOS */

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t g_thread;
static int g_wake[2] = { -1, -1 };      /* a byte in: something new is in g_shared */
static int g_sock = -1;

static void lock(void)   { pthread_mutex_lock(&g_lock); }
static void unlock(void) { pthread_mutex_unlock(&g_lock); }

static void wake(void)
{
    ssize_t r = write(g_wake[1], "", 1);        /* (a full pipe wakes it as well) */

    (void)r;
}

static unsigned long long now_ms(void)
{
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long long)t.tv_sec * 1000u + (unsigned long long)t.tv_nsec / 1000000u;
}

static unsigned own_pid(void) { return (unsigned)getpid(); }

static int nonblocking(int fd)
{
    int f = fcntl(fd, F_GETFL, 0);

    return f >= 0 && fcntl(fd, F_SETFL, f | O_NONBLOCK) == 0 && fcntl(fd, F_SETFD, FD_CLOEXEC) == 0 ? 0 : -1;
}

static int pipe_open_path(const char *path)
{
    struct sockaddr_un a;
    int s;

    if (strlen(path) >= sizeof a.sun_path) {
        return -1;
    }
    s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) {
        return -1;
    }
#if defined(SO_NOSIGPIPE)
    {
        int on = 1;

        setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
    }
#endif
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    /* (a local connect ends at once, or says the queue is full) */
    if (nonblocking(s) != 0 || connect(s, (const struct sockaddr *)&a, sizeof a) != 0) {
        close(s);
        return -1;
    }
    g_sock = s;
    return 0;
}

static int pipe_open(int n)
{
    /* Discord's own place first, then where its Flatpak and Snap packages
     * keep the same socket. */
    static const char *const places[] = { "", "app/com.discordapp.Discord/", "snap.discord/" };
    static const char *const vars[] = { "XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP" };
    const char *test = test_endpoint(), *dir = NULL;
    char path[256];
    size_t i;

    for (i = 0; i < sizeof vars / sizeof vars[0] && (dir == NULL || dir[0] == '\0'); i++) {
        dir = getenv(vars[i]);
    }
    if (dir == NULL || dir[0] == '\0') {
        dir = "/tmp";
    }
    if (test != NULL) {
        snprintf(path, sizeof path, "%s/%s", dir, test);
        return n == 0 ? pipe_open_path(path) : -1;
    }
    for (i = 0; i < sizeof places / sizeof places[0]; i++) {
        snprintf(path, sizeof path, "%s/%sdiscord-ipc-%d", dir, places[i], n);
        if (pipe_open_path(path) == 0) {
            return 0;
        }
    }
    return -1;
}

static void pipe_close(void)
{
    if (g_sock >= 0) {
        close(g_sock);
        g_sock = -1;
    }
}

static int wait_more(unsigned ms, unsigned char *out, unsigned max, unsigned *got)
{
    struct pollfd p[2];
    ssize_t n;

    p[0].fd = g_wake[0];
    p[0].events = POLLIN;
    p[1].fd = g_sock;                   /* (-1: poll passes over it)            */
    p[1].events = POLLIN;
    p[0].revents = p[1].revents = 0;
    if (poll(p, 2, (int)ms) <= 0) {
        return GOT_TIME;
    }
    if (p[0].revents != 0) {
        char drop[64];

        while (read(g_wake[0], drop, sizeof drop) > 0) {
        }
        return GOT_WAKE;
    }
    n = recv(g_sock, out, max, 0);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
        return GOT_TIME;
    }
    if (n <= 0) {
        return GOT_END;
    }
    *got = (unsigned)n;
    return GOT_BYTES;
}

static int write_all(const unsigned char *p, unsigned n, unsigned ms)
{
    const unsigned long long end = now_ms() + ms;
#if defined(MSG_NOSIGNAL)
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif

    while (n > 0) {
        ssize_t w = send(g_sock, p, n, flags);
        struct pollfd f;
        unsigned long long now;

        if (w > 0) {
            p += w;
            n -= (unsigned)w;
            continue;
        }
        if (w < 0 && errno == EINTR) {
            continue;
        }
        now = now_ms();
        if (w == 0 || (errno != EAGAIN && errno != EWOULDBLOCK) || now >= end || (!g_t.leaving && stopping(NULL))) {
            return -1;
        }
        f.fd = g_sock;
        f.events = POLLOUT;
        f.revents = 0;
        (void)poll(&f, 1, end - now < WAIT_SLICE_MS ? (int)(end - now) : (int)WAIT_SLICE_MS);
    }
    return 0;
}

static void *thread_main(void *unused)
{
    (void)unused;
    run();
    return NULL;
}

static int thread_start(void)
{
    if (g_wake[0] < 0 && (pipe(g_wake) != 0 || nonblocking(g_wake[0]) != 0 || nonblocking(g_wake[1]) != 0)) {
        return -1;
    }
    return pthread_create(&g_thread, NULL, thread_main, NULL) == 0 ? 0 : -1;
}

static void thread_join(void)
{
    pthread_join(g_thread, NULL);
}

#endif

/* ------------------------------------------------------------------ */
/* The frames                                                          */
/* ------------------------------------------------------------------ */

static void put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static unsigned get32(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}

static int send_frame(unsigned op, const void *body, unsigned n, unsigned ms)
{
    static unsigned char tx[8 + TX_MAX];

    if (n > TX_MAX) {
        return -1;
    }
    put32(tx, op);
    put32(tx + 4, n);
    memcpy(tx + 8, body, n);
    return write_all(tx, 8 + n, ms);
}

static int send_handshake(void)
{
    char s[128];
    int n = snprintf(s, sizeof s, "{\"v\":1,\"client_id\":\"%s\"}", EIDOS_DISCORD_APP_ID);

    return send_frame(OP_HANDSHAKE, s, (unsigned)n, WRITE_WAIT_MS);
}

/* The status `activity`; "" takes it away (the command without one). */
static int send_activity(const char *activity, unsigned ms)
{
    char s[TX_MAX];
    int n = snprintf(s, sizeof s, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%u%s%s},\"nonce\":\"%u\"}", own_pid(),
                     activity[0] != '\0' ? ",\"activity\":" : "", activity, ++g_t.nonce);

    return n > 0 && n < (int)sizeof s ? send_frame(OP_FRAME, s, (unsigned)n, ms) : -1;
}

/* Whether a frame's JSON holds `word`.  Only READY and ERROR are looked for:
 * nothing else Discord says changes what the game does. */
static int body_has(const unsigned char *p, unsigned n, const char *word)
{
    const size_t w = strlen(word);
    unsigned i;

    for (i = 0; i + w <= n; i++) {
        if (memcmp(p + i, word, w) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The frames that are in whole.  -1 when the connection is over. */
static int take_frames(void)
{
    while (g_t.rx_n >= 8) {
        const unsigned op = get32(g_t.rx), n = get32(g_t.rx + 4);
        const unsigned char *body = g_t.rx + 8;

        if (n > RX_MAX - 8) {
            return -1;
        }
        if (g_t.rx_n < 8 + n) {
            break;
        }
        if (op == OP_CLOSE) {
            fprintf(stderr, "eidos: discord: Discord closed the connection: %.*s\n", (int)(n < 200 ? n : 200),
                    (const char *)body);
            return -1;
        }
        if (op == OP_PING && (n > TX_MAX || send_frame(OP_PONG, body, n, WRITE_WAIT_MS) != 0)) {
            return -1;
        }
        if (op == OP_FRAME && !g_t.ready && body_has(body, n, "\"READY\"")) {
            g_t.ready = 1;
            say("connected");
        } else if (op == OP_FRAME && body_has(body, n, "\"ERROR\"")) {
            static int said;

            if (!said) {
                said = 1;
                fprintf(stderr, "eidos: discord: a status was refused: %.*s\n", (int)(n < 300 ? n : 300),
                        (const char *)body);
            }
        }
        g_t.rx_n -= 8 + n;
        memmove(g_t.rx, g_t.rx + 8 + n, g_t.rx_n);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The thread                                                          */
/* ------------------------------------------------------------------ */

static int stopping(char *next)
{
    int stop;

    lock();
    stop = g_shared.stop;
    if (next != NULL) {
        memcpy(next, g_shared.next, sizeof g_shared.next);
    }
    unlock();
    return stop;
}

/* A connection from its handshake to its end. */
static void talk(void)
{
    const unsigned long long begin = now_ms();
    char next[BW_DISCORD_ACTIVITY_MAX];

    g_t.rx_n = 0;
    g_t.ready = 0;
    g_t.sent_any = 0;
    g_t.leaving = 0;
    if (send_handshake() != 0) {
        g_t.refused = 1;
        return;
    }
    for (;;) {
        const unsigned long long now = now_ms();
        unsigned ms = 60000u, got = 0;
        int r;

        if (stopping(next) || next[0] == '\0') {
            if (g_t.sent_any && g_t.sent[0] != '\0') {
                g_t.leaving = 1;
                (void)send_activity("", LEAVE_WAIT_MS);
            }
            return;
        }
        if (!g_t.ready) {
            if (now - begin >= ANSWER_WAIT_MS) {
                say("no answer");
                g_t.refused = 1;
                return;
            }
            ms = (unsigned)(ANSWER_WAIT_MS - (now - begin));
        } else if (!g_t.sent_any || strcmp(next, g_t.sent) != 0) {
            if (g_t.sent_ms != 0 && now - g_t.sent_ms < SEND_EVERY_MS) {
                ms = (unsigned)(SEND_EVERY_MS - (now - g_t.sent_ms));
            } else {
                if (send_activity(next, WRITE_WAIT_MS) != 0) {
                    say("the connection does not take the status");
                    g_t.refused = 1;
                    return;
                }
                memcpy(g_t.sent, next, sizeof g_t.sent);
                g_t.sent_any = 1;
                g_t.sent_ms = now;
            }
        }
        r = wait_more(ms, g_t.rx + g_t.rx_n, RX_MAX - g_t.rx_n, &got);
        if (r == GOT_BYTES) {
            g_t.rx_n += got;
            r = take_frames() == 0 ? r : GOT_END;
        }
        if (r == GOT_END) {
            /* refused before READY (an unknown application id): not soon again */
            g_t.refused = !g_t.ready;
            say("disconnected");
            return;
        }
    }
}

/* Until the game has a status to show. */
static void wait_for_status(void)
{
    char next[BW_DISCORD_ACTIVITY_MAX];
    unsigned got;

    while (!stopping(next) && next[0] == '\0') {
        (void)wait_more(60000u, NULL, 0, &got);
    }
}

static void run(void)
{
    while (!stopping(NULL)) {
        char next[BW_DISCORD_ACTIVITY_MAX];
        unsigned long long until;
        int n;

        wait_for_status();

        /* the first that takes us; one that does not is passed over */
        g_t.refused = 0;
        for (n = 0; n < ENDPOINTS && !stopping(NULL); n++) {
            if (pipe_open(n) == 0) {
                g_t.refused = 0;
                talk();
                pipe_close();
                if (!g_t.refused) {
                    break;
                }
            }
        }
        if (!stopping(next) && next[0] == '\0') {
            continue;                   /* no status: nothing to look for */
        }
        until = now_ms() + (g_t.refused ? REFUSED_WAIT_MS : LOOK_EVERY_MS);
        while (!stopping(NULL) && now_ms() < until) {
            unsigned got;

            (void)wait_more((unsigned)(until - now_ms()), NULL, 0, &got);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The game's side                                                     */
/* ------------------------------------------------------------------ */

void bw_discord_set(const char *activity)
{
    const size_t n = strlen(activity);
    int fresh;

    if (n >= sizeof g_shared.next || !bw_discord_available()) {
        return;
    }
    lock();
    fresh = strcmp(g_shared.next, activity) != 0;
    memcpy(g_shared.next, activity, n + 1);
    unlock();
    if (!g_shared.running) {
        if (n == 0) {
            return;                     /* nothing to show, nothing to look for */
        }
        g_shared.stop = 0;
        g_shared.running = thread_start() == 0;
    } else if (fresh) {
        wake();
    }
}

void bw_discord_stop(void)
{
    if (!g_shared.running) {
        return;
    }
    lock();
    g_shared.stop = 1;
    g_shared.next[0] = '\0';
    unlock();
    wake();
    thread_join();
    g_shared.running = 0;
}

#endif /* HAVE_DISCORD */
#endif /* __wasm__ */
