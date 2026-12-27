/*
 * tools/scene-editor/scene_data.h -- the scenes of tools/scene_walks.py
 * (scenes.tsv), the changes made in the editor (scene_walks.tsv) and where
 * everybody stands at a frame, as the game has it or with the changes.
 */

#ifndef EIDOS_SCENE_DATA_H
#define EIDOS_SCENE_DATA_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLAYER      255
#define STEP_FRAMES 8               /* a walk made here: frames a tile */
#define WALK_MAX    24
#define PRE_ROLL    45              /* frames shown before the scene starts */
#define PEOPLE      160

/* pose f: a flight, at the map units fx, fz and fy over the ground the player stands on */
typedef struct Pt { int x, z, f, hide, dir; char pose; float fx, fy, fz; } Pt;
typedef struct Act {                /* one thing a character does */
    char kind;                      /* W walk, J placed elsewhere, N added, D removed, C the camera */
    int obj, off, t, px, pz, len;
    char view[8];                   /* the first screen that shows what the DS hides, "" for none */
    Pt *p;
    int n;
    char mode;                      /* C, the camera: s stays, m moves to cam, d goes back to the player, f follows; b the
                                       screen goes black, c clear */
    float cam[6];                   /* pitch, yaw (radians), distance, the point looked at (map units) */
} Act;
typedef struct Who { int obj, code, x, z, dir; } Who;
typedef struct Version {            /* the scene from one tile, one way through it */
    int px, pz, trig, act0, nact, len, hidden, who0, nwho;
    char note[24];
} Version;
typedef struct Trig { int x, z, w, h, work, val; } Trig;
typedef struct Edit {               /* a change of one act (the act and where it happens) */
    int met;                        /* made by itself: the walk of one that appears at another spot */
    char kind;                      /* w another way to the same place, e walks in as it appears, a comes in with its own first
                                       walk (h: "already there", an old file's, made one of the two as the editor starts),
                                       l walks on (glued to its last walk), L walks off when the scene removes it,
                                       j one walk to the new place (glued), J walks there when the scene moves it,
                                       d walks into a door (its last point) and vanishes there, k kept as it is */
    int obj, off, fx, fz;
    int pts[WALK_MAX][2], npts;
} Edit;
typedef struct Copy { int trig, dx, dz; } Copy;     /* a trigger's copy, moved by tiles */
typedef struct Scene {
    int zone, file, sn, guess, hidden;
    unsigned crc;
    char how[64], name[48];
    Trig trig[8];
    int ntrig;
    Who *who;
    int nwho;
    Act *act;
    int nact;
    Version *ver;
    int nver;
    Edit *edit;
    int nedit;
    Copy copy[8];
    int ncopy;
    int door[32][4], ndoor;         /* x, z, tiles wide, tiles deep */
} Scene;
typedef struct Cells { int n, cell[16], frames[16], total; } Cells;

static Scene *g_s;
static int g_ns;
static char g_walks[1024];
static int g_changed[4] = { -1, 0, 0, 0 };      /* the scene changed last: its script file, script, version, step */
static Cells g_anim[30][52];
static int g_nanim[30];

static void *grow(void *p, int n, size_t size)
{
    /* room for one more, doubling */
    if ((n & (n - 1)) == 0) {
        void *q = realloc(p, (size_t)(n > 0 ? n * 2 : 1) * size);

        if (q == NULL) {
            fprintf(stderr, "eidos_scenes: out of memory\n");
            exit(1);
        }
        return q;
    }
    return p;
}

static int read_points(const char *s, int out[][2])
{
    int n = 0;

    while (s != NULL && *s != '\0' && n < WALK_MAX && sscanf(s, "%d,%d", &out[n][0], &out[n][1]) == 2) {
        n++;
        s = strchr(s, ';');
        s = s != NULL ? s + 1 : NULL;
    }
    return n;
}

static int split(char *line, char **f, int cap)
{
    int n = 0;

    f[n++] = line;
    for (; *line != '\0' && n < cap; line++) {
        if (*line == '\t') {
            *line = '\0';
            f[n++] = line + 1;
        }
    }
    return n;
}

static void read_act(Scene *s, char **f)
{
    Act *a;
    const char *c = f[6];

    s->act = (Act *)grow(s->act, s->nact, sizeof *s->act);
    a = &s->act[s->nact];
    memset(a, 0, sizeof *a);
    a->kind = f[0][0];
    a->obj = atoi(f[1]);
    a->off = atoi(f[2]);
    a->t = atoi(f[3]);
    sscanf(f[4], "%d,%d", &a->px, &a->pz);
    snprintf(a->view, sizeof a->view, "%s", f[5][0] == '-' ? "" : f[5]);
    if (a->kind == 'C') {
        Pt p;

        if (sscanf(c, "%c,%d,%f,%f,%f,%f,%f,%f", &a->mode, &a->len, &a->cam[0], &a->cam[1], &a->cam[2], &a->cam[3], &a->cam[4],
                   &a->cam[5]) != 8) {
            return;
        }
        memset(&p, 0, sizeof p);
        p.x = a->px;
        p.z = a->pz;
        a->p = (Pt *)grow(a->p, 0, sizeof *a->p);
        a->p[a->n++] = p;
        c = NULL;
    }
    while (c != NULL && *c != '\0') {
        Pt p;

        memset(&p, 0, sizeof p);
        if (sscanf(c, "%d,%d,%d,%d,%d,%c,%f,%f,%f", &p.x, &p.z, &p.f, &p.hide, &p.dir, &p.pose, &p.fx, &p.fy, &p.fz) < 6) {
            break;
        }
        a->p = (Pt *)grow(a->p, a->n, sizeof *a->p);
        a->p[a->n++] = p;
        a->len += a->kind == 'W' ? p.f : 0;
        c = strchr(c, ';');
        c = c != NULL ? c + 1 : NULL;
    }
    if (a->n == 0) {
        return;
    }
    s->nact++;
    if (s->nver > 0) {
        Version *v = &s->ver[s->nver - 1];

        v->nact++;
        v->len = a->t + a->len > v->len ? a->t + a->len : v->len;
        v->hidden += a->view[0] != '\0';
    }
}

