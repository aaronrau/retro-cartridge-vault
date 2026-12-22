// Internal shared state for Retro Cartridge Library OS.
#pragma once

#include "gfx.h"
#include "lib.h"
#include "plat.h"

typedef enum {
    MODE_SHELF = 0,   /* Clean Scrollable Retro Cartridge Carousel (top WIFI pill, no bottom buttons) */
    MODE_CONFIRM,     /* Install/Overwrite & Persistent Save Data (Keep vs Delete) Prompt */
    MODE_INFO,        /* Cartridge Details + What's New changelog */
    MODE_INSTALL,     /* Live Wi-Fi OTA download + verify + boot */
    MODE_WIFI,        /* Wi-Fi & Server controls (top WIFI pill / PWR / hold) */
    MODE_WIFI_SCAN,   /* On-device nearby 2.4 GHz Wi-Fi network picker */
    MODE_KEYB,        /* On-device circular touch keyboard for Wi-Fi password */
    MODE_AP_SETUP,    /* Built-in RETROCART-SETUP Captive Portal */
    MODE_DARK,        /* Sleep */
} lib_mode_t;

typedef struct {
    lib_mode_t       mode;
    float            t, mode_t;
    float            scroll;      /* continuous horizontal carousel position (0 .. ngames-1) */
    float            scroll_start;/* scroll at EV_TOUCH_DOWN */
    float            scroll_vel;  /* scroll velocity for smooth flick momentum */
    bool             dragging_shelf;

    lib_game_t       games[LIB_MAX_GAMES];
    int              ngames;
    int              cur;        /* selected cartridge index */
    int              note_page;  /* scrolling/page offset in MODE_INFO */
    uint32_t         save_mask;  /* bit i = 1 if games[i] has persistent saved data in flash */
    bool             initial_synced; /* true once first remote catalog sync has landed */
    bool             manual_sync_pending; /* true when user pressed PWR to trigger an immediate sync */
    bool             joining_wifi;   /* true while an explicit user Wi-Fi join is in progress */

    lib_slot_t       slot;       /* currently flashed game in ota_0 / ota_1 */
    lib_net_status_t net;

    lib_wifi_ap_t    scan_aps[LIB_MAX_SCAN];
    int              scan_n;
    int              scan_page;
    bool             scanning;

    char             kb_ssid[33];
    char             kb_pass[65];
    int              kb_len;
    uint8_t          kb_page;    /* 0=LOW, 1=CAP, 2=123, 3=SYM (covers all 95 printable ASCII chars) */

    bool             touch;
    float            tx0, ty0, tx, ty;
    float            touch_t;
    bool             touch_dragged;
    bool             touch_held_fired;

    char             banner_a[24];
    char             banner_b[24];
    float            banner_t;

    uint8_t          sound; /* 0=OFF, 1=LOW, 2=ON */

    plat_battery_t   bat;
    float            bat_poll_t;
    plat_storage_t   sto;
} lib_state_t;

extern lib_state_t L;

#define LIB_KB_PAGES 4
extern const char LIB_KB_KEYS[LIB_KB_PAGES][28];

/* Helpers */
int  lib_cmp_ver(const char *a, const char *b);
bool lib_is_installed(const lib_game_t *g);
bool lib_has_update(const lib_game_t *g);
bool lib_has_save(int idx);
void lib_banner(const char *a, const char *b, float secs);

void draw_prepare(void);
void draw_band(const band_t *B);
