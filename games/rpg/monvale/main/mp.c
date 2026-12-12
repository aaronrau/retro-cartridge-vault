// Monster Vale Bluetooth LE multiplayer: live walking P2 companion on overworld,
// auto-popup PvP Wager Invite on P2, mutual Accept / Decline, and lockstep PvP battles!
#include "mp.h"
#include "battle.h"
#include "game_int.h"
#include <stdio.h>
#include <string.h>

static uint8_t s_wager_rev = 1;
static uint8_t s_peer_wager_rev = 0;
static float s_roster_t = 0;

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static void put_s16(uint8_t *p, int16_t v) { put_u16(p, (uint16_t)v); }
static int16_t get_s16(const uint8_t *p)   { return (int16_t)get_u16(p); }
static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}
static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool ev_seen(uint8_t seq)
{
    for (int i = 0; i < MP_EV_HIST; i++)
        if (W.mp.rx_ev_hist[i] == seq) return true;
    W.mp.rx_ev_hist[W.mp.rx_ev_idx] = seq;
    W.mp.rx_ev_idx = (uint8_t)((W.mp.rx_ev_idx + 1) % MP_EV_HIST);
    return false;
}

static void ev_enqueue(const uint8_t pkt[MP_PKT_LEN])
{
    if (!W.mp.linked) return;
    plat_mp_send(pkt, MP_PKT_LEN);
    int idx = W.mp.ev_n < MP_EV_Q ? W.mp.ev_n++ : (MP_EV_Q - 1);
    memcpy(W.mp.ev_q[idx].pkt, pkt, MP_PKT_LEN);
    W.mp.ev_q[idx].reps = 3;
    W.mp.ev_q[idx].rep_t = 0.08f;
}

static uint8_t next_ev_seq(void)
{
    W.mp.ev_seq++;
    if (W.mp.ev_seq == 0) W.mp.ev_seq = 1;
    return W.mp.ev_seq;
}

static void reset_wager_state(void)
{
    W.mp.wager_stage = WAGER_NONE;
    W.mp.my_bet_slot = -1;
    W.mp.my_accepted = false;
    W.mp.peer_in_lobby = false;
    W.mp.peer_accepted = false;
    W.mp.peer_has_bet = false;
    memset(&W.mp.peer_bet_mon, 0, sizeof(W.mp.peer_bet_mon));
}

void mp_init(void)
{
    memset(&W.mp, 0, sizeof(W.mp));
    W.mp.my_bet_slot = -1;
    W.mp.state = (uint8_t)plat_mp_state();
}

void mp_auto(void)
{
    reset_wager_state();
    W.mp.peer_valid = false;
    W.mp.ev_n = 0;
    plat_mp_auto();
}

void mp_start(bool host)
{
    reset_wager_state();
    W.mp.peer_valid = false;
    W.mp.ev_n = 0;
    plat_mp_start(host);
}

void mp_stop(void)
{
    reset_wager_state();
    W.mp.peer_valid = false;
    W.mp.linked = false;
    W.mp.was_linked = false;
    W.mp.ev_n = 0;
    if (W.mode == MODE_BATTLE && B.type == BTYPE_PVP) battle_pvp_peer_left();
    plat_mp_stop();
}

static void send_state_pkt(void)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    p[1] = ++W.mp.tx_seq;
    put_s16(&p[2], W.px);
    put_s16(&p[4], W.py);
    put_s16(&p[6], W.fx);
    put_s16(&p[8], W.fy);
    p[10] = (uint8_t)clampi((int)(W.mv * 255.0f), 0, 255);
    p[11] = W.dir;
    p[12] = W.nmon > 0 ? W.box[0].sp : 0;
    p[13] = W.nmon > 0 ? W.box[0].lv : 1;
    p[14] = W.nmon;
    p[15] = (W.mode == MODE_BATTLE) ? 1 : 0;
    plat_mp_send(p, sizeof(p));
}

