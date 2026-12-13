// Warp Drift PC host simulator: renders 155x155 circular AMOLED contact sheets & verifies 1P + 2P BLE logic.
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "game_int.h"
#include "gfx.h"
#include "png.h"

extern void host_set_board(int b);
extern void host_reset_boards(void);
extern void host_mp_step_pair(void);

typedef struct {
    wd_state_t w;
    float      t;
} saved_board_t;

static saved_board_t s_saved[2];
static int s_active = 0;
static bool s_dual = false;
static int s_fails = 0;
static game_motion_t s_mot = {.valid = true, .gx = 0.0f, .gy = 0.0f, .gz = 1.0f, .wz = 0.0f};

static void select_board(int b)
{
    b &= 1;
    if (b == s_active) return;
    s_saved[s_active].w = W;
    s_active = b;
    host_set_board(b);
    W = s_saved[b].w;
}

static void step_sim(float secs)
{
    const float dt = 1.0f / 60.0f;
    int frames = (int)ceilf(secs / dt);
    for (int i = 0; i < frames; i++) {
        int cur = s_active;
        s_saved[cur].t += dt;
        game_tick(s_saved[cur].t, dt, &s_mot);
        if (s_dual) {
            select_board(cur ^ 1);
            s_saved[cur ^ 1].t += dt;
            game_tick(s_saved[cur ^ 1].t, dt, &s_mot);
            select_board(cur);
            host_mp_step_pair();
        }
    }
}

static void render_rgb(uint8_t *rgb)
{
    uint8_t fb[LH * LWP];
    memset(fb, 0, sizeof(fb));
    game_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        band_t B = {fb + y0 * LWP, y0, y1};
        game_draw(&B);
    }
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            int dx = x - LC, dy = y - LC;
            uint8_t r = 0, g = 0, b = 0;
            if (dx * dx + dy * dy <= VIEW_R * VIEW_R) {
                /* Native host RGB565 — matches screen.c LUT 1:1 with zero double-swap! */
                uint16_t v = gfx_palette[fb[y * LWP + x]];
                r = (uint8_t)(((v >> 11) & 31) * 255 / 31);
                g = (uint8_t)(((v >> 5) & 63) * 255 / 63);
                b = (uint8_t)((v & 31) * 255 / 31);
            }
            int idx = (y * LW + x) * 3;
            rgb[idx] = r; rgb[idx + 1] = g; rgb[idx + 2] = b;
        }
    }
}

#define MAX_SHOTS 16
static uint8_t s_shots[MAX_SHOTS][LW * LH * 3];
static int s_nshots = 0;

static void write_sheet(const char *path)
{
    if (s_nshots == 0) return;
    int cols = s_nshots <= 4 ? s_nshots : 4;
    int rows = (s_nshots + cols - 1) / cols;
    int pad = 6;
    int WW = cols * LW + (cols + 1) * pad;
    int HH = rows * LH + (rows + 1) * pad;
    uint8_t *img = calloc((size_t)WW * (size_t)HH * 3, 1);
    for (int i = 0; i < s_nshots; i++) {
        int cx = (i % cols) * (LW + pad) + pad;
        int cy = (i / cols) * (LH + pad) + pad;
        for (int y = 0; y < LH; y++) {
            memcpy(img + ((cy + y) * WW + cx) * 3, s_shots[i] + y * LW * 3, LW * 3);
        }
    }
    png_write(path, img, WW, HH);
    free(img);
    printf("Wrote %s (%d tiles, %dx%d)\n", path, s_nshots, WW, HH);
}

