// POCKET WATCH — Native 464x464 Frosted-Glass Horology Telemetry, Watchmaker Deck & Clock Setter UI.
#include "game_int.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void draw_glass_btn(const band_t *B, float x0, float y0, float x1, float y1,
                           const char *txt, int scale, uint16_t border, uint16_t fg, bool active)
{
    if (y1 < B->y0 - 2 || y0 > B->y1 + 2) return;
    uint16_t fill = active ? r3d_rgb565(44, 34, 18) : r3d_rgb565(12, 16, 26);
    r3d_fill_rrect_aa(B, x0, y0, x1, y1, 14.0f, fill, active ? 225 : 205);
    r3d_stroke_rrect_aa(B, x0, y0, x1, y1, 14.0f, active ? 2.2f : 1.5f, border, active ? 245 : 170);
    int cy = (int)((y0 + y1) * 0.5f) - (11 * scale) / 2;
    r3d_text_center(B, (int)((x0 + x1) * 0.5f), cy, txt, scale, fg, 250, true);
}

void draw_watch_band(const band_t *B, uint16_t zbuf[BAND_H][LW])
{
    r3d_render_watch_band(B, zbuf);
}

static void draw_telemetry_overlay(const band_t *B)
{
    /* Optional tap-toggled subtle curved telemetry bar inside circular safe radius (r <= 212) */
    uint16_t c_gold   = r3d_rgb565(250, 212, 118);
    uint16_t c_white  = r3d_rgb565(242, 246, 252);
    uint16_t c_aqua   = r3d_rgb565(102, 214, 255);
    uint16_t c_glass  = r3d_rgb565(10, 14, 22);

    /* Subtle top telemetry pill (only when hud_mode == 1 or fast-forward speed active — never covers crown on clean caseback!) */
    if (W.save.hud_mode || W.speed_idx > 0) {
        if (B->y1 > 44 && B->y0 < 98) {
            r3d_fill_rrect_aa(B, 118, 48, 346, 94, 18.0f, c_glass, 198);
            r3d_stroke_rrect_aa(B, 118, 48, 346, 94, 18.0f, 1.4f, c_gold, 185);
            char top[56], bstr[24] = "";
            if (W.bat.valid && W.bat.present && W.bat.percent >= 0) {
                int bp = W.bat.percent > 100 ? 100 : W.bat.percent;
                snprintf(bstr, sizeof(bstr), " * %s%d%%", W.bat.charging ? "CHG " : "BAT ", bp);
            } else if (W.bat.valid && W.bat.usb) {
                snprintf(bstr, sizeof(bstr), " * USB");
            }
            snprintf(top, sizeof(top), "%s %s %02d  %02d:%02d:%02d",
                     astro_wday_name(W.astro.wday), astro_month_name(W.astro.month),
                     W.astro.day, W.astro.hour, W.astro.minute, W.astro.second);
            r3d_text_center(B, VIEW_CX, 57, top, 1, c_white, 248, true);
            snprintf(top, sizeof(top), "%s%s%s",
                     W.atomic_synced ? "NTP " : "",
                     W.speed_idx > 0 ? game_speed_name(W.speed_idx) : game_finish_name((watch_finish_t)W.save.finish),
                     bstr);
            r3d_text_center(B, VIEW_CX, 74, top, 1, c_gold, 232, true);
        }
    }

    /* Bottom astronomical Moon & Ocean Tide telemetry pill when hud_mode == 1 */
    if (W.save.hud_mode && B->y1 > 362 && B->y0 < 424) {
        r3d_fill_rrect_aa(B, 96, 366, 368, 420, 20.0f, c_glass, 205);
        r3d_stroke_rrect_aa(B, 96, 366, 368, 420, 20.0f, 1.4f, c_gold, 180);

        char l1[40], l2[40];
        snprintf(l1, sizeof(l1), "%s %d%% * DAY %.1f",
                 W.astro.moon_name, (int)round(W.astro.moon_illum_pct), W.astro.moon_age_days);
        int nh = W.astro.tide_next_mins / 60, nm = W.astro.tide_next_mins % 60;
        snprintf(l2, sizeof(l2), "%s %d%% * %s %dH%02dM",
                 W.astro.tide_state, (int)round(W.astro.tide_height_pct),
                 W.astro.tide_next_is_high ? "HI" : "LO", nh, nm);
        r3d_text_center(B, VIEW_CX, 376, l1, 1, c_gold, 246, true);
        r3d_text_center(B, VIEW_CX, 396, l2, 1, c_aqua, 242, true);
    }
}

