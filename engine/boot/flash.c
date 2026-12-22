/*
 * engine/boot/flash.c -- a test switch: frames that flash
 * (docs/test-switches.md).
 */

#include "boot.h"

/*
 * The flash watch (#5): a player saw single frames of garbage tiles over
 * the one-screen world every few seconds (0.2.4, OpenGL, a GT 1030) that no
 * run here shows.  Each frame the upper screen's picture as the presenter
 * gets it (run->hi_top, the GPU's own output with the 2D on the GPU) is
 * kept with the 2D state behind it; when a frame differs strongly from the
 * frames on both sides of it while those two agree, the three frames' state
 * goes to <save dir>/eidos_flash.log and the first few events' pictures to
 * eidos_flash_<n>_<a|b|c>.png beside it, so a report carries the cause.
 * About 12k pixel compares a frame.  Off unless EIDOS_FLASH_WATCH=1 (#38:
 * it wrote its pictures into every player's saves folder).
 */
#define FLASH_PX ((size_t)256 * 192 * 4)

static struct {
    int state;                  /* 0 not looked at, 1 on, 2 off */
    u8 *pic[3];                 /* the last three upper screens, oldest first */
    char info[3][1024];
    u16 pow[3];                 /* POWCNT1: which engine is on top */
    u64 at[3];                  /* the frame each picture is from */
    int have;
    unsigned events;
    u64 last_event;
} g_flash;

/* The flash watch reads the upper screen's picture. */
int boot_flash_on(void)
{
    return g_flash.state == 1 || (g_flash.state == 0 && getenv("EIDOS_FLASH_WATCH") != NULL);
}

static int flash_far(const u8 *a, const u8 *b, int lim)
{
    int i, d = 0;

    for (i = 0; i < 3; i++) {
        int x = (int)a[i] - (int)b[i];

        if (x < 0) {
            x = -x;
        }
        if (x > d) {
            d = x;
        }
    }
    return d > lim;
}

static void flash_info(char *out, size_t size, u64 frame)
{
    int n, slot, i;
    size_t at;

    n = snprintf(out, size, "frame %llu dispcnt %08X/%08X powcnt %04X bgcnt %04X %04X %04X %04X / %04X %04X %04X %04X\n",
                 (unsigned long long)frame, bw_io_read32(0x04000000u), bw_io_read32(0x04001000u),
                 bw_io_read16(0x04000304u), bw_io_read16(0x04000008u), bw_io_read16(0x0400000Au),
                 bw_io_read16(0x0400000Cu), bw_io_read16(0x0400000Eu), bw_io_read16(0x04001008u),
                 bw_io_read16(0x0400100Au), bw_io_read16(0x0400100Cu), bw_io_read16(0x0400100Eu));
    at = n > 0 ? (size_t)n : 0u;
    for (slot = 0; slot < 2 && at < size; slot++) {
        const G2dGpuFrame *f = g2d_gpu_frame(slot);

        if (f == NULL) {
            continue;
        }
        n = snprintf(out + at, size - at, "  slot %d valid %d screen %d gen %u size %u obj %d l3 %d bright %04X skipped %d:",
                     slot, f->valid, f->screen, (unsigned)f->bgv_gen, (unsigned)f->bgv_size, f->obj_on,
                     f->l3_on, (unsigned)f->master_bright, g2d_gpu_cpu_skipped(slot));
        at += n > 0 ? (size_t)n : 0u;
        for (i = 0; i < 4 && at < size; i++) {
            const G2dGpuText *t = &f->text[i];

            if (!t->enabled) {
                continue;
            }
            n = snprintf(out + at, size - at, " bg%d[p%u %ux%u sz%u map %X chr %X %s scr %d,%d]", i,
                         (unsigned)t->priority, (unsigned)t->tiles_wide, (unsigned)t->tiles_high,
                         (unsigned)t->size_code, (unsigned)t->map_ofs, (unsigned)t->char_ofs,
                         t->bpp8 ? "8bpp" : "4bpp", (int)t->hofs, (int)t->vofs);
            at += n > 0 ? (size_t)n : 0u;
        }
        for (i = 0; i < 2 && at < size; i++) {
            const G2dGpuAffine *a = &f->affine[i];

            if (!a->enabled) {
                continue;
            }
            n = snprintf(out + at, size - at, " aff%d[bg%u map %X chr %X]", i, (unsigned)a->bg_index,
                         (unsigned)a->map_ofs, (unsigned)a->char_ofs);
            at += n > 0 ? (size_t)n : 0u;
        }
        if (at < size) {
            n = snprintf(out + at, size - at, "\n");
            at += n > 0 ? (size_t)n : 0u;
        }
    }
}

