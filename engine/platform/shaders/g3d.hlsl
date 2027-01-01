// engine/platform/shaders/g3d.hlsl -- the DS 3D engine's polygons
// (plat_gl3d.c's k_vs3 and k_fs3, engine/g3d/raster.c rule for rule):
// perspective-correct colour and texture coordinates, nearest texel fetch
// with repeat, flip and clamp, modulate / decal / toon / highlight on 6-bit
// colour and 5-bit alpha, the alpha test, z or w depth, culling on the
// projected winding.  Premultiplied colour out.
//
// Three targets: the colour; the polygon ID beside it (R8 UNORM, the value
// over 255: bit 7 opaque, bit 6 fog, bits 0-5 the ID); the depth as the
// depth buffer has it (R32 float), which the edge and fog passes read.
//
// SUN: with the shadows of the sun or the moon (plat_sun.h); SUNK: a battle with
// a sprite under the surface it stands on (sunk.h).  Their files (g3d_sun.hlsl
// and the others) bring the textures and the uniforms for it.

struct VSIn
{
    float4 pos : TEXCOORD0;     // clip space, z from -w to w (the DS's, GL's)
    float2 st : TEXCOORD1;      // texel coordinates times 16
    float3 rgb : TEXCOORD2;     // 0..255
#ifdef SUN
    float4 sun : TEXCOORD3;     // its place in the light's view and its marks (plat_sun.h's recv)
    float2 map : TEXCOORD4;     // its place on the map
#endif
};

struct VSOut
{
    float4 pos : SV_Position;
    float2 st : TEXCOORD0;
    float3 rgb : TEXCOORD1;
    float cw : TEXCOORD2;       // perspective-correct clip w in world units
#ifdef SUN
    float4 sun : TEXCOORD3;
    float2 map : TEXCOORD4;
#endif
};

VSOut vs_main(VSIn i)
{
    VSOut o;
    o.st = i.st;
    o.rgb = i.rgb;
#ifdef SUN
    o.sun = i.sun;
    o.map = i.map;
#endif
    // Scale all four 20.12 coordinates together to keep reciprocal w in
    // range on mobile rasterizers, as in plat_gl3d.c.
    // depth 0..1 from GL's -1..1, so the depth values are GL's
    o.pos = float4(i.pos.x, i.pos.y, 0.5 * (i.pos.z + i.pos.w), i.pos.w) / 4096.0;
    o.cw = o.pos.w;
    return o;
}

[[vk::combinedImageSampler]] Texture2D<float4> tex : register(t0, space2);
[[vk::combinedImageSampler]] SamplerState smp : register(s0, space2);
// the wide picture of the field, for a texture read from the display capture
[[vk::combinedImageSampler]] Texture2D<float4> captex : register(t1, space2);
[[vk::combinedImageSampler]] SamplerState capsmp : register(s1, space2);

cbuffer FragmentUniforms : register(b0, space3)
{
    int4 a;         // mode (0 modulate, 1 decal, 2 toon), alpha5, textured, pass
    int4 b;         // texsize x, y, alpharef, id
    int4 wrap;      // repeat s, repeat t, flip s, flip t
    int4 c;         // toon, highlight, front, back
    int4 d;         // wbuf
    float4 e;       // x: a backdrop sprite's depth (0: the polygon's own); y: the own depth of its first cell
    float4 toontab[32];
    float4 sfog;    // research: a battle sprite under the map's fog: the fog's colour, and how much of it
    float4 cap;     // a texture read from the display capture: x, y its first texel's place in the capture,
                    // z the horizontal factor, w 1 to read it from the wide picture (a texel past the
                    // capture's edges is the window's side)
    float4 capmap;  // a capture pixel to the wide picture: xy + p * zw
};

struct FSOut
{
    float4 color : SV_Target0;
    float id : SV_Target1;
    float depth : SV_Target2;
#ifndef OWN_DEPTH_ONLY
    float z : SV_Depth;
#endif
};

int wrapc(int v, int size, int rep, int flip)
{
    if (size <= 0) return 0;
    if (rep == 0) return clamp(v, 0, size - 1);
    if (flip != 0) {
        int k = v & (size * 2 - 1);
        if (k >= size) k = size * 2 - 1 - k;
        return k;
    }
    return v & (size - 1);
}

int mod6(int a8, int b8)
{
    int a6 = a8 >> 2;
    int b6 = b8 >> 2;
    int r = ((a6 + 1) * (b6 + 1) - 1) >> 6;
    r = min(r, 63);
    return r * 255 / 63;
}

