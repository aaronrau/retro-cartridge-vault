#include "board.h"

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "driver/rtc_io.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_codec_dev_defaults.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_rom_sys.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "board";

static i2c_master_bus_handle_t s_i2c;
static i2c_master_dev_handle_t s_pmu;
static esp_lcd_panel_io_handle_t s_lcd_io;
static esp_lcd_panel_handle_t s_panel;
static board_flush_done_cb_t s_flush_cb;
static void *s_flush_ctx;
static esp_codec_dev_handle_t s_spk, s_mic;
static int s_volume = 70;
static volatile bool s_powering_off = false;

/* Shared Push-to-Talk speech-bubble overlay state */
static volatile int      s_vov_mode = 0;
static volatile uint8_t  s_vov_level = 0;
static volatile uint32_t s_vov_gen = 0;
static volatile int64_t  s_vov_pulse_us = 0;
static char              s_vov_name[12] = "";

/* Cooperative audio I2S shim (clean speaker takeover during PTT playback + passive mic tap) */
static const audio_codec_data_if_t *s_real_data_if = NULL;
static void *volatile               s_voice_owner = NULL;
static StaticSemaphore_t            s_spk_mtx_buf;
static SemaphoreHandle_t            s_spk_mtx = NULL;
static board_mic_tap_cb_t volatile  s_mic_tap_cb = NULL;
static void *volatile               s_mic_tap_owner = NULL;
static volatile int64_t             s_ext_mic_last_us = 0;

/* ---------------------------------------------------------------- PMU (AXP2101) */

#define AXP2101_ADDR         0x34
#define AXP2101_REG_CHIP_ID  0x03
#define AXP2101_REG_DC_ONOFF 0x80  /* bit0 = DCDC1 */
#define AXP2101_REG_LDO_ONOFF 0x90 /* bit0 = ALDO1 */
#define AXP2101_REG_ALDO1_V  0x92  /* bits[4:0]: (mV - 500) / 100 */

static esp_err_t pmu_read(uint8_t reg, uint8_t *val)
{
    return i2c_master_transmit_receive(s_pmu, &reg, 1, val, 1, 100);
}

static esp_err_t pmu_write(uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = {reg, val};
    return i2c_master_transmit(s_pmu, buf, 2, 100);
}

static esp_err_t pmu_init_speed(uint32_t hz)
{
    if (s_pmu) {
        i2c_master_bus_rm_device(s_pmu);
        s_pmu = NULL;
    }
    i2c_device_config_t dev = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AXP2101_ADDR,
        .scl_speed_hz = hz,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(s_i2c, &dev, &s_pmu), TAG, "add PMU");

    uint8_t id = 0, dc = 0, ldo = 0, v = 0;
    ESP_RETURN_ON_ERROR(pmu_read(AXP2101_REG_CHIP_ID, &id), TAG, "PMU not responding");
    pmu_read(AXP2101_REG_DC_ONOFF, &dc);
    pmu_read(AXP2101_REG_LDO_ONOFF, &ldo);
    pmu_read(AXP2101_REG_ALDO1_V, &v);
    ESP_LOGI(TAG, "AXP2101 id=0x%02X DCDC=0x%02X LDO=0x%02X ALDO1=%d mV (@ %lu Hz)",
             id, dc, ldo, 500 + (v & 0x1F) * 100, (unsigned long)hz);

    /* ALDO1 = 3.3 V powers the mic ADC and the DAC's analog side. DCDC1 must stay on. */
    ESP_RETURN_ON_ERROR(pmu_write(AXP2101_REG_ALDO1_V, (v & 0xE0) | ((3300 - 500) / 100)), TAG, "ALDO1 V");
    ESP_RETURN_ON_ERROR(pmu_write(AXP2101_REG_LDO_ONOFF, ldo | 0x01), TAG, "ALDO1 on");
    if (!(dc & 0x01)) {
        ESP_LOGW(TAG, "DCDC1 reported off; enabling");
        pmu_write(AXP2101_REG_DC_ONOFF, dc | 0x01);
    }
    /* PWR key timing (reg 0x27):
     *   bits 1:0 = 00 -> 128 ms short press powers the watch ON cleanly from off state
     *   bits 3:2 = 11 -> 10 s emergency hardware force-off so our 1.5 s hold always saves first */
    uint8_t key = 0;
    if (pmu_read(0x27, &key) == ESP_OK) {
        uint8_t want = (uint8_t)((key & ~0x0Fu) | 0x0Cu);
        if (key != want) pmu_write(0x27, want);
    }
    /* Enable AXP2101 VBAT + VBUS ADC (reg 0x30 bits 0,2) and battery detection (reg 0x68 bit 0)
     * so live battery percentage & voltage are immediately readable without blocking. */
    uint8_t adc = 0, det = 0;
    if (pmu_read(0x30, &adc) == ESP_OK && (adc & 0x05u) != 0x05u) {
        pmu_write(0x30, (uint8_t)(adc | 0x05u));
    }
    if (pmu_read(0x68, &det) == ESP_OK && !(det & 0x01u)) {
        pmu_write(0x68, (uint8_t)(det | 0x01u));
    }
    return ESP_OK;
}

