// Speech-to-intent: a small int8 CNN that classifies the whole utterance at button release.
// Trained on the PC (tools/s2i/), shipped as the packed binary s2i.bin. It runs on core 1 while
// MultiNet is still waiting for its end-of-command silence; when it is confident, Chomp
// answers immediately, otherwise MultiNet decides as before.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define S2I_TOPK 3

typedef struct {
    int n;                    /* candidates in intent[] / prob[] (the unknown class excluded) */
    int intent[S2I_TOPK];     /* dialog intent index */
    float prob[S2I_TOPK];
    float unknown;            /* probability of "none of the phrases" */
    bool confident;           /* top class is an intent with prob >= the trained threshold */
    float infer_ms;
} s2i_result_t;

/** Load and verify the model (CRC + on-device self-test against PC-computed logits), start the worker. */
esp_err_t s2i_init(void);
bool s2i_ready(void);
/** Start of an utterance: audio history becomes digital silence, as in training. */
void s2i_reset(void);
/** Feed 16 kHz mono audio; log-mel frames are computed as it arrives (about 1% of a core). */
void s2i_push(const int16_t *pcm, int n);
/** Classify the last 2 s in the background on core 1. */
void s2i_start(void);
/** True once the background result is available (then copied to out). */
bool s2i_poll(s2i_result_t *out);
