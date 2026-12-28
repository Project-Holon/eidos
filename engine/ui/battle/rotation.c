/*
 * engine/ui/battle/rotation.c -- rotation battles: the ring and its plates.
 */

#include "battle.h"

int g_bt_rot;                   /* this frame: a rotation battle */
int g_bt_rot_role[3];           /* each own plate: 0 the front, 1 Rotate right's (vp 4), 2 Rotate left's (vp 6) */
static int g_rot_side_vp[2];        /* UI_ROT_ICONS: Rotate left's and Rotate right's Pokemon (vp), 0 none */
EidosUiRect g_bt_rot_btn[2];    /* the rotate buttons (0 left, 1 right) where this screen has them, h 0 none */
static EidosUiRect g_rot_ring[2];   /* UI_ROT_STACK: the arrows at the side plates' inner ends */
int g_bt_rot_hot[2];            /* lit: under the pointer or the cursor, or its Pokemon's moves show */
const u8 *g_bt_rot_scr;         /* the game's lower screen on its rotation move screen, else NULL */

/* The role's button: Rotate left (0) brings role 2, Rotate right (1) role 1. */
static int rot_btn_of_role(int role)
{
    return role == 2 ? 0 : 1;
}

/*
 * The game's round rotate arrow of its rotation move screen's button k (0
 * left, 1 right; its light ring at x 26-53 and 106-133, y 161-189 of the
 * lower screen) with the dark line around it, from the screen as the game
 * draws it, s pixels across at (x, y), at alpha a.
 */
void bt_rot_ring(EidosUiCtx *c, const u8 *scr, int k, int x, int y, int s, int a)
{
    enum { N = 30 };
    static const int sx0[2] = { 25, 105 };
    /* the arrow as the button shows it at rest (pressed, the game lights the
     * whole button): kept from the last frame that showed it so */
    static u8 kept_m[2][N][N], kept_rgb[2][N][N][3];
    static int kept[2];
    u8 m[N][N];
    int i, j, tx, ty, ring = 0;

    if (s <= 0) {
        return;
    }
    if (scr == NULL) {
        goto draw;
    }
    for (j = 0; j < N; j++) {
        for (i = 0; i < N; i++) {
            const u8 *p = scr + ((size_t)(160 + j) * 256u + (size_t)(sx0[k] + i)) * 4u;
            int r = p[0], g = p[1], bl = p[2];
            int grey = r > 140 && abs(r - g) < 20 && abs(g - bl) < 25, white = r > 230 && g > 230 && bl > 230;
            int near = (2 * i - 29) * (2 * i - 29) + (2 * j - 30) * (2 * j - 30) <= 32 * 32;

            m[j][i] = (grey || white) && near ? 1 : 0;
        }
    }
    for (j = 0; j < N; j++) {
        for (i = 0; i < N; i++) {
            const u8 *p = scr + ((size_t)(160 + j) * 256u + (size_t)(sx0[k] + i)) * 4u;
            int dy, dx, by = 0;

            if (m[j][i] != 0 || p[0] + p[1] + p[2] > 240) {
                continue;
            }
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    int yy = j + dy, xx = i + dx;

                    by |= yy >= 0 && yy < N && xx >= 0 && xx < N && m[yy][xx] == 1;
                }
            }
            m[j][i] = by ? 2 : 0;
        }
    }
    for (j = 0; j < N; j++) {
        for (i = 0; i < N; i++) {
            ring += m[j][i] == 1;
        }
    }
    if (ring >= 250 && ring <= 420) {
        /* the ring alone (about 325 pixels; lit, the button is a white disc) */
        for (j = 0; j < N; j++) {
            for (i = 0; i < N; i++) {
                const u8 *p = scr + ((size_t)(160 + j) * 256u + (size_t)(sx0[k] + i)) * 4u;

                kept_m[k][j][i] = m[j][i];
                kept_rgb[k][j][i][0] = p[0];
                kept_rgb[k][j][i][1] = p[1];
                kept_rgb[k][j][i][2] = p[2];
            }
        }
        kept[k] = 1;
    }
