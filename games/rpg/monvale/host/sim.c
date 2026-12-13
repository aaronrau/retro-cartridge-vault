// Scripted PC simulator for Monster Vale: executes scenarios, checks assertions, and renders PNG sheets.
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
static uint8_t s_ev_seq = 1;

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
        band_t B_band = {band, y0, y1};
        game_draw(&B_band);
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

static void write_single(const char *file)
{
    uint8_t idx[LW * LH];
    render_to(idx);
    int sc = 2, W_px = LW * sc, H_px = LH * sc;
    uint8_t *rgb = calloc((size_t)W_px * H_px * 3, 1);
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint16_t c565 = gfx_palette[idx[y * LW + x]];
            uint8_t r = (uint8_t)((c565 >> 11) * 255 / 31);
            uint8_t g = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
            uint8_t b = (uint8_t)((c565 & 31) * 255 / 31);
            for (int dy = 0; dy < sc; dy++)
                for (int dx = 0; dx < sc; dx++) {
                    uint8_t *o = rgb + ((y * sc + dy) * W_px + (x * sc + dx)) * 3;
                    o[0] = r; o[1] = g; o[2] = b;
                }
        }
    }
    char path[160];
    snprintf(path, sizeof(path), "out/%s", file);
    png_write(path, rgb, W_px, H_px);
    free(rgb);
    printf("single %s (%dx%d)\n", path, W_px, H_px);
}

static void write_gallery(const char *file)
{
    /* Showcase all 16 handcrafted 32x32 monster archetypes at 3x scale in a crisp 4x4 grid */
    static const uint8_t SP[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16, 13, 34 };
    int cols = 4, rows = 4, sc = 3, pad = 10;
    int cell = MON_SPR_SZ * sc + pad;
    int W_px = cols * cell + pad, H_px = rows * cell + pad;
    uint8_t *rgb = calloc((size_t)W_px * H_px * 3, 1);
    for (int i = 0; i < W_px * H_px; i++) { rgb[i*3]=20; rgb[i*3+1]=24; rgb[i*3+2]=42; }
    for (int k = 0; k < 16; k++) {
        const uint8_t *spr = mons_sprite(SP[k]);
        int ox = pad + (k % cols) * cell, oy = pad + (k / cols) * cell;
        for (int y = 0; y < MON_SPR_SZ; y++) {
            for (int x = 0; x < MON_SPR_SZ; x++) {
                uint8_t c = spr[y * MON_SPR_SZ + x];
                if (!c) continue;
                uint16_t c565 = gfx_palette[c];
                uint8_t r = (uint8_t)((c565 >> 11) * 255 / 31);
                uint8_t g = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
                uint8_t b = (uint8_t)((c565 & 31) * 255 / 31);
                for (int dy = 0; dy < sc; dy++)
                    for (int dx = 0; dx < sc; dx++) {
                        uint8_t *o = rgb + ((oy + y*sc + dy) * W_px + (ox + x*sc + dx)) * 3;
                        o[0] = r; o[1] = g; o[2] = b;
                    }
            }
        }
    }
    char path[160];
    snprintf(path, sizeof(path), "out/%s", file);
    png_write(path, rgb, W_px, H_px);
    free(rgb);
    printf("gallery %s (16 archetypes, %dx%d)\n", path, W_px, H_px);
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

static void hold_at(float x, float y, float secs)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = x, .y = y};
    game_post(&e);
    step_sim(secs);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.06f);
}

