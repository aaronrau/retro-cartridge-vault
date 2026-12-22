// Shared Retro Cartridge Library SDK for ESP32-S3 games and the permanent Library OS.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_partition.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CARTLIB_DEFAULT_SERVER "https://retro-cartridge-vault.vercel.app"
#define CARTLIB_UDP_PORT       8089
#define CARTLIB_COMBO_HOLD_US  1200000  /* Hold BOOT + PWR together for 1.2 s -> return to Library */

typedef struct {
    bool    valid;
    char    id[24];      /* e.g. "monvale", "minigp", "ringroad", "lamplight", "chomp" */
    char    version[32]; /* e.g. "2.0.0" (read directly from flash esp_app_desc_t) */
    char    sha[20];     /* short SHA-256 hex prefix from last OTA install, if any */
    uint8_t slot;        /* 0 = ota_0, 1 = ota_1, 0xFF = none */
} cartlib_installed_t;

typedef struct {
    char ssid[33];
    char pass[65];
    char server_url[96];
} cartlib_net_t;

/* Initialize NVS, mark running OTA app valid (canceling rollback), and sync active slot metadata. */
esp_err_t cartlib_init(const char *game_id);

/* Return from any running game back to the permanent Retro Cartridge Library (factory partition). */
void cartlib_return_to_library(void);

/* Set next boot to Retro Cartridge Library (factory) and power off the watch.
 * Pressing PWR while off turns the watch back on straight into the Library! */
void cartlib_power_off(void);

/* Launch the currently installed game cartridge (ota_0 / ota_1) and reboot into it. */
esp_err_t cartlib_launch_installed(void);

/* Read true installed cartridge info from flash + NVS. Returns true if a valid game is in slot. */
bool cartlib_get_installed(cartlib_installed_t *out);

/* Persist newly installed cartridge info after a verified OTA download. */
esp_err_t cartlib_set_installed(const char *id, const char *ver, const char *sha, uint8_t slot);

/* Pick the inactive OTA slot (ota_0/ota_1), or ota_0 on single-slot 10 MB max-capacity boards. */
const esp_partition_t *cartlib_next_install_partition(uint8_t *slot_out);

typedef struct {
    uint32_t slot_total;    /* max game slot bytes (1.5 MB standard or 10.0 MB max-slot) */
    uint32_t slot_used;     /* installed game image bytes in active slot (0 if empty) */
    uint32_t slot_free;     /* free bytes inside the active game slot (slot_total - slot_used) */
    uint32_t factory_total; /* factory (Library OS) partition size in bytes */
    uint32_t factory_used;  /* Library OS image bytes in factory */
    uint8_t  ota_slots;     /* 1 = 10 MB max-slot layout, 2 = standard dual-slot layout */
} cartlib_storage_t;

/* Inspect live flash partition table & installed image sizes at runtime. */
bool cartlib_storage_info(cartlib_storage_t *out);

/* Read/write Wi-Fi credentials and Retro Cartridge server URL in NVS. */
bool cartlib_get_net(cartlib_net_t *out);
esp_err_t cartlib_set_net(const cartlib_net_t *in);

/* Remember up to 6 known Wi-Fi networks in NVS for 1-tap switching on the device. */
esp_err_t cartlib_wifi_remember(const char *ssid, const char *pass);
bool      cartlib_wifi_lookup(const char *ssid, char *pass_out, size_t pass_n);

/* Return the running firmware's semantic version string from esp_app_desc_t. */
const char *cartlib_running_version(void);

/* Format this board's MAC address as "AA:BB:CC:DD:EE:FF" for server check-in. */
void cartlib_device_id(char out[18]);

/* Compare semantic versions ("2.0.0" vs "1.4.1" -> +1, equal -> 0, older -> -1). */
int cartlib_cmp_ver(const char *a, const char *b);

/* Poll BOOT+PWR hold combo; returns true once when held together for CARTLIB_COMBO_HOLD_US. */
bool cartlib_combo_tick(bool boot_down, bool pwr_down, int64_t now_us);

/* Check or erase a game's dedicated persistent save partition (pet/mon/kart/lamp/city). */
bool      cartlib_has_save(const char *game_id);
esp_err_t cartlib_wipe_save(const char *game_id);

#ifdef __cplusplus
}
#endif