draw:
    if (!kept[k]) {
        return;
    }
    for (ty = 0; ty < s; ty++) {
        for (tx = 0; tx < s; tx++) {
            int i0 = tx * N / s, i1 = (tx + 1) * N / s, j0 = ty * N / s, j1 = (ty + 1) * N / s;
            int n = 0, cov = 0, rs = 0, gs = 0, bs = 0;

            i1 = i1 > i0 ? i1 : i0 + 1;
            j1 = j1 > j0 ? j1 : j0 + 1;
            for (j = j0; j < j1; j++) {
                for (i = i0; i < i1; i++) {
                    const u8 *p = kept_rgb[k][j][i];

                    n++;
                    if (kept_m[k][j][i] != 0) {
                        cov++;
                        rs += p[0];
                        gs += p[1];
                        bs += p[2];
                    }
                }
            }
            if (cov > 0) {
                ui_pixel(c, x + tx, y + ty, UI_RAW(((u32)(rs / cov) << 16) | ((u32)(gs / cov) << 8) | (u32)(bs / cov)),
                         a * cov / n);
            }
        }
    }
}

/* The order the player's Pokemon stand in while a rotate button's choice
 * shows (sdk/ui_text.c, the sprites turned to it: 0 the battle's, 1 Rotate
 * right's in front, 2 Rotate left's), until the turn makes it the battle's. */
extern int bw_rotation_preview_shown(void) __attribute__((weak));

/* The part of the Pokemon at view position vp in the order shown: 0 the front one, 1 the one Rotate right brings, 2
 * Rotate left's. */
int bt_rot_turn_of(int vp)
{
    const int shown = bw_rotation_preview_shown != NULL ? bw_rotation_preview_shown() : 0;

    return (vp / 2 - 1 + (shown == 1 ? 2 : shown == 2 ? 1 : 0)) % 3;
}

/* bt_shell_layout's part: the plates' order and which are small (UI_ROT_ICONS:
 * the side Pokemon leave the stack), in the order the Pokemon stand in. */
int bt_rot_order(const Bt *b, Shell *s, int n)
{
    /* the places by role (front, Rotate right's, Rotate left's) in each order shown: a turn to the right brings
     * Rotate right's to the front, the front one to Rotate left's place */
    static const int k_roles[3][3] = { { 2, 4, 6 }, { 4, 6, 2 }, { 6, 2, 4 } };
    int out[3], m = 0, i, j, shown, want[3];
    const int *role;

    g_bt_rot = b->rule == 3;
    g_rot_side_vp[0] = g_rot_side_vp[1] = 0;
    g_bt_rot_hot[0] = g_bt_rot_hot[1] = 0;
    g_bt_rot_scr = NULL;
    if (!g_bt_rot) {
        return n;
    }
    shown = bw_rotation_preview_shown != NULL ? bw_rotation_preview_shown() : 0;
    role = k_roles[shown >= 0 && shown <= 2 ? shown : 0];
    /* top to bottom: the DS's stack (Rotate right's, the front, Rotate left's), else the front first */
    want[0] = rot_style() == UI_ROT_STACK ? role[1] : role[0];
    want[1] = rot_style() == UI_ROT_STACK ? role[0] : role[1];
    want[2] = role[2];
    for (j = 0; j < 3; j++) {
        for (i = 0; i < n; i++) {
            int r = want[j] == role[0] ? 0 : want[j] == role[1] ? 1 : 2;

            if (s->own_vp[i] != want[j]) {
                continue;
            }
            if (rot_style() == UI_ROT_ICONS && r != 0) {
                g_rot_side_vp[r == 2 ? 0 : 1] = want[j];
            } else if (m < 3) {
                g_bt_rot_role[m] = r;
                out[m++] = want[j];
            }
        }
    }
    memcpy(s->own_vp, out, (size_t)m * sizeof(int));
    return m;
}

