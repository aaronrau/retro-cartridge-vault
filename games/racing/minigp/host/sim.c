// Scripted PC simulator for Mini GP: executes scenarios, checks assertions, and renders PNG sheets.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "host.h"
#include "png.h"

#define MAX_SNAP 24

static uint8_t s_snaps[MAX_SNAP][LW * LH];
static char s_names[MAX_SNAP][64];
static int s_nsnap;
static int s_fails;

static game_motion_t s_mot;

static void step_sim(float secs)
{
    const float dt = 1.0f / 60.0f;
    int n = (int)ceilf(secs / dt);
    for (int i = 0; i < n; i++) {
        host_t += dt;
        game_tick((float)host_t, dt, &s_mot);
    }
}

static void render_to(uint8_t *dst)
{
    uint8_t band[LWP * TILE];
    game_frame_begin();
    for (int ty = 0; ty < (LH + TILE - 1) / TILE; ty++) {
        int y0 = ty * TILE, y1 = gfx_mini(LH, y0 + TILE);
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
    snprintf(s_names[s_nsnap], sizeof(s_names[0]), "%s", name);
    s_nsnap++;
}

static void write_sheet(const char *file, int cols)
{
    if (!s_nsnap) return;
    if (cols < 1) cols = 4;
    int rows = (s_nsnap + cols - 1) / cols;
    int sc = 2, gap = 4;
    int tw = LW * sc, th = LH * sc;
    int W_px = cols * tw + (cols - 1) * gap;
    int H_px = rows * th + (rows - 1) * gap;
    uint8_t *rgb = calloc((size_t)W_px * H_px * 3, 1);
    for (int y = 0; y < H_px; y++)
        for (int x = 0; x < W_px; x++) {
            rgb[(y * W_px + x) * 3 + 0] = 28;
            rgb[(y * W_px + x) * 3 + 1] = 30;
            rgb[(y * W_px + x) * 3 + 2] = 38;
        }
    for (int i = 0; i < s_nsnap; i++) {
        int cx = (i % cols) * (tw + gap);
        int cy = (i / cols) * (th + gap);
        for (int y = 0; y < LH; y++) {
            for (int x = 0; x < LW; x++) {
                uint16_t c565 = gfx_palette[s_snaps[i][y * LW + x]];
                uint8_t r = (uint8_t)((c565 >> 11) * 255 / 31);
                uint8_t g = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
                uint8_t b = (uint8_t)((c565 & 31) * 255 / 31);
                for (int dy = 0; dy < sc; dy++)
                    for (int dx = 0; dx < sc; dx++) {
                        int ox = cx + x * sc + dx, oy = cy + y * sc + dy;
                        uint8_t *o = rgb + (oy * W_px + ox) * 3;
                        o[0] = r; o[1] = g; o[2] = b;
                    }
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
}

static void tap_at(float x, float y)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x, .y = y};
    game_post(&e);
    step_sim(0.06f);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.06f);
}

static double field_val(const char *k)
{
    if (!strcmp(k, "mode")) return W.mode;
    if (!strcmp(k, "menu")) return W.menu;
    if (!strcmp(k, "kart")) return W.my_kart;
    if (!strcmp(k, "course")) return W.course;
    if (!strcmp(k, "rph")) return W.rphase;
    if (!strcmp(k, "lap")) return W.karts[0].lap;
    if (!strcmp(k, "rank")) return W.karts[0].rank;
    if (!strcmp(k, "nkarts")) return W.nkarts;
    if (!strcmp(k, "item")) return W.karts[0].item;
    if (!strcmp(k, "boost")) return W.karts[0].boost_t;
    if (!strcmp(k, "star")) return W.karts[0].star_t;
    if (!strcmp(k, "spin")) return W.karts[0].spin_t;
    if (!strcmp(k, "cup")) return W.cup_mode ? 1 : 0;
    if (!strcmp(k, "cuprace")) return W.cup_race;
    if (!strcmp(k, "mpstate")) return W.mp.state;
    if (!strcmp(k, "mplinked")) return W.mp.linked ? 1 : 0;
    if (!strcmp(k, "mpp2")) return W.mp.peer_valid ? 1 : 0;
    if (!strcmp(k, "mptx")) return host_mp_tx_count();
    if (!strcmp(k, "mpbumps")) return W.mp.bumps_rx;
    if (!strcmp(k, "mpitems")) return W.mp.items_rx;
    if (!strcmp(k, "spd")) return sqrtf(W.karts[0].vx * W.karts[0].vx + W.karts[0].vy * W.karts[0].vy);
    if (!strcmp(k, "steer")) return W.steer;
    if (!strcmp(k, "wheel")) return W.wheel * 57.2958f;
    return -9999.0;
}

static void check_expect(const char *k, const char *op, double rhs, int lineno)
{
    double v = field_val(k);
    bool ok = false;
    if (!strcmp(op, "==")) ok = fabs(v - rhs) < 1e-4;
    else if (!strcmp(op, "!=")) ok = fabs(v - rhs) >= 1e-4;
    else if (!strcmp(op, ">"))  ok = v > rhs;
    else if (!strcmp(op, ">=")) ok = v >= rhs;
    else if (!strcmp(op, "<"))  ok = v < rhs;
    else if (!strcmp(op, "<=")) ok = v <= rhs;
    if (!ok) {
        fprintf(stderr, "FAIL line %d: expect %s (%.2f) %s %.2f\n", lineno, k, v, op, rhs);
        s_fails++;
    }
}

static uint8_t s_ev_id = 1;

static void inject_peer_state(float x, float y, float vx, float vy, float a, int kart, int flags, int lap, int wp)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    p[1] = 1;
    uint16_t qx = (uint16_t)clampf(x * 16.0f, 0, 65535.0f);
    uint16_t qy = (uint16_t)clampf(y * 16.0f, 0, 65535.0f);
    int16_t qvx = (int16_t)(vx * 16.0f), qvy = (int16_t)(vy * 16.0f), qa = (int16_t)(a * 10000.0f);
    p[2] = qx & 0xFF; p[3] = qx >> 8;
    p[4] = qy & 0xFF; p[5] = qy >> 8;
    p[6] = (uint16_t)qvx & 0xFF; p[7] = (uint16_t)qvx >> 8;
    p[8] = (uint16_t)qvy & 0xFF; p[9] = (uint16_t)qvy >> 8;
    p[10] = (uint16_t)qa & 0xFF; p[11] = (uint16_t)qa >> 8;
    p[12] = (uint8_t)kart;
    p[13] = (uint8_t)flags;
    p[14] = (uint8_t)lap;
    p[15] = (uint8_t)wp;
    p[17] = W.mp.round_id;
    host_mp_inject(p, sizeof(p));
}

