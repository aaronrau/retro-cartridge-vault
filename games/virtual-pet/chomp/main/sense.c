// Touch and buttons.
//
// Touch: CST9217 at 0x5A on the shared I2C bus, INT on GPIO 11 (low pulses while touched),
// RST on GPIO 2. A report is read with the 16-bit command 0xD000 (10 bytes: byte 5 = point
// count, byte 6 = 0xAB ack, point 0 = bytes 0-4), then acknowledged by writing D0 00 AB. The
// panel's axes are mirrored against the display, so both are flipped. Coordinates go to the
// game in logical pixels (screen / 3).
//
// Buttons: BOOT (GPIO 0, low when pressed) and PWR (GPIO 3, high when pressed) by edge
// interrupt. A BOOT press shorter than 250 ms is a tap (the voice task only starts listening
// after 256 ms of holding). PWR: a tap toggles the big light; a hold of 1.5 s says "going dark"
// and saves (the PMU itself cuts power after 10 s).
#include "sense.h"

#include "board.h"
#include "cartlib.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game.h"

static const char *TAG = "sense";

#define PIN_TP_INT 11
#define PIN_TP_RST 2
#define TP_ADDR    0x5A
#define BOOT_TAP_US 155000
#define PWR_TAP_US  1000000
#define PWR_HOLD_US 1500000

static i2c_master_dev_handle_t s_tp;
static TaskHandle_t s_task;
static volatile int s_x, s_y, s_count;
static volatile bool s_down, s_tp_irq;

static void IRAM_ATTR on_edge(void *arg)
{
    BaseType_t woken = pdFALSE;
    if (arg) s_tp_irq = true;   /* the touch controller has a report */
    if (s_task) vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
}

bool sense_probe(uint8_t raw[10])
{
    uint8_t cmd[2] = {0xD0, 0x00};
    return s_tp && i2c_master_transmit_receive(s_tp, cmd, 2, raw, 10, 20) == ESP_OK;
}

void sense_last_touch(int *x, int *y, bool *down, int *count)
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

static void sense_task(void *arg)
{
    bool boot = false, pwr = false, pwr_held = false;
    int64_t boot_t = 0, pwr_t = 0, last_int = 0;
    int lx = 0, ly = 0;
    while (1) {
        /* wake on any edge; poll quickly while something is pressed */
        bool busy = s_down || boot || pwr;
        ulTaskNotifyTake(pdTRUE, busy ? pdMS_TO_TICKS(15) : pdMS_TO_TICKS(200));
        int64_t now = esp_timer_get_time();

        /* buttons (levels, debounced by the poll period) */
        bool b = gpio_get_level(PIN_BOOT_BTN) == 0;
        if (b != boot) {
            if (b) boot_t = now;
            else if (now - boot_t < BOOT_TAP_US && now - boot_t > 15000) game_post_simple(EV_BOOT_TAP, 0, 0);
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

        /* touch: read on each report the controller signals (INT pulses low while touched); a
         * finger is up when a report says so, or when the reports stop for 80 ms */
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

esp_err_t sense_start(void)
{
    /* buttons: both edges */
    gpio_set_intr_type(PIN_BOOT_BTN, GPIO_INTR_ANYEDGE);
    gpio_set_intr_type(PIN_PWR_BTN, GPIO_INTR_ANYEDGE);
    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return err;
    gpio_isr_handler_add(PIN_BOOT_BTN, on_edge, NULL);
    gpio_isr_handler_add(PIN_PWR_BTN, on_edge, NULL);

    /* touch controller: reset, then INT as a falling-edge interrupt */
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
    xTaskCreatePinnedToCore(sense_task, "sense", 3072, NULL, 5, &s_task, 1);
    return ESP_OK;
}