/* A rotation's plate on its way to the place the new order gives it (#75): each Pokemon's plate (by its view
 * position, 2, 4 or 6) moves a third of the way there each frame, its size with it, instead of jumping.  The
 * stack turns like the Pokemon do: the plate whose new place is across the stack (`top` to `bottom`, the
 * others moving one place the other way) comes in from beyond the stack's far edge, not through the others
 * (the plates are drawn clipped to the stack meanwhile, g_bt_rot_moving).  A plate not drawn for a few frames
 * (another screen, another battle) starts where it is put. */
int g_bt_rot_moving;                /* a plate is still on its way */
EidosUiRect g_bt_rot_stack;         /* the stack's box, for the clip */

static void plate_ease(int vp, EidosUiRect *r, int top, int bottom, int gap)
{
    static struct {
        float x, y, w, h;
        int ty;
        u32 frame;
        int have;
    } st[3];
    const u32 now = bw_input_frame_number();
    int k = vp / 2 - 1;
    float *v, want[4];
    int j;

    if (k < 0 || k > 2) {
        return;
    }
    want[0] = (float)r->x;
    want[1] = (float)r->y;
    want[2] = (float)r->w;
    want[3] = (float)r->h;
    v = &st[k].x;
    if (!st[k].have || now - st[k].frame > 2u) {
        for (j = 0; j < 4; j++) {
            v[j] = want[j];
        }
        st[k].have = 1;
        st[k].ty = r->y;
    } else if (now != st[k].frame) {
        if (r->y != st[k].ty) {
            /* a new place: across the stack, it goes round */
            if (2 * (v[1] - want[1]) > (float)(bottom - top)) {
                v[1] = (float)(top - r->h - gap);           /* up across: in from above */
            } else if (2 * (want[1] - v[1]) > (float)(bottom - top)) {
                v[1] = (float)(bottom + gap);               /* down across: in from below */
            }
            st[k].ty = r->y;
        }
        for (j = 0; j < 4; j++) {
            float d = want[j] - v[j];

            v[j] = d > -0.5f && d < 0.5f ? want[j] : v[j] + d / 3.0f;
        }
    }
    st[k].frame = now;
    for (j = 0; j < 4; j++) {
        if (v[j] != want[j]) {
            g_bt_rot_moving = 1;
        }
    }
    r->x = (int)(v[0] + (v[0] < 0.0f ? -0.5f : 0.5f));
    r->y = (int)(v[1] + (v[1] < 0.0f ? -0.5f : 0.5f));
    r->w = (int)(v[2] + 0.5f);
    r->h = (int)(v[3] + 0.5f);
}

/* bt_battle_place's part: the plates restacked from the same foot (the small
 * ones narrower, set back to the edge they grow from), the balls with the
 * front plate, and the rotate buttons' places. */
