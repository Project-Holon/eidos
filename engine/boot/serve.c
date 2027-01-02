/*
 * engine/boot/serve.c -- --preview-serve (docs/preview-serve.md): kenon's
 * commands, one JSON object a line, and what they do to the battle view
 * (sdk/preview.h).  The memory the pictures go to, stdin and stdout are
 * host/preview.c's.
 *
 * Time here is the animation's: a tick is one frame of the game's battle
 * view.  Each frame of the program makes as many ticks as it is due, none
 * while it is paused and all at once for a seek, and then draws one picture.
 */

#include <math.h>

#include "boot.h"
#include "battle_weather.h"
#include "preview.h"
#include "serve.h"
#include "terrain_table.h"

#define NO_FRAME 0xFFFFFFFFu
#define SEEK_MAX 36000
/* A picture is shown this many frames of the program after the ticks it
 * shows: the 3D a frame draws is on the screen in the next one, as on the DS. */
#define BEHIND 1

static struct {
    int on;
    char mods[4096];
    int w, h, sound;
    /* the view */
    BwPreviewScene scene;
    BwPreviewShow show;
    float camera[7];                    /* bw_preview_camera's; distance 0: not asked for yet */
    int stands, said_ready;
    /* the play */
    int playing;
    int at;                             /* ticks made, less one: the frame shown; -1 before the first */
    int paused, step, seek;             /* ticks still to make while paused; the frame sought, -1 none */
    float speed, owed;
    int loop, from, to;                 /* to: 0 the end */
    int again;                          /* the loop begins once more */
    int cmd_at, cmd_frame;              /* the script's command under way, -1 none */
    /* the pictures */
    int fresh;                          /* pictures still to be sent though nothing moves */
    struct { u32 frame; int at; } shown[BEHIND + 1];
    struct { double id; int wait; } owes[32];
    int owes_n;
} g_s;

/* ------------------------------------------------------------------ */
/* The command line                                                    */
/* ------------------------------------------------------------------ */

static int  serve_frame(void);
static int  serve_tick(int busy);
static void serve_command(u32 at, int op);
static void serve_sound(u32 id);
static void serve_drawn(int ticks);

int boot_serve_arg(int argc, char **argv, int *i)
{
    const char *a = argv[*i];

    if (!g_s.on) {
        return 0;
    }
    if (strcmp(a, "--preview-sound") == 0) {
        return 1;
    }
    if ((strcmp(a, "--preview-serve") == 0 || strcmp(a, "--preview-size") == 0 || strcmp(a, "--mod") == 0) && *i + 1 < argc) {
        ++*i;
        return 1;
    }
    return 0;
}

void boot_serve_args(int argc, char **argv)
{
    const char *name = NULL;
    int i;

    for (i = 1; i + 1 < argc; i++) {
        name = strcmp(argv[i], "--preview-serve") == 0 ? argv[i + 1] : name;
    }
    if (name == NULL || g_s.on) {
        return;
    }
    if (preview_start(name) != 0) {
        fprintf(stderr, "eidos: --preview-serve: %s: not a name for the memory, or in use\n", name);
        exit(2);
    }
    {
        static const BwPreviewServe k_serve = { serve_frame, serve_tick, serve_command, serve_sound, serve_drawn };

        bw_preview_set_serve(&k_serve);
    }
    g_s.on = 1;
    g_s.w = 960;
    g_s.h = 540;
    g_s.speed = 1.0f;
    g_s.seek = -1;
    g_s.cmd_at = -1;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--preview-sound") == 0) {
            g_s.sound = 1;
        } else if (strcmp(argv[i], "--preview-size") == 0 && i + 1 < argc) {
            int w = 0, h = 0;

            if (sscanf(argv[++i], "%dx%d", &w, &h) == 2 && w >= 64 && h >= 64 && w <= 1920 && h <= 1080) {
                g_s.w = w;
                g_s.h = h;
            }
        } else if (strcmp(argv[i], "--mod") == 0 && i + 1 < argc) {
            const size_t n = strlen(g_s.mods);

            snprintf(g_s.mods + n, sizeof g_s.mods - n, "%s%s", n != 0u ? ";" : "", argv[++i]);
        }
    }
    g_boot_only_mod = g_s.mods;         /* (none: an empty list, not the profile's) */
    boot_setenv("EIDOS_WINDOW_HIDDEN", "1");
    if (!g_s.sound) {
        boot_setenv("EIDOS_NO_AUDIO", "1");
    }
}

