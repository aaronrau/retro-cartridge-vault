// Shared Retro Cartridge Library SDK for ESP32-S3 games and the permanent Library OS.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_partition.h"
#include "cart_avatar.h"
#include "cart_parkcode.h"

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

/* Registered cross-game Retro Pixel Avatar persisted in NVS (shared across all games). */
bool      cartlib_get_avatar(cart_avatar_t *out);
esp_err_t cartlib_set_avatar(const cart_avatar_t *in);
bool      cartlib_has_registered_avatar(void);

/* Deterministic 16-bit watch Node ID derived from eFuse MAC. */
uint16_t  cartlib_node_id(void);

/* Active 10-player ParkLink session handoff so booted games know the player's party & room code. */
typedef enum {
    CART_LINK_NONE = 0,
    CART_LINK_BLE  = 1,
    CART_LINK_LAN  = 2,
    CART_LINK_WAN  = 3,
    CART_LINK_NET  = 4,
} cart_link_tier_t;

typedef struct {
    uint16_t node_id;
    uint32_t avatar_dna;
    char     name[CART_AVATAR_NAME_MAX];
    uint8_t  slot;       /* 0 = host, 1..9 = guests */
    uint8_t  transport;  /* cart_link_tier_t */
} cart_party_member_t;

typedef struct {
    uint32_t            magic;      /* 0x31545250 "PRT1" */
    bool                active;
    bool                is_host;
    uint8_t             transport;  /* cart_link_tier_t */
    uint8_t             local_slot; /* 0..9 */
    uint8_t             count;      /* 1..PARK_MAX_PLAYERS */
    uint16_t            room_id;
    uint32_t            host_ipv4;
    uint16_t            host_port;
    char                room_code[PARK_CODE_LEN];
    char                target_game[24];
    cart_party_member_t members[PARK_MAX_PLAYERS];
} cart_party_handoff_t;

bool      cartlib_get_party_handoff(cart_party_handoff_t *out);
esp_err_t cartlib_set_party_handoff(const cart_party_handoff_t *in);

#ifdef __cplusplus
}
#endif
