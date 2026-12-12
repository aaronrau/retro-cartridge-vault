// Touch, buttons and tilt, turned into game events (adapted from Chomp's sense.c and motion.c).
//
// Touch: CST9217 at 0x5A on the shared I2C bus, INT on GPIO 11 (low pulses while touched), RST on
// GPIO 2. A report is read with the 16-bit command 0xD000 (10 bytes: byte 5 = point count, byte
// 6 = 0xAB ack, point 0 = bytes 0-4), then acknowledged by writing D0 00 AB. The panel's axes are
// mirrored against the display, so both are flipped. Coordinates go to the game in logical
// pixels (screen / 3).
//
// Buttons: BOOT (GPIO 0, low when pressed) goes to the game as down and up, because the game
// times it itself (a tap gets in or out of a car, a hold is the handbrake or running). PWR (GPIO
// 3, high when pressed): a tap pauses, a hold of 1.5 s saves and goes dark (the PMU itself cuts
// power after 10 s).
//
// Motion: the QMI8658 at 50 Hz. Sensor +X points to the top of the screen, +Y to its left, +Z out
// of it; in screen axes the pull of gravity is (sensor y, sensor x), low-passed, for tilt steering.
// The gyroscope's Z (turning about the screen's normal, anticlockwise as you look at it, right-hand
// rule) drives the gyro wheel; its resting bias is learnt whenever the board is held still. The
// game checks the sign against gravity anyway (game.c, wheel_update).
#include "input.h"

#include <math.h>
#include <stdlib.h>
#include "board.h"
#include "cartlib.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"

static const char *TAG = "input";

#define PIN_TP_INT  11
#define PIN_TP_RST  2
#define TP_ADDR     0x5A
#define PWR_TAP_US  1000000
#define PWR_HOLD_US 1500000

static i2c_master_dev_handle_t s_tp, s_imu;
static TaskHandle_t s_task;
static volatile int s_x, s_y, s_count;
static volatile bool s_down, s_tp_irq;

/* ------------------------------------------------------------------ touch and buttons */

static void IRAM_ATTR on_edge(void *arg)
{
    BaseType_t woken = pdFALSE;
    if (arg) s_tp_irq = true;   /* the touch controller has a report */
    if (s_task) vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
}

void input_last_touch(int *x, int *y, bool *down, int *count)
{
    *x = s_x, *y = s_y, *down = s_down, *count = s_count;
}

/* Returns 1 with a point, 0 when the report says no finger, -1 on a bus error or no report. */
static int tp_read(int *x, int *y)
{
    uint8_t cmd[2] = {0xD0, 0x00}, d[10];
    if (i2c_master_transmit_receive(s_tp, cmd, 2, d, sizeof(d), 20) != ESP_OK) return -1;
    uint8_t ack[3] = {0xD0, 0x00, 0xAB};
    i2c_master_transmit(s_tp, ack, 3, 20);
    if (d[6] != 0xAB) return -1;
    int n = d[5] & 0x7F;
    if (n < 1 || (d[0] & 0x0F) != 0x06) return 0;
    int px = (d[1] << 4) | (d[3] >> 4), py = (d[2] << 4) | (d[3] & 0x0F);
    *x = LCD_W - 1 - px;
    *y = LCD_H - 1 - py;
    return 1;
}

static void post_touch(ev_type_t t, int sx, int sy)
{
    game_ev_t e = {.type = (uint8_t)t, .x = sx / 3.0f, .y = sy / 3.0f};
    game_post(&e);
}

