// Touch (CST9217), BOOT/PWR buttons, and 6-axis QMI8658 IMU (gyro + accel) driver.
#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "lib.h"

esp_err_t input_start(void);
bool      input_motion(lib_motion_t *out);
void      input_imu_raw(float accel_g[3], float gyro_dps[3]);
