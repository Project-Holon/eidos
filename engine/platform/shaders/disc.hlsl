// engine/platform/shaders/disc.hlsl -- the sun or the moon in the sky
// (G3dBackdrop.disc, plat_gl3d.c's k_fsdisc), on the dome's triangles: square
// cells of a DS pixel each.  The vertex shader is backdrop.hlsl's.

struct VSOut
{
    float4 pos : SV_Position;
    float2 st : TEXCOORD0;
    float3 rgb : TEXCOORD1;
    float3 wpos : TEXCOORD2;
    float tag : TEXCOORD3;
};

cbuffer FragmentUniforms : register(b0, space3)
{
    float4 eye;
    float4 dir;
    float4 core;        // a: how much of it shows
    float4 rimc;
    float4 look;        // the cell, how many across, 1 the moon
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
    float3 d = normalize(i.wpos - eye.xyz);
    float along = dot(d, dir.xyz);
    if (along < 0.5) discard;
    float3 r = normalize(cross(dir.xyz, float3(0.0, 1.0, 0.0)));
    float2 k = floor(float2(dot(d, r), -dot(d, cross(r, dir.xyz))) / (along * look.x) + 0.5);
    float l = length(k), rim = 0.5 * look.y;
    if (l > rim + 0.15) discard;
    float3 c = l > rim - 0.6 ? rimc.rgb : core.rgb;
    if (look.z > 0.5 && l <= rim - 0.6) {
        // the moon's dark plains
        int2 p = int2(k);
        if ((p.x >= -2 && p.x <= -1 && p.y >= -2 && p.y <= 0) || (p.x == 0 && p.y == -1)
            || (p.x >= 1 && p.x <= 2 && p.y == 2)) {
            c *= float3(0.86, 0.87, 0.94);
        }
    }
    o.color = float4(c * core.a, core.a);
    o.id = 0.0;
    o.depth = i.pos.z;
    return o;
}