static void send_roster_pkt(bool reliable)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_ROSTER);
    p[1] = reliable ? next_ev_seq() : ++W.mp.tx_seq;
    int tn = game_active_count();
    p[2] = (uint8_t)tn;
    for (int i = 0; i < tn && i < PARTY_MAX; i++) {
        p[3 + i * 3 + 0] = W.box[i].sp;
        p[3 + i * 3 + 1] = W.box[i].lv;
        p[3 + i * 3 + 2] = W.box[i].won_pvp;
    }
    bool has_bet = (W.mp.my_bet_slot >= 0 && W.mp.my_bet_slot < W.nmon);
    uint8_t fl = 0;
    if (W.mp.wager_stage == WAGER_OFFER) fl |= 1;
    if (W.mp.my_accepted) fl |= 2;
    if (has_bet) fl |= 4;
    p[12] = fl;
    if (has_bet) {
        const mon_t *bm = &W.box[W.mp.my_bet_slot];
        p[13] = bm->sp;
        p[14] = bm->lv;
        put_u16(&p[15], bm->xp);
        p[17] = bm->won_pvp;
    }
    p[18] = s_wager_rev;
    if (reliable) ev_enqueue(p);
    else plat_mp_send(p, sizeof(p));
}

static void send_ctrl(uint8_t cmd, uint8_t match_id, uint32_t seed)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_CTRL);
    p[1] = next_ev_seq();
    p[2] = cmd;
    p[3] = match_id;
    put_u32(&p[4], seed);
    int tn = game_active_count();
    bool has_bet = (W.mp.my_bet_slot >= 0 && W.mp.my_bet_slot < W.nmon);
    p[8] = (uint8_t)((tn & 3) | (has_bet ? 4 : 0) |
                     (W.mp.wager_stage == WAGER_OFFER ? 8 : 0) |
                     (W.mp.my_accepted ? 16 : 0));
    if (has_bet) {
        const mon_t *bm = &W.box[W.mp.my_bet_slot];
        p[9] = bm->sp;
        p[10] = bm->lv;
        put_u16(&p[11], bm->xp);
    }
    p[13] = s_wager_rev;
    for (int i = 0; i < tn && i < PARTY_MAX; i++) {
        p[14 + i * 2 + 0] = W.box[i].sp;
        p[14 + i * 2 + 1] = W.box[i].lv;
    }
    ev_enqueue(p);
}

static void host_try_launch_pvp(void)
{
    if (!W.mp.is_host || !W.mp.linked) return;
    if (W.mp.wager_stage != WAGER_OFFER) return;
    if (!W.mp.my_accepted || !W.mp.peer_accepted) return;
    if (W.mp.peer_team_n == 0) return;

    W.mp.match_id++;
    if (W.mp.match_id == 0) W.mp.match_id = 1;
    W.mp.match_seed = plat_rand() | 1u;
    send_ctrl(MPCTRL_START, W.mp.match_id, W.mp.match_seed);

    bool has_bet = (W.mp.my_bet_slot >= 0) || W.mp.peer_has_bet;
    int bet_slot = W.mp.my_bet_slot;
    mon_t foe_bet = W.mp.peer_bet_mon;
    if (!W.mp.peer_has_bet) memset(&foe_bet, 0, sizeof(foe_bet));
    W.mp.wager_stage = WAGER_NONE;
    W.mp.my_accepted = false;
    W.mp.peer_accepted = false;
    W.mp.peer_in_lobby = false;
    battle_start_pvp(W.mp.peer_team, W.mp.peer_team_n, bet_slot, &foe_bet, has_bet, W.mp.match_seed);
}

void mp_wager_enter(void)
{
    if (!W.mp.linked) {
        W.mode = MODE_BT;
        W.mode_t = 0;
        game_sfx(SFX_OK);
        return;
    }
    if (W.nmon == 0) return;
    W.mp.wager_stage = WAGER_PICK;
    W.mp.my_accepted = false;
    W.mp.my_bet_slot = 0;
    W.wager_scroll = 0;
    W.mode = MODE_WAGER;
    W.mode_t = 0;
    W.banner_t = 0;
    W.touch = false;
    send_roster_pkt(true);
    game_sfx(SFX_OK);
}

void mp_wager_pick_bet(int slot)
{
    if (slot < -1 || slot >= W.nmon) slot = -1;
    W.mp.my_bet_slot = (int8_t)slot;
    /* If P2 ALREADY showed their offer (we saw "WIN <MON> / TAP TO BET:"), picking our counter-bet
     * counts as accepting right away — cutting out an extra confirm tap! */
    bool responding = W.mp.peer_in_lobby;
    W.mp.my_accepted = responding;
    if (!responding) W.mp.peer_accepted = false;
    W.mp.wager_stage = WAGER_OFFER;
    W.mode = MODE_WAGER;
    s_wager_rev++;
    send_roster_pkt(true);
    send_ctrl(MPCTRL_OFFER, W.mp.match_id, 0);
    if (responding) send_ctrl(MPCTRL_ACCEPT, W.mp.match_id, 0);
    game_sfx(SFX_OK);
    host_try_launch_pvp();
}

