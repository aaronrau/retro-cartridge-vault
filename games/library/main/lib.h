// Retro Cartridge Game Library OS — portable public interface (ESP32-S3 + PC simulator).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define LW     155
#define LH     155
#define LC     77
#define VIEW_R 74
#define LWP    160
#define TILE   8

typedef struct {
    uint8_t *px;
    int      y0, y1;
} band_t;

#define LIB_MAX_GAMES 24
#define LIB_MAX_NOTES 5
#define LIB_MAX_SCAN  12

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
    uint8_t  shell; /* 0..7 cartridge plastic color scheme */
    uint8_t  icon;  /* 0..5 pixel-art cartridge sticker icon */
    uint8_t  note_n;
    char     notes[LIB_MAX_NOTES][26];
} lib_game_t;

typedef struct {
    bool    valid;
    char    id[24];
    char    ver[16];
    uint8_t slot;
} lib_slot_t;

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

/* Core lifecycle (called by screen.c on device and sim.c on PC) */
void lib_init(void);
void lib_post(const lib_ev_t *e);
void lib_post_simple(ev_type_t type, int a, int b);
void lib_tick(float t, float dt);
void lib_frame_begin(void);
void lib_draw(const band_t *B);
int  lib_frame_ms(void);
uint8_t lib_brightness(void);
void lib_status(char *buf, int n);

/* Network callbacks (thread-safe: called from net_esp.c / plat_host.c) */
void lib_on_catalog(const lib_game_t *games, int count);
void lib_on_slot(const lib_slot_t *slot);
void lib_on_net_status(const lib_net_status_t *st);
void lib_on_install_progress(lib_inst_st_t st, uint32_t done, uint32_t total, const char *msg);
void lib_on_wifi_scan(const lib_wifi_ap_t *aps, int count);
/* True when the UI is idle on the Shelf/Wi-Fi screen and safe for silent automatic background sync */
bool lib_can_auto_sync(void);
