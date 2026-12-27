/*
 * sdk/scene_walks.c -- the scenes changed for wide screens (issue #66,
 * docs/scene-walks.md).
 *
 * The game's scenes add, move and remove characters just outside the DS
 * screen.  A wide screen shows those places, so characters pop in, stand
 * still or vanish in view.  The changes, set by eye in the scene editor
 * (tools/scene-editor), are a table (engine/world/scene_walks.tsv) of what
 * to do differently at single commands of the game's scripts; this file
 * does them while the scripts run.  It acts in the one-screen layout only;
 * with two screens, or where a script file is not the one the table was
 * made for, the game's own commands run.
 *
 * A row names the script file, the command's place in it, the character and
 * the tile it stands on.  The kinds:
 *
 *   w  another way: the list's steps are replaced, its waits, marks and
 *      turns stay
 *   g  after its last step it walks on, to the edge of the screen (l, at
 *      its end it is gone), into a door (d), to another's place (j) or to
 *      where a command moves it (J)
 *   d  the same for a character that has no walk before its removal
 *   p  its removal and another's arrival are one walk
 *   t  its removal and one that stands there are one walk
 *   e  an arrival walks in from off screen as it appears
 *   a  an arrival comes in with its own first walk, from off screen
 *   f  an arrival is not seen before it flies
 *   i  a move into view is a walk in
 *   j  a move is walked
 *   s  a character stands elsewhere from the start
 *
 * Nobody whom a scene adds is on the map before the scene starts: the player
 * can walk up to any such place, finds people the game does not have there
 * yet, cannot talk to them, and they stand in the way (Route 3).  Nor does
 * one stand in view and wait for the scene to get to it: the DS shows it for
 * the first time as it walks, and so does an "a" row, whatever the screen's
 * width is by then.  It waits at the far end of its way, out of view.
 *
 * The script itself is not held up by a walk that only leaves: its wait
 * ends when the game's own steps are done.  A character that walks on after
 * the script removed it is not written into a save.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WEAK __attribute__((weak))

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

static const char k_builtin[] =
#include "../engine/world/scene_walks_tsv.inc"
    ;

/* ---- the game's ------------------------------------------------------ */

typedef struct SceneVm {                /* src/game/arm9/script_vm_types.h, as in stubs/reimpl_vm_control.c */
    struct {
        u16 stack_cap, ring_cap;
        int (*const *cmds)(struct SceneVm *vm, void *user);
        u32 cmd_count;
    } params;
    u8 depth, state, cmp_flag, pad_0f;
    int (*wait)(struct SceneVm *vm, void *user);
    u8 *pc;
    void *stack;
    void *ring;
    void *user;
    void *hook;
    void *hook_arg;
    void *data;
} SceneVm;

typedef struct { int x, y, z; } Vec;

