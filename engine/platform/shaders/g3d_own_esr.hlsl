// engine/platform/shaders/g3d_own_esr.hlsl -- g3d.hlsl's fragment shader with
// OWN_DEPTH_ONLY and MasterUnima V5 remastered battle sprites (plat_esr.h).
//
// stages: fs

#define OWN_DEPTH_ONLY 1
#define ESR 1
[[vk::combinedImageSampler]] Texture2D<float4> esr_alb : register(t2, space2);
[[vk::combinedImageSampler]] SamplerState esr_alb_smp : register(s2, space2);
[[vk::combinedImageSampler]] Texture2D<float4> esr_nrm : register(t3, space2);
[[vk::combinedImageSampler]] SamplerState esr_nrm_smp : register(s3, space2);
[[vk::combinedImageSampler]] Texture2D<float4> esr_spill : register(t4, space2);
[[vk::combinedImageSampler]] SamplerState esr_spill_smp : register(s4, space2);
#include "g3d.hlsl"
