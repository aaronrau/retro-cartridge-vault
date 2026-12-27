// Touch (CST9217 at 0x5A) + BOOT/PWR buttons + QMI8658 6-axis Gyro/Accel IMU (0x6B/0x6A).
// All I2C polling runs inside a single task (0 extra task stack, 0 I2C bus contention).
//
// QMI8658 axes on Waveshare ESP32-S3-Touch-AMOLED-1.75C (verified across Chomp/MiniGP/RingRoad):
//   Sensor +X -> top of screen, +Y -> left of screen, +Z -> out of screen.
//   In screen axes (+x right, +y down), tilt pull is (gx = g[1]/n, gy = g[0]/n, gz = g[2]/n).
#include "input.h"

#include <math.h>
#include <stdlib.h>
#include "board.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lib.h"

static const char *TAG = "input";

#define PIN_TP_INT    11
#define PIN_TP_RST    2
#define TP_ADDR       0x5A
#define PWR_TAP_US    1500000
#define PWR_HOLD_US   1500000

/* QMI8658 6-axis IMU registers */
#define QMI_WHO_AM_I  0x00
#define QMI_CTRL1     0x02 /* bit 6: address auto-increment */
#define QMI_CTRL2     0x03 /* accel full scale [6:4], ODR [3:0] */
#define QMI_CTRL3     0x04 /* gyro  full scale [6:4], ODR [3:0] */
#define QMI_CTRL7     0x08 /* bit 0 accel, bit 1 gyro */
#define QMI_AX_L      0x35 /* AX AY AZ GX GY GZ, little-endian int16 */
#define QMI_RESET     0x60
#define ACC_LSB_G     16384.0f /* +/-2 g */
#define GYR_LSB_DPS   64.0f    /* +/-512 dps */
#define IMU_PERIOD_US 20000    /* 50 Hz */

static i2c_master_dev_handle_t s_tp;
static i2c_master_dev_handle_t s_imu;
static TaskHandle_t            s_task;
static volatile bool           s_down, s_tp_irq;

static portMUX_TYPE            s_imu_mux = portMUX_INITIALIZER_UNLOCKED;
static lib_motion_t            s_mot;
static volatile float          s_raw_acc[3];
static volatile float          s_raw_gyr[3];

static void IRAM_ATTR on_edge(void *arg)
{
    BaseType_t woken = pdFALSE;
    if (arg) s_tp_irq = true;
    if (s_task) vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
}

static esp_err_t imu_wr(uint8_t reg, uint8_t v)
{
    uint8_t b[2] = {reg, v};
    return i2c_master_transmit(s_imu, b, 2, 25);
}

static esp_err_t imu_rd(uint8_t reg, uint8_t *d, size_t n)
{
    return i2c_master_transmit_receive(s_imu, &reg, 1, d, n, 25);
}

static esp_err_t imu_init(void)
{
    i2c_master_bus_handle_t bus = board_i2c();
    uint8_t addr = 0;
    for (uint8_t a = 0x6B; a >= 0x6A && !addr; a--) {
        if (i2c_master_probe(bus, a, 20) == ESP_OK) addr = a;
    }
    if (!addr) return ESP_ERR_NOT_FOUND;

    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = addr,
        .scl_speed_hz    = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &dev, &s_imu), TAG, "add IMU");

    imu_wr(QMI_RESET, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));
    uint8_t id = 0;
    if (imu_rd(QMI_WHO_AM_I, &id, 1) != ESP_OK || id != 0x05) {
        ESP_LOGW(TAG, "device at 0x%02X is not QMI8658 (id=0x%02X)", addr, id);
        i2c_master_bus_rm_device(s_imu);
        s_imu = NULL;
        return ESP_ERR_NOT_FOUND;
    }
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL1, 0x40), TAG, "ctrl1");
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL2, 0x06), TAG, "ctrl2"); /* +/-2 g, ~117 Hz */
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL3, 0x56), TAG, "ctrl3"); /* +/-512 dps, ~117 Hz */
    ESP_RETURN_ON_ERROR(imu_wr(QMI_CTRL7, 0x03), TAG, "ctrl7"); /* accel + gyro ON */
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_LOGI(TAG, "QMI8658 IMU at 0x%02X ready: +/-2g accel + +/-512dps gyro (default steering ON)", addr);
    return ESP_OK;
}

bool input_motion(lib_motion_t *out)
{
    if (!out) return false;
    portENTER_CRITICAL(&s_imu_mux);
    *out = s_mot;
    portEXIT_CRITICAL(&s_imu_mux);
    return out->valid;
}

