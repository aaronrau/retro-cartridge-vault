// PC Host 232x232 Simulator, Preview Exporter & Contact-Sheet Renderer for BOMB BLITZ (ASan/UBSan).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern double host_t;
extern void   host_ble_connect(bool as_host);
extern void   host_ble_inject(const uint8_t *data, size_t len);
extern int    host_ble_tx_count(void);

#define MAX_SNAP 16
static uint8_t  s_snaps[MAX_SNAP][LW * LH];
static uint16_t s_pals[MAX_SNAP][256];
static char     s_names[MAX_SNAP][48];
static int      s_nsnap = 0;
static int      s_fails = 0;

static void step_sim(float secs, float gx, float gy)
{
    const float dt = 1.0f / 60.0f;
    int n = (int)ceilf(secs / dt);
    game_motion_t m = {.gx = gx, .gy = gy, .gz = 1.0f, .valid = true};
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
    memcpy(s_pals[s_nsnap], bblz_palette, sizeof(s_pals[0]));
    snprintf(s_names[s_nsnap], sizeof(s_names[0]), "%.47s", name);
    s_nsnap++;
}

static void write_preview_464(const char *path)
{
    uint8_t fb[LW * LH];
    render_to(fb);
    const int W = LW * 2, H = LH * 2;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint16_t c565 = bblz_palette[fb[y * LW + x]];
            uint8_t r = (uint8_t)(((c565 >> 11) & 31) * 255 / 31);
            uint8_t g = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
            uint8_t b = (uint8_t)((c565 & 31) * 255 / 31);
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    uint8_t *o = rgb + ((y * 2 + dy) * W + (x * 2 + dx)) * 3;
                    o[0] = r; o[1] = g; o[2] = b;
                }
            }
        }
    }
    png_write(path, rgb, W, H);
    free(rgb);
    printf("preview %s (%dx%d)\n", path, W, H);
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
            rgb[(y * W_px + x) * 3 + 0] = 12;
            rgb[(y * W_px + x) * 3 + 1] = 16;
            rgb[(y * W_px + x) * 3 + 2] = 30;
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
    step_sim(0.05f, 0, 0);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.05f, 0, 0);
}