static int scenes_read(const char *path)
{
    static char line[131072];
    FILE *fp = fopen(path, "rb");
    Scene *s = NULL;

    if (fp == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        char *f[16];
        int n;

        line[strcspn(line, "\r\n")] = '\0';
        n = split(line, f, 16);
        if (f[0][0] == 'P' && n >= 4) {
            int id = atoi(f[1]), k = atoi(f[2]);

            if (id >= 0 && id < 30 && k >= 0 && k < 52) {
                Cells *c = &g_anim[id][k];
                char *w = strtok(f[3], " ");

                for (; w != NULL && c->n < 16; w = strtok(NULL, " ")) {
                    if (sscanf(w, "%d:%d", &c->cell[c->n], &c->frames[c->n]) == 2) {
                        c->total += c->frames[c->n++];
                    }
                }
                g_nanim[id] = k + 1 > g_nanim[id] ? k + 1 : g_nanim[id];
            }
        } else if (f[0][0] == 'S' && n >= 9) {
            g_s = (Scene *)grow(g_s, g_ns, sizeof *g_s);
            s = &g_s[g_ns++];
            memset(s, 0, sizeof *s);
            s->zone = atoi(f[1]);
            s->file = atoi(f[2]);
            s->sn = atoi(f[3]);
            s->guess = atoi(f[4]);
            s->hidden = atoi(f[5]);
            s->crc = (unsigned)strtoul(f[6], NULL, 16);
            snprintf(s->how, sizeof s->how, "%s", f[7]);
            snprintf(s->name, sizeof s->name, "%s", f[8]);
        } else if (s == NULL || f[0][0] == '\0') {
            continue;
        } else if (f[0][0] == 'T' && n >= 7 && s->ntrig < 8) {
            Trig *t = &s->trig[s->ntrig++];

            t->x = atoi(f[1]);
            t->z = atoi(f[2]);
            t->w = atoi(f[3]);
            t->h = atoi(f[4]);
            t->work = atoi(f[5]);
            t->val = atoi(f[6]);
        } else if (f[0][0] == 'A' && n >= 6 && s->nver > 0) {
            Who *w;

            s->who = (Who *)grow(s->who, s->nwho, sizeof *s->who);
            w = &s->who[s->nwho++];
            s->ver[s->nver - 1].nwho++;
            w->obj = atoi(f[1]);
            w->code = atoi(f[2]);
            w->x = atoi(f[3]);
            w->z = atoi(f[4]);
            w->dir = atoi(f[5]);
        } else if (f[0][0] == 'O' && n >= 5 && s->ndoor < 32) {
            int i;

            for (i = 0; i < 4; i++) {
                s->door[s->ndoor][i] = atoi(f[1 + i]);
            }
            s->ndoor++;
        } else if (f[0][0] == 'V' && n >= 5) {
            Version *v;

            s->ver = (Version *)grow(s->ver, s->nver, sizeof *s->ver);
            v = &s->ver[s->nver++];
            memset(v, 0, sizeof *v);
            v->px = atoi(f[1]);
            v->pz = atoi(f[2]);
            v->trig = atoi(f[3]);
            v->act0 = s->nact;
            v->who0 = s->nwho;
            snprintf(v->note, sizeof v->note, "%s", f[4][0] == '-' ? "" : f[4]);
        } else if (strchr("WJNDC", f[0][0]) != NULL && n >= 7 && s->nver > 0) {
            read_act(s, f);
        }
    }
    fclose(fp);
    return g_ns > 0 ? 0 : -1;
}

/* ---- the changes ---------------------------------------------------- */

static Edit *edit_of(Scene *s, const Act *a)
{
    int i;

    for (i = 0; i < s->nedit; i++) {
        Edit *e = &s->edit[i];

        if (e->off == a->off && e->obj == a->obj && e->fx == a->p[0].x && e->fz == a->p[0].z) {
            return e;
        }
    }
    return NULL;
}

static Edit *edit_make(Scene *s, const Act *a, char kind)
{
    Edit *e = edit_of(s, a);

    if (e == NULL) {
        s->edit = (Edit *)realloc(s->edit, (size_t)(s->nedit + 1) * 2u * sizeof *s->edit);
        if (s->edit == NULL) {
            exit(1);
        }
        e = &s->edit[s->nedit++];
    }
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->off = a->off;
    e->obj = a->obj;
    e->fx = a->p[0].x;
    e->fz = a->p[0].z;
    return e;
}

static void edit_drop(Scene *s, const Act *a)
{
    Edit *e = edit_of(s, a);

    if (e != NULL) {
        memmove(e, e + 1, (size_t)(s->edit + s->nedit - (e + 1)) * sizeof *e);
        s->nedit--;
    }
}

/* Has a scene an act of this command, of this character, from this tile? */
static int has_act(const Scene *s, const Edit *e)
{
    int i;

    for (i = 0; i < s->nact; i++) {
        const Act *a = &s->act[i];

        if (a->off == e->off && a->obj == e->obj && a->p[0].x == e->fx && a->p[0].z == e->fz) {
            return 1;
        }
    }
    return 0;
}

/* Two triggers can run the same commands (one scene from two sides): what is set for a command in scene `from` is set
 * in every scene of the file that has it.  fill: only where that scene has nothing yet (the file just read). */
static void share(int from, int fill)
{
    const Scene *s = &g_s[from];
    int i, k, m;

    for (i = 0; i < g_ns; i++) {
        Scene *o = &g_s[i];

        if (i == from || o->file != s->file || o->crc != s->crc) {
            continue;
        }
        for (k = o->nedit - 1; k >= 0 && !fill; k--) {      /* (taken back there: taken back here) */
            if (has_act(s, &o->edit[k])) {
                memmove(&o->edit[k], &o->edit[k + 1], (size_t)(o->nedit - 1 - k) * sizeof *o->edit);
                o->nedit--;
            }
        }
        for (k = 0; k < s->nedit; k++) {
            const Edit *e = &s->edit[k];
            int there = 0;

            for (m = 0; m < o->nedit; m++) {
                there |= o->edit[m].off == e->off && o->edit[m].obj == e->obj && o->edit[m].fx == e->fx && o->edit[m].fz == e->fz;
            }
            if (!there && has_act(o, e)) {
                o->edit = (Edit *)realloc(o->edit, (size_t)(o->nedit + 1) * 2u * sizeof *o->edit);
                if (o->edit == NULL) {
                    exit(1);
                }
                o->edit[o->nedit++] = *e;
            }
        }
    }
}

static void walks_file(const char *path, int over)
{
    char line[1024];
    FILE *fp = fopen(path, "rb");

    if (fp == NULL) {
        return;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        char *f[12];
        int n, i;

        line[strcspn(line, "\r\n")] = '\0';
        n = split(line, f, 12);
        if (line[0] == '#' || n < 5) {
            continue;
        }
        if (f[0][0] == 'L') {
            for (i = 0; i < 4; i++) {
                g_changed[i] = atoi(f[1 + i]);
            }
            continue;
        }
        for (i = 0; i < g_ns; i++) {
            Scene *s = &g_s[i];

            if (s->file != atoi(f[1]) || s->crc != (unsigned)strtoul(f[2], NULL, 16) || s->sn != atoi(f[3])) {
                continue;
            }
            if (f[0][0] == 'W' && n >= 10) {
                Edit *e;
                int k;

                for (k = s->nedit - 1; over && k >= 0; k--) {   /* (the row there is for it goes) */
                    if (s->edit[k].off == atoi(f[4]) && s->edit[k].obj == atoi(f[5]) && s->edit[k].fx == atoi(f[6]) && s->edit[k].fz == atoi(f[7])) {
                        memmove(&s->edit[k], &s->edit[k + 1], (size_t)(s->nedit - 1 - k) * sizeof *s->edit);
                        s->nedit--;
                    }
                }
                s->edit = (Edit *)realloc(s->edit, (size_t)(s->nedit + 1) * 2u * sizeof *s->edit);
                if (s->edit == NULL) {
                    exit(1);
                }
                e = &s->edit[s->nedit++];
                memset(e, 0, sizeof *e);
                e->off = atoi(f[4]);
                e->obj = atoi(f[5]);
                e->fx = atoi(f[6]);
                e->fz = atoi(f[7]);
                e->kind = f[8][0];
                e->npts = read_points(f[9], e->pts);
                e->met = n >= 11 && f[10][0] == 'm';
            } else if (f[0][0] == 'C' && n >= 7 && s->ncopy < 8) {
                s->copy[s->ncopy].trig = atoi(f[4]);
                s->copy[s->ncopy].dx = atoi(f[5]);
                s->copy[s->ncopy++].dz = atoi(f[6]);
            }
        }
    }
    fclose(fp);
}