void bt_rot_place(UiBattleLayout *l, const Shell *s, int what, int themed)
{
    int n = l->n_own, i, fi = -1, k;

    g_bt_rot_btn[0].h = g_bt_rot_btn[1].h = 0;
    g_rot_ring[0].h = g_rot_ring[1].h = 0;
    if (!g_bt_rot) {
        return;
    }
    if (n > 0) {
        int full_h = l->own[0].h, small_h = themed ? l->foe_step - 2 : 24, gap = themed ? 2 : PLATE_GAP;
        int bottom = themed ? l->own[n - 1].y + l->own[n - 1].h : l->h - l->bar - 6;
        int fx = l->own[0].x, fw = l->own[0].w, right = fx + fw / 2 > l->w / 2;
        int bx_off = l->own_balls_x - l->own[n - 1].x, by_off = l->own_balls_y - l->own[n - 1].y, y = bottom;

        for (i = n - 1; i >= 0; i--) {
            int small = g_bt_rot_role[i] != 0, h = small ? small_h : full_h, w = small ? fw * 3 / 4 : fw;

            y -= h;
            l->own[i].x = right ? fx + fw - w : fx;
            l->own[i].y = y;
            l->own[i].w = w;
            l->own[i].h = h;
            y -= gap;
        }
        g_bt_rot_moving = 0;
        g_bt_rot_stack.x = fx;
        g_bt_rot_stack.y = y + gap;
        g_bt_rot_stack.w = fw;
        g_bt_rot_stack.h = bottom - (y + gap);
        for (i = n - 1; i >= 0; i--) {
            int small = g_bt_rot_role[i] != 0;

            plate_ease(s->own_vp[i], &l->own[i], y + gap, bottom, gap);
            if (!small) {
                fi = i;
            }
            if (small && rot_style() == UI_ROT_STACK) {
                EidosUiRect *rr = &g_rot_ring[rot_btn_of_role(g_bt_rot_role[i])], *bb = &g_bt_rot_btn[rot_btn_of_role(g_bt_rot_role[i])];
                const EidosUiRect *pr = &l->own[i];

                rr->x = right ? pr->x - ROT_RING - 4 : pr->x + pr->w + 4;
                rr->y = pr->y + (pr->h - ROT_RING) / 2;
                rr->w = rr->h = ROT_RING;
                bb->x = right ? rr->x : pr->x;
                bb->y = pr->y;
                bb->w = pr->w + ROT_RING + 4;
                bb->h = pr->h;
            }
        }
        if (fi >= 0) {
            l->own_balls_x = l->own[fi].x + bx_off;
            l->own_balls_y = l->own[fi].y + by_off;
        }
    }
    if (rot_style() == UI_ROT_TABS && what == UI_BATTLE_MOVES) {
        int gx0 = l->move[0].x, gx1 = l->move[0].x + l->move[0].w, gy0 = l->move[0].y, gy1 = gy0 + l->move[0].h;
        int tw = themed ? 34 : 24, t, ww;

        for (i = 1; i < 4; i++) {
            gx0 = l->move[i].x < gx0 ? l->move[i].x : gx0;
            gx1 = l->move[i].x + l->move[i].w > gx1 ? l->move[i].x + l->move[i].w : gx1;
            gy0 = l->move[i].y < gy0 ? l->move[i].y : gy0;
            gy1 = l->move[i].y + l->move[i].h > gy1 ? l->move[i].y + l->move[i].h : gy1;
        }
        t = tw + 4;
        ww = gx1 - gx0;
        if (!themed) {
            /* Kosmos's sheet is as narrow as its plates: it grows to the left
             * by the two tabs, the moves keep their width */
            for (i = 0; i < 4; i++) {
                l->move[i].x -= t;
            }
            gx0 -= 2 * t;
        } else {
            for (i = 0; i < 4; i++) {
                l->move[i].x = gx0 + t + (l->move[i].x - gx0) * (ww - 2 * t) / ww;
                l->move[i].w = l->move[i].w * (ww - 2 * t) / ww;
            }
        }
        for (k = 0; k < 2; k++) {
            g_bt_rot_btn[k].x = k == 0 ? gx0 : gx1 - tw;
            g_bt_rot_btn[k].y = gy0;
            g_bt_rot_btn[k].w = tw;
            g_bt_rot_btn[k].h = gy1 - gy0;
        }
    }
    if (rot_style() == UI_ROT_ICONS) {
        /* beside the front plate, or where it stands when the front Pokemon
         * fainted (the style's place for one plate) */
        EidosUiRect front;
        const EidosUiRect *f = &front;
        int cw = themed ? 44 : 40, gap = 4, right;

        if (fi >= 0) {
            front = l->own[fi];
        } else if (themed) {
            UiBattleLayout one = *l;

            one.n_own = 1;
            ui_theme_active()->battle_layout(&one, what);
            front = one.own[0];
        } else {
            front.x = s->px;
            front.y = l->h - l->bar - 6 - PLATE_H;
            front.w = s->pw;
            front.h = PLATE_H;
        }
        right = f->x + f->w / 2 > l->w / 2;

        for (k = 0; k < 2; k++) {
            if (g_rot_side_vp[k] == 0) {
                continue;
            }
            g_bt_rot_btn[k].x = right ? f->x - (2 - k) * (cw + gap) : f->x + f->w + gap + k * (cw + gap);
            g_bt_rot_btn[k].y = f->y;
            g_bt_rot_btn[k].w = cw;
            g_bt_rot_btn[k].h = f->h;
        }
        /* Kosmos's message runs up to the plates: it ends before the icons */
        if (!themed && right && l->msg.x + l->msg.w > f->x - 2 * (cw + gap) - gap) {
            l->msg.w = f->x - 2 * (cw + gap) - gap - l->msg.x;
        }
    }
}

