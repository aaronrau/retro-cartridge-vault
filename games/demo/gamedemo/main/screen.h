#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t screen_start(void);
void      screen_pause(bool pause);
void      screen_set_brightness(uint8_t level);
void      screen_stats(float *fps, float *cpu_ms);
bool      screen_snapshot(uint16_t *dst_rgb565);
void      screen_parallel_run(void (*fn)(int half, void *ctx), void *ctx);