static void input_task(void *arg)
{
    bool boot = false, pwr = false, pwr_held = false;
    int64_t pwr_t = 0, last_int = 0;
    int lx = 0, ly = 0;
    while (1) {
        /* wake on any edge; poll quickly while something is pressed (a steering finger is held
         * for a long time, so 10 ms keeps the car responsive) */
        bool busy = s_down || boot || pwr;
        ulTaskNotifyTake(pdTRUE, busy ? pdMS_TO_TICKS(10) : pdMS_TO_TICKS(200));
        int64_t now = esp_timer_get_time();

        bool b = gpio_get_level(PIN_BOOT_BTN) == 0;
        if (b != boot) {
            game_post_simple(b ? EV_BOOT_DOWN : EV_BOOT_UP, 0, 0);
            boot = b;
        }
        bool p = gpio_get_level(PIN_PWR_BTN) == 1;
        if (cartlib_combo_tick(b, p, now)) {
            cartlib_return_to_library();
        }
        if (p != pwr) {
            if (p) { pwr_t = now; pwr_held = false; }
            else if (!pwr_held && now - pwr_t < PWR_TAP_US && now - pwr_t > 15000) game_post_simple(EV_PWR_TAP, 0, 0);
            pwr = p;
        }
        if (pwr && !pwr_held && now - pwr_t > PWR_HOLD_US) {
            pwr_held = true;
            game_post_simple(EV_PWR_HOLD, 0, 0);
        }

        /* touch: read on each report the controller signals; a finger is up when a report says
         * so, or when the reports stop for 80 ms */
        if (!s_tp) continue;
        bool irq = s_tp_irq || gpio_get_level(PIN_TP_INT) == 0;
        s_tp_irq = false;
        if (irq) last_int = now;
        else if (!s_down) continue;
        else if (now - last_int < 80000) continue;   /* between reports */
        int x, y, r = tp_read(&x, &y);
        if (r < 0 && !(s_down && !irq)) continue;
        if (r == 1) {
            s_x = x, s_y = y;
            if (!s_down) {
                s_down = true;
                s_count++;
                post_touch(EV_TOUCH_DOWN, x, y);
            } else if (abs(x - lx) + abs(y - ly) >= 2) {
                post_touch(EV_TOUCH_MOVE, x, y);
            }
            lx = x, ly = y;
        } else if (s_down) {
            s_down = false;
            post_touch(EV_TOUCH_UP, lx, ly);
        }
    }
}

/* ------------------------------------------------------------------ tilt */

#define QMI_WHO_AM_I 0x00
#define QMI_CTRL1    0x02   /* bit 6: address auto-increment */
#define QMI_CTRL2    0x03   /* accelerometer full scale [6:4], rate [3:0] */
#define QMI_CTRL3    0x04   /* gyroscope full scale [6:4], rate [3:0] */
#define QMI_CTRL7    0x08   /* bit 0 accelerometer, bit 1 gyroscope */
#define QMI_AX_L     0x35   /* AX AY AZ GX GY GZ, little-endian int16 */
#define QMI_RESET    0x60
#define ACC_LSB_G    16384.0f   /* ±2 g */
#define GYR_LSB_DPS  64.0f      /* ±512 dps */

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static game_motion_t s_m;
static volatile float s_raw[3], s_gyro[3], s_bias;

static esp_err_t imu_wr(uint8_t reg, uint8_t v)
{
    uint8_t b[2] = {reg, v};
    return i2c_master_transmit(s_imu, b, 2, 50);
}

static esp_err_t imu_rd(uint8_t reg, uint8_t *d, size_t n)
{
    return i2c_master_transmit_receive(s_imu, &reg, 1, d, n, 50);
}

bool input_motion(game_motion_t *out)
{
    portENTER_CRITICAL(&s_mux);
    *out = s_m;
    portEXIT_CRITICAL(&s_mux);
    return out->valid;
}

void input_accel(float *ax, float *ay, float *az) { *ax = s_raw[0], *ay = s_raw[1], *az = s_raw[2]; }
void input_gyro(float *gx, float *gy, float *gz, float *bias)
{
    *gx = s_gyro[0], *gy = s_gyro[1], *gz = s_gyro[2], *bias = s_bias;
}

