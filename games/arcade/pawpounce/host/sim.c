// PAW POUNCE PC host simulator: automated scenario testing + 2x (464x464) PNG screenshots.
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "game_int.h"
#include "png.h"

extern int host_sfx_counts[SFX_COUNT];
extern void host_reset_platform(void);

static float s_now = 0.0f;
static int   s_fails = 0;

static void step_sim(float secs)
{
    const float dt = 1.0f / 60.0f;
    game_motion_t m = {0};
    int steps = (int)roundf(secs / dt);
    for (int i = 0; i < steps; i++) {
        s_now += dt;
        game_tick(s_now, dt, &m);
    }
}

static void save_shot(const char *path)
{
    static uint8_t idx[NBANDS * BAND_H * LWP];
    static uint8_t rgb[LW * 2 * LH * 2 * 3];
    memset(idx, 0, sizeof(idx));

    game_frame_begin();
    for (int ty = 0; ty < NBANDS; ty++) {
        band_t B = {
            .px = idx + ty * BAND_H * LWP,
            .y0 = ty * BAND_H,
            .y1 = (ty + 1) * BAND_H > LH ? LH : (ty + 1) * BAND_H,
        };
        game_draw(&B);
    }

    const int W = LW * 2, H = LH * 2;
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint16_t c = pp_palette[idx[y * LWP + x]];
            uint8_t r = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            uint8_t g = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            uint8_t b = (uint8_t)((c & 31) * 255 / 31);
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    int off = ((y * 2 + dy) * W + (x * 2 + dx)) * 3;
                    rgb[off] = r; rgb[off + 1] = g; rgb[off + 2] = b;
                }
            }
        }
    }
    if (png_write(path, rgb, W, H) == 0) {
        printf("  [shot] wrote %s (%dx%d)\n", path, W, H);
    } else {
        fprintf(stderr, "FAIL: could not write %s\n", path);
        s_fails++;
    }
}

static double field_val(const char *name)
{
    if (!strcmp(name, "mstate"))    return (double)G.mstate;
    if (!strcmp(name, "catches"))   return (double)G.session_catches;
    if (!strcmp(name, "total"))     return (double)G.total_catches;
    if (!strcmp(name, "ui"))        return (double)G.ui;
    if (!strcmp(name, "floor"))     return (double)G.floor_mode;
    if (!strcmp(name, "fur"))       return (double)G.fur_mode;
    if (!strcmp(name, "bright"))    return (double)G.bright_level;
    if (!strcmp(name, "bright_raw"))return (double)game_brightness();
    if (!strcmp(name, "sfx_hit"))   return (double)host_sfx_counts[SFX_SQUEAK_HIT];
    if (!strcmp(name, "sfx_peek"))  return (double)host_sfx_counts[SFX_PEEK];
    if (!strcmp(name, "sfx_spook")) return (double)host_sfx_counts[SFX_SPOOK];
    if (!strcmp(name, "sfx_call"))  return (double)host_sfx_counts[SFX_CALL];
    if (!strcmp(name, "tail_len")) {
        double tot = 0.0;
        for (int i = 0; i < TAIL_SEGS - 1; i++) {
            double dx = G.tail[i + 1].x - G.tail[i].x;
            double dy = G.tail[i + 1].y - G.tail[i].y;
            tot += sqrt(dx * dx + dy * dy);
        }
        return tot;
    }
    fprintf(stderr, "Unknown expect field: %s\n", name);
    s_fails++;
    return -999.0;
}

static void check_expect(int line_no, const char *field, const char *op, double want)
{
    double got = field_val(field);
    bool ok = false;
    if (!strcmp(op, "=="))      ok = fabs(got - want) < 0.001;
    else if (!strcmp(op, "!=")) ok = fabs(got - want) >= 0.001;
    else if (!strcmp(op, ">"))  ok = got > want;
    else if (!strcmp(op, ">=")) ok = got >= want;
    else if (!strcmp(op, "<"))  ok = got < want;
    else if (!strcmp(op, "<=")) ok = got <= want;
    if (!ok) {
        fprintf(stderr, "FAIL line %d: expect %s %s %.2f (got %.2f)\n",
                line_no, field, op, want, got);
        s_fails++;
    } else {
        printf("  [ok] line %d: %s (%.2f) %s %.2f\n", line_no, field, got, op, want);
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]);
        return 1;
    }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    host_reset_platform();
    game_init();
    s_now = 0.0f;

    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof(line), f)) {
        lineno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == 0) continue;

        char cmd[32] = "", a[64] = "", b[64] = "";
        double v0 = 0, v1 = 0;
        if (sscanf(p, "%31s", cmd) != 1) continue;

        if (!strcmp(cmd, "run")) {
            sscanf(p, "%*s %lf", &v0);
            step_sim((float)v0);
        } else if (!strcmp(cmd, "tap")) {
            sscanf(p, "%*s %lf %lf", &v0, &v1);
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = (float)v0, .y = (float)v1};
            game_post(&e);
            step_sim(0.05f);
            e.type = EV_TOUCH_UP;
            game_post(&e);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "swat_mouse")) {
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = G.mx, .y = G.my};
            game_post(&e);
            step_sim(0.05f);
            e.type = EV_TOUCH_UP;
            game_post(&e);
            step_sim(0.02f);
        } else if (!strcmp(cmd, "swat_tail")) {
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = G.tail[7].x, .y = G.tail[7].y};
            game_post(&e);
            step_sim(0.05f);
            e.type = EV_TOUCH_UP;
            game_post(&e);
            step_sim(0.02f);
        } else if (!strcmp(cmd, "near_miss")) {
            float tx = G.mx + 38.0f, ty = G.my;
            if (tx > LW - 20) tx = G.mx - 38.0f;
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = tx, .y = ty};
            game_post(&e);
            step_sim(0.05f);
            e.type = EV_TOUCH_UP;
            game_post(&e);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.05f);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "shot")) {
            sscanf(p, "%*s %63s", a);
            save_shot(a);
        } else if (!strcmp(cmd, "status")) {
            char st[256];
            game_status(st, sizeof(st));
            printf("  [status] %s\n", st);
        } else if (!strcmp(cmd, "expect")) {
            sscanf(p, "%*s %63s %63s %lf", a, b, &v0);
            check_expect(lineno, a, b, v0);
        } else {
            fprintf(stderr, "Unknown command line %d: %s\n", lineno, cmd);
            s_fails++;
        }
    }
    fclose(f);
    printf("Scenario %s finished: %d failure(s)\n", argv[1], s_fails);
    return s_fails ? 1 : 0;
}
