// engine/platform/shaders/sun_look.hlsli -- how a pixel looks its shadow up in the light's depth picture
// (plat_gl3d.c's SUN_LOOK, which says how).  The file before it gives sun_at (the depth picture) and the cbuffer's
// u_shade, u_lit, u_edge, u_faint; the shader sets the places below.

static float4 v_sun;        // u, v, depth; the marks of plat_sun.h's recv
static float2 v_map;        // the place on the map
static float4 s_unit;       // a unit in u, v and depth; v's slope of level ground
static float3 s_mapx;       // a step along the map's x in u, v, depth
static float3 s_mapz;       // ... and its z

// how much it can be shaded, and its marks: 2 level, 4 a tree's foot, 8 a battle's sprite
float sun_w() { return v_sun.w - 2.0 * floor((v_sun.w + 0.5) / 2.0); }
bool sun_mark(int m) { return (int(v_sun.w + 0.5) & m) != 0; }

// what is over the place `at` that many units aside, in units along the light (below 0: nothing)
float sun_over(float3 at, float2 d, float slope)
{
    return (at.z - sun_at(at.xy + d * s_unit.xy)) / s_unit.z + d.y * slope;
}

float sun_slope() { return sqrt(max(1.0 - s_unit.w * s_unit.w, 0.0)) / s_unit.w; }

// the middle of the place's square, the light's slope over it and the widest edge there
float3 sun_square(out float slope, out float most)
{
    float3 at = v_sun.xyz;
    slope = 0.0;
    most = min(u_edge.z, 1.2);
    if (sun_mark(2)) {
        slope = sun_slope();
        most = u_edge.z;
        if (SUN_SQUARES && u_edge.w > 0.0) {
            float2 d = (floor(v_map / u_edge.w) + 0.5) * u_edge.w - v_map;
            at += s_mapx * d.x + s_mapz * d.y;
        }
    }
    return at;
}

// how much of a whole shadow falls there
float sun_shadow(float3 at, float slope, float most)
{
    float n = 0.0, off = 0.0, dark = 0.0;
    for (int i = 0; i < 16; i++) {
        float h = sun_over(at, (float2(float(i & 3), float(i >> 2)) - 1.5) * most / 1.5, slope);
        if (h > 0.0) { n += 1.0; off += h; }
    }
    if (n > 0.0) {
        off /= n;
        float wide = min(u_edge.x + u_edge.y * off, most);
        for (int k = 0; k < 25; k++) {
            float h = sun_over(at, (float2(float(k % 5), float(k / 5)) - 2.0) * wide / 2.0, slope);
            dark += h > 0.0 ? 0.04 : 0.0;
        }
        dark *= lerp(1.0, u_faint.x, clamp(off / u_faint.y, 0.0, 1.0));
    }
    return dark;
}

// ... on the ground about a battle sprite's feet, half a tile each way: what lies at an edge is half in it
float sun_stood()
{
    float n = 0.0, off = 0.0;
    for (int i = 0; i < 25; i++) {
        float h = sun_over(v_sun.xyz + s_mapx * (float(i % 5) - 2.0) * 4.0 + s_mapz * (float(i / 5) - 2.0) * 4.0,
                           float2(0.0, 0.0), 0.0);
        if (h > 0.0) { n += 1.0; off += h; }
    }
    return n * 0.04 * lerp(1.0, u_faint.x, clamp(off / max(n, 1.0) / u_faint.y, 0.0, 1.0));
}

float sun_dark()
{
    float2 e = min(v_sun.xy, 1.0 - v_sun.xy);
    float in_view = clamp(min(e.x, e.y) * 20.0, 0.0, 1.0);
    if (sun_w() <= 0.0 || in_view <= 0.0) return 0.0;
    if (sun_mark(8)) return sun_stood() * in_view * sun_w();
    float slope, most;
    float3 at = sun_square(slope, most);
    return sun_shadow(at, slope, most) * in_view * sun_w();
}
