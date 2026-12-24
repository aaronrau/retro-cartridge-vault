// PC Host Native 464x464 RGB565 Simulator, ASan/UBSan Verifier & Contact-Sheet/Preview Renderer for ACE COURT.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern double host_t;
extern void host_ble_connect(bool as_host);
extern void host_ble_inject(const uint8_t *pkt, size_t len);
extern int  host_ble_tx_count(void);

#define MAX_SNAP 16
static uint16_t s_snaps[MAX_SNAP][LW * LH];
static char     s_names[MAX_SNAP][48];
static int      s_nsnap = 0;
static int      s_fails = 0;

static void step_sim(float secs, float gx_tilt, float gy_tilt)
{
    const float dt = 1.0f / 60.0f;
    int n = (int)ceilf(secs / dt);
    game_motion_t m = {.gx = gx_tilt, .gy = gy_tilt, .gz = 1.0f, .valid = true};
    for (int i = 0; i < n; i++) {
        host_t += dt;
        game_tick((float)host_t, dt, &m);
    }
}

static void render_to(uint16_t *dst)
{
    memset(dst, 0, (size_t)LW * LH * sizeof(uint16_t));
    game_frame_begin();
    for (int ty = 0; ty < NBANDS; ty++) {
        int y0 = ty * BAND_H;
        int y1 = y0 + BAND_H < LH ? y0 + BAND_H : LH;
        band_t B = {dst + y0 * LW, y0, y1};
        game_draw(&B);
    }
}

static void snap(const char *name)
{
    if (s_nsnap >= MAX_SNAP) return;
    render_to(s_snaps[s_nsnap]);
    snprintf(s_names[s_nsnap], sizeof(s_names[0]), "%.47s", name);
    s_nsnap++;
}

static void write_preview_464(const char *file)
{
    uint16_t *fb = malloc((size_t)LW * LH * sizeof(uint16_t));
    render_to(fb);
    uint8_t *rgb = calloc((size_t)LW * LH * 3, 1);
    for (int i = 0; i < LW * LH; i++) {
        uint16_t c565 = fb[i];
        rgb[i * 3 + 0] = (uint8_t)(((c565 >> 11) & 31) * 255 / 31);
        rgb[i * 3 + 1] = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
        rgb[i * 3 + 2] = (uint8_t)((c565 & 31) * 255 / 31);
    }
    char path[160];
    snprintf(path, sizeof(path), "out/%s", file);
    png_write(path, rgb, LW, LH);
    free(rgb);
    free(fb);
    printf("preview %s (%dx%d native)\n", path, LW, LH);
}