static void inject_peer_ev(uint8_t ev_type, uint8_t arg0, int16_t a16, int16_t b16)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
    p[1] = s_ev_id++;
    p[2] = ev_type;
    p[3] = arg0;
    p[4] = (uint16_t)a16 & 0xFF; p[5] = (uint16_t)a16 >> 8;
    p[6] = (uint16_t)b16 & 0xFF; p[7] = (uint16_t)b16 >> 8;
    p[8] = W.mp.round_id;
    host_mp_inject(p, sizeof(p));
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    host_t = 0;
    host_mp_reset();
    host_seed(42);
    game_init();

    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof(line), f)) {
        lineno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == 0) continue;
        char cmd[32] = "", a[64] = "", b[64] = "";
        float f0 = 0, f1 = 0, f2 = 0;
        int n = sscanf(p, "%31s", cmd);
        if (n < 1) continue;

        if (!strcmp(cmd, "seed") && sscanf(p, "%*s %f", &f0) == 1) {
            host_seed((uint32_t)f0);
            game_init();
        } else if (!strcmp(cmd, "gyro") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            /* Simulate twisting the watch flat with gyro wz (rad/s) for f1 seconds */
            s_mot.valid = true;
            s_mot.gx = 0.0f; s_mot.gy = 0.0f; s_mot.gz = 1.0f;
            s_mot.wz = f0;
            step_sim(f1);
            s_mot.wz = 0.0f;
        } else if (!strcmp(cmd, "wait") && sscanf(p, "%*s %f", &f0) == 1) {
            step_sim(f0);
        } else if (!strcmp(cmd, "tap") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            tap_at(f0, f1);
        } else if (!strcmp(cmd, "big") && sscanf(p, "%*s %f", &f0) == 1) {
            tap_at(LC, BIG_Y0 + f0 * BIG_DY + 7);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.06f);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.06f);
        } else if (!strcmp(cmd, "boothold") && sscanf(p, "%*s %f", &f0) == 1) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(f0);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.06f);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.1f);
        } else if (!strcmp(cmd, "set") && sscanf(p, "%*s %31s %f", a, &f0) == 2) {
            static const char *const SN[SET_COUNT_] = {"kart", "course", "item", "steer", "sound", "npcs", "auto", "lap"};
            for (int i = 0; i < SET_COUNT_; i++)
                if (!strcmp(a, SN[i])) { game_post_simple(EV_SET, i, (int)f0); break; }
            step_sim(0.05f);
        } else if (!strcmp(cmd, "snap") && sscanf(p, "%*s %63s", a) == 1) {
            snap(a);
        } else if (!strcmp(cmd, "sheet") && sscanf(p, "%*s %63s %f", a, &f0) >= 1) {
            write_sheet(a, f0 > 0 ? (int)f0 : 4);
        } else if (!strcmp(cmd, "expect") && sscanf(p, "%*s %63s %63s %f", a, b, &f0) == 3) {
            check_expect(a, b, f0, lineno);
        } else if (!strcmp(cmd, "status")) {
            char st[320];
            game_status(st, sizeof(st));
            printf("[%7.2f] %s\n", host_t, st);
        } else if (!strcmp(cmd, "race_to_finish") && sscanf(p, "%*s %f", &f0) == 1) {
            float limit = f0;
            while (limit > 0 && W.mode == MODE_RACE) {
                step_sim(0.2f);
                limit -= 0.2f;
            }
        } else if (!strcmp(cmd, "mp")) {
            if (sscanf(p, "%*s %31s", a) == 1) {
                if (!strcmp(a, "link")) {
                    int rssi = -54, host = 1;
                    sscanf(p, "%*s %*s %d %d", &rssi, &host);
                    host_mp_link(host != 0, rssi);
                    step_sim(0.15f);
                } else if (!strcmp(a, "unlink")) {
                    host_mp_unlink();
                    step_sim(0.15f);
                } else if (!strcmp(a, "start")) {
                    int c = -1;
                    sscanf(p, "%*s %*s %d", &c);
                    game_post_simple(EV_MP, MP_CMD_START, c);
                    step_sim(0.15f);
                } else if (!strcmp(a, "cup")) {
                    game_post_simple(EV_MP, MP_CMD_CUP, 0);
                    step_sim(0.15f);
                } else if (!strcmp(a, "peer_beside")) {
                    float offx = 18, offy = 10;
                    sscanf(p, "%*s %*s %f %f", &offx, &offy);
                    const kart_t *me = &W.karts[0];
                    inject_peer_state(me->x + offx, me->y + offy, me->vx, me->vy, me->a, KART_APEX, MPF_BOOST, me->lap, me->wp);
                    step_sim(0.15f);
                } else if (!strcmp(a, "peer_rocket")) {
                    const kart_t *me = &W.karts[0];
                    inject_peer_ev(MPEV_ROCKET, 0, (int16_t)((me->x - 30) * 8), (int16_t)(me->y * 8));
                    step_sim(0.12f);
                } else if (!strcmp(a, "peer_oil")) {
                    const kart_t *me = &W.karts[0];
                    inject_peer_ev(MPEV_OIL, 0, (int16_t)((me->x + 24) * 8), (int16_t)(me->y * 8));
                    step_sim(0.12f);
                } else if (!strcmp(a, "peer_zap")) {
                    inject_peer_ev(MPEV_ZAP, 0, 0, 0);
                    step_sim(0.12f);
                } else if (!strcmp(a, "peer_bump")) {
                    inject_peer_ev(MPEV_BUMP, 1, 800, 0);
                    step_sim(0.12f);
                } else if (!strcmp(a, "guest_start")) {
                    uint8_t sp[MP_PKT_LEN];
                    memset(sp, 0, sizeof(sp));
                    sp[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_START);
                    sp[1] = 7;
                    sp[2] = COURSE_FROST;
                    sp[3] = 3; /* cup + npcs */
                    sp[4] = 0;
                    sp[5] = 0x34; sp[6] = 0x12;
                    sp[7] = KART_DRIFT;
                    host_mp_inject(sp, sizeof(sp));
                    step_sim(0.15f);
                }
            }
        }
        (void)f2;
    }
    fclose(f);
    printf("%s: %d failures\n", s_fails ? "FAILED" : "PASSED", s_fails);
    return s_fails ? 1 : 0;
}