extern int   eidos_ui_enabled(void) WEAK;
extern void  g3d_mtx_view_scale(int *kx, int *ky) WEAK;
extern int   g3d_mtx_view_shift(void) WEAK;
extern void *GAMESYSTEM_GetGameData(const void *gameSystem) WEAK;
extern void *GAME_DATA_GetEventWork(const void *gameData) WEAK;
extern u16  *ZONEDATA_GetEventWorkAddress(void *eventWork, u32 id) WEAK;
extern void  GFL_USE_PlaySeDefaultVolume(u32 se) WEAK;
extern u16   ov010_SCRIPT_WORK_ReadWorkValue(void *vm, void *cmdWork) WEAK;
extern void *ov010_SCRCMD_WORK_GetMmdlSys(void *cmdWork) WEAK;
extern void *ov010_SCRCMD_WORK_GetScriptWork(void *cmdWork) WEAK;
extern int   ov010_SCRIPT_WORK_SetWorkValue(void *work, u32 id, int value) WEAK;
extern u32   ov010_SCRCMD_WORK_CheckAnimeTasks(void *cmdWork) WEAK;
extern void *ov010_FLDMMDL_SysSearchObjId(void *sys, u32 objId) WEAK;
extern void  ov010_FLDMMDL_DeleteMmdl(void *mmdl) WEAK;
extern int   ov010_FLDMMDL_CheckPossibleAcmd(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_SetAcmd(void *mmdl, u16 code) WEAK;
extern int   ov010_FLDMMDL_CheckEndAcmd(void *mmdl) WEAK;
extern int   ov010_FLDMMDL_EndAcmd(void *mmdl) WEAK;
extern u32   ov010_FLDMMDL_CheckMoveBit(void *mmdl, u32 bit) WEAK;
extern u16   ov010_FLDMMDL_GetZoneId(void *mmdl) WEAK;
extern u16   ov010_FLDMMDL_GetDirDisp(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_SetDirDisp(void *mmdl, int dir) WEAK;
extern short ov010_FLDMMDL_GetGridNowX(void *mmdl) WEAK;
extern short ov010_FLDMMDL_GetGridNowY(void *mmdl) WEAK;
extern short ov010_FLDMMDL_GetGridNowZ(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_GetPos(const void *mmdl, Vec *out) WEAK;
extern void  ov010_FLDMMDL_SetStatusBitVanish(void *mmdl, int flag) WEAK;
extern void  ov010_FLDMMDL_UpdateDraw(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_SetMoveBitAttrEffectOff(void *mmdl, int flag) WEAK;
extern void  ov010_FLDMMDL_InitGridPosition(void *mmdl, u32 x, u32 y, u32 z, u16 dir) WEAK;
extern int   ov010_FLDMMDL_MOVE_UpdateHeight(void *mmdl) WEAK;
extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) WEAK;
extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern int   ov021_FIELDMAP_IsReady(void *fieldMap) WEAK;
extern u16   ov021_FIELDMAP_GetHeapId(void *fieldMap) WEAK;
extern void *ARC_UTIL_LoadMember(int archive, int member, int decompress, int heapId) WEAK;
extern u32   GFL_HEAP_Free(void *memory) WEAK;

/* the game's names with no short prefix, as they read below */
#define Search          ov010_FLDMMDL_SysSearchObjId
#define GridX           ov010_FLDMMDL_GetGridNowX
#define GridY           ov010_FLDMMDL_GetGridNowY
#define GridZ           ov010_FLDMMDL_GetGridNowZ

enum { OP_ANIME = 100, OP_ANIME_WAIT = 101, OP_ADD = 105, OP_ADD_OWN = 107, OP_DELETE = 108, OP_PLACE = 109,
       OP_BATTLE = 133, OP_BATTLE_TWO = 134, OP_WON = 141, OP_BATTLE_MON = 148, OP_WON_B = 379 };
#define FIELD_COMMANDS 609
#define SE_DOOR        1369
#define SCRIPT_FILES   0x39             /* the archive of the script files (SCRIPT_SYS_LoadScriptFile) */
#define BIT_FLIGHT     0x8000u          /* set while a recorded flight runs (SCRCMD_MMDL_ICA_Start) */

/* ---- the table ------------------------------------------------------- */

#define PTS 32
typedef struct Row {
    char kind, how;                     /* how: what a walk leads to (l L d j J) */
    int file, off, obj, x, z, off2, obj2, up, steps, hold, with, zone, work, val, sx, sz;
    int npts;
    short pts[PTS][2];
} Row;

typedef struct File { int id, len; u32 crc; } File;
typedef struct Code { signed char dx, dz; short frames; } Code;

static Row *g_row;
static File *g_file;
static int g_nrow, g_nfile, g_read, g_trace = -1;
static int g_on;                        /* the one-screen layout is on */
static Code g_code[512];                /* what a movement command moves by and how long it takes */

static void trace(const char *fmt, int a, int b, int c, int d, int e)
{
    if (g_trace < 0) {
        g_trace = getenv("EIDOS_SCENE_TRACE") != NULL;
    }
    if (g_trace) {
        fprintf(stderr, "scene: ");
        fprintf(stderr, fmt, a, b, c, d, e);
        fprintf(stderr, "\n");
        fflush(stderr);
    }
}

static int points(const char *s, short out[][2])
{
    int n = 0, x, z;

    while (s != NULL && *s != '\0' && n < PTS && sscanf(s, "%d,%d", &x, &z) == 2) {
        out[n][0] = (short)x;
        out[n++][1] = (short)z;
        s = strchr(s, ';');
        s = s != NULL ? s + 1 : NULL;
    }
    return n;
}

static void read_line(char *line)
{
    char *f[16];
    int n = 0, k;
    Row r;

    for (f[n++] = line; n < 16 && (line = strchr(line, '\t')) != NULL; ) {
        *line++ = '\0';
        f[n++] = line;
    }
    for (k = n; k < 16; k++) {
        f[k] = (char *)"";
    }
    memset(&r, 0, sizeof r);
    r.kind = f[0][0];
    r.file = atoi(f[1]);
    if (r.kind == 'M') {
        for (k = 1; k < n; k++) {
            int c, dx, dz, t;

            if (sscanf(f[k], "%d:%d:%d:%d", &c, &dx, &dz, &t) == 4 && c >= 0 && c < 512) {
                g_code[c].dx = (signed char)dx;
                g_code[c].dz = (signed char)dz;
                g_code[c].frames = (short)t;
            }
        }
        return;
    }
    if (r.kind == 'F') {
        File *v = (File *)realloc(g_file, (size_t)(g_nfile + 1) * sizeof *v);

        if (v != NULL) {
            g_file = v;
            v[g_nfile].id = r.file;
            v[g_nfile].len = atoi(f[2]);
            v[g_nfile++].crc = (u32)strtoul(f[3], NULL, 16);
        }
        return;
    }
    if (r.kind == 's' || r.kind == 't') {
        r.zone = atoi(f[2]);
        memmove(&f[2], &f[3], 13 * sizeof f[0]);
    }
    r.off = atoi(f[2]);
    r.obj = atoi(f[3]);
    switch (r.kind) {
    case 'w':
    case 'j':
        r.x = atoi(f[4]);
        r.z = atoi(f[5]);
        r.up = atoi(f[6]);
        r.npts = points(f[7], r.pts);
        break;
    case 'g':
        r.x = atoi(f[4]);
        r.z = atoi(f[5]);
        r.off2 = atoi(f[6]);
        r.how = f[7][0];
        r.up = atoi(f[8]);
        r.steps = atoi(f[9]);
        r.npts = points(f[10], r.pts);
        break;
    case 'd':
        r.x = atoi(f[4]);
        r.z = atoi(f[5]);
        r.how = f[6][0];
        r.up = atoi(f[7]);
        r.npts = points(f[8], r.pts);
        break;
    case 'p':
        r.off2 = atoi(f[4]);
        r.obj2 = atoi(f[5]);
        break;
    case 't':
        r.obj2 = atoi(f[4]);
        r.work = atoi(f[5]);
        r.val = atoi(f[6]);
        break;
    case 'e':
        r.x = atoi(f[4]);
        r.z = atoi(f[5]);
        r.up = atoi(f[6]);
        r.hold = atoi(f[7]);
        r.npts = points(f[8], r.pts);
        break;
    case 'a':                           /* (off: its first walk; off2: the command that adds it) */
        r.x = atoi(f[4]);
        r.z = atoi(f[5]);
        r.up = atoi(f[6]);
        r.with = atoi(f[7]);
        r.hold = atoi(f[8]);
        r.off2 = atoi(f[9]);
        r.npts = points(f[10], r.pts);
        break;
    case 'f':
        break;
    case 'i':
        r.up = atoi(f[4]);
        r.npts = points(f[5], r.pts);
        break;
    case 's':
        r.obj = atoi(f[2]);
        r.x = atoi(f[3]);
        r.z = atoi(f[4]);
        r.sx = atoi(f[5]);
        r.sz = atoi(f[6]);
        r.work = atoi(f[7]);
        r.val = atoi(f[8]);
        break;
    default:
        return;
    }
    {
        Row *v = (Row *)realloc(g_row, (size_t)(g_nrow + 1) * sizeof *v);

        if (v != NULL) {
            g_row = v;
            v[g_nrow++] = r;
        }
    }
}

/* The table, once: the built-in one, or a file of the same lines (EIDOS_SCENE_WALKS) for tests. */
static void read_table(void)
{
    const char *name = getenv("EIDOS_SCENE_WALKS"), *p;
    char *text = NULL, *at;

    if (g_read) {
        return;
    }
    g_read = 1;
    if (name != NULL && name[0] != '\0') {
        FILE *fp = fopen(name, "rb");
        long n;

        if (fp != NULL && fseek(fp, 0, SEEK_END) == 0 && (n = ftell(fp)) > 0 && fseek(fp, 0, SEEK_SET) == 0
            && (text = (char *)malloc((size_t)n + 1)) != NULL) {
            text[fread(text, 1, (size_t)n, fp)] = '\0';
        }
        if (fp != NULL) {
            fclose(fp);
        }
    }
    p = text != NULL ? text : k_builtin;
    at = (char *)malloc(strlen(p) + 1);
    if (at != NULL) {
        char *line = at, *end;

        strcpy(at, p);
        for (; line != NULL && *line != '\0'; line = end) {
            end = strchr(line, '\n');
            if (end != NULL) {
                *end++ = '\0';
            }
            line[strcspn(line, "\r")] = '\0';
            if (line[0] != '#' && line[0] != '\0') {
                read_line(line);
            }
        }
        free(at);
    }
    free(text);
    trace("%d rows, %d files", g_nrow, g_nfile, 0, 0, 0);
}

/* ---- the script file a command is in ---------------------------------- */

static struct { const u8 *data; int id, checked; } g_loaded[16];
static int g_nloaded;

static u32 crc32_of(const u8 *p, int n)
{
    u32 c = 0xFFFFFFFFu;
    int i, k;

    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) {
            c = (c >> 1) ^ ((c & 1u) != 0 ? 0xEDB88320u : 0u);
        }
    }
    return ~c;
}

/* stubs/ov/patch_ov010_script_sys.c: a script file was loaded. */
void eidos_scene_script_loaded(int file, const void *data)
{
    int k = g_nloaded++ & 15;

    g_loaded[k].data = (const u8 *)data;
    g_loaded[k].id = file;
    g_loaded[k].checked = 0;
}

/* The script file of the running command when the table has it unchanged, -1 else. */
static int file_of(const SceneVm *vm)
{
    int k, i, n;

    for (n = 0; n < 16; n++) {
        k = (g_nloaded - 1 - n) & 15;
        if (g_loaded[k].data != NULL && g_loaded[k].data == (const u8 *)vm->data) {
            if (g_loaded[k].checked == 0) {
                g_loaded[k].checked = -1;
                for (i = 0; i < g_nfile; i++) {
                    if (g_file[i].id == g_loaded[k].id) {
                        g_loaded[k].checked = crc32_of(g_loaded[k].data, g_file[i].len) == g_file[i].crc ? 1 : -1;
                        trace("script file %d, %s", g_file[i].id, 0, 0, 0, 0);
                    }
                }
            }
            return g_loaded[k].checked == 1 ? g_loaded[k].id : -1;
        }
    }
    return -1;
}

/* Is a script file the one the table was made for?  For the field's step, which has no running script to ask: another
 * language's file, or a mod's, has another scene, and the people the table would hide or move stay as they are. */
static int file_same(int file, void *fieldMap)
{
    int i, same = 0;

    for (i = 0; i < g_nfile && g_file[i].id != file; i++) {
    }
    if (i < g_nfile && ARC_UTIL_LoadMember != NULL && GFL_HEAP_Free != NULL && ov021_FIELDMAP_GetHeapId != NULL) {
        void *data = ARC_UTIL_LoadMember(SCRIPT_FILES, file, 0, ov021_FIELDMAP_GetHeapId(fieldMap));

        if (data != NULL) {
            same = crc32_of((const u8 *)data, g_file[i].len) == g_file[i].crc;
            (void)GFL_HEAP_Free(data);
        }
    }
    trace("field: script file %d, the table's own: %d", file, same, 0, 0, 0);
    return same;
}

/* The row of a kind for a command and a character; on a tile when that kind is asked for by its tile. */
static const Row *row_of(char kind, int file, int off, int obj, int x, int z)
{
    int i;

    for (i = 0; g_on && i < g_nrow; i++) {
        const Row *r = &g_row[i];

        if (r->kind == kind && r->file == file && r->off == off && r->obj == obj && (x == -9999 || (r->x == x && r->z == z))) {
            return r;
        }
    }
    return NULL;
}
#define ANYWHERE (-9999)

/* ---- what the screen shows -------------------------------------------- */

/* The field's view after its last step.  Not the 3D system's own camera: the field draws one picture in two ticks, and after
 * the second the cut-in effects have left theirs there (FLD3D_CI_DrawEffect), so every other answer was wrong. */
static struct {
    int on;
    float eye[3], right[3], up[3], ahead[3];
    float k;                            /* 1 / tan of half the height */
    float aspect;
} g_view;

static float cam_fx(const void *cam, unsigned at)
{
    int v;

    memcpy(&v, (const char *)cam + at, sizeof v);
    return (float)v / 4096.0f;
}

static void cross(float *o, const float *a, const float *b)
{
    float l;

    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
    l = sqrtf(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
    if (l > 0.0f) {
        o[0] /= l;
        o[1] /= l;
        o[2] /= l;
    }
}

/* FieldMap.g3dCamera (src/game/arm9/g3d_camera.c): kind 0x00 (0: by an angle), sine and cosine of half the height 0x04,
 * width to height 0x0C, eye 0x20, up 0x2C, target 0x38. */
static void view_of(const void *fieldMap)
{
    enum { FM_G3DCAMERA = 0xA4 };
    u32 at = 0, kind = 1;
    const void *cam;
    float up[3], ahead[3];
    int i;

    g_view.on = 0;
    memcpy(&at, (const char *)fieldMap + FM_G3DCAMERA, sizeof at);
    cam = (const void *)(uintptr_t)at;
    if (cam == NULL) {
        return;
    }
    memcpy(&kind, cam, sizeof kind);
    if (kind != 0 || cam_fx(cam, 0x04) <= 0.0f) {
        return;
    }
    for (i = 0; i < 3; i++) {
        g_view.eye[i] = cam_fx(cam, 0x20u + 4u * (unsigned)i);
        up[i] = cam_fx(cam, 0x2Cu + 4u * (unsigned)i);
        ahead[i] = cam_fx(cam, 0x38u + 4u * (unsigned)i) - g_view.eye[i];
    }
    cross(g_view.right, ahead, up);
    cross(g_view.up, g_view.right, ahead);
    cross(g_view.ahead, g_view.up, g_view.right);
    g_view.k = cam_fx(cam, 0x08) / cam_fx(cam, 0x04);
    g_view.aspect = cam_fx(cam, 0x0C);
    g_view.on = g_view.aspect > 0.0f;
}

/* Where a point falls: across and up, -1 to 1 on the screen.  0: it is behind the camera. */
static int seen_at(float x, float y, float z, float *across, float *high)
{
    const float d[3] = { x - g_view.eye[0], y - g_view.eye[1], z - g_view.eye[2] };
    const float w = d[0] * g_view.ahead[0] + d[1] * g_view.ahead[1] + d[2] * g_view.ahead[2];
    int kx = 4096, ky = 4096;

    if (w < 1.0f) {
        return 0;
    }
    g3d_mtx_view_scale(&kx, &ky);
    *across = (d[0] * g_view.right[0] + d[1] * g_view.right[1] + d[2] * g_view.right[2]) * g_view.k / g_view.aspect / w
              * ((float)kx / 4096.0f) + (g3d_mtx_view_shift != NULL ? (float)g3d_mtx_view_shift() / 4096.0f : 0.0f);
    *high = (d[0] * g_view.up[0] + d[1] * g_view.up[1] + d[2] * g_view.up[2]) * g_view.k / w * ((float)ky / 4096.0f);
    return 1;
}

/* Does the screen show a character (two tiles tall, a tile and a half wide) on a tile?  Through the field's camera, with
 * the one-screen layout's wider view. */
static int tile_shown(int x, int z, int height)
{
    const float cx = (float)(x * 16 + 8), cy = (float)height / 4096.0f, cz = (float)(z * 16 + 8);
    float left, right, feet, head, a;

    if (!g_view.on || g3d_mtx_view_scale == NULL) {
        return 1;
    }
    if (!seen_at(cx - 12.0f, cy, cz, &left, &feet) || !seen_at(cx + 12.0f, cy, cz, &right, &feet)
        || !seen_at(cx, cy + 32.0f, cz, &a, &head)) {
        return 0;
    }
    return right > -1.0f && left < 1.0f && feet < 1.0f && head > -1.0f;
}

/* The same for sdk/zone_people.c. */
int eidos_scene_tile_shown(int x, int z, int height)
{
    return tile_shown(x, z, height);
}

/* ---- characters that walk --------------------------------------------- */

#define STEPS 512
typedef struct Walk {
    int used, obj, zone;
    char how;                           /* w l L d j J e i */
    int off2;                           /* the command that removes or moves it */
    short code[STEPS];                  /* movement commands, the game's own first */
    int n, own, at, running;            /* own: how many of them the script waits for */
    int left;                           /* frames the script still waits after them (the turns left out) */
    int done, removed;                  /* at its end; the script has removed it */
    int unseen;                         /* tiles in a row the screen did not show */
    int held;                           /* frames it has not moved on */
    int dir;                            /* facing at its end, -1 as it is */
    int other;                          /* the one that takes its place at its end, -1 */
    int keep;                           /* it stands at its end until the other arrives */
} Walk;

#define WALKS 32
#define STUCK 600
static Walk g_walk[WALKS];
static void *g_sys;                     /* the characters of the field they are in */
static int g_zone = -1, g_wait_obj;

static struct { int row, on; } g_once[64];                      /* rows done in this zone */
static int g_nonce;
static int g_fly[8], g_nfly;

/* A character on a tile, at the height of the ground there.  (The game places it at the height it is given and
 * finds the ground when it next steps: off the DS screen, where nobody sees it wait.) */
static void put_on(void *m, u32 x, u32 z, u16 dir)
{
    ov010_FLDMMDL_InitGridPosition(m, x, (u32)GridY(m), z, dir);
    if (ov010_FLDMMDL_MOVE_UpdateHeight != NULL) {
        (void)ov010_FLDMMDL_MOVE_UpdateHeight(m);
    }
}

static Walk *walk_of(int obj)
{
    int i;

    for (i = 0; i < WALKS; i++) {
        if (g_walk[i].used && g_walk[i].obj == obj) {
            return &g_walk[i];
        }
    }
    return NULL;
}

static Walk *walk_for(int other)        /* the walk whose end brings that one */
{
    int i;

    for (i = 0; i < WALKS; i++) {
        if (g_walk[i].used && g_walk[i].other == other) {
            return &g_walk[i];
        }
    }
    return NULL;
}

static Walk *walk_new(int obj, char how)
{
    Walk *w = walk_of(obj);
    int i;

    for (i = 0; w == NULL && i < WALKS; i++) {
        w = !g_walk[i].used ? &g_walk[i] : NULL;
    }
    if (w != NULL) {
        memset(w, 0, sizeof *w);
        w->used = 1;
        w->obj = obj;
        w->zone = g_zone;
        w->how = how;
        w->dir = w->other = -1;
    }
    return w;
}

static void add_code(Walk *w, int code)
{
    if (w->n < STEPS) {
        w->code[w->n++] = (short)code;
    }
}

/* The steps along a row's points, from a tile. */
static void add_way(Walk *w, const Row *r, int skip)
{
    int i, x, z;

    if (r->npts == 0) {
        return;
    }
    x = r->pts[0][0];
    z = r->pts[0][1];
    for (i = 1; i < r->npts; i++) {
        while (x != r->pts[i][0] || z != r->pts[i][1]) {
            const int dx = r->pts[i][0] - x, dz = r->pts[i][1] - z, dir = dx > 0 ? 3 : dx < 0 ? 2 : dz > 0 ? 1 : 0;

            if (skip-- <= 0) {
                add_code(w, r->up + dir);
            }
            x += dir == 3 ? 1 : dir == 2 ? -1 : 0;
            z += dir == 1 ? 1 : dir == 0 ? -1 : 0;
        }
    }
}

static int moving(int code)
{
    return code >= 0 && code < 512 && (g_code[code].dx != 0 || g_code[code].dz != 0);
}

/* A movement list of the script: its commands one by one; how many. */
static int read_list(const u8 *p, short *out)
{
    int n = 0, k;

    for (;; p += 4) {
        const int code = p[0] | (p[1] << 8), count = p[2] | (p[3] << 8);

        if (code == 0xFE) {
            return n;
        }
        for (k = 0; k < (count > 0 ? count : 1); k++) {
            if (n >= STEPS / 2) {
                return -1;              /* (not one the table was made for) */
            }
            out[n++] = (short)code;
        }
    }
}

/* ---- those who come in with their own first walk ----------------------- */

/* One that the scene has added and not walked yet.  The one-screen layout keeps it at the far end of its way, out of
 * view; with two screens it stands where the game put it.  Kept over a battle (the field is built anew, its people
 * stand where they stood) and a change of layout. */
typedef struct Wait {
    const Row *row;                     /* NULL: free */
    int zone, late;                     /* late: how much later its own walk begins, -1 not known yet */
} Wait;
#define WAITS 16
static Wait g_wait[WAITS];

static Wait *wait_of(int obj)
{
    int i;

    for (i = 0; i < WAITS; i++) {
        if (g_wait[i].row != NULL && g_wait[i].row->obj == obj) {
            return &g_wait[i];
        }
    }
    return NULL;
}

static int waits(void)
{
    int i, n = 0;

    for (i = 0; i < WAITS; i++) {
        n += g_wait[i].row != NULL;
    }
    return n;
}

/* Where it waits: 0 it is gone, or something else has moved it. */
static int wait_place(const Wait *w, int far)
{
    const Row *r = w->row;
    void *m = Search(g_sys, (u32)r->obj);
    int out, home;

    if (m == NULL) {
        return 0;
    }
    out = GridX(m) == r->pts[0][0] && GridZ(m) == r->pts[0][1];
    home = GridX(m) == r->x && GridZ(m) == r->z;
    if (!out && !home) {
        return 0;
    }
    if (far != out) {
        put_on(m, (u32)(far ? r->pts[0][0] : r->x), (u32)(far ? r->pts[0][1] : r->z), ov010_FLDMMDL_GetDirDisp(m));
    }
    return 1;
}

static void wait_new(int file, int off, int obj, void *m)
{
    Wait *w = wait_of(obj);
    int i;

    if (w != NULL) {
        w->row = NULL;
    }
    for (i = 0; i < WAITS && g_wait[i].row != NULL; i++) {
    }
    w = i < WAITS ? &g_wait[i] : NULL;
    for (i = 0; w != NULL && w->row == NULL && i < g_nrow; i++) {
        const Row *r = &g_row[i];

        if (r->kind == 'a' && r->file == file && r->off2 == off && r->obj == obj && r->npts > 1 && GridX(m) == r->x && GridZ(m) == r->z) {
            w->row = r;
            w->zone = g_zone;
            w->late = -1;
            (void)wait_place(w, g_on);
            trace("%d waits at %d,%d to come in", obj, GridX(m), GridZ(m), 0, 0);
        }
    }
}

static int same_moment(const Row *a, const Row *b)
{
    return a->file == b->file && a->with == b->with;
}

/* The tiles of a way in that the screen's view of now needs: from one before the last tile it does not show.
 * all: how many the way has. */
static int way_needed(const Row *r, int height, int *all)
{
    int i, x = r->pts[0][0], z = r->pts[0][1], n = 0, last = tile_shown(x, z, height) ? -1 : 0;

    for (i = 1; i < r->npts; i++) {
        while (x != r->pts[i][0] || z != r->pts[i][1]) {
            if (x != r->pts[i][0]) {
                x += r->pts[i][0] > x ? 1 : -1;
            } else {
                z += r->pts[i][1] > z ? 1 : -1;
            }
            n++;
            last = tile_shown(x, z, height) ? last : n;
        }
    }
    *all = n;
    return n - (last > 1 ? last - 1 : 0);
}

/* Those who come in at the same moment start as much further out as the one with the farthest to come: they keep their
 * distances and their order.  How much later their own walks begin, beside what they only wait for first. */
static void wait_late(const Row *with)
{
    int i, late = 0, all;
    Vec pos;

    for (i = 0; i < WAITS; i++) {
        const Row *r = g_wait[i].row;
        void *m = r != NULL && same_moment(r, with) ? Search(g_sys, (u32)r->obj) : NULL;

        if (m != NULL) {
            int k;

            ov010_FLDMMDL_GetPos(m, &pos);
            k = way_needed(r, pos.y, &all) * g_code[r->up].frames - r->hold;
            late = k > late ? k : late;
        }
    }
    for (i = 0; i < WAITS; i++) {
        if (g_wait[i].row != NULL && same_moment(g_wait[i].row, with)) {
            g_wait[i].late = late;
        }
    }
}

/* The start of a walk that comes in: what it waits for, then its way to the tile the game had put it on.  list: the
 * script's own steps up to the first that moves. */
static void come_in(Walk *w, const Row *r, int late, const short *list, int head, void *m)
{
    static const short k_wait[6][2] = { { 66, 32 }, { 65, 16 }, { 63, 8 }, { 62, 4 }, { 61, 2 }, { 60, 1 } };
    const int step = g_code[r->up].frames, dir = ov010_FLDMMDL_GetDirDisp(m);
    int all, n, i, left, x = r->pts[0][0], z = r->pts[0][1];
    Vec pos;

    ov010_FLDMMDL_GetPos(m, &pos);
    (void)way_needed(r, pos.y, &all);
    n = step > 0 ? (late + r->hold) / step : all;
    n = n < all ? n : all;
    for (i = 0; r->hold == 0 && i < head; i++) {        /* (a turn or a mark first: out there) */
        add_code(w, list[i]);
    }
    left = late + r->hold - n * step;
    for (i = 0; i < 6; i++) {
        for (; left >= k_wait[i][1]; left -= k_wait[i][1]) {
            add_code(w, k_wait[i][0]);
        }
    }
    i = w->n;
    add_way(w, r, all - n);
    {                                   /* the tile it starts from */
        int k, back = 0;

        for (k = 1; k < r->npts; k++) {
            while ((x != r->pts[k][0] || z != r->pts[k][1]) && back < all - n) {
                if (x != r->pts[k][0]) {
                    x += r->pts[k][0] > x ? 1 : -1;
                } else {
                    z += r->pts[k][1] > z ? 1 : -1;
                }
                back++;
            }
        }
    }
    put_on(m, (u32)x, (u32)z, (u16)dir);
    trace("%d comes in from %d,%d: %d steps, its own %d later", r->obj, x, z, w->n - i, late);
}

/* A hidden character shown again, drawn from this step on.  The game copies a character's shown or hidden state
 * to its picture in its own update (FLDMMDL_UpdateDraw), once every two frames, before this code runs: a character
 * only marked as shown here stayed unseen until the next one, so where it takes the place of one removed in the
 * same step (the end of a walk that hands over to the script's own character) nobody stood there for two frames. */
static void show_now(void *m)
{
    ov010_FLDMMDL_SetStatusBitVanish(m, 0);
    if (ov010_FLDMMDL_UpdateDraw != NULL) {
        ov010_FLDMMDL_UpdateDraw(m);
    }
}

static void walk_end(Walk *w)
{
    void *m = Search(g_sys, (u32)w->obj);

    w->done = 1;
    trace("%d at the end of its walk", w->obj, 0, 0, 0, 0);
    if (m != NULL) {
        (void)ov010_FLDMMDL_EndAcmd(m);
        if (w->dir >= 0) {
            ov010_FLDMMDL_SetDirDisp(m, w->dir);
        }
    }
    if (w->how == 'd' && GFL_USE_PlaySeDefaultVolume != NULL) {
        GFL_USE_PlaySeDefaultVolume(SE_DOOR);
    }
    if (w->other >= 0) {
        void *o = Search(g_sys, (u32)w->other);

        if (o != NULL) {
            show_now(o);
        }
        w->other = -1;
        w->keep = 0;
        if (m != NULL) {
            ov010_FLDMMDL_SetStatusBitVanish(m, 1);
        }
    }
    if (strchr("lLd", w->how) != NULL && m != NULL) {
        ov010_FLDMMDL_SetStatusBitVanish(m, 1);
    }
    if (w->removed && !w->keep) {
        if (m != NULL) {
            ov010_FLDMMDL_DeleteMmdl(m);
        }
        w->used = 0;
    } else if (strchr("wei", w->how) != NULL) {
        w->used = 0;
    }
}

static void walk_step(Walk *w)
{
    void *m = Search(g_sys, (u32)w->obj);

    if (m == NULL || ov010_FLDMMDL_GetZoneId(m) != w->zone) {
        w->used = 0;
        return;
    }
    if (w->done) {
        return;
    }
    if (w->at >= w->own && w->left > 0) {
        w->left--;
    }
    if (++w->held > STUCK) {            /* (it cannot go on: the story does) */
        trace("%d is stuck", w->obj, 0, 0, 0, 0);
        w->left = 0;
        w->at = w->n;
        walk_end(w);
        return;
    }
    if (w->running) {
        if (ov010_FLDMMDL_CheckEndAcmd(m) == 0) {
            return;
        }
        w->running = w->held = 0;
        w->at++;
        if ((w->how == 'l' || w->how == 'L') && w->at > w->own) {
            Vec p;

            ov010_FLDMMDL_GetPos(m, &p);
            w->unseen = tile_shown(GridX(m), GridZ(m), p.y) ? 0 : w->unseen + 1;
            if (w->unseen >= 2) {       /* (out of view, and a tile on) */
                walk_end(w);
                return;
            }
        }
    }
    if (w->at >= w->n) {
        if (w->left == 0 || w->n > w->own) {
            walk_end(w);
        }
        return;
    }
    if (ov010_FLDMMDL_CheckPossibleAcmd(m) != 0) {
        ov010_FLDMMDL_SetAcmd(m, (u16)w->code[w->at]);
        w->running = 1;
    }
}

/* Does the script still wait for a walk? */
static int walks_held(void)
{
    int i;

    for (i = 0; i < WALKS; i++) {
        const Walk *w = &g_walk[i];

        if (w->used && !w->done && (w->at < w->own || w->left > 0) && strchr("ei", w->how) == NULL) {
            return 1;
        }
    }
    return 0;
}

/* ---- the script's waits ----------------------------------------------- */

static int wait_anime(SceneVm *vm, void *user)
{
    (void)vm;
    return ov010_SCRCMD_WORK_CheckAnimeTasks(user) == 0 && !walks_held();
}

static int wait_walk(SceneVm *vm, void *user)
{
    const Walk *w = walk_of(g_wait_obj);

    (void)vm;
    (void)user;
    return w == NULL || w->done;
}

static int wait_arrivals(SceneVm *vm, void *user)
{
    int i;

    (void)vm;
    (void)user;
    for (i = 0; i < WALKS; i++) {
        if (g_walk[i].used && !g_walk[i].done && g_walk[i].how == 'e') {
            return 0;
        }
    }
    return 1;
}

static int wait_until(SceneVm *vm, int (*fn)(SceneVm *vm, void *user), u8 *again)
{
    if (again != NULL) {
        vm->pc = again;
    }
    vm->state = 2;
    vm->wait = fn;
    return 1;
}

/* ---- the commands ------------------------------------------------------ */

static int run_own(SceneVm *vm, int op, u8 *operands)
{
    vm->pc = operands;
    return vm->params.cmds[op](vm, vm->user);
}

static int do_anime(SceneVm *vm, int file, int off, u8 *ops)
{
    static short list[STEPS];
    const int obj = ov010_SCRIPT_WORK_ReadWorkValue(vm, vm->user);
    const u8 *p = vm->pc;
    const u32 to = p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
    void *m = Search(g_sys, (u32)obj);
    Walk *w = walk_of(obj);
    const Row *r, *g, *in = NULL;
    Wait *wait = wait_of(obj);
    int n, i, first = -1, last = -1, late = 0, x, z;

    vm->pc += 4;
    if (m == NULL) {
        vm->pc = ops;
        return -1;
    }
    n = read_list(vm->pc + (int)to, list);
    for (i = 0; i < n; i++) {
        if (moving(list[i])) {
            first = first < 0 ? i : first;
            last = i;
        }
    }
    if (w == NULL && walk_for(obj) != NULL) {       /* (the one it was before is still on its way) */
        g_wait_obj = walk_for(obj)->obj;
        return wait_until(vm, wait_walk, ops - 2);
    }
    if (w != NULL && first < 0 && strchr("ldjJ", w->how) != NULL) {
        return 0;                       /* (it walks on: the turns where it stopped are not shown) */
    }
    if (w != NULL && !w->done) {
        g_wait_obj = obj;
        return wait_until(vm, wait_walk, ops - 2);
    }
    x = GridX(m);
    z = GridZ(m);
    if (wait != NULL && first >= 0) {   /* (its first walk; what it does before that, it does where it waits) */
        in = row_of('a', file, off, obj, wait->row->x, wait->row->z);
        x = wait->row->x;
        z = wait->row->z;
        if (in != NULL && in->off2 == wait->row->off2) {
            if (wait->late < 0) {
                wait_late(in);
            }
            late = wait->late;
        } else {
            in = NULL;
            (void)wait_place(wait, 0);
        }
        wait->row = NULL;
    }
    r = row_of('w', file, off, obj, x, z);
    g = row_of('g', file, off, obj, x, z);
    trace("walk of %d at %d: tile %d,%d, row %d", obj, off, x, z, (r != NULL) + 2 * (g != NULL) + 4 * (in != NULL));
    if ((r == NULL && g == NULL && in == NULL) || n < 0 || first < 0 || (w = walk_new(obj, g != NULL ? g->how : 'w')) == NULL) {
        vm->pc = ops;
        return -1;
    }
    if (in != NULL) {
        come_in(w, in, late, list, first, m);
    }
    if (r != NULL) {
        for (i = 0; i < first && in == NULL; i++) {
            add_code(w, list[i]);
        }
        add_way(w, r, 0);
    } else {
        int steps = g != NULL ? g->steps : -1;

        for (i = in != NULL ? first : 0; i <= last && steps != 0; i++) {
            add_code(w, list[i]);
            steps -= steps > 0 && moving(list[i]);
        }
    }
    if (g == NULL) {
        for (i = last + 1; i < n; i++) {
            add_code(w, list[i]);
        }
        w->own = w->n;
        return 0;
    }
    /* the turns after its last step are not walked: the script waits as long as they take */
    for (i = last + 1; i < n; i++) {
        w->left += g_code[list[i]].frames;
    }
    w->own = w->n;
    w->off2 = g->off2;
    add_way(w, g, 0);
    return 0;
}

static int do_add(SceneVm *vm, int op, int file, int off, u8 *ops)
{
    int a[6] = { 0, 0, 0, 0, 0, 0 }, i, obj, answer;
    const Row *e, *f, *p = NULL;
    void *m;
    Walk *w;

    for (i = 0; i < (op == OP_ADD ? 6 : 1); i++) {
        a[i] = ov010_SCRIPT_WORK_ReadWorkValue(vm, vm->user);
    }
    obj = op == OP_ADD ? a[3] : a[0];
    e = row_of('e', file, off, obj, ANYWHERE, 0);
    f = row_of('f', file, off, obj, ANYWHERE, 0);
    for (i = 0; g_on && i < g_nrow; i++) {
        if (g_row[i].kind == 'p' && g_row[i].file == file && g_row[i].off2 == off && g_row[i].obj2 == obj) {
            p = &g_row[i];
        }
    }
    trace("add of %d at %d, row %d", obj, off, (e != NULL) + 2 * (f != NULL) + 8 * (p != NULL), 0, 0);
    if (e == NULL && f == NULL && p == NULL) {
        w = walk_of(obj);
        if (w != NULL) {                /* (one removed is still walking off: it goes first) */
            m = Search(g_sys, (u32)obj);
            if (m != NULL) {
                ov010_FLDMMDL_DeleteMmdl(m);
            }
            w->used = 0;
        }
        for (i = 0; i < g_nrow && !(g_row[i].kind == 'a' && g_row[i].file == file && g_row[i].off2 == off && g_row[i].obj == obj); i++) {
        }
        if (i < g_nrow) {               /* (it comes in with its first walk) */
            answer = run_own(vm, op, ops);
            m = Search(g_sys, (u32)obj);
            if (m != NULL) {
                wait_new(file, off, obj, m);
            }
            return answer;
        }
        vm->pc = ops;
        return -1;
    }
    answer = run_own(vm, op, ops);
    m = Search(g_sys, (u32)obj);
    if (m == NULL) {
        return answer;
    }
    if (f != NULL && g_nfly < 8) {
        ov010_FLDMMDL_SetStatusBitVanish(m, 1);
        g_fly[g_nfly++] = obj;
    }
    if (p != NULL && (w = walk_of(p->obj)) != NULL) {
        if (w->done) {
            void *o = Search(g_sys, (u32)p->obj);

            if (o != NULL) {
                ov010_FLDMMDL_DeleteMmdl(o);
            }
            w->used = 0;
        } else {
            ov010_FLDMMDL_SetStatusBitVanish(m, 1);
            w->other = obj;
            w->dir = (int)ov010_FLDMMDL_GetDirDisp(m);  /* (the walk ends facing as the one it becomes does) */
        }
    }
    if (e != NULL && e->npts > 1 && (w = walk_new(obj, 'e')) != NULL) {
        /* from a tile before the last one the screen does not show */
        Vec pos;
        int x = e->pts[0][0], z = e->pts[0][1], t = 0, last = -1, sx = x, sz = z, n = 0;
        static short tile[400][2];

        ov010_FLDMMDL_GetPos(m, &pos);
        tile[n][0] = (short)x;
        tile[n++][1] = (short)z;
        for (i = 1; i < e->npts; i++) {
            while ((x != e->pts[i][0] || z != e->pts[i][1]) && n < 400) {
                if (x != e->pts[i][0]) {
                    x += e->pts[i][0] > x ? 1 : -1;
                } else {
                    z += e->pts[i][1] > z ? 1 : -1;
                }
                tile[n][0] = (short)x;
                tile[n++][1] = (short)z;
            }
        }
        for (t = 0; t < n; t++) {
            last = tile_shown(tile[t][0], tile[t][1], pos.y) ? last : t;
        }
        t = last > 1 ? last - 1 : 0;
        sx = tile[t][0];
        sz = tile[t][1];
        for (i = 0; i < WALKS; i++) {   /* nobody starts in on another's tile */
            void *o = g_walk[i].used && &g_walk[i] != w && g_walk[i].how == 'e' ? Search(g_sys, (u32)g_walk[i].obj) : NULL;

            if (o != NULL && GridX(o) == sx && GridZ(o) == sz && t > 0) {
                t--;
                sx = tile[t][0];
                sz = tile[t][1];
                i = -1;
            }
        }
        w->dir = op == OP_ADD ? a[2] : ov010_FLDMMDL_GetDirDisp(m);
        put_on(m, (u32)sx, (u32)sz, (u16)w->dir);
        add_way(w, e, t);
        trace("%d walks in from %d,%d: %d steps", obj, sx, sz, w->n, 0);
    }
    if (e != NULL && e->hold) {
        return wait_until(vm, wait_arrivals, NULL);
    }
    return answer;
}

static int do_delete(SceneVm *vm, int file, int off, u8 *ops)
{
    const int obj = ov010_SCRIPT_WORK_ReadWorkValue(vm, vm->user);
    void *m = Search(g_sys, (u32)obj);
    Walk *w = walk_of(obj);
    const Row *r, *t, *p;

    if (wait_of(obj) != NULL) {
        wait_of(obj)->row = NULL;
    }
    if (m == NULL) {
        vm->pc = ops;
        return -1;
    }
    p = row_of('p', file, off, obj, ANYWHERE, 0);
    t = row_of('t', file, off, obj, ANYWHERE, 0);
    if (w == NULL) {
        r = row_of('d', file, off, obj, GridX(m), GridZ(m));
        if (r != NULL && (w = walk_new(obj, r->how)) != NULL) {
            add_way(w, r, 0);
        }
    }
    trace("removal of %d at %d: tile %d,%d, walks %d", obj, off, GridX(m), GridZ(m), w != NULL);
    if (w == NULL || strchr("we", w->how) != NULL) {
        if (w != NULL) {
            w->used = 0;
        }
        vm->pc = ops;
        return -1;
    }
    w->removed = 1;
    w->keep = p != NULL && Search(g_sys, (u32)p->obj2) == NULL;         /* (until the one it becomes arrives) */
    if (t != NULL && !w->done) {
        w->other = t->obj2;
    }
    if (w->done && !w->keep) {
        if (t != NULL) {
            void *o = Search(g_sys, (u32)t->obj2);

            if (o != NULL) {
                show_now(o);
            }
        }
        ov010_FLDMMDL_DeleteMmdl(m);
        w->used = 0;
        return 0;
    }
    ov010_FLDMMDL_SetMoveBitAttrEffectOff(m, 1);       /* (not in a save any more) */
    return 0;
}

static int do_place(SceneVm *vm, int file, int off, u8 *ops)
{
    const int obj = ov010_SCRIPT_WORK_ReadWorkValue(vm, vm->user);
    void *m = Search(g_sys, (u32)obj);
    Walk *w = walk_of(obj);
    const Row *r;
    int answer;

    if (wait_of(obj) != NULL) {
        wait_of(obj)->row = NULL;
    }
    if (m == NULL) {
        vm->pc = ops;
        return -1;
    }
    r = row_of('i', file, off, obj, ANYWHERE, 0);
    if (r != NULL && r->npts > 1) {
        Vec pos;
        int n, best = 0, k, x, z, dx, dz;

        answer = run_own(vm, OP_PLACE, ops);
        /* the script may place it by the player's tile (Bianca in Nimbasa City comes along the player's row): the
         * way ends where the script has put it, whatever tile the way was drawn for */
        if (ov010_FLDMMDL_MOVE_UpdateHeight != NULL) {
            (void)ov010_FLDMMDL_MOVE_UpdateHeight(m);
        }
        dx = GridX(m) - r->pts[r->npts - 1][0];
        dz = GridZ(m) - r->pts[r->npts - 1][1];
        w = walk_new(obj, 'i');
        if (w == NULL) {
            return answer;
        }
        ov010_FLDMMDL_GetPos(m, &pos);
        w->dir = ov010_FLDMMDL_GetDirDisp(m);
        add_way(w, r, 0);
        x = r->pts[0][0] + dx;
        z = r->pts[0][1] + dz;
        for (n = 0; n < w->n; n++) {    /* (the last tile the screen does not show, and one before it) */
            best = tile_shown(x, z, pos.y) ? best : n;
            k = w->code[n] - r->up;
            x += k == 3 ? 1 : k == 2 ? -1 : 0;
            z += k == 1 ? 1 : k == 0 ? -1 : 0;
        }
        best = best > 1 ? best - 1 : 0;
        x = r->pts[0][0] + dx;
        z = r->pts[0][1] + dz;
        for (n = 0; n < best; n++) {
            k = w->code[n] - r->up;
            x += k == 3 ? 1 : k == 2 ? -1 : 0;
            z += k == 1 ? 1 : k == 0 ? -1 : 0;
        }
        w->at = best;
        put_on(m, (u32)x, (u32)z, (u16)w->dir);
        g_wait_obj = obj;
        return wait_until(vm, wait_walk, NULL);
    }
    if (w == NULL) {
        r = row_of('j', file, off, obj, GridX(m), GridZ(m));
        if (r != NULL && (w = walk_new(obj, 'J')) != NULL) {
            add_way(w, r, 0);
            w->own = w->n;
        }
    }
    trace("move of %d at %d: tile %d,%d, walks %d", obj, off, GridX(m), GridZ(m), w != NULL);
    if (w != NULL && w->how == 'J') {
        if (!w->done) {
            g_wait_obj = obj;
            return wait_until(vm, wait_walk, ops - 2);
        }
        w->used = 0;
    }
    vm->pc = ops;
    return -1;
}

/* Tests (EIDOS_SCENE_NO_BATTLE): a scene's trainer battle is not fought, and won. */
static int no_battle(SceneVm *vm, u32 op)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_SCENE_NO_BATTLE") != NULL;
    }
    if (!on) {
        return -1;
    }
    if (op == OP_BATTLE || op == OP_BATTLE_TWO || op == OP_BATTLE_MON) {
        vm->pc += op == OP_BATTLE ? 6 : 8;
        return 0;
    }
    if ((op == OP_WON || op == OP_WON_B) && ov010_SCRIPT_WORK_SetWorkValue != NULL) {
        (void)ov010_SCRIPT_WORK_SetWorkValue(ov010_SCRCMD_WORK_GetScriptWork(vm->user), (u32)(vm->pc[0] | (vm->pc[1] << 8)), 1);
        vm->pc += 2;
        return 0;
    }
    return -1;
}