static void walks_read(void)
{
    walks_file(g_walks, 0);
}

static void walks_merge(const char *path)
{
    walks_file(path, 1);
}

/* The changes go to a file beside the old one first, so a write cut short loses nothing. */
static void walks_write(void)
{
    char tmp[1100];
    FILE *fp;
    int i, j, k;

    snprintf(tmp, sizeof tmp, "%s.new", g_walks);
    fp = fopen(tmp, "wb");
    if (fp == NULL) {
        return;
    }
    fprintf(fp, "# W script file, its CRC, script, command, character, its tile, change, walk\n"
                "#   change: w another way, e walks in as it appears, a comes in with its own first walk, l walks on, L walks off later, j joined, J later, d into a door, f appears when it flies, s stands elsewhere from the start, k kept\n"
                "# C script file, its CRC, script, trigger, moved by (tiles): the trigger's copy\n"
                "# L script file, script, version, step: the scene changed last\n");
    if (g_changed[0] >= 0) {
        fprintf(fp, "L\t%d\t%d\t%d\t%d\n", g_changed[0], g_changed[1], g_changed[2], g_changed[3]);
    }
    for (i = 0; i < g_ns; i++) {
        const Scene *s = &g_s[i];

        for (j = 0; j < s->nedit; j++) {
            const Edit *e = &s->edit[j];

            fprintf(fp, "W\t%d\t%08x\t%d\t%d\t%d\t%d\t%d\t%c\t", s->file, s->crc, s->sn, e->off, e->obj, e->fx, e->fz, e->kind);
            for (k = 0; k < e->npts; k++) {
                fprintf(fp, "%s%d,%d", k > 0 ? ";" : "", e->pts[k][0], e->pts[k][1]);
            }
            fprintf(fp, "%s\n", e->met ? "\tm" : "");
        }
        for (j = 0; j < s->ncopy; j++) {
            fprintf(fp, "C\t%d\t%08x\t%d\t%d\t%d\t%d\n", s->file, s->crc, s->sn, s->copy[j].trig, s->copy[j].dx, s->copy[j].dz);
        }
    }
    if (fclose(fp) == 0) {
        remove(g_walks);
        rename(tmp, g_walks);
    }
}

/* ---- the scene at a frame ------------------------------------------- */

/* speed: the game's draw status (0 standing, 1 to 12 a step's length), since: frames into the walk; air: it flies, up
 * over the ground of tile gx, gz */
typedef struct Stand { int obj, code, dir, on, speed, since, mark, glued, ox, oz, air, gx, gz; float x, z, up; } Stand;

static int dir_of_step(int dx, int dz, int old)
{
    return dz < 0 ? 0 : dz > 0 ? 1 : dx < 0 ? 2 : dx > 0 ? 3 : old;
}

static int walk_tiles(const int (*p)[2], int n)
{
    int i, d = 0;

    for (i = 1; i < n; i++) {
        d += abs(p[i][0] - p[i - 1][0]) + abs(p[i][1] - p[i - 1][1]);
    }
    return d;
}

static int speed_of(int frames, char pose)
{
    static const int k[10] = { 0, 32, 16, 8, 4, 2, 6, 3, 7, 12 };
    int i;

    if (pose == 'd') {
        return frames <= 2 ? 12 : frames <= 4 ? 10 : 11;
    }
    for (i = 1; i < 10; i++) {
        if (k[i] == frames) {
            return i;
        }
    }
    return 3;
}

/* The pace of a game's walk: the frames of a tile and how it is drawn. */
static int pace(const Act *a, int *speed)
{
    int k;

    if (a != NULL && a->p[a->n - 1].pose == 'f') {  /* (a flight: as fast as its last frames) */
        const Pt *p = &a->p[a->n - 1], *q = &a->p[a->n - 5];
        const float d = (fabsf(p->fx - q->fx) + fabsf(p->fz - q->fz)) / 4.0f;

        *speed = 3;
        k = d > 0.5f ? (int)(16.0f / d + 0.5f) : STEP_FRAMES;
        return k < 1 ? 1 : k > STEP_FRAMES ? STEP_FRAMES : k;
    }
    for (k = 1; a != NULL && k < a->n; k++) {
        const Pt *p = &a->p[k], *q = &a->p[k - 1];

        if ((p->x != q->x || p->z != q->z) && p->f > 0) {
            const int tiles = abs(p->x - q->x) + abs(p->z - q->z);

            *speed = speed_of(p->f, p->pose);
            return p->f / tiles > 0 ? p->f / tiles : 1;
        }
    }
    *speed = 3;
    return STEP_FRAMES;
}

/* The frames of a walk up to its last step (the turns after it are not walked), 0 when it goes nowhere. */
static int moves_for(const Act *a)
{
    int k, t = 0, end = 0;

    for (k = 1; a->kind == 'W' && k < a->n; k++) {
        t += a->p[k].f;
        if (a->p[k].x != a->p[k - 1].x || a->p[k].z != a->p[k - 1].z) {
            end = t;
        }
    }
    return a->kind == 'W' && a->p[a->n - 1].pose == 'f' ? t : end;
}

/* frames into a walk of `step` frames a tile */
static void along(const int (*p)[2], int n, int frames, int step, int speed, Stand *w)
{
    float tiles = (float)frames / (float)step;
    int i;

    w->x = (float)p[0][0];
    w->z = (float)p[0][1];
    w->speed = speed;
    w->since = frames;
    w->up = w->air ? w->up : 0.0f;
    w->mark = 0;
    for (i = 1; i < n && tiles > 0.0f; i++) {
        const int d[2][2] = { { p[i][0] - p[i - 1][0], 0 }, { 0, p[i][1] - p[i - 1][1] } };
        int k;

        /* (a leg that is not straight, its point being dragged: along x first) */
        for (k = 0; k < 2 && tiles > 0.0f; k++) {
            const float len = (float)(abs(d[k][0]) + abs(d[k][1]));
            float part = len > 0.0f ? tiles / len : 1.0f;

            if (len <= 0.0f) {
                continue;
            }
            part = part > 1.0f ? 1.0f : part;
            w->x = (float)(p[i - 1][0] + (k == 1 ? d[0][0] : 0)) + (float)d[k][0] * part;
            w->z = (float)p[i - 1][1] + (float)d[k][1] * part;
            w->dir = dir_of_step(d[k][0], d[k][1], w->dir);
            tiles -= len;
        }
    }
}