int mod5(int x, int y)
{
    int r = ((x + 1) * (y + 1) - 1) >> 5;
    return min(r, 31);
}

FSOut fs_main(VSOut i, bool front : SV_IsFrontFace)
{
    FSOut o;
#ifdef SUN
    v_sun = i.sun;
    v_map = i.map;
    s_unit = u_unit;
    s_mapx = u_mapx.xyz;
    s_mapz = u_mapz.xyz;
#endif
#ifdef SUNK
    // (before any discard: a derivative is undefined after one.  A step up the screen is -ddy here)
    f_at = float2(i.pos.x, u_sunk3.w - i.pos.y);
    f_z = i.pos.z;
    float own_z = over_sunk(float2(ddx(i.pos.z), -ddy(i.pos.z)));
    if (e.x > 0.0) own_z = 0.0;
    // from this pixel to the middle of its texel, on the screen: snow and sand take whole texels of a turned picture, or
    // a corner of a sunk one would show over the line
    float2 sunk_mid = float2(0.0, 0.0), mid_sx = ddx(i.st), mid_sy = -ddy(i.st);
    if (u_sunk.z > 0.0 && u_sunk2.w <= 0.0) {
        float2 mid_e = (floor(i.st / 16.0) + 0.5) * 16.0 - i.st;
        float det = mid_sx.x * mid_sy.y - mid_sy.x * mid_sx.y;
        if (abs(det) > 1e-6) {
            sunk_mid = float2(mid_e.x * mid_sy.y - mid_e.y * mid_sy.x, mid_e.y * mid_sx.x - mid_e.x * mid_sx.y) / det;
        }
    }
    float dip = 0.0;            // how much lower the surface meets this texel
#endif
    float fire = 0.0;           // how much of a battle's sprite is lit by its own fire (world/shade/shade.h)
    if (front) { if (c.z == 0) discard; }
    else { if (c.w == 0) discard; }
    int3 col3 = clamp(int3(floor(i.rgb + 0.001)), int3(0, 0, 0), int3(255, 255, 255));
    int3 hl = int3(0, 0, 0);
    if (c.x == 1) {
        int3 e = int3(toontab[col3.r >> 3].rgb + 0.5);
        if (c.y == 1) { hl = e; col3.g = col3.r; col3.b = col3.r; }
        else { col3 = e; }
    }
    int a5 = a.y;
    int3 colr = col3;
    if (a.z == 1) {
        int4 tc;
        if (cap.w > 0.5) {
            float2 p = i.st / 16.0 + cap.xy;
            p.x = 128.0 + (p.x - 128.0) * cap.z;
            tc = int4(captex.SampleLevel(capsmp, capmap.xy + p * capmap.zw, 0) * 255.0 + 0.5);
            tc.a = 255;
        } else {
            int x = wrapc(int(floor(i.st.x / 16.0)), b.x, wrap.x, wrap.z);
            int y = wrapc(int(floor(i.st.y / 16.0)), b.y, wrap.y, wrap.w);
            tc = int4(tex.Load(int3(x, y, 0)) * 255.0 + 0.5);
#ifdef SUNK
            if (u_cast.w > 0.0 && x < 256 && y < 128) {
                int k = (y >> 3) * 32 + (x >> 3);
                int v = (int(u_deep[k >> 4][(k >> 2) & 3]) >> (6 * (k & 3))) & 63;
                dip = v > 0 ? u_cast.w * (2.0 * float(v) - 26.0) : 0.0;
            }
#endif
        }
#ifdef SUN
        if (sun_mark(8) && tc.a >= 248) fire = float(255 - tc.a) / 7.0;
#endif
        if (a.x == 1) {
            int ta = tc.a >> 3;
            colr = (tc.rgb * ta + col3 * (31 - ta)) / 31;
        } else {
            colr = int3(mod6(tc.r, col3.r), mod6(tc.g, col3.g), mod6(tc.b, col3.b));
            a5 = mod5(tc.a >> 3, a.y);
        }
    }
    colr = min(colr + hl, int3(255, 255, 255));
#ifdef SUN
    if (sun_mark(4) && a5 < 31) a5 = int(float(a5) * u_faint.z + 0.5);
#endif
    if (a.w == 1 && a5 < 31) discard;
    if (a.w == 2 && a5 >= 31) discard;
    if (a5 == 0 || a5 <= b.z) discard;
    float al = float(a5) / 31.0;
#ifdef SUN
    float dark = sun_dark() * (1.0 - fire);
    float3 sunlit = lerp(float3(1.0, 1.0, 1.0), u_lit.rgb, sun_w() * (1.0 - dark));
    colr = min(int3(float3(colr) * sunlit * lerp(float3(1.0, 1.0, 1.0), u_shade.rgb, u_shade.a * dark) + 0.5),
               int3(255, 255, 255));
#endif
#ifdef SUNK
    if (dot(float3(f_at, 1.0), u_cast.xyz) < (any(u_cast.xy != float2(0.0, 0.0)) ? max(-dip, 0.0) : 0.0)) discard;
    float under = 0.0;          // (below its place it lies on the ground: as near as that is there, no nearer: a leaf before
                                // it stays before it)
    if (u_sunk.z > 0.0) {
        float2 d = floor((f_at + sunk_mid - u_sunk.xy) / u_sunk.z) + 0.5;
        float x = (d.x - u_sunk2.x) / max(u_sunk2.y, 1.0);
        float ln = u_cast.w > 0.0 ? -dip : u_sunk2.z * (min(x * x, 1.0) - 1.0);
        ln += u_sunk3.x * (sin(d.x * 0.55 + u_sunk3.y * 0.05) + sin(d.x * 0.21 - u_sunk3.y * 0.031)) * 0.5;
        if (u_sunk2.w <= 0.0) { // (snow and sand: sunk.h, sunk_heap)
            float cc = 2.0 * floor(d.x * 0.5) + 1.0;
            x = (cc - u_sunk2.x) / max(u_sunk2.y, 1.0);
            ln = (u_cast.w > 0.0 ? -dip : u_sunk2.z * (min(x * x, 1.0) - 1.0)) - u_sunk2.w
                 + u_sunk3.x * (sin(cc * 0.55 + u_sunk3.y * 0.05) + sin(cc * 0.21 - u_sunk3.y * 0.031)) * 0.5;
            for (int q = 0; q < 4; q++) {
                if (d.x > u_sunk4[q].x && d.x < u_sunk4[q].y && d.y < u_sunk4[q].z) discard;
            }
            if (d.y < floor(ln + 0.5) + 1.0) colr = (colr * 5) / 9;     // (the row it goes in at lies in its own shade)
        }
        if (u_sunk3.z >= 0.0) {
            ln = -1e4;
            for (int q = 0; q < 6 && float(q) < u_sunk3.z; q++) {
                float4 f = u_foot[2 * q], g = u_foot[2 * q + 1];
                if (d.x < f.x - 0.5 || d.x > f.y + 0.5) continue;
                x = (d.x - g.x) / max(g.y, 1.0);
                ln = max(ln, f.z + f.w * (min(x * x, 1.0) - 1.0)
                             + u_sunk3.x * (sin(d.x * 0.55 + u_sunk3.y * 0.05) + sin(d.x * 0.21 - u_sunk3.y * 0.031)) * 0.5);
            }
        }
        if (d.y < floor(ln + 0.5)) {
            al *= u_sunk2.w;
            if (al <= 0.0) discard;
        }
        under = u_sunk.w * max(u_sunk.y + 1.5 * u_sunk.z - f_at.y, 0.0);
    }
#endif
    o.color = float4(lerp(float3(colr) / 255.0, sfog.rgb, sfog.a) * al, al);
    o.id = float(b.w) / 255.0;
#ifdef OWN_DEPTH_ONLY
    o.depth = i.pos.z;      // (g3d_own.hlsl: the depth is the polygon's own, and no shader writes it)
#else
    // (a sprite at the depth of its place: its cells keep their own order, each cell's depth against the sprite's
    // first cell's carried on at a twentieth)
#ifdef SUNK
    o.z = e.x > 0.0 ? clamp(e.x + (i.pos.z - e.y) * 0.05 - under, 0.0, 1.0)
        : d.x == 1 ? clamp(i.cw / 4096.0, 0.0, 1.0) : own_z;
#else
    o.z = e.x > 0.0 ? clamp(e.x + (i.pos.z - e.y) * 0.05, 0.0, 1.0)
        : d.x == 1 ? clamp(i.cw / 4096.0, 0.0, 1.0) : i.pos.z;
#endif
    o.depth = o.z;
#endif
    return o;
}
