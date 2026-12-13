// GigaWatt 2P BLE multiplayer protocol: 20-byte packets, P2 dead-reckoning & 6-slot reliable FIFO.
#include "mp.h"
#include "game_int.h"

#include <stdio.h>

const char *const MPMODE_NAMES[MPMODE_COUNT] = {"CO-OP", "RACE", "VS CLASH"};

static inline void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)(v >> 8); }
static inline uint16_t get_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline int16_t get_i16(const uint8_t *p) { return (int16_t)get_u16(p); }

static bool ev_seen(uint8_t seq)
{
    for (int i = 0; i < MP_EV_HIST; i++) {
        if (W.mp.rx_ev_hist[i] == seq) return true;
    }
    W.mp.rx_ev_hist[W.mp.rx_ev_idx] = seq;
    W.mp.rx_ev_idx = (uint8_t)((W.mp.rx_ev_idx + 1) % MP_EV_HIST);
    return false;
}

static void queue_ev(uint8_t ev_type, uint8_t arg0, int16_t a16, int16_t b16)
{
    if (!W.mp.linked) return;
    if (W.mp.ev_n >= MP_EV_Q) {
        memmove(&W.mp.ev_q[0], &W.mp.ev_q[1], sizeof(W.mp.ev_q[0]) * (MP_EV_Q - 1));
        W.mp.ev_n = MP_EV_Q - 1;
    }
    mp_ev_slot_t *s = &W.mp.ev_q[W.mp.ev_n++];
    memset(s, 0, sizeof(*s));
    W.mp.ev_seq++;
    if (W.mp.ev_seq == 0) W.mp.ev_seq = 1;
    s->pkt[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
    s->pkt[1] = W.mp.ev_seq;
    s->pkt[2] = W.mp.round_id;
    s->pkt[3] = ev_type;
    s->pkt[4] = arg0;
    put_u16(&s->pkt[5], (uint16_t)a16);
    put_u16(&s->pkt[7], (uint16_t)b16);
    s->reps = 3;
    s->rep_t = 0.0f;
    plat_mp_send(s->pkt, MP_PKT_LEN);
}

void mp_init(void)
{
    memset(&W.mp, 0, sizeof(W.mp));
    W.mp.peer_hero = (uint8_t)((W.my_hero + 1) % HERO_COUNT);
    plat_mp_auto();
}

void mp_auto(void)
{
    W.mp.linked = false;
    W.mp.peer_valid = false;
    plat_mp_auto();
}

void mp_start(bool host)
{
    W.mp.linked = false;
    W.mp.peer_valid = false;
    plat_mp_start(host);
}

void mp_stop(void)
{
    W.mp.linked = false;
    W.mp.was_linked = false;
    W.mp.peer_valid = false;
    W.mp.ev_n = 0;
    W.mp.start_reps = 0;
    plat_mp_stop();
}

void mp_launch_stage(int stage, int mp_mode)
{
    if (!W.mp.linked) return;
    W.mp.round_id++;
    if (W.mp.round_id == 0) W.mp.round_id = 1;
    W.mp.stage = (uint8_t)clampi(stage, 0, STAGE_COUNT - 1);
    W.mp.mp_mode = (uint8_t)clampi(mp_mode, 0, MPMODE_COUNT - 1);
    W.mp.seed = (uint16_t)(wrand() & 0xFFFFu);
    if (W.mp.seed == 0) W.mp.seed = 0x1337u;

    memset(W.mp.start_pkt, 0, MP_PKT_LEN);
    W.mp.start_pkt[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_START);
    W.mp.start_pkt[1] = W.mp.round_id;
    W.mp.start_pkt[2] = W.mp.mp_mode;
    W.mp.start_pkt[3] = W.mp.stage;
    put_u16(&W.mp.start_pkt[4], W.mp.seed);
    W.mp.start_pkt[6] = W.my_hero;
    W.mp.start_reps = 5;
    W.mp.start_rep_t = 0.0f;
    plat_mp_send(W.mp.start_pkt, MP_PKT_LEN);

    game_start_stage(W.mp.stage, W.mp.mp_mode, true, W.mp.seed);
}

void mp_notify_pick(uint8_t hero_id, int req, int mp_mode)
{
    queue_ev(MPEV_PICK, hero_id, (int16_t)req, (int16_t)mp_mode);
}

void mp_send_block_hit(int tx, int ty, uint8_t kind) { queue_ev(MPEV_BLOCK_HIT, kind, (int16_t)tx, (int16_t)ty); }
void mp_send_watt_take(int tx, int ty) { queue_ev(MPEV_WATT_TAKE, 0, (int16_t)tx, (int16_t)ty); }
void mp_send_enemy_act(uint8_t idx, int16_t act, float x)
{
    queue_ev(MPEV_ENEMY_ACT, idx, act, (int16_t)(x * 4.0f));
}
void mp_send_cryo_orb(float x, float y, int dir)
{
    queue_ev(MPEV_CRYO_ORB, dir > 0 ? 1 : 0, (int16_t)(x * 8.0f), (int16_t)(y * 8.0f));
}
void mp_send_bonk(uint8_t kind, float dvx, float dvy)
{
    queue_ev(MPEV_PLAYER_BONK, kind, (int16_t)(dvx * 8.0f), (int16_t)(dvy * 8.0f));
}
void mp_send_goal(uint8_t kind, int16_t val, float fin_t)
{
    queue_ev(MPEV_GOAL, kind, val, (int16_t)(fin_t * 10.0f));
}
void mp_send_pod_pop(float x, float y)
{
    queue_ev(MPEV_POD_POP, 0, (int16_t)(x * 8.0f), (int16_t)(y * 8.0f));
}

static void send_state(void)
{
    uint8_t b[MP_PKT_LEN];
    memset(b, 0, sizeof(b));
    const player_t *p = &W.p[0];
    uint8_t flags = 0;
    if (p->dir < 0) flags |= MPF_LEFT;
    if (p->grounded) flags |= MPF_GROUND;
    if (p->climbing) flags |= MPF_CLIMB;
    if (p->reactor_t > 0.0f) flags |= MPF_REACTOR;
    if (p->invuln_t > 0.0f) flags |= MPF_INVULN;
    if (p->pod) flags |= MPF_POD;
    if (p->dead) flags |= MPF_DEAD;
    if (p->finished) flags |= MPF_FIN;

    b[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    b[1] = ++W.mp.tx_seq;
    b[2] = W.mp.round_id;
    put_u16(&b[3], (uint16_t)clampi((int)(p->x * 8.0f), 0, 65535));
    put_u16(&b[5], (uint16_t)clampi((int)(p->y * 8.0f), 0, 65535));
    put_u16(&b[7], (uint16_t)(int16_t)clampi((int)(p->vx * 8.0f), -32000, 32000));
    put_u16(&b[9], (uint16_t)(int16_t)clampi((int)(p->vy * 8.0f), -32000, 32000));
    b[11] = flags;
    b[12] = (uint8_t)((W.my_hero & 0x03u) | ((W.my_outfit & 0x03u) << 2) | ((p->power & 0x0Fu) << 4));
    b[13] = (uint8_t)((int)(p->anim_t * 8.0f) & 0xFF);
    put_u16(&b[14], p->watts);
    b[16] = p->cores;
    put_u16(&b[17], (uint16_t)(p->score / 10u));
    b[19] = W.mp_mode;
    plat_mp_send(b, MP_PKT_LEN);
}

static void handle_rx(const uint8_t *b, size_t n)
{
    if (n < 8 || (b[0] & 0xF0u) != MP_MAGIC_HI) return;
    uint8_t type = b[0] & 0x0Fu;

    if (type == MP_PKT_STATE && n >= MP_PKT_LEN) {
        W.mp.peer_valid = true;
        W.mp.peer_rx_t = W.t;
        W.mp.tx = (float)get_u16(&b[3]) / 8.0f;
        W.mp.ty = (float)get_u16(&b[5]) / 8.0f;
        W.mp.tvx = (float)get_i16(&b[7]) / 8.0f;
        W.mp.tvy = (float)get_i16(&b[9]) / 8.0f;
        W.mp.peer_flags = b[11];
        W.mp.peer_hero = (uint8_t)((b[12] & 0x03u) % HERO_COUNT);
        W.mp.peer_outfit = (uint8_t)(((b[12] >> 2) & 0x03u) % OUTFIT_COUNT);
        W.mp.peer_power = (uint8_t)((b[12] >> 4) & 0x0Fu);
        W.mp.peer_anim = b[13];
        W.mp.peer_watts = get_u16(&b[14]);
        W.mp.peer_cores = b[16];
        W.mp.peer_score = (uint32_t)get_u16(&b[17]) * 10u;

        if (W.p[1].used) {
            W.p[1].hero_id = W.mp.peer_hero;
            W.p[1].outfit = W.mp.peer_outfit;
            W.p[1].power = W.mp.peer_power;
            W.p[1].dir = (W.mp.peer_flags & MPF_LEFT) ? -1 : 1;
            W.p[1].grounded = (W.mp.peer_flags & MPF_GROUND) != 0;
            W.p[1].climbing = (W.mp.peer_flags & MPF_CLIMB) != 0;
            W.p[1].reactor_t = (W.mp.peer_flags & MPF_REACTOR) ? 1.0f : 0.0f;
            W.p[1].invuln_t = (W.mp.peer_flags & MPF_INVULN) ? 1.0f : 0.0f;
            W.p[1].pod = (W.mp.peer_flags & MPF_POD) != 0;
            W.p[1].dead = (W.mp.peer_flags & MPF_DEAD) != 0;
            W.p[1].finished = (W.mp.peer_flags & MPF_FIN) != 0;
            W.p[1].watts = W.mp.peer_watts;
            W.p[1].cores = W.mp.peer_cores;
            W.p[1].score = W.mp.peer_score;
            if (fabsf(W.p[1].x - W.mp.tx) > 40.0f || fabsf(W.p[1].y - W.mp.ty) > 40.0f) {
                W.p[1].x = W.mp.tx;
                W.p[1].y = W.mp.ty;
            }
        }
    } else if (type == MP_PKT_START && n >= 8) {
        uint8_t rid = b[1];
        if (rid != 0 && rid != W.mp.round_id) {
            W.mp.round_id = rid;
            W.mp.mp_mode = b[2] < MPMODE_COUNT ? b[2] : MPMODE_COOP;
            W.mp.stage = b[3] < STAGE_COUNT ? b[3] : STAGE_YARD;
            W.mp.seed = get_u16(&b[4]);
            W.mp.peer_hero = b[6] < HERO_COUNT ? b[6] : HERO_TRUMP;
            game_start_stage(W.mp.stage, W.mp.mp_mode, true, W.mp.seed);
        }
    } else if (type == MP_PKT_EVENT && n >= 9) {
        uint8_t seq = b[1];
        if (ev_seen(seq)) return;
        uint8_t ev = b[3];
        uint8_t arg0 = b[4];
        int16_t a16 = get_i16(&b[5]);
        int16_t b16 = get_i16(&b[7]);

        switch (ev) {
        case MPEV_BLOCK_HIT:
            W.mp.blocks_rx++;
            if (W.mode == MODE_PLAY) play_bump_tile(a16, b16, 1, arg0 == 1, true);
            break;
        case MPEV_WATT_TAKE:
            if (W.mode == MODE_PLAY) play_apply_net_watt(a16, b16);
            break;
        case MPEV_ENEMY_ACT:
            W.mp.enemies_rx++;
            if (W.mode == MODE_PLAY) play_apply_net_enemy(arg0, a16, (float)b16 / 4.0f);
            break;
        case MPEV_CRYO_ORB:
            W.mp.orbs_rx++;
            if (W.mode == MODE_PLAY) {
                play_spawn_orb(1, (float)a16 / 8.0f, (float)b16 / 8.0f, arg0 ? 1 : -1);
                game_sfx(SFX_CRYO);
            }
            break;
        case MPEV_PLAYER_BONK:
            W.mp.bonks_rx++;
            if (W.mode == MODE_PLAY) play_apply_net_bonk(arg0, (float)a16 / 8.0f, (float)b16 / 8.0f);
            break;
        case MPEV_GOAL:
            W.mp.goals_rx++;
            if (W.mode == MODE_PLAY) play_apply_net_goal(arg0, a16, (float)b16 / 10.0f);
            break;
        case MPEV_POD_POP:
            if (W.mode == MODE_PLAY) play_apply_net_pod_pop((float)a16 / 8.0f, (float)b16 / 8.0f);
            break;
        case MPEV_PICK:
            W.mp.peer_hero = arg0 < HERO_COUNT ? arg0 : HERO_TRUMP;
            if (b16 >= 0 && b16 < MPMODE_COUNT) W.mp_mode = (uint8_t)b16;
            if (W.mp.is_host && (a16 == 1 || a16 == 2)) {
                int st = (W.mp_mode == MPMODE_VS) ? STAGE_ARENA : (W.stage < STAGE_ARENA ? W.stage : STAGE_YARD);
                mp_launch_stage(st, W.mp_mode);
            }
            break;
        default:
            break;
        }
    }
}

void mp_tick(float dt)
{
    W.mp.state = (uint8_t)plat_mp_state();
    W.mp.is_host = plat_mp_is_host();
    W.mp.rssi = (int8_t)plat_mp_rssi();
    W.mp.linked = (W.mp.state == PLAT_MP_CONNECTED);

    if (W.mp.linked && !W.mp.was_linked) {
        W.mp.was_linked = true;
        game_sfx(SFX_POWERUP);
        game_banner("2P LINKED!", W.mp.is_host ? "YOU ARE HOST" : "JOINED HOST", 2.0f);
    } else if (!W.mp.linked && W.mp.was_linked) {
        W.mp.was_linked = false;
        W.mp.peer_valid = false;
        game_banner("2P LOST", "SOLO MODE", 1.8f);
    }

    /* Drain incoming BLE packets */
    uint8_t buf[MP_PKT_LEN];
    for (int i = 0; i < 16; i++) {
        size_t n = plat_mp_recv(buf, sizeof(buf));
        if (n == 0) break;
        handle_rx(buf, n);
    }

    if (!W.mp.linked) return;

    /* Retransmit START packet */
    if (W.mp.start_reps > 0) {
        W.mp.start_rep_t += dt;
        if (W.mp.start_rep_t >= 0.08f) {
            W.mp.start_rep_t = 0.0f;
            W.mp.start_reps--;
            plat_mp_send(W.mp.start_pkt, MP_PKT_LEN);
        }
    }

    /* Retransmit Reliable Event FIFO */
    for (int i = 0; i < W.mp.ev_n;) {
        mp_ev_slot_t *s = &W.mp.ev_q[i];
        s->rep_t += dt;
        if (s->rep_t >= 0.07f) {
            s->rep_t = 0.0f;
            if (s->reps > 1) {
                s->reps--;
                plat_mp_send(s->pkt, MP_PKT_LEN);
            } else {
                memmove(&W.mp.ev_q[i], &W.mp.ev_q[i + 1], sizeof(W.mp.ev_q[0]) * (size_t)(W.mp.ev_n - 1 - i));
                W.mp.ev_n--;
                continue;
            }
        }
        i++;
    }

    /* Transmit State Snapshot (25 Hz during play, 7 Hz in lobby) */
    W.mp.tx_acc += dt;
    float period = (W.mode == MODE_PLAY) ? 0.04f : 0.14f;
    if (W.mp.tx_acc >= period) {
        W.mp.tx_acc = 0.0f;
        send_state();
    }

    /* Smooth Dead-Reckoning of P2 */
    if (W.mode == MODE_PLAY && W.p[1].used && W.mp.peer_valid) {
        float age = clampf(W.t - W.mp.peer_rx_t, 0.0f, 0.15f);
        float pred_x = W.mp.tx + W.mp.tvx * age;
        float pred_y = W.mp.ty + W.mp.tvy * age;
        W.p[1].x += (pred_x - W.p[1].x) * fminf(1.0f, dt * 16.0f);
        W.p[1].y += (pred_y - W.p[1].y) * fminf(1.0f, dt * 16.0f);
        W.p[1].vx = W.mp.tvx;
        W.p[1].vy = W.mp.tvy;
        W.p[1].anim_t = (float)W.mp.peer_anim / 8.0f;
    }
}

const char *mp_state_name(void)
{
    switch (W.mp.state) {
    case PLAT_MP_OFF:        return "OFF";
    case PLAT_MP_HOSTING:    return "HOST";
    case PLAT_MP_SCANNING:   return "SCAN";
    case PLAT_MP_AUTO:       return "AUTO";
    case PLAT_MP_CONNECTING: return "LINK";
    case PLAT_MP_CONNECTED:  return W.mp.is_host ? "2P-H" : "2P-G";
    default:                 return "?";
    }
}
