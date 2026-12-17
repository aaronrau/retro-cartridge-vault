// PC Host 232x232 Simulator & Contact-Sheet Renderer for RETRO PING PONG (with ASan/UBSan).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern double host_t;
extern void host_ble_connect(bool as_host);

#define MAX_SNAP 16
static uint8_t  s_snaps[MAX_SNAP][LW * LH];
static uint16_t s_pals[MAX_SNAP][256];
static char     s_names[MAX_SNAP][48];
static int      s_nsnap = 0;
static int      s_fails = 0;

static void step_sim(float secs, float gx_tilt)
{
    const float dt = 1.0f / 60.0f;
    int n = (int)ceilf(secs / dt);
    game_motion_t m = {.gx = gx_tilt, .gy = 0.0f, .gz = 1.0f, .valid = true};
    for (int i = 0; i < n; i++) {
        host_t += dt;
        game_tick((float)host_t, dt, &m);
    }
}

static void render_to(uint8_t *dst)
{
    uint8_t band[LWP * BAND_H];
    game_frame_begin();
    for (int ty = 0; ty < NBANDS; ty++) {
        int y0 = ty * BAND_H;
        int y1 = y0 + BAND_H < LH ? y0 + BAND_H : LH;
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y1};
        game_draw(&B);
        for (int y = y0; y < y1; y++) memcpy(dst + y * LW, band + (y - y0) * LWP, LW);
    }
}

static void snap(const char *name)
{
    if (s_nsnap >= MAX_SNAP) return;
    render_to(s_snaps[s_nsnap]);
    memcpy(s_pals[s_nsnap], pong_palette, sizeof(s_pals[0]));
    snprintf(s_names[s_nsnap], sizeof(s_names[0]), "%.47s", name);
    s_nsnap++;
}

static void write_sheet(const char *file, int cols)
{
    if (!s_nsnap) return;
    if (cols < 1) cols = 3;
    int rows = (s_nsnap + cols - 1) / cols;
    int gap = 6;
    int W_px = cols * LW + (cols + 1) * gap;
    int H_px = rows * LH + (rows + 1) * gap;
    uint8_t *rgb = calloc((size_t)W_px * H_px * 3, 1);
    for (int y = 0; y < H_px; y++)
        for (int x = 0; x < W_px; x++) {
            rgb[(y * W_px + x) * 3 + 0] = 16;
            rgb[(y * W_px + x) * 3 + 1] = 18;
            rgb[(y * W_px + x) * 3 + 2] = 24;
        }
    for (int i = 0; i < s_nsnap; i++) {
        int ox = gap + (i % cols) * (LW + gap);
        int oy = gap + (i / cols) * (LH + gap);
        for (int y = 0; y < LH; y++) {
            for (int x = 0; x < LW; x++) {
                uint16_t c565 = s_pals[i][s_snaps[i][y * LW + x]];
                uint8_t *o = rgb + ((oy + y) * W_px + (ox + x)) * 3;
                o[0] = (uint8_t)(((c565 >> 11) & 31) * 255 / 31);
                o[1] = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
                o[2] = (uint8_t)((c565 & 31) * 255 / 31);
            }
        }
    }
    char path[160];
    snprintf(path, sizeof(path), "out/%s", file);
    png_write(path, rgb, W_px, H_px);
    free(rgb);
    printf("sheet %s:", path);
    for (int i = 0; i < s_nsnap; i++) printf(" [%s]", s_names[i]);
    putchar('\n');
    s_nsnap = 0;
}

static void tap_at(float x, float y)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x, .y = y};
    game_post(&e);
    step_sim(0.05f, 0);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.05f, 0);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    game_init();
    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof(line), f)) {
        lineno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || !*p) continue;
        char cmd[32] = "", a[64] = "";
        float f0 = 0, f1 = 0;
        if (sscanf(p, "%31s", cmd) < 1) continue;

        if (!strcmp(cmd, "wait") && sscanf(p, "%*s %f", &f0) == 1) {
            step_sim(f0, 0);
        } else if (!strcmp(cmd, "tilt") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            step_sim(f1, f0);
        } else if (!strcmp(cmd, "tap") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            tap_at(f0, f1);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.05f, 0);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.05f, 0);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.05f, 0);
        } else if (!strcmp(cmd, "ble_link")) {
            host_ble_connect(true);
            step_sim(0.10f, 0);
        } else if (!strcmp(cmd, "auto_rally") && sscanf(p, "%*s %f", &f0) == 1) {
            /* Track ball with P1 so we showcase crisp high-speed rallies & smash! */
            int steps = (int)(f0 * 60.0f);
            game_motion_t m = {0};
            for (int i = 0; i < steps; i++) {
                host_t += 1.0 / 60.0;
                P.p1_x += (P.bx - P.p1_x) * 0.25f;
                game_tick((float)host_t, 1.0f / 60.0f, &m);
            }
        } else if (!strcmp(cmd, "set") && sscanf(p, "%*s %63s %f", a, &f0) == 2) {
            static const char *const KN[SET_COUNT_] = {"mode", "diff", "theme", "sound", "gyro", "p1", "p2", "smash"};
            for (int i = 0; i < SET_COUNT_; i++)
                if (!strcmp(a, KN[i])) game_post_simple(EV_SET, i, (int)f0);
            step_sim(0.05f, 0);
        } else if (!strcmp(cmd, "snap") && sscanf(p, "%*s %63s", a) == 1) {
            snap(a);
        } else if (!strcmp(cmd, "sheet") && sscanf(p, "%*s %63s %f", a, &f0) >= 1) {
            write_sheet(a, f0 > 0 ? (int)f0 : 3);
        } else if (!strcmp(cmd, "status")) {
            char st[320];
            game_status(st, sizeof(st));
            printf("  %s\n", st);
        } else if (!strcmp(cmd, "expect_play")) {
            if (P.st != ST_PLAY) { printf("FAIL L%d: expected ST_PLAY, got %d\n", lineno, P.st); s_fails++; }
        } else if (!strcmp(cmd, "expect_lobby")) {
            if (P.st != ST_LOBBY) { printf("FAIL L%d: expected ST_LOBBY, got %d\n", lineno, P.st); s_fails++; }
        } else if (!strcmp(cmd, "expect_rally_ge") && sscanf(p, "%*s %f", &f0) == 1) {
            if (P.best_match_rally < (int)f0) { printf("FAIL L%d: best_rally=%u < %d\n", lineno, P.best_match_rally, (int)f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_gameover")) {
            if (P.st != ST_GAMEOVER) { printf("FAIL L%d: expected ST_GAMEOVER, got %d\n", lineno, P.st); s_fails++; }
        }
    }
    fclose(f);
    printf("PASSED: %d failures\n", s_fails);
    return s_fails ? 1 : 0;
}
