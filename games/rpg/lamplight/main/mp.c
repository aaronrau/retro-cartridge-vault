// Lamplight Bluetooth LE co-op multiplayer: 20-byte protocol, companion rendering & warp,
// Tonic gifting, Wave/Lamp Flare, Join Fight, and live Co-op Battle Strikes & Blessings.
#include "mp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"

#define MP_TX_FAST    0.040f  /* 25 Hz while walking, waving, or in battle */
#define MP_TX_IDLE    0.200f  /* 5 Hz while standing still */
#define MP_EV_REP_DT  0.060f  /* 60 ms reliable event repeat interval */
#define MP_PEER_TIMEO 4.0f    /* hide P2 if silent this long */
#define MP_MAX_VEL    130.0f  /* max world px/s (~RUN_TPS * TS) */

static inline void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static inline uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static inline void put_i16(uint8_t *p, int16_t v) { put_u16(p, (uint16_t)v); }
static inline int16_t get_i16(const uint8_t *p) { return (int16_t)get_u16(p); }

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

bool mp_peer_same_map(void)
{
    return W.mp.linked && W.mp.peer_valid && W.mp.map == W.map && W.mp.floor == W.floor;
}

void mp_peer_world_xy(int *wx, int *wy)
{
    *wx = (int)lroundf(W.mp.disp_x);
    *wy = (int)lroundf(W.mp.disp_y);
}

bool mp_peer_animating(void)
{
    if (W.mp.my_wave_t > 0) return true;
    return mp_peer_same_map() && (W.mp.peer_moving || W.mp.wave_t > 0);
}

int mp_peer_walk_frame(void)
{
    if (!W.mp.peer_moving) return 0;
    return 1 + (((int)W.mp.anim_t) & 1);
}

void mp_peer_place(char *buf, int n)
{
    const mp_t *M = &W.mp;
    if (!M->peer_valid) { snprintf(buf, (size_t)n, "P2: SYNCING..."); return; }
    if (M->in_battle) {
        snprintf(buf, (size_t)n, "P2 L%u %s", (unsigned)M->lv, M->is_boss ? "BOSS!" : "FIGHT!");
    } else if (M->map == 0) {
        snprintf(buf, (size_t)n, "P2 L%u VALE", (unsigned)M->lv);
    } else if (M->map <= NDUNGEON) {
        static const char *const DN[NDUNGEON] = {"MOSS", "TIDE", "CINDER", "SPIRE"};
        snprintf(buf, (size_t)n, "P2 L%u %s %u", (unsigned)M->lv, DN[M->map - 1], (unsigned)(M->floor + 1));
    } else {
        snprintf(buf, (size_t)n, "P2 L%u", (unsigned)M->lv);
    }
}

static void send_event_reliable(uint8_t ev_type, uint8_t arg0, int16_t a16, int16_t b16, uint8_t arg1)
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
    pkt[8] = arg1;
    plat_mp_send(pkt, MP_PKT_LEN);

    /* Queue 2 fast reliable repeats without clobbering earlier back-to-back events */
    if (M->ev_n >= MP_EV_Q) {
        memmove(&M->ev_q[0], &M->ev_q[1], sizeof(M->ev_q[0]) * (MP_EV_Q - 1));
        M->ev_n = MP_EV_Q - 1;
    }
    mp_ev_slot_t *s = &M->ev_q[M->ev_n++];
    memcpy(s->pkt, pkt, MP_PKT_LEN);
    s->reps = 2;
    s->rep_t = MP_EV_REP_DT;
}

