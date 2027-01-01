// engine/platform/shaders/backdrop_sunmap.hlsli -- the light's pictures and the light, for backdrop.hlsl with shadows.

[[vk::combinedImageSampler]] Texture2D<float4> sunmap : register(t1, space2);   // the near box
[[vk::combinedImageSampler]] SamplerState sunsmp : register(s1, space2);
[[vk::combinedImageSampler]] Texture2D<float4> farmap : register(t2, space2);   // the other two, side by side
[[vk::combinedImageSampler]] SamplerState farsmp : register(s2, space2);
[[vk::combinedImageSampler]] Texture2D<float4> ownmap : register(t3, space2);   // the near box with the Pokemon alone
[[vk::combinedImageSampler]] SamplerState ownsmp : register(s3, space2);
[[vk::combinedImageSampler]] Texture2D<float4> ball : register(t4, space2);     // the thrown ball (SunFrame.thrown)
[[vk::combinedImageSampler]] SamplerState ballsmp : register(s4, space2);

cbuffer LightUniforms : register(b1, space3)
{
    float4 u_box[9];
    float4 u_units[3];
    float4 u_mapxs[3];
    float4 u_mapzs[3];
    float4 u_tomap[2];
    float4 u_way;       // toward the light, and a unit of the map
    float4 u_shade;
    float4 u_lit;
    float4 u_edge;
    float4 u_faint;
    float4 u_ballst[2];
    float4 u_ballends;
    float4 u_ballhow;
};

static int s_box;
static bool s_own = false;

#define SUN_SQUARES false       // (a battle's camera is close: the squares show as blocks)
float sun_at(float2 q)
{
    if (s_own) return ownmap.SampleLevel(ownsmp, q, 0.0).r;
    if (s_box == 0) return sunmap.SampleLevel(sunsmp, q, 0.0).r;
    return farmap.SampleLevel(farsmp, float2((clamp(q.x, 0.0, 1.0) + float(s_box - 1)) * 0.5, q.y), 0.0).r;
}