static void drag_move(float x0, float y0, float x1, float y1, float secs)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x0, .y = y0};
    game_post(&e);
    step_sim(0.03f, 0, 0);
    e.type = EV_TOUCH_MOVE; e.x = x1; e.y = y1;
    game_post(&e);
    step_sim(secs, 0, 0);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.03f, 0, 0);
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
        char cmd[32] = "", a[96] = "";
        float f0 = 0, f1 = 0, f2 = 0, f3 = 0, f4 = 0;
        if (sscanf(p, "%31s", cmd) < 1) continue;

        if (!strcmp(cmd, "wait") && sscanf(p, "%*s %f", &f0) == 1) {
            step_sim(f0, 0, 0);
        } else if (!strcmp(cmd, "tilt") && sscanf(p, "%*s %f %f %f", &f0, &f1, &f2) == 3) {
            step_sim(f2, f0, f1);
        } else if (!strcmp(cmd, "tap") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            tap_at(f0, f1);
        } else if (!strcmp(cmd, "drag") && sscanf(p, "%*s %f %f %f %f %f", &f0, &f1, &f2, &f3, &f4) == 5) {
            drag_move(f0, f1, f2, f3, f4);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.05f, 0, 0);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.03f, 0, 0);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.05f, 0, 0);
        } else if (!strcmp(cmd, "ble_link")) {
            host_ble_connect(true);
            step_sim(0.10f, 0, 0);
        } else if (!strcmp(cmd, "ble_link_guest")) {
            host_ble_connect(false);
            step_sim(0.05f, 0, 0);
            /* Host sends PKT_START (seed=0x12345678, mode=MODE_BLE_VS, theme=3, duel=1, round=1) */
            uint8_t pkt[9] = {2, 0x78, 0x56, 0x34, 0x12, MODE_BLE_VS, 3, 1, 1};
            host_ble_inject(pkt, sizeof(pkt));
            step_sim(0.10f, 0, 0);
        } else if (!strcmp(cmd, "ble_peer_round_end") && sscanf(p, "%*s %f", &f0) == 1) {
            uint8_t pkt[6] = {8, (uint8_t)(int8_t)f0, 0, 1, 0, 0};
            host_ble_inject(pkt, sizeof(pkt));
            step_sim(0.10f, 0, 0);
        } else if (!strcmp(cmd, "expect_local_idx") && sscanf(p, "%*s %f", &f0) == 1) {
            if (G.local_idx != (uint8_t)f0) { printf("FAIL L%d: local_idx=%d != %d\n", lineno, G.local_idx, (int)f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_round_end")) {
            if (G.st != ST_ROUND_END) { printf("FAIL L%d: expected ST_ROUND_END, got %d\n", lineno, G.st); s_fails++; }
        } else if (!strcmp(cmd, "ble_peer_bomb") && sscanf(p, "%*s %f %f %f", &f0, &f1, &f2) == 3) {
            uint8_t pkt[5] = {4, (uint8_t)f0, (uint8_t)f1, (uint8_t)f2, 3};
            host_ble_inject(pkt, sizeof(pkt));
            step_sim(0.05f, 0, 0);
        } else if (!strcmp(cmd, "ble_peer_move") && sscanf(p, "%*s %f %f %f", &f0, &f1, &f2) == 3) {
            int16_t qx = (int16_t)(f1 * 256.0f);
            int16_t qy = (int16_t)(f2 * 256.0f);
            uint8_t pkt[14] = {1, (uint8_t)f0, (uint8_t)(qx & 0xFF), (uint8_t)((qx >> 8) & 0xFF),
                               (uint8_t)(qy & 0xFF), (uint8_t)((qy >> 8) & 0xFF),
                               4 | 8 | 16, (2 & 0xF) | (3 << 4), 1, 1, 0, 0, 0, 0};
            host_ble_inject(pkt, sizeof(pkt));
            step_sim(0.20f, 0, 0);
        } else if (!strcmp(cmd, "set") && sscanf(p, "%*s %95s %f", a, &f0) == 2) {
            static const char *const KN[SET_COUNT_] = {
                "mode", "theme", "duel", "stage", "sound", "gyro", "hurry", "powerup"
            };
            for (int i = 0; i < SET_COUNT_; i++)
                if (!strcmp(a, KN[i])) game_post_simple(EV_SET, i, (int)f0);
            step_sim(0.05f, 0, 0);
        } else if (!strcmp(cmd, "force_win") && sscanf(p, "%*s %f", &f0) == 1) {
            int w = (int)f0;
            G.b[w].wins = WINS_TO_CUP - 1;
            for (int i = 0; i < MAX_BOMBERS; i++) if (i != w) G.b[i].alive = false;
            step_sim(2.6f, 0, 0);
        } else if (!strcmp(cmd, "spawn_pup") && sscanf(p, "%*s %f %f %f", &f0, &f1, &f2) == 3) {
            int gx = (int)f0, gy = (int)f1, k = (int)f2;
            if (gx > 0 && gx < GW - 1 && gy > 0 && gy < GH - 1) {
                G.tile[gy][gx] = T_EMPTY;
                G.pup[gy][gx] = (uint8_t)k;
            }
        } else if (!strcmp(cmd, "snap") && sscanf(p, "%*s %95s", a) == 1) {
            snap(a);
        } else if (!strcmp(cmd, "preview") && sscanf(p, "%*s %95s", a) == 1) {
            write_preview_464(a);
        } else if (!strcmp(cmd, "sheet") && sscanf(p, "%*s %95s %f", a, &f0) >= 1) {
            write_sheet(a, f0 > 0 ? (int)f0 : 3);
        } else if (!strcmp(cmd, "status")) {
            char st[320];
            game_status(st, sizeof(st));
            printf("  %s\n", st);
        } else if (!strcmp(cmd, "expect_play")) {
            if (G.st != ST_PLAY) { printf("FAIL L%d: expected ST_PLAY, got %d\n", lineno, G.st); s_fails++; }
        } else if (!strcmp(cmd, "expect_lobby")) {
            if (G.st != ST_LOBBY) { printf("FAIL L%d: expected ST_LOBBY, got %d\n", lineno, G.st); s_fails++; }
        } else if (!strcmp(cmd, "expect_gameover")) {
            if (G.st != ST_GAMEOVER) { printf("FAIL L%d: expected ST_GAMEOVER, got %d\n", lineno, G.st); s_fails++; }
        } else if (!strcmp(cmd, "expect_bombs_gt") && sscanf(p, "%*s %f", &f0) == 1) {
            int bn = 0;
            for (int i = 0; i < MAX_BOMBS; i++) if (G.bombs[i].active) bn++;
            if (bn <= (int)f0) { printf("FAIL L%d: active bombs=%d <= %d\n", lineno, bn, (int)f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_tx_gt") && sscanf(p, "%*s %f", &f0) == 1) {
            int tx = host_ble_tx_count();
            if (tx <= (int)f0) { printf("FAIL L%d: ble tx=%d <= %d\n", lineno, tx, (int)f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_score_gt") && sscanf(p, "%*s %f", &f0) == 1) {
            uint32_t sc = G.b[G.local_idx].score;
            if (sc <= (uint32_t)f0) { printf("FAIL L%d: score=%lu <= %d\n", lineno, (unsigned long)sc, (int)f0); s_fails++; }
        }
    }
    fclose(f);
    printf("PASSED: %d failures\n", s_fails);
    return s_fails ? 1 : 0;
}