/* The picture of a character in a version (its object code), -1 unknown. */
static int code_of(const Scene *s, const Version *v, int obj)
{
    int i, code = -1;

    for (i = v->who0; i < v->who0 + v->nwho; i++) {
        code = s->who[i].obj == obj ? s->who[i].code : code;
    }
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];

        code = a->kind == 'N' && a->obj == obj && a->p[0].f > 0 ? a->p[0].f : code;
    }
    return code;
}

/* Does a change let its character walk into view? */
static int walks_in(char kind)
{
    return kind == 'e' || kind == 'a';
}

/* A character removed (act i) and added again later as another one with the same picture, or the other way round (an
 * arrival's removal before it): that act, -1 none. */
static int same_person(const Scene *s, const Version *v, int i)
{
    const Act *a = &s->act[v->act0 + i];
    const int dir = a->kind == 'D' ? 1 : -1, code = code_of(s, v, a->obj);
    const char want = a->kind == 'D' ? 'N' : 'D';
    int k;

    for (k = i + dir; (a->kind == 'D' || a->kind == 'N') && code >= 0 && k >= 0 && k < v->nact; k += dir) {
        const Act *b = &s->act[v->act0 + k];

        if (b->kind != 'C' && code_of(s, v, b->obj) == code) {
            return b->kind == want ? k : -1;
        }
    }
    return -1;
}

/* A character of the version that only stands there and looks like the one act i removes (its double: the one that
 * walks up to where the other stands): its index in who, the nearest; -1 none. */
static int stands_there(const Scene *s, const Version *v, int i)
{
    const Act *a = &s->act[v->act0 + i];
    const int code = a->kind == 'D' ? code_of(s, v, a->obj) : -1;
    int k, m, best = -1, far = 25;

    for (k = v->who0; code >= 0 && k < v->who0 + v->nwho; k++) {
        const Who *w = &s->who[k];
        const int d = abs(w->x - a->p[0].x) + abs(w->z - a->p[0].z);
        int acts = w->obj == a->obj;

        for (m = 0; m < v->nact; m++) {
            acts |= s->act[v->act0 + m].kind != 'C' && s->act[v->act0 + m].obj == w->obj;
        }
        if (!acts && w->code == code && d < far) {
            far = d;
            best = k;
        }
    }
    return best;
}

#define ACTS 1024
typedef struct Plan {
    int at[ACTS];                   /* when each act starts */
    int glue[ACTS];                 /* a walk: the act that removes or moves its character and lets it walk on; that
                                       act: the walk; -1 none */
    int from[ACTS], len[ACTS];      /* a change's own walk: when it starts and how long it is */
    int step[ACTS], speed[ACTS];    /* ... and its pace */
    int skip[ACTS];                 /* a walk in: the frames of it this screen does not need */
    float aspect;                   /* the screen it is for; 0: every walk whole */
    int pair[ACTS];                 /* a removal joined with an arrival: the other one, else -1 */
    int twin[ACTS];                 /* a removal joined with one that stands there: its index in who, else -1 */
    int total;
} Plan;

/* The walk of the same character next to act i: the last before it (dir -1) or the first after it (dir 1), not past
 * another arrival, removal or move of it. */
static int walk_beside(const Scene *s, const Version *v, int i, int dir)
{
    const int obj = s->act[v->act0 + i].obj;
    int k;

    for (k = i + dir; k >= 0 && k < v->nact; k += dir) {
        const Act *a = &s->act[v->act0 + k];

        if (a->obj != obj || a->kind == 'C') {
            continue;
        }
        if (a->kind != 'W') {
            return -1;
        }
        if (moves_for(a) > 0) {
            return k;
        }
    }
    return -1;
}

/* Does the screen of the plan show a character on a tile at that time?  (the editor's: it has the map and the camera;
 * acts: how many of the version's the plan has placed so far) */
static int shown(Scene *s, const Version *v, const Plan *p, int acts, int t, float px, float pz, int x, int z);
static void player_at(Scene *s, const Version *v, const Plan *p, int t, float *x, float *z);

/* A walk's tiles, one after the other; how many. */
static int tiles_of(const Edit *e, int out[][2], int cap)
{
    int i, n = 0;

    for (i = 0; i < e->npts && n < cap; i++) {
        int x = e->pts[i][0], z = e->pts[i][1];

        if (i == 0) {
            out[n][0] = x;
            out[n++][1] = z;
            continue;
        }
        while (n < cap && (out[n - 1][0] != x || out[n - 1][1] != z)) {
            int dx = x - out[n - 1][0], dz = z - out[n - 1][1];

            /* (a corner is reached along x first, then along z) */
            out[n][0] = out[n - 1][0] + (dx > 0 ? 1 : dx < 0 ? -1 : 0);
            out[n][1] = out[n - 1][1] + (dx != 0 ? 0 : dz > 0 ? 1 : dz < 0 ? -1 : 0);
            n++;
        }
    }
    return n;
}

/* Cuts act i's own walk to the plan's screen: out, to a tile past the first one it does not show; in, from a tile
 * before the last one it does not show. */
static void cut(Scene *s, const Version *v, Plan *p, int i, int t, int in)
{
    const Act *a = &s->act[v->act0 + i];
    const Edit *e = edit_of(s, a);
    static int q[400][2];
    int n, k, last = -1;

    p->skip[i] = 0;
    if (p->aspect <= 0.0f || e == NULL || e->npts < 2) {
        return;
    }
    n = tiles_of(e, q, 400);
    if (in) {
        for (k = 0; k < n; k++) {
            if (!shown(s, v, p, i, t, (float)a->px, (float)a->pz, q[k][0], q[k][1])) {
                last = k;
            }
        }
        if (last > 1) {
            p->skip[i] = (last - 1) * p->step[i];
            p->len[i] -= p->skip[i];
        }
        return;
    }
    for (k = 1; k < n - 1 && last < 0; k++) {   /* (out of view there and a tile on) */
        int j, seen = 0;

        for (j = k - 1; j <= k && !seen; j++) {
            float px, pz;

            player_at(s, v, p, t + j * p->step[i], &px, &pz);
            seen = shown(s, v, p, v->nact, t + j * p->step[i], px, pz, q[j][0], q[j][1]);
        }
        last = seen ? -1 : k;
    }
    if (last >= 0) {
        p->len[i] = last * p->step[i];
    }
}

/* Where a character that is there from the start stands instead, NULL on its own place. */
static Edit *spot_of(Scene *s, const Who *w)
{
    int i;

    for (i = 0; i < s->nedit; i++) {
        Edit *e = &s->edit[i];

        if (e->kind == 's' && e->obj == w->obj && e->fx == w->x && e->fz == w->z && e->npts > 0) {
            return e;
        }
    }
    return NULL;
}