/*
 * stubs/reimpl_vm_control.c: a field script is about to run a command; the
 * cursor is at its operands.  -1 leaves it to the game (the cursor as it
 * was), else what the command answers (1 ends the script's frame).
 */
int eidos_scene_command(SceneVm *vm, u32 op)
{
    u8 *ops = vm->pc;
    int file, off, r = -1;

    if (vm->params.cmd_count == FIELD_COMMANDS && op >= OP_BATTLE) {
        return no_battle(vm, op);
    }
    if (vm->params.cmd_count != FIELD_COMMANDS || (op != OP_ANIME && op != OP_ANIME_WAIT && op != OP_ADD && op != OP_ADD_OWN
                                                   && op != OP_DELETE && op != OP_PLACE)) {
        return -1;
    }
    if (eidos_ui_enabled == NULL || ov010_SCRCMD_WORK_GetMmdlSys == NULL || g_sys == NULL) {
        return -1;
    }
    /* (with two screens the game's own commands run; but the layout can change in the middle of a scene: who waits to
     * come in is known in both, and a walk that has begun ends) */
    g_on = eidos_ui_enabled();
    if (!g_on && op != OP_ADD && op != OP_ADD_OWN && !waits() && !walks_held()) {
        return -1;
    }
    read_table();
    if (op == OP_ANIME_WAIT) {
        return walks_held() ? wait_until(vm, wait_anime, NULL) : -1;
    }
    if (ov010_SCRCMD_WORK_GetMmdlSys(vm->user) != g_sys) {
        return -1;
    }
    file = file_of(vm);
    if (file < 0) {
        return -1;
    }
    off = (int)(ops - 2 - (u8 *)vm->data);
    if (op == OP_ANIME) {
        r = do_anime(vm, file, off, ops);
    } else if (op == OP_ADD || op == OP_ADD_OWN) {
        r = do_add(vm, (int)op, file, off, ops);
    } else if (op == OP_DELETE) {
        r = do_delete(vm, file, off, ops);
    } else {
        r = do_place(vm, file, off, ops);
    }
    return r;
}