static void i2c_bus_recover(void)
{
    /* Release RTC pad isolation from deep sleep and bit-bang 9 SCL recovery clocks + STOP
     * so any slave left holding SDA low after a reset/sleep releases the shared I2C bus. */
    rtc_gpio_deinit(PIN_I2C_SCL);
    rtc_gpio_deinit(PIN_I2C_SDA);
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_I2C_SCL) | (1ULL << PIN_I2C_SDA),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(PIN_I2C_SCL, 1);
    gpio_set_level(PIN_I2C_SDA, 1);
    esp_rom_delay_us(50);
    int scl0 = gpio_get_level(PIN_I2C_SCL), sda0 = gpio_get_level(PIN_I2C_SDA);
    for (int i = 0; i < 16; i++) {
        gpio_set_level(PIN_I2C_SCL, 0);
        esp_rom_delay_us(15);
        gpio_set_level(PIN_I2C_SCL, 1);
        esp_rom_delay_us(15);
    }
    /* Generate clean STOP condition: SDA low -> SCL high -> SDA high */
    gpio_set_level(PIN_I2C_SDA, 0);
    esp_rom_delay_us(15);
    gpio_set_level(PIN_I2C_SCL, 1);
    esp_rom_delay_us(15);
    gpio_set_level(PIN_I2C_SDA, 1);
    esp_rom_delay_us(50);
    int scl1 = gpio_get_level(PIN_I2C_SCL), sda1 = gpio_get_level(PIN_I2C_SDA);
    ESP_LOGI(TAG, "I2C bus recover: before SCL=%d SDA=%d -> after SCL=%d SDA=%d", scl0, sda0, scl1, sda1);
}

static esp_err_t pmu_init(void)
{
    if (pmu_init_speed(100000) == ESP_OK) return ESP_OK;
    ESP_LOGW(TAG, "PMU 100 kHz failed; retrying recovery @ 25 kHz then 10 kHz to restore ALDO1...");
    if (pmu_init_speed(25000) == ESP_OK || pmu_init_speed(10000) == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(30)); /* let ALDO1 rail stabilize */
        pmu_init_speed(100000);
        return ESP_OK;
    }
    return ESP_FAIL;
}

bool board_on_cable(void)
{
    uint8_t st = 0;
    return s_pmu && pmu_read(0x00, &st) == ESP_OK && (st & 0x20);
}

bool board_battery_read(board_battery_t *out)
{
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->percent = -1;
    if (!s_pmu) return false;

    uint8_t st1 = 0, st2 = 0, pct = 0xFF, bh = 0, bl = 0;
    if (pmu_read(0x00, &st1) != ESP_OK || pmu_read(0x01, &st2) != ESP_OK) {
        return false;
    }
    pmu_read(0xA4, &pct);
    pmu_read(0x34, &bh);
    pmu_read(0x35, &bl);

    out->valid = true;
    out->usb = (st1 & 0x20u) != 0;
    out->present = (st1 & 0x08u) != 0;
    out->charging = out->present && (((st2 >> 5) & 0x03u) == 1u);
    out->mv = out->present ? (((int)(bh & 0x3Fu) << 8) | bl) : 0;

    if (out->present) {
        int p = (pct <= 100u) ? (int)pct : -1;
        /* Fallback to LiPo voltage estimate if fuel gauge has not initialized yet */
        if (p < 0 || (p == 0 && out->mv >= 3400)) {
            if (out->mv > 0) {
                p = (out->mv - 3300) * 100 / (4150 - 3300);
                if (p < 0) p = 0;
                if (p > 100) p = 100;
            } else {
                p = 0;
            }
        }
        out->percent = p;
    }
    return true;
}

/* ---------------------------------------------------------------- init */

