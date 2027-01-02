// engine/platform/shaders/sunk_fx.hlsl -- the effects of the sunk sprites (sunk.h,
// plat_gl3d.c's k_vsfx and k_fsfx): pictures at places of the battle, tested
// against its depth, written nowhere in it.

struct VSIn
{
    float4 pos : TEXCOORD0;
    float2 st : TEXCOORD1;
    float4 rgba : TEXCOORD2;
    float4 lie : TEXCOORD3;
};

struct VSOut
{
    float4 pos : SV_Position;
    float2 st : TEXCOORD0;
    float4 rgba : TEXCOORD1;
    nointerpolation float4 lie : TEXCOORD2;     // its place in the light's near box (u, v, depth); the fourth 0: no shadow on it
};

VSOut vs_main(VSIn i)
{
    VSOut o;
    o.st = i.st;
    o.rgba = i.rgba;
    o.lie = i.lie;
    o.pos = float4(i.pos.x, i.pos.y, 0.5 * (i.pos.z + i.pos.w), i.pos.w);
    return o;
}

[[vk::combinedImageSampler]] Texture2D<float4> tex : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState smp : register(s0, space2);
[[vk::combinedImageSampler]] Texture2D<float4> sunmap : register(t1, space2);
[[vk::combinedImageSampler]] SamplerState sunsmp : register(s1, space2);
[[vk::combinedImageSampler]] Texture2D<float4> ownmap : register(t2, space2);   // (the shadows the Pokemon cast: as the
[[vk::combinedImageSampler]] SamplerState ownsmp : register(s2, space2);        // ground takes them, sun_laid)

cbuffer FragmentUniforms : register(b0, space3)
{
    float4 unit;
    float4 shade;
    float4 high;        // x: the height of the light
};

struct FSOut
{
    float4 color : SV_Target0;
    float id : SV_Target1;
    float depth : SV_Target2;
};

FSOut fs_main(VSOut i)
{
    FSOut o;
    float4 t = tex.Sample(smp, i.st);
    float a = t.a * i.rgba.a;
    if (a < 0.02) discard;
    if (i.lie.w > 0.5) {
        float dark = 0.0;
        for (int k = 0; k < 9; k++) {
            float2 d = (float2(float(k % 3), float(k / 3)) - 1.0) * 0.6;
            dark += i.lie.z > sunmap.SampleLevel(sunsmp, i.lie.xy + d * unit.xy, 0.0).r ? 1.0 / 9.0 : 0.0;
        }
        for (int m = 0; m < 25; m++) {      // (a gap of a few units between two feet leaves no light column)
            float2 d = (float2(float(m % 5), float(m / 5)) - 2.0) * 1.5;
            float h = (i.lie.z - ownmap.SampleLevel(ownsmp, i.lie.xy + d * unit.xy, 0.0).r) / unit.z * high.x;
            if (h > 0.0 && h < 24.0) dark = 1.0;
        }
        t.rgb *= lerp(float3(1.0, 1.0, 1.0), shade.rgb, shade.a * dark);
    }
    o.color = float4(t.rgb * i.rgba.rgb * a, a);
    o.id = 0.0;
    o.depth = i.pos.z;
    return o;
}
