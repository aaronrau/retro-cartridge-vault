// Internal shared state for Retro Amusement Park Game Library OS.
#pragma once

#include "cart_avatar.h"
#include "cart_parkcode.h"
#include "gfx.h"
#include "lib.h"
#include "park_link.h"
#include "park_world.h"
#include "plat.h"

typedef enum {
    MODE_PARK = 0,    /* Retro 16-bit JRPG Amusement Park Overworld (Default Home!) */
    MODE_SHELF,       /* Direct Express Ride Directory / Fast-Launch Carousel */
    MODE_AVATAR,      /* Retro Pixel Avatar Studio (Demographic, Skin, Hair, Body, Gender, Age...) */
    MODE_NAME_KEYB,   /* Circular touch keyboard for Avatar Name */
    MODE_PARTY,       /* ParkLink 10-Player Hub (Nearby BLE, LAN, IP Park Code, Roster) */
    MODE_CODE_KEYB,   /* Fast single-screen Crockford Base32 8-char Park Code Keypad */
    MODE_MAP,         /* Full Amusement Park JRPG Radar Minimap & Fast-Travel */
    MODE_CONFIRM,     /* Ride Launch / Install / Overwrite & Keep-vs-Delete Save Prompt */
    MODE_INFO,        /* Ride Details + What's New Changelog */
    MODE_INSTALL,     /* Live Wi-Fi OTA Download + Verify + Boot */
    MODE_WIFI,        /* Wi-Fi & Server controls */
    MODE_WIFI_SCAN,   /* On-device nearby 2.4 GHz Wi-Fi network picker */
    MODE_KEYB,        /* On-device circular touch keyboard for Wi-Fi password */
    MODE_AP_SETUP,    /* Built-in RETROCART-SETUP Captive Portal */
    MODE_MENU,        /* Simple >=50x50 Quick Menu opened by tapping own Avatar or BOOT */
    MODE_VOICE_MENU,  /* Receiving Avatar Head Voice Replay / Delete Menu (>=50x50 buttons) */
    MODE_OS_UPDATE,   /* Arcade / Library OS Wi-Fi Self-Update Confirmation */
    MODE_DARK,        /* Sleep / Powered Off */
} lib_mode_t;

/* 10 easy-pick traits for the Big-Control (>=50x50) Avatar Creator */
typedef enum {
    AV_TR_DEMO = 0,   /* Demographic Preset */
    AV_TR_SKIN,       /* Skin Tone (8) */
    AV_TR_HAIR,       /* Hair Style (13) */
    AV_TR_HCOL,       /* Hair Color (8) */
    AV_TR_BODY,       /* Body Shape (4) */
    AV_TR_GEN,        /* Gender Presentation (3) */
    AV_TR_AGE,        /* Age (4) */
    AV_TR_OUTFIT,     /* Outfit Color (8) */
    AV_TR_ACC,        /* Accessory (8) */
    AV_TR_NAME,       /* Player Name (opens keyboard) */
    AV_TR_COUNT
} av_trait_t;

