// Touch (CST9217), the two buttons and tilt (QMI8658), turned into game events (see input.c).
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "game.h"

esp_err_t input_start(void);
/** Gravity in screen axes and the turn rate for the game; false until the first reading. */
bool input_motion(game_motion_t *out);
/** Raw accelerometer (g, sensor axes), for the console. */
void input_accel(float *ax, float *ay, float *az);
/** Raw gyroscope (deg/s, sensor axes) and the learnt Z bias, for the console. */
void input_gyro(float *gx, float *gy, float *gz, float *bias);
/** Last touch for the console: screen pixels, and whether a finger is down. */
void input_last_touch(int *x, int *y, bool *down, int *count);
