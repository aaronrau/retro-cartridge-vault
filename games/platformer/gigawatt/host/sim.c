// GigaWatt PC simulator: runs single-board and dual-board BLE test scripts, exports PNGs & checks assertions.
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "game_int.h"
#include "gfx.h"
#include "host.h"
#include "png.h"

static world_t s_worlds[2];
static bool s_dual = false;
static int s_active = 0;
static float s_time = 0.0f;
static int s_fails = 0;

static void select_board(int b)
{
    if (b == s_active) return;
    s_worlds[s_active] = W;
    s_active = b;
    W = s_worlds[s_active];
    host_set_board(s_active);
}

static void render_rgb(uint8_t *rgb, int scale)
{
    static uint8_t fb[LH * LWP];
    memset(fb, 0, sizeof(fb));
    game_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        band_t B = {fb + y0 * LWP, y0, y1};
        game_draw(&B);
    }
    int Wout = LW * scale;
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint8_t ci = fb[y * LWP + x];
            uint16_t c = ci < P_COUNT ? gfx_palette[ci] : 0;
            uint8_t r = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            uint8_t g = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            uint8_t b = (uint8_t)((c & 31) * 255 / 31);
            for (int sy = 0; sy < scale; sy++) {
                for (int sx = 0; sx < scale; sx++) {
                    size_t off = ((size_t)(y * scale + sy) * (size_t)Wout + (size_t)(x * scale + sx)) * 3;
                    rgb[off + 0] = r;
                    rgb[off + 1] = g;
                    rgb[off + 2] = b;
                }
            }
        }
    }
}

static void save_png(const char *path, int scale)
{
    int Wout = LW * scale, Hout = LH * scale;
    uint8_t *rgb = malloc((size_t)Wout * (size_t)Hout * 3);
    render_rgb(rgb, scale);
    if (png_write(path, rgb, Wout, Hout) != 0) {
        fprintf(stderr, "FAIL: could not write %s\n", path);
        s_fails++;
    } else {
        printf("Wrote %s (%dx%d)\n", path, Wout, Hout);
    }
    free(rgb);
}

static void step_sim(float secs)
{
    const float dt = 1.0f / 60.0f;
    int steps = (int)ceilf(secs / dt);
    game_motion_t m = {.gz = 1.0f, .valid = true};
    for (int i = 0; i < steps; i++) {
        s_time += dt;
        host_step_clock((int64_t)(dt * 1e6f));
        if (s_dual) {
            int first = s_active;
            int second = first ^ 1;
            select_board(first);
            game_tick(s_time, dt, &m);
            select_board(second);
            game_tick(s_time, dt, &m);
            select_board(first);
        } else {
            game_tick(s_time, dt, &m);
        }
    }
}

static const char *const SET_NAMES[SET_COUNT_] = {
    "stage", "ctrl", "sound", "hero", "outfit", "secret", "power", "mpmode", "god", "posx", "posy"
};

