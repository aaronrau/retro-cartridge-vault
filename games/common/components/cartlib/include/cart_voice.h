// Shared In-Game Push-to-Talk Walkie-Talkie & BLE GATT Voice Service (0xFFF0 / 0xFFF1).
// Works automatically across ALL 21 ESP32-S3 cartridge games (both standalone & BLE 2P games!)
// and speaks the exact same "PV01" voice protocol as the Neon Arcade Room Lobby OS.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start shared in-game voice runtime (called automatically by cartlib_init() in OTA games). */
esp_err_t cart_voice_start(const char *game_id);

/* Called from cartlib_combo_tick() at ~50 Hz: triggers PTT when non-power BOOT button is held >= 0.32 s. */
void cart_voice_button_tick(bool boot_down, bool pwr_down, int64_t now_us);

/* Cooperative mic audio tap for games that already read board_mic() (Chomp, Vent Buddy). */
void cart_voice_mark_external_mic(void);
void cart_voice_feed_mic_stereo(const int16_t *stereo, int frames);

/* Send a 0.75 s synthesized test voice clip over BLE GATT (handy for serial testing in games). */
void cart_voice_send_test(void);

/* --- Hooks for games whose own ble_mp.c owns nimble_port_init() (13 BLE 2P games) --- */
/* Override with strong symbol returning true in ble_mp.c so cart_voice shares NimBLE cleanly! */
bool cart_voice_game_owns_ble(void);

/* Call right after ble_gatts_add_svcs(s_gatt_svcs) in ble_mp_init() to register GATT 0xFFF0/0xFFF1. */
void cart_voice_ble_register_gatt(void);

/* Call inside ble_mp's on_sync(own_addr_type) once NimBLE is ready. */
void cart_voice_ble_on_sync(uint8_t own_addr_type);

/* Call from ble_mp's GAP callback when scanning discovers a device (caches nearby "PK" watch addrs). */
void cart_voice_ble_on_disc(const uint8_t *adv_data, uint8_t adv_len, const void *ble_addr);

/* Call from ble_mp's GAP callback; returns true if event belonged to an active cart_voice TX connection. */
bool cart_voice_ble_handle_gap(void *ble_gap_event);

/* Inform cart_voice whether ble_mp is currently active (2P match/linking) or idle (solo gameplay). */
void cart_voice_ble_set_mp_busy(bool busy);

/* Share an active 2P BLE connection handle so mid-match PTT voice rides over the live 2P link! */
void cart_voice_ble_set_mp_conn(uint16_t conn_handle);

/* Register callback invoked after cart_voice finishes a BLE GATT TX burst so ble_mp can resume scanning. */
void cart_voice_ble_set_resume_cb(void (*cb)(void));

#ifdef __cplusplus
}
#endif
