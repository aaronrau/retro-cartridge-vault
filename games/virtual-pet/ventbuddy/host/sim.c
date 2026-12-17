// PC Host 232x232 Simulator, Synthetic Emotional Voice DSP Suite & Contact-Sheet Renderer for VENT BUDDY.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"
#include "png.h"

extern double    host_t;
extern emo_dsp_t host_dsp;
extern bool      host_dsp_inited;

#define MAX_SNAP 16
static uint8_t  s_snaps[MAX_SNAP][LW * LH];
static uint16_t s_pals[MAX_SNAP][256];
static char     s_names[MAX_SNAP][48];
static int      s_nsnap = 0;
static int      s_fails = 0;
static uint32_t s_noise_rng = 0x12345678u;

static float rand_sym(void)
{
    s_noise_rng = s_noise_rng * 1664525u + 1013904223u;
    return ((float)((int32_t)(s_noise_rng >> 8) - 0x800000) / 8388608.0f);
}

/* Synthesize 1 frame (512 samples @ 16 kHz = 32 ms) of realistic emotional speech / room audio */
static void gen_voice_frame(const char *kind, double t0, int16_t *pcm)
{
    static double phase = 0.0;
    const double dt = 1.0 / (double)EMO_SR;

    for (int i = 0; i < EMO_FRAME; i++) {
        double t = t0 + i * dt;
        float noise = rand_sym() * 0.0018f;   /* ~ -56 dBFS quiet room floor */
        float sig = noise;

        if (!strcmp(kind, "silence")) {
            sig = noise;
        } else if (!strcmp(kind, "calm")) {
            /* Warm steady 152 Hz harmonic voice, smooth ~2.3 Hz syllables, clean HNR, gentle rolloff */
            float syl = 0.52f + 0.48f * sinf((float)(2.0 * PI_F * 2.3 * t));
            syl = syl > 0.15f ? (syl - 0.15f) / 0.85f : 0.0f;
            float f0 = 152.0f + 5.0f * sinf((float)(2.0 * PI_F * 0.7 * t));
            phase += 2.0 * PI_F * f0 * dt;
            float v = 0.65f * sinf((float)phase)
                    + 0.25f * sinf((float)(2.0 * phase))
                    + 0.08f * sinf((float)(3.0 * phase))
                    + 0.02f * sinf((float)(4.0 * phase));
            sig += v * syl * 0.042f;
        } else if (!strcmp(kind, "happy")) {
            /* Bouncy rising/melodic 180..255 Hz pitch contour, rhythmic 4.6 Hz laugh/chatter bursts, bright clean HNR */
            float burst = sinf((float)(2.0 * PI_F * 4.6 * t));
            float env = burst > -0.1f ? powf((burst + 0.1f) / 1.1f, 0.8f) : 0.05f;
            float f0 = 205.0f + 42.0f * sinf((float)(2.0 * PI_F * 1.4 * t)) + 16.0f * sinf((float)(2.0 * PI_F * 3.1 * t));
            phase += 2.0 * PI_F * f0 * dt;
            float v = 0.50f * sinf((float)phase)
                    + 0.30f * sinf((float)(2.0 * phase))
                    + 0.14f * sinf((float)(3.0 * phase))
                    + 0.06f * sinf((float)(5.0 * phase));
            sig += v * env * 0.068f;
        } else if (!strcmp(kind, "stressed")) {
            /* Rapid 5.8 syl/s anxious rant, high F0 jitter + shimmer + high-freq TEO vocal tension */
            float syl = sinf((float)(2.0 * PI_F * 5.8 * t));
            float env = syl > -0.25f ? 0.35f + 0.65f * ((syl + 0.25f) / 1.25f) : 0.08f;
            float jitter_fm = 26.0f * sinf((float)(2.0 * PI_F * 19.0 * t)) + 18.0f * sinf((float)(2.0 * PI_F * 31.0 * t));
            float f0 = 212.0f + jitter_fm;
            phase += 2.0 * PI_F * f0 * dt;
            float shimmer_am = 1.0f + 0.35f * sinf((float)(2.0 * PI_F * 27.0 * t));
            float v = 0.34f * sinf((float)phase)
                    + 0.22f * sinf((float)(3.0 * phase))
                    + 0.22f * sinf((float)(6.0 * phase))
                    + 0.14f * sinf((float)(9.0 * phase))
                    + 0.22f * rand_sym();
            sig += v * env * shimmer_am * 0.075f;
        } else if (!strcmp(kind, "angry")) {
            /* Loud harsh venting / shouting: sharp plosive attacks, flat spectral tilt (strong 2-4.5 kHz), high TEO */
            float cyc = fmodf((float)(t * 3.2), 1.0f);
            float env = (cyc < 0.08f) ? (cyc / 0.08f) : (cyc < 0.72f ? 1.0f - 0.3f * (cyc - 0.08f) : 0.06f);
            float f0 = 235.0f + 35.0f * sinf((float)(2.0 * PI_F * 14.0 * t));
            phase += 2.0 * PI_F * f0 * dt;
            float v = 0.25f * sinf((float)phase)
                    + 0.24f * sinf((float)(2.0 * phase))
                    + 0.24f * sinf((float)(4.0 * phase))
                    + 0.28f * sinf((float)(9.0 * phase))    /* ~2.1 kHz vocal effort */
                    + 0.32f * sinf((float)(13.0 * phase))   /* ~3.1 kHz flat Hammarberg! */
                    + 0.26f * sinf((float)(17.0 * phase))   /* ~4.0 kHz harsh edge */
                    + 0.18f * rand_sym();
            sig += v * env * 0.22f;
        } else if (!strcmp(kind, "sad")) {
            /* Soft, low falling monotone 132 -> 108 Hz, very steep spectral tilt, slow hesitant cadence */
            float syl = sinf((float)(2.0 * PI_F * 1.35 * t));
            float env = syl > 0.0f ? powf(syl, 0.7f) : 0.08f;
            float f0 = 128.0f - 14.0f * fmodf((float)(t * 0.5), 1.0f);
            phase += 2.0 * PI_F * f0 * dt;
            float v = 0.88f * sinf((float)phase)
                    + 0.12f * sinf((float)(2.0 * phase))
                    + 0.02f * sinf((float)(3.0 * phase));
            sig += v * env * 0.015f;
        } else if (!strcmp(kind, "sigh")) {
            /* Smooth 2-pole low-pass filtered unvoiced breathy sigh (~0.9 s) */
            static float lp1 = 0.0f, lp2 = 0.0f;
            float wn = rand_sym() * 0.065f;
            lp1 += (wn - lp1) * 0.25f;
            lp2 += (lp1 - lp2) * 0.25f;
            sig += lp2;
        }

        if (sig > 0.98f) sig = 0.98f;
        if (sig < -0.98f) sig = -0.98f;
        pcm[i] = (int16_t)(sig * 32767.0f);
    }
}