/* The character an act is the first of, when it stands there from the start, NULL else. */
static const Who *first_of(const Scene *s, const Version *v, int i)
{
    const int obj = s->act[v->act0 + i].obj;
    int k;

    for (k = 0; k < i; k++) {
        const Act *a = &s->act[v->act0 + k];

        if (a->obj == obj && a->kind != 'C' && !(a->kind == 'W' && moves_for(a) == 0)) {
            return NULL;
        }
    }
    for (k = v->who0; k < v->who0 + v->nwho; k++) {
        if (s->who[k].obj == obj) {
            return &s->who[k];
        }
    }
    return NULL;
}

/* The frames a walk waits before its first step. */
static int head_of(const Act *a)
{
    int k, t = 0;

    for (k = 1; k < a->n; k++) {
        if (a->p[k].x != a->p[k - 1].x || a->p[k].z != a->p[k - 1].z) {
            return t;
        }
        t += a->p[k].f;
    }
    return 0;
}

/* By how much a character stands elsewhere than in the game before act i, after another way that ends elsewhere or an
 * arrival at another spot: its later walks are steps from where it stands, so they shift along. */
static void moved_by(Scene *s, const Version *v, int i, int *dx, int *dz)
{
    const int obj = s->act[v->act0 + i].obj;
    int k;

    *dx = *dz = 0;
    for (k = v->who0; k < v->who0 + v->nwho; k++) {
        const Edit *e = s->who[k].obj == obj ? spot_of(s, &s->who[k]) : NULL;

        if (e != NULL) {
            *dx = e->pts[0][0] - s->who[k].x;
            *dz = e->pts[0][1] - s->who[k].z;
        }
    }
    for (k = 0; k < i; k++) {
        const Act *a = &s->act[v->act0 + k];
        const Edit *e = a->obj == obj && (a->kind == 'W' || a->kind == 'N') ? edit_of(s, a) : NULL;

        if (a->obj == obj && a->kind != 'W') {
            const int own = a->kind == 'N' && e != NULL && walks_in(e->kind) && e->npts > 0;

            *dx = own ? e->pts[e->npts - 1][0] - a->p[0].x : 0;
            *dz = own ? e->pts[e->npts - 1][1] - a->p[0].z : 0;
        } else if (e != NULL && e->kind == 'w' && e->npts > 1) {
            *dx = e->pts[e->npts - 1][0] - a->p[a->n - 1].x;
            *dz = e->pts[e->npts - 1][1] - a->p[a->n - 1].z;
        }
    }
}

static int flight_next(const Scene *s, const Version *v, int i);

/* The first walk of its own of an arrival that comes in with it (change a), -1 none. */
static int own_walk(Scene *s, const Version *v, int i)
{
    const Act *a = &s->act[v->act0 + i];
    const Edit *e = a->kind == 'N' ? edit_of(s, a) : NULL;

    return e != NULL && e->kind == 'a' && e->npts > 1 && flight_next(s, v, i) < 0 ? walk_beside(s, v, i, 1) : -1;
}

/* The arrival that comes in with walk i, -1 none. */
static int comes_with(Scene *s, const Version *v, int i)
{
    int k;

    if (s->act[v->act0 + i].kind != 'W' || moves_for(&s->act[v->act0 + i]) == 0) {
        return -1;
    }
    for (k = i - 1; k >= 0; k--) {
        if (s->act[v->act0 + k].obj == s->act[v->act0 + i].obj && s->act[v->act0 + k].kind == 'N') {
            return own_walk(s, v, k) == i ? k : -1;
        }
    }
    return -1;
}

/* The frames a walk only waits before its first step (nobody sees them of one that comes in: it uses them to come);
 * 0 when it turns, or shows a mark, there. */
static int head_free(const Act *a)
{
    int k, t = 0;

    for (k = 1; k < a->n && a->p[k].x == a->p[k - 1].x && a->p[k].z == a->p[k - 1].z; k++) {
        if (a->p[k].pose != '-' || a->p[k].dir >= 0 || a->p[k].hide != 0 || a->p[k].f == 0) {
            return 0;
        }
        t += a->p[k].f;
    }
    return t;
}

/* Those who come in with their own first walks at the moment of walk i: each starts out of the plan's screen, and all
 * of them as much further out as the one with the farthest to come, so they keep their distances.  Answers how much
 * later their own walks begin (the frames they only wait for there count). */
static int come_in(Scene *s, const Version *v, Plan *p, int i, int t)
{
    static int q[400][2];
    int j, late = 0;

    for (j = i; j < v->nact && s->act[v->act0 + j].t == s->act[v->act0 + i].t; j++) {
        const Act *a = &s->act[v->act0 + j];
        const int k = comes_with(s, v, j);
        int n, m, last = 0;

        if (k < 0) {
            continue;
        }
        n = tiles_of(edit_of(s, &s->act[v->act0 + k]), q, 400);
        for (m = 0; m < n && p->aspect > 0.0f; m++) {
            last = shown(s, v, p, i, t, (float)a->px, (float)a->pz, q[m][0], q[m][1]) ? last : m;
        }
        m = (n - 1 - (last > 1 ? last - 1 : 0)) * p->step[k] - head_free(a);
        late = m > late ? m : late;
    }
    for (j = i; j < v->nact && s->act[v->act0 + j].t == s->act[v->act0 + i].t; j++) {
        const int k = comes_with(s, v, j);

        if (k >= 0) {
            const int whole = p->len[k], len = (late + head_free(&s->act[v->act0 + j])) / p->step[k] * p->step[k];

            p->len[k] = len < whole ? len : whole;
            p->skip[k] = whole - p->len[k];
        }
    }
    return late;
}

/* The tile a walk in starts on, on the plan's screen. */
static int start_tile(Scene *s, const Version *v, const Plan *p, int i, int out[2])
{
    static int q[400][2];
    const Edit *e = edit_of(s, &s->act[v->act0 + i]);
    const int n = e != NULL && e->kind == 'e' ? tiles_of(e, q, 400) : 0, k = p->step[i] > 0 ? p->skip[i] / p->step[i] : 0;

    if (n < 2 || k >= n) {
        return 0;
    }
    out[0] = q[k][0];
    out[1] = q[k][1];
    return 1;
}

/* Nobody starts a walk in on another's tile: the later one starts further out on its way. */
static void apart(Scene *s, const Version *v, Plan *p, int i)
{
    int k, a[2], b[2], again = 1;

    while (again && start_tile(s, v, p, i, a)) {
        again = 0;
        for (k = 0; k < i; k++) {
            if (s->act[v->act0 + k].obj != s->act[v->act0 + i].obj && start_tile(s, v, p, k, b) && a[0] == b[0] && a[1] == b[1]
                && p->skip[i] >= p->step[i] && p->step[i] > 0) {
                p->skip[i] -= p->step[i];
                p->len[i] += p->step[i];
                again = 1;
                break;
            }
        }
    }
}

