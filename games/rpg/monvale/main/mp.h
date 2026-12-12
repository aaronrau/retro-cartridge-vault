// Monster Vale Bluetooth LE multiplayer: live walking P2 companion on overworld,
// auto-popup Wager Challenge Invite, mutual Accept / Decline, and lockstep 2P PvP!
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "mons.h"
#include "plat.h"

#define MP_PKT_LEN 20
#define MP_EV_Q    6
#define MP_EV_HIST 12

#define MP_MAGIC_HI 0xD0u
enum {
    MP_PKT_STATE   = 1,   /* overworld walking position + lead monster */
    MP_PKT_ROSTER  = 2,   /* 3-mon PvP party + wager offer + accept flag */
    MP_PKT_PVP_ACT = 3,   /* lockstep turn action */
    MP_PKT_CTRL    = 4,   /* challenge / accept / decline / start match */
};

enum {
    MPCTRL_OFFER   = 1,
    MPCTRL_ACCEPT  = 2,
    MPCTRL_DECLINE = 3,
    MPCTRL_START   = 4,
};

enum {
    WAGER_NONE,           /* not in PvP lobby */
    WAGER_INVITE,         /* auto-popup on P2 when friend challenges! */
    WAGER_PICK,           /* picking which monster to bet (or NO BET) */
    WAGER_OFFER,          /* reviewing both bets side-by-side: ACCEPT! / CANCEL */
};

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

    /* live walking P2 companion on overworld */
    bool peer_valid;
    float peer_rx_t;
    int16_t px, py, fx, fy;
    float mv;
    float tgt_x, tgt_y, disp_x, disp_y;
    bool peer_moving;
    uint8_t dir;
    uint8_t peer_lead_sp, peer_lead_lv, peer_cnt;
    bool peer_in_battle;

    /* PvP wager negotiation */
    uint8_t wager_stage;    /* WAGER_* */
    int8_t my_bet_slot;     /* 0..MAX_OWNED-1, or -1 = NO BET */
    bool my_accepted;
    bool peer_in_lobby;
    bool peer_accepted;
    bool peer_has_bet;
    mon_t peer_bet_mon;
    mon_t peer_team[PARTY_MAX];
    uint8_t peer_team_n;
    uint8_t match_id;
    uint32_t match_seed;

    /* stats */
    uint16_t pvp_wins, pvp_losses, mons_won, mons_lost;

    /* reliable queues */
    float tx_acc;
    uint8_t tx_seq;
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

void mp_wager_enter(void);
void mp_wager_pick_bet(int slot);   /* slot 0..MAX_OWNED-1, or -1 for NO BET */
void mp_wager_accept(void);
void mp_wager_decline(void);
void mp_send_pvp_act(uint8_t turn_no, uint8_t kind, uint8_t arg, uint16_t seed_hi);

const char *mp_state_name(void);
void mp_peer_world_xy(int *wx, int *wy);
bool mp_peer_animating(void);
