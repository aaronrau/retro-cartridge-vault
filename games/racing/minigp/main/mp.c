// Mini GP Bluetooth LE multiplayer: 20-byte low-latency protocol, forward-predicted P2
// dead-reckoning, synced races/cups, and 4-slot reliable FIFO event queue. Portable C.
#include "mp.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "game_int.h"

#define MP_TX_FAST    0.040f  /* 25 Hz during race */
#define MP_TX_IDLE    0.140f  /* ~7 Hz in menus/lobby */
#define MP_EV_REP_DT  0.060f
#define MP_PEER_TIMEO 3.5f

static inline void put_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8); }
static inline uint16_t get_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline void put_i16(uint8_t *p, int16_t v) { put_u16(p, (uint16_t)v); }
static inline int16_t get_i16(const uint8_t *p) { return (int16_t)get_u16(p); }
static inline int16_t clamp_i16(float v) { return v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)v; }

const char *mp_state_name(void)
{
    switch (W.mp.state) {
    case PLAT_MP_HOSTING: return "HOST";
    case PLAT_MP_SCANNING: return "JOIN";
    case PLAT_MP_AUTO: return "AUTO";
    case PLAT_MP_CONNECTING: return "LINK";
    case PLAT_MP_CONNECTED: return W.mp.is_host ? "HOST" : "JOIN";
    default: return "OFF";
    }
}

static void send_event_reliable(uint8_t ev_type, uint8_t arg0, int16_t a16, int16_t b16)
{
    mp_t *M = &W.mp;
    if (!M->linked) return;
    if (++M->ev_seq == 0) M->ev_seq = 1;
    uint8_t pkt[MP_PKT_LEN];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_EVENT);
    pkt[1] = M->ev_seq;
    pkt[2] = ev_type;
    pkt[3] = arg0;
    put_i16(pkt + 4, a16);
    put_i16(pkt + 6, b16);
    pkt[8] = M->round_id;
    plat_mp_send(pkt, MP_PKT_LEN);

    if (M->ev_n >= MP_EV_Q) {
        memmove(&M->ev_q[0], &M->ev_q[1], sizeof(M->ev_q[0]) * (MP_EV_Q - 1));
        M->ev_n = MP_EV_Q - 1;
    }
    mp_ev_slot_t *s = &M->ev_q[M->ev_n++];
    memcpy(s->pkt, pkt, MP_PKT_LEN);
    s->reps = 2;
    s->rep_t = MP_EV_REP_DT;
}

static bool ev_seen(mp_t *M, uint8_t ev_id)
{
    for (int i = 0; i < MP_EV_HIST; i++)
        if (M->rx_ev_hist[i] == ev_id) return true;
    M->rx_ev_hist[M->rx_ev_idx] = ev_id;
    M->rx_ev_idx = (uint8_t)((M->rx_ev_idx + 1) % MP_EV_HIST);
    return false;
}

static void send_state_pkt(void)
{
    mp_t *M = &W.mp;
    const kart_t *k = &W.karts[0];
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    p[1] = ++M->tx_seq;
    put_u16(p + 2, (uint16_t)clampf(k->x * 16.0f, 0, 65535.0f));
    put_u16(p + 4, (uint16_t)clampf(k->y * 16.0f, 0, 65535.0f));
    put_i16(p + 6, clamp_i16(k->vx * 16.0f));
    put_i16(p + 8, clamp_i16(k->vy * 16.0f));
    put_i16(p + 10, clamp_i16(angdiff(k->a, 0) * 10000.0f));
    p[12] = W.my_kart;
    uint8_t flags = M->is_host ? MPF_HOST : 0;
    if (k->drift_dir != 0) flags |= MPF_DRIFT;
    if (k->boost_t > 0) flags |= MPF_BOOST;
    if (k->star_t > 0) flags |= MPF_STAR;
    if (k->spin_t > 0) flags |= MPF_SPIN;
    if (k->finished) flags |= MPF_FIN;
    if (k->horn_t > 0) flags |= MPF_HORN;
    p[13] = flags;
    p[14] = k->lap;
    p[15] = (uint8_t)clampi(k->wp, 0, TRACK_WP - 1);
    p[16] = k->item;
    p[17] = M->round_id;
    uint16_t fds = k->finished ? (uint16_t)clampi((int)(k->finish_t * 10.0f + 0.5f), 1, 65000) : 0;
    put_u16(p + 18, fds);
    plat_mp_send(p, MP_PKT_LEN);
}