esp_err_t board_init(void)
{
    i2c_bus_recover();

    i2c_master_bus_config_t bus = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_I2C_SDA,
        .scl_io_num = PIN_I2C_SCL,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus, &s_i2c), TAG, "i2c bus");

    /* Wake AXP2101 & restore ALDO1 FIRST before probing other I2C peripherals! */
    esp_err_t pmu_err = pmu_init();
    if (pmu_err != ESP_OK) {
        ESP_LOGE(TAG, "PMU unreachable on I2C (continuing so display/USB stay responsive!)");
    }

    char found[128] = "";
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (i2c_master_probe(s_i2c, a, 20) == ESP_OK) {
            size_t n = strlen(found);
            snprintf(found + n, sizeof(found) - n, " 0x%02X", a);
        }
    }
    ESP_LOGI(TAG, "I2C devices:%s", found[0] ? found : " none");

    /* Release RTC pad mux if waking from USB deep-sleep EXT0 wakeup on PIN_PWR_BTN */
    rtc_gpio_deinit(PIN_PWR_BTN);
    gpio_config_t btn = {
        .pin_bit_mask = (1ULL << PIN_BOOT_BTN) | (1ULL << PIN_PWR_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,  /* external pull-up on BOOT, pull-down on PWR */
    };
    gpio_config(&btn);
    gpio_set_pull_mode(PIN_BOOT_BTN, GPIO_PULLUP_ONLY);
    return ESP_OK;
}

bool board_boot_pressed(void)
{
    return gpio_get_level(PIN_BOOT_BTN) == 0;
}

/* ---------------------------------------------------------------- display */

static const co5300_lcd_init_cmd_t s_lcd_init[] = {
    {0xFE, (uint8_t[]){0x20}, 1, 0},
    {0x19, (uint8_t[]){0x10}, 1, 0},
    {0x1C, (uint8_t[]){0xA0}, 1, 0},
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0},   /* RGB565 */
    {0x35, (uint8_t[]){0x00}, 1, 0},   /* tearing effect line on */
    {0x53, (uint8_t[]){0x20}, 1, 0},
    {0x51, (uint8_t[]){0xFF}, 1, 0},   /* brightness */
    {0x63, (uint8_t[]){0xFF}, 1, 0},
    {0x2A, (uint8_t[]){0x00, 0x06, 0x01, 0xD7}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xD1}, 4, 600},
    {0x11, NULL, 0, 600},              /* sleep out */
    {0x29, NULL, 0, 0},                /* display on */
};

static bool IRAM_ATTR on_color_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx)
{
    return s_flush_cb ? s_flush_cb(s_flush_ctx) : false;
}

esp_err_t board_display_init(size_t max_strip_bytes, board_flush_done_cb_t done_cb, void *ctx)
{
    s_flush_cb = done_cb;
    s_flush_ctx = ctx;

    const spi_bus_config_t bus = CO5300_PANEL_BUS_QSPI_CONFIG(PIN_LCD_SCLK, PIN_LCD_D0, PIN_LCD_D1,
                                                             PIN_LCD_D2, PIN_LCD_D3, max_strip_bytes);
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi bus");

    esp_lcd_panel_io_spi_config_t io_cfg = CO5300_PANEL_IO_QSPI_CONFIG(PIN_LCD_CS, on_color_done, NULL);
    io_cfg.trans_queue_depth = 4;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &s_lcd_io),
                        TAG, "panel io");

    co5300_vendor_config_t vendor = {
        .init_cmds = s_lcd_init,
        .init_cmds_size = sizeof(s_lcd_init) / sizeof(s_lcd_init[0]),
        .flags.use_qspi_interface = 1,
    };
    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_co5300(s_lcd_io, &panel_cfg, &s_panel), TAG, "panel");
    esp_lcd_panel_set_gap(s_panel, 6, 0);   /* the glass starts at column 6 */
    esp_lcd_panel_reset(s_panel);
    esp_lcd_panel_init(s_panel);
    esp_lcd_panel_disp_on_off(s_panel, true);
    ESP_LOGI(TAG, "CO5300 %dx%d ready", LCD_W, LCD_H);
    return ESP_OK;
}

/* ---------------------------------------------------------------- voice speech-bubble overlay */

