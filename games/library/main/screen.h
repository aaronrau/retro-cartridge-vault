#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "lib.h"

#define TH_ROWS (((LH + TILE - 1) / TILE) * TILE)

esp_err_t screen_start(void);
void      screen_stats(float *fps, float *cpu_ms);
bool      screen_snapshot(uint8_t *dst);
