// Lamplight Bluetooth LE co-op multiplayer: 20-byte packet protocol, live companion rendering on
// overworld & dungeon floors, Warp to P2, Gift Tonic, Wave/Lamp Flare, Join Fight, and real-time
// Co-op Battle Assist Strikes & Blessings. Portable C (board + PC sim).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "plat.h"

#define MP_PKT_LEN 20

/* Wire packet types (low nibble of byte 0; high nibble = MP_MAGIC_HI). */
#define MP_MAGIC_HI 0xB0u
enum {
    MP_PKT_STATE = 1,   /* Adaptive 5-25 Hz position/map/battle/party summary */
    MP_PKT_EVENT = 2,   /* Reliable (queued, repeated + deduped) battle assist, tonic gift, wave, lamp */
};

/* MP_PKT_EVENT sub-types */
enum {
    MPEV_STRIKE = 1,    /* co-op battle strike assist (el, dmg, hero, all_foes) */
    MPEV_HEAL   = 2,    /* co-op battle blessing heal (amount, hero) */
    MPEV_TONIC  = 3,    /* gift 1 Tonic + heal */
    MPEV_WAVE   = 4,    /* friendly wave / lamp flare */
    MPEV_LAMP   = 5,    /* Great Lamp relit celebration (+100G + full heal) */
};

#define MP_EV_Q 4
#define MP_EV_HIST 8

typedef struct {
    uint8_t reps;
    float rep_t;
    uint8_t pkt[MP_PKT_LEN];
} mp_ev_slot_t;

typedef struct {
    uint8_t state;           /* plat_mp_state_t */
    bool is_host;
    bool linked;
    bool was_linked;
    int8_t rssi;

    /* remote companion (P2) */
    bool peer_valid;
    float peer_rx_t;
    uint8_t map, floor;
    int16_t px, py, fx, fy;
    float mv;
    float tgt_x, tgt_y;      /* latest packet world pixel position */
    float disp_x, disp_y;    /* smoothly interpolated world pixel position (60 Hz) */
    float vel_x, vel_y;      /* bounded velocity estimate for smooth inter-packet glide */
    float anim_t;            /* continuous walk cycle clock */
    bool peer_moving;
    uint8_t dir, step_frame;
    bool in_battle, in_town, is_boss;
    uint8_t lv, lamps, hp_pct;
    uint8_t foes[3];
    uint8_t nfoe;
    float wave_t;            /* > 0: sparkle ring around P2 */
    float my_wave_t;         /* > 0: local sparkle ring */

    /* stats */
    uint16_t assists_sent, assists_got;
    uint16_t gifts_sent, gifts_got;

    /* adaptive TX & reliable multi-slot event queue */
    float tx_acc;
    uint8_t tx_seq;
    uint8_t last_tx_map, last_tx_floor, last_tx_battle;
    int16_t last_tx_px, last_tx_py;
    uint8_t ev_seq;
    uint8_t rx_ev_hist[MP_EV_HIST];
    uint8_t rx_ev_idx;
    mp_ev_slot_t ev_q[MP_EV_Q];
    uint8_t ev_n;
} mp_t;

void mp_init(void);
void mp_auto(void);
void mp_start(bool host);
void mp_stop(void);
void mp_tick(float dt);

/** Teleport party directly to P2's map, floor, and walkable tile. */
bool mp_warp_to_peer(void);
/** Gift 1 Tonic from your bag to P2 (heals P2 immediately too). */
bool mp_send_tonic(void);
/** Join P2's current monster/boss fight so both raid together with Co-op Strikes! */
bool mp_join_fight(void);
/** Send a friendly lamp-flare wave to P2. */
void mp_wave(void);

/** Called by battle.c when a hero hits foe(s) or casts a heal spell. */
void mp_on_battle_hit(int element, int dmg, int hero_id, bool all_foes);
void mp_on_battle_heal(int amount, int hero_id);
/** Called by game.c when a Great Lamp is relit. */
void mp_on_lamp_lit(int lamp_idx);

/** Short human-readable status word ("AUTO", "HOST", "JOIN", "LINK", "OFF"). */
const char *mp_state_name(void);
/** True if P2 is currently on the same map & floor as local party. */
bool mp_peer_same_map(void);
/** Peer's smoothly interpolated world pixel coordinates (for field drawing & rim radar). */
void mp_peer_world_xy(int *wx, int *wy);
/** True while P2 is moving or waving on the same map (keeps field refresh at 60 Hz). */
bool mp_peer_animating(void);
/** Smooth walk animation frame (0 idle, 1/2 stride) for P2. */
int mp_peer_walk_frame(void);
/** Short description of where P2 is (e.g. "THE VALE", "MOSS 2", "IN FIGHT!"). */
void mp_peer_place(char *buf, int n);