static void send_state_pkt(void)
{
    mp_t *M = &W.mp;
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    p[1] = ++M->tx_seq;
    p[2] = W.map;
    p[3] = W.floor;
    p[4] = (uint8_t)clampi(W.px, 0, 255);
    p[5] = (uint8_t)clampi(W.py, 0, 255);
    p[6] = (uint8_t)clampi(W.fx, 0, 255);
    p[7] = (uint8_t)clampi(W.fy, 0, 255);
    p[8] = (uint8_t)clampi((int)(W.mv * 255.0f + 0.5f), 0, 255);

    bool in_b = W.mode == MODE_BATTLE || (W.mode == MODE_MENU && W.menu_from == MODE_BATTLE);
    bool in_t = W.mode == MODE_TOWN || (W.mode == MODE_MENU && W.menu_from == MODE_TOWN);
    uint8_t foes[MAXFOE] = {255, 255, 255};
    bool boss = false;
    if (in_b) battle_get_foes(foes, &boss);

    uint8_t flags = (uint8_t)(W.dir & 3);
    if (W.step_frame & 1) flags |= (1u << 2);
    if (in_b) flags |= (1u << 3);
    if (in_t) flags |= (1u << 4);
    if (boss) flags |= (1u << 5);
    if (M->is_host) flags |= (1u << 6);
    p[9] = flags;
    p[10] = W.hero[0].lv;
    p[11] = W.lamps;

    int cur_hp = 0, max_hp = 0;
    for (int h = 0; h < NHERO; h++) { cur_hp += W.hero[h].hp; max_hp += hero_max(h, ST_HP); }
    p[12] = (uint8_t)(max_hp > 0 ? clampi(cur_hp * 100 / max_hp, 0, 100) : 100);
    p[13] = foes[0];
    p[14] = foes[1];
    p[15] = foes[2];
    p[16] = (uint8_t)zone_here();
    M->last_tx_map = W.map;
    M->last_tx_floor = W.floor;
    M->last_tx_px = W.px;
    M->last_tx_py = W.py;
    M->last_tx_battle = in_b ? 1 : 0;
    plat_mp_send(p, MP_PKT_LEN);
}

static bool ev_seen(mp_t *M, uint8_t ev_id)
{
    for (int i = 0; i < MP_EV_HIST; i++) {
        if (M->rx_ev_hist[i] == ev_id) return true;
    }
    M->rx_ev_hist[M->rx_ev_idx] = ev_id;
    M->rx_ev_idx = (uint8_t)((M->rx_ev_idx + 1) % MP_EV_HIST);
    return false;
}