/* ---- every field frame ------------------------------------------------- */

static int once(int row, int on)
{
    int k;

    for (k = 0; k < g_nonce; k++) {
        if (g_once[k].row == row) {
            const int was = g_once[k].on;

            g_once[k].on = on;
            return on && !was;
        }
    }
    if (on && g_nonce < 64) {
        g_once[g_nonce].row = row;
        g_once[g_nonce++].on = 1;
        return 1;
    }
    return 0;
}

static int holds(const Row *r, void *eventWork)
{
    if (r->work < 0) {                  /* (the one who tells it is there) */
        return Search(g_sys, (u32)r->val) != NULL;
    }
    return eventWork != NULL && *ZONEDATA_GetEventWorkAddress(eventWork, (u32)r->work) == r->val;
}

static void drop_all(void)
{
    memset(g_walk, 0, sizeof g_walk);
    g_nonce = g_nfly = 0;
}

/* Walks of characters the script has removed end at once (the field closes, the zone changes). */
static void finish_removed(void)
{
    int i;

    for (i = 0; i < WALKS; i++) {
        Walk *w = &g_walk[i];
        void *m = w->used && w->removed ? Search(g_sys, (u32)w->obj) : NULL;

        if (m != NULL && ov010_FLDMMDL_GetZoneId(m) == w->zone) {
            if (w->other >= 0) {
                void *o = Search(g_sys, (u32)w->other);

                if (o != NULL) {
                    show_now(o);
                }
            }
            ov010_FLDMMDL_DeleteMmdl(m);
        }
        w->used = w->used && w->removed ? 0 : w->used;
    }
}

