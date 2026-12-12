// Motion: the QMI8658 IMU, as the game's motion state and gesture events.
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "game.h"

esp_err_t motion_start(void);
/** Latest reading for the console: acceleration (g, sensor axes) and shake strength (RMS g). */
void motion_get(float *ax, float *ay, float *az, float *shake);
void motion_get_gyro(float *gx, float *gy, float *gz);
/** Continuous state for the game (screen axes). False until the first reading. */
bool motion_state(game_motion_t *out);