static void apply_start_pkt(const uint8_t *p)
{
    mp_t *M = &W.mp;
    uint8_t rid = p[1];
    if (rid == M->round_id) return;
    M->round_id = rid;
    M->course = p[2] % COURSE_COUNT;
    uint8_t flags = p[3];
    M->cup_mode = (flags & 1u) != 0;
    M->npcs_on = (flags & 2u) != 0;
    M->cup_race = p[4] % COURSE_COUNT;
    M->race_seed = get_u16(p + 5);
    M->peer_kart = p[7] % KART_COUNT;
    W.course = M->course;
    W.npcs_on = M->npcs_on;
    game_start_race(M->course, M->cup_mode, M->cup_race, true, M->race_seed);
    plat_log("mp: guest joined round %u course=%u cup=%d npcs=%d", rid, M->course, M->cup_mode, M->npcs_on);
}

static void handle_pkt(const uint8_t *p, size_t len)
{
    if (len < 9 || (p[0] & 0xF0u) != MP_MAGIC_HI) return;
    mp_t *M = &W.mp;
    uint8_t type = p[0] & 0x0Fu;

    if (type == MP_PKT_STATE && len >= MP_PKT_LEN) {
        float x = get_u16(p + 2) / 16.0f;
        float y = get_u16(p + 4) / 16.0f;
        float vx = get_i16(p + 6) / 16.0f;
        float vy = get_i16(p + 8) / 16.0f;
        float a = get_i16(p + 10) / 10000.0f;
        bool first = !M->peer_valid;
        M->peer_valid = true;
        M->peer_rx_t = W.t;
        M->tx = x; M->ty = y; M->tvx = vx; M->tvy = vy; M->ta = a;
        M->peer_kart = p[12] % KART_COUNT;
        M->peer_flags = p[13];
        M->peer_lap = p[14] ? p[14] : 1;
        M->peer_wp = p[15] < TRACK_WP ? p[15] : 0;
        M->peer_item = p[16] < ITEM_COUNT ? p[16] : 0;
        uint16_t fds = get_u16(p + 18);

        if (W.mode == MODE_RACE && W.nkarts >= 2 && W.karts[1].is_peer && p[17] == M->round_id) {
            kart_t *k = &W.karts[1];
            k->spec = M->peer_kart;
            k->col = KARTS[k->spec].col;
            if (k->col == W.karts[0].col) k->col = (uint8_t)((k->col + 1) % KC_COUNT);
            if (first || dist2(k->x, k->y, x, y) > 140.0f * 140.0f) {
                k->x = x; k->y = y; k->vx = vx; k->vy = vy; k->a = a;
            }
            k->drift_dir = (M->peer_flags & MPF_DRIFT) ? 1 : 0;
            k->boost_t = (M->peer_flags & MPF_BOOST) ? 0.25f : 0.0f;
            k->star_t = (M->peer_flags & MPF_STAR) ? 0.4f : 0.0f;
            k->spin_t = (M->peer_flags & MPF_SPIN) ? 0.25f : 0.0f;
            if (M->peer_flags & MPF_HORN) k->horn_t = 0.4f;
            k->lap = M->peer_lap;
            k->wp = M->peer_wp;
            k->item = M->peer_item;
            float rel = track_progress(k->x, k->y, &k->wp);
            float rel_s = (k->lap == 1 && rel > 48.0f && W.race_t < 6.0f) ? (rel - TRACK_WP) : rel;
            k->progress = (k->lap - 1) * (float)TRACK_WP + rel_s;
            if ((M->peer_flags & MPF_FIN) && !k->finished) {
                k->finished = true;
                k->finish_t = fds ? (fds / 10.0f) : W.race_t;
                M->peer_finished = true;
                M->peer_fin_t = k->finish_t;
            }
        }
        return;
    }

    if (type == MP_PKT_START && len >= MP_PKT_LEN) {
        if (!M->is_host) apply_start_pkt(p);
        return;
    }

    if (type == MP_PKT_EVENT && len >= 9) {
        uint8_t ev_id = p[1];
        if (ev_id == 0 || ev_seen(M, ev_id)) return;
        uint8_t ev_type = p[2];
        uint8_t arg0 = p[3];
        int16_t a16 = get_i16(p + 4);
        int16_t b16 = get_i16(p + 6);
        switch (ev_type) {
        case MPEV_BUMP:
            M->bumps_rx++;
            race_apply_peer_bump(a16 / 16.0f, b16 / 16.0f, arg0 != 0);
            break;
        case MPEV_ROCKET:
            M->items_rx++;
            if (W.mode == MODE_RACE) {
                race_spawn_rocket(1, a16 / 8.0f, b16 / 8.0f, ((int8_t)arg0) / 40.0f);
                game_sfx(SFX_ROCKET);
            }
            break;
        case MPEV_OIL:
            M->items_rx++;
            if (W.mode == MODE_RACE) {
                race_spawn_oil(1, a16 / 8.0f, b16 / 8.0f);
                game_sfx(SFX_OIL);
            }
            break;
        case MPEV_ZAP:
            M->items_rx++;
            if (W.mode == MODE_RACE) race_apply_zap(1);
            break;
        case MPEV_FINISH:
            if (W.mode == MODE_RACE && W.nkarts >= 2 && W.karts[1].is_peer) {
                W.karts[1].finished = true;
                W.karts[1].finish_t = a16 > 0 ? (a16 / 10.0f) : W.race_t;
                M->peer_finished = true;
                M->peer_fin_t = W.karts[1].finish_t;
            }
            break;
        case MPEV_PICK:
            M->peer_kart = arg0 % KART_COUNT;
            if (M->is_host && a16 > 0) {
                /* Guest requested race start / next cup race! */
                int next_c = (a16 == 2 && M->cup_mode && M->cup_race + 1 < COURSE_COUNT) ? M->cup_race + 1 : W.course;
                bool cup = (a16 == 2) ? M->cup_mode : W.cup_mode;
                int cr = (a16 == 2 && cup && M->cup_race + 1 < COURSE_COUNT) ? M->cup_race + 1 : 0;
                mp_launch_race(next_c, cup, cr, M->npcs_on);
            }
            break;
        }
    }
}