static double field_val(const char *k)
{
    if (!strcmp(k, "mode")) return W.mode;
    if (!strcmp(k, "px")) return W.px;
    if (!strcmp(k, "py")) return W.py;
    if (!strcmp(k, "nmon")) return W.nmon;
    if (!strcmp(k, "dexcaught")) return dex_count(W.dex_caught);
    if (!strcmp(k, "dexseen")) return dex_count(W.dex_seen);
    if (!strcmp(k, "dexidx")) return W.dex_idx;
    if (!strcmp(k, "npcwins")) return W.npc_wins;
    if (!strcmp(k, "leadsp")) return W.nmon > 0 ? W.box[0].sp : -1;
    if (!strcmp(k, "leadlv")) return W.nmon > 0 ? W.box[0].lv : 0;
    if (!strcmp(k, "leadhp")) return W.nmon > 0 ? W.box[0].hp : 0;
    if (!strcmp(k, "mon1sp")) return W.nmon > 1 ? W.box[1].sp : -1;
    if (!strcmp(k, "mon1lv")) return W.nmon > 1 ? W.box[1].lv : 0;
    if (!strcmp(k, "mon1pvp")) return W.nmon > 1 ? W.box[1].won_pvp : 0;
    if (!strcmp(k, "btype")) return B.type;
    if (!strcmp(k, "bstage")) return B.stage;
    if (!strcmp(k, "bres")) return B.result;
    if (!strcmp(k, "mpstate")) return W.mp.state;
    if (!strcmp(k, "mplinked")) return W.mp.linked ? 1 : 0;
    if (!strcmp(k, "mpp2")) return W.mp.peer_valid ? 1 : 0;
    if (!strcmp(k, "wager")) return W.mp.wager_stage;
    if (!strcmp(k, "pvpwin")) return W.mp.pvp_wins;
    if (!strcmp(k, "pvploss")) return W.mp.pvp_losses;
    if (!strcmp(k, "monswon")) return W.mp.mons_won;
    if (!strcmp(k, "monslost")) return W.mp.mons_lost;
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

static void inject_p2_state(int px, int py, int sp, int lv)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    p[1] = 1;
    p[2] = (uint8_t)(px & 0xFF); p[3] = (uint8_t)((px >> 8) & 0xFF);
    p[4] = (uint8_t)(py & 0xFF); p[5] = (uint8_t)((py >> 8) & 0xFF);
    p[6] = p[2]; p[7] = p[3];
    p[8] = p[4]; p[9] = p[5];
    p[10] = 255;
    p[11] = DIR_DOWN;
    p[12] = (uint8_t)sp;
    p[13] = (uint8_t)lv;
    p[14] = 1;
    host_mp_inject(p, sizeof(p));
}

static void inject_p2_roster(int sp0, int lv0, int has_bet, int bet_sp, int bet_lv, int accepted, int rev)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_ROSTER);
    p[1] = ++s_ev_seq;
    p[2] = 1;
    p[3] = (uint8_t)sp0; p[4] = (uint8_t)lv0; p[5] = 0;
    uint8_t fl = 1;
    if (accepted) fl |= 2;
    if (has_bet) fl |= 4;
    p[12] = fl;
    p[13] = (uint8_t)bet_sp;
    p[14] = (uint8_t)bet_lv;
    p[18] = (uint8_t)rev;
    host_mp_inject(p, sizeof(p));
}

static void inject_p2_ctrl(int cmd, int has_bet, int bet_sp, int bet_lv, int rev)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_CTRL);
    p[1] = ++s_ev_seq;
    p[2] = (uint8_t)cmd;
    p[3] = W.mp.match_id;
    p[8] = (uint8_t)(1 | (has_bet ? 4 : 0) | 8);
    p[9] = (uint8_t)bet_sp;
    p[10] = (uint8_t)bet_lv;
    p[13] = (uint8_t)rev;
    p[14] = (uint8_t)bet_sp;
    p[15] = (uint8_t)bet_lv;
    host_mp_inject(p, sizeof(p));
}

static void inject_p2_pvp_act(int turn_no, int kind, int arg)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_PVP_ACT);
    p[1] = ++s_ev_seq;
    p[2] = W.mp.match_id;
    p[3] = (uint8_t)turn_no;
    p[4] = (uint8_t)kind;
    p[5] = (uint8_t)arg;
    host_mp_inject(p, sizeof(p));
}

static void auto_fight_pve(bool try_catch)
{
    for (int guard = 0; guard < 60 && W.mode == MODE_BATTLE && B.stage != BST_DONE; guard++) {
        if (B.stage == BST_CMD) {
            if (try_catch && B.type == BTYPE_WILD && battle_catch_pct() >= 60) {
                tap_at(77, 112); /* Center button: CATCH */
                step_sim(1.5f);
                continue;
            }
            tap_at(39, 112); /* Left button: FIGHT */
            step_sim(1.6f);
        } else {
            step_sim(0.25f);
        }
    }
}