void mp_wager_accept(void)
{
    if (W.mp.wager_stage != WAGER_OFFER) return;
    if (!W.mp.peer_in_lobby) {
        game_sfx(SFX_TICK);
        return;
    }
    W.mp.my_accepted = true;
    send_roster_pkt(true);
    send_ctrl(MPCTRL_ACCEPT, W.mp.match_id, 0);
    game_sfx(SFX_OK);
    host_try_launch_pvp();
}

void mp_wager_decline(void)
{
    if (W.mp.linked && W.mp.wager_stage != WAGER_NONE)
        send_ctrl(MPCTRL_DECLINE, W.mp.match_id, 0);
    reset_wager_state();
    if (W.mode == MODE_WAGER) {
        W.mode = MODE_FIELD;
        W.mode_t = 0;
    }
    game_sfx(SFX_BACK);
}

void mp_send_pvp_act(uint8_t turn_no, uint8_t kind, uint8_t arg, uint16_t seed_hi)
{
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_PVP_ACT);
    p[1] = next_ev_seq();
    p[2] = W.mp.match_id;
    p[3] = turn_no;
    p[4] = kind;
    p[5] = arg;
    put_u16(&p[6], seed_hi);
    ev_enqueue(p);
}

static void handle_pkt(const uint8_t p[MP_PKT_LEN])
{
    if ((p[0] & 0xF0u) != MP_MAGIC_HI) return;
    uint8_t type = p[0] & 0x0Fu;

    if (type == MP_PKT_STATE) {
        int16_t px = get_s16(&p[2]), py = get_s16(&p[4]);
        int16_t fx = get_s16(&p[6]), fy = get_s16(&p[8]);
        float mv = (float)p[10] / 255.0f;
        float tx = ((float)fx + (float)(px - fx) * mv) * (float)TS;
        float ty = ((float)fy + (float)(py - fy) * mv) * (float)TS;
        if (!W.mp.peer_valid) { W.mp.disp_x = tx; W.mp.disp_y = ty; }
        W.mp.peer_valid = true;
        W.mp.peer_rx_t = W.t;
        W.mp.px = px; W.mp.py = py; W.mp.fx = fx; W.mp.fy = fy;
        W.mp.mv = mv;
        W.mp.tgt_x = tx; W.mp.tgt_y = ty;
        W.mp.peer_moving = (px != fx || py != fy) && mv < 0.99f;
        W.mp.dir = p[11] & 3;
        W.mp.peer_lead_sp = p[12] < MON_SPECIES ? p[12] : 0;
        W.mp.peer_lead_lv = p[13] > 0 ? p[13] : 1;
        W.mp.peer_cnt = p[14];
        W.mp.peer_in_battle = (p[15] & 1) != 0;
        return;
    }

    if (type == MP_PKT_ROSTER) {
        int tn = p[2];
        if (tn < 1) tn = 1;
        if (tn > PARTY_MAX) tn = PARTY_MAX;
        W.mp.peer_team_n = (uint8_t)tn;
        for (int i = 0; i < tn; i++) {
            uint8_t sp = p[3 + i * 3 + 0] < MON_SPECIES ? p[3 + i * 3 + 0] : 0;
            uint8_t lv = p[3 + i * 3 + 1] > 0 ? p[3 + i * 3 + 1] : 1;
            mon_make(&W.mp.peer_team[i], sp, lv, p[3 + i * 3 + 2] != 0);
        }
        uint8_t fl = p[12];
        W.mp.peer_in_lobby = (fl & 1) != 0;
        W.mp.peer_has_bet = (fl & 4) != 0;
        if (W.mp.peer_has_bet) {
            uint8_t bsp = p[13] < MON_SPECIES ? p[13] : 0;
            uint8_t blv = p[14] > 0 ? p[14] : 1;
            mon_make(&W.mp.peer_bet_mon, bsp, blv, p[17] != 0);
            W.mp.peer_bet_mon.xp = get_u16(&p[15]);
        } else {
            memset(&W.mp.peer_bet_mon, 0, sizeof(W.mp.peer_bet_mon));
        }
        uint8_t rev = p[18];
        if (rev != s_peer_wager_rev) {
            s_peer_wager_rev = rev;
            W.mp.my_accepted = false;
        }
        W.mp.peer_accepted = (fl & 2) != 0;
        host_try_launch_pvp();
        return;
    }

    if (ev_seen(p[1])) return;

    if (type == MP_PKT_PVP_ACT) {
        uint8_t mid = p[2], tno = p[3], kind = p[4], arg = p[5];
        uint16_t shi = get_u16(&p[6]);
        if (mid == W.mp.match_id) battle_pvp_rx_act(tno, kind, arg, shi);
        return;
    }

    if (type == MP_PKT_CTRL) {
        uint8_t cmd = p[2];
        uint8_t mid = p[3];
        uint32_t seed = get_u32(&p[4]);
        int tn = p[8] & 3;
        bool has_bet = (p[8] & 4) != 0;
        if (tn >= 1 && tn <= PARTY_MAX && W.mp.peer_team_n == 0) {
            W.mp.peer_team_n = (uint8_t)tn;
            for (int i = 0; i < tn; i++) {
                uint8_t sp = p[14 + i * 2] < MON_SPECIES ? p[14 + i * 2] : 0;
                uint8_t lv = p[14 + i * 2 + 1] > 0 ? p[14 + i * 2 + 1] : 1;
                mon_make(&W.mp.peer_team[i], sp, lv, false);
            }
        }
        if (cmd == MPCTRL_OFFER || cmd == MPCTRL_ACCEPT || cmd == MPCTRL_START) {
            W.mp.peer_has_bet = has_bet;
            if (has_bet) {
                uint8_t bsp = p[9] < MON_SPECIES ? p[9] : 0;
                uint8_t blv = p[10] > 0 ? p[10] : 1;
                mon_make(&W.mp.peer_bet_mon, bsp, blv, false);
                W.mp.peer_bet_mon.xp = get_u16(&p[11]);
            } else {
                memset(&W.mp.peer_bet_mon, 0, sizeof(W.mp.peer_bet_mon));
            }
        }

        if (cmd == MPCTRL_OFFER) {
            bool peer_offered = (p[8] & 8) != 0;
            bool peer_acc = (p[8] & 16) != 0;
            W.mp.peer_in_lobby = peer_offered;
            uint8_t rev = p[13];
            if (rev != s_peer_wager_rev) {
                s_peer_wager_rev = rev;
                W.mp.my_accepted = false;
                W.mp.peer_accepted = peer_acc;
            } else if (peer_acc) {
                W.mp.peer_accepted = true;
            }
            /* AUTO-POPUP STRAIGHT TO 1-TAP PICK ("WIN <MON>! TAP 1 TO BET:") on P2's watch! */
            if (peer_offered && W.starter_picked && W.mp.wager_stage == WAGER_NONE &&
                (W.mode == MODE_FIELD || W.mode == MODE_TEAM || W.mode == MODE_BT ||
                 W.mode == MODE_MAP || W.mode == MODE_DEX || W.mode == MODE_MENU)) {
                W.mp.wager_stage = WAGER_PICK;
                W.wager_scroll = 0;
                W.mode = MODE_WAGER;
                W.mode_t = 0;
                W.banner_t = 0;
                W.touch = false;
                game_sfx(SFX_CHALLENGE);
            }
            send_roster_pkt(false);
            host_try_launch_pvp();
        } else if (cmd == MPCTRL_ACCEPT) {
            W.mp.peer_in_lobby = true;
            W.mp.peer_accepted = true;
            game_sfx(SFX_TICK);
            host_try_launch_pvp();
        } else if (cmd == MPCTRL_DECLINE) {
            reset_wager_state();
            if (W.mode == MODE_WAGER) {
                W.mode = MODE_FIELD;
                W.mode_t = 0;
            }
            game_sfx(SFX_BACK);
        } else if (cmd == MPCTRL_START) {
            W.mp.match_id = mid;
            W.mp.match_seed = seed;
            bool any_bet = (W.mp.my_bet_slot >= 0) || W.mp.peer_has_bet;
            int bet_slot = W.mp.my_bet_slot;
            mon_t foe_bet = W.mp.peer_bet_mon;
            if (!W.mp.peer_has_bet) memset(&foe_bet, 0, sizeof(foe_bet));
            W.mp.wager_stage = WAGER_NONE;
            W.mp.my_accepted = false;
            W.mp.peer_accepted = false;
            W.mp.peer_in_lobby = false;
            battle_start_pvp(W.mp.peer_team, W.mp.peer_team_n, bet_slot, &foe_bet, any_bet, seed);
        }
    }
}

