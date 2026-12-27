// Retro Amusement Park Game Library OS — portable public interface (ESP32-S3 + PC simulator).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "cart_avatar.h"
#include "cart_parkcode.h"

#define LW     232
#define LH     232
#define LC     116
#define VIEW_R 113
#define LWP    232
#define TILE   8

typedef struct {
    uint16_t *px;
    int       y0, y1;
} band_t;

#define LIB_MAX_GAMES 64
#define LIB_MAX_NOTES 5
#define LIB_MAX_SCAN  12
#define LIB_ICON_AUTO 0xFFu
#define LIB_IDLE_DIM_S 300.0f /* 5 minutes idle in Arcade -> Low Power dim mode (Wi-Fi + BLE audio stay ON!) */

typedef struct {
    char   ssid[33];
    int8_t rssi;
    bool   locked;
    bool   saved;
} lib_wifi_ap_t;

typedef enum {
    EV_NONE = 0,
    EV_TOUCH_DOWN,
    EV_TOUCH_MOVE,
    EV_TOUCH_UP,
    EV_BOOT_DOWN,
    EV_BOOT_UP,
    EV_PWR_TAP,
    EV_PWR_HOLD,
    EV_NET_SYNC,
    EV_NET_INSTALL,
    EV_NET_PLAY,
    EV_NET_AP_TOGGLE,
    EV_OPEN_MODE,
    EV_NET_OS_UPDATE,
} ev_type_t;

typedef struct {
    uint8_t type;
    int16_t a, b;
    float   x, y;
} lib_ev_t;

typedef enum {
    WIFI_OFF = 0,
    WIFI_CONNECTING,
    WIFI_CONNECTED,
    WIFI_AP_MODE,
    WIFI_ERROR,
} lib_wifi_st_t;

typedef enum {
    INST_IDLE = 0,
    INST_DOWNLOAD,
    INST_VERIFY,
    INST_DONE,
    INST_ERROR,
} lib_inst_st_t;

typedef struct {
    char     id[24];
    char     name[24];
    char     genre[20];
    char     ver[16];
    uint32_t size;
    char     sha256[65];
    char     bin_path[64];
    uint8_t  shell; /* 0..7 cartridge / arcade cabinet color scheme */
    uint8_t  icon;  /* 0..20 built-in icon, or LIB_ICON_AUTO (0xFF) for procedural arcade art */
    uint8_t  note_n;
    char     notes[LIB_MAX_NOTES][26];
    char     icon16[257]; /* Optional server-sent 16x16 ASCII pixel art (256 chars) — zero OS reflash! */
} lib_game_t;

typedef struct {
    bool    valid;
    char    id[24];
    char    ver[16];
    uint8_t slot;
} lib_slot_t;

typedef struct {
    bool     available;
    char     ver[16];
    uint32_t size;
    char     sha256[65];
    char     bin_path[64];
} lib_os_update_t;

typedef struct {
    lib_wifi_st_t wifi;
    bool          syncing;
    bool          synced;
    char          ssid[33];
    char          ip[20];
    char          server_url[96];
    char          err[36];
    lib_inst_st_t inst_st;
    uint32_t      inst_done;
    uint32_t      inst_total;
    char          inst_msg[32];
} lib_net_status_t;

typedef struct {
    float gx, gy, gz; /* Normalized screen-axis tilt (gx: +right, gy: +down, gz: +face-up) */
    float wx, wy, wz; /* Bias-corrected gyroscope angular velocity (deg/s, sensor axes) */
    bool  valid;
} lib_motion_t;

/* Core lifecycle (called by screen.c on device and sim.c/play.c on PC) */
void lib_init(void);
void lib_post(const lib_ev_t *e);
void lib_post_simple(ev_type_t type, int a, int b);
void lib_on_motion(const lib_motion_t *m);
void lib_gyro_level(void);
void lib_gyro_get_neutral(float *gx0, float *gy0, float *gz0);
void lib_gyro_set_enabled(bool en);
bool lib_gyro_is_enabled(void);
void lib_tick(float t, float dt);
void lib_frame_begin(void);
void lib_draw(const band_t *B);
int  lib_frame_ms(void);
uint8_t lib_brightness(void);
bool lib_is_low_power(void);
void lib_set_low_power(bool en);
void lib_status(char *buf, int n);

/* Network callbacks (thread-safe: called from net_esp.c / plat_host.c) */
void lib_on_catalog(const lib_game_t *games, int count);
void lib_on_os_update(const lib_os_update_t *upd);
void lib_on_slot(const lib_slot_t *slot);
void lib_on_net_status(const lib_net_status_t *st);
void lib_on_install_progress(lib_inst_st_t st, uint32_t done, uint32_t total, const char *msg);
void lib_on_wifi_scan(const lib_wifi_ap_t *aps, int count);

/* ParkLink 10-Player Multi-Transport callbacks (called from park_net_esp.c / host sim) */
void lib_on_park_ble_beacon(const uint8_t *data, int len, int8_t rssi);
void lib_on_park_udp_packet(const uint8_t *data, int len, uint32_t src_ip, uint16_t src_port, bool is_lan);
void lib_on_park_relay_peer(uint16_t node_id, uint16_t room_id, bool is_host,
                            uint32_t dna, const char *name, float x, float y,
                            uint8_t dir, uint8_t emote, uint8_t ride,
                            uint8_t sride, uint8_t sseq, uint32_t peer_ip);
void lib_on_park_transport_ready(bool ble_ok, bool lan_ok, bool relay_ok, uint32_t pub_ipv4);
void lib_on_voice_msg(uint16_t sender_id, const char *sender_name, float duration_s);

/* Console/host helpers for ParkLink testing */
void lib_park_host(void);
bool lib_park_join_code(const char *code);
void lib_park_join_nearby(void);

/* True when the UI is idle on Park/Shelf/Wi-Fi/Party and safe for silent automatic background sync */
bool lib_can_auto_sync(void);
/* Switch UI straight into the Arcade OS Stage-2 factory self-flash progress screen */
void lib_enter_os_flash_ui(const char *ver);