static void copy_file(const char *from, const char *to)
{
    FILE *in = bw_fopen_utf8(from, "rb"), *out = in != NULL ? bw_fopen_utf8(to, "wb") : NULL;
    char buf[4096];
    size_t n;

    while (out != NULL && (n = fread(buf, 1, sizeof buf, in)) > 0u) {
        (void)fwrite(buf, 1, n, out);
    }
    if (in != NULL) {
        fclose(in);
    }
    if (out != NULL) {
        fclose(out);
    }
}

/* The run's own folder for saves and settings: the profile is read and never
 * written. */
void boot_serve_setup(void)
{
    const char *settings = getenv("EIDOS_SETTINGS");
    const char *tmp = getenv("TEMP") != NULL ? getenv("TEMP") : getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp";
    char dir[1024], to[1200];

    if (!g_s.on) {
        return;
    }
    snprintf(dir, sizeof dir, "%s/eidos-preview/serve", tmp);
    snprintf(to, sizeof to, "%s/saves", dir);
    (void)bw_plat_mkdirs(to);
    boot_setenv("BW_SAVE_DIR", to);
    snprintf(to, sizeof to, "%s/settings.ini", dir);
    if (settings != NULL) {
        copy_file(settings, to);
    }
    boot_setenv("EIDOS_SETTINGS", to);
    eidos_settings_set_path(to);
}

/* ------------------------------------------------------------------ */
/* JSON: one flat object a line                                        */
/* ------------------------------------------------------------------ */

static const char *j_space(const char *s)
{
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    return s;
}

/* Past one value, NULL when it is none. */
static const char *j_skip(const char *s)
{
    int depth = 0;

    do {
        s = j_space(s);
        if (*s == '"') {
            for (s++; *s != '"'; s++) {
                if (*s == '\\') {
                    s++;
                }
                if (*s == '\0') {
                    return NULL;
                }
            }
            s++;
        } else if (*s == '[' || *s == '{') {
            depth++;
            s++;
        } else if (*s == ']' || *s == '}') {
            depth--;
            s++;
        } else if (*s == '\0') {
            return NULL;
        } else if (depth > 0 && (*s == ',' || *s == ':')) {
            s++;
        } else {
            while (*s != '\0' && strchr(",:]} \t", *s) == NULL) {
                s++;
            }
        }
    } while (depth > 0);
    return s;
}

/* The value of a key of the line's object, NULL when it has none. */
static const char *j_get(const char *line, const char *key)
{
    const size_t n = strlen(key);
    const char *s = j_space(line);

    if (*s != '{') {
        return NULL;
    }
    s = j_space(s + 1);
    while (*s == '"') {
        const char *k = s + 1, *v;

        s = j_skip(s);
        if (s == NULL || *(s = j_space(s)) != ':') {
            return NULL;
        }
        v = j_space(s + 1);
        if (strncmp(k, key, n) == 0 && k[n] == '"') {
            return v;
        }
        s = j_skip(v);
        if (s == NULL) {
            return NULL;
        }
        s = j_space(s);
        if (*s != ',') {
            return NULL;
        }
        s = j_space(s + 1);
    }
    return NULL;
}