const char *boot_switch(BootSwitch *s, const char *name)
{
    if (!s->read) {
        const char *v = getenv(name);
        char *copy = v != NULL ? (char *)malloc(strlen(v) + 1u) : NULL;

        if (v != NULL && copy == NULL) {
            return v;               /* (no memory: ask again next time) */
        }
        if (copy != NULL) {
            strcpy(copy, v);
        }
        s->value = copy;
        s->read = 1;
    }
    return s->value;
}

void boot_flash_watch(BootRun *run, u64 frame)
{
    u8 *t;
    size_t i;
    int k, hits = 0;

    if (g_flash.state == 0) {
        const char *e = getenv("EIDOS_FLASH_WATCH");

        g_flash.state = e != NULL && e[0] != '\0' && e[0] != '0' ? 1 : 2;   /* off unless asked for (#38) */
    }
    {
        static int told;
        static BootSwitch flash_test;
        const char *ft = told < 2 ? boot_switch(&flash_test, "EIDOS_FLASH_TEST") : NULL;

        if (ft != NULL && (told == 0 || frame >= (u64)atol(ft))) {
            told++;
            fprintf(stderr, "eidos: flash watch: upper screen at %ux\n", (unsigned)run->hi_sn[0]);
            fprintf(stderr, "eidos: flash watch: state %d, screens at %ux, frame %llu\n", g_flash.state,
                    (unsigned)run->hi_n, (unsigned long long)frame);
        }
    }
    {
        /* EIDOS_G2D_LOG=N: the 2D state (as eidos_flash.log has it, and the
         * two MASTER_BRIGHT registers) to stderr every N frames */
        static long every = -2;

        if (every == -2) {
            const char *e = getenv("EIDOS_G2D_LOG");

            every = e != NULL ? atol(e) : 0;
        }
        if (every > 0 && frame % (u64)every == 0u) {
            char line[1024];
            u8 *scr = (u8 *)malloc((size_t)2 * 256 * 192 * 4);     /* (not static: the 32-bit image's room) */
            u32 uns[2] = { 0, 0 };

            flash_info(line, sizeof line, frame);
            if (scr != NULL) {
                (void)g2d_hw_render_dsmem(NULL, scr, scr + 256 * 192 * 4, uns);
                free(scr);
            }
            fprintf(stderr, "eidos: g2d: unsupported %X/%X bright %04X/%04X %s", (unsigned)uns[0], (unsigned)uns[1],
                    bw_io_read16(0x0400006Cu), bw_io_read16(0x0400106Cu), line);
        }
    }
    if (g_flash.state != 1 || run->hi_sn[0] != 1u || run->hi_top == NULL) {
        g_flash.have = 0;
        return;
    }
    if (g_flash.pic[0] == NULL) {
        for (k = 0; k < 3; k++) {
            g_flash.pic[k] = (u8 *)malloc(FLASH_PX);
            if (g_flash.pic[k] == NULL) {
                g_flash.state = 2;
                return;
            }
        }
    }
    {
        /* EIDOS_FLASH_TEST=N: frame N's picture gets garbage tiles over its
         * upper half, a stand-in for #5's, to check the watch */
        static long test = -2;

        if (test == -2) {
            const char *e = getenv("EIDOS_FLASH_TEST");

            test = e != NULL ? atol(e) : -1;
        }
        if (test >= 0 && (u64)test <= frame) {
            test = -1;              /* the first composed frame from N (fast forward skips some) */
            for (i = 0; i < FLASH_PX / 2; i += 4) {
                u32 tile = (u32)((i / 4) % 256 / 8 + (i / 4) / 256 / 8 * 32);

                run->hi_top[i] = (u8)(tile * 37u);
                run->hi_top[i + 1] = (u8)(tile * 91u);
                run->hi_top[i + 2] = (u8)(tile * 53u);
            }
        }
    }
    /* the oldest buffer takes this frame */
    t = g_flash.pic[0];
    g_flash.pic[0] = g_flash.pic[1];
    g_flash.pic[1] = g_flash.pic[2];
    g_flash.pic[2] = t;
    memcpy(t, run->hi_top, FLASH_PX);
    memmove(g_flash.info[0], g_flash.info[1], sizeof(g_flash.info[0]) * 2);
    g_flash.pow[0] = g_flash.pow[1];
    g_flash.pow[1] = g_flash.pow[2];
    g_flash.pow[2] = bw_io_read16(0x04000304u);
    g_flash.at[0] = g_flash.at[1];
    g_flash.at[1] = g_flash.at[2];
    g_flash.at[2] = frame;
    flash_info(g_flash.info[2], sizeof(g_flash.info[2]), frame);
    if (g_flash.have < 3) {
        g_flash.have++;
        return;
    }
    /* pic[1] against both neighbours, every 4th pixel */
    for (i = 0; i < FLASH_PX; i += 16) {
        const u8 *a = g_flash.pic[0] + i, *b = g_flash.pic[1] + i, *c = g_flash.pic[2] + i;

        if (flash_far(b, a, 60) && flash_far(b, c, 60) && !flash_far(a, c, 25)) {
            hits++;
        }
    }
    if (getenv("EIDOS_FLASH_TEST") != NULL && frame >= (u64)atol(getenv("EIDOS_FLASH_TEST"))
        && frame < (u64)atol(getenv("EIDOS_FLASH_TEST")) + 4u) {
        fprintf(stderr, "eidos: flash watch: frame %llu hits %d have %d pow %04X %04X %04X\n",
                (unsigned long long)frame, hits, g_flash.have, g_flash.pow[0], g_flash.pow[1], g_flash.pow[2]);
    }
    if (hits < 400 || frame < g_flash.last_event + 4u || g_flash.events >= 50u) {
        return;                     /* under ~3% of the screen, or the same event */
    }
    if (g_flash.at[2] - g_flash.at[0] > 2u) {
        return;                     /* not three frames in a row (fast forward): motion */
    }
    if (((g_flash.pow[0] ^ g_flash.pow[1]) | (g_flash.pow[1] ^ g_flash.pow[2])) & 0x8000u) {
        return;                     /* the game swapped its screens (a scene change) */
    }
    g_flash.last_event = frame;
    g_flash.events++;
    {
        char path[1024];
        FILE *fp;

        if (bw_save_path(path, sizeof path, "eidos_flash.log") == 0 && (fp = fopen(path, "a")) != NULL) {
            fprintf(fp, "flash %u: %d of 12288 sampled pixels, the middle frame of three (with the "
                    "2D on the GPU the pictures arrive a frame late: the middle one's state is the "
                    "first line)\n%s%s%s\n",
                    g_flash.events, hits, g_flash.info[0], g_flash.info[1], g_flash.info[2]);
            fclose(fp);
        }
        fprintf(stderr, "eidos: flash watch: a one-frame change at frame %llu (%d pixels), see eidos_flash.log\n",
                (unsigned long long)(frame - 1u), hits);
        if (g_flash.events <= 6u) {
            static const char tag[3] = { 'a', 'b', 'c' };
            char name[64];

            for (k = 0; k < 3; k++) {
                snprintf(name, sizeof name, "eidos_flash_%u_%c.png", g_flash.events, tag[k]);
                if (bw_save_path(path, sizeof path, name) == 0) {
                    (void)boot_write_screens_png(path, g_flash.pic[k], g_flash.pic[k]);
                }
            }
        }
    }
}

/* research (EIDOS_SLOW_LOG=1): a step of the frame's render that took over 2 ms, by name */
void boot_slow_log(const char *what, unsigned long long *t)
{
    static int on = -1;
    const unsigned long long now = bw_clock_ns();

    if (on < 0) {
        on = getenv("EIDOS_SLOW_LOG") != NULL;
    }
    if (on && now - *t > 2000000ull) {
        fprintf(stderr, "slow: %s %.1f ms\n", what, (double)(now - *t) / 1e6);
    }
    *t = now;
}
