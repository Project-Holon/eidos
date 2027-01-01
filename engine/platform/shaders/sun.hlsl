// engine/platform/shaders/sun.hlsl -- the frame's polygons as the light sees them
// (plat_gl3d.c's k_vsun and k_fsun): their depth, into a picture the other
// shaders look up (sun_look.hlsli).  Row 0 is v 0, as OpenGL has it.  What
// stands nearer the light than its box, or farther, is moved onto the box's end.

struct VSIn
{
    float3 pos : TEXCOORD0;     // -1..1
    float2 st : TEXCOORD1;
    float4 rng : TEXCOORD2;     // the polygon's range of s and t
};

struct VSOut
{
    float4 pos : SV_Position;
    float2 st : TEXCOORD0;
    nointerpolation float4 rng : TEXCOORD1;
};

VSOut vs_main(VSIn i)
{
    VSOut o;
    o.st = i.st;
    o.rng = i.rng;
    o.pos = float4(i.pos.x, -i.pos.y, clamp(0.5 * i.pos.z + 0.5, 0.0, 1.0), 1.0);
    return o;
}

[[vk::combinedImageSampler]] Texture2D<float4> tex : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState smp : register(s0, space2);

cbuffer FragmentUniforms : register(b0, space3)
{
    int4 wrap;          // repeat s, repeat t, flip s, flip t
    float4 how;         // textured; under 1: that part of its texels cast (a sprite that fades)
};

int wrapc(int v, int size, int rep, int flip)
{
    if (rep == 0) return clamp(v, 0, size - 1);
    if (flip != 0) {
        int k = v & (size * 2 - 1);
        return k >= size ? size * 2 - 1 - k : k;
    }
    return v & (size - 1);
}

float fs_main(VSOut i) : SV_Target0
{
    int2 g = int2(i.pos.xy) & 3;
    if (float((g.x * 5 + g.y * 11 + (g.x & g.y) * 4) & 15) + 0.5 > how.y * 16.0) discard;
    if (how.x > 0.5) {
        float2 st = clamp(i.st, i.rng.xy, max(i.rng.xy, i.rng.zw - 0.01)) / 16.0;
        uint w, h;
        tex.GetDimensions(w, h);
        int2 at = int2(wrapc(int(floor(st.x)), int(w), wrap.x, wrap.z), wrapc(int(floor(st.y)), int(h), wrap.y, wrap.w));
        if (tex.Load(int3(at, 0)).a < 0.5) discard;
    }
    return i.pos.z;
}