static void save_single(const char *path)
{
    uint8_t rgb[LW * LH * 3];
    render_rgb(rgb);
    png_write(path, rgb, LW, LH);
    printf("Wrote %s (single %dx%d)\n", path, LW, LH);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s scenario.txt\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    host_reset_boards();
    memset(s_saved, 0, sizeof(s_saved));
    s_active = 0;
    s_dual = false;
    s_nshots = 0;
    game_init();
    s_saved[0].w = W;

    char line[256];
    int lno = 0;
    while (fgets(line, sizeof(line), f)) {
        lno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == '\0') continue;
        char *nl = strpbrk(p, "\r\n");
        if (nl) *nl = '\0';

        char cmd[32] = "";
        if (sscanf(p, "%31s", cmd) != 1) continue;

        if (!strcmp(cmd, "dual")) {
            s_dual = true;
            select_board(1);
            game_init();
            s_saved[1].w = W;
            select_board(0);
        } else if (!strcmp(cmd, "board")) {
            int b = 0;
            sscanf(p, "%*s %d", &b);
            select_board(b);
        } else if (!strcmp(cmd, "wait")) {
            float s = 0.1f;
            sscanf(p, "%*s %f", &s);
            step_sim(s);
        } else if (!strcmp(cmd, "tap")) {
            float x = 77, y = 77;
            sscanf(p, "%*s %f %f", &x, &y);
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x, .y = y};
            game_post(&e);
            step_sim(0.05f);
            e.type = EV_TOUCH_UP;
            game_post(&e);
            step_sim(0.08f);
        } else if (!strcmp(cmd, "dir")) {
            int dx = 0, dy = 0;
            sscanf(p, "%*s %d %d", &dx, &dy);
            game_post_simple(EV_KEY_DIR, dx, dy);
        } else if (!strcmp(cmd, "tilt")) {
            float gx = 0, gy = 0;
            sscanf(p, "%*s %f %f", &gx, &gy);
            s_mot.valid = true;
            s_mot.gx = gx;
            s_mot.gy = gy;
        } else if (!strcmp(cmd, "fire")) {
            game_post_simple(EV_CMD_FIRE, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "spec")) {
            game_post_simple(EV_CMD_SPEC, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "reactor")) {
            game_post_simple(EV_CMD_REACTOR, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "jump")) {
            int bcn = 1;
            sscanf(p, "%*s %d", &bcn);
            game_post_simple(EV_CMD_JUMP, bcn, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.05f);
            game_post_simple(EV_BOOT_UP, 0, 0);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "start")) {
            int sh = 0, duel = 0;
            sscanf(p, "%*s %d %d", &sh, &duel);
            game_post_simple(EV_CMD_START, sh, duel);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "mp")) {
            int r = 3;
            sscanf(p, "%*s %d", &r);
            game_post_simple(EV_CMD_MP, r, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "set_sector_boss")) {
            /* Jump straight into Sector 5 Void Flagship Boss to verify rendering & phases! */
            sector_generate(4);
            sector_enter_beacon(8);
            step_sim(0.25f);
        } else if (!strcmp(cmd, "give_scrap")) {
            int s = 100;
            sscanf(p, "%*s %d", &s);
            W.scrap += s;
        } else if (!strcmp(cmd, "shot")) {
            if (s_nshots < MAX_SHOTS) {
                render_rgb(s_shots[s_nshots++]);
            }
        } else if (!strcmp(cmd, "single")) {
            char out[128] = "";
            if (sscanf(p, "%*s %127s", out) == 1) save_single(out);
        } else if (!strcmp(cmd, "sheet")) {
            char out[128] = "";
            if (sscanf(p, "%*s %127s", out) == 1) write_sheet(out);
        } else if (!strcmp(cmd, "expect")) {
            char sub[96] = "";
            sscanf(p, "%*s %95[^\n]", sub);
            char st[256];
            game_status(st, sizeof(st));
            if (!strstr(st, sub)) {
                fprintf(stderr, "FAIL line %d: expected '%s' in [%s]\n", lno, sub, st);
                s_fails++;
            } else {
                printf("PASS line %d: %s\n", lno, sub);
            }
        } else if (!strcmp(cmd, "status")) {
            char st[256];
            game_status(st, sizeof(st));
            printf("STATUS[B%d]: %s\n", s_active, st);
        }
    }
    fclose(f);
    printf("WARPDRIFT SIM (%s): %d failure(s)\n", argv[1], s_fails);
    return s_fails ? 1 : 0;
}
