// Motion: QMI8658 accelerometer + gyroscope at ~112 Hz on the shared I2C bus, turned into the
// game's continuous motion state (gravity direction, sloshing, spin rate) and gestures.
//
// Axes. Sensor +X points to the top of the screen, +Y to its left, +Z out of the screen (found
// from Waveshare's gravity demo and a resting reading). In screen axes (x right, y down) the
// direction gravity pulls is (sensor y, sensor x); "gz" is +1 with the screen facing up.
#include "motion.h"

#include <math.h>
#include <string.h>
#include "board.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"

static const char *TAG = "motion";

#define QMI_WHO_AM_I 0x00
#define QMI_CTRL1    0x02   /* bit 6: address auto-increment */
#define QMI_CTRL2    0x03   /* accelerometer full scale [6:4], rate [3:0] */
#define QMI_CTRL3    0x04   /* gyroscope full scale [6:4], rate [3:0] */
#define QMI_CTRL7    0x08   /* bit 0 accelerometer, bit 1 gyroscope */
#define QMI_AX_L     0x35   /* AX AY AZ GX GY GZ, little-endian int16 */
#define QMI_RESET    0x60
#define ACC_LSB_G    4096.0f   /* ±8 g */
#define GYR_LSB_DPS  16.0f     /* ±2048 dps */
#define DT           0.01f

#define SHAKE_ON   0.80f
#define SHAKE_OFF  0.25f
#define SHAKE_HARD 2.2f

static i2c_master_dev_handle_t s_imu;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static game_motion_t s_m;
static volatile float s_raw[6];

static esp_err_t wr(uint8_t reg, uint8_t v)
{
    uint8_t b[2] = {reg, v};
    return i2c_master_transmit(s_imu, b, 2, 50);
}

static esp_err_t rd(uint8_t reg, uint8_t *d, size_t n) { return i2c_master_transmit_receive(s_imu, &reg, 1, d, n, 50); }

void motion_get(float *ax, float *ay, float *az, float *shake)
{
    *ax = s_raw[0], *ay = s_raw[1], *az = s_raw[2], *shake = s_m.shake;
}

void motion_get_gyro(float *gx, float *gy, float *gz) { *gx = s_raw[3], *gy = s_raw[4], *gz = s_raw[5]; }

bool motion_state(game_motion_t *out)
{
    portENTER_CRITICAL(&s_mux);
    *out = s_m;
    portEXIT_CRITICAL(&s_mux);
    return out->valid;
}