static void step_audio(const char *kind, float secs)
{
    int frames = (int)ceilf(secs / EMO_FRAME_SEC);
    int16_t pcm[EMO_FRAME];
    game_motion_t m = {0};
    for (int f = 0; f < frames; f++) {
        gen_voice_frame(kind, host_t, pcm);
        emo_dsp_process_frame(&host_dsp, pcm, EMO_FRAME);
        /* Two 16 ms visual ticks per 32 ms audio frame (~62.5 FPS) */
        for (int k = 0; k < 2; k++) {
            host_t += EMO_FRAME_SEC * 0.5f;
            game_tick((float)host_t, EMO_FRAME_SEC * 0.5f, &m);
        }
    }
}

static void step_sim(float secs)
{
    step_audio("silence", secs);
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

static void write_single_png(const char *path)
{
    uint8_t img[LW * LH];
    render_to(img);
    uint8_t *rgb = calloc((size_t)LW * LH * 3, 1);
    for (int y = 0; y < LH; y++) {
        for (int x = 0; x < LW; x++) {
            uint16_t c565 = vb_palette[img[y * LW + x]];
            uint8_t *o = rgb + (y * LW + x) * 3;
            o[0] = (uint8_t)(((c565 >> 11) & 31) * 255 / 31);
            o[1] = (uint8_t)(((c565 >> 5) & 63) * 255 / 63);
            o[2] = (uint8_t)((c565 & 31) * 255 / 31);
        }
    }
    png_write(path, rgb, LW, LH);
    free(rgb);
    printf("single %s\n", path);
}

static void snap(const char *name)
{
    if (s_nsnap >= MAX_SNAP) return;
    render_to(s_snaps[s_nsnap]);
    memcpy(s_pals[s_nsnap], vb_palette, sizeof(s_pals[0]));
    snprintf(s_names[s_nsnap], sizeof(s_names[0]), "%.47s", name);
    s_nsnap++;
}

static void write_sheet(const char *file, int cols)
{
    if (!s_nsnap) return;
    if (cols < 1) cols = 4;
    int rows = (s_nsnap + cols - 1) / cols;
    int gap = 6;
    int W_px = cols * LW + (cols + 1) * gap;
    int H_px = rows * LH + (rows + 1) * gap;
    uint8_t *rgb = calloc((size_t)W_px * H_px * 3, 1);
    for (int y = 0; y < H_px; y++)
        for (int x = 0; x < W_px; x++) {
            rgb[(y * W_px + x) * 3 + 0] = 14;
            rgb[(y * W_px + x) * 3 + 1] = 14;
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
    step_sim(0.05f);
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.05f);
}

static void pet_rub(void)
{
    game_ev_t e = {.type = EV_TOUCH_DOWN, .x = LC - 18.0f, .y = LC - 10.0f};
    game_post(&e);
    for (int i = 0; i < 10; i++) {
        e.type = EV_TOUCH_MOVE;
        e.x = LC + ((i & 1) ? 20.0f : -20.0f);
        e.y = LC - 12.0f;
        game_post(&e);
        step_sim(0.06f);
    }
    e.type = EV_TOUCH_UP;
    game_post(&e);
    step_sim(0.05f);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <scenario.txt>\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }

    emo_dsp_init(&host_dsp);
    host_dsp_inited = true;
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
            step_sim(f0);
        } else if (!strcmp(cmd, "voice") && sscanf(p, "%*s %63s %f", a, &f0) == 2) {
            step_audio(a, f0);
        } else if (!strcmp(cmd, "tap") && sscanf(p, "%*s %f %f", &f0, &f1) == 2) {
            tap_at(f0, f1);
        } else if (!strcmp(cmd, "pet")) {
            pet_rub();
        } else if (!strcmp(cmd, "trick") && sscanf(p, "%*s %f", &f0) == 1) {
            game_post_simple(EV_TRICK, (int)f0, 0);
            step_sim(0.04f);
        } else if (!strcmp(cmd, "pwr")) {
            game_post_simple(EV_PWR_TAP, 0, 0);
            step_sim(0.05f);
        } else if (!strcmp(cmd, "boot")) {
            game_post_simple(EV_BOOT_DOWN, 0, 0);
            step_sim(0.04f);
            game_post_simple(EV_BOOT_UP, 0, 0);
            step_sim(0.04f);
        } else if (!strcmp(cmd, "rezero")) {
            emo_dsp_reset_baseline(&host_dsp);
        } else if (!strcmp(cmd, "snap") && sscanf(p, "%*s %63s", a) == 1) {
            snap(a);
        } else if (!strcmp(cmd, "png") && sscanf(p, "%*s %63s", a) == 1) {
            char path[160];
            snprintf(path, sizeof(path), "out/%s", a);
            write_single_png(path);
        } else if (!strcmp(cmd, "sheet") && sscanf(p, "%*s %63s %f", a, &f0) >= 1) {
            write_sheet(a, f0 > 0 ? (int)f0 : 4);
        } else if (!strcmp(cmd, "status")) {
            char st[320];
            game_status(st, sizeof(st));
            printf("  %s\n", st);
        } else if (!strcmp(cmd, "expect_emo") && sscanf(p, "%*s %63s", a) == 1) {
            if (strcmp(emo_name(V.emo.emo), a) != 0) {
                printf("FAIL L%d: expected emo=%s, got %s (st=%.2f ca=%.2f va=%.2f snr=%.1f hnr=%.1f teo=%.2f ham=%.1f syl=%.1f)\n",
                       lineno, a, emo_name(V.emo.emo), V.emo.stress, V.emo.calmness, V.emo.valence,
                       V.emo.snr_db, V.emo.hnr_db, V.emo.teo_stress, V.emo.hammarberg_db, V.emo.syl_rate);
                s_fails++;
            } else {
                printf("  OK L%d: emo=%s (st=%.2f ca=%.2f va=%.2f hnr=%.1f teo=%.2f ham=%.1f syl=%.1f)\n",
                       lineno, emo_name(V.emo.emo), V.emo.stress, V.emo.calmness, V.emo.valence,
                       V.emo.hnr_db, V.emo.teo_stress, V.emo.hammarberg_db, V.emo.syl_rate);
            }
        } else if (!strcmp(cmd, "expect_stress_gt") && sscanf(p, "%*s %f", &f0) == 1) {
            if (V.emo.stress <= f0) { printf("FAIL L%d: stress=%.2f <= %.2f\n", lineno, V.emo.stress, f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_calm_gt") && sscanf(p, "%*s %f", &f0) == 1) {
            if (V.emo.calmness <= f0) { printf("FAIL L%d: calmness=%.2f <= %.2f\n", lineno, V.emo.calmness, f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_nods_ge") && sscanf(p, "%*s %f", &f0) == 1) {
            if (V.save.nods_given < (uint32_t)f0) { printf("FAIL L%d: nods=%lu < %d\n", lineno, (unsigned long)V.save.nods_given, (int)f0); s_fails++; }
        } else if (!strcmp(cmd, "expect_action")) {
            if (V.act == ACT_NONE) { printf("FAIL L%d: expected an active cheer-up action!\n", lineno); s_fails++; }
            else printf("  OK L%d: active cheer-up action=%d\n", lineno, (int)V.act);
        } else if (!strcmp(cmd, "expect_ui") && sscanf(p, "%*s %f", &f0) == 1) {
            if ((int)V.ui != (int)f0) { printf("FAIL L%d: expected ui=%d, got %d\n", lineno, (int)f0, (int)V.ui); s_fails++; }
            else printf("  OK L%d: ui=%d algo=%s(%u,%u,%u,%u)\n", lineno, (int)V.ui,
                        emo_preset_name((algo_preset_t)V.save.algo.preset),
                        V.save.algo.mic_gain, V.save.algo.stress_bias, V.save.algo.pitch_react, V.save.algo.smoothing);
        }
    }
    fclose(f);
    printf("PASSED: %d failures\n", s_fails);
    return s_fails ? 1 : 0;
}