static void draw_watchmaker_deck(const band_t *B)
{
    /* Dark translucent circular glass backdrop over live ticking 3D pocket watch! */
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 224.0f, r3d_rgb565(6, 9, 16), 210);
    r3d_stroke_circle_aa(B, VIEW_CX, VIEW_CY, 222.0f, 2.5f, r3d_rgb565(225, 182, 92), 205);

    uint16_t c_gold  = r3d_rgb565(250, 212, 114);
    uint16_t c_white = r3d_rgb565(242, 246, 252);
    uint16_t c_aqua  = r3d_rgb565(104, 214, 255);
    uint16_t c_coral = r3d_rgb565(255, 118, 108);

    r3d_text_center(B, VIEW_CX, 48, "WATCHMAKER DECK", 2, c_gold, 252, true);

    char sub[36];
    snprintf(sub, sizeof(sub), "%04d-%02d-%02d  %02d:%02d:%02d",
             W.astro.year, W.astro.month, W.astro.day,
             W.astro.hour, W.astro.minute, W.astro.second);
    r3d_text_center(B, VIEW_CX, 80, sub, 1, c_aqua, 238, true);

    /* Row 0 (y=102..148): Luxury Watch Edition */
    char r0[32];
    snprintf(r0, sizeof(r0), "DIAL: %s", game_finish_name((watch_finish_t)W.save.finish));
    draw_glass_btn(B, 86, 102, 378, 148, r0, 2, c_gold, c_white, true);

    /* Row 1 (y=158..204): Time Speed (left) | Dial / Caseback Flip (right) */
    char r1l[20];
    snprintf(r1l, sizeof(r1l), "SPD:%s", game_speed_name(W.speed_idx));
    draw_glass_btn(B,  62, 158, 226, 204, r1l, 1, c_aqua, c_white, W.speed_idx > 0);
    draw_glass_btn(B, 238, 158, 402, 204, W.caseback ? "VIEW: BACK" : "VIEW: DIAL", 1, c_gold, c_white, W.caseback);

    /* Row 2 (y=214..260): Set Clock, Date, Timezone & Tide Port */
    draw_glass_btn(B, 62, 214, 402, 260, "SET TIME / TZ / TIDE", 2, c_gold, c_gold, false);

    /* Row 3 (y=270..316): Dedicated AMOLED Brightness Control Bar ([-] | 5-Bar Staircase Meter + % | [+]) */
    static const int BPCT[5] = {10, 28, 50, 75, 100};
    int blvl = (int)(W.save.bright_lvl % 5);
    draw_glass_btn(B,  72, 270, 136, 316, "-", 2, c_gold, c_white, false);
    draw_glass_btn(B, 328, 270, 392, 316, "+", 2, c_gold, c_white, false);
    if (B->y1 > 268 && B->y0 < 318) {
        r3d_fill_rrect_aa(B, 144, 270, 320, 316, 14.0f, r3d_rgb565(12, 16, 26), 210);
        r3d_stroke_rrect_aa(B, 144, 270, 320, 316, 14.0f, 1.5f, c_aqua, 185);
        char blbl[20];
        snprintf(blbl, sizeof(blbl), "BRIGHT %d%%", BPCT[blvl]);
        r3d_text_center(B, VIEW_CX, 277, blbl, 1, c_white, 248, true);
        /* 5-step glowing staircase brightness bars */
        for (int k = 0; k < 5; k++) {
            float bx0 = 166.0f + (float)k * 28.0f;
            float bh  = 6.0f + (float)k * 2.4f;
            float by1 = 310.0f;
            float by0 = by1 - bh;
            bool on = (k <= blvl);
            r3d_fill_rrect_aa(B, bx0, by0, bx0 + 20.0f, by1, 2.5f,
                              on ? c_gold : r3d_rgb565(36, 44, 62), on ? 242 : 165);
        }
    }

    /* Row 4 (y=326..372): Back to Library (left) | Resume (right) */
    draw_glass_btn(B,  96, 326, 226, 372, "LIBRARY", 1, c_coral, c_coral, false);
    draw_glass_btn(B, 238, 326, 368, 372, "RESUME",  1, c_gold,  c_white, true);

    char perf[44];
    if (W.bat.valid && W.bat.present && W.bat.percent >= 0) {
        snprintf(perf, sizeof(perf), "%.1f FPS * %s%d%% * %s",
                 W.fps, W.bat.charging ? "CHG " : "BAT ", W.bat.percent,
                 W.chrono_running ? "CHRONO" : "464P");
    } else {
        snprintf(perf, sizeof(perf), "%.1f FPS * %s", W.fps,
                 W.chrono_running ? "CHRONO RUN" : (W.chrono_active ? "CHRONO SPLIT" : "464P RETINA"));
    }
    r3d_text_center(B, VIEW_CX, 392, perf, 1, r3d_rgb565(150, 165, 188), 220, true);
}

