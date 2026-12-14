// BOTANICA 3D — PC Host Simulator & Scenario Runner (Native 464x464 16-bit RGB565 PNGs).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "engine3d.h"
#include "game.h"
#include "png.h"

static uint16_t s_fb[LW * LH];
static uint16_t s_zbuf[BAND_H][LW];
static float    s_now;
static game_motion_t s_motion = {.gx = 0.0f, .gy = 0.0f, .gz = 1.0f, .valid = true};

static const char *const SET_NAMES[SET_COUNT_] = {
    "species", "pot", "studio", "growth", "water", "yaw", "pitch", "gyro", "sound", "action"
};

static void step_frames(int n, float dt)
{
    for (int i = 0; i < n; i++) {
        s_now += dt;
        game_tick(s_now, dt, &s_motion);
    }
}

static void render_to_fb(void)
{
    memset(s_fb, 0, sizeof(s_fb));
    game_frame_begin();
    for (int ty = 0; ty < NBANDS; ty++) {
        band_t B = {s_fb + ty * BAND_H * LW, ty * BAND_H, ty * BAND_H + BAND_H};
        game_draw_z(&B, s_zbuf);
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]);
        return 1;
    }
    mkdir("out", 0755);
    game_init();

    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    char line[256];
    int shots = 0;
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || !*p) continue;

        char cmd[32] = "", a[64] = "";
        float f0 = 0, f1 = 0, f2 = 0;
        if (sscanf(p, "tick %f", &f0) == 1) {
            int n = (int)ceilf(f0 / 0.03f);
            if (n < 1) n = 1;
            step_frames(n, f0 / (float)n);
        } else if (sscanf(p, "tap %f %f", &f0, &f1) == 2) {
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = f0, .y = f1};
            game_post(&e);
            step_frames(2, 0.025f);
            e.type = EV_TOUCH_UP;
            game_post(&e);
            step_frames(3, 0.025f);
        } else if (sscanf(p, "tilt %f %f %f", &f0, &f1, &f2) == 3) {
            s_motion.gx = f0; s_motion.gy = f1; s_motion.wz = f2; s_motion.valid = true;
        } else if (sscanf(p, "set %31s %f", a, &f0) == 2) {
            for (int i = 0; i < SET_COUNT_; i++) {
                if (!strcmp(a, SET_NAMES[i])) {
                    game_post_simple(EV_SET, i, (int)f0);
                    step_frames(1, 0.02f);
                    break;
                }
            }
        } else if (sscanf(p, "shot %63s", a) == 1) {
            render_to_fb();
            char out[128];
            snprintf(out, sizeof(out), "out/%s.png", a);
            if (!png_write_rgb565(out, s_fb, LW, LH, true)) {
                fprintf(stderr, "FAIL writing %s\n", out);
                fclose(f);
                return 1;
            }
            char st[320];
            game_status(st, sizeof(st));
            printf("[shot] %s | %s\n", out, st);
            shots++;
        } else if (sscanf(p, "%31s", cmd) == 1 && !strcmp(cmd, "status")) {
            char st[320];
            game_status(st, sizeof(st));
            printf("[status] %s\n", st);
        }
    }
    fclose(f);
    printf("PASS: %d native 464x464 RGB565 frames rendered with 0 errors.\n", shots);
    return 0;
}