static void motion_task(void *arg)
{
    float gs[3] = {0, 0, 1}, gf[3] = {0, 0, 1}, energy = 0, peak_rms = 0;
    bool first = true, shaking = false;
    int64_t t = 0;
    /* gestures */
    int64_t last_handled = 0, jig_t0 = 0, jig_last = 0, jig_cool = 0, drop_t = 0, drop_cool = 0;
    int jig_n = 0, jig_sign = 0, shake_revs = 0, shake_sign = 0;
    float ref[3] = {0, 0, 1};
    int64_t ref_t = 0, turn_t = 0;
    float turn_acc[2] = {0, 0};
    int turns = 0;
    float rk_acc[3] = {0, 0, 0}, rk_bump = 0, rk_prev_amp = 0, rk_prev_dur = 0;
    int rk_sign = 0, rk_axis = -1, sways = 0;
    int64_t rk_t = 0, t_start = 0;
    float spin_acc = 0;
    int spin_halves = 0;
    int64_t spin_slow_t = 0;
    TickType_t wake = xTaskGetTickCount();
    while (1) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(10));
        t = esp_timer_get_time();
        uint8_t d[12];
        if (rd(QMI_AX_L, d, 12) != ESP_OK) continue;
        float a[3], w[3], h[3], m2 = 0;
        for (int i = 0; i < 3; i++) {
            a[i] = (int16_t)(d[2 * i] | d[2 * i + 1] << 8) / ACC_LSB_G;
            w[i] = (int16_t)(d[6 + 2 * i] | d[7 + 2 * i] << 8) / GYR_LSB_DPS;
            if (first) gs[i] = gf[i] = a[i];
            gs[i] += (a[i] - gs[i]) * 0.03f;   /* ~0.3 s: separates gravity from movement */
            gf[i] += (a[i] - gf[i]) * 0.25f;   /* ~40 ms: the tilt the game sees */
            h[i] = a[i] - gs[i];
            m2 += h[i] * h[i];
            s_raw[i] = a[i];
            s_raw[3 + i] = w[i];
        }
        first = false;
        energy += (m2 - energy) * 0.015f;
        float rms = sqrtf(energy);
        float an = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        float gn = sqrtf(gf[0] * gf[0] + gf[1] * gf[1] + gf[2] * gf[2]) + 1e-6f;
        game_motion_t m = {
            .gx = gf[1] / gn, .gy = gf[0] / gn, .gz = gf[2] / gn,
            .lx = -h[1], .ly = -h[0], .wz = w[2], .shake = rms, .valid = true,
        };
        portENTER_CRITICAL(&s_mux);
        s_m = m;
        portEXIT_CRITICAL(&s_mux);
        if (!t_start) {
            /* where the board rests now is "not handled": without this the first reading (the
             * board upright, the reference still flat) looked like a pick-up and woke him at boot */
            t_start = t;
            for (int i = 0; i < 3; i++) ref[i] = gf[i] / gn;
            ref_t = last_handled = t;
        }
        if (t - t_start < 1000000) continue;   /* let the filters settle before any gesture */

        /* handled: a deliberate turn of the board (25 degrees from where it rested) or movement */
        float dot = (ref[0] * gf[0] + ref[1] * gf[1] + ref[2] * gf[2]) / gn;
        float wmag = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
        if ((dot < 0.906f || rms > 0.15f || wmag > 70) && t - last_handled > 1500000) {
            last_handled = t;
            game_post_simple(EV_HANDLED, 0, 0);
            for (int i = 0; i < 3; i++) ref[i] = gf[i] / gn;
        }
        if (wmag > 8 || rms > 0.05f) ref_t = t;
        else if (t - ref_t > 2000000) { for (int i = 0; i < 3; i++) ref[i] = gf[i] / gn; ref_t = t; }

        /* shake */
        if (rms > SHAKE_ON && !shaking) {
            shaking = true;
            peak_rms = rms;
            shake_revs = 0;
            game_post_simple(EV_SHAKE_START, 0, 0);
            ESP_LOGI(TAG, "shake start (%.2f g)", rms);
        } else if (shaking) {
            if (rms > peak_rms) peak_rms = rms;
            int ax = fabsf(h[0]) > fabsf(h[1]) ? 0 : 1;
            int sg = h[ax] > 0.6f ? 1 : h[ax] < -0.6f ? -1 : 0;
            if (sg && sg != shake_sign) { shake_revs++; shake_sign = sg; }
            if (rms < SHAKE_OFF) {
                shaking = false;
                game_post_simple(EV_SHAKE_END, peak_rms > SHAKE_HARD ? 2 : 1, shake_revs / 2);
                ESP_LOGI(TAG, "shake end: peak %.2f g, %d shakes", peak_rms, shake_revs / 2);
            }
        }

        /* jiggle: three quick reversals of a short push, not a full shake */
        if (!shaking && t > jig_cool) {
            int ax = 0;
            for (int i = 1; i < 3; i++) if (fabsf(h[i]) > fabsf(h[ax])) ax = i;
            int sg = h[ax] > 0.45f ? 1 : h[ax] < -0.45f ? -1 : 0;
            if (sg && sg != jig_sign) {
                if (t - jig_last > 300000) { jig_n = 0; jig_t0 = t; }
                jig_n++;
                jig_sign = sg;
                jig_last = t;
                if (jig_n >= 4 && t - jig_t0 < 900000) {   /* 4 peaks = 3 reversals */
                    game_post_simple(EV_JIGGLE, 0, 0);
                    jig_n = 0;
                    jig_cool = t + 700000;
                }
            }
        }

        /* drop: free fall for 60 ms */
        if (an < 0.35f) {
            if (!drop_t) drop_t = t;
            if (t - drop_t > 60000 && t > drop_cool) {
                game_post_simple(EV_DROP, 0, 0);
                drop_cool = t + 1000000;
                ESP_LOGI(TAG, "drop");
            }
        } else {
            drop_t = 0;
        }

        /* flip: two half turns about an in-plane axis (over and back, or right round) in 2.5 s */
        for (int i = 0; i < 2; i++) {
            turn_acc[i] += w[i] * DT;
            if (fabsf(w[i]) < 20) turn_acc[i] *= 0.98f;   /* forget slow drift */
            if (fabsf(turn_acc[i]) > 150) {
                if (t - turn_t > 2500000) turns = 0;
                turns++;
                turn_t = t;
                turn_acc[0] = turn_acc[1] = 0;
                if (turns >= 2) {
                    game_post_simple(EV_FLIP, 0, 0);
                    turns = 0;
                    ESP_LOGI(TAG, "flip");
                }
            }
        }

        /* spin while lying flat: every half turn about the screen normal */
        bool flat = fabsf(m.gz) > 0.8f;
        if (flat && !shaking) {
            spin_acc += w[2] * DT;
            if (fabsf(spin_acc) >= 180) {
                spin_halves++;
                spin_acc = 0;
                game_post_simple(EV_SPIN, spin_halves, 0);
            }
            if (fabsf(w[2]) < 40) {
                if (!spin_slow_t) spin_slow_t = t;
                if (t - spin_slow_t > 400000) {
                    if (spin_halves >= 1) {
                        game_post_simple(EV_SPIN_END, spin_halves, 0);
                        ESP_LOGI(TAG, "spin: %d half turns", spin_halves);
                    }
                    spin_halves = 0;
                    spin_acc = 0;
                }
            } else {
                spin_slow_t = 0;
            }
        } else {
            spin_acc = 0;
            spin_halves = 0;
        }

        /* rocking: slow, even sways about one axis, like a cradle. A sway is a half swing: the
         * board turns 8 to 70 degrees one way in 0.3 to 1.6 s, then reverses. It counts only if
         * it is about as wide and as long as the one before, about the same axis, and the board
         * is not otherwise being moved (walking bounces). Tilting him about while you play is
         * not even, so it never adds up: the chain breaks and starts again. EV_ROCK carries the
         * number of even sways in a row, from 2. */
        if (shaking) {
            sways = 0, rk_sign = 0, rk_axis = -1;
        } else {
            for (int i = 0; i < 3; i++) rk_acc[i] += w[i] * DT;
            if (rms > rk_bump) rk_bump = rms;
            int ax = rk_axis;
            if (ax < 0) {
                ax = fabsf(w[0]) > fabsf(w[1]) ? 0 : 1;
                if (!flat && fabsf(w[2]) > fabsf(w[ax])) ax = 2;
            }
            int sg = w[ax] > 15 ? 1 : w[ax] < -15 ? -1 : 0;
            if (sg && sg != rk_sign) {
                if (rk_sign) {   /* a half swing just ended */
                    int dax = 0;
                    for (int i = 1; i < 3; i++) if (fabsf(rk_acc[i]) > fabsf(rk_acc[dax])) dax = i;
                    if (flat && dax == 2) dax = -1;   /* turning on the table is a spin, not a rock */
                    float amp = dax >= 0 ? fabsf(rk_acc[dax]) : 0, dur = (t - rk_t) / 1e6f;
                    bool ok = dax >= 0 && amp >= 8 && amp <= 70 && dur >= 0.3f && dur <= 1.6f && rk_bump < 0.25f;
                    bool even = ok && sways && dax == rk_axis && amp > rk_prev_amp * 0.6f &&
                                amp < rk_prev_amp * 1.67f && dur > rk_prev_dur * 0.7f && dur < rk_prev_dur * 1.43f;
                    sways = even ? sways + 1 : ok ? 1 : 0;
                    rk_axis = ok ? dax : -1;
                    rk_prev_amp = amp;
                    rk_prev_dur = dur;
                    if (sways >= 2) {
                        game_post_simple(EV_ROCK, sways, 0);
                        ESP_LOGI(TAG, "rock %d (%.0f deg, %.2f s)", sways, amp, dur);
                    }
                }
                rk_sign = sg;
                rk_t = t;
                rk_acc[0] = rk_acc[1] = rk_acc[2] = 0;
                rk_bump = rms;
            }
            if (rk_sign && t - rk_t > 2000000) { sways = 0; rk_sign = 0; rk_axis = -1; }   /* stopped */
        }
    }
}