static void rot_hp_bar(EidosUiCtx *c, int x, int y, int w, int hp, int maxhp)
{
    u32 col = hp * 2 > maxhp ? 0x00E040u : hp * 5 > maxhp ? 0xF0C020u : 0xF04030u;
    int fw = maxhp > 0 ? (w - 2) * (hp > maxhp ? maxhp : hp) / maxhp : 0;

    ui_fill(c, x, y, w, 4, UI_RAW(0x202020u), 230);
    if (hp > 0) {
        ui_fill(c, x + 1, y + 1, fw < 1 ? 1 : fw, 2, UI_RAW(col), 255);
    }
}

/* bt_shell_draw's part, after the plates: UI_ROT_STACK's arrows (on the move
 * screen), UI_ROT_ICONS's side Pokemon. */
void bt_rot_draw(EidosUiCtx *c, const Bt *b, const UiBattleLayout *l)
{
    int i, k;

    if (!g_bt_rot) {
        return;
    }
    for (i = 0; i < l->n_own && i < 3; i++) {
        if (rot_style() == UI_ROT_STACK && g_bt_rot_role[i] != 0 && g_bt_rot_scr != NULL) {
            k = rot_btn_of_role(g_bt_rot_role[i]);
            bt_rot_ring(c, g_bt_rot_scr, k, g_rot_ring[k].x, g_rot_ring[k].y, ROT_RING, g_bt_rot_hot[k] ? 255 : 150);
        }
    }
    if (rot_style() == UI_ROT_ICONS) {
        for (k = 0; k < 2; k++) {
            const EidosUiRect *r = &g_bt_rot_btn[k];
            u8 *poke = g_rot_side_vp[k] != 0 ? bt_poke_at_view(b, g_rot_side_vp[k]) : NULL;
            const UiImage *im;
            MonView m;
            GaugeView gv;

            if (poke == NULL || r->h == 0) {
                continue;
            }
            int lift;

            bt_mon_view(poke, &m);
            if (bt_plate_read(b, g_rot_side_vp[k], &gv) > 0) {
                bt_mon_view(bt_gauge_poke(b, g_rot_side_vp[k], poke), &m);
                m.hp = gv.hp;
                m.maxhp = gv.maxhp;
                m.gender = gv.gender;       /* (the shown Pokemon's under Illusion) */
            }
            lift = rot_button_face(c, r, g_bt_rot_hot[k]);
            /* lit, its icon hops as the party list's chosen Pokemon's does */
            im = ui_mon_icon((u16)m.species, (u8)m.form, m.gender, g_bt_rot_hot[k] ? (int)((bw_input_frame_number() / 10u) & 1u) : 0);
            if (im != NULL) {
                ui_image(c, r->x + (r->w - im->w) / 2, r->y + r->h - im->h - 5 - lift, im, 1);
            }
            rot_hp_bar(c, r->x + 5, r->y + r->h - 7 - lift, r->w - 10, m.hp, m.maxhp);
        }
    }
}