/* The door a tile belongs to, -1 none. */
static int door_at(const Scene *s, int x, int z)
{
    int i;

    for (i = 0; i < s->ndoor; i++) {
        const int *d = s->door[i];

        if (x >= d[0] && x < d[0] + d[2] && z >= d[1] && z < d[1] + d[3]) {
            return i;
        }
    }
    return -1;
}

/* How the game's own scenes let a character go through a door: it steps onto the doorway and vanishes as the step ends.
 * At a tall gate at the side (one tile wide, three deep: a street's end) it goes a tile past the doorway.  The x of the
 * tile it vanishes on there, coming from x. */
static int door_tall(const Scene *s, int door)
{
    return door >= 0 && s->door[door][2] == 1 && s->door[door][3] > 1;
}

static int door_past(const Scene *s, int door, int x)
{
    return s->door[door][0] + (x >= s->door[door][0] ? -1 : 1);
}

/* The door a walk into one ends at, by its last tile; -1 none. */
static int door_of(const Scene *s, int x, int z)
{
    int d = door_at(s, x, z), k;

    for (k = -1; k <= 1 && d < 0; k += 2) {
        d = door_at(s, x + k, z);
        d = door_tall(s, d) ? d : -1;
    }
    return d;
}

/* The frames of a walk until it vanishes in that door, -1 when it does not come there. */
static int door_on(const Scene *s, const Act *a, int door)
{
    int k, t = 0;

    for (k = 0; a->kind == 'W' && door >= 0 && k < a->n; k++) {
        const int x = a->p[k].x, z = a->p[k].z;

        t += a->p[k].f;
        if (door_tall(s, door) ? x == door_past(s, door, a->p[0].x) && z >= s->door[door][1] && z < s->door[door][1] + s->door[door][3]
                               : door_at(s, x, z) == door) {
            return t;
        }
    }
    return -1;
}

/* The flight an arrival begins with, -1 none. */
static int flight_next(const Scene *s, const Version *v, int i)
{
    const int w = s->act[v->act0 + i].kind == 'N' ? walk_beside(s, v, i, 1) : -1;

    return w >= 0 && s->act[v->act0 + w].p[s->act[v->act0 + w].n - 1].pose == 'f' ? w : -1;
}

static int comes_in(Scene *s, const Act *a, int newer)
{
    const Edit *e = newer && a->kind == 'J' ? edit_of(s, a) : NULL;

    return e != NULL && e->kind == 'e';
}

/* When each act starts, with the changes (newer) or without.  A walk glued to another holds nothing up; a character
 * that is still on its way when the scene walks it again is waited for. */
static int plan(Scene *s, const Version *v, int newer, Plan *p)
{
    struct { int obj, until; } busy[PEOPLE];
    int i, k, shift = 0, nbusy = 0, late = 0, late_t = -1;

    p->total = 0;
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];
        const Edit *e = newer ? edit_of(s, a) : NULL;

        p->glue[i] = p->pair[i] = p->twin[i] = -1;
        p->from[i] = p->len[i] = p->skip[i] = 0;
        p->step[i] = STEP_FRAMES;
        p->speed[i] = 3;
        if (e == NULL || e->npts < 2) {
            continue;
        }
        if (e->kind == 'l' || e->kind == 'j' || e->kind == 'd') {
            k = walk_beside(s, v, i, -1);
            if (k >= 0 && p->glue[k] < 0) {
                p->glue[i] = k;
                p->glue[k] = i;
            }
        } else {
            k = a->kind == 'N' || (a->kind == 'J' && e->kind == 'e') ? walk_beside(s, v, i, 1) : a->kind == 'W' ? i : walk_beside(s, v, i, -1);
        }
        p->step[i] = pace(k >= 0 ? &s->act[v->act0 + k] : NULL, &p->speed[i]);
        p->len[i] = walk_tiles((const int (*)[2])e->pts, e->npts) * p->step[i] + (a->kind == 'W' ? head_of(a) : 0);
    }
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];
        const Edit *e = newer && a->kind == 'D' ? edit_of(s, a) : NULL;

        if (e != NULL && (e->kind == 'j' || e->kind == 'J') && (k = same_person(s, v, i)) >= 0) {
            p->pair[i] = k;
            p->pair[k] = i;
        } else if (e != NULL && (e->kind == 'j' || e->kind == 'J')) {
            p->twin[i] = stands_there(s, v, i);
        }
    }
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];
        int b, end, with = -1;

        if (late > 0 && a->t > late_t) {        /* (the scene waited for those who came in) */
            shift += late;
            late = 0;
        }
        if (a->kind == 'N' || comes_in(s, a, newer)) {
            /* those added at the same moment walk in together, each to be there when its own walk starts */
            int hold = 0, j;

            for (j = i; j < v->nact && s->act[v->act0 + j].t == a->t
                        && (s->act[v->act0 + j].kind == 'N' || comes_in(s, &s->act[v->act0 + j], newer)); j++) {
                const Edit *o = newer ? edit_of(s, &s->act[v->act0 + j]) : NULL;
                int w = walk_beside(s, v, j, 1), room = w >= 0 ? s->act[v->act0 + w].t - a->t : 0;

                p->at[j] = a->t + shift;
                if (o != NULL && o->kind == 'e') {
                    cut(s, v, p, j, p->at[j], 1);
                    apart(s, v, p, j);
                }
                if (o == NULL || o->kind != 'a') {
                    hold = p->len[j] - room > hold ? p->len[j] - room : hold;
                }
            }
            shift += hold;
            p->total = a->t + shift > p->total ? a->t + shift : p->total;
            i = j - 1;
            continue;
        }
        for (b = 0; b < nbusy && busy[b].obj != a->obj; b++) {
        }
        p->at[i] = a->t + shift;
        if (newer && a->kind == 'W') {
            with = comes_with(s, v, i);
        }
        if (with >= 0 && a->t != late_t) {
            late = come_in(s, v, p, i, p->at[i]);
            late_t = a->t;
        }
        p->at[i] += with >= 0 ? late : 0;
        if (a->kind == 'W' && b < nbusy && moves_for(a) > 0 && busy[b].until > p->at[i]) {
            shift += busy[b].until - p->at[i];
            p->at[i] = a->t + shift;
        }
        end = p->at[i] + (a->kind == 'W' || a->kind == 'C' ? a->len : 0);
        if (a->kind == 'W' && p->len[i] > 0) {
            shift += p->len[i] > a->len ? p->len[i] - a->len : 0;
            end = p->at[i] + p->len[i];
        }
        if (a->kind == 'W' && p->glue[i] >= 0) {
            k = p->glue[i];
            p->from[k] = p->at[i] + (p->len[i] > 0 ? p->len[i] : moves_for(a));
            if (p->len[i] == 0) {
                const Edit *o = edit_of(s, &s->act[v->act0 + k]);
                const int in = o != NULL && o->kind == 'd' ? door_on(s, a, door_of(s, o->pts[o->npts - 1][0], o->pts[o->npts - 1][1])) : -1;

                if (in >= 0) {          /* (its own walk comes to the door: it vanishes on the way) */
                    p->from[k] = p->at[i] + in;
                    p->len[k] = 0;
                }
            }
            end = p->from[k] + p->len[k];
            if (b == nbusy && nbusy < PEOPLE) {
                nbusy++;
            }
            if (b < PEOPLE) {
                busy[b].obj = p->pair[k] >= 0 ? s->act[v->act0 + p->pair[k]].obj : a->obj;
                busy[b].until = end;
            }
        } else if (a->kind != 'W' && p->len[i] > 0 && p->glue[i] < 0) {
            p->from[i] = p->at[i];
            end = p->at[i] + p->len[i];
            shift += a->kind == 'J' ? p->len[i] : 0;
        }
        p->total = end > p->total ? end : p->total;
    }
    for (i = 0; i < v->nact; i++) {     /* (a removed one's walk holds nothing up: cut when the rest is known) */
        if (s->act[v->act0 + i].kind == 'D' && p->len[i] > 0 && p->pair[i] < 0 && p->twin[i] < 0) {
            cut(s, v, p, i, p->from[i], 0);
        }
    }
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];

        if (a->kind == 'N' || comes_in(s, a, newer)) {
            /* (one that stands where it appears walks nowhere: there until the scene adds it) */
            int w = walk_beside(s, v, i, 1);

            p->from[i] = p->len[i] > 0 && w >= 0 ? p->at[w] - p->len[i] : p->at[i];
            if (newer && own_walk(s, v, i) >= 0) {
                p->from[i] += head_of(&s->act[v->act0 + w]);
            }
        }
    }
    return p->total;
}

