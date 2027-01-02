// engine/platform/shaders/g3d_sunk.hlsl -- g3d.hlsl for a battle with a sprite under
// the surface it stands on (sunk.h), without shadows.  (The light's uniforms keep
// their place, unread: a shader's uniform blocks are numbered without a gap.)
//
// stages: fs

#define SUNK 1
#include "g3d_light.hlsli"
#include "g3d_sunk.hlsli"
#include "g3d.hlsl"