static void write_sheet(const char *file, int cols)
{
    if (!s_nsnap) return;
    if (cols < 1) cols = 3;
    int rows = (s_nsnap + cols - 1) / cols;
    int gap = 10;
    int W_px = cols * LW + (cols + 1) * gap;
    int H_px = rows * LH + (rows + 1) * gap;
    uint8_t *rgb = calloc((size_t)W_px * H_px * 3, 1);
    for (int y = 0; y < H_px; y++)
        for (int x = 0; x < W_px; x++) {
            rgb[(y * W_px + x) * 3 + 0] = 14;
            rgb[(y * W_px + x) * 3 + 1] = 18;
            rgb[(y * W_px + x) * 3 + 2] = 26;
        }
    for (int i = 0; i < s_nsnap; i++) {
        int ox = gap + (i % cols) * (LW + gap);
        int oy = gap + (i / cols) * (LH + gap);
        for (int y = 0; y < LH; y++) {
            for (int x = 0; x < LW; x++) {
                uint16_t c565 = s_snaps[i][y * LW + x];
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
    printf("sheet %s (%dx%d):", path, W_px, H_px);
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

static void swipe(float x0, float y0, float x1, float y1)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x0, .y = y0};
    game_post(&e);
    step_sim(0.04f, 0, 0);
    e.type = EV_TOUCH_MOVE;
    e.x = x1; e.y = y1;
    game_post(&e);
    step_sim(0.04f, 0, 0);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.04f, 0, 0);
}

static void wr16(uint8_t *p, int16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)((v >> 8) & 0xFF); }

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
        float f0 = 0, f1 = 0, f2 = 0, f3 = 0;
        if (sscanf(p, "%31s", cmd) < 1) continue;

        if (!strcmp(cmd, "wait") && sscanf(p, "%*s %f", &f0) == 1) {
            step_sim(f0, 0, 0);
        } else if (!strcmp(cmd, "tap") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            tap_at(f0, f1);
        } else if (!strcmp(cmd, "swipe") && sscanf(p, "%*s %f %f %f %f", &f0, &f1, &f2, &f3) == 4) {
            swipe(f0, f1, f2, f3);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.05f, 0, 0);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.05f, 0, 0);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.05f, 0, 0);
        } else if (!strcmp(cmd, "auto_rally") && sscanf(p, "%*s %f", &f0) == 1) {
            /* Test PURE horizontal movement + automatic return (no manual BOOT hits during rally!) */
            int steps = (int)(f0 * 60.0f);
            game_motion_t m = {0};
            for (int i = 0; i < steps; i++) {
                host_t += 1.0 / 60.0;
                if (A.st == ST_PLAY && A.ph == PH_SERVE_WAIT && A.server == 0) {
                    game_post_simple(EV_BOOT_DOWN, 0, 0);
                } else if (A.st == ST_PLAY && A.ph == PH_RALLY) {
                    if (A.ball.vy > 0.0f) {
                        A.p[0].tx = A.ball.land_valid ? A.ball.land_x : A.ball.x;
                    } else {
                        A.p[0].tx = 0.0f;
                    }
                }
                game_tick((float)host_t, 1.0f / 60.0f, &m);
            }
        } else if (!strcmp(cmd, "ble_guest_test")) {
            host_ble_connect(false);
            uint8_t st[4] = {2, COURT_NIGHT, CHAR_BRUNO, 2};
            host_ble_inject(st, sizeof(st));
            step_sim(0.05f, 0, 0);
            uint8_t sp[20] = {0};
            sp[0] = 1;
            wr16(sp + 1,  (int16_t)( 0.32f * 512.0f));
            wr16(sp + 3,  (int16_t)(-0.38f * 512.0f));
            wr16(sp + 5,  (int16_t)( 0.24f * 512.0f));
            wr16(sp + 7,  (int16_t)(-0.40f * 128.0f));
            wr16(sp + 9,  (int16_t)(-1.20f * 128.0f));
            wr16(sp + 11, (int16_t)( 0.30f * 128.0f));
            sp[13] = (uint8_t)(int8_t)(28);
            sp[14] = (uint8_t)(int8_t)(86);
            sp[15] = (uint8_t)(1u | (2u << 4));
            sp[16] = (uint8_t)(0u | (1u << 2) | (PH_RALLY << 4) | (0u << 6));
            sp[17] = (uint8_t)(SHOT_SMASH | 8u | 64u);
            sp[18] = SFX_SMASH;
            sp[19] = 5;
            host_ble_inject(sp, sizeof(sp));
            step_sim(0.10f, 0, 0);
            if (A.ball.x > -0.20f || A.ball.y < 0.25f || A.p[0].games != 1 || A.p[0].pts != 2 || A.rally != 5) {
                printf("FAIL L%d: BLE guest mirror mismatch bx=%.2f by=%.2f g=%u-%u pts=%u-%u rally=%u\n",
                       lineno, A.ball.x, A.ball.y, A.p[0].games, A.p[1].games, A.p[0].pts, A.p[1].pts, A.rally);
                s_fails++;
            }
            if (host_ble_tx_count() < 1) {
                printf("FAIL L%d: BLE guest did not transmit input packet\n", lineno);
                s_fails++;
            }
        } else if (!strcmp(cmd, "set") && sscanf(p, "%*s %63s %f", a, &f0) == 2) {
            static const char *const KN[SET_COUNT_] = {"mode", "court", "diff", "char", "sound", "gyro", "point"};
            for (int i = 0; i < SET_COUNT_; i++)
                if (!strcmp(a, KN[i])) game_post_simple(EV_SET, i, (int)f0);
            step_sim(0.05f, 0, 0);
        } else if (!strcmp(cmd, "snap") && sscanf(p, "%*s %63s", a) == 1) {
            snap(a);
        } else if (!strcmp(cmd, "preview") && sscanf(p, "%*s %63s", a) == 1) {
            write_preview_464(a);
        } else if (!strcmp(cmd, "sheet") && sscanf(p, "%*s %63s %f", a, &f0) >= 1) {
            write_sheet(a, f0 > 0 ? (int)f0 : 3);
        } else if (!strcmp(cmd, "status")) {
            char st[320];
            game_status(st, sizeof(st));
            printf("  %s\n", st);
        } else if (!strcmp(cmd, "expect_st") && sscanf(p, "%*s %f", &f0) == 1) {
            if ((int)A.st != (int)f0) { printf("FAIL L%d: expected st=%d, got %d\n", lineno, (int)f0, (int)A.st); s_fails++; }
        } else if (!strcmp(cmd, "expect_court") && sscanf(p, "%*s %f", &f0) == 1) {
            if ((int)A.court != (int)f0) { printf("FAIL L%d: expected court=%d, got %d\n", lineno, (int)f0, (int)A.court); s_fails++; }
        } else if (!strcmp(cmd, "expect_rally_ge") && sscanf(p, "%*s %f", &f0) == 1) {
            if (A.max_rally < (int)f0 && A.rally < (int)f0) {
                printf("FAIL L%d: max_rally=%u < %d\n", lineno, A.max_rally, (int)f0); s_fails++;
            }
        } else if (!strcmp(cmd, "expect_cups_ge") && sscanf(p, "%*s %f", &f0) == 1) {
            if (A.save.cups_won < (int)f0) {
                printf("FAIL L%d: cups_won=%u < %d\n", lineno, A.save.cups_won, (int)f0); s_fails++;
            }
        }
    }
    fclose(f);
    printf("PASSED: %d failures\n", s_fails);
    return s_fails ? 1 : 0;
}