static void handle_pkt(const uint8_t *p, size_t len)
{
    if (len < 9 || (p[0] & 0xF0u) != MP_MAGIC_HI) return;
    mp_t *M = &W.mp;
    uint8_t type = p[0] & 0x0Fu;

    if (type == MP_PKT_STATE && len >= MP_PKT_LEN) {
        bool had_peer = M->peer_valid;
        uint8_t prev_map = M->map, prev_floor = M->floor;
        float prev_tx = M->tgt_x, prev_ty = M->tgt_y;
        float pkt_dt = had_peer ? (W.t - M->peer_rx_t) : 0.0f;

        M->peer_valid = true;
        M->peer_rx_t = W.t;
        M->map = p[2] <= NDUNGEON ? p[2] : 0;
        M->floor = M->map > 0 ? (uint8_t)clampi(p[3], 0, DUNGEON_FLOORS[M->map - 1] - 1) : 0;
        int mw = M->map == 0 ? OW_W - 1 : DG_N - 1;
        int mh = M->map == 0 ? OW_H - 1 : DG_N - 1;
        M->px = (int16_t)clampi(p[4], 0, mw);
        M->py = (int16_t)clampi(p[5], 0, mh);
        M->fx = (int16_t)clampi(p[6], 0, mw);
        M->fy = (int16_t)clampi(p[7], 0, mh);
        M->mv = p[8] / 255.0f;

        float new_tx = (M->fx + (M->px - M->fx) * M->mv) * TS + TS * 0.5f;
        float new_ty = (M->fy + (M->py - M->fy) * M->mv) * TS + TS * 0.5f;
        float jump = fabsf(new_tx - prev_tx) + fabsf(new_ty - prev_ty);
        if (!had_peer || M->map != prev_map || M->floor != prev_floor || jump > 4.0f * TS) {
            M->disp_x = M->tgt_x = new_tx;
            M->disp_y = M->tgt_y = new_ty;
            M->vel_x = M->vel_y = 0.0f;
            M->peer_moving = false;
        } else {
            if (pkt_dt > 0.015f && pkt_dt < 0.35f) {
                float vx = (new_tx - prev_tx) / pkt_dt;
                float vy = (new_ty - prev_ty) / pkt_dt;
                M->vel_x = clampf(vx, -MP_MAX_VEL, MP_MAX_VEL);
                M->vel_y = clampf(vy, -MP_MAX_VEL, MP_MAX_VEL);
            } else {
                M->vel_x = M->vel_y = 0.0f;
            }
            if (M->mv >= 0.99f && jump < 0.5f) {
                M->vel_x = M->vel_y = 0.0f;
            }
            M->tgt_x = new_tx;
            M->tgt_y = new_ty;
        }

        uint8_t flags = p[9];
        M->dir = flags & 3;
        M->step_frame = (flags >> 2) & 1;
        bool was_b = M->in_battle;
        M->in_battle = (flags & (1u << 3)) != 0;
        M->in_town = (flags & (1u << 4)) != 0;
        M->is_boss = (flags & (1u << 5)) != 0;
        M->lv = p[10] ? p[10] : 1;
        M->lamps = p[11] & 7;
        M->hp_pct = p[12];
        M->nfoe = 0;
        for (int i = 0; i < MAXFOE; i++) {
            M->foes[i] = p[13 + i];
            if (M->foes[i] < E_COUNT) M->nfoe++;
        }
        if (M->in_battle && !was_b && W.mode == MODE_FIELD && !W.msg_n) {
            if (M->is_boss) {
                banner("P2 FIGHTS A BOSS!", 2.5f);
                sfx(SFX_ENCOUNTER);
            } else if (M->map == W.map && M->floor == W.floor) {
                banner("P2 IN FIGHT! PWR", 2.0f);
            }
        }
        return;
    }

    if (type == MP_PKT_EVENT && len >= 9) {
        uint8_t ev_id = p[1];
        if (ev_id == 0 || ev_seen(M, ev_id)) return;
        uint8_t ev_type = p[2];
        uint8_t arg0 = p[3];
        int16_t a16 = get_i16(p + 4);
        int16_t b16 = get_i16(p + 6);
        uint8_t arg1 = p[8];

        switch (ev_type) {
        case MPEV_STRIKE:
            if (W.mode == MODE_BATTLE && battle_coop_strike(arg0, a16, b16, arg1 != 0)) {
                M->assists_got++;
            }
            break;
        case MPEV_HEAL:
            if (W.mode == MODE_BATTLE && battle_coop_heal(a16, b16)) {
                M->assists_got++;
            }
            break;
        case MPEV_TONIC:
            M->gifts_got++;
            if (W.mode == MODE_BATTLE) {
                battle_coop_heal(55, HERO_WREN);
            } else {
                if (W.items[IT_TONIC] < 99) W.items[IT_TONIC]++;
                for (int h = 0; h < NHERO; h++) {
                    if (W.hero[h].hp > 0) W.hero[h].hp = (int16_t)clampi(W.hero[h].hp + 35, 1, hero_max(h, ST_HP));
                }
                W.dirty = true;
                sfx(SFX_HEAL);
            }
            banner("P2 SENT A TONIC!", 2.5f);
            say("Player two sent a tonic.");
            break;
        case MPEV_WAVE:
            M->wave_t = 1.6f;
            sfx(SFX_HOLY);
            banner("P2 WAVED!", 2.0f);
            break;
        case MPEV_LAMP:
            W.gold += 100;
            for (int h = 0; h < NHERO; h++) {
                W.hero[h].hp = (int16_t)hero_max(h, ST_HP);
                W.hero[h].mp = (int16_t)hero_max(h, ST_MP);
                W.hero[h].poison = 0;
            }
            W.dirty = true;
            sfx(SFX_LAMP);
            banner("P2 LIT A LAMP! +100G", 3.0f);
            say("Player two lit a great lamp! Warmth heals your party.");
            break;
        }
    }
}

/* ------------------------------------------------------------------ public API */

void mp_init(void)
{
    memset(&W.mp, 0, sizeof(W.mp));
    W.mp.foes[0] = W.mp.foes[1] = W.mp.foes[2] = 255;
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
    if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) banner("AUTO BLUETOOTH ON", 2.0f);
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
    if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) banner(host ? "HOSTING BLE..." : "SCANNING FOR P1...", 2.2f);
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
    M->ev_n = 0;
    if (was) {
        if (!(W.mode == MODE_MENU && W.menu == MENU_MP)) banner("BLUETOOTH OFF", 1.8f);
        plat_log("mp: stopped");
    }
}

