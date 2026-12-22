/*
 * engine/ui/party/eviv.c -- the summary's EV and IV pages.
 */

#include "party.h"

/* EV list and IV hexagon pages for the Summary screen. */
int g_party_eviv_page = 0;     /* 0 = standard, 1 = EV, 2 = IV */

/* Scanline fill for a 6-vertex polygon using ui_fill (theme-aware & clipped). */
static void draw_filled_poly6(EidosUiCtx *c, const int px[6], const int py[6], u32 rgb, int alpha)
{
    int min_y = py[0], max_y = py[0], i, sy;

    for (i = 1; i < 6; i++) {
        if (py[i] < min_y) min_y = py[i];
        if (py[i] > max_y) max_y = py[i];
    }
    for (sy = min_y; sy <= max_y; sy++) {
        int xs[6], nx = 0, j;

        for (i = 0; i < 6; i++) {
            int k = (i + 1) % 6;
            int y0 = py[i], y1 = py[k];
            int x0 = px[i], x1 = px[k];

            if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy)) {
                int x = x0 + (sy - y0) * (x1 - x0) / (y1 - y0);

                if (nx < 6) {
                    xs[nx++] = x;
                }
            }
        }
        /* insertion sort intersections */
        for (i = 1; i < nx; i++) {
            int key = xs[i];

            j = i - 1;
            while (j >= 0 && xs[j] > key) {
                xs[j + 1] = xs[j];
                j--;
            }
            xs[j + 1] = key;
        }
        for (i = 0; i + 1 < nx; i += 2) {
            int w = xs[i + 1] - xs[i] + 1;

            if (w > 0) {
                ui_fill(c, xs[i], sy, w, 1, rgb, alpha);
            }
        }
    }
}