static void run_cmd(char *line)
{
    while (*line && isspace((unsigned char)*line)) line++;
    if (!*line || *line == '#') return;
    char *nl = strpbrk(line, "\r\n");
    if (nl) *nl = 0;

    if (line[0] == '[' && (line[1] == 'A' || line[1] == 'B') && line[2] == ']') {
        select_board(line[1] == 'B' ? 1 : 0);
        line += 3;
        while (*line && isspace((unsigned char)*line)) line++;
    }

    char a[64] = "", b[64] = "";
    float f[3] = {0};

    if (!strcmp(line, "dual")) {
        s_dual = true;
        select_board(1);
        game_init();
        select_board(0);
    } else if (!strcmp(line, "ble link")) {
        host_ble_link(true);
    } else if (!strcmp(line, "ble unlink")) {
        host_ble_link(false);
    } else if (sscanf(line, "wait %f", &f[0]) == 1) {
        step_sim(f[0]);
    } else if (sscanf(line, "tap %f %f", &f[0], &f[1]) == 2) {
        game_ev_t e = {.type = EV_TOUCH_DOWN, .x = f[0], .y = f[1]};
        game_post(&e);
        step_sim(0.06f);
        e.type = EV_TOUCH_UP;
        game_post(&e);
        step_sim(0.04f);
    } else if (sscanf(line, "hold %f %f %f", &f[0], &f[1], &f[2]) == 3) {
        game_ev_t e = {.type = EV_TOUCH_DOWN, .x = f[0], .y = f[1]};
        game_post(&e);
        step_sim(f[2]);
        e.type = EV_TOUCH_UP;
        game_post(&e);
        step_sim(0.04f);
    } else if (sscanf(line, "boot %f", &f[0]) == 1) {
        game_post_simple(EV_BOOT_DOWN, 0, 0);
        step_sim(f[0]);
        game_post_simple(EV_BOOT_UP, 0, 0);
        step_sim(0.04f);
    } else if (!strcmp(line, "pwr")) {
        game_post_simple(EV_PWR_TAP, 0, 0);
        step_sim(0.06f);
    } else if (!strcmp(line, "pwr_hold")) {
        game_post_simple(EV_PWR_HOLD, 0, 0);
        step_sim(0.06f);
    } else if (sscanf(line, "set %63s %f", a, &f[0]) == 2) {
        for (int i = 0; i < SET_COUNT_; i++) {
            if (!strcmp(a, SET_NAMES[i])) {
                game_post_simple(EV_SET, i, (int)f[0]);
                step_sim(0.04f);
                return;
            }
        }
        fprintf(stderr, "Unknown set field: %s\n", a);
        s_fails++;
    } else if (!strcmp(line, "mp start")) {
        game_post_simple(EV_MP, MP_CMD_START, -1);
        step_sim(0.10f);
    } else if (sscanf(line, "mp mode %f", &f[0]) == 1) {
        game_post_simple(EV_MP, MP_CMD_MODE, (int)f[0]);
        step_sim(0.04f);
    } else if (sscanf(line, "shot %63s", a) == 1) {
        save_png(a, 2);
    } else if (sscanf(line, "preview %63s", a) == 1) {
        save_png(a, 2);
    } else if (!strcmp(line, "status")) {
        char st[320];
        game_status(st, sizeof(st));
        printf("[%c] %s\n", s_active ? 'B' : 'A', st);
    } else if (sscanf(line, "assert %63s %63s", a, b) == 2) {
        bool ok = false;
        if (!strcmp(a, "mode")) {
            static const char *const MN[] = {"title", "stages", "play", "results", "menu", "dark"};
            ok = W.mode < 6 && !strcmp(MN[W.mode], b);
        } else if (!strcmp(a, "stage")) {
            ok = !strcmp(STAGES[W.stage].code, b);
        } else if (!strcmp(a, "hero")) {
            ok = !strcmp(HERO_NAMES[W.my_hero], b);
        } else if (!strcmp(a, "outfit")) {
            ok = W.my_outfit == atoi(b);
        } else if (!strcmp(a, "secret")) {
            ok = (W.jensen_unlocked ? 1 : 0) == atoi(b);
        } else if (!strcmp(a, "alice_saved")) {
            ok = (W.alice_saved ? 1 : 0) == atoi(b);
        } else if (!strcmp(a, "linked")) {
            ok = (W.mp.linked ? 1 : 0) == atoi(b);
        } else if (!strcmp(a, "power_ge")) {
            ok = W.p[0].power >= atoi(b);
        } else if (!strcmp(a, "score_gt")) {
            ok = W.p[0].score > (uint32_t)atoi(b);
        } else if (!strcmp(a, "watts_ge")) {
            ok = W.p[0].watts >= atoi(b);
        } else if (!strcmp(a, "climbing")) {
            ok = (W.p[0].climbing ? 1 : 0) == atoi(b);
        } else if (!strcmp(a, "gpus_ge")) {
            int cnt = ((W.p[0].gpus_mask >> 0) & 1) + ((W.p[0].gpus_mask >> 1) & 1) +
                      ((W.p[0].gpus_mask >> 2) & 1) + ((W.p[0].gpus_mask >> 3) & 1);
            ok = cnt >= atoi(b);
        } else if (!strcmp(a, "x_gt")) {
            ok = W.p[0].x / TILE_SZ > atof(b);
        } else if (!strcmp(a, "blocks_rx_ge")) {
            ok = W.mp.blocks_rx >= atoi(b);
        } else if (!strcmp(a, "orbs_rx_ge")) {
            ok = W.mp.orbs_rx >= atoi(b);
        } else if (!strcmp(a, "lib_ret")) {
            ok = host_library_returns() >= atoi(b);
        } else if (!strcmp(a, "bgm_not_none")) {
            game_sound_t gs;
            game_sound(&gs);
            ok = gs.bgm != BGM_NONE;
        }
        if (!ok) {
            char st[320];
            game_status(st, sizeof(st));
            fprintf(stderr, "ASSERT FAILED [%c]: %s %s (got: %s)\n", s_active ? 'B' : 'A', a, b, st);
            s_fails++;
        }
    } else {
        fprintf(stderr, "Unknown cmd: %s\n", line);
        s_fails++;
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

    host_reset();
    gfx_init();
    s_dual = false;
    s_active = 0;
    s_time = 0.0f;
    s_fails = 0;
    game_init();
    s_worlds[0] = W;

    char line[256];
    while (fgets(line, sizeof(line), f)) run_cmd(line);
    fclose(f);

    printf("GIGAWATT SIM (%s): %d failures\n", argv[1], s_fails);
    return s_fails ? 1 : 0;
}
