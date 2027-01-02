// engine/platform/shaders/g3d_sunk.hlsli -- a sprite under the surface it stands on (sunk.h), for g3d.hlsl's variants
// (plat_gl3d.c's SUNK, whose words these are).  Places on the screen count from its lowest row, as there.

cbuffer SunkUniforms : register(b2, space3)
{
    float4 u_sunk;      // the surface's place on the screen, a texel's size there, how much nearer it is a pixel lower
    float4 u_sunk2;     // its middle and half width, how much lower the line is before it than beside it (texels), what is
                        // left of it under there
    float4 u_sunk3;     // the waves' height and time; the lines of the feet (-1: one line); the screen's rows
    float4 u_cast;      // the game's own shadow of a sunk sprite: its line on the screen, nothing before it; the slope
    float4 u_sunk4[4];  // (loose)
    float4 u_foot[12];  // (foot)
    float4 u_deep[32];  // (deep: four cells of six bits a number)
    float4 u_over[24];  // level water of a move (Surf's) and the sunk sprites it stands higher than
    float4 u_deeper[2]; // how much deeper a level surface is a pixel higher
    float4 u_overedge[32]; // (edge: two columns of its picture a value, 40 more, four of six bits a number; 63: none)
};

static float2 f_at;     // the pixel, from the screen's lowest row
static float f_z;

// A move's own level water (Surf's stands higher than the ground) would end a sunk sprite in a straight line.  What a
// sprite shows over its own line stays whole: there the water lies just behind it, still before the ground.
float over_sunk(float2 zg)
{
    for (int i = 0; i < 8; i++) {
        float4 a = u_over[3 * i], b = u_over[3 * i + 1], w = u_over[3 * i + 2];
        float deeper = u_deeper[i >> 2][i & 3];
        if (a.z <= 0.0 || f_z > a.w + 0.7 * a.z * deeper || zg.y < 0.5 * deeper || abs(zg.x) > 0.3 * zg.y) continue;
        float2 d = floor((f_at - a.xy) / a.z) + 0.5;
        float c = w.z > 0.0 ? d.x : 2.0 * floor(d.x * 0.5) + 1.0, x = (c - b.x) / max(b.y, 1.0);
        float ln = b.z * (min(x * x, 1.0) - 1.0) + b.w
                   + w.x * (sin(c * 0.55 + w.y * 0.05) + sin(c * 0.21 - w.y * 0.031)) * 0.5;
        int k = int(floor(d.x * 0.5)) + 32;
        if (k >= 0 && k < 64) {
            int e = (int(u_overedge[4 * i + (k >> 4)][(k >> 2) & 3]) >> (6 * (k & 3))) & 63;
            ln = e < 63 ? float(e - 40) : ln;
        }
        if (d.y >= floor(ln + 0.5) && abs(d.x - b.x) < b.y + 32.0) {
            return a.w - deeper * (max(a.y + 1.5 * a.z - f_at.y, 0.0) - 0.7 * a.z);
        }
    }
    return f_z;
}
