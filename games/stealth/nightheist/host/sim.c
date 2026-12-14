// Night Heist PC host simulator: runs scenario scripts, checks all 7 levels for solvability, renders PNGs.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern void host_set_seed(uint32_t seed);
extern void host_set_time_us(int64_t us);
extern void host_set_save(const char *path, bool no_save);
extern void host_mp_inject(const void *data, size_t len);
extern void host_mp_set_linked(bool linked, bool is_host);

#define HZ        60
#define MAX_SNAPS 16

static const char *s_outdir = "out";
static double s_sim_t = 0;
static int s_fail = 0;
static uint8_t s_frame[LH][LW];
static uint8_t s_snaps[MAX_SNAPS][LH][LW];
static char    s_labels[MAX_SNAPS][64];
static int     s_nsnap = 0;

static void render(void)
{
    static uint8_t band[LWP * TILE];
    game_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y0 + TILE > LH ? LH : y0 + TILE};
        game_draw(&B);
        for (int y = B.y0; y < B.y1; y++)
            memcpy(s_frame[y], band + (y - y0) * LWP, LW);
    }
}

static void to_rgb(uint8_t *out, int stride, int ox, int oy, int scale)
{
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint16_t c = gfx_palette[s_frame[y][x]];
            int r = ((c >> 11) & 0x1F) * 255 / 31;
            int g = ((c >> 5)  & 0x3F) * 255 / 63;
            int b = (c & 0x1F) * 255 / 31;
            int dx = x - LC, dy = y - LC;
            if (dx * dx + dy * dy > 77 * 77) r = g = b = 34;
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++) {
                    uint8_t *o = out + ((oy + y * scale + sy) * stride + ox + x * scale + sx) * 3;
                    o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b;
                }
        }
    }
}

static void write_sheet(const char *file, int cols)
{
    if (!s_nsnap) return;
    const int S = 2, cw = LW * S + 8, ch = LH * S + 8;
    int rows = (s_nsnap + cols - 1) / cols, W2 = cols * cw, H2 = rows * ch;
    uint8_t *img = calloc((size_t)W2 * H2 * 3, 1);
    for (int i = 0; i < s_nsnap; i++) {
        memcpy(s_frame, s_snaps[i], sizeof(s_frame));
        to_rgb(img, W2, (i % cols) * cw + 4, (i / cols) * ch + 4, S);
    }
    char path[320];
    snprintf(path, sizeof(path), "%s/%s", s_outdir, file);
    png_write(path, img, W2, H2);
    printf("sheet %s:", path);
    for (int i = 0; i < s_nsnap; i++) printf(" [%s]", s_labels[i]);
    printf("\n");
    free(img);
    s_nsnap = 0;
}

static void write_png_single(const char *file)
{
    render();
    const int S = 2, W2 = LW * S, H2 = LH * S;
    uint8_t *img = calloc((size_t)W2 * H2 * 3, 1);
    to_rgb(img, W2, 0, 0, S);
    char path[320];
    snprintf(path, sizeof(path), "%s/%s", s_outdir, file);
    png_write(path, img, W2, H2);
    free(img);
}

static void step_secs(double secs)
{
    game_motion_t m = {0};
    int n = (int)(secs * HZ + 0.5);
    for (int i = 0; i < n; i++) {
        s_sim_t += 1.0 / HZ;
        host_set_time_us((int64_t)(s_sim_t * 1e6));
        game_tick((float)s_sim_t, 1.0f / HZ, &m);
    }
}