/* EV list page (0..252 bars, 0..510 total). */
void party_draw_ev_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h)
{
    static const u32 k_ev_id[6] = {
        P_EV_HP, P_EV_ATK, P_EV_DEF, P_EV_SPA, P_EV_SPD, P_EV_SPE
    };
    static const int k_msg_id[6] = { -1, 111, 112, 113, 114, 115 };
    u32 ev[6], total = 0;
    char hdr[48], val[32], delta[6][12];
    int i, yy, avail_h, row_h, bar_x, bar_w, label_w = 0, val_w, sign[6], under;

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
    ui_text(c, x + 8, y + 5, "EV", UI_SKY, UI_EDGE, UI_FONT_LARGE, 1);
    draw_nature_name(c, s->mon, x + w - 8, y + 7);
    ui_line(c, x + 6, y + 19, x + w - 7, y + 19, UI_EDGE, 255);

    avail_h = h - 22 - 26;
    row_h = avail_h / 6;
    if (row_h < 13) row_h = 13;
    if (row_h > 34) row_h = 34;
    /* what the nature adds to or takes from a stat stands at that stat's name: under it where a row has the
     * height for two lines, else after it */
    under = row_h >= 24;

    for (i = 0; i < 6; i++) {
        char lab[32];
        int lw;

        sign[i] = party_nature_delta_text(s->mon, i, delta[i], (int)sizeof delta[i]);
        ev[i] = pv(s->mon, k_ev_id[i]);
        if (ev[i] > 255u) ev[i] = 255u;
        total += ev[i];
        if (k_msg_id[i] < 0) {
            snprintf(lab, sizeof lab, "%s", ui_tr("HP"));
        } else {
            (void)msg_text(BANK_SUMMARY, (u32)k_msg_id[i], lab, (int)sizeof lab, 0);
        }
        lw = ui_text_w(lab, UI_FONT_SMALL) + 6;
        if (sign[i] != 0 && !under) {
            lw += ui_text_w(delta[i], UI_FONT_SMALL) + 4;
        }
        if (lw > label_w) label_w = lw;
    }
    if (label_w > w * 40 / 100) label_w = w * 40 / 100;

    val_w = ui_text_w("252", UI_FONT_SMALL) + 4;
    bar_x = x + 8 + label_w + 4;
    bar_w = w - (bar_x - x) - val_w - 10;
    if (bar_w < 24) bar_w = 24;

    yy = y + 22 + (avail_h - row_h * 6) / 2;

    for (i = 0; i < 6; i++) {
        char lab[32];
        u32 bcol = ev[i] >= 252u ? UI_CYAN : UI_SKY;
        u32 vcol = ev[i] >= 252u ? UI_CYAN : (ev[i] > 0u ? UI_WHITE : UI_GREY);
        int bar_h = h >= 180 ? 8 : 6;
        int fill_w = (int)((ev[i] > 252u ? 252u : ev[i]) * (u32)(bar_w - 2) / 252u);
        int by = yy + (row_h - bar_h) / 2;
        int ty = yy + ui_text_y(row_h, UI_FONT_SMALL);

        if (k_msg_id[i] < 0) {
            snprintf(lab, sizeof lab, "%s", ui_tr("HP"));
        } else {
            (void)msg_text(BANK_SUMMARY, (u32)k_msg_id[i], lab, (int)sizeof lab, 0);
        }
        if (sign[i] != 0 && under) {
            ui_text(c, x + 8, ty - 5, lab, nature_stat_color(sign[i], UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
            ui_text(c, x + 8, ty + 5, delta[i], nature_stat_color(sign[i], UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
        } else {
            ui_text(c, x + 8, ty, lab, nature_stat_color(sign[i], UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
            if (sign[i] != 0) {
                ui_text(c, x + 8 + ui_text_w(lab, UI_FONT_SMALL) + 4, ty, delta[i],
                        nature_stat_color(sign[i], UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
            }
        }

        ui_fill(c, bar_x, by, bar_w, bar_h, UI_BODY, 255);
        ui_line(c, bar_x, by, bar_x + bar_w - 1, by, UI_EDGE, 255);
        ui_line(c, bar_x, by + bar_h - 1, bar_x + bar_w - 1, by + bar_h - 1, UI_EDGE, 255);
        ui_line(c, bar_x, by, bar_x, by + bar_h - 1, UI_EDGE, 255);
        ui_line(c, bar_x + bar_w - 1, by, bar_x + bar_w - 1, by + bar_h - 1, UI_EDGE, 255);
        if (fill_w > 0) {
            ui_fill(c, bar_x + 1, by + 1, fill_w, bar_h - 2, bcol, 255);
        }

        snprintf(val, sizeof val, "%u", (unsigned)ev[i]);
        ui_text(c, x + w - 8 - ui_text_w(val, UI_FONT_SMALL), ty, val, vcol, UI_EDGE, UI_FONT_SMALL, 1);
        yy += row_h;
    }

    /* Footer: total EV / 510 + remaining */
    {
        int fy = y + h - 22;
        u32 clamped = total > 510u ? 510u : total;
        u32 rem = 510u - clamped;
        int tw_bar = w - 16;
        int fw = (int)(clamped * (u32)(tw_bar - 2) / 510u);

        ui_line(c, x + 6, fy, x + w - 7, fy, UI_EDGE, 255);
        snprintf(hdr, sizeof hdr, "TOT %u/510", (unsigned)total);
        snprintf(val, sizeof val, "%s %u", ui_tr("Left"), (unsigned)rem);
        ui_text(c, x + 8, fy + 3, hdr, clamped >= 510u ? UI_CYAN : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
        ui_text(c, x + w - 8 - ui_text_w(val, UI_FONT_SMALL), fy + 3, val, UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
        ui_fill(c, x + 8, fy + 14, tw_bar, 5, UI_BODY, 255);
        if (fw > 0) {
            ui_fill(c, x + 9, fy + 15, fw, 3, clamped >= 510u ? UI_CYAN : UI_SKY, 255);
        }
    }
}

/* IV hexagon radar chart with exterior labels and values.  `beside`: it stands beside the EV list on one page
 * (a wide screen): the nature is in the EV list's header alone and the foot has the EV list's own lines. */
void party_draw_iv_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h, int beside)
{
    static const u32 k_iv_id[6] = {
        P_IV_HP, P_IV_ATK, P_IV_DEF, P_IV_SPE, P_IV_SPD, P_IV_SPA
    };
    static const char *const k_short[6] = { "HP", "ATK", "DEF", "SPE", "SPD", "SPA" };
    static const float k_dx[6] = {  0.0f,  0.8660254f,  0.8660254f,  0.0f, -0.8660254f, -0.8660254f };
    static const float k_dy[6] = { -1.0f, -0.5f,        0.5f,       1.0f,  0.5f,       -0.5f       };
    u32 iv[6], total = 0;
    int ox[6], oy[6], mx[6], my[6], vx[6], vy[6];
    int i, cx0, cy0, plot_top, plot_bot, plot_h, rad, side_m;
    char foot[48];

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
    ui_text(c, x + 8, y + 5, "IV", UI_SKY, UI_EDGE, UI_FONT_LARGE, 1);
    if (!beside) {
        draw_nature_name(c, s->mon, x + w - 8, y + 7);
    }
    ui_line(c, x + 6, y + 19, x + w - 7, y + 19, UI_EDGE, 255);

    for (i = 0; i < 6; i++) {
        iv[i] = pv(s->mon, k_iv_id[i]);
        if (iv[i] > 31u) iv[i] = 31u;
        total += iv[i];
    }

    {
        int kosmos = is_kosmos_theme();

        plot_top = y + 21;
        plot_bot = kosmos ? (y + h - 4) : beside ? (y + h - 22) : (y + h - 18);
        plot_h = plot_bot - plot_top;
        cx0 = kosmos ? (x + w / 2 + 22) : (x + w / 2);
        cy0 = plot_top + plot_h / 2;

        side_m = ui_text_w("SPA 31", UI_FONT_SMALL) + 10;
        rad = (plot_h - (kosmos ? 30 : 38)) / 2;
        {
            int avail_r = kosmos ? (x + w - 4 - cx0 - side_m) : (w / 2 - side_m);
            int rad_w = (int)((float)avail_r / 0.8660254f);

            if (rad_w < rad) rad = rad_w;
        }
        if (rad < 16) rad = 16;

        for (i = 0; i < 6; i++) {
            float vr = ((float)iv[i] / 31.0f) * (float)rad;

            if (vr < 2.0f) vr = 2.0f;
            ox[i] = cx0 + (int)(k_dx[i] * (float)rad + (k_dx[i] >= 0 ? 0.5f : -0.5f));
            oy[i] = cy0 + (int)(k_dy[i] * (float)rad + (k_dy[i] >= 0 ? 0.5f : -0.5f));
            mx[i] = cx0 + (int)(k_dx[i] * (float)rad * 0.5f + (k_dx[i] >= 0 ? 0.5f : -0.5f));
            my[i] = cy0 + (int)(k_dy[i] * (float)rad * 0.5f + (k_dy[i] >= 0 ? 0.5f : -0.5f));
            vx[i] = cx0 + (int)(k_dx[i] * vr + (k_dx[i] >= 0 ? 0.5f : -0.5f));
            vy[i] = cy0 + (int)(k_dy[i] * vr + (k_dy[i] >= 0 ? 0.5f : -0.5f));
        }

        for (i = 0; i < 6; i++) {
            int next = (i + 1) % 6;

            ui_line(c, cx0, cy0, ox[i], oy[i], UI_EDGE, 255);
            ui_line(c, mx[i], my[i], mx[next], my[next], UI_EDGE, 180);
            ui_line(c, ox[i], oy[i], ox[next], oy[next], UI_EDGE2, 255);
        }

        draw_filled_poly6(c, vx, vy, UI_SKY, 100);
        for (i = 0; i < 6; i++) {
            int next = (i + 1) % 6;

            ui_line(c, vx[i], vy[i], vx[next], vy[next], UI_CYAN, 255);
        }
        for (i = 0; i < 6; i++) {
            u32 dcol = iv[i] == 31u ? UI_MON : UI_CYAN;

            ui_ellipse(c, vx[i] - 1, vy[i] - 1, 3, 3, dcol, dcol, 255);
        }

        for (i = 0; i < 6; i++) {
            u32 ncol = iv[i] == 31u ? UI_CYAN : (iv[i] == 0u ? UI_GREY : UI_WHITE);
            char num[8];
            int lw, nw, gap = 3, tot_w, lx, ly;

            snprintf(num, sizeof num, "%u", (unsigned)iv[i]);
            lw = ui_text_w(k_short[i], UI_FONT_SMALL);
            nw = ui_text_w(num, UI_FONT_SMALL);
            tot_w = lw + gap + nw;

            if (i == 0) {
                lx = ox[0] - tot_w / 2;
                ly = oy[0] - 12;
            } else if (i == 3) {
                lx = ox[3] - tot_w / 2;
                ly = oy[3] + 4;
            } else if (i == 1 || i == 2) {
                lx = ox[i] + 6;
                ly = oy[i] - 4;
            } else {
                lx = ox[i] - 6 - tot_w;
                ly = oy[i] - 4;
            }
            if (lx < x + 4) lx = x + 4;
            if (lx + tot_w > x + w - 4) lx = x + w - 4 - tot_w;
            {
                /* the stat's name in the nature's colour (the chart's order: HP, Atk, Def, Spe, SpD, SpA) */
                static const int k_slot[6] = { 0, 1, 2, 5, 4, 3 };
                int sg = party_nature_stat_sign(pv(s->mon, P_NATURE), k_slot[i]);

                ui_text(c, lx, ly, k_short[i], nature_stat_color(sg, UI_LIGHT), UI_EDGE, UI_FONT_SMALL, 1);
            }
            ui_text(c, lx + lw + gap, ly, num, ncol, UI_EDGE, UI_FONT_SMALL, 1);
        }

        if (kosmos) {
            /* Side total box on the left so the hexagon uses the full vertical height */
            int bx = x + 8, bw_side = 52, bh_side = 28, by = cy0 - bh_side / 2;

            ui_panel(c, bx, by, bw_side, bh_side, UI_CUT_TL | UI_CUT_BR, 4, UI_BODY, UI_EDGE, 255);
            ui_text(c, bx + (bw_side - ui_text_w("TOT IV", UI_FONT_SMALL)) / 2, by + 4,
                    "TOT IV", UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
            snprintf(foot, sizeof foot, "%u/186", (unsigned)total);
            ui_text(c, bx + (bw_side - ui_text_w(foot, UI_FONT_SMALL)) / 2, by + 16,
                    foot, total >= 186u ? UI_CYAN : UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
        } else if (beside) {
            /* the EV list's foot: the total on the left, its bar under it */
            int tw_bar = w - 16;
            int fw = (int)(total * (u32)(tw_bar - 2) / 186u);

            ui_line(c, x + 6, plot_bot, x + w - 7, plot_bot, UI_EDGE, 255);
            snprintf(foot, sizeof foot, "TOT %u/186", (unsigned)total);
            ui_text(c, x + 8, plot_bot + 3, foot, total >= 186u ? UI_CYAN : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
            ui_fill(c, x + 8, plot_bot + 14, tw_bar, 5, UI_BODY, 255);
            if (fw > 0) {
                ui_fill(c, x + 9, plot_bot + 15, fw, 3, total >= 186u ? UI_CYAN : UI_SKY, 255);
            }
        } else {
            ui_line(c, x + 6, plot_bot, x + w - 7, plot_bot, UI_EDGE, 255);
            snprintf(foot, sizeof foot, "TOT IV  %u / 186", (unsigned)total);
            ui_text(c, x + (w - ui_text_w(foot, UI_FONT_SMALL)) / 2, plot_bot + 4,
                    foot, total >= 186u ? UI_CYAN : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
        }
    }
}