esp_err_t motion_start(void)
{
    i2c_master_bus_handle_t bus = board_i2c();
    uint8_t addr = 0;
    for (uint8_t a = 0x6B; a >= 0x6A && !addr; a--)
        if (i2c_master_probe(bus, a, 20) == ESP_OK) addr = a;
    if (!addr) return ESP_ERR_NOT_FOUND;
    i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = 400000};
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev, &s_imu), TAG, "add IMU");
    uint8_t id = 0;
    wr(QMI_RESET, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));
    if (rd(QMI_WHO_AM_I, &id, 1) != ESP_OK || id != 0x05) {
        ESP_LOGW(TAG, "device at 0x%02X is not a QMI8658 (id 0x%02X)", addr, id);
        return ESP_ERR_NOT_FOUND;
    }
    ESP_RETURN_ON_ERROR(wr(QMI_CTRL1, 0x40), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(wr(QMI_CTRL2, 0x26), TAG, "ctrl2");   /* ±8 g, ~112 Hz */
    ESP_RETURN_ON_ERROR(wr(QMI_CTRL3, 0x76), TAG, "ctrl3");   /* ±2048 dps, ~112 Hz */
    ESP_RETURN_ON_ERROR(wr(QMI_CTRL7, 0x03), TAG, "ctrl7");   /* accelerometer + gyroscope */
    vTaskDelay(pdMS_TO_TICKS(60));
    xTaskCreatePinnedToCore(motion_task, "motion", 3072, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "QMI8658 at 0x%02X: accelerometer ±8 g, gyroscope ±2048 dps", addr);
    return ESP_OK;
}