bool mp_warp_to_peer(void)
{
    const mp_t *M = &W.mp;
    if (!M->linked || !M->peer_valid) { banner("NO P2 POSITION", 1.5f); sfx(SFX_BACK); return false; }
    if (W.mode == MODE_BATTLE || (W.mode == MODE_MENU && W.menu_from == MODE_BATTLE)) {
        banner("FINISH FIGHT FIRST", 1.5f);
        sfx(SFX_BACK);
        return false;
    }
    int tx = M->px, ty = M->py;
    if (M->map == 0) {
        if (!tile_walkable(map_tile(0, tx, ty))) {
            tx = PLACES[PL_HEARTH].x;
            ty = PLACES[PL_HEARTH].y + 1;
        }
        game_mp_warp(0, 0, tx, ty);
    } else {
        /* Build destination dungeon floor to verify a walkable tile near P2 */
        game_mp_warp(M->map, M->floor, tx, ty);
    }
    banner("WARPED TO P2!", 2.0f);
    sfx(SFX_STAIRS);
    plat_log("mp: warped to P2 map=%u floor=%u at %d,%d", M->map, M->floor, tx, ty);
    return true;
}

bool mp_send_tonic(void)
{
    mp_t *M = &W.mp;
    if (!M->linked) return false;
    if (W.items[IT_TONIC] == 0) {
        banner("NO TONICS LEFT", 1.5f);
        sfx(SFX_BACK);
        return false;
    }
    W.items[IT_TONIC]--;
    W.dirty = true;
    M->gifts_sent++;
    send_event_reliable(MPEV_TONIC, 0, 0, 0, 0);
    banner("SENT TONIC TO P2!", 2.0f);
    sfx(SFX_HEAL);
    plat_log("mp: sent tonic to P2");
    return true;
}

bool mp_join_fight(void)
{
    const mp_t *M = &W.mp;
    if (!M->linked || !M->peer_valid || !M->in_battle || M->nfoe == 0) {
        banner("P2 NOT IN FIGHT", 1.5f);
        sfx(SFX_BACK);
        return false;
    }
    if (W.mode == MODE_BATTLE || (W.mode == MODE_MENU && W.menu_from == MODE_BATTLE)) {
        banner("ALREADY FIGHTING", 1.5f);
        sfx(SFX_BACK);
        return false;
    }
    uint8_t list[MAXFOE];
    int n = 0;
    for (int i = 0; i < MAXFOE; i++)
        if (M->foes[i] < E_COUNT) list[n++] = M->foes[i];
    if (n == 0) return false;
    game_mp_join_battle(list, n, M->is_boss);
    banner("JOINED P2 FIGHT!", 2.0f);
    sfx(SFX_ENCOUNTER);
    plat_log("mp: joined P2 fight (%d foes, boss=%d)", n, M->is_boss);
    return true;
}

void mp_wave(void)
{
    W.mp.my_wave_t = 1.4f;
    if (W.mp.linked) send_event_reliable(MPEV_WAVE, 0, 0, 0, 0);
}

void mp_on_battle_hit(int element, int dmg, int hero_id, bool all_foes)
{
    if (!W.mp.linked || dmg <= 0) return;
    int assist_dmg = dmg * 2 / 5;
    if (assist_dmg < 4) assist_dmg = 4;
    if (assist_dmg > 300) assist_dmg = 300;
    W.mp.assists_sent++;
    send_event_reliable(MPEV_STRIKE, (uint8_t)element, (int16_t)assist_dmg, (int16_t)hero_id, all_foes ? 1 : 0);
}

void mp_on_battle_heal(int amount, int hero_id)
{
    if (!W.mp.linked || amount <= 0) return;
    int bless = amount / 3;
    if (bless < 12) bless = 12;
    if (bless > 200) bless = 200;
    W.mp.assists_sent++;
    send_event_reliable(MPEV_HEAL, 0, (int16_t)bless, (int16_t)hero_id, 0);
}

void mp_on_lamp_lit(int lamp_idx)
{
    if (!W.mp.linked) return;
    send_event_reliable(MPEV_LAMP, (uint8_t)lamp_idx, 0, 0, 0);
}