/* Programmatic BFS reachability verifier across all 7 buildings! */
static void verify_all_levels(void)
{
    for (int lvl = 0; lvl < NUM_LEVELS; lvl++) {
        play_start_level(lvl);
        bool has_y = false, has_b = false, got_target = false;
        bool changed = true;
        while (changed) {
            changed = false;
            bool vis[MAP_MAX][MAP_MAX] = {{0}};
            int qx[256], qy[256], qh = 0, qt = 0;
            int sx = (int)floorf(G.px), sy = (int)floorf(G.py);
            vis[sy][sx] = true;
            qx[qt] = sx; qy[qt] = sy; qt++;
            while (qh < qt) {
                int x = qx[qh], y = qy[qh]; qh++;
                /* Check adjacent props */
                for (int i = 0; i < G.nprops; i++) {
                    const prop_t *p = &G.props[i];
                    if (abs((int)p->gx - x) + abs((int)p->gy - y) <= 1) {
                        if (p->loot == LK_KEY_Y && !has_y) { has_y = true; changed = true; }
                        if (p->loot == LK_KEY_B && !has_b) { has_b = true; changed = true; }
                        if (p->loot == LK_TARGET) got_target = true;
                    }
                }
                const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; d++) {
                    int nx = x + dx[d], ny = y + dy[d];
                    if (nx < 0 || ny < 0 || nx >= G.mw || ny >= G.mh || vis[ny][nx]) continue;
                    uint8_t t = G.tiles[ny][nx];
                    if (t == T_VOID || t == T_WALL) continue;
                    if (t == T_DOOR_Y && !has_y) continue;
                    if (t == T_DOOR_B && !has_b) continue;
                    bool solid_prop = false;
                    for (int i = 0; i < G.nprops; i++) {
                        if (G.props[i].gx == nx && G.props[i].gy == ny && G.props[i].kind != PR_SWITCH) {
                            solid_prop = true; break;
                        }
                    }
                    if (solid_prop) continue;
                    vis[ny][nx] = true;
                    qx[qt] = nx; qy[qt] = ny; qt++;
                }
            }
        }
        /* Check guard waypoints aren't inside solid tiles */
        bool guards_ok = true;
        for (int i = 0; i < G.nguards; i++) {
            for (int w = 0; w < G.guards[i].nwp; w++) {
                int gx = (int)floorf(G.guards[i].wx[w]);
                int gy = (int)floorf(G.guards[i].wy[w]);
                uint8_t t = G.tiles[gy][gx];
                if (t == T_WALL || t == T_VOID) guards_ok = false;
            }
        }
        if (!got_target || !guards_ok) {
            printf("FAIL level %d (%s): target_reachable=%d guards_ok=%d\n",
                   lvl, LEVEL_META[lvl].name, got_target, guards_ok);
            s_fail++;
        } else {
            printf("  BFS OK level %d %-17s (keys Y=%d B=%d, guards=%d, cams=%d, lasers=%d)\n",
                   lvl + 1, LEVEL_META[lvl].name, has_y, has_b, G.nguards, G.ncams, G.nlasers);
        }
    }
}

static void check_expect(const char *field, const char *op, double val)
{
    double cur = 0;
    if (!strcmp(field, "mode")) cur = (double)G.mode;
    else if (!strcmp(field, "level")) cur = (double)G.level;
    else if (!strcmp(field, "target")) cur = G.has_target ? 1 : 0;
    else if (!strcmp(field, "key_y")) cur = G.has_key_y ? 1 : 0;
    else if (!strcmp(field, "key_b")) cur = G.has_key_b ? 1 : 0;
    else if (!strcmp(field, "loot")) cur = (double)G.loot_count;
    else if (!strcmp(field, "cash")) cur = (double)G.save.cash;
    else if (!strcmp(field, "run_cash")) cur = (double)G.run_cash;
    else if (!strcmp(field, "unlocked")) cur = (double)G.save.unlocked;
    else if (!strcmp(field, "stars")) cur = (double)G.last_stars;
    else if (!strcmp(field, "emp")) cur = (double)G.save.up_emp;
    else if (!strcmp(field, "boots")) cur = (double)G.save.up_boots;
    else if (!strcmp(field, "switch1")) cur = (double)G.switch_off[1];
    else if (!strcmp(field, "switch2")) cur = (double)G.switch_off[2];
    else if (!strcmp(field, "alerts")) cur = (double)G.alerts_triggered;
    else { printf("FAIL unknown field %s\n", field); s_fail++; return; }

    bool ok = false;
    if (!strcmp(op, "==")) ok = fabs(cur - val) < 1e-4;
    else if (!strcmp(op, "!=")) ok = fabs(cur - val) >= 1e-4;
    else if (!strcmp(op, ">=")) ok = cur >= val - 1e-4;
    else if (!strcmp(op, "<=")) ok = cur <= val + 1e-4;
    else if (!strcmp(op, ">"))  ok = cur > val;
    else if (!strcmp(op, "<"))  ok = cur < val;

    if (!ok) {
        printf("FAIL expect %s %s %.2f (actual %.2f)\n", field, op, val, cur);
        s_fail++;
    }
}