/* One act of the game's own at frame f since it began. */
static void act_at(const Act *a, int f, Stand *w)
{
    int j, since = 0;

    for (j = 0; j < a->n; j++) {
        const Pt *p = &a->p[j], *q = j > 0 ? &a->p[j - 1] : p;
        int moving = p->pose == 'w' || p->pose == 'd';

        w->dir = p->dir >= 0 ? p->dir : w->dir;
        w->mark = p->pose == 'm';
        if (p->pose == 'f') {
            w->air = 1;
            w->gx = a->px;
            w->gz = a->pz;
            w->speed = 0;
            w->x = (p->fx - 8.0f) / 16.0f;
            w->z = (p->fz - 8.0f) / 16.0f;
            w->up = p->fy;
            if (f < p->f) {
                return;
            }
            f -= p->f;
            continue;
        }
        w->air = 0;
        w->speed = moving ? speed_of(p->f, p->pose) : 0;
        since = moving ? since : 0;
        if (p->f > 0 && f < p->f) {
            float k = (float)f / (float)p->f;

            w->x = (float)q->x + (float)(p->x - q->x) * k;
            w->z = (float)q->z + (float)(p->z - q->z) * k;
            w->up = p->pose == 'j' ? 4.0f * k * (1.0f - k) * 8.0f : 0.0f;
            w->since = since + f;
            return;
        }
        f -= p->f;
        since += moving ? p->f : 0;
        w->x = (float)p->x;
        w->z = (float)p->z;
        w->up = 0.0f;
        if (a->obj != PLAYER) {
            w->on = !p->hide;
        }
        if (p->pose == 'm' && f < 20) {     /* (the mark over the head stays a moment) */
            w->speed = 0;
            return;
        }
    }
    w->speed = 0;
    w->mark = 0;
}

/* The player's tile at frame t of a plan. */
static void player_at(Scene *s, const Version *v, const Plan *p, int t, float *x, float *z)
{
    Stand w;
    int i;

    memset(&w, 0, sizeof w);
    w.x = (float)v->px;
    w.z = (float)v->pz;
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];

        if (a->obj == PLAYER && a->kind != 'C' && t >= p->at[i]) {
            act_at(a, t - p->at[i], &w);
        }
    }
    *x = w.x;
    *z = w.z;
}

/* Everybody at frame t (0: the scene starts; from -PRE_ROLL).  lead: the tiles the player walks from a trigger's copy
 * to the trigger (NULL: none). */
