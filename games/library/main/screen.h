// Native 16-bit RGB565 2x band renderer for Pixel Park HD-2D Library OS (232x232 -> 464x464 AMOLED).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lib.h"

#define TH_ROWS (((LH + TILE - 1) / TILE) * TILE)

esp_err_t screen_start(void);
void      screen_stats(float *fps, float *cpu_ms);
bool      screen_snapshot(uint16_t *dst);
