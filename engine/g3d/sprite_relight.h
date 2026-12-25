/*
 * engine/g3d/sprite_relight.h -- Runtime loader & V4 hybrid cel-shading presets
 * for Eidos Sprite Remaster (.esr) packs (normal + AO + de-shaded albedo).
 */
#ifndef EIDOS_SPRITE_RELIGHT_H
#define EIDOS_SPRITE_RELIGHT_H

#include "g3d.h"
#include "hw3d.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EIDOS_RELIGHT_DAY    0
#define EIDOS_RELIGHT_SUNSET 1
#define EIDOS_RELIGHT_NIGHT  2

typedef struct EidosSpriteRelightAsset {
    u32 monsno;
    u32 is_back;
    u16 atlas_w, atlas_h;
    u16 asm_w, asm_h;
    u64 alpha_hash;
    float l_cal[3];
    float flame_uv[2];
    u8 *atlas_albedo;   /* atlas_w * atlas_h * 4 (RGBA8) */
    u8 *atlas_nrm_ao;   /* atlas_w * atlas_h * 4 (R=Nx, G=Ny, B=AO, A=mat_code) */
    u8 *asm_albedo;     /* asm_w * asm_h * 4 (RGBA8) */
    u8 *asm_nrm_ao;     /* asm_w * asm_h * 4 (R=Nx, G=Ny, B=AO, A=mat_code) */
} EidosSpriteRelightAsset;

/* GPU uniform block for V4 hybrid anime cel-shading (shared by GL3D & GLView). */
typedef struct EidosRelightParams {
    float ldyn[4];      /* xyz = L_dyn (unit), w = w_match */
    float lcal[4];      /* xyz = L_cal (unit), w = ao_weight */
    float light[4];     /* rgb = lit tint,     w = brightness */
    float shadow[4];    /* rgb = mid shadow,   w = flame_strength */
    float deep[4];      /* rgb = deep shadow,  w = unused */
    float rim[4];       /* rgb = rim tint,     w = rim_strength */
} EidosRelightParams;

/* Optional explicit directory containing *.esr files (otherwise auto-discovers). */
void eidos_relight_set_dir(const char *dir);

/* Lookup by National Dex species + view (0=front, 1=back). NULL if unavailable. */
const EidosSpriteRelightAsset *eidos_relight_find_by_species(int monsno, int is_back);

/* Lookup by 256x128 RGBA8 MCSS atlas opaque bitmask hash. NULL if unavailable. */
const EidosSpriteRelightAsset *eidos_relight_find_by_atlas(const u8 *rgba, u32 w, u32 h);

/* Map 24h clock (0..23) or G3dSun state to Day / Sunset / Night preset mode. */
int eidos_relight_mode_from_hour(int hour_24);
int eidos_relight_mode_from_sun(const G3dSun *sun);

/* Fill GPU uniform parameters for the requested Day/Sunset/Night preset. */
void eidos_relight_fill_preset(int mode, const float l_cal[3], EidosRelightParams *out);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_SPRITE_RELIGHT_H */
