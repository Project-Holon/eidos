// engine/platform/shaders/g3d_light.hlsli -- the light of a frame, for g3d.hlsl's variants.

cbuffer LightUniforms : register(b1, space3)
{
    float4 u_shade;     // what a whole shadow leaves of each colour, and how much of it there is
    float4 u_lit;       // what the light makes of each colour
    float4 u_unit;      // a unit in u, v and depth; v's slope of level ground
    float4 u_edge;      // the least half width, how much wider a unit off, the most; the square
    float4 u_mapx;      // a step along the map's x and z in u, v, depth
    float4 u_mapz;
    float4 u_faint;     // what is left of the shadow far from its caster, how far that is; what is left of a painted one
};
