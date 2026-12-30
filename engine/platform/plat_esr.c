/*
 * engine/platform/plat_esr.c -- MasterUnima V5 ESR2 loader, hash index,
 * one-time CPU preprocessor (near_sil + protected dual-lobe emissive spill),
 * shiny detector, and LRU cache.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#include "plat_esr.h"

#define ESR_TABLE_SIZE 1024u /* power of 2; plenty for 318+ packs */
#define ESR_CACHE_MAX  16u   /* max loaded GPU+CPU packs simultaneously */
#define ESR_HDR_SIZE   64u
#define ESR_PATH_MAX   1024

typedef struct EsrSlot {
    int used;
    EsrPack pack;
    char path[ESR_PATH_MAX];
    u16 asm_w, asm_h;
} EsrSlot;

static int g_esr_inited;
static int g_esr_count;
static u64 g_esr_tick;
static EsrSlot *g_esr_table;
static EsrEvictFn g_evict_cb;
static void *g_evict_ctx;

/* ------------------------------------------------------------------ */
/* Little-endian readers                                               */
/* ------------------------------------------------------------------ */

static u16 rd_u16_le(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static u32 rd_u32_le(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u64 rd_u64_le(const u8 *p)
{
    return (u64)rd_u32_le(p) | ((u64)rd_u32_le(p + 4) << 32);
}

static float rd_f32_le(const u8 *p)
{
    u32 u = rd_u32_le(p);
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

static float clamp01f(float x)
{
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

static u8 decode_mat_code(u8 mc)
{
    /* MAT_CODE = {1: 0, 6: 48, 2: 96, 3: 128, 4: 160, 5: 240} */
    if (mc < 24u) return 1u;
    if (mc < 72u) return 6u;
    if (mc < 112u) return 2u;
    if (mc < 144u) return 3u;
    if (mc < 200u) return 4u;
    return 5u;
}

/* ------------------------------------------------------------------ */
/* Hash & table helpers                                                */
/* ------------------------------------------------------------------ */

u64 esr_hash_alpha_256x128(const u8 *rgba)
{
    u64 h = 0xCBF29CE484222325ULL;
    const u64 prime = 0x100000001B3ULL;
    unsigned i;

    for (i = 0; i < ESR_ATLAS_PX; i++) {
        h ^= (u64)(rgba[i * 4u + 3u] > 0u ? 1u : 0u);
        h *= prime;
    }
    return h;
}

static EsrSlot *table_find(u64 hash)
{
    unsigned idx, step;

    if (g_esr_table == NULL) {
        return NULL;
    }
    idx = (unsigned)(hash ^ (hash >> 32)) & (ESR_TABLE_SIZE - 1u);
    for (step = 0; step < ESR_TABLE_SIZE; step++) {
        EsrSlot *s = &g_esr_table[(idx + step) & (ESR_TABLE_SIZE - 1u)];
        if (!s->used) {
            return NULL;
        }
        if (s->pack.hash == hash) {
            return s;
        }
    }
    return NULL;
}

static EsrSlot *table_insert(u64 hash)
{
    unsigned idx, step;

    if (g_esr_table == NULL) {
        return NULL;
    }
    idx = (unsigned)(hash ^ (hash >> 32)) & (ESR_TABLE_SIZE - 1u);
    for (step = 0; step < ESR_TABLE_SIZE; step++) {
        EsrSlot *s = &g_esr_table[(idx + step) & (ESR_TABLE_SIZE - 1u)];
        if (!s->used) {
            return s;
        }
        if (s->pack.hash == hash) {
            return NULL; /* duplicate hash; keep first */
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Directory resolution & header-only scan                             */
/* ------------------------------------------------------------------ */

static int dir_exists(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static int resolve_remaster_dir(char *out, size_t n)
{
    const char *env = getenv("EIDOS_REMASTER_DIR");
    const char *euser = getenv("EIDOS_USER_DIR");
    const char *epub = getenv("EIDOS_PUBLIC_DIR");
    const char *ehome = getenv("EIDOS_HOME");
    const char *xdg = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");

    if (env != NULL && env[0] != '\0' && dir_exists(env)) {
        snprintf(out, n, "%s", env);
        return 1;
    }
    if (euser != NULL && euser[0] != '\0') {
        snprintf(out, n, "%s/remaster", euser);
        if (dir_exists(out)) {
            return 1;
        }
    }
    if (epub != NULL && epub[0] != '\0') {
        snprintf(out, n, "%s/remaster", epub);
        if (dir_exists(out)) {
            return 1;
        }
    }
    if (ehome != NULL && ehome[0] != '\0') {
        snprintf(out, n, "%s/remaster", ehome);
        if (dir_exists(out)) {
            return 1;
        }
    }
    if (xdg != NULL && xdg[0] != '\0') {
        snprintf(out, n, "%s/eidos/remaster", xdg);
        if (dir_exists(out)) {
            return 1;
        }
    }
    if (home != NULL && home[0] != '\0') {
        snprintf(out, n, "%s/.local/share/eidos/remaster", home);
        if (dir_exists(out)) {
            return 1;
        }
    }
    if (dir_exists("./eidos_data/remaster")) {
        snprintf(out, n, "./eidos_data/remaster");
        return 1;
    }
    if (dir_exists("../eidos_data/remaster")) {
        snprintf(out, n, "../eidos_data/remaster");
        return 1;
    }
    return 0;
}

static int ends_with_esr(const char *name)
{
    size_t len = strlen(name);
    return len > 4u && strcmp(name + len - 4u, ".esr") == 0;
}

static void index_file(const char *fullpath)
{
    u8 hdr[ESR_HDR_SIZE];
    FILE *fp = fopen(fullpath, "rb");
    u64 hash;
    u16 aw, ah, asw, ash;
    EsrSlot *slot;

    if (fp == NULL) {
        return;
    }
    if (fread(hdr, 1, ESR_HDR_SIZE, fp) != ESR_HDR_SIZE) {
        fclose(fp);
        return;
    }
    fclose(fp);
    if (memcmp(hdr, "ESR2", 4) != 0) {
        return;
    }
    aw = rd_u16_le(hdr + 12);
    ah = rd_u16_le(hdr + 14);
    asw = rd_u16_le(hdr + 16);
    ash = rd_u16_le(hdr + 18);
    if (aw != ESR_ATLAS_W || ah != ESR_ATLAS_H) {
        return;
    }
    hash = rd_u64_le(hdr + 20);
    slot = table_insert(hash);
    if (slot == NULL) {
        return;
    }
    memset(slot, 0, sizeof *slot);
    slot->used = 1;
    slot->asm_w = asw;
    slot->asm_h = ash;
    snprintf(slot->path, sizeof slot->path, "%s", fullpath);
    slot->pack.monsno = rd_u32_le(hdr + 4);
    slot->pack.flags = rd_u32_le(hdr + 8);
    slot->pack.hash = hash;
    slot->pack.l_cal[0] = rd_f32_le(hdr + 28);
    slot->pack.l_cal[1] = rd_f32_le(hdr + 32);
    slot->pack.l_cal[2] = rd_f32_le(hdr + 36);
    slot->pack.flame_uv[0] = rd_f32_le(hdr + 40);
    slot->pack.flame_uv[1] = rd_f32_le(hdr + 44);
    slot->pack.bloom_radius = rd_f32_le(hdr + 48);
    slot->pack.bloom_strength = rd_f32_le(hdr + 52);
    g_esr_count++;
}

int esr_init(void)
{
    char dir[ESR_PATH_MAX];

    if (g_esr_inited) {
        return g_esr_count;
    }
    g_esr_inited = 1;
    g_esr_count = 0;
    if (!resolve_remaster_dir(dir, sizeof dir)) {
        return 0;
    }
    g_esr_table = (EsrSlot *)calloc(ESR_TABLE_SIZE, sizeof *g_esr_table);
    if (g_esr_table == NULL) {
        return 0;
    }
#if defined(_WIN32)
    {
        char pat[ESR_PATH_MAX + 8];
        WIN32_FIND_DATAA fd;
        HANDLE h;

        snprintf(pat, sizeof pat, "%s\\*.esr", dir);
        h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && ends_with_esr(fd.cFileName)) {
                    char full[ESR_PATH_MAX];
                    snprintf(full, sizeof full, "%s\\%s", dir, fd.cFileName);
                    index_file(full);
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
#else
    {
        DIR *dp = opendir(dir);
        struct dirent *de;

        if (dp != NULL) {
            while ((de = readdir(dp)) != NULL) {
                if (ends_with_esr(de->d_name)) {
                    char full[ESR_PATH_MAX];
                    int n = snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
                    if (n > 0 && (size_t)n < sizeof full) {
                        index_file(full);
                    }
                }
            }
            closedir(dp);
        }
    }
#endif
    if (g_esr_count > 0) {
        fprintf(stderr, "eidos: esr: indexed %d remastered sprites from %s\n", g_esr_count, dir);
    }
    return g_esr_count;
}

void esr_set_evict_cb(EsrEvictFn cb, void *ctx)
{
    g_evict_cb = cb;
    g_evict_ctx = ctx;
}

int esr_indexed_count(void)
{
    return g_esr_count;
}

static void unload_pack(EsrPack *p)
{
    if (!p->loaded) {
        return;
    }
    if (g_evict_cb != NULL) {
        g_evict_cb(p, g_evict_ctx);
    }
    free(p->albedo);
    free(p->nrm_ao);
    free(p->spill);
    p->albedo = NULL;
    p->nrm_ao = NULL;
    p->spill = NULL;
    p->has_spill = 0;
    p->loaded = 0;
    p->gl_ready = 0;
    p->gl_alb = 0;
    p->gl_nrm = 0;
    p->gl_spill = 0;
    p->sg_ready = 0;
    p->sg_alb = NULL;
    p->sg_nrm = NULL;
    p->sg_spill = NULL;
    p->generation++;
}

void esr_shutdown(void)
{
    unsigned i;

    if (g_esr_table != NULL) {
        for (i = 0; i < ESR_TABLE_SIZE; i++) {
            if (g_esr_table[i].used && g_esr_table[i].pack.loaded) {
                unload_pack(&g_esr_table[i].pack);
            }
        }
        free(g_esr_table);
        g_esr_table = NULL;
    }
    g_esr_inited = 0;
    g_esr_count = 0;
    g_esr_tick = 0;
}

/* ------------------------------------------------------------------ */
/* One-time CPU preprocessing: near_sil & dual-lobe emissive spill     */
/* ------------------------------------------------------------------ */

static void pack_mat_and_near_sil(const u8 *albedo, u8 *nrm_ao)
{
    const int w = (int)ESR_ATLAS_W;
    const int h = (int)ESR_ATLAS_H;
    int y, x;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            size_t idx = (size_t)y * (size_t)w + (size_t)x;
            u8 a = albedo[idx * 4u + 3u];
            u8 mat_id = decode_mat_code(nrm_ao[idx * 4u + 3u]);
            u8 ns = 0u;

            if (a > 0u) {
                int c1 = (x == 0 || y == 0 || x == w - 1 || y == h - 1
                          || albedo[(idx - 1u) * 4u + 3u] == 0u
                          || albedo[(idx + 1u) * 4u + 3u] == 0u
                          || albedo[(idx - (size_t)w) * 4u + 3u] == 0u
                          || albedo[(idx + (size_t)w) * 4u + 3u] == 0u);
                if (c1) {
                    ns = 1u;
                } else {
                    int c2 = (x == 1 || y == 1 || x == w - 2 || y == h - 2
                              || albedo[(idx - 2u) * 4u + 3u] == 0u
                              || albedo[(idx + 2u) * 4u + 3u] == 0u
                              || albedo[(idx - 2u * (size_t)w) * 4u + 3u] == 0u
                              || albedo[(idx + 2u * (size_t)w) * 4u + 3u] == 0u
                              || albedo[(idx - (size_t)w - 1u) * 4u + 3u] == 0u
                              || albedo[(idx - (size_t)w + 1u) * 4u + 3u] == 0u
                              || albedo[(idx + (size_t)w - 1u) * 4u + 3u] == 0u
                              || albedo[(idx + (size_t)w + 1u) * 4u + 3u] == 0u);
                    if (c2) {
                        ns = 2u;
                    }
                }
            }
            nrm_ao[idx * 4u + 3u] = (u8)((mat_id & 7u) | ((ns & 3u) << 3));
        }
    }
}

static void blur_separable_em(const u8 *em, int x0, int y0, int bw, int bh,
                              int radius, float sigma_scale,
                              float *out_r, float *out_g, float *out_b)
{
    const int w = (int)ESR_ATLAS_W;
    int ksize = radius * 2 + 1;
    float sigma = radius * sigma_scale;
    float *kern, *tmp_r, *tmp_g, *tmp_b;
    float ksum = 0.0f;
    int i, y, x, d;

    if (sigma < 0.8f) {
        sigma = 0.8f;
    }
    kern = (float *)malloc((size_t)ksize * sizeof(float));
    tmp_r = (float *)calloc((size_t)bw * (size_t)bh, sizeof(float));
    tmp_g = (float *)calloc((size_t)bw * (size_t)bh, sizeof(float));
    tmp_b = (float *)calloc((size_t)bw * (size_t)bh, sizeof(float));
    if (kern == NULL || tmp_r == NULL || tmp_g == NULL || tmp_b == NULL) {
        free(kern);
        free(tmp_r);
        free(tmp_g);
        free(tmp_b);
        return;
    }
    for (i = 0; i < ksize; i++) {
        float t = (float)(i - radius);
        float v = expf(-(t * t) / (2.0f * sigma * sigma));
        kern[i] = v;
        ksum += v;
    }
    for (i = 0; i < ksize; i++) {
        kern[i] /= ksum;
    }

    /* Horizontal pass */
    for (y = 0; y < bh; y++) {
        int sy = y0 + y;
        for (x = 0; x < bw; x++) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            int sx_base = x0 + x;
            for (d = -radius; d <= radius; d++) {
                int sx = sx_base + d;
                if (sx >= 0 && sx < w) {
                    const u8 *p = em + ((size_t)sy * (size_t)w + (size_t)sx) * 4u;
                    if (p[3] > 0u) {
                        float kw = kern[d + radius];
                        float ea = (float)p[3] / 255.0f;
                        sr += ((float)p[0] / 255.0f) * ea * kw;
                        sg += ((float)p[1] / 255.0f) * ea * kw;
                        sb += ((float)p[2] / 255.0f) * ea * kw;
                    }
                }
            }
            tmp_r[(size_t)y * (size_t)bw + (size_t)x] = sr;
            tmp_g[(size_t)y * (size_t)bw + (size_t)x] = sg;
            tmp_b[(size_t)y * (size_t)bw + (size_t)x] = sb;
        }
    }

    /* Vertical pass */
    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            for (d = -radius; d <= radius; d++) {
                int sy = y + d;
                if (sy >= 0 && sy < bh) {
                    size_t ti = (size_t)sy * (size_t)bw + (size_t)x;
                    float kw = kern[d + radius];
                    sr += tmp_r[ti] * kw;
                    sg += tmp_g[ti] * kw;
                    sb += tmp_b[ti] * kw;
                }
            }
            out_r[(size_t)y * (size_t)bw + (size_t)x] = sr;
            out_g[(size_t)y * (size_t)bw + (size_t)x] = sg;
            out_b[(size_t)y * (size_t)bw + (size_t)x] = sb;
        }
    }

    free(kern);
    free(tmp_r);
    free(tmp_g);
    free(tmp_b);
}

static u8 *precompute_spill(const u8 *em, const u8 *albedo, const u8 *nrm_ao,
                            float bloom_radius)
{
    const int w = (int)ESR_ATLAS_W;
    const int h = (int)ESR_ATLAS_H;
    int min_x = w, max_x = -1, min_y = h, max_y = -1;
    int r = (int)lroundf(bloom_radius);
    int r_tight, r_wide, x0, x1, y0, y1, bw, bh, y, x;
    size_t n_sub;
    float *tr, *tg, *tb, *wr, *wg, *wb, *ef;
    u8 *spill;

    if (r <= 0) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (em[((size_t)y * (size_t)w + (size_t)x) * 4u + 3u] > 0u) {
                if (x < min_x) min_x = x;
                if (x > max_x) max_x = x;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (max_x < min_x || max_y < min_y) {
        return NULL;
    }
    r_tight = (int)lroundf((float)r * 0.6f);
    if (r_tight < 2) r_tight = 2;
    r_wide = r * 2;
    if (r_wide < 8) r_wide = 8;

    x0 = min_x - r_wide; if (x0 < 0) x0 = 0;
    x1 = max_x + r_wide; if (x1 >= w) x1 = w - 1;
    y0 = min_y - r_wide; if (y0 < 0) y0 = 0;
    y1 = max_y + r_wide; if (y1 >= h) y1 = h - 1;
    bw = x1 - x0 + 1;
    bh = y1 - y0 + 1;
    n_sub = (size_t)bw * (size_t)bh;

    spill = (u8 *)calloc(ESR_ATLAS_BYTES, 1);
    tr = (float *)calloc(n_sub, sizeof(float));
    tg = (float *)calloc(n_sub, sizeof(float));
    tb = (float *)calloc(n_sub, sizeof(float));
    wr = (float *)calloc(n_sub, sizeof(float));
    wg = (float *)calloc(n_sub, sizeof(float));
    wb = (float *)calloc(n_sub, sizeof(float));
    ef = (float *)malloc(n_sub * sizeof(float));
    if (spill == NULL || tr == NULL || tg == NULL || tb == NULL
        || wr == NULL || wg == NULL || wb == NULL || ef == NULL) {
        free(spill);
        free(tr); free(tg); free(tb);
        free(wr); free(wg); free(wb);
        free(ef);
        return NULL;
    }

    blur_separable_em(em, x0, y0, bw, bh, r_tight, 0.55f, tr, tg, tb);
    blur_separable_em(em, x0, y0, bw, bh, r_wide, 0.45f, wr, wg, wb);

    for (y = 0; y < bh; y++) {
        for (x = 0; x < bw; x++) {
            size_t si = (size_t)y * (size_t)bw + (size_t)x;
            float er = 0.5f * (tr[si] + wr[si]);
            float eg = 0.5f * (tg[si] + wg[si]);
            float eb = 0.5f * (tb[si] + wb[si]);
            ef[si] = fmaxf(fmaxf(er, eg), eb);
        }
    }

    for (y = 0; y < bh; y++) {
        int ym = y > 0 ? y - 1 : 0;
        int yp = y + 1 < bh ? y + 1 : bh - 1;
        for (x = 0; x < bw; x++) {
            int xm = x > 0 ? x - 1 : 0;
            int xp = x + 1 < bw ? x + 1 : bw - 1;
            size_t si = (size_t)y * (size_t)bw + (size_t)x;
            size_t ai = (size_t)(y0 + y) * (size_t)w + (size_t)(x0 + x);
            float br = 0.65f * (tr[si] + wr[si]);
            float bg = 0.65f * (tg[si] + wg[si]);
            float bb = 0.65f * (tb[si] + wb[si]);
            float max_b = fmaxf(fmaxf(br, bg), bb);
            u8 mat_id = (u8)(nrm_ao[ai * 4u + 3u] & 7u);
            u8 alb_a = albedo[ai * 4u + 3u];

            if (max_b <= 0.002f || alb_a == 0u || mat_id == 6u || mat_id == 4u) {
                continue;
            }
            {
                float gx = ef[(size_t)y * (size_t)bw + (size_t)xp] - ef[(size_t)y * (size_t)bw + (size_t)xm];
                float gy = -(ef[(size_t)yp * (size_t)bw + (size_t)x] - ef[(size_t)ym * (size_t)bw + (size_t)x]);
                float g_len = hypotf(gx, gy);
                float facing = 0.65f;
                float k_fac;
                u8 *dst = spill + ai * 4u;

                if (g_len > 1e-4f) {
                    float dz = g_len * 0.65f;
                    float inv_g = 1.0f / fmaxf(hypotf(g_len, dz), 1e-8f);
                    float nx = ((float)nrm_ao[ai * 4u + 0u] / 255.0f) * 2.0f - 1.0f;
                    float ny = ((float)nrm_ao[ai * 4u + 1u] / 255.0f) * 2.0f - 1.0f;
                    float nz = sqrtf(fmaxf(0.0f, 1.0f - nx * nx - ny * ny));
                    float dot_f = nx * (gx * inv_g) + ny * (gy * inv_g) + nz * (dz * inv_g);
                    facing = dot_f > 0.25f ? dot_f : 0.25f;
                }
                k_fac = em[ai * 4u + 3u] > 0u ? 0.20f : 0.65f * facing;
                dst[0] = (u8)lroundf(clamp01f(br) * 255.0f);
                dst[1] = (u8)lroundf(clamp01f(bg) * 255.0f);
                dst[2] = (u8)lroundf(clamp01f(bb) * 255.0f);
                dst[3] = (u8)lroundf(clamp01f(k_fac) * 255.0f);
            }
        }
    }

    free(tr); free(tg); free(tb);
    free(wr); free(wg); free(wb);
    free(ef);
    return spill;
}

/* ------------------------------------------------------------------ */
/* LRU load & shiny detection                                          */
/* ------------------------------------------------------------------ */

static void evict_if_full(void)
{
    unsigned i, loaded = 0;
    EsrSlot *victim = NULL;

    for (i = 0; i < ESR_TABLE_SIZE; i++) {
        if (g_esr_table[i].used && g_esr_table[i].pack.loaded) {
            loaded++;
            if (victim == NULL || g_esr_table[i].pack.last_used < victim->pack.last_used) {
                victim = &g_esr_table[i];
            }
        }
    }
    if (loaded >= ESR_CACHE_MAX && victim != NULL) {
        unload_pack(&victim->pack);
    }
}

static int load_slot(EsrSlot *slot)
{
    FILE *fp;
    u8 *albedo, *nrm_ao, *em = NULL;
    int has_em = (slot->pack.flags & ESR_FLAG_EMISSIVE) != 0u;

    evict_if_full();
    fp = fopen(slot->path, "rb");
    if (fp == NULL) {
        return -1;
    }
    if (fseek(fp, (long)ESR_HDR_SIZE, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    albedo = (u8 *)malloc(ESR_ATLAS_BYTES);
    nrm_ao = (u8 *)malloc(ESR_ATLAS_BYTES);
    if (albedo == NULL || nrm_ao == NULL) {
        free(albedo);
        free(nrm_ao);
        fclose(fp);
        return -1;
    }
    if (fread(albedo, 1, ESR_ATLAS_BYTES, fp) != ESR_ATLAS_BYTES
        || fread(nrm_ao, 1, ESR_ATLAS_BYTES, fp) != ESR_ATLAS_BYTES) {
        free(albedo);
        free(nrm_ao);
        fclose(fp);
        return -1;
    }
    if (has_em && slot->pack.bloom_radius > 0.0f && slot->pack.bloom_strength > 0.0f) {
        long skip = (long)((size_t)slot->asm_w * (size_t)slot->asm_h * 4u * 2u);
        em = (u8 *)malloc(ESR_ATLAS_BYTES);
        if (em != NULL) {
            if (fseek(fp, skip, SEEK_CUR) != 0
                || fread(em, 1, ESR_ATLAS_BYTES, fp) != ESR_ATLAS_BYTES) {
                free(em);
                em = NULL;
            }
        }
    }
    fclose(fp);

    pack_mat_and_near_sil(albedo, nrm_ao);
    slot->pack.albedo = albedo;
    slot->pack.nrm_ao = nrm_ao;
    slot->pack.spill = NULL;
    slot->pack.has_spill = 0;
    if (em != NULL) {
        slot->pack.spill = precompute_spill(em, albedo, nrm_ao, slot->pack.bloom_radius);
        slot->pack.has_spill = slot->pack.spill != NULL;
        free(em);
    }
    slot->pack.gl_ready = 0;
    slot->pack.gl_alb = 0;
    slot->pack.gl_nrm = 0;
    slot->pack.gl_spill = 0;
    slot->pack.loaded = 1;
    return 0;
}

static int detect_shiny(const u8 *vanilla_rgba, const EsrPack *pack)
{
    unsigned i, n = 0;
    unsigned long sum_diff = 0;

    if (vanilla_rgba == NULL || pack->albedo == NULL || pack->nrm_ao == NULL) {
        return 0;
    }
    /* Stride-4 sample over opaque non-outline pixels (~8192 checks max, ~5 us) */
    for (i = 0; i < ESR_ATLAS_PX; i += 4u) {
        const u8 *vp = vanilla_rgba + i * 4u;
        const u8 *ep = pack->albedo + i * 4u;
        u8 mat_id = (u8)(pack->nrm_ao[i * 4u + 3u] & 7u);

        if (vp[3] == 0u || ep[3] == 0u || mat_id == 6u) {
            continue;
        }
        sum_diff += (unsigned long)abs((int)vp[0] - (int)ep[0]);
        sum_diff += (unsigned long)abs((int)vp[1] - (int)ep[1]);
        sum_diff += (unsigned long)abs((int)vp[2] - (int)ep[2]);
        n++;
    }
    if (n < 32u) {
        return 0;
    }
    return ((double)sum_diff / (double)n) > 42.0;
}

EsrPack *esr_lookup(u64 alpha_hash, const u8 *vanilla_rgba, int *out_is_shiny)
{
    EsrSlot *slot;

    if (out_is_shiny != NULL) {
        *out_is_shiny = 0;
    }
    if (!g_esr_inited) {
        esr_init();
    }
    slot = table_find(alpha_hash);
    if (slot == NULL) {
        return NULL;
    }
    if (!slot->pack.loaded && load_slot(slot) != 0) {
        return NULL;
    }
    slot->pack.last_used = ++g_esr_tick;
    if (out_is_shiny != NULL) {
        *out_is_shiny = detect_shiny(vanilla_rgba, &slot->pack);
    }
    return &slot->pack;
}

/* ------------------------------------------------------------------ */
/* V5 Presets (1:1 parity with MasterUnima/src/render/cel_shader_v5.py)*/
/* ------------------------------------------------------------------ */

static void az_el_to_vec(float az_deg, float el_deg, float out[3])
{
    const float k_pi = 3.14159265358979323846f;
    float a = az_deg * k_pi / 180.0f;
    float e = el_deg * k_pi / 180.0f;
    float ce = cosf(e);
    float x = sinf(a) * ce;
    float y = sinf(e);
    float z = cosf(a) * ce;
    float len = sqrtf(x * x + y * y + z * z);

    if (len < 1e-8f) len = 1.0f;
    out[0] = x / len;
    out[1] = y / len;
    out[2] = z / len;
}

void esr_preset_params(int preset_id, EsrLightUniforms *out)
{
    float az, el, bright;
    int has_rim = 0;

    memset(out, 0, sizeof *out);
    switch (preset_id) {
    case 1: /* Day */
        out->preset_id = 1;
        az = 48.0f; el = 35.0f;
        out->w_match = 0.25f;
        bright = 1.00f;
        out->ao_weight = 0.26f;
        out->bloom_mult = 0.25f;
        out->light[0] = 1.00f; out->light[1] = 0.99f; out->light[2] = 0.96f;
        out->shadow[0] = 0.79f; out->shadow[1] = 0.77f; out->shadow[2] = 0.82f;
        out->deep[0] = 0.67f; out->deep[1] = 0.65f; out->deep[2] = 0.73f;
        break;
    case 2: /* Sunset */
        out->preset_id = 2;
        az = 35.0f; el = 14.0f;
        out->w_match = 0.25f;
        bright = 1.00f;
        out->ao_weight = 0.26f;
        out->bloom_mult = 0.70f;
        out->light[0] = 0.98f; out->light[1] = 0.85f; out->light[2] = 0.70f;
        out->shadow[0] = 0.62f; out->shadow[1] = 0.54f; out->shadow[2] = 0.65f;
        out->deep[0] = 0.53f; out->deep[1] = 0.46f; out->deep[2] = 0.56f;
        out->rim[0] = 1.02f; out->rim[1] = 0.76f; out->rim[2] = 0.48f;
        out->rim_str = 0.07f;
        has_rim = 1;
        break;
    case 3: /* Night */
        out->preset_id = 3;
        az = -38.0f; el = 44.0f;
        out->w_match = 0.25f;
        bright = 1.00f;
        out->ao_weight = 0.26f;
        out->bloom_mult = 1.00f;
        out->light[0] = 0.76f; out->light[1] = 0.82f; out->light[2] = 0.94f;
        out->shadow[0] = 0.49f; out->shadow[1] = 0.53f; out->shadow[2] = 0.71f;
        out->deep[0] = 0.41f; out->deep[1] = 0.45f; out->deep[2] = 0.61f;
        out->rim[0] = 0.78f; out->rim[1] = 0.88f; out->rim[2] = 1.05f;
        out->rim_str = 0.07f;
        has_rim = 1;
        break;
    default: /* 4: Fixed */
        out->preset_id = 4;
        az = 0.0f; el = 55.0f;
        out->w_match = 0.35f;
        bright = 1.04f;
        out->ao_weight = 0.28f;
        out->bloom_mult = 0.35f;
        out->light[0] = 1.02f; out->light[1] = 1.02f; out->light[2] = 1.00f;
        out->shadow[0] = 0.81f; out->shadow[1] = 0.79f; out->shadow[2] = 0.85f;
        out->deep[0] = 0.69f; out->deep[1] = 0.67f; out->deep[2] = 0.76f;
        break;
    }

    az_el_to_vec(az, el, out->l_dyn);
    out->dir_light_str = ESR_DEFAULT_DIR_LIGHT_STR;
    out->light[0] *= bright;
    out->light[1] *= bright;
    out->light[2] *= bright;
    if (!has_rim) {
        out->rim[0] = out->light[0] * 1.15f;
        out->rim[1] = out->light[1] * 1.12f;
        out->rim[2] = out->light[2] * 1.06f;
        out->rim_str = 0.0f;
    }
    out->key[0] = out->light[0];
    out->key[1] = out->light[1];
    out->key[2] = out->light[2];
}

int esr_resolve_preset(int setting_value, const G3dSun *sun)
{
    if (setting_value >= 1 && setting_value <= 4) {
        return setting_value;
    }
    /* Auto (0): follow G3dSun time of day; indoor / shadows off -> Fixed (4) */
    if (sun == NULL || !sun->valid) {
        return 4;
    }
    if (sun->moon != 0u) {
        return 3;
    }
    if (sun->disc[1] < 0.30f) {
        return 2;
    }
    return 1;
}