void input_imu_raw(float accel_g[3], float gyro_dps[3])
{
    for (int i = 0; i < 3; i++) {
        if (accel_g)  accel_g[i]  = s_raw_acc[i];
        if (gyro_dps) gyro_dps[i] = s_raw_gyr[i];
    }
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

static void post_touch(ev_type_t t, int sx, int sy)
{
    lib_ev_t e = {.type = (uint8_t)t, .x = sx / 2.0f, .y = sy / 2.0f};
    lib_post(&e);
}

static void input_task(void *arg)
{
    (void)arg;
    bool boot = gpio_get_level(PIN_BOOT_BTN) == 0;
    bool pwr = gpio_get_level(PIN_PWR_BTN) == 1;
    bool pwr_held = pwr;
    int64_t pwr_t = esp_timer_get_time(), last_int = 0, last_imu = 0;
    int lx = 0, ly = 0;

    float g[3] = {0.0f, 0.0f, 1.0f};
    float gbias[3] = {0.0f, 0.0f, 0.0f};
    bool imu_first = true;
    int still = 0, seen = 0;

    while (1) {
        bool busy = s_down || boot || pwr;
        bool lp = !busy && lib_is_low_power();
        int64_t imu_period = lp ? 150000LL : IMU_PERIOD_US; /* 50 Hz normal -> ~6.7 Hz in Low Power Mode */
        TickType_t wait_ticks = busy ? pdMS_TO_TICKS(12)
                              : (s_imu ? pdMS_TO_TICKS(lp ? 150 : 20) : pdMS_TO_TICKS(200));
        ulTaskNotifyTake(pdTRUE, wait_ticks);
        int64_t now = esp_timer_get_time();

        /* 1. Hardware buttons (BOOT & PWR) */
        bool b = gpio_get_level(PIN_BOOT_BTN) == 0;
        if (b != boot) {
            lib_post_simple(b ? EV_BOOT_DOWN : EV_BOOT_UP, 0, 0);
            boot = b;
        }
        bool p = gpio_get_level(PIN_PWR_BTN) == 1;
        if (p != pwr) {
            if (p) { pwr_t = now; pwr_held = false; }
            else if (!pwr_held && now - pwr_t < PWR_TAP_US && now - pwr_t > 15000)
                lib_post_simple(EV_PWR_TAP, 0, 0);
            pwr = p;
        }
        if (pwr && !pwr_held && now - pwr_t > PWR_HOLD_US) {
            pwr_held = true;
            lib_post_simple(EV_PWR_HOLD, 0, 0);
        }

        /* 2. 6-axis QMI8658 IMU (Gyro + Accel) on shared I2C bus (throttled in Low Power Mode) */
        if (s_imu && (imu_first || now - last_imu >= imu_period)) {
            last_imu = now;
            uint8_t d[12];
            if (imu_rd(QMI_AX_L, d, 12) == ESP_OK) {
                float a[3], w[3], an2 = 0.0f;
                for (int i = 0; i < 3; i++) {
                    a[i] = (int16_t)(d[2 * i] | (d[2 * i + 1] << 8)) / ACC_LSB_G;
                    w[i] = (int16_t)(d[6 + 2 * i] | (d[7 + 2 * i] << 8)) / GYR_LSB_DPS;
                    s_raw_acc[i] = a[i];
                    s_raw_gyr[i] = w[i];
                    an2 += a[i] * a[i];
                    g[i] = imu_first ? a[i] : g[i] + (a[i] - g[i]) * 0.32f; /* ~55 ms smooth & snappy */
                }
                imu_first = false;

                /* Learn resting 3-axis gyro bias while watch is calm (~1 g, low rotation) */
                bool calm = fabsf(sqrtf(an2) - 1.0f) < 0.06f &&
                            fabsf(w[0] - gbias[0]) < (seen < 25 ? 8.0f : 3.0f) &&
                            fabsf(w[1] - gbias[1]) < (seen < 25 ? 8.0f : 3.0f) &&
                            fabsf(w[2] - gbias[2]) < (seen < 25 ? 8.0f : 3.0f);
                still = calm ? still + 1 : 0;
                if (still > 5) {
                    float alpha = (seen < 25) ? 0.20f : 0.02f;
                    for (int i = 0; i < 3; i++) gbias[i] += (w[i] - gbias[i]) * alpha;
                    seen++;
                }

                float n = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) + 1e-6f;
                lib_motion_t m = {
                    .gx    = g[1] / n,
                    .gy    = g[0] / n,
                    .gz    = g[2] / n,
                    .wx    = w[0] - gbias[0],
                    .wy    = w[1] - gbias[1],
                    .wz    = w[2] - gbias[2],
                    .valid = true,
                };
                portENTER_CRITICAL(&s_imu_mux);
                s_mot = m;
                portEXIT_CRITICAL(&s_imu_mux);
            }
        }

        /* 3. Capacitive touch (CST9217) */
        if (!s_tp) continue;
        bool irq = s_tp_irq || gpio_get_level(PIN_TP_INT) == 0;
        s_tp_irq = false;
        if (irq) last_int = now;
        else if (!s_down) continue;
        else if (now - last_int < 80000) continue;
        int x, y, r = tp_read(&x, &y);
        if (r < 0 && !(s_down && !irq)) continue;
        if (r == 1) {
            if (!s_down) { s_down = true; post_touch(EV_TOUCH_DOWN, x, y); }
            else if (abs(x - lx) + abs(y - ly) >= 2) post_touch(EV_TOUCH_MOVE, x, y);
            lx = x; ly = y;
        } else if (s_down) {
            s_down = false;
            post_touch(EV_TOUCH_UP, lx, ly);
        }
    }
}

esp_err_t input_start(void)
{
    if (imu_init() != ESP_OK) {
        ESP_LOGW(TAG, "QMI8658 IMU unavailable; touch walking only");
    }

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
    } else {
        ESP_LOGW(TAG, "touch controller not found");
    }
    xTaskCreatePinnedToCore(input_task, "input", 3584, NULL, 5, &s_task, 1);
    return ESP_OK;
}