static int j_num(const char *line, const char *key, double *out)
{
    const char *v = j_get(line, key);
    char *end;
    double d;

    if (v == NULL) {
        return 0;
    }
    if (strncmp(v, "true", 4) == 0 || strncmp(v, "false", 5) == 0) {
        *out = v[0] == 't';
        return 1;
    }
    d = strtod(v, &end);
    if (end == v || !isfinite(d) || fabs(d) > 1e9) {
        return 0;
    }
    *out = d;
    return 1;
}

static int j_int(const char *line, const char *key, int *out)
{
    double d;

    if (!j_num(line, key, &d)) {
        return 0;
    }
    *out = (int)d;
    return 1;
}

/* A short text without escapes. */
static int j_text(const char *line, const char *key, char *out, size_t cap)
{
    const char *v = j_get(line, key);
    size_t n = 0;

    if (v == NULL || *v != '"') {
        return 0;
    }
    for (v++; *v != '"' && *v != '\0' && *v != '\\' && n + 1u < cap; v++) {
        out[n++] = *v;
    }
    out[n] = '\0';
    return 1;
}

static int b64(char c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
           : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
}

/* The bytes of a base64 text, malloc'd; NULL: it is none. */
static u8 *j_bytes(const char *v, u32 *size)
{
    const char *s;
    u8 *out;
    u32 n = 0, bits = 0, have = 0;

    if (*v++ != '"') {
        return NULL;
    }
    for (s = v; *s != '"' && *s != '\0'; s++) {
    }
    out = (u8 *)malloc((size_t)(s - v) + 1u);
    for (; out != NULL && v < s && *v != '='; v++) {
        const int c = b64(*v);

        if (c < 0) {
            free(out);
            return NULL;
        }
        bits = bits << 6 | (u32)c;
        have += 6u;
        if (have >= 8u) {
            have -= 8u;
            out[n++] = (u8)(bits >> have);
        }
    }
    *size = n;
    return out;
}

/* ------------------------------------------------------------------ */
/* What goes out                                                       */
/* ------------------------------------------------------------------ */

static void answer_no(double id, const char *why)
{
    char line[600], text[400];
    size_t n = 0;

    for (; *why != '\0' && n + 2u < sizeof text; why++) {
        if (*why == '"' || *why == '\\') {
            text[n++] = '\\';
        }
        text[n++] = (unsigned char)*why < 0x20u ? ' ' : *why;
    }
    text[n] = '\0';
    snprintf(line, sizeof line, "{\"id\":%.0f,\"ok\":false,\"error\":\"%s\"}", id, text);
    preview_say(line);
}

/* Yes, once the picture with the change is in the memory. */
static void answer_yes(double id)
{
    char line[80];

    if (g_s.owes_n < (int)(sizeof g_s.owes / sizeof g_s.owes[0])) {
        g_s.owes[g_s.owes_n].id = id;
        g_s.owes[g_s.owes_n++].wait = BEHIND;
        g_s.fresh = BEHIND + 1;
        return;
    }
    snprintf(line, sizeof line, "{\"id\":%.0f,\"ok\":true}", id);
    preview_say(line);
}

static void command_over(int end)
{
    char line[120];

    if (g_s.cmd_at >= 0) {
        snprintf(line, sizeof line, "{\"event\":\"command\",\"at\":%d,\"frame\":%d,\"end\":%d}", g_s.cmd_at, g_s.cmd_frame, end);
        preview_say(line);
    }
    g_s.cmd_at = -1;
}

static void serve_command(u32 at, int op)
{
    const int now = g_s.at + 1;         /* (the tick being made) */

    (void)op;
    command_over(now);
    g_s.cmd_at = (int)at;
    g_s.cmd_frame = now;
}

static void serve_sound(u32 id)
{
    char line[80];

    snprintf(line, sizeof line, "{\"event\":\"sound\",\"id\":%u,\"frame\":%d}", (unsigned)id, g_s.at + 1);
    preview_say(line);
}

