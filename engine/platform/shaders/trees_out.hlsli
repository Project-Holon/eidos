// engine/platform/shaders/trees_out.hlsli -- the trees a battle leaves out
// (G3dBackdrop.clear): not drawn, and with no shadow.  The file before it gives
// `clr`, the places the camera passed this shot.

// 1: the pixel at wpos is of such a tree (tag), with the texture's place st; n entries.
bool tree_out(float3 wpos, float2 st, float tag, int n)
{
    // a tree the camera's clearance reaches goes whole: an entry with a negative radius names the tree's tag
    // (its y) at its place within its width; the triangles that carry that tag are not drawn.  Its level faces
    // (the flat leaf layers) go whole whatever the width (a wide tree loses only a stretch of its upright cards:
    // the layers cut at that stretch's edge were left floating as bands)
    float3 px = ddx(wpos), py = ddy(wpos);
    float3 tn = cross(px, py);
    bool level = abs(tn.y) > 0.7 * length(tn);
    // an upright card is cut by whole pictures: what is tested is the whole span of the fragment's own repeat
    // of the picture along the card (its middle cp, half its length sh along sd), so each painted tree goes or
    // stays whole (a forest's wall has a tree a repeat)
    float2 sx = ddx(st), sy = ddy(st);
    float det = sx.x * sy.y - sy.x * sx.y;
    float3 cp = wpos;
    float2 sd = float2(0.0, 0.0);
    float sh = 0.0;
    if (!level && abs(det) > 1e-12) {
        float3 dpdu = (px * sy.y - py * sx.y) / det;
        if (length(dpdu) < 200.0) {
            cp = wpos + dpdu * (floor(st.x) + 0.5 - st.x);
            sh = 0.5 * length(dpdu.xz);
            if (sh > 1e-6) sd = dpdu.xz / (2.0 * sh);
        }
    }
    // (the canopy, tag 255: a wide level sheet of leaves over a forest; it goes round each tree that is out,
    // a little wider than the tree)
    for (int c = 0; c < n; c++) {
        if (tag > 254.5 && clr[c].w < 0.0 && length(wpos.xz - clr[c].xz) < -clr[c].w + 1.5) return true;
    }
    for (int t = 0; t < n; t++) {
        if (clr[t].w < 0.0 && abs(tag - clr[t].y) < 0.5) {
            float2 rel = cp.xz - clr[t].xz;
            float al = dot(rel, sd);
            float d = length(float2(max(abs(al) - sh, 0.0), length(rel - al * sd)));
            if (d < (level ? 40.0 : -clr[t].w)) return true;
        }
    }
    return false;
}
