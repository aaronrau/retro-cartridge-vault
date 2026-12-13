// GigaWatt Bluetooth LE 2-Player multiplayer protocol (20-byte low-latency packets,
// forward-predicted P2 dead-reckoning, Co-Op / Race / VS Grid Clash sync & 6-slot reliable FIFO).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "plat.h"

#define MP_PKT_LEN  20
#define MP_EV_Q     6
#define MP_EV_HIST  12

#define MP_MAGIC_HI 0xE0u

enum {
    MP_PKT_STATE = 1,   /* 25 Hz during play / 7 Hz lobby: pose, vel, flags, hero, power, watts, cores */
    MP_PKT_START = 2,   /* Host -> Guest: round_id, mp_mode, stage, seed, host_hero */
    MP_PKT_EVENT = 3,   /* Reliable FIFO: crate hit, watt, enemy, cryo orb, bonk, goal, pod pop, pick */
};

enum {
    MPEV_BLOCK_HIT  = 1, /* tx=a16, ty=b16, arg0=kind (0=bump, 1=smash, 2=used, 3=breaker) */
    MPEV_WATT_TAKE  = 2, /* tx=a16, ty=b16 */
    MPEV_ENEMY_ACT  = 3, /* arg0=enemy_idx, a16=act (1=stomp,2=kick_r,3=kick_l,4=kill,5=flip), b16=x*4 */
    MPEV_CRYO_ORB   = 4, /* arg0=dir (0=L,1=R), a16=x*8, b16=y*8 */
    MPEV_PLAYER_BONK= 5, /* arg0=kind (0=coop_boost, 1=vs_stomp/cryo, 2=breaker), a16=dvx*8, b16=dvy*8 */
    MPEV_GOAL       = 6, /* arg0=kind (0=beacon, 1=switch, 2=vs_core), a16=val, b16=time_ds */
    MPEV_POD_POP    = 7, /* partner caught our Rescue Drone Pod! (a16=x*8, b16=y*8) */
    MPEV_PICK       = 8, /* Guest -> Host: hero pick / request start/rematch */
};

/* MP_PKT_STATE flags */
#define MPF_LEFT     (1u << 0)
#define MPF_GROUND   (1u << 1)
#define MPF_CLIMB    (1u << 2)
#define MPF_REACTOR  (1u << 3)
#define MPF_INVULN   (1u << 4)
#define MPF_POD      (1u << 5)
#define MPF_DEAD     (1u << 6)
#define MPF_FIN      (1u << 7)

enum {
    MPMODE_COOP = 0,    /* 2P Co-Op Grid Run (head-bounce + Rescue Drone Pod!) */
    MPMODE_RACE,        /* 2P Race to Beacon / Master Breaker */
    MPMODE_VS,          /* 2P VS Grid Clash (barrels, breaker shockwaves, 5 Gigawatt Cores!) */
    MPMODE_COUNT
};

extern const char *const MPMODE_NAMES[MPMODE_COUNT];

typedef struct {
    uint8_t reps;
    float rep_t;
    uint8_t pkt[MP_PKT_LEN];
} mp_ev_slot_t;

typedef struct {
    uint8_t state;
    bool is_host;
    bool linked;
    bool was_linked;
    int8_t rssi;

    uint8_t round_id;
    uint8_t mp_mode;
    uint8_t stage;
    uint16_t seed;
    uint8_t peer_hero;      /* 0=Trump, 1=Elon, 2=Jensen */
    uint8_t peer_outfit;    /* 0=Classic, 1=Cyber-Bot, 2=VIP */
    uint16_t my_wins, peer_wins;

    bool peer_valid;
    float peer_rx_t;
    float tx, ty, tvx, tvy;
    uint8_t peer_flags;
    uint8_t peer_power;
    uint8_t peer_anim;
    uint16_t peer_watts;
    uint32_t peer_score;
    uint8_t peer_cores;
    bool peer_finished;
    float peer_fin_t;

    uint16_t blocks_rx, enemies_rx, bonks_rx, goals_rx, orbs_rx;

    float tx_acc;
    uint8_t tx_seq;
    uint8_t ev_seq;
    uint8_t rx_ev_hist[MP_EV_HIST];
    uint8_t rx_ev_idx;
    uint8_t start_reps;
    float start_rep_t;
    uint8_t start_pkt[MP_PKT_LEN];
    mp_ev_slot_t ev_q[MP_EV_Q];
    uint8_t ev_n;
} mp_t;

void mp_init(void);
void mp_auto(void);
void mp_start(bool host);
void mp_stop(void);
void mp_tick(float dt);

void mp_launch_stage(int stage, int mp_mode);
void mp_notify_pick(uint8_t hero_id, int req, int mp_mode);
void mp_send_block_hit(int tx, int ty, uint8_t kind);
void mp_send_watt_take(int tx, int ty);
void mp_send_enemy_act(uint8_t idx, int16_t act, float x);
void mp_send_cryo_orb(float x, float y, int dir);
void mp_send_bonk(uint8_t kind, float dvx, float dvy);
void mp_send_goal(uint8_t kind, int16_t val, float fin_t);
void mp_send_pod_pop(float x, float y);

const char *mp_state_name(void);