static int stand_all(Scene *s, const Version *v, int t, int newer, const Plan *pl, const int (*lead)[2], int nlead, Stand *out)
{
    int n = 0, i, j;

    memset(out, 0, PEOPLE * sizeof *out);
    out[n].obj = PLAYER;
    out[n].code = 1;
    out[n].dir = 1;
    out[n].on = 1;
    out[n].x = (float)v->px;
    out[n].z = (float)v->pz;
    if (nlead > 1 && t < 0) {
        int len = walk_tiles(lead, nlead) * STEP_FRAMES;

        along(lead, nlead, t + len > 0 ? t + len : 0, STEP_FRAMES, 3, &out[n]);
        out[n].speed = t + len > 0 ? 3 : 0;
    }
    n++;
    for (i = v->who0; i < v->who0 + v->nwho && n < PEOPLE; i++) {
        const Who *w = &s->who[i];
        int first = 0;

        for (j = 0; j < v->nact && first == 0; j++) {   /* a character the scene adds is not there before */
            if (s->act[v->act0 + j].obj == w->obj) {
                first = s->act[v->act0 + j].kind == 'N' ? 1 : 2;
            }
        }
        out[n].obj = w->obj;
        out[n].code = w->code;
        out[n].dir = w->dir & 3;
        out[n].x = (float)w->x;
        out[n].z = (float)w->z;
        if (newer && spot_of(s, w) != NULL) {
            const Edit *e = spot_of(s, w);

            out[n].ox = e->pts[0][0] - w->x;
            out[n].oz = e->pts[0][1] - w->z;
            out[n].x = (float)e->pts[0][0];
            out[n].z = (float)e->pts[0][1];
        }
        out[n].on = first != 1;
        for (j = 0; j < v->nact; j++) {     /* (joined with one that walks up to it: there from when that one arrives) */
            if (pl->twin[j] == i && t < pl->from[j] + pl->len[j]) {
                out[n].on = 0;
            }
        }
        n++;
    }
    for (i = 0; i < v->nact; i++) {
        const Act *a = &s->act[v->act0 + i];
        const Edit *e = newer ? edit_of(s, a) : NULL;
        const int (*pts)[2] = e != NULL ? (const int (*)[2])e->pts : NULL;
        int wl = pl->len[i], f = t - pl->at[i], g;
        Stand *w = NULL;

        if (a->kind == 'C') {
            continue;
        }
        for (j = 0; j < n; j++) {
            if (out[j].obj == a->obj) {
                w = &out[j];
            }
        }
        if (w == NULL && n < PEOPLE) {
            w = &out[n++];
            w->obj = a->obj;
            w->code = 10;
            w->dir = 1;
            w->x = (float)a->p[0].x;
            w->z = (float)a->p[0].z;
        }
        if (w == NULL) {
            continue;
        }
        if (a->kind == 'N' && a->p[0].f > 0) {
            w->code = a->p[0].f;
        }
        if (newer && a->kind == 'W' && (j = comes_with(s, v, i)) >= 0 && t < pl->from[j] + pl->len[j]) {
            continue;                   /* (it is still on its way in) */
        }
        if (a->kind == 'J' && e != NULL && e->kind == 'e' && e->npts > 1 && f >= 0) {
            /* teleported into view: it walks in instead */
            if (t < pl->from[i]) {
                continue;
            }
            w->x = (float)a->p[a->n - 1].x;
            w->z = (float)a->p[a->n - 1].z;
            w->speed = 0;
            w->glued = 0;
            w->on = 1;
            w->dir = a->p[a->n - 1].dir >= 0 ? a->p[a->n - 1].dir : w->dir;
            if (t < pl->from[i] + wl) {
                along(pts, e->npts, t - pl->from[i] + pl->skip[i], pl->step[i], pl->speed[i], w);
            }
            continue;
        }
        if (a->kind == 'N' && e != NULL && (e->kind == 'f' || walks_in(e->kind))) {
            const int w2 = flight_next(s, v, i);     /* (one that flies does not walk in: it appears as it flies) */

            if (w2 >= 0 && t < pl->at[w2]) {
                w->on = 0;
                continue;
            }
        }
        if (a->kind == 'N' && e != NULL && e->npts > 0 && f >= 0 && t < pl->from[i]) {
            continue;                   /* (not in yet: it starts in when its way fits before its own walk) */
        }
        if (f < 0) {
            continue;
        }
        if (a->kind == 'N' && pl->pair[i] >= 0 && t < pl->from[pl->pair[i]] + pl->len[pl->pair[i]]) {
            w->x = (float)a->p[0].x;        /* (joined: the one that was removed is still on its way here) */
            w->z = (float)a->p[0].z;
            w->on = 0;
            continue;
        }
        g = pl->glue[i];
        if (a->kind == 'W' && moves_for(a) == 0 && w->glued) {
            continue;                   /* (it is walking on: the turns where it stopped are not shown) */
        }
        if (a->kind == 'W' && g >= 0 && t >= pl->from[g]) {
            /* it walks on from its last step: the walk the change of its removal (or move) has */
            const Act *b = &s->act[v->act0 + g];
            const Edit *o = edit_of(s, b);
            const int f2 = t - pl->from[g];

            act_at(a, pl->from[g] - pl->at[i], w);
            w->x += (float)w->ox;
            w->z += (float)w->oz;
            w->glued = 1;
            if (pl->len[g] == 0 && b->kind == 'D') {
                w->on = 0;
                continue;
            }
            along((const int (*)[2])o->pts, o->npts, f2 < pl->len[g] ? f2 : pl->len[g], pl->step[g], pl->speed[g], w);
            if (f2 >= pl->len[g]) {
                w->speed = 0;
                w->on = b->kind != 'D' || (pl->pair[g] >= 0 && t < pl->at[pl->pair[g]]);
            }
            continue;
        }
        if (a->kind != 'W' && g >= 0) {
            if (a->kind == 'J' && t >= pl->from[i] + wl) {
                w->x = (float)a->p[a->n - 1].x;
                w->z = (float)a->p[a->n - 1].z;
                w->dir = a->p[a->n - 1].dir >= 0 ? a->p[a->n - 1].dir : w->dir;
                w->speed = 0;
                w->glued = 0;
            }
            continue;
        }
        w->speed = 0;
        w->mark = 0;
        w->up = w->air && (a->kind == 'D' || (a->kind == 'W' && wl == 0)) ? w->up : 0.0f;
        w->air = a->kind == 'D' || (a->kind == 'W' && wl == 0) ? w->air : 0;
        w->glued = 0;
        if (a->kind == 'N') {
            w->on = 1;
            w->dir = a->p[0].dir >= 0 ? a->p[0].dir : w->dir;
            w->x = (float)a->p[0].x;
            w->z = (float)a->p[0].z;
            if (e != NULL && walks_in(e->kind) && e->npts > 0) {
                w->x = (float)pts[e->npts - 1][0];
                w->z = (float)pts[e->npts - 1][1];
            }
            if (wl > 0 && t < pl->from[i] + wl) {
                along(pts, e->npts, t - pl->from[i] + pl->skip[i], pl->step[i], pl->speed[i], w);
            }
        } else if (a->kind == 'J') {
            w->x = (float)a->p[a->n - 1].x;
            w->z = (float)a->p[a->n - 1].z;
            w->dir = a->p[a->n - 1].dir >= 0 ? a->p[a->n - 1].dir : w->dir;
            if (f < wl) {
                along(pts, e->npts, f, pl->step[i], pl->speed[i], w);
            }
        } else if (a->kind == 'D') {
            w->on = f < wl || (pl->pair[i] >= 0 && t < pl->at[pl->pair[i]]);
            if (w->on && wl > 0) {
                along(pts, e->npts, f, pl->step[i], pl->speed[i], w);
            }
        } else if (wl > 0 && f < head_of(a)) {
            act_at(a, f, w);                    /* (the waits and marks before its first step are the game's) */
            w->x = (float)pts[0][0];
            w->z = (float)pts[0][1];
        } else if (wl > 0) {
            along(pts, e->npts, f - head_of(a), pl->step[i], pl->speed[i], w);
            if (f >= wl) {
                act_at(a, 1 << 20, w);          /* (the turns at its end) */
                w->x = (float)pts[e->npts - 1][0];
                w->z = (float)pts[e->npts - 1][1];
            }
            w->ox = pts[e->npts - 1][0] - a->p[a->n - 1].x;
            w->oz = pts[e->npts - 1][1] - a->p[a->n - 1].z;
        } else if (a->p[a->n - 1].pose == 'f') {
            w->ox = w->oz = 0;
            act_at(a, f, w);
        } else {
            act_at(a, f, w);
            w->x += (float)w->ox;
            w->z += (float)w->oz;
        }
        if (a->kind != 'W') {
            w->ox = w->oz = 0;
        }
        if (a->kind == 'N' && e != NULL && walks_in(e->kind) && e->npts > 0) {
            w->ox = pts[e->npts - 1][0] - a->p[0].x;
            w->oz = pts[e->npts - 1][1] - a->p[0].z;
        }
    }
    return n;
}

/* The cell of a character's sheet now, 0x4000 set when mirrored; -1: the standing picture. */
static int cell_of(int anim, const Stand *w)
{
    const Cells *c;
    int k = w->speed * 4 + (w->dir & 3), f, i;

    if (anim < 0 || anim >= 30 || g_nanim[anim] == 0) {
        return -1;
    }
    if (k >= g_nanim[anim]) {
        k = (w->speed > 0 && 12 + (w->dir & 3) < g_nanim[anim] ? 12 : 0) + (w->dir & 3);
    }
    k = k < g_nanim[anim] ? k : 0;
    c = &g_anim[anim][k];
    if (c->n == 0) {
        return -1;
    }
    f = c->total > 0 ? w->since % c->total : 0;
    for (i = 0; i < c->n - 1 && f >= c->frames[i]; i++) {
        f -= c->frames[i];
    }
    return c->cell[w->speed > 0 ? i : 0];
}

#endif