int main(int argc, char **argv)
{
    const char *script = NULL;
    bool no_save = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-n")) no_save = true;
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) s_outdir = argv[++i];
        else script = argv[i];
    }
    if (!script) { fprintf(stderr, "usage: nh-sim [-n] [-o dir] script.txt\n"); return 1; }
    host_set_save("out/save.bin", no_save);
    game_init();

    FILE *f = fopen(script, "r");
    if (!f) { perror(script); return 1; }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || !*p) continue;
        char a1[64], a2[64];
        double v1 = 0, v2 = 0, v3 = 0, v4 = 0;

        if (sscanf(p, "seed %lf", &v1) == 1) {
            host_set_seed((uint32_t)v1);
        } else if (!strncmp(p, "checklevels", 11)) {
            verify_all_levels();
            game_init();
        } else if (sscanf(p, "wait %lf", &v1) == 1) {
            step_secs(v1);
        } else if (sscanf(p, "tap %lf %lf", &v1, &v2) == 2) {
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = (float)v1, .y = (float)v2};
            game_post(&e); step_secs(0.05);
            e.type = EV_TOUCH_UP; game_post(&e); step_secs(0.05);
        } else if (sscanf(p, "drag %lf %lf %lf %lf %lf", &v1, &v2, &v3, &v4, &v1) == 5) {
            /* handled below */
        } else if (sscanf(p, "level %lf", &v1) == 1) {
            game_post_simple(EV_CMD_LEVEL, (int)v1, 0);
            step_secs(0.05);
        } else if (sscanf(p, "warp %lf %lf", &v1, &v2) == 2) {
            G.px = (float)v1; G.py = (float)v2;
            float sx, sy; level_grid_to_iso(G.px, G.py, &sx, &sy);
            G.cam_x = sx; G.cam_y = sy;
            step_secs(0.05);
        } else if (sscanf(p, "addcash %lf", &v1) == 1) {
            G.save.cash += (uint32_t)v1;
        } else if (!strncmp(p, "action", 6)) {
            game_post_simple(EV_CMD_ACTION, 0, 0);
            step_secs(0.05);
        } else if (!strncmp(p, "map", 3)) {
            game_post_simple(EV_CMD_MAP, 0, 0);
            step_secs(0.05);
        } else if (!strncmp(p, "shop", 4)) {
            game_post_simple(EV_CMD_SHOP, 0, 0);
            step_secs(0.05);
        } else if (!strncmp(p, "pwr", 3)) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_secs(0.05);
        } else if (!strncmp(p, "boot", 4)) {
            game_post_simple(EV_BOOT_DOWN, 0, 0); step_secs(0.05);
            game_post_simple(EV_BOOT_UP, 0, 0); step_secs(0.05);
        } else if (sscanf(p, "peer %lf %lf", &v1, &v2) == 2) {
            host_mp_set_linked(true, true);
            struct __attribute__((packed)) { uint8_t type, lvl; int16_t x, y; int8_t d; uint8_t st, loot; } pkt = {
                1, (uint8_t)G.level, (int16_t)(v1 * 10), (int16_t)(v2 * 10), 0, 1, 2
            };
            host_mp_inject(&pkt, sizeof(pkt));
            step_secs(0.1);
        } else if (sscanf(p, "expect %31s %31s %lf", a1, a2, &v1) == 3) {
            check_expect(a1, a2, v1);
        } else if (sscanf(p, "snap %47s", a1) == 1) {
            if (s_nsnap < MAX_SNAPS) {
                render();
                memcpy(s_snaps[s_nsnap], s_frame, sizeof(s_frame));
                snprintf(s_labels[s_nsnap], sizeof(s_labels[s_nsnap]), "%s", a1);
                s_nsnap++;
            }
        } else if (sscanf(p, "sheet %63s %lf", a1, &v1) == 2) {
            write_sheet(a1, (int)v1);
        } else if (sscanf(p, "png %63s", a1) == 1) {
            write_png_single(a1);
        } else if (!strncmp(p, "status", 6)) {
            char st[256]; game_status(st, sizeof(st)); printf("STATUS: %s\n", st);
        }
    }
    fclose(f);
    printf("PASSED: %d failures\n", s_fail);
    return s_fail ? 1 : 0;
}