static void auto_fight_pvp(void)
{
    for (int guard = 0; guard < 60 && W.mode == MODE_BATTLE && B.stage != BST_DONE; guard++) {
        if (B.stage == BST_CMD) {
            int tn = B.turn_no;
            tap_at(39, 112);
            inject_p2_pvp_act(tn, BACT_ATTACK, 0);
            step_sim(1.6f);
        } else {
            step_sim(0.25f);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s scenario.txt\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 2; }
    remove("out/save.bin");
    host_t = 0;
    host_seed(0x55AA1234u);
    host_mp_reset();
    game_init();
    step_sim(0.1f);

    char line[256];
    int lineno = 0;
    while (fgets(line, sizeof(line), f)) {
        lineno++;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\0') continue;
        char cmd[32] = "";
        sscanf(p, "%31s", cmd);

        char a[64] = "", b[64] = "";
        double d[8] = {0};
        if (!strcmp(cmd, "seed")) {
            sscanf(p, "%*s %lf", &d[0]); host_seed((uint32_t)d[0]);
        } else if (!strcmp(cmd, "step")) {
            sscanf(p, "%*s %lf", &d[0]); step_sim((float)d[0]);
        } else if (!strcmp(cmd, "tap")) {
            sscanf(p, "%*s %lf %lf", &d[0], &d[1]); tap_at((float)d[0], (float)d[1]);
        } else if (!strcmp(cmd, "hold")) {
            sscanf(p, "%*s %lf %lf %lf", &d[0], &d[1], &d[2]); hold_at((float)d[0], (float)d[1], (float)d[2]);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0); step_sim(0.06f);
            game_post_simple(EV_BOOT_UP, 0, 0); step_sim(0.06f);
        } else if (!strcmp(cmd, "warp")) {
            sscanf(p, "%*s %lf %lf", &d[0], &d[1]);
            game_post_simple(EV_WARP, (int)d[0], (int)d[1]); step_sim(0.06f);
        } else if (!strcmp(cmd, "set")) {
            sscanf(p, "%*s %63s %lf", a, &d[0]);
            static const char *const SN[SET_COUNT_] = {"level","wild","npc","heal","enc","sound"};
            for (int i = 0; i < SET_COUNT_; i++)
                if (!strcmp(a, SN[i])) game_post_simple(EV_SET, i, (int)d[0]);
            step_sim(0.06f);
        } else if (!strcmp(cmd, "mp")) {
            sscanf(p, "%*s %63s %lf %lf %lf %lf %lf %lf %lf", a, &d[0], &d[1], &d[2], &d[3], &d[4], &d[5], &d[6]);
            if (!strcmp(a, "link"))         { host_mp_link((int)d[0] != 0, (int)d[1]); step_sim(0.15f); }
            else if (!strcmp(a, "unlink"))  { host_mp_unlink(); step_sim(0.15f); }
            else if (!strcmp(a, "p2state")) { inject_p2_state((int)d[0], (int)d[1], (int)d[2], (int)d[3]); step_sim(0.25f); }
            else if (!strcmp(a, "p2roster")){ inject_p2_roster((int)d[0], (int)d[1], (int)d[2], (int)d[3], (int)d[4], (int)d[5], (int)d[6]); step_sim(0.15f); }
            else if (!strcmp(a, "p2ctrl"))  { inject_p2_ctrl((int)d[0], (int)d[1], (int)d[2], (int)d[3], (int)d[4]); step_sim(0.15f); }
            else if (!strcmp(a, "bet"))     { game_post_simple(EV_MP, MP_CMD_BET, (int)d[0]); step_sim(0.15f); }
            else if (!strcmp(a, "accept"))  { game_post_simple(EV_MP, MP_CMD_ACCEPT, 0); step_sim(0.15f); }
            else if (!strcmp(a, "decline")) { game_post_simple(EV_MP, MP_CMD_DECLINE, 0); step_sim(0.15f); }
        } else if (!strcmp(cmd, "autofight")) {
            sscanf(p, "%*s %63s", a);
            if (!strcmp(a, "tame")) auto_fight_pve(true);
            else if (!strcmp(a, "pvp")) auto_fight_pvp();
            else auto_fight_pve(false);
        } else if (!strcmp(cmd, "expect")) {
            sscanf(p, "%*s %63s %63s %lf", a, b, &d[0]);
            check_expect(a, b, d[0], lineno);
        } else if (!strcmp(cmd, "snap")) {
            sscanf(p, "%*s %63s", a); snap(a);
        } else if (!strcmp(cmd, "gallery")) {
            sscanf(p, "%*s %63s", a);
            write_gallery(a);
        } else if (!strcmp(cmd, "single")) {
            sscanf(p, "%*s %63s", a);
            write_single(a);
        } else if (!strcmp(cmd, "sheet")) {
            int cols = 4;
            sscanf(p, "%*s %63s %d", a, &cols);
            write_sheet(a, cols);
        } else if (!strcmp(cmd, "status")) {
            char st[320]; game_status(st, sizeof(st));
            printf("STATUS: %s\n", st);
        }
    }
    fclose(f);
    printf("SCENARIO %s: %d failures\n", argv[1], s_fails);
    return s_fails ? 1 : 0;
}
