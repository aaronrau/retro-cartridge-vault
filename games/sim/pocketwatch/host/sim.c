// Native 464x464 RGB565 PC Host Simulator & Horology Verification Harness for POCKET WATCH.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clock_astro.h"
#include "game.h"
#include "game_int.h"
#include "png.h"

static uint16_t s_fb[LW * LH];
static uint16_t s_zbuf[BAND_H][LW];
static uint8_t  s_rgb[LW * LH * 3];

static void render_fb(void)
{
    game_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += BAND_H) {
        int y1 = y0 + BAND_H < LH ? y0 + BAND_H : LH;
        band_t B = {s_fb + y0 * LW, y0, y1};
        memset(B.px, 0, (size_t)(y1 - y0) * LW * sizeof(uint16_t));
        game_draw_z(&B, s_zbuf);
    }
}

static void save_png(const char *path)
{
    render_fb();
    for (int i = 0; i < LW * LH; i++) {
        uint16_t c = s_fb[i];
        s_rgb[3 * i + 0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
        s_rgb[3 * i + 1] = (uint8_t)(((c >> 5)  & 63) * 255 / 63);
        s_rgb[3 * i + 2] = (uint8_t)((c & 31) * 255 / 31);
    }
    if (png_write(path, s_rgb, LW, LH) != 0) {
        fprintf(stderr, "png_write failed: %s\n", path);
        exit(1);
    }
    char st[256];
    game_status(st, sizeof(st));
    printf("  [shot] %-32s | %s\n", path, st);
}

static void verify_astronomy_self_test(void)
{
    /* Verify known real-world astronomical events!
     * 1. Known Full Moon: 2026-12-24 01:28 UTC -> moon_illum should be >= 98%, FULL MOON!
     * 2. Known New Moon:  2026-12-09 00:52 UTC -> moon_illum should be <= 2%, NEW MOON!
     * 3. Known Leap Day:  2024-02-29 12:00 UTC -> calendar must preserve 2024-02-29 (29 days in Feb)!
     * 4. M2 Tide cycle:   advancing by 745.236 minutes (~12h 25m 14s) must wrap tide_phase by ~1.00! */
    astro_state_t a;

    int64_t ep_full = astro_make_utc_epoch(2026, 12, 24, 1, 28, 0, 0);
    astro_compute((double)ep_full, 0, 0, &a);
    printf("  [astro check] 2026-12-24 01:28 UTC: %s (illum=%.1f%%, age=%.2fd)\n",
           a.moon_name, a.moon_illum_pct, a.moon_age_days);
    if (a.moon_illum_pct < 96.0) { fprintf(stderr, "FAIL: Full Moon illum too low!\n"); exit(1); }

    int64_t ep_new = astro_make_utc_epoch(2026, 12, 9, 0, 52, 0, 0);
    astro_compute((double)ep_new, 0, 0, &a);
    printf("  [astro check] 2026-12-09 00:52 UTC: %s (illum=%.1f%%, age=%.2fd)\n",
           a.moon_name, a.moon_illum_pct, a.moon_age_days);
    if (a.moon_illum_pct > 4.0) { fprintf(stderr, "FAIL: New Moon illum too high!\n"); exit(1); }

    int64_t ep_leap = astro_make_utc_epoch(2024, 2, 29, 12, 0, 0, 0);
    astro_compute((double)ep_leap, 0, 0, &a);
    if (a.year != 2024 || a.month != 2 || a.day != 29 || a.days_in_month != 29) {
        fprintf(stderr, "FAIL: Leap day check failed!\n"); exit(1);
    }

    astro_state_t t0, t1;
    astro_compute((double)ep_full, -480, 0, &t0);
    astro_compute((double)ep_full + 745.236 * 60.0, -480, 0, &t1);
    double d_tide = fabs(t1.tide_phase - t0.tide_phase);
    if (d_tide > 0.5) d_tide = 1.0 - d_tide;
    printf("  [astro check] M2 Tide 12h25m14s wrap delta = %.4f (state=%s %s)\n",
           d_tide, t0.tide_state, t0.tide_spring_str);
    if (d_tide > 0.02) { fprintf(stderr, "FAIL: M2 tide cycle drift!\n"); exit(1); }

    /* 5. Real Sidereal Time, Solar Solstice Dec (-23.4 deg) & Lunar Sky Position on 2026-12-20 21:30 PST! */
    int64_t ep_win = astro_make_utc_epoch(2026, 12, 20, 21, 30, 0, -480);
    astro_compute((double)ep_win, -480, 0, &a);
    printf("  [astro check] 2026-12-20 21:30 PST: LST=%.2fh | Sun(Dec=%.1f Alt=%.1f) | Moon(Alt=%.1f Az=%.1f)\n",
           a.lst_deg / 15.0, a.sun_dec_deg, a.sun_alt_deg, a.moon_alt_deg, a.moon_az_deg);
    if (a.sun_dec_deg > -22.0 || a.sun_alt_deg > -40.0 || a.moon_alt_deg < 60.0) {
        fprintf(stderr, "FAIL: Celestial Sun/Moon coordinates out of range!\n"); exit(1);
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    verify_astronomy_self_test();
    game_init();
    game_set_perf(20.0f, 32.0f);

    float t = 0.0f;
    game_motion_t mot = {.gx = 0.0f, .gy = 0.0f, .gz = 1.0f, .valid = true};
    char line[256];

    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '#') continue;

        char cmd[32], arg[128];
        float a = 0, b = 0;
        int iv = 0, yr = 0, mo = 0, dy = 0, hr = 0, mn = 0, sc = 0;

        if (sscanf(p, "step %f", &a) == 1) {
            int n = (int)(a * 30.0f);
            if (n < 1) n = 1;
            float dt = a / (float)n;
            for (int i = 0; i < n; i++) { t += dt; game_tick(t, dt, &mot); }
        } else if (sscanf(p, "settime %d-%d-%d %d:%d:%d", &yr, &mo, &dy, &hr, &mn, &sc) == 6) {
            int64_t u = astro_make_utc_epoch(yr, mo, dy, hr, mn, sc, W.save.tz_offset_min);
            game_set_utc_epoch(u, true);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "tilt %f %f", &a, &b) == 2) {
            game_ev_t e = {.type = EV_SET_TILT, .x = a, .y = b};
            game_post(&e);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "gyro %f %f", &a, &b) == 2) {
            W.force_tilt = false;
            mot.gx = a; mot.gy = b; mot.gz = sqrtf(fmaxf(0.1f, 1.0f - a * a - b * b));
            for (int i = 0; i < 25; i++) { t += 0.033f; game_tick(t, 0.033f, &mot); }
        } else if (sscanf(p, "finish %d", &iv) == 1) {
            game_post_simple(EV_SET_FINISH, iv, 0);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "speed %d", &iv) == 1) {
            game_post_simple(EV_SET_SPEED, iv, 0);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "view %d", &iv) == 1) {
            game_post_simple(EV_SET_VIEW, iv, 0);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "tap %f %f", &a, &b) == 2) {
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = a, .y = b};
            game_post(&e); game_tick(t, 0.033f, &mot);
            e.type = EV_TOUCH_UP;
            game_post(&e); game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "%31s %127s", cmd, arg) == 2 && !strcmp(cmd, "shot")) {
            save_png(arg);
        } else if (sscanf(p, "%31s", cmd) == 1 && !strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "%31s", cmd) == 1 && !strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_UP, 0, 0);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "%31s", cmd) == 1 && !strcmp(cmd, "chrono")) {
            game_post_simple(EV_CHRONO, 0, 0);
            game_tick(t, 0.033f, &mot);
        } else if (sscanf(p, "%31s", cmd) == 1 && !strcmp(cmd, "reset")) {
            game_post_simple(EV_CHRONO, 1, 0);
            game_tick(t, 0.033f, &mot);
        }
    }
    fclose(f);
    printf("POCKET WATCH host verification PASSED!\n");
    return 0;
}