void mp_tick(float dt)
{
    W.mp.state = (uint8_t)plat_mp_state();
    W.mp.is_host = plat_mp_is_host();
    W.mp.linked = (W.mp.state == PLAT_MP_CONNECTED);
    W.mp.rssi = (int8_t)plat_mp_rssi();

    if (W.mp.linked && !W.mp.was_linked) {
        W.mp.was_linked = true;
        W.mp.peer_valid = false;
        W.mp.peer_team_n = 0;
        memset(W.mp.rx_ev_hist, 0, sizeof(W.mp.rx_ev_hist));
        send_state_pkt();
        send_roster_pkt(true);
        if (W.mode == MODE_FIELD) game_sfx(SFX_CHALLENGE);
    } else if (!W.mp.linked && W.mp.was_linked) {
        W.mp.was_linked = false;
        W.mp.peer_valid = false;
        W.mp.ev_n = 0;
        if (W.mode == MODE_BATTLE && B.type == BTYPE_PVP) battle_pvp_peer_left();
        if (W.mode == MODE_WAGER) {
            reset_wager_state();
            W.mode = MODE_FIELD;
        } else {
            reset_wager_state();
        }
    }

    if (!W.mp.linked) return;

    uint8_t buf[MP_PKT_LEN];
    for (int i = 0; i < 16; i++) {
        size_t n = plat_mp_recv(buf, sizeof(buf));
        if (n < MP_PKT_LEN) break;
        handle_pkt(buf);
    }

    for (int i = 0; i < W.mp.ev_n; ) {
        W.mp.ev_q[i].rep_t -= dt;
        if (W.mp.ev_q[i].rep_t <= 0) {
            plat_mp_send(W.mp.ev_q[i].pkt, MP_PKT_LEN);
            if (--W.mp.ev_q[i].reps == 0) {
                for (int j = i + 1; j < W.mp.ev_n; j++) W.mp.ev_q[j - 1] = W.mp.ev_q[j];
                W.mp.ev_n--;
                continue;
            }
            W.mp.ev_q[i].rep_t = 0.11f;
        }
        i++;
    }

    bool moving = (W.px != W.fx || W.py != W.fy) && W.mv < 0.99f;
    float period = moving ? 0.05f : 0.25f;
    W.mp.tx_acc += dt;
    if (W.mp.tx_acc >= period) {
        W.mp.tx_acc = 0;
        send_state_pkt();
    }

    if (W.mp.wager_stage != WAGER_NONE || W.mp.peer_in_lobby) {
        s_roster_t += dt;
        if (s_roster_t >= 0.45f) {
            s_roster_t = 0;
            send_roster_pkt(false);
        }
    }

    /* Smooth 60 fps interpolation for walking P2 companion */
    if (W.mp.peer_valid) {
        float dx = W.mp.tgt_x - W.mp.disp_x;
        float dy = W.mp.tgt_y - W.mp.disp_y;
        if (fabsf(dx) > 64.0f || fabsf(dy) > 64.0f) {
            W.mp.disp_x = W.mp.tgt_x;
            W.mp.disp_y = W.mp.tgt_y;
        } else {
            float k = 1.0f - expf(-16.0f * dt);
            W.mp.disp_x += dx * k;
            W.mp.disp_y += dy * k;
        }
    }
}

const char *mp_state_name(void)
{
    switch (W.mp.state) {
    case PLAT_MP_OFF:        return "OFF";
    case PLAT_MP_HOSTING:    return "HOST";
    case PLAT_MP_SCANNING:   return "JOIN";
    case PLAT_MP_AUTO:       return "AUTO";
    case PLAT_MP_CONNECTING: return "LINKING";
    case PLAT_MP_CONNECTED:  return W.mp.is_host ? "HOST 2P" : "JOIN 2P";
    default:                 return "?";
    }
}

void mp_peer_world_xy(int *wx, int *wy)
{
    *wx = (int)(W.mp.disp_x + 0.5f);
    *wy = (int)(W.mp.disp_y + 0.5f);
}

bool mp_peer_animating(void)
{
    return W.mp.peer_valid && (W.mp.peer_moving ||
           fabsf(W.mp.tgt_x - W.mp.disp_x) > 0.6f ||
           fabsf(W.mp.tgt_y - W.mp.disp_y) > 0.6f);
}