/* ------------------------------------------------------------------ */
/* The commands                                                        */
/* ------------------------------------------------------------------ */

#define COMMANDS "\"play\",\"pause\",\"resume\",\"step\",\"seek\",\"loop\",\"speed\",\"scene\",\"pokemon\",\"format\",\"camera\",\"show\",\"reload\",\"size\",\"stop\",\"quit\""

static void play_begins(void)
{
    g_s.playing = 1;
    g_s.at = -1;
    g_s.cmd_at = -1;
    g_s.owed = 0.0f;
}

static int do_play(const char *line, char *why, int cap)
{
    const char *v = j_get(line, "script");
    int move = 1, variant = 0, from = 0, r;
    u8 *script = NULL;
    u32 size = 0;

    if (!j_int(line, "move", &move) && v == NULL) {
        snprintf(why, (size_t)cap, "play needs a move or a script");
        return -1;
    }
    (void)j_int(line, "variant", &variant);
    (void)j_int(line, "from", &from);
    if (v != NULL && (script = j_bytes(v, &size)) == NULL) {
        snprintf(why, (size_t)cap, "the script is not base64");
        return -1;
    }
    r = bw_preview_play((u32)(move > 0 ? move : 0), (u32)(variant > 0 ? variant : 0), from == 1, script, size, why, cap);
    free(script);
    if (r == 0) {
        play_begins();
        g_s.paused = 0;
        g_s.seek = -1;
    }
    return r;
}

static int do_scene(const char *line, char *why, int cap)
{
    BwPreviewScene to = g_s.scene;
    double d;
    int r, n;

    if (j_int(line, "zone", &n)) {
        to.placed = 0;
        to.zone = n;
    }
    if (j_num(line, "x", &d)) {
        to.x = (float)d;
        to.placed = 1;
    }
    if (j_num(line, "z", &d)) {
        to.z = (float)d;
        to.placed = 1;
    }
    (void)j_int(line, "facing", &to.facing);
    (void)j_int(line, "season", &to.season);
    (void)j_int(line, "weather", &to.weather);
    if (j_num(line, "hour", &d)) {
        to.hour = (int)d;
        to.minute = (int)((d - floor(d)) * 60.0);
    }
    {
        char word[64];

        if (j_text(line, "view", word, sizeof word)) {
            if (strcmp(word, "map") != 0 && strcmp(word, "original") != 0) {
                snprintf(why, (size_t)cap, "view is \"map\" or \"original\"");
                return -1;
            }
            to.plain = word[0] == 'o';
        }
        if (j_text(line, "terrain", word, sizeof word)) {
            n = bw_tt_named(word, strlen(word));
            if (n < 0) {
                snprintf(why, (size_t)cap, "terrain is \"none\", \"misty\", \"grassy\", \"electric\", \"psychic\" or a name of a "
                         "mod's terrains.txt");
                return -1;
            }
            to.terrain = n;
        } else {
            (void)j_int(line, "terrain", &to.terrain);
        }
        if (j_text(line, "weather", word, sizeof word)) {
            n = bw_bw_named(word, strlen(word));
            if (n < 0) {
                snprintf(why, (size_t)cap, "weather is \"none\", \"sun\", \"rain\", \"hail\", \"sand\" or a name of a mod's "
                         "weathers.txt");
                return -1;
            }
            to.weather = (int)bw_bw_base((u32)n);       /* (it looks like the one it counts as) */
        }
        (void)j_int(line, "background", &to.background);
        (void)j_int(line, "scroll_x", &to.scroll[0]);
        (void)j_int(line, "scroll_y", &to.scroll[1]);
    }
    if (to.terrain < 0 || (to.terrain > 4 && bw_tt_get(to.terrain) == NULL) || to.background < -1 || to.scroll[0] < -120 || to.scroll[0] > 120 || to.scroll[1] < -120
        || to.scroll[1] > 120) {
        snprintf(why, (size_t)cap, "a number is out of its range");
        return -1;
    }
    if (to.zone < 0 || to.season < 0 || to.season > 3 || to.hour < 0 || to.hour > 23 || to.weather < 0 || to.weather > 4
        || to.facing < 0 || to.facing > 3) {
        snprintf(why, (size_t)cap, "a number is out of its range");
        return -1;
    }
    r = bw_preview_scene_set(&to, why, cap);
    if (r == 0) {
        g_s.scene = to;
        g_s.playing = 0;
    }
    return r;
}