typedef struct {
    lib_mode_t       mode;
    lib_mode_t       prev_mode;   /* return target for CONFIRM / WIFI / AVATAR */
    lib_mode_t       last_tick_mode; /* detects any transition into MODE_PARK to auto-level gyro */
    float            t, mode_t;
    float            idle_t;          /* Seconds idle in MODE_PARK (enters low_power at LIB_IDLE_DIM_S = 300s) */
    bool             low_power;       /* Dimmed Arcade Low Power Mode (Wi-Fi & BLE stay ON to receive audio!) */
    bool             wake_swallow_up; /* Swallow EV_TOUCH_UP from a wake tap so user doesn't launch a cabinet */

    /* --- Procedural Auto-Expanding Arcade Room State --- */
    park_world_t     world;
    bool             player_moved;
    float            px, py;      /* Local player avatar world coordinates (px) */
    float            cam_x, cam_y;/* Smoothed camera center */
    uint8_t          pdir;        /* AV_DIR_* */
    bool             pmoving;
    float            walk_anim;
    bool             has_walk_dst;/* Tap-to-walk destination active */
    float            walk_dx, walk_dy;
    bool             joy_active;  /* Drag floating thumbstick active */
    float            joy_x0, joy_y0;
    lib_motion_t     mot;         /* Live 6-axis QMI8658 gyro+accel motion state */
    float            gx0, gy0, gz0;/* Auto-leveled 3D neutral wrist holding vector */
    bool             gyro_on;     /* Gyro/tilt character movement enabled (ON by default!) */
    bool             gyro_leveled;/* Neutral wrist reference captured */
    bool             gyro_relevel_pending; /* Re-capture relaxed wrist angle right after tap recoil settles */
    float            gyro_settle_t;/* Brief settle after tap/mode switch before reading tilt */
    float            gyro_pickup_t;/* Tracks watch pickup from desk/upside-down to auto-level */
    park_poi_t       near_poi;    /* Interactive Cabinet currently in front of player */
    park_poi_t       target_poi;  /* Auto-open this Cabinet on arrival after tapping it */
    park_ride_pad_t *rides;       /* Allocated in PSRAM (LIB_MAX_GAMES = 64) */
    float            emote_t;     /* Local player emote timer */

    /* --- Registered Cross-Game Pixel Avatar --- */
    cart_avatar_t    avatar;
    cart_avatar_t    av_edit;     /* Working copy inside MODE_AVATAR */
    uint8_t          av_cat;      /* Active trait (AV_TR_DEMO..AV_TR_ACC) */
    uint8_t          av_sub;      /* 0=Avatar+Value Stepper, 1=Parts Page 1 (Look), 2=Parts Page 2 (Body/Name) */
    uint8_t          av_preview_dir;
    bool             avatar_registered;
    bool             av_dirty;
    float            av_autosave_t;

    /* --- ParkLink 10-Player Multi-Transport & Push-to-Talk State --- */
    park_link_t      park;
    int              party_page;
    char             code_in[9];  /* 8 raw Base32 chars typed in MODE_CODE_KEYB */
    int              code_len;
    float            park_sync_t;
    bool             was_moving;
    bool             ptt_active;      /* Non-power BOOT button held down for Push-to-Talk */
    float            ptt_t;           /* Elapsed recording seconds (max 3.5 s) */
    float            ptt_sent_t;      /* Brief "SENT!" confirmation speech bubble timer */
    char             voice_rx_name[12];
    float            voice_rx_t;      /* Active incoming voice message playback indicator */
    bool             voice_has_saved; /* Saved incoming voice message available on avatar head */
    uint16_t         voice_saved_sid; /* Sender node ID of saved incoming voice clip */
    char             voice_saved_name[12];
    float            voice_saved_dur; /* Duration (seconds) of saved incoming voice clip */

    /* --- Direct Express Ride Carousel (MODE_SHELF) --- */
    float            scroll;
    float            scroll_start;
    float            scroll_vel;
    bool             dragging_shelf;

    lib_game_t      *games;       /* Allocated in PSRAM (LIB_MAX_GAMES = 64) */
    int              ngames;
    int              cur;
    int              note_page;
    uint64_t         save_mask;
    bool             initial_synced;
    bool             manual_sync_pending;
    bool             joining_wifi;

    lib_slot_t       slot;
    lib_net_status_t net;
    lib_os_update_t  os_upd;
    char             os_upd_announced[16];
    bool             installing_os;

    lib_wifi_ap_t    scan_aps[LIB_MAX_SCAN];
    int              scan_n;
    int              scan_page;
    bool             scanning;

    char             kb_ssid[33];
    char             kb_pass[65];
    int              kb_len;
    uint8_t          kb_page;

    bool             touch;
    float            tx0, ty0, tx, ty;
    float            touch_t;
    bool             touch_dragged;
    bool             touch_held_fired;

    char             banner_a[24];
    char             banner_b[24];
    float            banner_t;

    uint8_t          sound;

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
bool lib_has_os_update(void);
bool lib_has_save(int idx);
void lib_banner(const char *a, const char *b, float secs);

/* Convert a peer's spawn-relative ParkLink coords (origin PARK_COORD_ORIGIN) into local arcade world pixels */
static inline float lib_peer_world_x(const park_peer_t *p)
{
    float wx = L.world.spawn_x + (p->x - PARK_COORD_ORIGIN);
    float lo = (float)(PARK_TILE + 12);
    float hi = (float)(L.world.world_w > PARK_TILE + 24 ? L.world.world_w - PARK_TILE - 12 : PARK_TILE + 24);
    if (wx < lo) wx = lo;
    if (wx > hi) wx = hi;
    return wx;
}

static inline float lib_peer_world_y(const park_peer_t *p)
{
    float wy = L.world.spawn_y + (p->y - PARK_COORD_ORIGIN);
    float lo = (float)(PARK_TILE * 2 + 12);
    float hi = (float)(L.world.world_h > PARK_TILE + 16 ? L.world.world_h - PARK_TILE - 6 : PARK_TILE * 2 + 24);
    if (wy < lo) wy = lo;
    if (wy > hi) wy = hi;
    return wy;
}

void draw_prepare(void);
void draw_band(const band_t *B);
void draw_cart_icon_scaled(const band_t *B, uint8_t icon, int ox, int oy, int scale);
void draw_cart_icon(const band_t *B, uint8_t icon, int ox, int oy);
void draw_game_icon_scaled(const band_t *B, const lib_game_t *g, int ox, int oy, int scale);
void draw_shell_colors(uint8_t idx, uint8_t *hi, uint8_t *dk);
void draw_os_footer(const band_t *B, int fy);

void draw_park(const band_t *B);
void draw_menu(const band_t *B);
void draw_voice_menu(const band_t *B);
void draw_avatar(const band_t *B);
void draw_party(const band_t *B);
void draw_code_keyb(const band_t *B);
void draw_map(const band_t *B);
