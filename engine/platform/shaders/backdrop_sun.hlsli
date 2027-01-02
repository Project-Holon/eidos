// engine/platform/shaders/backdrop_sun.hlsli -- the shadows of the sun or the moon
// on a battle's map (plat_gl3d.c's k_fsb): each pixel finds its place in the
// narrowest of the light's three boxes that holds it (SunFrame.box), then goes
// by the same rules as the field's polygons (sun_look.hlsli).

float3 sun_box(float4 p)
{
    return float3(dot(u_box[s_box * 3], p), dot(u_box[s_box * 3 + 1], p), dot(u_box[s_box * 3 + 2], p));
}

// sort: 1 grass, 2 a picture with holes, 3 loose grass
void sun_place(float3 wpos, float3 px, float3 py, float3 eye, int sort)
{
    float3 n = cross(px, py);
    float nl = length(n), take = 1.0;
    n = nl > 0.0 ? n / nl : float3(0.0, 1.0, 0.0);
    if (dot(n, eye - wpos) < 0.0) n = -n;
    bool grass = sort == 1 || sort == 3, level = !grass && n.y > 0.9;
    if (!level && !grass) take = sort == 2 ? 0.0 : clamp((dot(n, u_way.xyz) - 0.10) / 0.15, 0.0, 1.0);
    for (s_box = 0; s_box < 2; s_box++) {
        float3 c = sun_box(float4(wpos, 1.0));
        if (min(min(c.x, 1.0 - c.x), min(c.y, 1.0 - c.y)) > 0.05) break;
    }
    // (grass casts from a unit higher: sun_map.hlsl; the blades of a loose tuft do not shade each other)
    float3 off = u_way.xyz * u_way.w * (sort == 1 ? 2.0 : sort == 3 ? 14.0 : 1.0);
    if (!level && !grass) off += n * 1.5 * u_way.w;
    if (s_box == 2) off *= 3.0;     // (its texels are that much wider)
    v_sun = float4(sun_box(float4(wpos + off, 1.0)), take + (level ? 2.0 : 0.0));
    v_sun.z = min(v_sun.z, 0.9999);
    s_unit = u_units[s_box];
    s_mapx = u_mapxs[s_box].xyz;
    s_mapz = u_mapzs[s_box].xyz;
    v_map = float2(dot(u_tomap[0].xyz, float3(wpos.xz, 1.0)), dot(u_tomap[1].xyz, float3(wpos.xz, 1.0)));
}

// A Pokemon's: its picture laid on the ground (plat_sun.c LAID_HIGH, which is half the 24 units here).  A sharp one has
// the picture's own pixels, a soft one an even edge, with half the grain of the map's shadows so that its outline stays.
float sun_laid()
{
    float3 at = v_sun.xyz;
    float slope = 0.0, dark = 0.0, wide = u_edge.w > 0.0 ? min(u_edge.x + 0.3, 1.2) : 0.0;
    if (sun_mark(2)) {
        slope = sun_slope();
        if (u_edge.w > 0.0) {
            float g = u_edge.w * 0.5;
            float2 d = (floor(v_map / g) + 0.5) * g - v_map;
            at += s_mapx * d.x + s_mapz * d.y;
        }
    }
    int r = wide > 0.0 ? 2 : 0;
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            float h = sun_over(at, float2(float(x), float(y)) * wide / 2.0, slope) * u_way.y;
            if (h > 0.0 && h < 24.0) dark += 1.0;
        }
    }
    return dark / float((2 * r + 1) * (2 * r + 1));
}

// the thrown ball's: the texel of its picture on the way to the light, and for a soft one those around it
float sun_ball()
{
    float off = (v_sun.z - u_ballhow.x) / s_unit.z;
    if (u_ballhow.y <= 0.0 || off <= 0.0) return 0.0;
    float2 p = floor(float2(dot(u_ballst[0].xyz, float3(v_sun.xy, 1.0)), dot(u_ballst[1].xyz, float3(v_sun.xy, 1.0)))) + 0.5;
    float wide = u_ballhow.z > 0.0 ? min(u_ballhow.z + u_edge.y * off, 1.0) * u_ballhow.w : 0.0;
    if (any(p < u_ballends.xy - wide) || any(p > u_ballends.zw + wide)) return 0.0;
    int r = wide > 0.0 ? 3 : 0;
    float dark = 0.0, sum = 0.0;
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            float2 d = float2(float(x), float(y)), q = floor(p + d * wide / 3.0);
            float w = 1.0 - length(d) / 4.5;
            sum += w;
            if (all(q >= u_ballends.xy) && all(q < u_ballends.zw) && ball.Load(int3(int2(q), 0)).a >= 0.5) dark += w;
        }
    }
    return dark / sum * u_ballhow.y;
}