static void tilt_task(void *arg)
{
    float g[3] = {0, 0, 1}, bias = 0;
    int still = 0, seen = 0;
    bool first = true;
    TickType_t wake = xTaskGetTickCount();
    while (1) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(20));
        uint8_t d[12];
        if (imu_rd(QMI_AX_L, d, 12) != ESP_OK) continue;
        float an = 0;
        for (int i = 0; i < 3; i++) {
            float a = (int16_t)(d[2 * i] | d[2 * i + 1] << 8) / ACC_LSB_G;
            s_raw[i] = a;
            an += a * a;
            g[i] = first ? a : g[i] + (a - g[i]) * 0.3f;   /* ~60 ms: steady, still quick */
            s_gyro[i] = (int16_t)(d[6 + 2 * i] | d[7 + 2 * i] << 8) / GYR_LSB_DPS;
        }
        first = false;
        /* the gyro's resting bias: learnt while the board is still (1 g, hardly turning) */
        float wz = s_gyro[2];
        bool calm = fabsf(sqrtf(an) - 1) < 0.06f && fabsf(s_gyro[0]) < 6 && fabsf(s_gyro[1]) < 6 &&
                    fabsf(wz - bias) < (seen < 25 ? 8 : 2.5f);
        still = calm ? still + 1 : 0;
        if (still > 5) {
            bias += (wz - bias) * (seen < 25 ? 0.2f : 0.02f);   /* fast at first, then slow */
            seen++;
        }
        s_bias = bias;
        float n = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) + 1e-6f;
        game_motion_t m = {.gx = g[1] / n, .gy = g[0] / n, .gz = g[2] / n,
                           .wz = (wz - bias) * (3.14159265f / 180), .valid = true};
        portENTER_CRITICAL(&s_mux);
        s_m = m;
        portEXIT_CRITICAL(&s_mux);
    }
}

static esp_err_t tilt_start(void)
{
    i2c_master_bus_handle_t bus = board_i2c();
    uint8_t addr = 0;
    for (uint8_t a = 0x6B; a >= 0x6A && !addr; a--)
        if (i2c_master_probe(bus, a, 20) == ESP_OK) addr = a;
    if (!addr) return ESP_ERR_NOT_FOUND;
    i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = 400000};
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev, &s_imu), TAG, "add IMU");
    uint8_t id = 0;
    imu_wr(QMI_RESET, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));
    if (imu_rd(QMI_WHO_AM_I, &id, 1) != ESP_OK || id != 0x05) {
        ESP_LOGW(TAG, "device at 0x%02X is not a QMI8658 (id 0x%02X)", addr, id);
        return ESP_ERR_NOT_FOUND;
    }
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL1, 0x40), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL2, 0x06), TAG, "ctrl2");   /* ±2 g, ~117 Hz */
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL3, 0x56), TAG, "ctrl3");   /* ±512 dps, ~117 Hz */
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL7, 0x03), TAG, "ctrl7");   /* accelerometer and gyroscope */
    vTaskDelay(pdMS_TO_TICKS(80));
    xTaskCreatePinnedToCore(tilt_task, "tilt", 2560, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "QMI8658 at 0x%02X: tilt and gyro steering available", addr);
    return ESP_OK;
}

/* ------------------------------------------------------------------ start */

esp_err_t input_start(void)
{
    if (tilt_start() != ESP_OK) ESP_LOGW(TAG, "no IMU: tilt and gyro steering do nothing");

    gpio_set_intr_type(PIN_BOOT_BTN, GPIO_INTR_ANYEDGE);
    gpio_set_intr_type(PIN_PWR_BTN, GPIO_INTR_ANYEDGE);
    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    gpio_isr_handler_add(PIN_BOOT_BTN, on_edge, NULL);
    gpio_isr_handler_add(PIN_PWR_BTN, on_edge, NULL);

    gpio_config_t rst = {.pin_bit_mask = 1ULL << PIN_TP_RST, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&rst);
    gpio_set_level(PIN_TP_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TP_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(80));
    gpio_config_t irq = {.pin_bit_mask = 1ULL << PIN_TP_INT, .mode = GPIO_MODE_INPUT,
                         .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_NEGEDGE};
    gpio_config(&irq);
    gpio_isr_handler_add(PIN_TP_INT, on_edge, (void *)1);
    if (i2c_master_probe(board_i2c(), TP_ADDR, 50) == ESP_OK) {
        i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = TP_ADDR, .scl_speed_hz = 400000};
        ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(board_i2c(), &dev, &s_tp), TAG, "add touch");
        ESP_LOGI(TAG, "touch controller at 0x%02X", TP_ADDR);
    } else {
        ESP_LOGW(TAG, "no touch controller at 0x%02X: buttons only", TP_ADDR);
    }
    xTaskCreatePinnedToCore(input_task, "input", 3072, NULL, 5, &s_task, 1);
    return ESP_OK;
}
