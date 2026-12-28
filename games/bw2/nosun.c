/*
 * games/bw2/nosun.c -- the light over the field (sdk/field_sun.c), which this
 * program does not have yet: the setting Shadows is left out of its settings
 * (settings_proc.c).  The field's draw (stubs/ov/patch_ov021_fieldmap_draw.c)
 * is here for the setting Frame rate, and every answer is the one the light
 * gives while Shadows is on Original.
 */

typedef unsigned char u8;
typedef unsigned int u32;

void eidos_sun_begin(void *fieldMap);
void eidos_sun_camera(void);
void eidos_sun_tag(u32 tag);
int eidos_sun_sides(void);
void eidos_sun_side(u32 nth, u32 flip, const u8 *texels, u32 fmt, int s, int t, u32 w, u32 h);

void eidos_sun_begin(void *fieldMap) { (void)fieldMap; }
void eidos_sun_camera(void) { }
void eidos_sun_tag(u32 tag) { (void)tag; }
int eidos_sun_sides(void) { return 0; }

void eidos_sun_side(u32 nth, u32 flip, const u8 *texels, u32 fmt, int s, int t, u32 w, u32 h)
{
    (void)nth; (void)flip; (void)texels; (void)fmt; (void)s; (void)t; (void)w; (void)h;
}