static inline uint16_t vov_be565(uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t v = (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
    return (uint16_t)((v >> 8) | (v << 8));
}

/* Compact 5x7 uppercase ASCII bitmap font (columns 0..4, bit 0 = top row, bit 6 = bottom row) */
static void vov_glyph5x7(char c, uint8_t out[5])
{
    static const uint8_t AZ[26][5] = {
        {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22}, /* A B C */
        {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, /* D E F */
        {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, /* G H I */
        {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40}, /* J K L */
        {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E}, /* M N O */
        {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, /* P Q R */
        {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, /* S T U */
        {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63}, /* V W X */
        {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43},                             /* Y Z */
    };
    static const uint8_t DIG[10][5] = {
        {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, /* 0 1 2 */
        {0x21,0x41,0x45,0x4B,0x31}, {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, /* 3 4 5 */
        {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03}, {0x36,0x49,0x49,0x49,0x36}, /* 6 7 8 */
        {0x06,0x49,0x49,0x29,0x1E},                                                         /* 9 */
    };
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') { memcpy(out, AZ[c - 'A'], 5); return; }
    if (c >= '0' && c <= '9') { memcpy(out, DIG[c - '0'], 5); return; }
    memset(out, 0, 5);
    if (c == '!') { out[2] = 0x5F; }
    else if (c == '-') { out[1] = out[2] = out[3] = 0x08; }
    else if (c == '_') { out[0] = out[1] = out[2] = out[3] = out[4] = 0x40; }
    else if (c == '.') { out[2] = 0x60; }
}

static inline void vov_putpx(uint16_t *buf, int x0, int y0, int w, int h, int sx, int sy, uint16_t col)
{
    int dx = sx - x0, dy = sy - y0;
    if ((unsigned)dx < (unsigned)w && (unsigned)dy < (unsigned)h) {
        buf[dy * w + dx] = col;
    }
}

static void vov_fill_rect(uint16_t *buf, int x0, int y0, int w, int h, int rx0, int ry0, int rx1, int ry1, uint16_t col)
{
    int ax0 = rx0 < x0 ? x0 : rx0;
    int ay0 = ry0 < y0 ? y0 : ry0;
    int ax1 = rx1 > x0 + w ? x0 + w : rx1;
    int ay1 = ry1 > y0 + h ? y0 + h : ry1;
    for (int y = ay0; y < ay1; y++) {
        uint16_t *row = buf + (y - y0) * w;
        for (int x = ax0; x < ax1; x++) row[x - x0] = col;
    }
}

static void vov_composite_strip(int x0, int y0, int x1, int y1, uint16_t *buf)
{
    /* Rounded speech bubble in top circular safe arc: x=148..318, y=40..84 + tail y=84..94 */
    const int BX0 = 148, BX1 = 318, BY0 = 40, BY1 = 84, TAIL_Y1 = 94;
    int mode = s_vov_mode;
    if (mode == 0) return;
    if (x1 <= BX0 || x0 >= BX1 || y1 <= BY0 || y0 >= TAIL_Y1) return;

    int w = x1 - x0, h = y1 - y0;
    uint16_t c_ink = vov_be565(18, 14, 34);
    uint16_t c_rim = (mode == 1) ? vov_be565(255, 86, 102)
                   : (mode == 2) ? vov_be565(64, 240, 176)
                                 : vov_be565(255, 214, 72);
    uint16_t c_bg  = (mode == 3) ? vov_be565(255, 248, 232) : vov_be565(22, 28, 52);
    uint16_t c_txt = (mode == 3) ? vov_be565(20, 22, 46)
                   : (mode == 2) ? vov_be565(96, 255, 198)
                                 : vov_be565(255, 255, 255);

    /* 1. Rounded pill body (8px chamfered corners) */
    int cy0 = BY0 < y0 ? y0 : BY0;
    int cy1 = BY1 > y1 ? y1 : BY1;
    for (int sy = cy0; sy < cy1; sy++) {
        int dy_edge = (sy - BY0 < BY1 - 1 - sy) ? (sy - BY0) : (BY1 - 1 - sy);
        int inset = (dy_edge < 8) ? (8 - dy_edge) : 0;
        if (inset > 6) inset = 6;
        int lx0 = BX0 + inset, lx1 = BX1 - inset;
        int sx0 = lx0 < x0 ? x0 : lx0;
        int sx1 = lx1 > x1 ? x1 : lx1;
        uint16_t *row = buf + (sy - y0) * w;
        for (int sx = sx0; sx < sx1; sx++) {
            int dx_edge = (sx - lx0 < lx1 - 1 - sx) ? (sx - lx0) : (lx1 - 1 - sx);
            int d = (dx_edge < dy_edge) ? dx_edge : dy_edge;
            uint16_t col = (d < 2) ? c_ink : (d < 4) ? c_rim : c_bg;
            row[sx - x0] = col;
        }
    }

    /* 2. Speech-bubble downward pointer tail (centered at x=233, y=84..94) */
    if (mode == 3 || mode == 1) {
        int ty0 = BY1 < y0 ? y0 : BY1;
        int ty1 = TAIL_Y1 > y1 ? y1 : TAIL_Y1;
        for (int sy = ty0; sy < ty1; sy++) {
            int hw = TAIL_Y1 - sy;
            int lx0 = 233 - hw, lx1 = 233 + hw + 1;
            int sx0 = lx0 < x0 ? x0 : lx0;
            int sx1 = lx1 > x1 ? x1 : lx1;
            uint16_t *row = buf + (sy - y0) * w;
            for (int sx = sx0; sx < sx1; sx++) {
                int d = (sx - lx0 < lx1 - 1 - sx) ? (sx - lx0) : (lx1 - 1 - sx);
                row[sx - x0] = (d < 2) ? c_ink : (d < 4) ? c_rim : c_bg;
            }
        }
    }

    /* 3. Left status icon (x=158..190, y=50..74) */
    int phase = (int)((esp_timer_get_time() / 160000LL) % 3);
    if (mode == 3) {
        /* Crisp speaker horn + animated 3-arc soundwaves */
        uint16_t c_spk = vov_be565(34, 42, 78);
        uint16_t c_wv  = vov_be565(24, 168, 224);
        vov_fill_rect(buf, x0, y0, w, h, 160, 58, 167, 67, c_spk);
        for (int k = 0; k < 6; k++) {
            vov_fill_rect(buf, x0, y0, w, h, 167 + k, 58 - k, 168 + k, 67 + k, c_spk);
        }
        if (phase >= 0) vov_fill_rect(buf, x0, y0, w, h, 176, 58, 179, 67, c_wv);
        if (phase >= 1) vov_fill_rect(buf, x0, y0, w, h, 181, 54, 184, 71, c_wv);
        if (phase >= 2) vov_fill_rect(buf, x0, y0, w, h, 186, 51, 189, 74, c_wv);
    } else if (mode == 1) {
        /* Red live mic dot + 4 reactive equalizer level bars */
        uint16_t c_dot = (phase == 0) ? vov_be565(255, 64, 80) : vov_be565(255, 130, 140);
        vov_fill_rect(buf, x0, y0, w, h, 160, 56, 172, 68, c_dot);
        int lvl = (int)s_vov_level;
        for (int b = 0; b < 4; b++) {
            int bh = 4 + ((lvl * (b + 2)) >> 6);
            if (bh > 18) bh = 18;
            uint16_t bc = (b < 2) ? vov_be565(72, 240, 150) : vov_be565(255, 214, 72);
            vov_fill_rect(buf, x0, y0, w, h, 175 + b * 4, 71 - bh, 178 + b * 4, 71, bc);
        }
    } else {
        /* Mint checkmark */
        uint16_t c_ok = vov_be565(64, 240, 176);
        for (int k = 0; k < 5; k++) vov_fill_rect(buf, x0, y0, w, h, 162 + k, 62 + k, 165 + k, 65 + k, c_ok);
        for (int k = 0; k < 10; k++) vov_fill_rect(buf, x0, y0, w, h, 167 + k, 66 - k, 170 + k, 69 - k, c_ok);
    }

    /* 4. Right label text at 2x scale (10x14 px per char, max 9 chars) */
    char label[12];
    if (mode == 1)      snprintf(label, sizeof(label), "TALKING");
    else if (mode == 2) snprintf(label, sizeof(label), "SENT!");
    else                snprintf(label, sizeof(label), "%.9s", s_vov_name[0] ? s_vov_name : "VOICE");

    int len = (int)strlen(label);
    if (len > 9) len = 9;
    int tx = 196;
    int ty = 55;
    for (int ci = 0; ci < len; ci++) {
        uint8_t cols[5];
        vov_glyph5x7(label[ci], cols);
        for (int cx = 0; cx < 5; cx++) {
            uint8_t bits = cols[cx];
            for (int cy = 0; cy < 7; cy++) {
                if (bits & (1u << cy)) {
                    int px = tx + cx * 2;
                    int py = ty + cy * 2;
                    vov_putpx(buf, x0, y0, w, h, px,     py,     c_txt);
                    vov_putpx(buf, x0, y0, w, h, px + 1, py,     c_txt);
                    vov_putpx(buf, x0, y0, w, h, px,     py + 1, c_txt);
                    vov_putpx(buf, x0, y0, w, h, px + 1, py + 1, c_txt);
                }
            }
        }
        tx += 12;
    }
}

void board_voice_set_overlay(int mode, const char *name, uint8_t level)
{
    bool changed = (s_vov_mode != mode) || (mode == 1 && ((s_vov_level >> 4) != (level >> 4)));
    if (name) {
        if (strncmp(s_vov_name, name, sizeof(s_vov_name) - 1) != 0) changed = true;
        snprintf(s_vov_name, sizeof(s_vov_name), "%.10s", name);
    } else if (s_vov_name[0]) {
        s_vov_name[0] = '\0';
        changed = true;
    }
    s_vov_level = level;
    s_vov_mode = mode;
    if (changed) {
        s_vov_pulse_us = esp_timer_get_time();
        s_vov_gen++;
    }
}

uint32_t board_voice_overlay_gen(void)
{
    if (s_vov_mode == 3 || s_vov_mode == 1) {
        int64_t now = esp_timer_get_time();
        if (now - s_vov_pulse_us >= 160000LL) {
            s_vov_pulse_us = now;
            s_vov_gen++;
        }
    }
    return s_vov_gen;
}

esp_err_t board_display_draw(int x0, int y0, int x1, int y1, const void *pixels)
{
    if (s_powering_off) return ESP_OK;
    if (s_vov_mode != 0 && pixels && esp_ptr_in_dram(pixels)) {
        vov_composite_strip(x0, y0, x1, y1, (uint16_t *)pixels);
    }
    return esp_lcd_panel_draw_bitmap(s_panel, x0, y0, x1, y1, pixels);
}

void board_display_brightness(uint8_t level)
{
    if (s_powering_off) return;
    if (s_lcd_io) {
        esp_lcd_panel_io_tx_param(s_lcd_io, (0x02 << 24) | (0x51 << 8), &level, 1);
    }
}

/* ---------------------------------------------------------------- audio */

static int shim_open(const audio_codec_data_if_t *h, void *cfg, int sz)
{
    (void)h;
    return s_real_data_if->open ? s_real_data_if->open(s_real_data_if, cfg, sz) : ESP_CODEC_DEV_OK;
}
static bool shim_is_open(const audio_codec_data_if_t *h)
{
    (void)h;
    return s_real_data_if->is_open ? s_real_data_if->is_open(s_real_data_if) : true;
}
static int shim_enable(const audio_codec_data_if_t *h, esp_codec_dev_type_t t, bool en)
{
    (void)h;
    return s_real_data_if->enable ? s_real_data_if->enable(s_real_data_if, t, en) : ESP_CODEC_DEV_OK;
}
static int shim_set_fmt(const audio_codec_data_if_t *h, esp_codec_dev_type_t t, esp_codec_dev_sample_info_t *fs)
{
    (void)h;
    return s_real_data_if->set_fmt ? s_real_data_if->set_fmt(s_real_data_if, t, fs) : ESP_CODEC_DEV_OK;
}
static int shim_read(const audio_codec_data_if_t *h, uint8_t *data, int size)
{
    (void)h;
    int rc = s_real_data_if->read(s_real_data_if, data, size);
    if (rc == ESP_CODEC_DEV_OK && data && size >= 4) {
        void *cur = (void *)xTaskGetCurrentTaskHandle();
        if (cur != s_mic_tap_owner) {
            s_ext_mic_last_us = esp_timer_get_time();
            board_mic_tap_cb_t cb = s_mic_tap_cb;
            if (cb) cb((const int16_t *)data, size / 4);
        }
    }
    return rc;
}
static int shim_write(const audio_codec_data_if_t *h, uint8_t *data, int size)
{
    (void)h;
    void *owner = s_voice_owner;
    if (owner && (void *)xTaskGetCurrentTaskHandle() != owner) {
        int ms = size / 64; /* 16 kHz stereo 16-bit = 64 bytes/ms */
        if (ms < 10) ms = 10;
        vTaskDelay(pdMS_TO_TICKS(ms));
        return ESP_CODEC_DEV_OK;
    }
    if (s_spk_mtx) xSemaphoreTake(s_spk_mtx, portMAX_DELAY);
    int rc = s_real_data_if->write(s_real_data_if, data, size);
    if (s_spk_mtx) xSemaphoreGive(s_spk_mtx);
    return rc;
}
static int shim_close(const audio_codec_data_if_t *h)
{
    (void)h;
    return s_real_data_if->close ? s_real_data_if->close(s_real_data_if) : ESP_CODEC_DEV_OK;
}

static const audio_codec_data_if_t s_shim_data_if = {
    .open    = shim_open,
    .is_open = shim_is_open,
    .enable  = shim_enable,
    .set_fmt = shim_set_fmt,
    .read    = shim_read,
    .write   = shim_write,
    .close   = shim_close,
};

void board_audio_set_voice_owner(void *task_handle)
{
    s_voice_owner = task_handle;
    /* Drain any in-flight game I2S DMA write atomically before voice changes DAC volume or writes! */
    if (task_handle && s_spk_mtx) {
        xSemaphoreTake(s_spk_mtx, portMAX_DELAY);
        xSemaphoreGive(s_spk_mtx);
    }
}

void board_audio_set_mic_tap(board_mic_tap_cb_t cb, void *own_task)
{
    s_mic_tap_owner = own_task;
    s_mic_tap_cb = cb;
}

bool board_audio_ext_mic_active(void)
{
    int64_t last = s_ext_mic_last_us;
    return last > 0 && (esp_timer_get_time() - last) < 400000LL;
}

esp_err_t board_audio_init(void)
{
    if (s_spk && s_mic) return ESP_OK;
    if (!s_spk_mtx) s_spk_mtx = xSemaphoreCreateMutexStatic(&s_spk_mtx_buf);
    i2s_chan_handle_t tx = NULL, rx = NULL;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.auto_clear = true;     /* play silence when we stop feeding the speaker */
    chan.dma_desc_num = 4;
    chan.dma_frame_num = 320;   /* 20 ms per DMA buffer */
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan, &tx, &rx), TAG, "i2s chan");

    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_SAMPLE_RATE),  /* MCLK = 256 * fs */
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = PIN_I2S_MCLK,
            .bclk = PIN_I2S_BCLK,
            .ws = PIN_I2S_WS,
            .dout = PIN_I2S_DOUT,
            .din = PIN_I2S_DIN,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx, &std), TAG, "i2s tx");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx, &std), TAG, "i2s rx");
    i2s_channel_enable(tx);
    i2s_channel_enable(rx);

    audio_codec_i2s_cfg_t i2s_cfg = {.port = I2S_NUM_0, .rx_handle = rx, .tx_handle = tx};
    s_real_data_if = audio_codec_new_i2s_data(&i2s_cfg);
    ESP_RETURN_ON_FALSE(s_real_data_if, ESP_FAIL, TAG, "i2s data if");
    const audio_codec_data_if_t *data_if = &s_shim_data_if;
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();

    /* Speaker: ES8311 DAC -> NS4150B amp (enable on GPIO46, active high) */
    audio_codec_i2c_cfg_t es8311_i2c = {.port = I2C_NUM_0, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = s_i2c};
    es8311_codec_cfg_t es8311 = {
        .ctrl_if = audio_codec_new_i2c_ctrl(&es8311_i2c),
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = PIN_PA_EN,
        .pa_reverted = false,
        .master_mode = false,
        .use_mclk = true,
        .hw_gain = {.pa_voltage = 3.3, .codec_dac_voltage = 3.3},
    };
    esp_codec_dev_cfg_t spk_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = es8311_codec_new(&es8311),
        .data_if = data_if,
    };
    s_spk = esp_codec_dev_new(&spk_cfg);
    ESP_RETURN_ON_FALSE(s_spk, ESP_FAIL, TAG, "speaker codec");

    /* Mics: ES7210, MIC1 + MIC2 on SDOUT1 as left/right */
    audio_codec_i2c_cfg_t es7210_i2c = {.port = I2C_NUM_0, .addr = ES7210_CODEC_DEFAULT_ADDR, .bus_handle = s_i2c};
    es7210_codec_cfg_t es7210 = {
        .ctrl_if = audio_codec_new_i2c_ctrl(&es7210_i2c),
        .mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2,
    };
    esp_codec_dev_cfg_t mic_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_IN,
        .codec_if = es7210_codec_new(&es7210),
        .data_if = data_if,
    };
    s_mic = esp_codec_dev_new(&mic_cfg);
    ESP_RETURN_ON_FALSE(s_mic, ESP_FAIL, TAG, "mic codec");

    esp_codec_dev_sample_info_t fs = {
        .sample_rate = AUDIO_SAMPLE_RATE,
        .channel = 2,
        .bits_per_sample = 16,
    };
    ESP_RETURN_ON_FALSE(esp_codec_dev_open(s_spk, &fs) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG, "open spk");
    ESP_RETURN_ON_FALSE(esp_codec_dev_open(s_mic, &fs) == ESP_CODEC_DEV_OK, ESP_FAIL, TAG, "open mic");
    /* Preserve standard 0..100 (-50..0 dB) game volume curve while unlocking 101..120 (+0.5..+10 dB)
     * ES8311 hardware DAC headroom exclusively for loud Push-to-Talk walkie-talkie playback! */
    static esp_codec_dev_vol_map_t s_spk_vol_map[] = {
        { .vol = 0,   .db_value = -50.0f },
        { .vol = 100, .db_value =   0.0f },
        { .vol = 120, .db_value =  10.0f },
    };
    esp_codec_dev_vol_curve_t s_spk_curve = {
        .vol_map = s_spk_vol_map,
        .count   = 3,
    };
    esp_codec_dev_set_vol_curve(s_spk, &s_spk_curve);
    esp_codec_dev_set_out_vol(s_spk, s_volume);
    esp_codec_dev_set_in_gain(s_mic, 30.0f);
    ESP_LOGI(TAG, "audio ready: %d Hz stereo 16-bit, volume %d, mic gain 30 dB", AUDIO_SAMPLE_RATE, s_volume);
    return ESP_OK;
}

