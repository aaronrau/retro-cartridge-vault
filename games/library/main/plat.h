// Platform contract for Retro Amusement Park Library OS (plat_esp.c + host/plat_host.c).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cart_avatar.h"
#include "cart_parkcode.h"
#include "lib.h"
#include "park_link.h"

typedef enum {
    SFX_TICK = 0,
    SFX_OK,
    SFX_BACK,
    SFX_INSERT,
    SFX_WIN,
    SFX_ERR,
    SFX_PTT_ON,
    SFX_PTT_OFF,
    SFX_COUNT
} sfx_t;

void plat_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void plat_sfx(sfx_t s);
void plat_set_volume_mode(int mode);
void plat_lock(void);
void plat_unlock(void);
void *plat_psram_calloc(size_t n, size_t sz);

/* Network & OTA actions */
void plat_net_sync(void);
void plat_net_install(const lib_game_t *game);
void plat_net_install_os(const lib_os_update_t *upd);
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

/* Registered cross-game Avatar persistence & ParkLink 10P transport hooks */
bool     plat_avatar_load(cart_avatar_t *out);
void     plat_avatar_save(const cart_avatar_t *in);
uint16_t plat_node_id(void);
void     plat_park_notify(const park_link_t *pl);
void     plat_park_request_relay(void);
void     plat_party_handoff_save(const park_link_t *pl, const char *game_id);

/* Push-to-Talk walkie-talkie hooks (non-power BOOT button) + saved voice mailbox */
void     plat_ptt_start(void);
void     plat_ptt_stop_and_send(const park_link_t *pl);
uint8_t  plat_ptt_level(void);
void     plat_voice_replay(void);
void     plat_voice_delete(void);

/* Cleanly turn off the device (next PWR press turns on & boots straight into Library) */
void plat_power_off(void);
const char *plat_os_version(void);

typedef struct {
    bool valid;
    bool present;
    bool usb;
    bool charging;
    int  percent;
    int  mv;
} plat_battery_t;

bool plat_battery_read(plat_battery_t *out);

typedef struct {
    bool     valid;
    uint32_t slot_total;
    uint32_t slot_used;
    uint32_t slot_free;
    uint32_t factory_total;
    uint32_t factory_used;
    uint8_t  ota_slots;
} plat_storage_t;

bool plat_storage_read(plat_storage_t *out);
