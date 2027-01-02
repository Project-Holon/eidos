/*
 * engine/boot/shots.c -- --screenshot, the dumps and what a run says at its end.
 */

#include "boot.h"
#include "beside.h"

/*
 * A PNG of both screens, top above bottom (256 x 384, RGB), written with
 * stored (uncompressed) deflate blocks: no compression library, and any
 * viewer opens it.  One zlib block per scanline keeps each under 64 KiB.
 */
static u32 png_crc_table[256];

static u32 png_crc(u32 crc, const u8 *p, size_t n)
{
    size_t i;

    if (png_crc_table[1] == 0u) {
        u32 c, k;
        for (i = 0; i < 256u; i++) {
            c = (u32)i;
            for (k = 0; k < 8u; k++) {
                c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            png_crc_table[i] = c;
        }
    }
    crc = ~crc;
    for (i = 0; i < n; i++) {
        crc = png_crc_table[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

static void png_be32(u8 *p, u32 v)
{
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

static int png_chunk(FILE *fp, const char *type, const u8 *data, u32 n)
{
    u8 head[8];
    u8 tail[4];
    u32 crc;

    png_be32(head, n);
    memcpy(head + 4, type, 4);
    crc = png_crc(0, head + 4, 4);
    crc = png_crc(crc, data, n);
    png_be32(tail, crc);
    return fwrite(head, 1, 8, fp) == 8 && (n == 0 || fwrite(data, 1, n, fp) == n)
        && fwrite(tail, 1, 4, fp) == 4;
}

int boot_write_screens_png(const char *path, const u8 *top, const u8 *bottom)
{
    enum { W = 256, H = 384, ROW = 1 + W * 3 };
    static const u8 sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    u8 ihdr[13];
    u8 *z;
    size_t zlen = 2 + (size_t)H * (5 + ROW) + 4;
    size_t at = 0;
    u32 a = 1, b = 0;
    int y, x, ok;
    FILE *fp;

    z = (u8 *)malloc(zlen);
    if (z == NULL) {
        return -1;
    }
    z[at++] = 0x78;
    z[at++] = 0x01;
    for (y = 0; y < H; y++) {
        const u8 *src = (y < 192 ? top : bottom) + (size_t)(y % 192) * W * 4;
        u8 *row;
        int i;

        z[at++] = (u8)(y == H - 1 ? 1 : 0);
        z[at++] = (u8)(ROW & 0xFF);
        z[at++] = (u8)(ROW >> 8);
        z[at++] = (u8)(~ROW & 0xFF);
        z[at++] = (u8)((~ROW >> 8) & 0xFF);
        row = z + at;
        row[0] = 0;                 /* filter: none */
        for (x = 0; x < W; x++) {
            row[1 + x * 3 + 0] = src[x * 4 + 0];
            row[1 + x * 3 + 1] = src[x * 4 + 1];
            row[1 + x * 3 + 2] = src[x * 4 + 2];
        }
        for (i = 0; i < ROW; i++) {
            a = (a + row[i]) % 65521u;
            b = (b + a) % 65521u;
        }
        at += ROW;
    }
    png_be32(z + at, (b << 16) | a);
    at += 4;

    png_be32(ihdr, W);
    png_be32(ihdr + 4, H);
    ihdr[8] = 8;                    /* bit depth */
    ihdr[9] = 2;                    /* RGB */
    ihdr[10] = ihdr[11] = ihdr[12] = 0;

    fp = fopen(path, "wb");
    if (fp == NULL) {
        free(z);
        return -1;
    }
    ok = fwrite(sig, 1, 8, fp) == 8 && png_chunk(fp, "IHDR", ihdr, 13)
      && png_chunk(fp, "IDAT", z, (u32)at) && png_chunk(fp, "IEND", NULL, 0);
    ok = (fclose(fp) == 0) && ok;
    free(z);
    return ok ? 0 : -1;
}

static void boot_ensure_screens(BootRun *run)
{
    size_t screen = (size_t)256 * 192 * 4;

    if (run->top == NULL) {
        run->top = (u8 *)calloc(1, screen);
        run->bottom = (u8 *)calloc(1, screen);
        if (run->top == NULL || run->bottom == NULL) {
            bw_panic("eidos_boot", 0, "out of memory for the screens");
        }
    }
}

/*
 * The display capture runs with the frame it is enabled in, and the title
 * screen feeds each capture back into the next (a blend of the 3D frame
 * with the bank the main engine shows).  A headless run renders only the
 * frames it saves, so without this step the bank holds whatever the last
 * saved frame left in it.  With a window the frame is rendered every
 * frame anyway.
 */
void boot_capture_step(BootRun *run)
{
    u32 unsupported[2];

    if (run->plat != NULL) {
        return;
    }
    if (!(bw_io_read32(G2D_HW_DISPCAPCNT) & 0x80000000u)) {
        return;
    }
    boot_ensure_screens(run);
    (void)g2d_hw_render_dsmem(g3d_hw_frame(), run->top, run->bottom, unsupported);
}

/* The GPU's 3D frame at DS size, read back now, or NULL when the CPU drew it. */
static const u8 *boot_gpu_frame(BootRun *run)
{
    const G3dSnapshot *snap;

    if (!run->frame1x_valid || run->plat == NULL || run->frame1x == NULL) {
        return NULL;
    }
    snap = g3d_hw_snapshot();
    if (snap == NULL
        || eidos_platform_read3d_1x(run->plat, snap, run->frame1x, 0) < 0) {
        return NULL;
    }
    return run->frame1x;
}

/*
 * EIDOS_G3D_DUMP=dir: at each screenshot, write what the 3D engine was given
 * for that frame: a text summary per polygon (attributes, texture, vertex
 * colours) and each decoded texture as a PPM (alpha in a second file).  A
 * debugging aid for 3D accuracy work.
 */
/* EIDOS_IO_DUMP=1: the display registers at each screenshot. */
static void boot_dump_io(u64 n)
{
    u32 base, e;

    if (getenv("EIDOS_IO_DUMP") == NULL) {
        return;
    }
    for (e = 0; e < 2u; e++) {
        base = e ? 0x04001000u : 0x04000000u;
        fprintf(stderr, "io %llu %s: DISPCNT %08X BG0CNT %04X BG1CNT %04X BG2CNT %04X BG3CNT %04X"
                " BG0OFS %04X/%04X BG3OFS %04X/%04X BLDCNT %04X MASTER_BRIGHT %04X\n",
                (unsigned long long)n, e ? "sub " : "main", bw_io_read32(base),
                bw_io_read16(base + 8), bw_io_read16(base + 10), bw_io_read16(base + 12),
                bw_io_read16(base + 14), bw_io_read16(base + 0x10), bw_io_read16(base + 0x12),
                bw_io_read16(base + 0x1C), bw_io_read16(base + 0x1E), bw_io_read16(base + 0x50),
                bw_io_read16(base + 0x6C));
    }
    {
        /* EIDOS_PEEK=addr:words prints DS memory beside the registers. */
        const char *pk = getenv("EIDOS_PEEK");
        unsigned addr = 0, words = 0, k;

        if (pk != NULL && sscanf(pk, "%x:%u", &addr, &words) == 2) {
            for (k = 0; k < words; k++) {
                const u32 *w = (const u32 *)bw_ds_ptr(addr + k * 4u);

                fprintf(stderr, "peek %08X: %08X\n", addr + k * 4u, w != NULL ? *w : 0u);
            }
        }
    }
    fprintf(stderr, "io %llu DISPCAPCNT %08X\n", (unsigned long long)n, bw_io_read32(0x04000064u));
    fprintf(stderr, "io %llu POWCNT1 %04X VRAMCNT A-D %02X %02X %02X %02X\n", (unsigned long long)n,
            bw_io_read16(0x04000304u), bw_io_read16(0x04000240u) & 0xFFu,
            (bw_io_read16(0x04000240u) >> 8) & 0xFFu, bw_io_read16(0x04000242u) & 0xFFu,
            (bw_io_read16(0x04000242u) >> 8) & 0xFFu);
}

static void boot_dump_g3d(u64 n)
{
    const char *dir = getenv("EIDOS_G3D_DUMP");
    const G3dSnapshot *s = g3d_hw_snapshot();
    char path[1024];
    FILE *f;
    u32 i;

    if (dir == NULL || s == NULL) {
        return;
    }
    snprintf(path, sizeof(path), "%s/g3d_%llu.txt", dir, (unsigned long long)n);
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "polys %u verts %u tex %u disp3dcnt %08X wbuf %u alpha_ref %u "
                   "highlight %u clear %08X unsupported %u\n",
                s->n_polys, s->n_verts, s->n_tex, s->disp3dcnt, s->wbuffer,
                s->alpha_ref, s->highlight, s->clear_color, s->unsupported);
        for (i = 0; i < s->n_polys; i++) {
            const G3dPoly *p = &s->polys[i];
            u32 k;

            fprintf(f, "poly %u n=%u attr=%08X (mode %u alpha %u lights %X id %u) "
                       "teximage=%08X (fmt %u) tex=%d  colours:",
                    i, p->count, p->attr, G3D_ATTR_MODE(p->attr),
                    G3D_ATTR_ALPHA(p->attr), G3D_ATTR_LIGHTS(p->attr),
                    G3D_ATTR_ID(p->attr), p->teximage, G3D_TEX_FORMAT(p->teximage),
                    s->poly_tex[i]);
            for (k = 0; k < p->count; k++) {
                const G3dVertex *v = &s->verts[s->idx[p->first + k]];

                fprintf(f, " (%u,%u,%u|%d,%d,%d,%d|%d,%d)", v->r, v->g, v->b, v->x, v->y, v->z, v->w, v->s, v->t);
            }
            fprintf(f, "\n");
        }
        fclose(f);
    }
    {
        /* the 3D layer as the CPU rasteriser drew it, before the 2D engines */
        const u8 *raw = g3d_hw_frame();
        u32 n3 = g3d_hw_frame_scale(), px3 = 256u * n3 * 192u * n3, q;

        snprintf(path, sizeof(path), "%s/g3d_%llu_layer.ppm", dir, (unsigned long long)n);
        f = raw != NULL ? fopen(path, "wb") : NULL;
        if (f != NULL) {
            fprintf(f, "P6 %u %u 255 ", 256u * n3, 192u * n3);
            for (q = 0; q < px3; q++) {
                fwrite(raw + q * 4u, 1, 3, f);
            }
            fclose(f);
        }
    }
    for (i = 0; i < s->n_tex; i++) {
        u32 k, npx = s->tex[i].w * s->tex[i].h;

        snprintf(path, sizeof(path), "%s/g3d_%llu_tex%u.ppm", dir,
                 (unsigned long long)n, i);
        f = fopen(path, "wb");
        if (f == NULL) {
            continue;
        }
        fprintf(f, "P6 %u %u 255 ", s->tex[i].w, s->tex[i].h);
        for (k = 0; k < npx; k++) {
            fwrite(s->tex[i].rgba + k * 4u, 1, 3, f);
        }
        fclose(f);
        snprintf(path, sizeof(path), "%s/g3d_%llu_tex%u_alpha.pgm", dir,
                 (unsigned long long)n, i);
        f = fopen(path, "wb");
        if (f == NULL) {
            continue;
        }
        fprintf(f, "P5 %u %u 255 ", s->tex[i].w, s->tex[i].h);
        for (k = 0; k < npx; k++) {
            fputc(s->tex[i].rgba[k * 4u + 3u], f);
        }
        fclose(f);
    }
}

/* Both screens as the hardware state has them now, saved for frame `n`. */
void boot_screenshot(BootRun *run, u64 n)
{
    u32 unsupported[2];
    char path[1024];

    boot_ensure_screens(run);
    boot_dump_g3d(n);
    boot_dump_io(n);
    {
        const u8 *gpu3 = boot_gpu_frame(run);

        if (gpu3 != NULL) {
            /* The GPU drew the 3D; its DS-size frame is the layer. */
            (void)g2d_hw_render_dsmem(gpu3, run->top, run->bottom, unsupported);
        } else if (g3d_hw_frame_scale() > 1u) {
            /* A window runs the 3D at n times the DS size: render at n, then
             * box-downsample to the 256x192 the PNG writer takes. */
            u32 n = g3d_hw_frame_scale();
            size_t bytes = (size_t)256 * n * 192 * n * 4;
            u8 *a = (u8 *)calloc(2, bytes);

            if (a == NULL) {
                bw_panic("eidos_boot", 0, "out of memory for the screenshot");
            }
            (void)g2d_hw_render_dsmem_scaled(n, g3d_hw_frame(), a, a + bytes,
                                             unsupported);
            g2d_hw_box_downsample(a, n, run->top);
            g2d_hw_box_downsample(a + bytes, n, run->bottom);
            free(a);
        } else {
            (void)g2d_hw_render_dsmem(g3d_hw_frame(), run->top, run->bottom,
                                      unsupported);
        }
    }
    snprintf(path, sizeof(path), "%s/eidos_boot_frame%llu.png", g_boot_shot_dir,
             (unsigned long long)n);
    if (boot_write_screens_png(path, run->top, run->bottom) == 0) {
        printf("eidos_boot: frame %llu saved to %s\n", (unsigned long long)n, path);
    } else {
        fprintf(stderr, "eidos_boot: cannot write %s\n", path);
    }
    /* With a window, also the picture as the window shows it, at its own
     * resolution (the GPU's 3D at the window's scale), as a BMP. */
    if (run->plat != NULL) {
        snprintf(path, sizeof(path), "%s/eidos_boot_frame%llu_window.bmp",
                 g_boot_shot_dir, (unsigned long long)n);
        if (eidos_platform_screenshot(run->plat, path) == 0) {
            printf("eidos_boot: frame %llu window saved to %s\n",
                   (unsigned long long)n, path);
        }
    }
    fflush(stdout);
}

/* Which overlays are resident: where the run stands, in the game's terms. */
static void boot_print_resident(void)
{
    const BwOverlayTable *t = bw_overlay_table();
    u32 i;

    printf("eidos_boot: resident overlays:");
    for (i = 0; i < t->overlay_count; i++) {
        if (bw_overlay_is_loaded(t->overlays[i].id)) {
            printf(" %lu", (unsigned long)t->overlays[i].id);
        }
    }
    printf("\n");
}

/* A crash, panic or watchdog report's context (sdk/plat_crash.h): how far
 * the run got, in the form tests/boot_run.cmake reads. */
void boot_report_context(void)
{
    fflush(stdout);
    bw_crash_log_say("eidos_boot: stopped at frame %llu\n",
                     (unsigned long long)eidos_frame_count(&g_boot_run.loop));
    boot_print_resident();
    fflush(stdout);
}

void boot_finish(int status, const char *why)
{
    boot_draw_wait();
    (void)boot_sound_beside(NULL);
    boot_beside_report();
    printf("eidos_boot: %s after %llu frames, %llu vblank interrupts\n", why,
           (unsigned long long)eidos_frame_count(&g_boot_run.loop),
           (unsigned long long)g_boot_run.vblanks);
    boot_print_resident();
    eidos_bench_finish();
    bw_discord_stop();
    fflush(stdout);
    if (g_boot_run.plat != NULL) {
        eidos_platform_quit(g_boot_run.plat);
        g_boot_run.plat = NULL;
    }
    /* The game's threads are host threads blocked in the OS layer; the
     * process ends with them, as the console's power switch would. */
    exit(status);
}

/* The hardware's half of vblank: DISPSTAT's flag, and the request when
 * DISPSTAT asks for it.  The OS layer takes it when the halt returns.  The
 * ARM7 counts the vblank in its shared word first, as its own interrupt
 * does on the DS. */
void boot_vblank(void *user)
{
    BootRun *run = (BootRun *)user;
    u32 dispstat = io_raw_read(REG_DISPSTAT, 2);

    bw_arm7_vblank();
    io_raw_write(REG_DISPSTAT, 2, dispstat | DISPSTAT_VBLANK_FLAG);
    io_raw_write(REG_VCOUNT, 2, VCOUNT_VBLANK_LINE);
    bw_io_sync();
    if (dispstat & DISPSTAT_VBLANK_IRQ) {
        bw_os_raise_irq(OS_IE_V_BLANK);
        run->vblanks++;
    }
}
