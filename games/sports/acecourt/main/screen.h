#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t screen_start(void);
void      screen_brightness_override(int level);
void      screen_pause(bool on);
void      screen_stats(float *fps, float *cpu_ms);
/* Capture a full native 464x464 host-endian RGB565 frame into dst (464*464 uint16_t). */
bool      screen_snapshot(uint16_t *dst);
