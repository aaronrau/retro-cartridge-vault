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

/* Formant-shaped harmonic vocal synth helper for realistic PC host testing of the neural SER engine */
static float formant_voice_sample(double t, double dur, double *phase,
                                  float f0_base, float f0_arch, float f0_mod, float f0_mod_f,
                                  float syl_f, float duty, float sharp, float h_pow, int nharm,
                                  float f1_c, float f1_sw, float f2_c, float f2_sw,
                                  float asp, float gain, float drive)
{
    const double dt = 1.0 / (double)EMO_SR;
    float cyc = fmodf((float)(t * syl_f), 1.0f);
    float env = (cyc < sharp) ? (cyc / (sharp > 0.01f ? sharp : 0.01f))
              : (cyc < duty   ? (1.0f - 0.55f * (cyc - sharp) / ((duty - sharp) > 0.01f ? (duty - sharp) : 0.01f)) : 0.02f);
    float u = (float)(t / (dur > 0.1 ? dur : 0.1));
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    float word_mod = 0.65f + 0.35f * sinf(PI_F * u);
    env *= word_mod;

    float f0 = f0_base + f0_arch * sinf(PI_F * u) + f0_mod * sinf((float)(2.0 * PI_F * f0_mod_f * t));
    if (f0 < 75.0f) f0 = 75.0f;
    if (f0 > 420.0f) f0 = 420.0f;
    *phase += 2.0 * PI_F * f0 * dt;

    float f1 = f1_c + f1_sw * sinf((float)(2.0 * PI_F * (syl_f * 0.65f) * t));
    float f2 = f2_c + f2_sw * cosf((float)(2.0 * PI_F * (syl_f * 0.85f) * t));
    float v = 0.0f;
    for (int k = 1; k <= nharm; k++) {
        float fk = (float)k * f0;
        float d1 = (fk - f1) / 140.0f;
        float d2 = (fk - f2) / 260.0f;
        float amp = powf((float)k, -h_pow) * (0.15f + 1.0f / (1.0f + d1 * d1) + 0.7f / (1.0f + d2 * d2));
        v += amp * sinf((float)(k * (*phase)));
    }
    v = tanhf(v * drive) / (drive > 0.2f ? drive : 0.2f);
    float cons = rand_sym() * ((cyc < sharp * 1.4f) ? asp : (asp * 0.25f));
    return (v * env + cons * word_mod) * gain;
}

/* Synthesize 1 frame (512 samples @ 16 kHz = 32 ms) of realistic emotional speech / room audio */
static void gen_voice_frame(const char *kind, double t0, double t_rel, double dur, int16_t *pcm)
{
    static double phase = 0.0;
    const double dt = 1.0 / (double)EMO_SR;

    for (int i = 0; i < EMO_FRAME; i++) {
        double t = t0 + i * dt;
        double tr = t_rel + i * dt;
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
            /* Buoyant smiling formant-modulated voice: bright F1/F2 transitions & melodic 269 Hz contour */
            sig += formant_voice_sample(tr, dur, &phase,
                                        268.8f, 12.4f, 38.7f, 15.3f, 3.38f, 0.80f, 0.051f, 0.674f, 14,
                                        790.0f, 239.0f, 1956.0f, 321.0f, 0.099f, 0.042f, 1.62f);
        } else if (!strcmp(kind, "stressed")) {
            /* Rapid 5.7 syl/s anxious tense voice: high trembling 308 Hz pitch, sharp staccato syllables */
            sig += formant_voice_sample(tr, dur, &phase,
                                        308.4f, -20.5f, 18.7f, 18.8f, 5.68f, 0.460f, 0.038f, 0.737f, 5,
                                        751.0f, 127.0f, 1829.0f, 838.0f, 0.055f, 0.061f, 0.71f);
        } else if (!strcmp(kind, "angry")) {
            /* Loud harsh shouting: saturated glottal harmonics, wide F1/F2 sweeps & sharp explosive bursts */
            sig += formant_voice_sample(tr, dur, &phase,
                                        183.4f, 19.6f, 49.8f, 4.22f, 2.55f, 0.551f, 0.153f, 0.251f, 13,
                                        810.0f, 312.0f, 1547.0f, 657.0f, 0.206f, 0.102f, 2.31f);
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
        gen_voice_frame(kind, host_t, (double)f * EMO_FRAME_SEC, (double)secs, pcm);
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