esp_codec_dev_handle_t board_speaker(void) { return s_spk; }
esp_codec_dev_handle_t board_mic(void) { return s_mic; }

void board_set_volume(int percent)
{
    s_volume = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    if (s_spk && !s_voice_owner) {
        esp_codec_dev_set_out_vol(s_spk, s_volume);
    }
}

int board_get_volume(void) { return s_volume; }

i2c_master_bus_handle_t board_i2c(void) { return s_i2c; }

void board_power_log(void)
{
    /* AXP2101: 0x00 status1 (bit5 VBUS good, bit3 battery present), 0x01 status2 (bits 6:5 battery current
     * direction, 2:0 charger state), 0x27 PWR key timing (bits 3:2 = long-press power-off 4/6/8/10 s),
     * 0x30 ADC enables (bit0 VBAT), 0x34/35 VBAT mV, 0x38/39 VBUS mV, 0x68 bit0 battery detection, 0xA4 percent. */
    uint8_t st1 = 0, st2 = 0, key = 0, adc = 0, det = 0, pct = 0, bh = 0, bl = 0, uh = 0, ul = 0;
    pmu_read(0x30, &adc);
    pmu_write(0x30, adc | 0x05);                 /* measure VBAT and VBUS */
    pmu_read(0x68, &det);
    pmu_write(0x68, det | 0x01);
    vTaskDelay(pdMS_TO_TICKS(120));
    pmu_read(0x00, &st1); pmu_read(0x01, &st2); pmu_read(0x27, &key); pmu_read(0xA4, &pct);
    pmu_read(0x34, &bh); pmu_read(0x35, &bl); pmu_read(0x38, &uh); pmu_read(0x39, &ul);
    ESP_LOGI(TAG, "PMU: status1 0x%02X status2 0x%02X | VBUS %s %d mV | battery %s, %d mV, %d %%, current %s, "
             "charger state %d | PWR-key reg 0x27 = 0x%02X (power-off hold %d s) | adc 0x%02X det 0x%02X | PWR pin %d",
             st1, st2, st1 & 0x20 ? "good" : "absent", ((uh & 0x3F) << 8) | ul,
             st1 & 0x08 ? "PRESENT" : "not detected", ((bh & 0x3F) << 8) | bl, pct,
             (const char *[]){"idle", "charging", "discharging", "?"}[(st2 >> 5) & 3], st2 & 7,
             key, 4 + 2 * ((key >> 2) & 3), adc, det, gpio_get_level(PIN_PWR_BTN));
}

