// engine/platform/shaders/sun_map.hlsl -- a battle's map as the light sees it
// (plat_gl3d.c's k_vcast and k_fcast, which say how each kind of thing casts).

struct VSIn
{
    float3 pos : TEXCOORD0;
    float2 st : TEXCOORD1;
    float4 rgb : TEXCOORD2;
};

struct VSOut
{
    float4 pos : SV_Position;
    float2 st : TEXCOORD0;
    float tag : TEXCOORD1;
    float3 wpos : TEXCOORD2;
};

cbuffer VertexUniforms : register(b0, space1)
{
    float4 box[3];
    float4 way;         // toward the light; a unit of the map
    float4 pivot;       // xyz; w: turned to the camera, here to the light
    float4 foot;        // BmapDraw.foot, tall; the map's east in the battle: the way a tuft is wide
};

VSOut vs_main(VSIn i)
{
    VSOut o;
    float4 p = float4(i.pos, 1.0);
    if (foot.y > 0.0) {         // (leaned so that its shadow lies where the rule wants it)
        float2 along = way.xz / max(way.y, 0.01), off = -along / max(length(along), 0.001), north = float2(foot.w, -foot.z);
        float turn = 0.49 * dot(off, foot.zw);      // (LAID_TURN)
        float2 lies = foot.zw * sin(turn) + north * (dot(off, north) < 0.0 ? -cos(turn) : cos(turn));
        p.xz += (lies * max(length(along), 1.0) + along) * max(foot.x - i.st.y, 0.0) * foot.y;
        p.xyz += way.xyz * way.w * 1.5;             // (a place on the ground looks from a unit up its ray: the foot of a
                                                    // blade was under that and had no shadow)
    }
    if (pivot.w > 0.0) {
        float3 z = normalize(float3(way.x, 0.0, way.z)), d = i.pos - pivot.xyz;
        p.xyz = pivot.xyz + float3(z.z, 0.0, -z.x) * d.x + float3(0.0, d.y, 0.0) + z * d.z + way.xyz * way.w;
    }
    o.wpos = p.xyz;
    o.st = i.st;
    o.tag = i.rgb.a * 255.0;
    float3 q = float3(dot(box[0], p), dot(box[1], p), dot(box[2], p));
    o.pos = float4(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, clamp(q.z, 0.0, 1.0), 1.0);
    return o;
}

[[vk::combinedImageSampler]] Texture2D<float4> tex : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState smp : register(s0, space2);

cbuffer FragmentUniforms : register(b0, space3)
{
    float4 how;         // textured, entries of clr, grass or leaves, how much lower a level surface casts (depth)
    float4 rise;        // how much higher a leaf does (x)
    float4 clr[32];
};

#include "trees_out.hlsli"

struct FSOut
{
    float depth : SV_Target0;
    float z : SV_Depth;
};

FSOut fs_main(VSOut i)
{
    FSOut o;
    float3 n = cross(ddx(i.wpos), ddy(i.wpos));     // (before any discard)
    float2 sx = ddx(i.st), sy = ddy(i.st);
    if (how.y > 0.5 && i.tag > 0.5 && tree_out(i.wpos, i.st, i.tag, int(how.y + 0.5))) discard;
    if (how.x > 0.5 && tex.SampleGrad(smp, i.st, sx, sy).a < 0.5) discard;
    float up = abs(n.y) / max(length(n), 1e-20);
    o.z = clamp(i.pos.z + (how.z > 0.5 ? -rise.x : up > 0.9 ? how.w : 0.0), 0.0, 1.0);
    o.depth = o.z;
    return o;
}