void mp_tick(float dt)
{
    mp_t *M = &W.mp;
    plat_mp_state_t st = plat_mp_state();
    M->state = (uint8_t)st;
    M->is_host = plat_mp_is_host();
    M->rssi = (int8_t)plat_mp_rssi();
    M->linked = (st == PLAT_MP_CONNECTED);

    if (M->wave_t > 0) M->wave_t = fmaxf(0, M->wave_t - dt);
    if (M->my_wave_t > 0) M->my_wave_t = fmaxf(0, M->my_wave_t - dt);

    if (M->linked && !M->was_linked) {
        M->was_linked = true;
        M->peer_valid = false;
        M->tx_acc = MP_TX_IDLE;
        M->ev_n = 0;
        memset(M->rx_ev_hist, 0, sizeof(M->rx_ev_hist));
        M->rx_ev_idx = 0;
        banner(M->is_host ? "P2 LINKED! (HOST)" : "P2 LINKED! (GUEST)", 2.8f);
        sfx(SFX_LAMP);
        say("Player two joined your quest.");
        plat_log("mp: linked as %s", M->is_host ? "host" : "guest");
    }
    if (!M->linked && M->was_linked) {
        M->was_linked = false;
        M->peer_valid = false;
        M->peer_moving = false;
        M->ev_n = 0;
        if (st != PLAT_MP_OFF) {
            banner("P2 DISCONNECTED", 2.2f);
            sfx(SFX_BACK);
            plat_log("mp: peer disconnected (state=%s)", mp_state_name());
        }
    }

    if (!M->linked) return;

    /* Drain incoming packets */
    uint8_t buf[MP_PKT_LEN];
    size_t n;
    while ((n = plat_mp_recv(buf, sizeof(buf))) > 0) {
        handle_pkt(buf, n);
    }

    /* Smooth 60 Hz P2 interpolation & gentle bounded extrapolation between BLE packets */
    if (M->peer_valid) {
        float age = W.t - M->peer_rx_t;
        float lead = (M->mv < 0.99f && age < 0.14f) ? clampf(age, 0.0f, 0.085f) : 0.0f;
        float pred_x = M->tgt_x + M->vel_x * lead;
        float pred_y = M->tgt_y + M->vel_y * lead;
        float dx = pred_x - M->disp_x;
        float dy = pred_y - M->disp_y;
        float dist2 = dx * dx + dy * dy;
        if (dist2 > 0.0225f) {
            float alpha = 1.0f - expf(-22.0f * dt);
            M->disp_x += dx * alpha;
            M->disp_y += dy * alpha;
        } else {
            M->disp_x = pred_x;
            M->disp_y = pred_y;
        }
        float speed2 = M->vel_x * M->vel_x + M->vel_y * M->vel_y;
        bool moving = (dist2 > 0.36f) || (M->mv < 0.98f && age < 0.16f) || (speed2 > 64.0f && age < 0.12f);
        M->peer_moving = moving;
        if (moving) M->anim_t += dt * 7.5f;
        else M->anim_t = 0.0f;
        if (age > 0.15f) {
            float decay = expf(-12.0f * dt);
            M->vel_x *= decay;
            M->vel_y *= decay;
        }
    } else {
        M->peer_moving = false;
    }

    /* Reliable event FIFO retransmits */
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

    /* Adaptive state sync: 25 Hz while active/moving, 5 Hz idle, plus immediate send on step/mode change */
    bool in_b = W.mode == MODE_BATTLE || (W.mode == MODE_MENU && W.menu_from == MODE_BATTLE);
    bool changed = (W.map != M->last_tx_map) || (W.floor != M->last_tx_floor) ||
                   (W.px != M->last_tx_px) || (W.py != M->last_tx_py) ||
                   ((in_b ? 1 : 0) != M->last_tx_battle);
    bool active = (W.mv < 1.0f) || W.touch || (M->my_wave_t > 0) || in_b;
    float period = active ? MP_TX_FAST : MP_TX_IDLE;
    M->tx_acc += dt;
    if ((changed && M->tx_acc >= 0.025f) || M->tx_acc >= period) {
        M->tx_acc = 0;
        send_state_pkt();
    }

    /* Peer silence timeout */
    if (M->peer_valid && W.t - M->peer_rx_t > MP_PEER_TIMEO) {
        M->peer_valid = false;
        M->peer_moving = false;
    }
}