/* stubs/ov/patch_ov021_fieldmap.c: after each step of the field. */
void eidos_scene_field(void *gameSystem, void *fieldMap)
{
    void *gameData, *eventWork, *sys;
    int i, k, zone;

    if (ov021_FIELDMAP_GetMmdlSys == NULL || ov010_FLDMMDL_SysSearchObjId == NULL || fieldMap == NULL) {
        return;
    }
    view_of(fieldMap);
    sys = ov021_FIELDMAP_GetMmdlSys(fieldMap);
    if (ov021_FIELDMAP_IsReady(fieldMap) == 0) {
        if (g_sys != NULL && sys == g_sys) {
            finish_removed();
        } else if (sys != NULL) {       /* (another game's: nothing of the old one is left) */
            drop_all();
            g_sys = NULL;
        }
        return;
    }
    read_table();
    zone = ov021_FIELDMAP_GetZoneId(fieldMap);
    if (sys != g_sys) {
        drop_all();
        g_sys = sys;
        g_zone = zone;
    }
    if (sys == NULL) {
        return;
    }
    if (zone != g_zone) {
        finish_removed();
        drop_all();
        g_zone = zone;
    }
    for (i = 0; i < WALKS; i++) {
        if (g_walk[i].used) {
            walk_step(&g_walk[i]);
        }
    }
    g_on = eidos_ui_enabled != NULL && eidos_ui_enabled();
    for (i = 0; i < WAITS; i++) {
        if (g_wait[i].row != NULL && (g_wait[i].zone != zone || !wait_place(&g_wait[i], g_on))) {
            g_wait[i].row = NULL;
        }
    }
    for (i = 0; i < g_nfly; i++) {
        void *m = Search(sys, (u32)g_fly[i]);

        if (m == NULL || ov010_FLDMMDL_CheckMoveBit(m, BIT_FLIGHT) != 0) {
            if (m != NULL) {
                show_now(m);
            }
            g_fly[i--] = g_fly[--g_nfly];
        }
    }
    if (!g_on || gameSystem == NULL) {
        return;
    }
    gameData = GAMESYSTEM_GetGameData(gameSystem);
    eventWork = gameData != NULL ? GAME_DATA_GetEventWork(gameData) : NULL;
    for (k = 0; k < g_nrow; k++) {
        const Row *r = &g_row[k];
        void *m;

        if ((r->kind != 's' && r->kind != 't') || r->zone != zone || !once(k, holds(r, eventWork))
            || !file_same(r->file, fieldMap)) {
            continue;
        }
        m = Search(sys, (u32)(r->kind == 't' ? r->obj2 : r->obj));
        if (m != NULL && r->kind == 't') {
            ov010_FLDMMDL_SetStatusBitVanish(m, 1);
        } else if (m != NULL && GridX(m) == r->x && GridZ(m) == r->z) {
            put_on(m, (u32)r->sx, (u32)r->sz, ov010_FLDMMDL_GetDirDisp(m));
        }
    }
}
