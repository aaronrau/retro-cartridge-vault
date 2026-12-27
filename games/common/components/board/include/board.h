// Board support for the Waveshare ESP32-S3-Touch-AMOLED-1.75C.
// Pin values from Waveshare's BSP v3.0.1 and the 1.75C schematic (see README).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_codec_dev.h"
#include "driver/i2c_master.h"

#define LCD_W 466
#define LCD_H 466

/* Display (CO5300, QSPI) */
#define PIN_LCD_CS   12
#define PIN_LCD_SCLK 38
#define PIN_LCD_D0   4
#define PIN_LCD_D1   5
#define PIN_LCD_D2   6
#define PIN_LCD_D3   7
#define PIN_LCD_RST  1
/* Shared I2C bus: ES8311 0x18, AXP2101 0x34, ES7210 0x40, CST9217 0x5A, QMI8658 0x6B (or 0x6A) */
#define PIN_I2C_SCL  14
#define PIN_I2C_SDA  15
/* I2S, shared by ES8311 (speaker) and ES7210 (mics) */
#define PIN_I2S_MCLK 16
#define PIN_I2S_BCLK 9
#define PIN_I2S_WS   45
#define PIN_I2S_DOUT 8
#define PIN_I2S_DIN  10
#define PIN_PA_EN    46
/* Buttons */
#define PIN_BOOT_BTN 0   /* low while pressed: push-to-talk */
#define PIN_PWR_BTN  3   /* high while pressed */

#define AUDIO_SAMPLE_RATE 16000

/** I2C bus + AXP2101 power rails (DCDC1 and ALDO1 at 3.3 V) + buttons. Logs an I2C scan. */
esp_err_t board_init(void);

/** Called from the SPI ISR when a strip has finished transferring. Return true if a task was woken. */
typedef bool (*board_flush_done_cb_t)(void *ctx);

/** Bring up the CO5300 panel. max_strip_bytes = largest single draw. */
esp_err_t board_display_init(size_t max_strip_bytes, board_flush_done_cb_t done_cb, void *ctx);
/** Queue a DMA transfer of RGB565 (big-endian) pixels. x0,y0 inclusive; x1,y1 exclusive; all even. */
esp_err_t board_display_draw(int x0, int y0, int x1, int y1, const void *pixels);
/** AMOLED brightness 0-255 (command 0x51). */
void board_display_brightness(uint8_t level);

/** Hardware Push-to-Talk speech-bubble overlay composited onto outgoing display strips (mode: 0=off, 1=talk, 2=sent, 3=rx). */
void board_voice_set_overlay(int mode, const char *name, uint8_t level);
/** Monotonic generation counter incremented on overlay change/animation (used by dirty-tile renderers). */
uint32_t board_voice_overlay_gen(void);

/** I2S full duplex at AUDIO_SAMPLE_RATE, stereo 16-bit; ES8311 speaker and ES7210 mics opened. */
esp_err_t board_audio_init(void);
esp_codec_dev_handle_t board_speaker(void);
esp_codec_dev_handle_t board_mic(void);
void board_set_volume(int percent);
int board_get_volume(void);

/** Temporarily grant exclusive speaker output to a voice-playback task (ducks/paces concurrent game mixers). */
void board_audio_set_voice_owner(void *task_handle);
typedef void (*board_mic_tap_cb_t)(const int16_t *stereo, int frames);
/** Register passive stereo mic tap so in-game PTT shares the mic seamlessly with Chomp / Vent Buddy. */
void board_audio_set_mic_tap(board_mic_tap_cb_t cb, void *own_task);
/** True if another task (e.g. Chomp MultiNet or Vent Buddy DSP) actively read board_mic() recently. */
bool board_audio_ext_mic_active(void);

bool board_boot_pressed(void);
/** The shared I2C bus (thread-safe in the IDF master driver). */
i2c_master_bus_handle_t board_i2c(void);
/** Log the AXP2101 power state: USB, battery present / voltage / percent, PWR-key timing. */
void board_power_log(void);
/** USB power present (AXP2101 VBUS good). */
bool board_on_cable(void);

typedef struct {
    bool valid;     /* true if AXP2101 responded on I2C */
    bool present;   /* battery detected (AXP2101 status1 bit 3) */
    bool usb;       /* VBUS good (AXP2101 status1 bit 5) */
    bool charging;  /* battery actively charging (AXP2101 status2 bits 6:5 == 1) */
    int  percent;   /* 0..100 when present, or -1 if no battery */
    int  mv;        /* battery voltage in mV (0 if absent) */
} board_battery_t;

/** Read current AXP2101 battery percent, voltage, USB & charging status (non-blocking). */
bool board_battery_read(board_battery_t *out);
/** Cleanly power off the watch (AXP2101 hardware shutdown on battery, deep sleep EXT0 wake on USB). Does not return. */
void board_power_off(void);