/* ------------------------------------------------------------------ public API */

void mp_init(void)
{
    memset(&W.mp, 0, sizeof(W.mp));
    W.mp.npcs_on = true;
    W.mp.peer_kart = KART_APEX;
    plat_mp_auto();
    W.mp.state = (uint8_t)plat_mp_state();
    W.mp.is_host = plat_mp_is_host();
}

void mp_auto(void)
{
    mp_t *M = &W.mp;
    M->peer_valid = false;
    M->linked = false;
    M->was_linked = false;
    plat_mp_auto();
    M->state = (uint8_t)plat_mp_state();
    M->is_host = false;
    if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) game_banner("AUTO BLUETOOTH", "FINDS NEARBY WATCH", 2.0f);
    plat_log("mp: auto-detect on");
}

void mp_start(bool host)
{
    mp_t *M = &W.mp;
    M->peer_valid = false;
    M->linked = false;
    M->was_linked = false;
    plat_mp_start(host);
    M->state = (uint8_t)plat_mp_state();
    M->is_host = host;
    if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) {
        game_banner(host ? "HOSTING BLE" : "JOINING BLE", host ? "P2: TAP JOIN" : "P1: TAP HOST", 2.2f);
    }
    plat_log("mp: start %s", host ? "host" : "join");
}