void board_power_off(void)
{
    ESP_LOGI(TAG, "board_power_off: shutting down AMOLED, audio & power rails...");
    s_powering_off = true;
    vTaskDelay(pdMS_TO_TICKS(45));   /* let any in-flight QSPI frame finish */

    /* 1. Immediately turn AMOLED pitch black & sleep-in so user knows it turned off */
    if (s_lcd_io) {
        uint8_t z = 0;
        esp_lcd_panel_io_tx_param(s_lcd_io, (0x02 << 24) | (0x51 << 8), &z, 1);
    }
    if (s_panel) esp_lcd_panel_disp_on_off(s_panel, false);
    if (s_lcd_io) esp_lcd_panel_io_tx_param(s_lcd_io, (0x02 << 24) | (0x10 << 8), NULL, 0);

    /* 2. Mute speaker amplifier (NEVER turn off ALDO1 before deep sleep — it shares the I2C bus rail!) */
    if (s_spk) esp_codec_dev_set_out_vol(s_spk, 0);
    gpio_set_level(PIN_PA_EN, 0);
    if (s_pmu) {
        /* Guarantee quick 128 ms PWR press turns the watch right back on */
        uint8_t key = 0;
        if (pmu_read(0x27, &key) == ESP_OK) {
            pmu_write(0x27, (uint8_t)((key & ~0x0Fu) | 0x0Cu));
        }
    }

    /* 3. Wait until user releases the PWR button (avoid immediate wake/re-boot) */
    for (int i = 0; i < 300 && gpio_get_level(PIN_PWR_BTN) == 1; i++) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(120));

    /* 4. On battery: true zero-power AXP2101 hardware shutdown (reg 0x10 bit 0 = SOFT_PWROFF) */
    if (s_pmu && !board_on_cable()) {
        uint8_t cfg = 0;
        pmu_read(0x10, &cfg);
        pmu_write(0x10, (uint8_t)(cfg | 0x01u));
        vTaskDelay(pdMS_TO_TICKS(350));
    }

    /* 5. On USB cable (or fallback): ESP32-S3 deep sleep waking cleanly on PWR press (GPIO 3 HIGH) */
    ESP_LOGI(TAG, "entering deep sleep (press PWR to wake into Library)...");
    rtc_gpio_pullup_dis(PIN_PWR_BTN);
    rtc_gpio_pulldown_en(PIN_PWR_BTN);
    esp_sleep_enable_ext0_wakeup(PIN_PWR_BTN, 1);
    esp_deep_sleep_start();
}
