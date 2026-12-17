// Platform contract for VENT BUDDY (ESP32-S3 plat_esp.c + PC host plat_host.c).
// Vent Buddy NEVER speaks (100% visual & silent microphone listening — zero speaker echo!).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "emo_dsp.h"

void     plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t plat_rand(void);
void     plat_lock(void);
void     plat_unlock(void);

/* Live emotional voice DSP bridge */
bool     plat_get_emotion(emo_snapshot_t *out);
void     plat_set_mic_sens(int sens);   /* 0=Low, 1=Normal, 2=High */
void     plat_set_algo_cfg(const emo_algo_cfg_t *cfg);
void     plat_reset_voice_baseline(void);

/* Persistent NVS save */
bool     plat_save(const void *rec, size_t n);
size_t   plat_load(void *rec, size_t n);
void     plat_wipe_save(void);

/* Retro Cartridge Library lifecycle */
void     plat_open_library(void);
void     plat_power_off(void);