void mp_stop(void)
{
    mp_t *M = &W.mp;
    bool was = M->state != PLAT_MP_OFF;
    plat_mp_stop();
    M->state = PLAT_MP_OFF;
    M->is_host = false;
    M->linked = false;
    M->was_linked = false;
    M->peer_valid = false;
    M->start_reps = 0;
    M->ev_n = 0;
    if (was) {
        if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) game_banner("BLUETOOTH OFF", "SOLO RACING", 1.8f);
        plat_log("mp: stopped");
    }
}

void mp_launch_race(int course, bool cup, int cup_race, bool npcs_on)
{
    mp_t *M = &W.mp;
    course = ((course % COURSE_COUNT) + COURSE_COUNT) % COURSE_COUNT;
    if (!M->linked) {
        game_start_race(course, cup, cup_race, false, plat_rand());
        return;
    }
    if (!M->is_host) {
        send_event_reliable(MPEV_PICK, W.my_kart, 1, 0);
        game_banner("ASKING HOST...", "STARTING RACE", 1.8f);
        return;
    }
    if (++M->round_id == 0) M->round_id = 1;
    M->course = (uint8_t)course;
    M->cup_mode = cup;
    M->cup_race = (uint8_t)(cup_race % COURSE_COUNT);
    M->npcs_on = npcs_on;
    M->race_seed = (uint16_t)((plat_rand() & 0xFFFFu) | 1u);

    memset(M->start_pkt, 0, sizeof(M->start_pkt));
    M->start_pkt[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_START);
    M->start_pkt[1] = M->round_id;
    M->start_pkt[2] = M->course;
    M->start_pkt[3] = (uint8_t)((cup ? 1u : 0u) | (npcs_on ? 2u : 0u));
    M->start_pkt[4] = M->cup_race;
    put_u16(M->start_pkt + 5, M->race_seed);
    M->start_pkt[7] = W.my_kart;

    plat_mp_send(M->start_pkt, MP_PKT_LEN);
    M->start_reps = 4;
    M->start_rep_t = 0.08f;

    W.course = M->course;
    W.npcs_on = M->npcs_on;
    game_start_race(M->course, cup, M->cup_race, true, M->race_seed);
    plat_log("mp: host launched round %u course=%u cup=%d npcs=%d", M->round_id, M->course, cup, npcs_on);
}

void mp_notify_pick(uint8_t kart_id, int req)
{
    if (W.mp.linked) send_event_reliable(MPEV_PICK, kart_id, (int16_t)req, 0);
}

void mp_send_bump(float dvx, float dvy, bool spin)
{
    send_event_reliable(MPEV_BUMP, spin ? 1 : 0, clamp_i16(dvx * 16.0f), clamp_i16(dvy * 16.0f));
}

void mp_send_rocket(float x, float y, float ang)
{
    int8_t qa = (int8_t)clampi((int)lroundf(angdiff(ang, 0) * 40.0f), -126, 126);
    send_event_reliable(MPEV_ROCKET, (uint8_t)qa, clamp_i16(x * 8.0f), clamp_i16(y * 8.0f));
}

void mp_send_oil(float x, float y)
{
    send_event_reliable(MPEV_OIL, 0, clamp_i16(x * 8.0f), clamp_i16(y * 8.0f));
}

void mp_send_zap(void)
{
    send_event_reliable(MPEV_ZAP, 0, 0, 0);
}

void mp_send_finish(float fin_t)
{
    send_event_reliable(MPEV_FINISH, W.karts[0].rank, (int16_t)clampi((int)(fin_t * 10.0f + 0.5f), 1, 32000), 0);
}

