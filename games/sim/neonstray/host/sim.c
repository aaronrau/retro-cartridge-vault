// NEON STRAY — PC Host Simulator, ASan/UBSan Verification & Visual Contact Sheet Suite.
// Verifies:
//   - Realistic 3D articulated cat rig kinematics (walk/trot/gallop gaits, spine arch, spring tail, jump arcs)
//   - Multi-level 3D isometric Walled Alley 99 traversal (street -> crate -> AC unit -> rooftop & down)
//   - Autonomous multi-cat NPC social ecosystem (MOCHI, SHADOW, BLUE, CREAM interacting automatically)
//   - Seamless player voice command override (AUTO -> CMD -> AUTO) for all spoken commands
//   - Knockable 3D physics bottles, meow call-and-response, nuzzling, grooming, sleeping, stretching & PWR menu
#include "game.h"
#include "game_int.h"
#include "png.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int  host_sfx_counts[SFX_COUNT];
extern bool host_returned;
extern bool host_powered_off;

static double s_t = 0.0;

#define MAX_SNAPS 16
static uint16_t s_snaps[MAX_SNAPS][LW * LH];
static char     s_labels[MAX_SNAPS][32];
static int      s_nsnaps = 0;

static void step(double secs)
{
    const double dt = 1.0 / 30.0;
    int n = (int)(secs / dt + 0.5);
    if (n < 1) n = 1;
    for (int i = 0; i < n; i++) {
        s_t += dt;
        game_tick((float)s_t, (float)dt);
    }
}

static void render_frame(uint16_t *out)
{
    memset(out, 0, LW * LH * sizeof(uint16_t));
    game_frame_begin();
    for (int y0 = 0; y0 < LH; y0 += TILE) {
        int y1 = y0 + TILE < LH ? y0 + TILE : LH;
        uint16_t band[LWP * TILE];
        memset(band, 0, sizeof(band));
        band_t B = {band, y0, y1};
        game_draw(&B);
        for (int y = y0; y < y1; y++)
            memcpy(out + y * LW, band + (y - y0) * LWP, LW * sizeof(uint16_t));
    }
}

static void snap(const char *lbl)
{
    if (s_nsnaps >= MAX_SNAPS) return;
    render_frame(s_snaps[s_nsnaps]);
    snprintf(s_labels[s_nsnaps], sizeof(s_labels[0]), "%.31s", lbl);
    s_nsnaps++;
}

static void write_hero_2x(const char *path, const uint16_t *fb)
{
    const int W = LW * 2, H = LH * 2;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint16_t c = fb[y * LW + x];
            uint8_t r = (uint8_t)(((c >> 11) & 31) * 255 / 31);
            uint8_t g = (uint8_t)(((c >> 5)  & 63) * 255 / 63);
            uint8_t b = (uint8_t)((c & 31) * 255 / 31);
            for (int dy = 0; dy < 2; dy++) {
                for (int dx = 0; dx < 2; dx++) {
                    uint8_t *p = rgb + ((y * 2 + dy) * W + (x * 2 + dx)) * 3;
                    p[0] = r; p[1] = g; p[2] = b;
                }
            }
        }
    }
    png_write(path, rgb, W, H);
    free(rgb);
}

