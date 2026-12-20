#pragma once
#include <stdbool.h>
#include "emo_dsp.h"
#include "esp_err.h"

esp_err_t mic_start(void);
bool      mic_get_emotion(emo_snapshot_t *out);
bool      mic_get_features(float out[EMO_FEAT_DIM]);
void      mic_set_sens(int sens);          /* 0=Low, 1=Normal, 2=High */
void      mic_set_algo_cfg(const emo_algo_cfg_t *cfg);
void      mic_reset_baseline(void);
void      mic_stats(float *dsp_ms);
int       mic_capture_pcm(int16_t *dst, int n_samples, int ch);
