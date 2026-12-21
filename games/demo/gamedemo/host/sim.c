// PC Host Native 464x464 Retina Truecolor RGB565 Simulator & Verification Harness for GAME DEMO v2.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern int host_sfx_count[SFX_COUNT];

static double s_t = 0.0;
static int s_fails = 0;

static void step_sim(float secs)
{
    const float dt = 1.0f / 60.0f;
    int n = (int)ceilf(secs / dt);
    game_motion_t m = {0};
    for (int i = 0; i < n; i++) {
        s_t += dt;
        game_tick((float)s_t, dt, &m);
    }
}

static inline void unpack565(uint16_t c, uint8_t *o)
{
    o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
    o[1] = (uint8_t)(((c >> 5)  & 63) * 255 / 63);
    o[2] = (uint8_t)((c & 31) * 255 / 31);
}

/* Render true 1:1 native 464x464 RGB565 bands -> 464x464 PNG matching ESP32-S3 AMOLED bit-for-bit! */
static void write_shot_png(const char *path)
{
    uint16_t *img = calloc((size_t)LW * LH, sizeof(uint16_t));
    static uint16_t zbuf[BAND_H][LW];
    game_frame_begin();
    for (int ty = 0; ty < NBANDS; ty++) {
        int y0 = ty * BAND_H;
        int y1 = y0 + BAND_H < LH ? y0 + BAND_H : LH;
        band_t B = {img + y0 * LW, y0, y1};
        game_draw_z(&B, zbuf);
    }

    uint8_t *rgb = calloc((size_t)LW * LH * 3, 1);
    for (int y = 0; y < LH; y++) {
        for (int x = gd_xa[y]; x < gd_xb[y]; x++) {
            unpack565(img[y * LW + x], rgb + (y * LW + x) * 3);
        }
    }
    png_write(path, rgb, LW, LH);
    free(rgb);
    free(img);
    printf("  [shot] wrote %s (%dx%d native)\n", path, LW, LH);
}

static void tap_at(float x, float y)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x, .y = y};
    game_post(&e);
    step_sim(0.05f);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.05f);
}

static void drag_line(float x0, float y0, float x1, float y1, int steps)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x0, .y = y0};
    game_post(&e);
    step_sim(0.02f);
    for (int i = 1; i <= steps; i++) {
        float u = (float)i / (float)steps;
        e.type = EV_TOUCH_MOVE;
        e.x = x0 + (x1 - x0) * u;
        e.y = y0 + (y1 - y0) * u;
        game_post(&e);
        step_sim(0.02f);
    }
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.05f);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    game_init();
    game_set_perf(36.0f, 18.2f);

    char line[256];
    int lno = 0;
    while (fgets(line, sizeof(line), f)) {
        lno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || !*p) continue;
        char cmd[32] = "";
        sscanf(p, "%31s", cmd);

        if (!strcmp(cmd, "wait")) {
            float s = 0.1f; sscanf(p + 4, "%f", &s); step_sim(s);
        } else if (!strcmp(cmd, "scene")) {
            int sc = 0; sscanf(p + 5, "%d", &sc);
            game_post_simple(EV_SET_SCENE, sc, 0);
            step_sim(0.45f);
        } else if (!strcmp(cmd, "mat")) {
            int m = 0; sscanf(p + 3, "%d", &m);
            game_post_simple(EV_SET_MAT, m, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "tap")) {
            float x = VIEW_CX, y = VIEW_CY; sscanf(p + 3, "%f %f", &x, &y); tap_at(x, y);
        } else if (!strcmp(cmd, "drag")) {
            float x0 = 0, y0 = 0, x1 = 0, y1 = 0; sscanf(p + 4, "%f %f %f %f", &x0, &y0, &x1, &y1);
            drag_line(x0, y0, x1, y1, 10);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0); step_sim(0.05f);
            game_post_simple(EV_BOOT_UP, 0, 0); step_sim(0.35f);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0); step_sim(0.05f);
        } else if (!strcmp(cmd, "shot")) {
            char fn[128] = "out/shot.png"; sscanf(p + 4, "%127s", fn);
            write_shot_png(fn);
        } else if (!strcmp(cmd, "status")) {
            char st[256]; game_status(st, sizeof(st)); printf("  [status] %s\n", st);
        } else if (!strcmp(cmd, "expect_scene")) {
            int want = 0; sscanf(p + 12, "%d", &want);
            if ((int)G.scene == want) printf("  [ok] L%d scene=%d (%s)\n", lno, want, game_scene_name(G.scene));
            else { printf("  [FAIL] L%d expected scene=%d got %d\n", lno, want, (int)G.scene); s_fails++; }
        } else if (!strcmp(cmd, "expect_mat")) {
            int want = 0; sscanf(p + 10, "%d", &want);
            int got = scenes_active_material();
            if (got == want) printf("  [ok] L%d mat=%d (%s)\n", lno, want, game_mat_name(want));
            else { printf("  [FAIL] L%d expected mat=%d got %d\n", lno, want, got); s_fails++; }
        } else if (!strcmp(cmd, "expect_ui")) {
            int want = 0; sscanf(p + 9, "%d", &want);
            if ((int)G.ui == want) printf("  [ok] L%d ui=%d\n", lno, want);
            else { printf("  [FAIL] L%d expected ui=%d got %d\n", lno, want, (int)G.ui); s_fails++; }
        }
    }
    fclose(f);
    printf("GAMEDEMO SIM: %d failure(s)\n", s_fails);
    return s_fails ? 1 : 0;
}