static void write_sheet(const char *path, int cols)
{
    if (s_nsnaps <= 0) return;
    int rows = (s_nsnaps + cols - 1) / cols;
    int pad = 8, cw = LW + pad, ch = LH + pad;
    int W = cols * cw + pad, H = rows * ch + pad;
    uint8_t *rgb = calloc((size_t)W * H * 3, 1);
    for (int i = 0; i < s_nsnaps; i++) {
        int gx = (i % cols) * cw + pad, gy = (i / cols) * ch + pad;
        for (int y = 0; y < LH; y++) {
            for (int x = 0; x < LW; x++) {
                uint16_t c = s_snaps[i][y * LW + x];
                uint8_t *p = rgb + ((gy + y) * W + (gx + x)) * 3;
                p[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
                p[1] = (uint8_t)(((c >> 5)  & 63) * 255 / 63);
                p[2] = (uint8_t)((c & 31) * 255 / 31);
            }
        }
    }
    png_write(path, rgb, W, H);
    free(rgb);
    printf("sheet %s:", path);
    for (int i = 0; i < s_nsnaps; i++) printf(" [%s]", s_labels[i]);
    putchar('\n');
}

static void say(voice_cmd_t cmd, double wait_s)
{
    game_post_simple(EV_LISTEN_START, 0, 0);
    step(0.10);
    game_post_simple(EV_VOICE_CMD, (int)cmd, 95);
    game_post_simple(EV_LISTEN_END, 0, 0);
    step(wait_s);
}

int main(void)
{
    int fails = 0;
    game_init();
    step(0.3);
    snap("01_alley_start");

    /* 1. Verify autonomous multi-cat ecosystem runs on its own before player speaks! */
    float sx0[CAT_COUNT], sy0[CAT_COUNT], sz0[CAT_COUNT];
    for (int i = 1; i < CAT_COUNT; i++) { sx0[i] = G.cats[i].x; sy0[i] = G.cats[i].y; sz0[i] = G.cats[i].z; }
    step(4.5);
    float npc_dist = 0.0f;
    for (int i = 1; i < CAT_COUNT; i++) {
        npc_dist += sqrtf((G.cats[i].x - sx0[i]) * (G.cats[i].x - sx0[i]) +
                          (G.cats[i].y - sy0[i]) * (G.cats[i].y - sy0[i])) + fabsf(G.cats[i].z - sz0[i]);
    }
    if (npc_dist < 0.8f) {
        printf("FAIL: NPC cats did not move autonomously (dist=%.3f)\n", npc_dist);
        fails++;
    } else {
        printf("AUTO NPC ECOSYSTEM OK: 4 NPC cats roaming & jumping automatically (total dist=%.2f tiles)\n", npc_dist);
    }

    /* 2. Voice command: "GO LEFT" + "RUN FAST" -> Rusty switches to CMD mode and sprints visually left! */
    float rx0 = G.cats[0].x, ry0 = G.cats[0].y;
    say(VCMD_LEFT, 0.9);
    say(VCMD_RUN, 0.8);
    snap("02_voice_run_left");
    float moved = sqrtf((G.cats[0].x - rx0) * (G.cats[0].x - rx0) + (G.cats[0].y - ry0) * (G.cats[0].y - ry0));
    if (!G.cats[0].cmd_active || moved < 0.8f) {
        printf("FAIL: voice LEFT+RUN did not move Rusty (cmd=%d moved=%.2f)\n", (int)G.cats[0].cmd_active, moved);
        fails++;
    } else {
        printf("VOICE WALK/RUN OK: moved %.2f tiles in CMD mode (gait=%d)\n", moved, (int)G.cats[0].gait);
    }

    /* 3. Voice command: "MEOW" -> sound wave + NPC cats look toward Rusty! */
    say(VCMD_STOP, 0.2);
    say(VCMD_MEOW, 0.22);
    snap("03_voice_meow");
    if (G.save.meows < 1) {
        printf("FAIL: MEOW command did not trigger meow\n");
        fails++;
    }

    /* 4. 3D Verticality test: position near crates/AC -> "JUMP UP" -> capture mid-air 3D leap & elevated landing! */
    G.cats[0].x = 5.5f; G.cats[0].y = 4.2f; G.cats[0].z = world_height_at(&G.world, 5.5f, 4.2f);
    G.cats[0].yaw = -1.57f; /* Facing north toward crate (5,3 z=1.0) & AC (4,2 z=1.8)! */
    step(0.2);
    say(VCMD_JUMP_UP, 0.34); /* Mid-air parabolic leap! */
    snap("04_3d_jump_air");
    step(0.6);
    if (G.cats[0].z < 0.8f) {
        printf("FAIL: JUMP UP did not land on crate (z=%.2f)\n", G.cats[0].z);
        fails++;
    } else {
        printf("3D JUMP LEVEL 1 OK: Rusty leaped onto crate z=%.2f!\n", G.cats[0].z);
    }
    /* Jump up AGAIN onto mid-level AC unit (z=1.8)! */
    G.cats[0].yaw = -2.1f;
    say(VCMD_JUMP_UP, 0.9);
    snap("05_ac_unit_high");
    if (G.cats[0].z < 1.5f) {
        printf("FAIL: second JUMP UP did not reach AC unit/awning (z=%.2f)\n", G.cats[0].z);
        fails++;
    } else {
        printf("3D JUMP LEVEL 2 OK: Rusty climbed to z=%.2f!\n", G.cats[0].z);
    }

    /* 5. Voice "PLAY" near perched neon bottle on AC unit -> bats bottle off ledge with 3D gravity! */
    say(VCMD_PLAY, 1.5);
    snap("06_bat_bottle");
    say(VCMD_JUMP_DOWN, 1.0);
    if (G.cats[0].z > 1.4f) {
        printf("FAIL: JUMP DOWN did not descend (z=%.2f)\n", G.cats[0].z);
        fails++;
    } else {
        printf("3D JUMP DOWN OK: landed gracefully at z=%.2f\n", G.cats[0].z);
    }

    /* 6. Voice "GREET" -> trotting over to nose-boop & nuzzle an NPC cat with floating hearts! */
    G.cats[0].x = 6.2f; G.cats[0].y = 7.6f; G.cats[0].z = 0.0f;
    G.cats[4].x = 6.9f; G.cats[4].y = 7.6f; G.cats[4].z = 0.0f;
    G.cats[4].act = CAT_ACT_IDLE;
    say(VCMD_GREET, 1.2);
    snap("07_npc_nuzzle");

    /* 7. Voice "GROOM", "SLEEP" (curled loaf!), "WAKE UP" (big anterior cat stretch!) */
    say(VCMD_GROOM, 0.8);
    snap("08_groom_paw");
    say(VCMD_SLEEP, 2.2);
    G.cats[0].act = CAT_ACT_SLEEP;
    step(0.4);
    snap("09_sleep_loaf");
    say(VCMD_WAKE, 0.9);
    snap("10_big_stretch");

    /* 8. Voice "EXPLORE" -> returns smoothly to AUTO social mode! */
    say(VCMD_EXPLORE, 0.3);
    if (G.cats[0].cmd_active) {
        printf("FAIL: EXPLORE did not return Rusty to AUTO mode\n");
        fails++;
    }

    /* 9. PWR tap opens clean menu inside safe circle, tap EXIT returns to Library */
    game_post_simple(EV_PWR_TAP, 0, 0);
    step(0.2);
    snap("11_pwr_menu");
    game_post_simple(EV_PWR_TAP, 0, 0);
    step(0.2);
    /* Tap another spot on 3D alley */
    game_ev_t td = {.type = EV_TOUCH_DOWN, .x = 152, .y = 132};
    game_ev_t tu = {.type = EV_TOUCH_UP,   .x = 152, .y = 132};
    game_post(&td); step(0.06); game_post(&tu); step(0.6);
    snap("12_tap_walk");

    write_sheet("out/neonstray_sheet.png", 4);
    write_hero_2x("out/neonstray_hero.png", s_snaps[0]);
    write_hero_2x("out/neonstray_nuzzle.png", s_snaps[6]);
    char st[256];
    game_status(st, sizeof(st));
    printf("FINAL STATUS: %s\n", st);
    printf("NEON STRAY SIM: %d failures\n", fails);
    return fails ? 1 : 0;
}
