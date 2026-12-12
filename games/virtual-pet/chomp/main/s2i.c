// Speech-to-intent engine: log-mel front end + int8 CNN interpreter for s2i.bin.
//
// The arithmetic mirrors tools/s2i/common.py QuantModel.run exactly: int8 x int8 -> int32
// accumulation (PIE SIMD for the 1x1 and first layers), integer requantisation
// q = ((acc * mult) >> 32 + 2^(rsh-1)) >> rsh, clamp. Only the front end and the logits are
// float; -ffp-contract=off keeps those rounding like the PC. The self-test at boot checks the
// logits against the ones computed on the PC, bit for bit.
#include "s2i.h"

#include <math.h>
#include <string.h>
#include "dialog.h"
#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "s2i";

extern const uint8_t s2i_bin_start[] asm("_binary_s2i_bin_start");
extern const uint8_t s2i_bin_end[] asm("_binary_s2i_bin_end");

#define S2I_MAGIC    0x49325343u   /* "CS2I" */
#define S2I_VERSION  2
#define NFFT         512
#define MAX_CLASSES  64
#define MAX_CH       256

enum { L_CONV = 1, L_DW = 2, L_GAP = 3, L_FC = 4 };

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint16_t version, hdr_size;
    uint16_t n_classes, n_layers, T, F;
    uint16_t sample_rate, n_fft, win, hop;
    float log_eps, in_scale, threshold;
    uint32_t off_norm, off_mel, off_layers, off_names, off_test;
    uint32_t act_a, act_b;
    uint32_t crc32;               /* CRC-32 of everything after the header */
} s2i_header_t;

typedef struct __attribute__((packed)) {
    uint8_t type, relu, kh, kw, sh, sw, ph, pw;
    uint16_t in_h, in_w, in_c, out_h, out_w, out_c;
    uint32_t off_w, off_b, off_m;
} s2i_layer_t;

_Static_assert(sizeof(s2i_header_t) == 68, "header layout");
_Static_assert(sizeof(s2i_layer_t) == 32, "layer layout");

static uint8_t *s_blob;                 /* 16-byte aligned copy of s2i.bin */
static const s2i_header_t *H;
static const s2i_layer_t *s_layers;
static const float *s_mean, *s_inv_std;
static const uint16_t *s_mel_idx;       /* per band: first bin, count */
static const float *s_mel_w;
static int s_class_intent[MAX_CLASSES]; /* class -> dialog intent, -1 = unknown */
static int8_t *s_act[2], *s_input, *s_ring;
static int s_ring_head;
static float *s_samples;                /* sliding audio window, WIN + HOP */
static int s_nsamp;
static float s_hann[NFFT], s_tw_re[NFFT / 2], s_tw_im[NFFT / 2];
static uint16_t s_bitrev[NFFT];
static float s_re[NFFT], s_im[NFFT];
static int8_t *s_zero_frame;            /* [F] quantised features of digital silence */
static TaskHandle_t s_task;
static volatile bool s_done;
static s2i_result_t s_res;

#define AT(off) ((const void *)(s_blob + (off)))

/* ------------------------------------------------------------------ front end */

static void fft_init(void)
{
    for (int k = 0; k < NFFT / 2; k++) {
        s_tw_re[k] = cosf(2.0f * (float)M_PI * k / NFFT);
        s_tw_im[k] = -sinf(2.0f * (float)M_PI * k / NFFT);
    }
    for (int i = 0; i < NFFT; i++) {
        int r = 0;
        for (int b = 0; b < 9; b++) r |= ((i >> b) & 1) << (8 - b);
        s_bitrev[i] = (uint16_t)r;
    }
}

