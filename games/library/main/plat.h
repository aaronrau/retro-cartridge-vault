// Platform contract for Retro Cartridge Library OS (plat_esp.c + host/plat_host.c).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lib.h"

typedef enum {
    SFX_TICK = 0,
    SFX_OK,
    SFX_BACK,
    SFX_INSERT,
    SFX_WIN,
    SFX_ERR,
    SFX_COUNT
} sfx_t;

void plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void plat_sfx(sfx_t s);
void plat_set_volume_mode(int mode);
void plat_lock(void);
void plat_unlock(void);

/* Network & OTA actions (executed asynchronously on worker task on device, or mocked on PC) */
void plat_net_sync(void);
void plat_net_install(const lib_game_t *game);
void plat_net_play_slot(void);
void plat_net_ap_start(void);
void plat_net_ap_stop(void);
void plat_net_use_default_server(void);
void plat_net_find_lan(void);
bool plat_net_is_default_server(const char *url);
void plat_net_scan(void);
void plat_net_connect_wifi(const char *ssid, const char *pass);
bool plat_wifi_lookup(const char *ssid, char *pass_out, int pass_n);

/* Persistent per-game save partition inspection & erase */
bool plat_has_save(const char *game_id);
void plat_wipe_save(const char *game_id);

/* Cleanly turn off the device (next PWR press turns on & boots straight into Library) */
void plat_power_off(void);
/* Running Library OS version string (from esp_app_desc_t) */
const char *plat_os_version(void);

typedef struct {
    bool valid;     /* true if battery telemetry is available */
    bool present;   /* battery physically present */
    bool usb;       /* USB VBUS power present */
    bool charging;  /* actively charging */
    int  percent;   /* 0..100 when present, -1 otherwise */
    int  mv;        /* battery voltage in mV */
} plat_battery_t;

bool plat_battery_read(plat_battery_t *out);

typedef struct {
    bool     valid;
    uint32_t slot_total;    /* active game slot capacity in bytes (1.5 MB or 10.0 MB) */
    uint32_t slot_used;     /* installed game image size in bytes */
    uint32_t slot_free;     /* free bytes inside the active game slot */
    uint32_t factory_total; /* Library OS factory partition size */
    uint32_t factory_used;  /* Library OS image size */
    uint8_t  ota_slots;     /* 1 = 10 MB max-slot, 2 = standard dual-slot */
} plat_storage_t;

bool plat_storage_read(plat_storage_t *out);
