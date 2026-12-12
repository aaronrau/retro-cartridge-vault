// Ring Road Bluetooth LE multiplayer: 20-byte packet protocol, P2 smoothing & collision,
// and three synced modes (Free Roam, VS Race, Crown Tag). Portable C (board + PC sim).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "plat.h"

#define MP_PKT_LEN 20
#define MP_MAX_CP  6
#define MP_EV_Q    4
#define MP_EV_HIST 8

typedef struct {
    uint8_t reps;
    float rep_t;
    uint8_t pkt[MP_PKT_LEN];
} mp_ev_slot_t;

enum { MP_MODE_ROAM, MP_MODE_RACE, MP_MODE_CROWN, MP_MODE_COUNT };
enum { MP_PH_IDLE, MP_PH_COUNTDOWN, MP_PH_ACTIVE, MP_PH_FINISH };

/* Wire packet types (low nibble of byte 0; high nibble = MP_MAGIC_HI). */
#define MP_MAGIC_HI 0xA0u
enum {
    MP_PKT_STATE = 1,   /* 20 Hz car/foot pose + match summary */
    MP_PKT_START = 2,   /* Host -> Guest: mode, round, start tile, up to 6 checkpoints */
    MP_PKT_EVENT = 3,   /* Reliable (repeated + deduped) bump/crown/finish/horn/mode req */
};

/* MP_PKT_EVENT sub-types */
enum {
    MPEV_BUMP = 1,      /* car-to-car impulse on peer */
    MPEV_CROWN = 2,     /* crown stolen / holder sync */
    MPEV_FINISH = 3,    /* match finished (winner + scores) */
    MPEV_HORN = 4,      /* honk / ping */
    MPEV_MODE_REQ = 5,  /* Guest -> Host: switch to requested mode */
};

/* MP_PKT_STATE flags */
#define MPF_IN_CAR  (1u << 0)
#define MPF_SIREN   (1u << 1)
#define MPF_FIRE    (1u << 2)
#define MPF_WRECK   (1u << 3)
#define MPF_HORN    (1u << 4)
#define MPF_CROWN   (1u << 5)
#define MPF_HOST    (1u << 6)

typedef struct {
    uint8_t state;           /* plat_mp_state_t */
    bool is_host;
    bool linked;             /* connected AND exchanging state */
    bool was_linked;
    int8_t rssi;

    /* match state */
    uint8_t mode;            /* MP_MODE_* */
    uint8_t want_mode;       /* selected mode in menu */
    uint8_t phase;           /* MP_PH_* */
    uint8_t round_id;
    uint8_t last_cd;         /* last spoken countdown second */
    float timer;             /* countdown, race clock, crown remaining, or finish hold */
    uint16_t my_wins, peer_wins;

    /* race */
    uint8_t ncp, my_cp, peer_cp;
    int16_t cpx[MP_MAX_CP], cpy[MP_MAX_CP];
    int16_t start_tx, start_ty;
    uint8_t start_dir;

    /* crown tag */
    uint8_t crown_holder;    /* 0 = host, 1 = guest */
    float host_pts, guest_pts;
    float tag_cool;

    /* remote player (P2) */
    bool peer_valid;
    float peer_rx_t;         /* W.t when last packet arrived */
    float px, py, pvx, pvy, pa;    /* smoothed world position, velocity, heading */
    float tx, ty, tvx, tvy, ta;    /* latest raw packet target */
    uint8_t model, colour;
    uint8_t hp;
    bool in_car, siren, fire, wreck;
    float horn_t;            /* > 0: visual/audio honk ripple on P2 */
    float my_horn_t;         /* > 0: local honk ripple */
    float hit_cool;          /* local car-vs-P2 collision cooldown */
    float respawn_t;         /* auto-respawn timer during active MP match */

    /* packet scheduler & reliable multi-slot event queue */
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
    bool pending_welcome;    /* Host: send initial ROAM regroup packet on first link */
} mp_t;

void mp_init(void);
void mp_auto(void);
void mp_start(bool host);
void mp_stop(void);
void mp_tick(float dt);
/** Switch/start a multiplayer mode (Roam, Race, Crown). Works from Host or Guest! */
void mp_select_mode(int mode);
/** Warp local player beside P2 (on a clear road tile). */
void mp_meet_up(void);
/** Honk horn (and ping P2 over BLE when linked). */
void mp_honk(void);
/** True if local car is held at the start line during 3..2..1 countdown. */
bool mp_frozen(void);
/** Target pointer for MP (e.g. next race checkpoint, or crown holder); false if none. */
bool mp_target(float *x, float *y);
/** Short human-readable status word for menus/status. */
const char *mp_state_name(void);
const char *mp_mode_name(int mode);
/** True if local player currently holds the crown in CROWN mode. */
bool mp_i_hold_crown(void);
/** True if P2 currently holds the crown in CROWN mode. */
bool mp_peer_holds_crown(void);