static int do_pokemon(const char *line, char *why, int cap)
{
    BwPreviewScene to = g_s.scene;
    BwPreviewMon *m;
    int side = 0, place = 0, n, r;
    double d;

    (void)j_int(line, "side", &side);
    (void)j_int(line, "place", &place);
    if (side < 0 || side > 1 || place < 0 || place >= BW_PREVIEW_MONS) {
        snprintf(why, (size_t)cap, "side and place are 0 or 1");
        return -1;
    }
    m = &to.mon[side][place];
    if (j_int(line, "species", &n)) {
        m->species = (u16)n;
        m->form = 0;
    }
    if (j_int(line, "form", &n)) {
        m->form = (u8)n;
    }
    if (j_int(line, "shiny", &n)) {
        m->shiny = n != 0;
    }
    if (j_int(line, "gender", &n)) {
        m->gender = (u8)(n == 0 || n == 1 ? n : 2);
    }
    if (j_int(line, "substitute", &n)) {
        m->substitute = n != 0;
    }
    if (j_num(line, "hp", &d)) {
        m->hp = d < 0.0 ? 0.0f : d > 1.0 ? 1.0f : (float)d;
    }
    r = bw_preview_scene_set(&to, why, cap);
    if (r == 0) {
        g_s.scene = to;
        g_s.playing = 0;
    }
    return r;
}

static int do_camera(const char *line, char *why, int cap)
{
    static const float k_rest[7] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    static const char *const k_name[4] = { "yaw", "pitch", "distance", "fov" };
    float to[7];
    const char *v;
    double d;
    int i, n = 0;

    if (j_int(line, "reset", &n) && n != 0) {
        memcpy(g_s.camera, k_rest, sizeof g_s.camera);
        bw_preview_camera(NULL);
        return 0;
    }
    memcpy(to, g_s.camera[2] > 0.0f ? g_s.camera : k_rest, sizeof to);
    for (i = 0; i < 4; i++) {
        if (j_num(line, k_name[i], &d)) {
            to[i] = (float)d;
        }
    }
    v = j_get(line, "target");
    if (v != NULL && *v == '[') {
        for (i = 0, v++; i < 3; i++) {
            char *end;

            const char *at = v;

            d = strtod(at, &end);
            v = j_space(end);
            if (end == at || !isfinite(d) || *v != (i < 2 ? ',' : ']')) {
                snprintf(why, (size_t)cap, "target is three numbers");
                return -1;
            }
            to[4 + i] = (float)d;
            v++;
        }
    } else if (v != NULL) {
        snprintf(why, (size_t)cap, "target is three numbers");
        return -1;
    }
    if (fabsf(to[0]) > 360.0f || fabsf(to[1]) > 90.0f || to[2] < 0.1f || to[2] > 10.0f || (to[3] != 0.0f && (to[3] < 5.0f || to[3] > 120.0f))
        || fabsf(to[4]) > 100.0f || fabsf(to[5]) > 100.0f || fabsf(to[6]) > 100.0f) {
        snprintf(why, (size_t)cap, "a number is out of its range");
        return -1;
    }
    memcpy(g_s.camera, to, sizeof to);
    bw_preview_camera(to);
    return 0;
}

