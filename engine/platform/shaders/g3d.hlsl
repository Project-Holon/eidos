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

struct VSIn
{
    float4 pos : TEXCOORD0;     // clip space, z from -w to w (the DS's, GL's)
    float2 st : TEXCOORD1;      // texel coordinates times 16
    float3 rgb : TEXCOORD2;     // 0..255
};

struct VSOut
{
    float4 pos : SV_Position;
    float2 st : TEXCOORD0;
    float3 rgb : TEXCOORD1;
    float cw : TEXCOORD2;       // the clip w, perspective-correct: w at the pixel
};

VSOut vs_main(VSIn i)
{
    VSOut o;
    o.st = i.st;
    o.rgb = i.rgb;
    o.cw = i.pos.w;
    // depth 0..1 from GL's -1..1, so the depth values are GL's
    o.pos = float4(i.pos.x, i.pos.y, 0.5 * (i.pos.z + i.pos.w), i.pos.w);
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
#ifdef ESR
    int4 esr_ctl;   // x: esr_on (0 off, 1 albedo+normal, 2 shiny vanilla albedo+normal)
    float4 esr_lcal;
    float4 esr_ldyn;
    float4 esr_params; // w_match, ao_weight, dir_light_str, bloom_gain
    float4 esr_light;
    float4 esr_shadow;
    float4 esr_deep;
    float4 esr_rim;
    float4 esr_key;
#endif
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
#ifdef ESR
    // Compute derivatives before any discard (matches plat_gl3d.c; -ddy accounts for top-down Y)
    float2 esr_dsdx = ddx(i.st);
    float2 esr_dsdy = -ddy(i.st);
#endif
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
#ifdef ESR
            if (esr_ctl.x > 0 && tc.a > 0) {
                int3 xy = int3(x, y, 0);
                float3 e_alb = esr_ctl.x == 2 ? float3(tc.rgb) / 255.0 : esr_alb.Load(xy).rgb;
                float4 e_nrm = esr_nrm.Load(xy);
                int mat_id = int(uint(e_nrm.a * 255.0 + 0.5) & 7u);
                float nx0 = e_nrm.r * 2.0 - 1.0;
                float ny0 = e_nrm.g * 2.0 - 1.0;
                float nz = sqrt(max(0.0, 1.0 - nx0 * nx0 - ny0 * ny0));
                float det = esr_dsdx.x * esr_dsdy.y - esr_dsdy.x * esr_dsdx.y;
                float nx = nx0, ny = ny0;
                if (abs(det) > 1e-6) {
                    float2 bx = float2(esr_dsdy.y, -esr_dsdx.y) / det;
                    float2 by = float2(esr_dsdy.x, -esr_dsdx.x) / det;
                    float lbx = length(bx), lby = length(by);
                    if (lbx > 1e-6 && lby > 1e-6) {
                        float2 nr = nx0 * (bx / lbx) + ny0 * (by / lby);
                        nx = nr.x; ny = nr.y;
                    }
                }
                float ao = e_nrm.b;
                float wm = esr_params.x;
                float ao_w = esr_params.y;
                float dir_str = esr_params.z;
                float bl_gain = esr_params.w;
                float3 l_col = esr_light.rgb;
                float3 s_col = esr_shadow.rgb;
                float3 ds_col = esr_deep.rgb;
                float3 out_c = e_alb;
                if (mat_id == 6) {
                    out_c = e_alb * (0.74 + 0.26 * s_col);
                } else if (mat_id == 5) {
                    out_c = min(e_alb * 1.05, float3(1.0, 1.0, 1.0));
                } else if (mat_id == 4) {
                    float lid = 0.91 + 0.09 * smoothstep(-0.25, 0.45, ny);
                    out_c = e_alb * lid * (0.80 + 0.20 * l_col);
                } else {
                    const float3 LUMA = float3(0.299, 0.587, 0.114);
                    float3 l_hyb = wm * esr_lcal.xyz + (1.0 - wm) * esr_ldyn.xyz;
                    float3 e_dir = normalize(l_hyb);
                    bool is_hard = (mat_id == 2 || mat_id == 3);
                    float off = mat_id == 2 ? 0.025 : (mat_id == 3 ? 0.010 : 0.0);
                    float t_mid = 0.20 + 0.56 * clamp(e_dir.z, 0.15, 0.98) + off;
                    float t_deep = max(0.04, t_mid - 0.26);
                    float t_catch = min(0.93, t_mid + 0.20);
                    float sh = dot(float3(nx, ny, nz), l_hyb) * ((1.0 - ao_w) + ao_w * ao);
                    float luma = dot(e_alb, LUMA);
                    float dark_t = 1.0 - smoothstep(0.06, 0.38, luma);
                    float hi_w = smoothstep(0.76, 0.96, luma);
                    if (sh < t_mid) {
                        bool is_deep = (sh < t_deep);
                        float3 base_sc = is_deep ? ds_col : s_col;
                        float sc_luma = max(0.001, dot(base_sc, LUMA));
                        float warm_y = smoothstep(0.08, 0.35, e_alb.r - e_alb.b) * smoothstep(0.28, 0.65, e_alb.g);
                        float3 s_neu = sc_luma * float3(1.04, 0.96, 0.92);
                        float3 s_safe = lerp(base_sc, s_neu, warm_y * 0.60);
                        float s_min = is_deep ? (0.45 + 0.30 * dark_t) : (0.58 + 0.28 * dark_t);
                        float sl = max(dot(s_safe, LUMA), 1e-4);
                        float3 s_eff = s_safe * max(1.0, s_min / sl);
                        float sat_k = is_deep ? (mat_id == 1 ? 1.04 : (mat_id == 2 ? 1.025 : 1.00))
                                              : (mat_id == 1 ? 1.035 : (mat_id == 2 ? 1.02 : 1.00));
                        out_c = clamp(float3(luma, luma, luma) + (e_alb - float3(luma, luma, luma)) * sat_k, 0.0, 1.0) * s_eff * (1.0 - 0.06 * hi_w);
                    } else {
                        float l_luma = max(0.001, dot(l_col, LUMA));
                        float l_dark_boost = max(1.0, (0.80 + 0.16 * dark_t) / l_luma);
                        float l_scale = 1.0 + (l_dark_boost - 1.0) * dark_t * (is_hard ? 0.85 : 0.45);
                        float3 l_col_eff = lerp(l_col * l_scale, 0.65 * l_col + 0.35 * float3(l_luma, l_luma, l_luma), hi_w * 0.35);
                        out_c = e_alb * l_col_eff * (1.0 - 0.06 * hi_w);
                        if (sh >= t_catch) {
                            float catch_amt = is_hard ? (0.0285 + 0.021 * dark_t + 0.011 * hi_w) : (0.013 * hi_w);
                            out_c += catch_amt * l_col_eff;
                        }
                    }
                    if (dir_str > 0.001) {
                        float lxy = length(esr_ldyn.xy);
                        float2 ld2 = lxy > 0.08 ? esr_ldyn.xy / lxy : esr_ldyn.xy;
                        float dir_xy = max(0.0, nx * ld2.x + ny * ld2.y);
                        float graze = smoothstep(0.03, 0.24, 1.0 - max(0.0, nz));
                        float ridge_rim = graze * dir_xy * (is_hard ? 1.30 : (1.05 * sqrt(dir_xy)));
                        float rim_mask = smoothstep(0.12, 0.50, ridge_rim * smoothstep(0.38, 0.82, ao));
                        float mat_rim = is_hard ? (1.25 + 0.35 * dark_t) : 0.55;
                        out_c += esr_key.rgb * (rim_mask * dir_str * 0.78 * mat_rim) * (0.76 + 0.24 * e_alb);
                    }
                    float y_cur = dot(out_c, LUMA);
                    if (y_cur > 1e-4) {
                        float y_min = luma * (0.41 + 0.30 * dark_t);
                        float y_max = min(1.0, luma * (1.12 - 0.18 * hi_w) + (is_hard ? 0.05 : 0.02));
                        out_c *= clamp(y_cur, y_min, y_max) / y_cur;
                    }
                }
                if (bl_gain > 0.001) {
                    float4 sp = esr_spill.Load(xy);
                    out_c = clamp(out_c + sp.rgb * (bl_gain * sp.a), 0.0, 1.0);
                }
                tc.rgb = int3(clamp(out_c, 0.0, 1.0) * 255.0 + 0.5);
            }
#endif
        }
        if (a.x == 1) {
            int ta = tc.a >> 3;
            colr = (tc.rgb * ta + col3 * (31 - ta)) / 31;
        } else {
            colr = int3(mod6(tc.r, col3.r), mod6(tc.g, col3.g), mod6(tc.b, col3.b));
            a5 = mod5(tc.a >> 3, a.y);
        }
    }
    colr = min(colr + hl, int3(255, 255, 255));
    if (a.w == 1 && a5 < 31) discard;
    if (a.w == 2 && a5 >= 31) discard;
    if (a5 == 0 || a5 <= b.z) discard;
    float al = float(a5) / 31.0;
    o.color = float4(lerp(float3(colr) / 255.0, sfog.rgb, sfog.a) * al, al);
    o.id = float(b.w) / 255.0;
#ifdef OWN_DEPTH_ONLY
    o.depth = i.pos.z;      // (g3d_own.hlsl: the depth is the polygon's own, and no shader writes it)
#else
    // (a sprite at the depth of its place: its cells keep their own order, each cell's depth against the sprite's
    // first cell's carried on at a twentieth)
    o.z = e.x > 0.0 ? clamp(e.x + (i.pos.z - e.y) * 0.05, 0.0, 1.0)
        : d.x == 1 ? clamp(i.cw / 16777216.0, 0.0, 1.0) : i.pos.z;
    o.depth = o.z;
#endif
    return o;
}
