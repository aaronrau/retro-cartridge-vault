// Isekai Hero! PC host simulator: plays through all 12 episodes, gags & screens under ASan/UBSan.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern void host_set_seed(uint32_t seed);
extern void host_set_time_us(int64_t us);
extern void host_set_save(const char *path, bool no_save);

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
    for (int y = 0; y < LH; y++)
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

static void check_expect(const char *field, const char *op, double val)
{
    double cur = 0;
    if (!strcmp(field, "mode")) cur = (double)G.mode;
    else if (!strcmp(field, "ep")) cur = (double)G.ep;
    else if (!strcmp(field, "phase")) cur = (double)G.phase;
    else if (!strcmp(field, "beat")) cur = (double)G.beat;
    else if (!strcmp(field, "hearts")) cur = (double)G.hearts;
    else if (!strcmp(field, "score")) cur = (double)G.score;
    else if (!strcmp(field, "combo")) cur = (double)G.combo;
    else if (!strcmp(field, "gags")) cur = (double)story_gags_count();
    else if (!strcmp(field, "cleared")) cur = (double)G.save.cleared;
    else if (!strcmp(field, "rank")) cur = (double)G.save.best_rank;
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
    if (!script) { fprintf(stderr, "usage: ik-sim [-n] [-o dir] script.txt\n"); return 1; }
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
        double v1 = 0, v2 = 0;

        if (sscanf(p, "wait %lf", &v1) == 1) {
            step_secs(v1);
        } else if (sscanf(p, "tap %lf %lf", &v1, &v2) == 2) {
            game_ev_t e = {.type = EV_TOUCH_DOWN, .x = (float)v1, .y = (float)v2};
            game_post(&e); step_secs(0.05);
            e.type = EV_TOUCH_UP; game_post(&e); step_secs(0.05);
        } else if (sscanf(p, "ep %lf", &v1) == 1) {
            game_post_simple(EV_CMD_EP, (int)v1, 0);
            step_secs(0.05);
        } else if (sscanf(p, "act %lf", &v1) == 1) {
            game_post_simple(EV_CMD_INPUT, (int)v1, 0);
            step_secs(0.05);
        } else if (!strncmp(p, "pwr", 3)) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_secs(0.05);
        } else if (sscanf(p, "expect %31s %31s %lf", a1, a2, &v1) == 3) {
            check_expect(a1, a2, v1);
        } else if (sscanf(p, "snap %63s", a1) == 1) {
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
        }
    }
    fclose(f);
    printf("PASSED: %d failures\n", s_fail);
    return s_fail ? 1 : 0;
}