static int do_show(const char *line)
{
    (void)j_int(line, "plates", &g_s.show.plates);
    (void)j_int(line, "messages", &g_s.show.messages);
    (void)j_int(line, "shadows", &g_s.show.shadows);
    (void)j_int(line, "anchors", &g_s.show.anchors);
    bw_preview_show_set(&g_s.show);
    return 0;
}

/* The archive of a file of a mod, "a/0/2/9/12.bin" to "a/0/2/9"; 0: it is no member of one. */
static int archive_of(const char *file, char out[8])
{
    int i;

    for (i = 0; i < 7; i++) {
        if (i == 0 ? file[i] != 'a' : i % 2 != 0 ? file[i] != '/' : file[i] < '0' || file[i] > '9') {
            return 0;
        }
        out[i] = file[i];
    }
    out[7] = '\0';
    return file[7] == '\0' || file[7] == '/';
}

static int do_reload(const char *line, char *why, int cap)
{
    enum { MOST = 64 };
    char name[MOST][8], file[260];
    const char *list[MOST], *v = j_get(line, "files");
    int n = 0, i;

    if (v == NULL || *v != '[') {
        snprintf(why, (size_t)cap, "reload needs the list of files");
        return -1;
    }
    for (v = j_space(v + 1); *v == '"'; v = j_space(v + 1)) {
        size_t k = 0;

        for (v++; *v != '"' && *v != '\0'; v++) {
            if (k + 1u < sizeof file) {
                file[k++] = *v == '\\' ? '/' : *v;
            }
        }
        file[k] = '\0';
        if (!archive_of(file, name[n])) {
            snprintf(why, (size_t)cap, "%s: read at the start only: start again", file);
            return -1;
        }
        for (i = 0; i < n && strcmp(name[i], name[n]) != 0; i++) {
        }
        if (i == n) {
            list[n] = name[n];
            if (++n == MOST) {
                snprintf(why, (size_t)cap, "too many archives at once");
                return -1;
            }
        }
        v = *v == '"' ? j_space(v + 1) : v;
        if (*v != ',') {
            break;
        }
    }
    if (*v != ']' || n == 0) {
        snprintf(why, (size_t)cap, "reload needs the list of files");
        return -1;
    }
    bw_preview_reload(list, n);
    g_s.playing = 0;
    return 0;
}

static int do_seek(const char *line, char *why, int cap)
{
    int f = 0;

    if (!j_int(line, "frame", &f) || f < 0 || f > SEEK_MAX) {
        snprintf(why, (size_t)cap, "seek needs a frame");
        return -1;
    }
    if (!g_s.playing || f < g_s.at) {
        bw_preview_again();
        play_begins();
    }
    g_s.paused = 1;
    g_s.step = 0;
    g_s.seek = f;
    return 0;
}

