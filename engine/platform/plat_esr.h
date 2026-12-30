/*
 * engine/platform/plat_esr.h -- MasterUnima V5 remastered sprite pack (.esr)
 * loader, O(1) FNV-1a alpha-mask index, LRU payload cache, and preset math.
 *
 * Zero per-frame I/O: esr_init() scans only the 64-byte ESR2 headers at
 * startup. Payloads (256x128 RGBA8 albedo, packed normal/AO/mat/near_sil,
 * and optional precomputed dual-lobe emissive spill) are loaded lazily on
 * first match and kept in a bounded LRU cache.
 */
#ifndef EIDOS_PLAT_ESR_H
#define EIDOS_PLAT_ESR_H

#include "hw3d.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESR_ATLAS_W 256u
#define ESR_ATLAS_H 128u
#define ESR_ATLAS_PX (ESR_ATLAS_W * ESR_ATLAS_H)
#define ESR_ATLAS_BYTES (ESR_ATLAS_PX * 4u)

#define ESR_FLAG_BACK     (1u << 0)
#define ESR_FLAG_FEMALE   (1u << 1)
#define ESR_FLAG_EMISSIVE (1u << 2)

#define ESR_DEFAULT_DIR_LIGHT_STR 0.045f
#define ESR_DEFAULT_BLOOM_SCALE   0.40f

typedef struct EsrLightUniforms {
    int preset_id;       /* 1 Day, 2 Sunset, 3 Night, 4 Fixed */
    float l_dyn[3];      /* normalized direction from az/el */
    float w_match;       /* blend weight toward L_cal */
    float ao_weight;     /* ambient occlusion weight */
    float dir_light_str; /* grazing rim intensity (default 0.14) */
    float bloom_mult;    /* preset bloom multiplier */
    float light[3];      /* preset light RGB * bright */
    float shadow[3];     /* preset shadow tint RGB */
    float deep[3];       /* preset deep shadow tint RGB */
    float rim[3];        /* silhouette rim RGB */
    float rim_str;       /* silhouette rim strength */
    float key[3];        /* directional grazing rim color RGB */
} EsrLightUniforms;

typedef struct EsrPack {
    /* Header metadata (always valid for indexed entries) */
    u64 hash;
    u32 monsno;
    u32 flags;
    float l_cal[3];
    float flame_uv[2];
    float bloom_radius;
    float bloom_strength;
    int has_spill;

    /* Lazy-loaded CPU payloads (NULL when evicted or unloaded) */
    int loaded;
    u8 *albedo; /* 256x128 RGBA8: de-shaded V5 albedo */
    u8 *nrm_ao; /* 256x128 RGBA8: R=Nx, G=Ny, B=AO, A=(mat_id | (near_sil << 3)) */
    u8 *spill;  /* 256x128 RGBA8: RGB=blur(br,bg,bb), A=protected spill factor */

    /* Renderer-owned GPU handles (managed by plat_gl3d.c / plat_sdlgpu3d.c) */
    int gl_ready;
    unsigned gl_alb;
    unsigned gl_nrm;
    unsigned gl_spill;
    int sg_ready;
    void *sg_alb;
    void *sg_nrm;
    void *sg_spill;

    /* Internal LRU tracking */
    u64 last_used;
    u32 generation; /* incremented on every reload so callers detect reuse */
} EsrPack;

typedef void (*EsrEvictFn)(EsrPack *pack, void *ctx);

/* Initialize the ESR2 index (scans 64-byte headers once). Returns number of
 * indexed packs (>= 0). Safe to call multiple times (no-op after first). */
int esr_init(void);

/* Register a callback invoked before a loaded pack's CPU payloads are freed
 * during LRU eviction or esr_shutdown(), so the GPU backend can release its
 * textures and clear stale pointers. */
void esr_set_evict_cb(EsrEvictFn cb, void *ctx);

/* Free all cached payloads and index memory. */
void esr_shutdown(void);

/* Number of indexed .esr packs found by esr_init(). */
int esr_indexed_count(void);

/* Exact FNV-1a 64-bit hash over the 256x128 binary opaque alpha mask
 * (matching MasterUnima/export_eidos_assets.py fnv1a_64_alpha). */
u64 esr_hash_alpha_256x128(const u8 *rgba);

/* O(1) lookup by alpha mask hash. Loads and preprocesses payloads lazily on
 * cache miss. If vanilla_rgba != NULL, detects Shiny palette mismatch and
 * writes 0/1 to *out_is_shiny (if out_is_shiny != NULL). */
EsrPack *esr_lookup(u64 alpha_hash, const u8 *vanilla_rgba, int *out_is_shiny);

/* Fill V5 preset parameters (1 Day, 2 Sunset, 3 Night, 4 Fixed).
 * Values out of range fall back to Fixed (4). */
void esr_preset_params(int preset_id, EsrLightUniforms *out);

/* Resolve EIDOS_OPT_REMASTER_LIGHT (0 Auto, 1..4 explicit) into a concrete
 * V5 preset ID (1..4) using the snapshot's G3dSun state. */
int esr_resolve_preset(int setting_value, const G3dSun *sun);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_PLAT_ESR_H */
