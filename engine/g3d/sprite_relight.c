/*
 * engine/g3d/sprite_relight.c -- Lazy loader, O(1) lookup, and V4 hybrid
 * cel-shading preset calculator for .esr sprite remaster packs.
 */
#include "sprite_relight.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#endif

#define ESR_MAX_ASSETS 2048u
#define ESR_HEADER_BYTES 48u
#define ESR_PATH_MAX 768u

static EidosSpriteRelightAsset g_assets[ESR_MAX_ASSETS];
static char g_asset_paths[ESR_MAX_ASSETS][ESR_PATH_MAX];
static u8 g_asset_failed[ESR_MAX_ASSETS];
static u32 g_n_assets = 0;
static int g_loaded = 0;
static char g_custom_dir[512] = "";

static u16 rd_u16(const u8 *p)
{
    return (u16)((u16)p[0] | ((u16)p[1] << 8));
}

static u32 rd_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u64 rd_u64(const u8 *p)
{
    return (u64)rd_u32(p) | ((u64)rd_u32(p + 4) << 32);
}

static float rd_f32(const u8 *p)
{
    u32 bits = rd_u32(p);
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

static u64 hash_rgba_alpha(const u8 *rgba, u32 w, u32 h, int *is_shadow_or_flat)
{
    u64 hv = 0xCBF29CE484222325ULL;
    const u64 prime = 0x100000001B3ULL;
    const u32 n = w * h;
    u32 i;
    u8 max_r = 0u, max_g = 0u, max_b = 0u;
    int any = 0;

    for (i = 0; i < n; i++) {
        u8 a = rgba[i * 4u + 3u];
        hv ^= (u64)(a > 0u ? 1u : 0u);
        hv *= prime;
        if (a > 0u) {
            u8 r = rgba[i * 4u + 0u];
            u8 g = rgba[i * 4u + 1u];
            u8 b = rgba[i * 4u + 2u];
            if (r > max_r) max_r = r;
            if (g > max_g) max_g = g;
            if (b > max_b) max_b = b;
            any = 1;
        }
    }
    if (is_shadow_or_flat != NULL) {
        int all_dark = (max_r <= 32 && max_g <= 32 && max_b <= 32);
        *is_shadow_or_flat = (!any) || all_dark;
    }
    return hv;
}

static int load_esr_file(const char *path)
{
    FILE *fp;
    u8 hdr[ESR_HEADER_BYTES];
    EidosSpriteRelightAsset a;
    size_t sz_atlas, sz_asm;

    if (g_n_assets >= ESR_MAX_ASSETS) {
        return -1;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return -1;
    }
    if (fread(hdr, 1, ESR_HEADER_BYTES, fp) != ESR_HEADER_BYTES || memcmp(hdr, "ESR1", 4) != 0) {
        fclose(fp);
        return -1;
    }
    memset(&a, 0, sizeof a);
    a.monsno = rd_u32(hdr + 4);
    a.is_back = rd_u32(hdr + 8);
    a.atlas_w = rd_u16(hdr + 12);
    a.atlas_h = rd_u16(hdr + 14);
    a.asm_w = rd_u16(hdr + 16);
    a.asm_h = rd_u16(hdr + 18);
    a.alpha_hash = rd_u64(hdr + 20);
    a.l_cal[0] = rd_f32(hdr + 28);
    a.l_cal[1] = rd_f32(hdr + 32);
    a.l_cal[2] = rd_f32(hdr + 36);
    a.flame_uv[0] = rd_f32(hdr + 40);
    a.flame_uv[1] = rd_f32(hdr + 44);

    sz_atlas = (size_t)a.atlas_w * (size_t)a.atlas_h * 4u;
    sz_asm = (size_t)a.asm_w * (size_t)a.asm_h * 4u;
    fclose(fp);
    if (sz_atlas == 0 || sz_asm == 0 || sz_atlas > 1024u * 1024u || sz_asm > 1024u * 1024u) {
        return -1;
    }
    /* Pixel payloads stay NULL until this specific asset is matched, avoiding
     * reading ~97 MB of .esr files synchronously on the first battle frame. */
    snprintf(g_asset_paths[g_n_assets], sizeof g_asset_paths[g_n_assets], "%s", path);
    g_asset_failed[g_n_assets] = 0;
    g_assets[g_n_assets++] = a;
    return 0;
}

static const EidosSpriteRelightAsset *ensure_asset_pixels(u32 idx)
{
    EidosSpriteRelightAsset *a = &g_assets[idx];
    FILE *fp;
    size_t sz_atlas, sz_asm;
    u8 *atlas_albedo, *atlas_nrm_ao, *asm_albedo, *asm_nrm_ao;

    if (a->atlas_albedo != NULL) {
        return a;
    }
    if (g_asset_failed[idx]) {
        return NULL;
    }
    fp = fopen(g_asset_paths[idx], "rb");
    if (fp == NULL) {
        g_asset_failed[idx] = 1;
        return NULL;
    }
    if (fseek(fp, (long)ESR_HEADER_BYTES, SEEK_SET) != 0) {
        fclose(fp);
        g_asset_failed[idx] = 1;
        return NULL;
    }
    sz_atlas = (size_t)a->atlas_w * (size_t)a->atlas_h * 4u;
    sz_asm = (size_t)a->asm_w * (size_t)a->asm_h * 4u;
    atlas_albedo = (u8 *)malloc(sz_atlas);
    atlas_nrm_ao = (u8 *)malloc(sz_atlas);
    asm_albedo = (u8 *)malloc(sz_asm);
    asm_nrm_ao = (u8 *)malloc(sz_asm);
    if (atlas_albedo == NULL || atlas_nrm_ao == NULL || asm_albedo == NULL || asm_nrm_ao == NULL
        || fread(atlas_albedo, 1, sz_atlas, fp) != sz_atlas
        || fread(atlas_nrm_ao, 1, sz_atlas, fp) != sz_atlas
        || fread(asm_albedo, 1, sz_asm, fp) != sz_asm
        || fread(asm_nrm_ao, 1, sz_asm, fp) != sz_asm) {
        free(atlas_albedo);
        free(atlas_nrm_ao);
        free(asm_albedo);
        free(asm_nrm_ao);
        fclose(fp);
        g_asset_failed[idx] = 1;
        return NULL;
    }
    fclose(fp);
    a->atlas_albedo = atlas_albedo;
    a->atlas_nrm_ao = atlas_nrm_ao;
    a->asm_albedo = asm_albedo;
    a->asm_nrm_ao = asm_nrm_ao;
    return a;
}

static int scan_dir(const char *dir)
{
#if !defined(_WIN32)
    DIR *dp;
    struct dirent *de;
    char full[768];
    int n = 0;

    if (dir == NULL || dir[0] == '\0') {
        return 0;
    }
    dp = opendir(dir);
    if (dp == NULL) {
        return 0;
    }
    while ((de = readdir(dp)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len > 4 && strcmp(de->d_name + len - 4, ".esr") == 0) {
            snprintf(full, sizeof full, "%s/%s", dir, de->d_name);
            if (load_esr_file(full) == 0) {
                n++;
            }
        }
    }
    closedir(dp);
    return n;
#else
    WIN32_FIND_DATAA fd;
    HANDLE h;
    char pat[768], full[768];
    int n = 0;

    if (dir == NULL || dir[0] == '\0') {
        return 0;
    }
    snprintf(pat, sizeof pat, "%s\\*.esr", dir);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            snprintf(full, sizeof full, "%s\\%s", dir, fd.cFileName);
            if (load_esr_file(full) == 0) {
                n++;
            }
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
#endif
}

static void ensure_loaded(void)
{
    const char *env;
    const char *home;
    char buf[512];

    if (g_loaded) {
        return;
    }
    g_loaded = 1;
    if (g_custom_dir[0] != '\0' && scan_dir(g_custom_dir) > 0) {
        return;
    }
    env = getenv("EIDOS_REMASTER_DIR");
    if (env != NULL && env[0] != '\0' && scan_dir(env) > 0) {
        return;
    }
    env = getenv("EIDOS_PUBLIC_DIR");
    if (env != NULL && env[0] != '\0') {
        snprintf(buf, sizeof buf, "%s/remaster", env);
        if (scan_dir(buf) > 0) {
            return;
        }
    }
    if (scan_dir("/storage/emulated/0/Documents/eidos/remaster") > 0) {
        return;
    }
    if (scan_dir("./eidos_data/remaster") > 0 || scan_dir("../eidos_data/remaster") > 0
        || scan_dir("../../eidos_data/remaster") > 0) {
        return;
    }
    home = getenv("HOME");
    if (home != NULL && home[0] != '\0') {
        snprintf(buf, sizeof buf, "%s/.local/share/eidos/remaster", home);
        if (scan_dir(buf) > 0) {
            return;
        }
        snprintf(buf, sizeof buf, "%s/poketest/eidos_data/remaster", home);
        (void)scan_dir(buf);
    }
}

void eidos_relight_set_dir(const char *dir)
{
    if (dir != NULL) {
        snprintf(g_custom_dir, sizeof g_custom_dir, "%s", dir);
    }
}

const EidosSpriteRelightAsset *eidos_relight_find_by_species(int monsno, int is_back)
{
    u32 i;
    const u32 m = (u32)monsno;
    const u32 b = is_back ? 1u : 0u;

    ensure_loaded();
    for (i = 0; i < g_n_assets; i++) {
        if (g_assets[i].monsno == m && g_assets[i].is_back == b) {
            return ensure_asset_pixels(i);
        }
    }
    return NULL;
}

const EidosSpriteRelightAsset *eidos_relight_find_by_atlas(const u8 *rgba, u32 w, u32 h)
{
    u64 hv;
    u32 i;

    if (rgba == NULL || w != 256u || h != 128u) {
        return NULL;
    }
    ensure_loaded();
    if (g_n_assets == 0) {
        return NULL;
    }
    int is_shadow_or_flat = 0;
    hv = hash_rgba_alpha(rgba, w, h, &is_shadow_or_flat);
    if (is_shadow_or_flat) {
        return NULL;
    }
    for (i = 0; i < g_n_assets; i++) {
        if (g_assets[i].alpha_hash == hv) {
            return ensure_asset_pixels(i);
        }
    }
    return NULL;
}

int eidos_relight_mode_from_hour(int hour_24)
{
    int h = ((hour_24 % 24) + 24) % 24;
    if (h >= 17 && h <= 19) {
        return EIDOS_RELIGHT_SUNSET;
    }
    if (h >= 20 || h <= 4) {
        return EIDOS_RELIGHT_NIGHT;
    }
    return EIDOS_RELIGHT_DAY;
}

int eidos_relight_mode_from_sun(const G3dSun *sun)
{
    if (sun != NULL && sun->valid) {
        if (sun->moon != 0u) {
            return EIDOS_RELIGHT_NIGHT;
        }
        if (sun->dir[1] < 0.36f) {
            return EIDOS_RELIGHT_SUNSET;
        }
        return EIDOS_RELIGHT_DAY;
    }
    {
        time_t now = time(NULL);
        struct tm *lt = localtime(&now);
        if (lt != NULL) {
            return eidos_relight_mode_from_hour(lt->tm_hour);
        }
    }
    return EIDOS_RELIGHT_DAY;
}

static void az_el_to_vec(float az_deg, float el_deg, float out[3])
{
    const float rad = 3.14159265358979323846f / 180.0f;
    const float az = az_deg * rad;
    const float el = el_deg * rad;
    const float ce = cosf(el);
    float lx = sinf(az) * ce;
    float ly = sinf(el);
    float lz = cosf(az) * ce;
    float inv = 1.0f / sqrtf(lx * lx + ly * ly + lz * lz + 1e-8f);
    out[0] = lx * inv;
    out[1] = ly * inv;
    out[2] = lz * inv;
}

void eidos_relight_fill_preset(int mode, const float l_cal[3], EidosRelightParams *out)
{
    float ldyn[3];

    memset(out, 0, sizeof *out);
    if (l_cal != NULL) {
        out->lcal[0] = l_cal[0];
        out->lcal[1] = l_cal[1];
        out->lcal[2] = l_cal[2];
    } else {
        out->lcal[0] = 0.0f;
        out->lcal[1] = 0.5f;
        out->lcal[2] = 0.866f;
    }
    out->lcal[3] = 0.52f; /* ao_weight */
    out->light[3] = 1.00f; /* brightness */

    if (mode == EIDOS_RELIGHT_SUNSET) {
        az_el_to_vec(50.0f, 14.0f, ldyn);
        out->ldyn[0] = ldyn[0]; out->ldyn[1] = ldyn[1]; out->ldyn[2] = ldyn[2];
        out->ldyn[3] = 0.45f;
        out->light[0] = 0.98f; out->light[1] = 0.82f; out->light[2] = 0.66f;
        out->shadow[0] = 0.48f; out->shadow[1] = 0.42f; out->shadow[2] = 0.64f; out->shadow[3] = 0.46f;
        out->deep[0] = 0.34f; out->deep[1] = 0.29f; out->deep[2] = 0.50f;
        out->rim[0] = 1.14f; out->rim[1] = 0.74f; out->rim[2] = 0.42f; out->rim[3] = 0.22f;
    } else if (mode == EIDOS_RELIGHT_NIGHT) {
        az_el_to_vec(-38.0f, 44.0f, ldyn);
        out->ldyn[0] = ldyn[0]; out->ldyn[1] = ldyn[1]; out->ldyn[2] = ldyn[2];
        out->ldyn[3] = 0.45f;
        out->light[0] = 0.76f; out->light[1] = 0.82f; out->light[2] = 0.94f;
        out->shadow[0] = 0.40f; out->shadow[1] = 0.44f; out->shadow[2] = 0.64f; out->shadow[3] = 0.56f;
        out->deep[0] = 0.28f; out->deep[1] = 0.31f; out->deep[2] = 0.48f;
        out->rim[0] = 0.74f; out->rim[1] = 0.86f; out->rim[2] = 1.05f; out->rim[3] = 0.20f;
    } else {
        /* EIDOS_RELIGHT_DAY (Soft Sun) */
        az_el_to_vec(48.0f, 35.0f, ldyn);
        out->ldyn[0] = ldyn[0]; out->ldyn[1] = ldyn[1]; out->ldyn[2] = ldyn[2];
        out->ldyn[3] = 0.45f;
        out->light[0] = 1.00f; out->light[1] = 0.99f; out->light[2] = 0.96f;
        out->shadow[0] = 0.72f; out->shadow[1] = 0.70f; out->shadow[2] = 0.78f; out->shadow[3] = 0.22f;
        out->deep[0] = 0.54f; out->deep[1] = 0.52f; out->deep[2] = 0.64f;
        out->rim[0] = 0.0f; out->rim[1] = 0.0f; out->rim[2] = 0.0f; out->rim[3] = 0.0f;
    }
}