static void command(const char *line)
{
    char what[24] = "", text[24], why[200] = "";
    double id = 0.0, d;
    int r = 0, n;

    (void)j_num(line, "id", &id);
    if (!j_text(line, "do", what, sizeof what)) {
        answer_no(id, "not a command");
        return;
    }
    if (strcmp(what, "play") == 0) {
        r = do_play(line, why, (int)sizeof why);
    } else if (strcmp(what, "pause") == 0) {
        g_s.paused = 1;
    } else if (strcmp(what, "resume") == 0) {
        g_s.paused = 0;
        g_s.step = 0;
    } else if (strcmp(what, "stop") == 0) {
        bw_preview_halt();
        g_s.playing = 0;
        g_s.paused = 0;
    } else if (strcmp(what, "step") == 0) {
        n = 1;
        (void)j_int(line, "n", &n);
        g_s.step += n > 0 && n <= SEEK_MAX ? n : 0;
    } else if (strcmp(what, "seek") == 0) {
        r = do_seek(line, why, (int)sizeof why);
    } else if (strcmp(what, "loop") == 0) {
        n = 1;
        (void)j_int(line, "on", &n);
        g_s.loop = n != 0;
        g_s.from = g_s.to = 0;
        (void)j_int(line, "from", &g_s.from);
        (void)j_int(line, "to", &g_s.to);
        g_s.from = g_s.from < 0 || g_s.from > SEEK_MAX ? 0 : g_s.from;
        g_s.to = g_s.to <= g_s.from ? 0 : g_s.to;
    } else if (strcmp(what, "speed") == 0) {
        if (j_num(line, "value", &d) && d >= 0.05 && d <= 1.0) {
            g_s.speed = (float)d;
        } else {
            r = -1;
            snprintf(why, sizeof why, "the speed is over 0 to 1");
        }
    } else if (strcmp(what, "scene") == 0) {
        r = do_scene(line, why, (int)sizeof why);
    } else if (strcmp(what, "pokemon") == 0) {
        r = do_pokemon(line, why, (int)sizeof why);
    } else if (strcmp(what, "format") == 0) {
        BwPreviewScene to = g_s.scene;

        (void)j_text(line, "value", text, sizeof text);
        to.doubles = strcmp(text, "double") == 0;
        r = bw_preview_scene_set(&to, why, (int)sizeof why);
        if (r == 0) {
            g_s.scene = to;
            g_s.playing = 0;
        }
    } else if (strcmp(what, "camera") == 0) {
        r = do_camera(line, why, (int)sizeof why);
    } else if (strcmp(what, "show") == 0) {
        r = do_show(line);
    } else if (strcmp(what, "reload") == 0) {
        r = do_reload(line, why, (int)sizeof why);
    } else if (strcmp(what, "size") == 0) {
        int w = 0, h = 0;

        if (j_int(line, "width", &w) && j_int(line, "height", &h) && w >= 64 && h >= 64 && w <= 1920 && h <= 1080) {
            g_s.w = w;
            g_s.h = h;
        } else {
            r = -1;
            snprintf(why, sizeof why, "the size is 64 to 1920 by 64 to 1080");
        }
    } else if (strcmp(what, "quit") == 0) {
        exit(0);
    } else {
        r = -1;
        snprintf(why, sizeof why, "this build has no such command");
    }
    if (r != 0) {
        answer_no(id, why);
    } else {
        answer_yes(id);
    }
}

/* ------------------------------------------------------------------ */
/* The frames                                                          */
/* ------------------------------------------------------------------ */

static void first_scene(void)
{
    BwPreviewScene *s = &g_s.scene;
    char why[200] = "";

    memset(s, 0, sizeof *s);
    s->zone = BW_PREVIEW_FIRST_ZONE;
    s->hour = 12;
    s->background = -1;
    s->mon[0][0].species = 25;
    s->mon[1][0].species = 504;
    s->mon[0][1].species = 501;
    s->mon[1][1].species = 519;
    s->mon[0][0].hp = s->mon[1][0].hp = s->mon[0][1].hp = s->mon[1][1].hp = 1.0f;
    s->mon[0][0].gender = s->mon[1][0].gender = s->mon[0][1].gender = s->mon[1][1].gender = 2;
    g_s.show.shadows = 1;
    bw_preview_show_set(&g_s.show);
    if (bw_preview_scene_set(s, why, (int)sizeof why) != 0) {
        fprintf(stderr, "eidos: --preview-serve: %s\n", why);
        exit(3);
    }
}