static void draw_setclock_ui(const band_t *B)
{
    r3d_fill_circle_aa(B, VIEW_CX, VIEW_CY, 224.0f, r3d_rgb565(6, 9, 16), 224);
    r3d_stroke_circle_aa(B, VIEW_CX, VIEW_CY, 222.0f, 2.5f, r3d_rgb565(225, 182, 92), 210);

    uint16_t c_gold  = r3d_rgb565(250, 212, 114);
    uint16_t c_white = r3d_rgb565(242, 246, 252);
    uint16_t c_aqua  = r3d_rgb565(104, 214, 255);
    uint16_t c_green = r3d_rgb565(96, 235, 152);

    r3d_text_center(B, VIEW_CX, 44, "SET CLOCK & TIDE", 2, c_gold, 252, true);

    /* Live readout of date, time, timezone & tide port offset */
    char tstr[32], zstr[36];
    snprintf(tstr, sizeof(tstr), "%04d-%02d-%02d %02d:%02d",
             W.astro.year, W.astro.month, W.astro.day, W.astro.hour, W.astro.minute);
    r3d_text_center(B, VIEW_CX, 78, tstr, 2, c_white, 252, true);

    int tz_h = W.save.tz_offset_min / 60;
    int tz_m = abs(W.save.tz_offset_min % 60);
    snprintf(zstr, sizeof(zstr), "UTC%+03d:%02d * PORT %+dM", tz_h, tz_m, (int)W.save.tide_offset_min);
    r3d_text_center(B, VIEW_CX, 110, zstr, 1, c_aqua, 240, true);

    /* Field selector row 1 (y=134..176): HR, MIN, DAY, MON */
    static const char *const FLDS[7] = {"HR", "MIN", "DAY", "MON", "YR", "TZ", "TIDE"};
    for (int i = 0; i < 4; i++) {
        float x0 = 64.0f + i * 86.0f;
        draw_glass_btn(B, x0, 134, x0 + 78.0f, 176, FLDS[i], 1,
                       W.set_field == i ? c_gold : r3d_rgb565(84, 96, 118),
                       W.set_field == i ? c_gold : c_white, W.set_field == i);
    }
    /* Field selector row 2 (y=186..228): YR, TZ, TIDE */
    for (int i = 4; i < 7; i++) {
        float x0 = 104.0f + (i - 4) * 88.0f;
        draw_glass_btn(B, x0, 186, x0 + 80.0f, 228, FLDS[i], 1,
                       W.set_field == i ? c_gold : r3d_rgb565(84, 96, 118),
                       W.set_field == i ? c_gold : c_white, W.set_field == i);
    }

    /* Big tactile [-] and [+] adjuster row (y=242..298) */
    char mid_lbl[16];
    snprintf(mid_lbl, sizeof(mid_lbl), "%s", FLDS[W.set_field % 7]);
    draw_glass_btn(B,  72, 242, 186, 298, "-", 3, c_gold, c_white, false);
    r3d_text_center(B, VIEW_CX, 258, mid_lbl, 2, c_gold, 250, true);
    draw_glass_btn(B, 278, 242, 392, 298, "+", 3, c_gold, c_white, false);

    /* Bottom row (y=312..362): WIFI NTP SYNC (left) | DONE (right) */
    draw_glass_btn(B,  86, 312, 228, 362, "WIFI SYNC", 1, c_aqua,  c_aqua,  false);
    draw_glass_btn(B, 238, 312, 378, 362, "DONE",      2, c_green, c_white, true);

    char mt[40];
    snprintf(mt, sizeof(mt), "%s %d%% * %s", W.astro.moon_name,
             (int)round(W.astro.moon_illum_pct), W.astro.tide_state);
    r3d_text_center(B, VIEW_CX, 382, mt, 1, c_gold, 230, true);
}

void draw_hud_and_menus_band(const band_t *B)
{
    if (W.ui == UI_WATCH) {
        draw_telemetry_overlay(B);
    } else if (W.ui == UI_DECK) {
        draw_watchmaker_deck(B);
    } else if (W.ui == UI_SETCLOCK) {
        draw_setclock_ui(B);
    }

    /* Crisp transient horology toast pill positioned gracefully near bottom rim (never blocks dial center!) */
    if (W.toast_t > 0.0f && W.toast[0] && B->y1 > 372 && B->y0 < 424) {
        float fade = W.toast_t < 0.35f ? (W.toast_t / 0.35f) : 1.0f;
        uint8_t ba = (uint8_t)(215.0f * fade);
        uint8_t ta = (uint8_t)(250.0f * fade);
        int tw = r3d_text_width(W.toast, 1) + 34;
        if (tw < 140) tw = 140;
        if (tw > 316) tw = 316;
        float x0 = (float)VIEW_CX - (float)tw * 0.5f;
        float x1 = (float)VIEW_CX + (float)tw * 0.5f;
        r3d_fill_rrect_aa(B, x0, 380, x1, 414, 15.0f, r3d_rgb565(12, 16, 24), ba);
        r3d_stroke_rrect_aa(B, x0, 380, x1, 414, 15.0f, 1.4f, r3d_rgb565(248, 206, 108), ta);
        r3d_text_center(B, VIEW_CX, 392, W.toast, 1, r3d_rgb565(255, 244, 214), ta, true);
    }
}