void mp_tick(float dt)
{
    mp_t *M = &W.mp;
    plat_mp_state_t st = plat_mp_state();
    M->state = (uint8_t)st;
    M->is_host = plat_mp_is_host();
    M->rssi = (int8_t)plat_mp_rssi();
    M->linked = (st == PLAT_MP_CONNECTED);

    if (M->linked && !M->was_linked) {
        M->was_linked = true;
        M->peer_valid = false;
        M->tx_acc = MP_TX_IDLE;
        M->ev_n = 0;
        memset(M->rx_ev_hist, 0, sizeof(M->rx_ev_hist));
        M->rx_ev_idx = 0;
        if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) {
            game_banner("2P LINKED!", M->is_host ? "YOU ARE HOST (P1)" : "JOINED AS P2", 2.8f);
        }
        game_sfx(SFX_GO);
        game_say("Player two joined!");
        plat_log("mp: linked as %s", M->is_host ? "host" : "guest");
    }
    if (!M->linked && M->was_linked) {
        M->was_linked = false;
        M->peer_valid = false;
        M->start_reps = 0;
        M->ev_n = 0;
        if (st != PLAT_MP_OFF) {
            game_banner("P2 LEFT", "BACK TO SOLO", 2.2f);
            game_sfx(SFX_LOSE);
            plat_log("mp: peer disconnected");
        }
    }

    if (!M->linked) return;

    /* Drain incoming packets */
    uint8_t buf[MP_PKT_LEN];
    size_t n;
    while ((n = plat_mp_recv(buf, sizeof(buf))) > 0) handle_pkt(buf, n);

    /* Reliable START & FIFO EVENT retransmits */
    if (M->start_reps > 0) {
        M->start_rep_t -= dt;
        if (M->start_rep_t <= 0) {
            plat_mp_send(M->start_pkt, MP_PKT_LEN);
            M->start_reps--;
            M->start_rep_t = 0.08f;
        }
    }
    for (int i = 0; i < M->ev_n; ) {
        M->ev_q[i].rep_t -= dt;
        if (M->ev_q[i].rep_t <= 0) {
            plat_mp_send(M->ev_q[i].pkt, MP_PKT_LEN);
            M->ev_q[i].reps--;
            M->ev_q[i].rep_t = MP_EV_REP_DT;
            if (M->ev_q[i].reps == 0) {
                memmove(&M->ev_q[i], &M->ev_q[i + 1], sizeof(M->ev_q[0]) * (size_t)(M->ev_n - i - 1));
                M->ev_n--;
                continue;
            }
        }
        i++;
    }

    /* Adaptive 25 Hz (racing) / 7 Hz (menus) state broadcast */
    float period = (W.mode == MODE_RACE) ? MP_TX_FAST : MP_TX_IDLE;
    M->tx_acc += dt;
    if (M->tx_acc >= period) {
        M->tx_acc = 0;
        send_state_pkt();
    }

    /* True forward-predicted dead-reckoning for P2 kart (zero rubber-banding!) */
    if (M->peer_valid) {
        float age = W.t - M->peer_rx_t;
        if (age > MP_PEER_TIMEO) {
            M->peer_valid = false;
        } else if (W.mode == MODE_RACE && W.nkarts >= 2 && W.karts[1].is_peer) {
            kart_t *k = &W.karts[1];
            float lead = clampf(age, 0.0f, 0.12f);
            float pred_x = M->tx + M->tvx * lead;
            float pred_y = M->ty + M->tvy * lead;
            k->x += k->vx * dt;
            k->y += k->vy * dt;
            float s = 1.0f - expf(-18.0f * dt);
            k->x += (pred_x - k->x) * s;
            k->y += (pred_y - k->y) * s;
            k->vx += (M->tvx - k->vx) * s;
            k->vy += (M->tvy - k->vy) * s;
            k->a = angdiff(k->a + angdiff(M->ta, k->a) * s, 0);
        }
    }
}