static int serve_frame(void)
{
    static char *line;
    static unsigned cap;
    int n, i, ticks;

    if (!g_s.stands) {
        g_s.stands = 1;
        first_scene();
    }
    if (g_s.again) {
        g_s.again = 0;
        bw_preview_again();
        play_begins();
        g_s.seek = g_s.from > 0 ? g_s.from : -1;
    }
    while (g_s.said_ready && (n = preview_take(line, cap)) != 0) {
        if (n < 0) {
            exit(0);                    /* (kenon is gone) */
        }
        if ((unsigned)n >= cap) {
            char *more = (char *)realloc(line, (size_t)n + 1u);

            if (more == NULL) {
                break;
            }
            line = more;
            cap = (unsigned)n + 1u;
            continue;
        }
        command(line);
        if (g_s.owes_n >= 16) {
            break;
        }
    }
    if (g_s.seek >= 0 && g_s.playing) {
        ticks = g_s.seek - g_s.at;
        if (ticks <= 0) {
            g_s.seek = -1;
            ticks = 0;
        }
    } else if (g_s.paused) {
        ticks = g_s.step;
        g_s.step = 0;
    } else {
        g_s.owed += g_s.speed;
        ticks = (int)g_s.owed;
        g_s.owed -= (float)ticks;
    }
    for (i = BEHIND; i > 0; i--) {
        g_s.shown[i] = g_s.shown[i - 1];
    }
    return ticks;
}

static int serve_tick(int busy)
{
    char line[80];

    if (!g_s.playing) {
        return 1;
    }
    g_s.at++;
    if (!busy) {
        command_over(g_s.at);
        snprintf(line, sizeof line, "{\"event\":\"ended\",\"frames\":%d}", g_s.at);
        preview_say(line);
        g_s.playing = 0;
        g_s.seek = -1;
        g_s.again = g_s.loop && !g_s.paused;
        return 0;
    }
    if (g_s.seek >= 0 && g_s.at >= g_s.seek) {
        g_s.seek = -1;
        return 0;
    }
    if (g_s.loop && !g_s.paused && g_s.to > 0 && g_s.at >= g_s.to) {
        g_s.again = 1;
        return 0;
    }
    return 1;
}

/* The frame's ticks are made and it is drawn (stubs/ov/patch_ov094_btlv_effect_main.c). */
static void serve_drawn(int ticks)
{
    g_s.shown[0].frame = g_s.playing ? (u32)(g_s.at < 0 ? 0 : g_s.at) : NO_FRAME;
    g_s.shown[0].at = g_s.playing ? g_s.cmd_at : -1;
    if (ticks > 0) {
        g_s.fresh = BEHIND + 1;
    }
}

/* ------------------------------------------------------------------ */
/* The pictures (engine/platform/plat_embed.c)                         */
/* ------------------------------------------------------------------ */

void boot_serve_size(int *w, int *h)
{
    *w = g_s.w;
    *h = g_s.h;
}

void boot_serve_picture(const unsigned char *rgb, int w, int h)
{
    static u32 last = NO_FRAME;
    char line[120];
    int i, k = 0;

    if (!g_s.stands || !bw_preview_up() || g_s.fresh <= 0 || w != g_s.w || h != g_s.h) {
        return;
    }
    g_s.fresh--;
    if (!g_s.said_ready) {
        static int wait = BEHIND + 1;

        if (wait-- > 0) {
            g_s.fresh++;
            return;
        }
    }
    preview_picture(rgb, (unsigned)w, (unsigned)h, g_s.shown[BEHIND].frame);
    if (!g_s.said_ready) {
        g_s.said_ready = 1;
        preview_say("{\"event\":\"ready\",\"version\":1,\"commands\":[" COMMANDS "]}");
    }
    if (g_s.shown[BEHIND].frame != NO_FRAME && g_s.shown[BEHIND].frame != last) {
        snprintf(line, sizeof line, "{\"event\":\"frame\",\"n\":%u,\"at\":%d}", (unsigned)g_s.shown[BEHIND].frame, g_s.shown[BEHIND].at);
        preview_say(line);
    }
    last = g_s.shown[BEHIND].frame;
    for (i = 0; i < g_s.owes_n; i++) {
        if (g_s.owes[i].wait-- <= 0) {
            snprintf(line, sizeof line, "{\"id\":%.0f,\"ok\":true}", g_s.owes[i].id);
            preview_say(line);
        } else {
            g_s.owes[k++] = g_s.owes[i];
        }
    }
    g_s.owes_n = k;
}