/* In-place radix-2 complex FFT, 512 points. */
static void IRAM_ATTR fft512(float *re, float *im)
{
    for (int i = 0; i < NFFT; i++) {
        int j = s_bitrev[i];
        if (j > i) {
            float t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (int size = 2, step = NFFT / 2; size <= NFFT; size <<= 1, step >>= 1) {
        int half = size >> 1;
        for (int start = 0; start < NFFT; start += size) {
            for (int k = 0; k < half; k++) {
                float wr = s_tw_re[k * step], wi = s_tw_im[k * step];
                int a = start + k, b = a + half;
                float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
}

static inline int8_t quant_feature(float logmel, int band)
{
    float z = (logmel - s_mean[band]) * s_inv_std[band];
    float q = floorf(z / H->in_scale + 0.5f);
    return (int8_t)(q < -127 ? -127 : q > 127 ? 127 : q);
}

static void IRAM_ATTR compute_frame(void)
{
    int win = H->win;
    for (int i = 0; i < win; i++) { s_re[i] = s_samples[i] * s_hann[i]; s_im[i] = 0; }
    for (int i = win; i < NFFT; i++) { s_re[i] = 0; s_im[i] = 0; }
    fft512(s_re, s_im);
    for (int k = 0; k <= NFFT / 2; k++) s_re[k] = s_re[k] * s_re[k] + s_im[k] * s_im[k];   /* power */
    int8_t *out = s_ring + s_ring_head * H->F;
    const float *w = s_mel_w;
    for (int b = 0; b < H->F; b++) {
        int first = s_mel_idx[2 * b], n = s_mel_idx[2 * b + 1];
        float acc = 0;
        for (int j = 0; j < n; j++) acc += w[j] * s_re[first + j];
        w += n;
        out[b] = quant_feature(logf(acc + H->log_eps), b);
    }
    s_ring_head = (s_ring_head + 1) % H->T;
}

void s2i_reset(void)
{
    if (!H) return;
    for (int t = 0; t < H->T; t++) memcpy(s_ring + t * H->F, s_zero_frame, H->F);
    s_ring_head = 0;
    memset(s_samples, 0, (H->win + H->hop) * sizeof(float));
    s_nsamp = H->win - H->hop;          /* the window before the first frame is digital silence */
}

void s2i_push(const int16_t *pcm, int n)
{
    if (!H) return;
    int win = H->win, hop = H->hop;
    while (n > 0) {
        int take = win - s_nsamp;
        if (take > n) take = n;
        for (int i = 0; i < take; i++) s_samples[s_nsamp + i] = pcm[i] * (1.0f / 32768.0f);
        s_nsamp += take;
        pcm += take;
        n -= take;
        if (s_nsamp == win) {
            compute_frame();
            memmove(s_samples, s_samples + hop, (win - hop) * sizeof(float));
            s_nsamp = win - hop;
        }
    }
}

/* ------------------------------------------------------------------ int8 network */

static inline int8_t requant(int32_t acc, int32_t mult, int32_t rsh, bool relu)
{
    int32_t hi = (int32_t)(((int64_t)acc * mult) >> 32);       /* MULSH */
    int32_t q = (hi + (1 << (rsh - 1))) >> rsh;
    int32_t lo = relu ? 0 : -127;
    return (int8_t)(q < lo ? lo : q > 127 ? 127 : q);
}

#define MULT(L) ((const int32_t *)AT((L)->off_m))
#define RSH(L)  (MULT(L) + (L)->out_c)

void pie_dot_rows(const int8_t *x, const int8_t *w, int n16, int rows, int32_t *out);
void pie_requant(const int32_t *acc, int n, const int32_t *qp, int8_t *out, int lo);
void pie_requant_l(const int32_t *acc, int n, const int32_t *bm, int8_t *out, int lo, int rsh);
void pie_dw_taps(const int8_t *const *xs, const int8_t *const *ws, int nt, int off, uint8_t *q);
void pie_bcast_taps(const int8_t *col, const int8_t *wt, int nt, int stride, uint8_t *q);

/* Per layer requant table: qp[0] = rsh > 0: one shift for the layer, then {bias, mult} per channel;
 * qp[0] = 0: per-channel shifts, then {bias, mult, round, rsh} per channel. */
static int32_t *s_qp[16];
static uint8_t s_q[64] __attribute__((aligned(16)));

#define LO(L) ((L)->relu ? 0 : -127)

static inline void requant_vec(const int32_t *qp, const int32_t *acc, int n, int8_t *out, int lo)
{
    if (qp[0]) pie_requant_l(acc, n, qp + 1, out, lo, qp[0]);
    else pie_requant(acc, n, qp + 1, out, lo);
}

/* Unpack a raw QACC dump (see pie_dw_taps): 2 x 8 lanes of 20-bit signed, 5 aligned words each. */
#define SX20(v) ((int32_t)((uint32_t)(v) << 12) >> 12)
static inline void IRAM_ATTR qacc_unpack(const uint8_t *q, int32_t *out)
{
    for (int h = 0; h < 2; h++, out += 8) {
        const uint32_t *w = (const uint32_t *)(q + 32 * h);
        uint32_t w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3], w4 = w[4];
        out[0] = SX20(w0);
        out[1] = SX20(w0 >> 20 | w1 << 12);
        out[2] = SX20(w1 >> 8);
        out[3] = SX20(w1 >> 28 | w2 << 4);
        out[4] = SX20(w2 >> 16 | w3 << 16);
        out[5] = SX20(w3 >> 4);
        out[6] = SX20(w3 >> 24 | w4 << 8);
        out[7] = SX20(w4 >> 12);
    }
}

static int8_t *s_w16[16];                 /* first-layer weights transposed to [tap][Cout] for PIE */
static bool s_fuse[16];                   /* layer i (1-channel conv) is computed inside layer i+1 (dw) */
static int8_t *s_rows;                    /* fused layer: 3-row ring of its output */
static int32_t s_acc[MAX_CH] __attribute__((aligned(16)));
static int8_t s_col[16] __attribute__((aligned(16)));
static int8_t *s_pad;                     /* first layer's input with its zero padding */

static void pad_input(const s2i_layer_t *L, const int8_t *in)
{
    int PW = L->in_w + 2 * L->pw;
    for (int y = 0; y < L->in_h; y++) memcpy(s_pad + (y + L->ph) * PW + L->pw, in + y * L->in_w, L->in_w);
}

/* One output row of a conv with a single input channel and <= 16 taps (the first layer), from
 * the padded input: per pixel, gather the taps, broadcast each to 16 lanes and multiply by 16
 * output channels' weights at once (QACC). */
static void IRAM_ATTR conv_c1_row(const s2i_layer_t *L, const int8_t *wt, const int32_t *qp, int oy, int8_t *o)
{
    int PW = L->in_w + 2 * L->pw, OC = L->out_c, nt = L->kh * L->kw, lo = LO(L);
    const int8_t *src = s_pad + oy * L->sh * PW;
    for (int ox = 0; ox < L->out_w; ox++, o += OC, src += L->sw) {
        int8_t *c = s_col;
        for (int ky = 0; ky < L->kh; ky++)
            for (int kx = 0; kx < L->kw; kx++) *c++ = src[ky * PW + kx];
        for (int c0 = 0; c0 < OC; c0 += 16) {
            pie_bcast_taps(s_col, wt + c0, nt, OC, s_q);
            qacc_unpack(s_q, s_acc + c0);
        }
        requant_vec(qp, s_acc, OC, o, lo);
    }
}

static void k_conv_c1(const s2i_layer_t *L, const int8_t *wt, const int32_t *qp, const int8_t *in, int8_t *out)
{
    pad_input(L, in);
    for (int oy = 0; oy < L->out_h; oy++) conv_c1_row(L, wt, qp, oy, out + oy * L->out_w * L->out_c);
}

/* 1x1 conv, HWC: per pixel, every output channel is a PIE dot product over C (multiple of 16). */
static void IRAM_ATTR k_pw(const s2i_layer_t *L, const int32_t *qp, const int8_t *in, int8_t *out)
{
    const int8_t *W = AT(L->off_w);
    int C = L->in_c, OC = L->out_c, n = L->out_h * L->out_w, lo = LO(L);
    for (int p = 0; p < n; p++, in += C, out += OC) {
        pie_dot_rows(in, W, C / 16, OC, s_acc);
        requant_vec(qp, s_acc, OC, out, lo);
    }
}

/* General conv, HWC, weights [Cout][kh][kw][Cin]: reference path for any other shape. */
static void k_conv(const s2i_layer_t *L, const int8_t *in, int8_t *out)
{
    const int8_t *W = AT(L->off_w);
    const int32_t *B = AT(L->off_b), *Mu = MULT(L), *Rs = RSH(L);
    int H_ = L->in_h, W_ = L->in_w, C = L->in_c, OC = L->out_c;
    for (int oy = 0; oy < L->out_h; oy++) {
        for (int ox = 0; ox < L->out_w; ox++) {
            int8_t *o = out + (oy * L->out_w + ox) * OC;
            for (int oc = 0; oc < OC; oc++) {
                int32_t acc = B[oc];
                const int8_t *w = W + oc * L->kh * L->kw * C;
                for (int ky = 0; ky < L->kh; ky++) {
                    int iy = oy * L->sh - L->ph + ky;
                    if (iy < 0 || iy >= H_) continue;
                    for (int kx = 0; kx < L->kw; kx++) {
                        int ix = ox * L->sw - L->pw + kx;
                        if (ix < 0 || ix >= W_) continue;
                        const int8_t *xp = in + (iy * W_ + ix) * C, *wp = w + (ky * L->kw + kx) * C;
                        for (int c = 0; c < C; c++) acc += xp[c] * wp[c];
                    }
                }
                o[oc] = requant(acc, Mu[oc], Rs[oc], L->relu);
            }
        }
    }
}

/* Depthwise conv, HWC, weights [kh][kw][C]: per pixel, gather the valid taps once, then one
 * register accumulator per channel. Input rows come from `in`, or, when the previous layer is
 * fused (prev != NULL), are computed on demand into a 3-row ring: no full-size buffer for it. */
static void IRAM_ATTR k_dw(const s2i_layer_t *L, const int32_t *qp, const int8_t *in, int8_t *out,
                           const s2i_layer_t *prev, const int8_t *w16, const int32_t *prev_qp, const int8_t *prev_in)
{
    const int8_t *W = AT(L->off_w);
    const int32_t *B = AT(L->off_b), *Mu = MULT(L), *Rs = RSH(L);
    int H_ = L->in_h, W_ = L->in_w, C = L->in_c, row_bytes = W_ * C;
    int ring_row[3] = {-1, -1, -1};
    if (prev) pad_input(prev, prev_in);
    const int8_t *rows[8], *xs[9], *ws[9];
    for (int oy = 0; oy < L->out_h; oy++) {
        for (int ky = 0; ky < L->kh; ky++) {
            int iy = oy * L->sh - L->ph + ky;
            if (iy < 0 || iy >= H_) { rows[ky] = NULL; continue; }
            if (!prev) { rows[ky] = in + iy * row_bytes; continue; }
            int8_t *slot = s_rows + (iy % 3) * row_bytes;
            if (ring_row[iy % 3] != iy) {
                conv_c1_row(prev, w16, prev_qp, iy, slot);
                ring_row[iy % 3] = iy;
            }
            rows[ky] = slot;
        }
        for (int ox = 0; ox < L->out_w; ox++) {
            int nt = 0;
            for (int ky = 0; ky < L->kh; ky++) {
                if (!rows[ky]) continue;
                for (int kx = 0; kx < L->kw; kx++) {
                    int ix = ox * L->sw - L->pw + kx;
                    if (ix < 0 || ix >= W_) continue;
                    xs[nt] = rows[ky] + ix * C;
                    ws[nt++] = W + (ky * L->kw + kx) * C;
                }
            }
            int8_t *o = out + (oy * L->out_w + ox) * C;
            if (C % 16 == 0) {                                     /* PIE: 16 channels at a time */
                for (int c0 = 0; c0 < C; c0 += 16) {
                    pie_dw_taps(xs, ws, nt, c0, s_q);
                    qacc_unpack(s_q, s_acc + c0);
                }
                requant_vec(qp, s_acc, C, o, LO(L));
            } else if (nt == 9) {
                for (int c = 0; c < C; c++) {
                    int32_t a = B[c] + xs[0][c] * ws[0][c] + xs[1][c] * ws[1][c] + xs[2][c] * ws[2][c]
                                     + xs[3][c] * ws[3][c] + xs[4][c] * ws[4][c] + xs[5][c] * ws[5][c]
                                     + xs[6][c] * ws[6][c] + xs[7][c] * ws[7][c] + xs[8][c] * ws[8][c];
                    o[c] = requant(a, Mu[c], Rs[c], L->relu);
                }
            } else {
                for (int c = 0; c < C; c++) {
                    int32_t a = B[c];
                    for (int t = 0; t < nt; t++) a += xs[t][c] * ws[t][c];
                    o[c] = requant(a, Mu[c], Rs[c], L->relu);
                }
            }
        }
    }
}

static void k_gap(const s2i_layer_t *L, const int8_t *in, int8_t *out)
{
    int n = L->in_h * L->in_w, C = L->in_c;
    for (int c = 0; c < C; c++) {
        int32_t s = 0;
        for (int p = 0; p < n; p++) s += in[p * C + c];
        out[c] = (int8_t)((s + n / 2) / n);     /* inputs are >= 0 (after ReLU) */
    }
}

static void k_fc(const s2i_layer_t *L, const int8_t *in, float *logits)
{
    const int8_t *W = AT(L->off_w);
    const int32_t *B = AT(L->off_b);
    const float *M = AT(L->off_m);
    for (int o = 0; o < L->out_c; o++) {
        int32_t acc = B[o];
        for (int i = 0; i < L->in_c; i++) acc += W[o * L->in_c + i] * in[i];
        logits[o] = (float)acc * M[o];
    }
}

static uint32_t s_layer_us[16];

static void run_net(const int8_t *input, float *logits)
{
    const int8_t *x = input;
    for (int i = 0; i < H->n_layers; i++) {
        const s2i_layer_t *L = &s_layers[i];
        int8_t *y = s_act[i & 1];
        int64_t t0 = esp_timer_get_time();
        switch (L->type) {
        case L_CONV:
            if (s_fuse[i]) { y = (int8_t *)x; break; }                 /* done inside the next layer */
            if (s_w16[i]) k_conv_c1(L, s_w16[i], s_qp[i], x, y);
            else if (L->kh == 1 && L->kw == 1 && L->sh == 1 && L->sw == 1 && L->ph == 0 && L->pw == 0 &&
                     L->in_c % 16 == 0 && L->out_c <= MAX_CH) k_pw(L, s_qp[i], x, y);
            else k_conv(L, x, y);
            break;
        case L_DW:
            if (i > 0 && s_fuse[i - 1]) k_dw(L, s_qp[i], NULL, y, &s_layers[i - 1], s_w16[i - 1], s_qp[i - 1], x);
            else k_dw(L, s_qp[i], x, y, NULL, NULL, NULL, NULL);
            break;
        case L_GAP: k_gap(L, x, y); break;
        case L_FC: k_fc(L, x, logits); break;
        }
        s_layer_us[i] = esp_timer_get_time() - t0;
        if (L->type == L_FC) return;
        x = y;
    }
}

/* ------------------------------------------------------------------ worker + API */

static void classify(s2i_result_t *r)
{
    float logits[MAX_CLASSES], p[MAX_CLASSES], mx = -1e30f, sum = 0;
    int64_t t0 = esp_timer_get_time();
    run_net(s_input, logits);
    int nc = H->n_classes;
    for (int i = 0; i < nc; i++) mx = fmaxf(mx, logits[i]);
    for (int i = 0; i < nc; i++) { p[i] = expf(logits[i] - mx); sum += p[i]; }
    memset(r, 0, sizeof(*r));
    int top = 0;
    for (int i = 0; i < nc; i++) {
        p[i] /= sum;
        if (p[i] > p[top]) top = i;
        if (s_class_intent[i] < 0) { r->unknown += p[i]; continue; }
        int k = r->n;                                   /* insert into the sorted top-k */
        if (k < S2I_TOPK) r->n++;
        else if (p[i] <= r->prob[S2I_TOPK - 1]) continue;
        else k = S2I_TOPK - 1;
        while (k > 0 && r->prob[k - 1] < p[i]) { r->prob[k] = r->prob[k - 1]; r->intent[k] = r->intent[k - 1]; k--; }
        r->prob[k] = p[i];
        r->intent[k] = s_class_intent[i];
    }
    r->confident = s_class_intent[top] >= 0 && p[top] >= H->threshold;
    r->infer_ms = (esp_timer_get_time() - t0) / 1000.0f;
}

static void s2i_task(void *arg)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        classify(&s_res);
        s_done = true;
    }
}

void s2i_start(void)
{
    if (!H) return;
    int T = H->T, F = H->F;
    /* the ring holds the last T frames; oldest first is at s_ring_head */
    memcpy(s_input, s_ring + s_ring_head * F, (T - s_ring_head) * F);
    memcpy(s_input + (T - s_ring_head) * F, s_ring, s_ring_head * F);
    s_done = false;
    xTaskNotifyGive(s_task);
}

bool s2i_poll(s2i_result_t *out)
{
    if (!s_done) return false;
    *out = s_res;
    return true;
}

bool s2i_ready(void) { return H != NULL; }

static void *alloc_fast(size_t n)
{
    void *p = heap_caps_aligned_alloc(16, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_aligned_alloc(16, n, MALLOC_CAP_SPIRAM);
}

esp_err_t s2i_init(void)
{
    size_t size = s2i_bin_end - s2i_bin_start;
    const s2i_header_t *h = (const s2i_header_t *)s2i_bin_start;
    if (size < sizeof(*h) || h->magic != S2I_MAGIC || h->version != S2I_VERSION) {
        ESP_LOGE(TAG, "s2i.bin: bad magic/version");
        return ESP_FAIL;
    }
    uint32_t crc = esp_rom_crc32_le(0, s2i_bin_start + h->hdr_size, size - h->hdr_size);
    if (crc != h->crc32) {
        ESP_LOGE(TAG, "s2i.bin: CRC mismatch");
        return ESP_FAIL;
    }
    s_blob = alloc_fast(size);
    if (!s_blob) return ESP_ERR_NO_MEM;
    memcpy(s_blob, s2i_bin_start, size);
    const s2i_header_t *hh = (const s2i_header_t *)s_blob;
    if (hh->n_classes > MAX_CLASSES || hh->n_fft != NFFT || hh->n_layers > 16) return ESP_ERR_INVALID_SIZE;
    s_layers = AT(hh->off_layers);
    s_mean = AT(hh->off_norm);
    s_inv_std = s_mean + hh->F;
    s_mel_idx = AT(hh->off_mel);
    s_mel_w = (const float *)(s_mel_idx + 2 * hh->F);

    /* class names -> dialog intents (by name, so the order of dialog.chomp may change) */
    const char *name = AT(hh->off_names);
    int mapped = 0;
    for (int c = 0; c < hh->n_classes; c++, name += strlen(name) + 1) {
        s_class_intent[c] = -1;
        for (int i = 0; i < dialog_intent_count(); i++) {
            if (!strcmp(name, dialog_intent_name(i))) { s_class_intent[c] = i; mapped++; break; }
        }
    }

    s_input = alloc_fast(hh->T * hh->F);
    s_ring = heap_caps_malloc(hh->T * hh->F, MALLOC_CAP_INTERNAL);
    s_zero_frame = heap_caps_malloc(hh->F, MALLOC_CAP_INTERNAL);
    s_samples = heap_caps_malloc((hh->win + hh->hop) * sizeof(float), MALLOC_CAP_INTERNAL);
    if (!s_input || !s_ring || !s_zero_frame || !s_samples) return ESP_ERR_NO_MEM;
    for (int i = 0; i < hh->win; i++) s_hann[i] = 0.5f - 0.5f * cosf(2.0f * (float)M_PI * i / hh->win);
    fft_init();
    for (int i = 0; i < hh->n_layers && i < 16; i++) {
        const s2i_layer_t *L = &s_layers[i];
        s_w16[i] = NULL;
        int nt = L->kh * L->kw;
        if (L->type != L_CONV || L->in_c != 1 || nt > 16 || L->out_w > 64 || L->out_c % 16) continue;
        int8_t *w16 = heap_caps_aligned_calloc(16, nt, L->out_c, MALLOC_CAP_INTERNAL);
        if (!w16) return ESP_ERR_NO_MEM;
        const int8_t *w = (const int8_t *)(s_blob + L->off_w);          /* [Cout][tap] -> [tap][Cout] */
        for (int oc = 0; oc < L->out_c; oc++)
            for (int t = 0; t < nt; t++) w16[t * L->out_c + oc] = w[oc * nt + t];
        s_w16[i] = w16;
    }
    for (int i = 0; i < hh->n_layers; i++) {               /* requant tables for the PIE kernels */
        const s2i_layer_t *L = &s_layers[i];
        s_qp[i] = NULL;
        if (L->type != L_CONV && L->type != L_DW) continue;
        const int32_t *b = (const int32_t *)(s_blob + L->off_b), *mu = (const int32_t *)(s_blob + L->off_m);
        const int32_t *rs = mu + L->out_c;
        bool one = true;
        for (int c = 0; c < L->out_c; c++) {
            if (rs[c] < 1 || rs[c] > 31) return ESP_ERR_INVALID_ARG;
            one &= rs[c] == rs[0];
        }
        int32_t *qp = heap_caps_malloc(4 + (one ? 8 : 16) * L->out_c, MALLOC_CAP_INTERNAL);
        if (!qp) return ESP_ERR_NO_MEM;
        qp[0] = one ? rs[0] : 0;
        for (int c = 0; c < L->out_c; c++) {
            if (one) {
                qp[1 + 2 * c] = b[c];
                qp[2 + 2 * c] = mu[c];
            } else {
                int32_t *q = qp + 1 + 4 * c;
                q[0] = b[c], q[1] = mu[c], q[2] = 1 << (rs[c] - 1), q[3] = rs[c];
            }
        }
        s_qp[i] = qp;
        if (s_w16[i]) {                                        /* first layer: zero-padded input */
            size_t pad = (size_t)(L->in_h + 2 * L->ph) * (L->in_w + 2 * L->pw);
            if (!(s_pad = heap_caps_calloc(1, pad, MALLOC_CAP_INTERNAL))) return ESP_ERR_NO_MEM;
        }
    }
    /* Fuse a 1-channel first conv into the depthwise layer after it, then size the two
     * ping-pong activation buffers for what is actually stored. */
    size_t need[2] = {16, 16}, ring = 0;
    for (int i = 0; i < hh->n_layers; i++) {
        const s2i_layer_t *L = &s_layers[i];
        s_fuse[i] = s_w16[i] && i + 1 < hh->n_layers && s_layers[i + 1].type == L_DW && s_layers[i + 1].kh <= 3;
        if (s_fuse[i]) { ring = 3 * L->out_w * L->out_c; continue; }
        size_t n = (size_t)L->out_h * L->out_w * L->out_c;
        if (n > need[i & 1]) need[i & 1] = n;
    }
    if (ring && !(s_rows = alloc_fast(ring))) return ESP_ERR_NO_MEM;
    s_act[0] = alloc_fast(need[0]);
    s_act[1] = alloc_fast(need[1]);
    if (!s_act[0] || !s_act[1]) return ESP_ERR_NO_MEM;
    H = hh;
    for (int b = 0; b < H->F; b++) s_zero_frame[b] = quant_feature(logf(H->log_eps), b);

    /* self-test: PC-computed logits for a stored input must match bit for bit */
    if (H->off_test) {
        memcpy(s_input, AT(H->off_test), H->T * H->F);
        const float *want = AT(H->off_test + ((H->T * H->F + 3) & ~3));
        float got[MAX_CLASSES], worst = 0;
        int64_t t0 = esp_timer_get_time();
        run_net(s_input, got);
        int64_t dt = esp_timer_get_time() - t0;
        for (int i = 0; i < H->n_classes; i++) worst = fmaxf(worst, fabsf(got[i] - want[i]));
        ESP_LOGI(TAG, "self-test: max |logit diff| = %g (%s), inference %lld us", worst,
                 worst == 0 ? "bit-exact" : "MISMATCH", dt);
        char line[160];
        int k = 0;
        for (int i = 0; i < H->n_layers && i < 16; i++)
            k += snprintf(line + k, sizeof(line) - k, " %lu", (unsigned long)s_layer_us[i]);
        ESP_LOGI(TAG, "per layer (us):%s", line);
        /* primitive costs, in CPU cycles */
        const s2i_layer_t *L0 = &s_layers[0];
        uint32_t c0 = esp_cpu_get_cycle_count();
        int8_t tmp[32];
        for (int r = 0; r < 100; r++) requant_vec(s_qp[0], s_acc, 32, tmp, 0);
        uint32_t c1 = esp_cpu_get_cycle_count();
        for (int r = 0; r < 100; r++) pie_bcast_taps(s_col, s_w16[0], 15, 32, s_q);
        uint32_t c2 = esp_cpu_get_cycle_count();
        for (int r = 0; r < 100; r++) qacc_unpack(s_q, s_acc);
        uint32_t c3 = esp_cpu_get_cycle_count();
        for (int r = 0; r < 10; r++) conv_c1_row(L0, s_w16[0], s_qp[0], 50, (int8_t *)s_act[0]);
        uint32_t c4 = esp_cpu_get_cycle_count();
        ESP_LOGI(TAG, "cycles: requant x32 %lu, bcast 15 taps %lu, unpack x16 %lu, first-layer row (%d px) %lu",
                 (unsigned long)(c1 - c0) / 100, (unsigned long)(c2 - c1) / 100, (unsigned long)(c3 - c2) / 100,
                 L0->out_w, (unsigned long)(c4 - c3) / 10);
    }
    xTaskCreatePinnedToCore(s2i_task, "s2i", 4096, NULL, 2, &s_task, 1);
    ESP_LOGI(TAG, "buffers: activations %s, input %s", esp_ptr_internal(s_act[0]) ? "internal" : "PSRAM",
             esp_ptr_internal(s_input) ? "internal" : "PSRAM");
    ESP_LOGI(TAG, "model: %u classes (%d mapped to intents), %u layers, %ux%u input, threshold %.2f, %u B; "
             "activations %u + %u B%s", H->n_classes, mapped, H->n_layers, H->T, H->F, H->threshold, (unsigned)size,
             (unsigned)need[0], (unsigned)need[1], ring ? " (first layer fused)" : "");
    return ESP_OK;
}
