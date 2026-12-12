// Mini GP Bluetooth LE multiplayer: 20-byte low-latency packet protocol, forward-predicted P2
// dead-reckoning, synced course/cup/NPCs, and 4-slot reliable FIFO events (bumps, rockets, oil,
// lightning, finish, lobby picks). Portable C (board + PC sim).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "plat.h"

#define MP_PKT_LEN 20
#define MP_EV_Q    4
#define MP_EV_HIST 8

#define MP_MAGIC_HI 0xC0u
enum {
    MP_PKT_STATE = 1,   /* 25 Hz driving / 8 Hz lobby: kart pose, lap, wp, item, flags */
    MP_PKT_START = 2,   /* Host -> Guest: round_id, course, cup, npcs, seed, host_kart, cup_idx */
    MP_PKT_EVENT = 3,   /* Reliable FIFO: bump, rocket, oil drop, zap, finish, guest lobby pick */
};

enum {
    MPEV_BUMP   = 1,    /* kart-to-kart impulse (arg0=dmg/spin, a16=dvx*16, b16=dvy*16) */
    MPEV_ROCKET = 2,    /* peer fired homing rocket (a16=x*8, b16=y*8, arg0=angle*40) */
    MPEV_OIL    = 3,    /* peer dropped oil slick (a16=x*8, b16=y*8) */
    MPEV_ZAP    = 4,    /* peer triggered lightning zap */
    MPEV_FINISH = 5,    /* peer finished race (arg0=rank_hint, a16=finish_ds, b16=cup_pts) */
    MPEV_PICK   = 6,    /* Guest -> Host: kart pick / request start/rematch (arg0=kart, a16=req) */
};

/* MP_PKT_STATE flags */
#define MPF_DRIFT (1u << 0)
#define MPF_BOOST (1u << 1)
#define MPF_STAR  (1u << 2)
#define MPF_SPIN  (1u << 3)
#define MPF_FIN   (1u << 4)
#define MPF_HORN  (1u << 5)
#define MPF_HOST  (1u << 6)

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

    /* lobby & synced match parameters */
    uint8_t round_id;
    uint8_t course;
    bool cup_mode;
    bool npcs_on;
    uint8_t cup_race;       /* 0..3 when in cup */
    uint16_t race_seed;
    uint8_t peer_kart;
    uint16_t my_wins, peer_wins;
    uint16_t my_cup_pts, peer_cup_pts;

    /* remote P2 state (synced into karts[1]) */
    bool peer_valid;
    float peer_rx_t;
    float tx, ty, tvx, tvy, ta;
    uint8_t peer_lap, peer_wp, peer_item, peer_flags;
    float peer_fin_t;
    bool peer_finished;

    /* stats for sim/verification */
    uint16_t bumps_rx, items_rx;

    /* scheduler & reliable queues */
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

/** Host launches a synced race (or Guest asks Host to start/rematch). */
void mp_launch_race(int course, bool cup, int cup_race, bool npcs_on);
void mp_notify_pick(uint8_t kart_id, int req);
void mp_send_bump(float dvx, float dvy, bool spin);
void mp_send_rocket(float x, float y, float ang);
void mp_send_oil(float x, float y);
void mp_send_zap(void);
void mp_send_finish(float fin_t);

const char *mp_state_name(void);
