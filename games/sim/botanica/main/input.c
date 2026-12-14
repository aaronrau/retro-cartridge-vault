// BOTANICA 3D — Native 1:1 464x464 CST9217 Touch, BOOT/PWR Buttons & 50 Hz 6-Axis QMI8658 Gyro Fusion.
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

static void IRAM_ATTR on_edge(void *arg)
{
    BaseType_t woken = pdFALSE;
    if (arg) s_tp_irq = true;
    if (s_task) vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
}

void input_last_touch(int *x, int *y, bool *down, int *count)
{
    *x = s_x; *y = s_y; *down = s_down; *count = s_count;
}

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

/* Native 1:1 464x464 coordinates */
static void post_touch(ev_type_t t, int sx, int sy)
{
    if (sx < 0) sx = 0; else if (sx >= LW) sx = LW - 1;
    if (sy < 0) sy = 0; else if (sy >= LH) sy = LH - 1;
    game_ev_t e = {.type = (uint8_t)t, .x = (float)sx, .y = (float)sy};
    game_post(&e);
}

static void input_task(void *arg)
{
    (void)arg;
    bool boot = false, pwr = false, pwr_held = false;
    int64_t pwr_t = 0, last_int = 0;
    int lx = 0, ly = 0;
    while (1) {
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
            else if (!pwr_held && now - pwr_t < PWR_TAP_US && now - pwr_t > 15000) {
                game_post_simple(EV_PWR_TAP, 0, 0);
            }
            pwr = p;
        }
        if (pwr && !pwr_held && now - pwr_t > PWR_HOLD_US) {
            pwr_held = true;
            game_post_simple(EV_PWR_HOLD, 0, 0);
        }

        if (!s_tp) continue;
        bool irq = s_tp_irq || gpio_get_level(PIN_TP_INT) == 0;
        s_tp_irq = false;
        if (irq) last_int = now;
        else if (!s_down) continue;
        else if (now - last_int < 80000) continue;

        int x, y, r = tp_read(&x, &y);
        if (r < 0 && !(s_down && !irq)) continue;
        if (r == 1) {
            s_x = x; s_y = y;
            if (!s_down) {
                s_down = true;
                s_count++;
                post_touch(EV_TOUCH_DOWN, x, y);
            } else if (abs(x - lx) + abs(y - ly) >= 3) {
                post_touch(EV_TOUCH_MOVE, x, y);
            }
            lx = x; ly = y;
        } else if (s_down) {
            s_down = false;
            post_touch(EV_TOUCH_UP, lx, ly);
        }
    }
}

/* ---------------- 6-Axis QMI8658 IMU (3-Axis Gravity + 3-Axis Bias-Calibrated Gyro) ---------------- */

#define QMI_WHO_AM_I 0x00
#define QMI_CTRL1    0x02
#define QMI_CTRL2    0x03
#define QMI_CTRL3    0x04
#define QMI_CTRL7    0x08
#define QMI_AX_L     0x35
#define QMI_RESET    0x60
#define ACC_LSB_G    16384.0f
#define GYR_LSB_DPS  64.0f

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static game_motion_t s_m;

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

static void tilt_task(void *arg)
{
    (void)arg;
    float g[3] = {0, 0, 1}, bias[3] = {0, 0, 0};
    int still = 0, seen = 0;
    bool first = true;
    TickType_t wake = xTaskGetTickCount();

    while (1) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(20));
        uint8_t d[12];
        if (imu_rd(QMI_AX_L, d, 12) != ESP_OK) continue;
        float an = 0.0f, gy[3];
        for (int i = 0; i < 3; i++) {
            float a = (int16_t)(d[2 * i] | (d[2 * i + 1] << 8)) / ACC_LSB_G;
            an += a * a;
            g[i] = first ? a : g[i] + (a - g[i]) * 0.28f;
            gy[i] = (int16_t)(d[6 + 2 * i] | (d[7 + 2 * i] << 8)) / GYR_LSB_DPS;
        }
        first = false;

        /* Auto-calibrate all 3 gyro axes whenever watch is still */
        float gmag = fabsf(gy[0] - bias[0]) + fabsf(gy[1] - bias[1]) + fabsf(gy[2] - bias[2]);
        bool calm = fabsf(sqrtf(an) - 1.0f) < 0.06f && gmag < (seen < 25 ? 18.0f : 6.0f);
        still = calm ? still + 1 : 0;
        if (still > 5) {
            float alpha = seen < 25 ? 0.20f : 0.025f;
            for (int i = 0; i < 3; i++) bias[i] += (gy[i] - bias[i]) * alpha;
            seen++;
        }

        float n = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) + 1e-6f;
        const float D2R = 3.14159265f / 180.0f;
        game_motion_t m = {
            .gx = g[1] / n,
            .gy = g[0] / n,
            .gz = g[2] / n,
            .wx = (gy[0] - bias[0]) * D2R,
            .wy = (gy[1] - bias[1]) * D2R,
            .wz = (gy[2] - bias[2]) * D2R,
            .valid = true,
        };
        portENTER_CRITICAL(&s_mux);
        s_m = m;
        portEXIT_CRITICAL(&s_mux);
    }
}

static esp_err_t tilt_start(void)
{
    i2c_master_bus_handle_t bus = board_i2c();
    uint8_t addr = 0;
    for (uint8_t a = 0x6B; a >= 0x6A && !addr; a--) {
        if (i2c_master_probe(bus, a, 20) == ESP_OK) addr = a;
    }
    if (!addr) return ESP_ERR_NOT_FOUND;
    i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = addr, .scl_speed_hz = 400000};
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev, &s_imu), TAG, "add IMU");
    uint8_t id = 0;
    imu_wr(QMI_RESET, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));
    if (imu_rd(QMI_WHO_AM_I, &id, 1) != ESP_OK || id != 0x05) return ESP_ERR_NOT_FOUND;
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL1, 0x40), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL2, 0x06), TAG, "ctrl2");
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL3, 0x56), TAG, "ctrl3");
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL7, 0x03), TAG, "ctrl7");
    vTaskDelay(pdMS_TO_TICKS(80));
    xTaskCreatePinnedToCore(tilt_task, "tilt", 2560, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "QMI8658 at 0x%02X ready for 6-axis 3D orbit gyro", addr);
    return ESP_OK;
}

esp_err_t input_start(void)
{
    if (tilt_start() != ESP_OK) ESP_LOGW(TAG, "no IMU detected; touch drag active");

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
        ESP_LOGI(TAG, "CST9217 touch ready (native 464x464 1:1)");
    } else {
        ESP_LOGW(TAG, "touch absent; buttons only");
    }
    xTaskCreatePinnedToCore(input_task, "input", 3072, NULL, 5, &s_task, 1);
    return ESP_OK;
}
