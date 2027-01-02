// engine/platform/shaders/g3d_sunmap.hlsli -- the light's depth picture, for g3d.hlsl's variants with shadows.

[[vk::combinedImageSampler]] Texture2D<float4> sunmap : register(t2, space2);
[[vk::combinedImageSampler]] SamplerState sunsmp : register(s2, space2);

#define SUN_SQUARES true
float sun_at(float2 q) { return sunmap.SampleLevel(sunsmp, q, 0.0).r; }
