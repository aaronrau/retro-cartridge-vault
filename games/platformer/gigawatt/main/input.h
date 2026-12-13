#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "game.h"

esp_err_t input_start(void);
bool input_motion(game_motion_t *out);
void input_accel(float *ax, float *ay, float *az);
void input_gyro(float *gx, float *gy, float *gz, float *bias);
void input_last_touch(int *x, int *y, bool *down, int *count);
