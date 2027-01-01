// engine/platform/shaders/g3d_sun_own.hlsl -- g3d_own.hlsl with the shadows.
//
// stages: fs

#define SUN 1
#define OWN_DEPTH_ONLY 1
#include "g3d_light.hlsli"
#include "g3d_sunmap.hlsli"
#include "sun_look.hlsli"
#include "g3d.hlsl"
