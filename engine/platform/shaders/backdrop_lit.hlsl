// engine/platform/shaders/backdrop_lit.hlsl -- backdrop.hlsl with the shadows of the sun
// or the moon (plat_sun.h, a battle's three boxes).
//
// stages: fs

#define SUN 1
#include "backdrop_sunmap.hlsli"
#include "sun_look.hlsli"
#include "backdrop.hlsl"
