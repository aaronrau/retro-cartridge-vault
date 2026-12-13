#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t screen_start(void);
void      screen_brightness_override(int level);
void      screen_pause(bool on);
void      screen_stats(float *fps, float *cpu_ms);
#define TH_ROWS 160
bool      screen_snapshot(uint8_t *dst);
