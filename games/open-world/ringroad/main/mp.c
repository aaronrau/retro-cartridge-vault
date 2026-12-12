// Ring Road Bluetooth LE multiplayer: 20-byte protocol, dead-reckoned P2 car/person,
// elastic car-to-car bumps, and three synced modes (Free Roam, VS Race, Crown Tag).
#include "mp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game_int.h"

#define MP_TX_FAST     0.040f  /* 25 Hz while moving, honking, or in a match */
#define MP_TX_IDLE     0.125f  /* 8 Hz when completely parked in Free Roam */
#define MP_EV_REP_DT   0.060f  /* 60 ms reliable event repeat interval */
#define MP_PEER_TIMEO  3.5f    /* hide P2 if silent this long */
#define MP_RACE_PRIZE  1500
#define MP_CROWN_PRIZE 1500
#define MP_CROWN_SECS  60.0f
#define MP_COUNTDOWN_S 3.0f

/* ------------------------------------------------------------------ little-endian codec */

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

static inline int16_t clamp_i16(float v)
{
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)v;
}

/* ------------------------------------------------------------------ helpers */

const char *mp_mode_name(int mode)
{
    static const char *const N[MP_MODE_COUNT] = {"ROAM", "RACE", "CROWN"};
    return N[(mode >= 0 && mode < MP_MODE_COUNT) ? mode : 0];
}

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

bool mp_i_hold_crown(void)
{
    return W.mp.linked && W.mp.mode == MP_MODE_CROWN && W.mp.phase != MP_PH_IDLE &&
           W.mp.crown_holder == (W.mp.is_host ? 0 : 1);
}

bool mp_peer_holds_crown(void)
{
    return W.mp.linked && W.mp.mode == MP_MODE_CROWN && W.mp.phase != MP_PH_IDLE &&
           W.mp.crown_holder == (W.mp.is_host ? 1 : 0);
}

bool mp_frozen(void)
{
    return W.mp.linked && W.mp.phase == MP_PH_COUNTDOWN;
}

static bool find_nearest_road(float wx, float wy, int *otx, int *oty, int *odir)
{
    int ctx = (int)wx >> TSH, cty = (int)wy >> TSH;
    int best_d = 1 << 30, bx = -1, by = -1, bd = DIR_E;
    for (int r = 0; r <= 10 && bx < 0; r++) {
        for (int ty = cty - r; ty <= cty + r; ty++) {
            for (int tx = ctx - r; tx <= ctx + r; tx++) {
                if (abs(tx - ctx) != r && abs(ty - cty) != r) continue;
                int f = city_info(tx, ty);
                if (!city_is_road(city_tile(tx, ty)) || !(f & RI_LANE)) continue;
                int d2 = (tx - ctx) * (tx - ctx) + (ty - cty) * (ty - cty);
                if (d2 < best_d) {
                    best_d = d2;
                    bx = tx;
                    by = ty;
                    bd = f & RI_DIR;
                }
            }
        }
    }
    if (bx < 0) return false;
    *otx = bx;
    *oty = by;
    *odir = bd;
    return true;
}

static void clear_traffic_near(float x, float y, float radius, int keep_car)
{
    float r2 = radius * radius;
    for (int i = 0; i < MAX_CARS; i++) {
        if (i == keep_car || !W.cars[i].used) continue;
        if (dist2(W.cars[i].x, W.cars[i].y, x, y) < r2) car_free(i);
    }
}

/* Place local player on tile (stx, sty) facing dir, offset into slot 0 (Host) or slot 1 (Guest).
 * When force_sports is true, gives a fresh full-HP Sports Car (red for Host, cyan/teal for Guest). */
static void place_player_grid(int stx, int sty, int dir, int slot, bool force_sports)
{
    int tx = stx, ty = sty;
    if (slot == 1) {
        /* Try adjacent lane to the left first (side-by-side grid!), then behind, right, ahead. */
        int try_d[4] = {(dir + 3) & 3, (dir + 2) & 3, (dir + 1) & 3, dir};
        for (int k = 0; k < 4; k++) {
            int nx = stx + DIR_DX[try_d[k]], ny = sty + DIR_DY[try_d[k]];
            if (city_is_road(city_tile(nx, ny))) { tx = nx; ty = ny; break; }
        }
    }
    float x = tx * TS + TS / 2.0f, y = ty * TS + TS / 2.0f;
    float a = (dir - 1) * (PI_F / 2.0f);

    if (force_sports || !W.in_car || W.cars[W.car].hp <= 0 || W.cars[W.car].fire > 0) {
        if (W.in_car) {
            car_t *old = &W.cars[W.car];
            if (old->role == R_PLAYER) old->role = R_PARKED, old->driver = 0;
            W.in_car = false;
        }
        clear_traffic_near(x, y, 26, -1);
        int col = W.mp.is_host ? CC_RED : CC_TEAL;
        int model = force_sports ? M_SPORTS : M_SEDAN;
        int ci = car_spawn(model, col, R_PLAYER, x, y, a, 0);
        if (ci < 0) {
            /* Free the furthest traffic car so MP spawn never fails */
            int victim = -1;
            float best = -1;
            for (int i = 0; i < MAX_CARS; i++) {
                if (!W.cars[i].used) continue;
                float d = dist2(W.cars[i].x, W.cars[i].y, x, y);
                if (d > best) best = d, victim = i;
            }
            if (victim >= 0) car_free(victim);
            ci = car_spawn(model, col, R_PLAYER, x, y, a, 0);
        }
        if (ci >= 0) {
            W.cars[ci].driver = 1;
            W.cars[ci].ai = AI_IDLE;
            W.in_car = true;
            W.car = ci;
        } else {
            W.px = x; W.py = y; W.pa = a; W.in_car = false;
        }
    } else {
        car_t *c = &W.cars[W.car];
        clear_traffic_near(x, y, 26, W.car);
        c->x = x; c->y = y; c->a = a;
        c->vx = c->vy = 0;
        c->steer = c->thr = 0;
        c->hand = false;
        c->fire = 0;
        c->hp = MODELS[c->model].hp;
    }
    W.px = x; W.py = y; W.pa = a; W.php = 100; W.pdown = 0;
    W.cx = x; W.cy = y;
    fx_add(FX_SMOKE, x, y, 0.7f, 0);
}

/* ------------------------------------------------------------------ reliable packet queue */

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

static bool ev_seen(mp_t *M, uint8_t ev_id)
{
    for (int i = 0; i < MP_EV_HIST; i++) {
        if (M->rx_ev_hist[i] == ev_id) return true;
    }
    M->rx_ev_hist[M->rx_ev_idx] = ev_id;
    M->rx_ev_idx = (uint8_t)((M->rx_ev_idx + 1) % MP_EV_HIST);
    return false;
}

static void send_state_pkt(void)
{
    mp_t *M = &W.mp;
    uint8_t p[MP_PKT_LEN];
    memset(p, 0, sizeof(p));
    p[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_STATE);
    p[1] = ++M->tx_seq;

    float x = player_x(), y = player_y(), vx = 0, vy = 0, a = W.pa;
    uint8_t model = 0xFF, col = W.mp.is_host ? CC_RED : CC_TEAL, hp = (uint8_t)clampf(W.php, 0, 100);
    uint8_t flags = M->is_host ? MPF_HOST : 0;
    if (W.in_car && W.cars[W.car].used) {
        const car_t *c = &W.cars[W.car];
        x = c->x; y = c->y; vx = c->vx; vy = c->vy; a = c->a;
        model = c->model;
        col = c->colour;
        hp = (uint8_t)clampf(c->hp, 0, 255);
        flags |= MPF_IN_CAR;
        if (c->model == M_POLICE || c->model == M_RIOT) flags |= MPF_SIREN;
        if (c->fire > 0) flags |= MPF_FIRE;
        if (c->role == R_WRECK || c->hp <= 0) flags |= MPF_WRECK;
    } else {
        vx = cosf(W.pa) * W.pspeed;
        vy = sinf(W.pa) * W.pspeed;
    }
    if (M->my_horn_t > 0) flags |= MPF_HORN;
    if (mp_i_hold_crown()) flags |= MPF_CROWN;

    put_u16(p + 2, (uint16_t)clampf(x * 16.0f, 0, 65535.0f));
    put_u16(p + 4, (uint16_t)clampf(y * 16.0f, 0, 65535.0f));
    put_i16(p + 6, clamp_i16(vx * 16.0f));
    put_i16(p + 8, clamp_i16(vy * 16.0f));
    put_i16(p + 10, clamp_i16(angdiff(a, 0) * 10000.0f));
    p[12] = model;
    p[13] = col;
    p[14] = flags;
    p[15] = hp;
    p[16] = (uint8_t)((M->mode & 0x0F) | ((M->phase & 0x0F) << 4));
    p[17] = M->round_id;
    if (M->mode == MP_MODE_RACE) {
        p[18] = M->my_cp;
        p[19] = M->ncp;
    } else if (M->mode == MP_MODE_CROWN) {
        p[18] = (uint8_t)clampf(M->host_pts, 0, 255);
        p[19] = (uint8_t)clampf(M->guest_pts, 0, 255);
    }
    plat_mp_send(p, MP_PKT_LEN);
}

/* ------------------------------------------------------------------ match lifecycle */

static void finish_match(int winner, int host_val, int guest_val, bool broadcast)
{
    mp_t *M = &W.mp;
    if (M->phase == MP_PH_FINISH || M->phase == MP_PH_IDLE) return;
    M->phase = MP_PH_FINISH;
    M->timer = 4.2f;
    if (broadcast) send_event_reliable(MPEV_FINISH, (uint8_t)winner, (int16_t)host_val, (int16_t)guest_val);

    int my_side = M->is_host ? 0 : 1;
    int my_v = M->is_host ? host_val : guest_val;
    int p2_v = M->is_host ? guest_val : host_val;
    char sub[30];
    if (M->mode == MP_MODE_RACE) snprintf(sub, sizeof(sub), "YOU %d/%d  P2 %d/%d", my_v, M->ncp, p2_v, M->ncp);
    else snprintf(sub, sizeof(sub), "YOU %d  P2 %d", my_v, p2_v);

    if (winner == 2) {
        game_big("TIE GAME", P_GOLD, 3.5f);
        game_banner("DRAW!", sub, 4.0f);
        plat_sfx(SFX_CHECK);
        game_say("Tie game. Dead even.");
    } else if (winner == my_side) {
        M->my_wins++;
        int prize = M->mode == MP_MODE_RACE ? MP_RACE_PRIZE : MP_CROWN_PRIZE;
        game_award_cash(prize);
        game_big("YOU WIN!", P_CASH, 3.5f);
        char wsub[30];
        snprintf(wsub, sizeof(wsub), "+$%d  %d - %d", prize, my_v, p2_v);
        game_banner(M->mode == MP_MODE_RACE ? "RACE WINNER!" : "CROWN KING!", wsub, 4.0f);
        plat_sfx(SFX_DONE);
        game_say(M->mode == MP_MODE_RACE ? "You win the race!" : "Crown king. You win!");
    } else {
        M->peer_wins++;
        game_big("P2 WINS", P_JOB_R, 3.5f);
        game_banner("PLAYER 2 WINS", sub, 4.0f);
        plat_sfx(SFX_FAIL);
        game_say("Player two takes this one.");
    }
    plat_log("mp finish: mode=%s winner=%d (%d vs %d)", mp_mode_name(M->mode), winner, host_val, guest_val);
}

static void apply_start(uint8_t round_id, uint8_t mode, uint8_t flags, int stx, int sty, int sdir,
                        int ncp, const int16_t *cpx, const int16_t *cpy)
{
    mp_t *M = &W.mp;
    M->round_id = round_id;
    M->mode = mode < MP_MODE_COUNT ? mode : MP_MODE_ROAM;
    M->want_mode = M->mode;
    M->start_tx = (int16_t)stx;
    M->start_ty = (int16_t)sty;
    M->start_dir = (uint8_t)(sdir & 3);
    M->ncp = (uint8_t)(ncp > MP_MAX_CP ? MP_MAX_CP : ncp);
    for (int i = 0; i < M->ncp; i++) M->cpx[i] = cpx[i], M->cpy[i] = cpy[i];
    M->my_cp = M->peer_cp = 0;
    M->host_pts = M->guest_pts = 0;
    M->crown_holder = flags & 1;
    M->tag_cool = 1.5f;
    M->respawn_t = 0;

    game_enter_play();
    game_cancel_job();

    if (M->mode == MP_MODE_ROAM) {
        M->phase = MP_PH_IDLE;
        M->timer = 0;
        /* Regroup Guest beside Host on initial link or explicit regroup */
        if (!M->is_host && (flags & 2)) {
            place_player_grid(stx, sty, sdir, 1, false);
        }
        game_banner("FREE ROAM", "CRUISE + BUMP P2!", 3.5f);
        plat_sfx(SFX_JOB);
        plat_log("mp start: ROAM round=%u at %d,%d", round_id, stx, sty);
        return;
    }

    game_clear_heat();
    place_player_grid(stx, sty, sdir, M->is_host ? 0 : 1, true);
    M->phase = MP_PH_COUNTDOWN;
    M->timer = MP_COUNTDOWN_S;
    M->last_cd = 4;
    if (M->mode == MP_MODE_RACE) {
        char sub[24];
        snprintf(sub, sizeof(sub), "HIT %u CHECKPOINTS", (unsigned)M->ncp);
        game_banner("VS RACE!", sub, 3.5f);
        game_say("Head to head race. Get ready.");
    } else {
        game_banner("CROWN TAG!", mp_i_hold_crown() ? "YOU HAVE IT! RUN!" : "RAM P2 TO STEAL!", 3.5f);
        game_say("Crown tag. Hold the crown to score.");
    }
    plat_sfx(SFX_JOB);
    plat_log("mp start: %s round=%u at %d,%d ncp=%d crown=%u", mp_mode_name(M->mode), round_id, stx, sty, M->ncp,
             M->crown_holder);
}

/* Host generates match parameters and broadcasts MP_PKT_START (repeated 4x). */
static void host_launch_mode(int mode, bool warp_guest)
{
    mp_t *M = &W.mp;
    if (!M->linked || !M->is_host) return;
    if (++M->round_id == 0) M->round_id = 1;

    int stx = 64, sty = 64, sdir = DIR_E;
    if (!find_nearest_road(player_x(), player_y(), &stx, &sty, &sdir)) {
        int g = city_place_of(PL_GARAGE, 0);
        if (g >= 0) stx = city_place[g].tx, sty = city_place[g].ty;
    }

    int16_t cpx[MP_MAX_CP] = {0}, cpy[MP_MAX_CP] = {0};
    int ncp = 0;
    if (mode == MP_MODE_RACE) {
        int cx = stx, cy = sty;
        for (int i = 0; i < MP_MAX_CP; i++) {
            int nx, ny;
            if (!city_random_lane(cx, cy, 8, 14, plat_rand, &nx, &ny)) break;
            cpx[ncp] = (int16_t)nx;
            cpy[ncp] = (int16_t)ny;
            ncp++;
            cx = nx; cy = ny;
        }
        if (ncp < 3) {
            /* Fallback: guaranteed checkpoints near start */
            for (int i = ncp; i < 4; i++) {
                int nx, ny;
                if (city_random_lane(stx, sty, 6, 18, plat_rand, &nx, &ny)) {
                    cpx[ncp] = (int16_t)nx; cpy[ncp] = (int16_t)ny; ncp++;
                }
            }
        }
    }

    uint8_t flags = 0;
    if (mode == MP_MODE_CROWN) flags |= (uint8_t)(rndi(2) & 1);
    if (warp_guest) flags |= 2;

    memset(M->start_pkt, 0, sizeof(M->start_pkt));
    M->start_pkt[0] = (uint8_t)(MP_MAGIC_HI | MP_PKT_START);
    M->start_pkt[1] = M->round_id;
    M->start_pkt[2] = (uint8_t)mode;
    M->start_pkt[3] = flags;
    M->start_pkt[4] = (uint8_t)stx;
    M->start_pkt[5] = (uint8_t)sty;
    M->start_pkt[6] = (uint8_t)sdir;
    M->start_pkt[7] = (uint8_t)ncp;
    for (int i = 0; i < ncp; i++) {
        M->start_pkt[8 + i * 2] = (uint8_t)cpx[i];
        M->start_pkt[9 + i * 2] = (uint8_t)cpy[i];
    }

    apply_start(M->round_id, (uint8_t)mode, flags, stx, sty, sdir, ncp, cpx, cpy);
    plat_mp_send(M->start_pkt, MP_PKT_LEN);
    M->start_reps = 4;
    M->start_rep_t = 0.10f;
}

/* ------------------------------------------------------------------ RX handling */

static void apply_crown_transfer(uint8_t new_holder, bool broadcast)
{
    mp_t *M = &W.mp;
    if (M->mode != MP_MODE_CROWN || M->phase != MP_PH_ACTIVE) return;
    if (M->crown_holder == new_holder) return;
    M->crown_holder = new_holder;
    M->tag_cool = 2.0f;
    if (broadcast) {
        send_event_reliable(MPEV_CROWN, new_holder, (int16_t)M->host_pts, (int16_t)M->guest_pts);
    }
    fx_add(FX_SPARK, player_x(), player_y(), 0.45f, 0);
    if (M->peer_valid) fx_add(FX_SPARK, M->px, M->py, 0.45f, 0);
    W.shake = fmaxf(W.shake, 4.0f);
    if (mp_i_hold_crown()) {
        game_banner("GOT THE CROWN!", "RUN FROM P2!", 2.2f);
        plat_sfx(SFX_CASH);
        game_say("Crown stolen! Run!");
    } else {
        game_banner("P2 STOLE IT!", "RAM P2 TO TAKE IT!", 2.2f);
        plat_sfx(SFX_CRASH);
        game_say("Player two took the crown.");
    }
}

static void handle_pkt(const uint8_t *p, size_t len)
{
    if (len < 8 || (p[0] & 0xF0u) != MP_MAGIC_HI) return;
    mp_t *M = &W.mp;
    uint8_t type = p[0] & 0x0Fu;

    if (type == MP_PKT_STATE && len >= MP_PKT_LEN) {
        float x = get_u16(p + 2) / 16.0f;
        float y = get_u16(p + 4) / 16.0f;
        float vx = get_i16(p + 6) / 16.0f;
        float vy = get_i16(p + 8) / 16.0f;
        float a = get_i16(p + 10) / 10000.0f;
        uint8_t model = p[12];
        uint8_t col = p[13];
        uint8_t flags = p[14];
        uint8_t hp = p[15];

        bool first = !M->peer_valid;
        M->peer_valid = true;
        M->peer_rx_t = W.t;
        M->tx = x; M->ty = y; M->tvx = vx; M->tvy = vy; M->ta = a;
        if (first || dist2(M->px, M->py, x, y) > 120.0f * 120.0f) {
            M->px = x; M->py = y; M->pvx = vx; M->pvy = vy; M->pa = a;
        }
        M->in_car = (flags & MPF_IN_CAR) != 0 && model < M_COUNT;
        M->model = M->in_car ? model : M_SEDAN;
        M->colour = col < CC_COUNT ? col : CC_TEAL;
        M->siren = (flags & MPF_SIREN) != 0;
        M->fire = (flags & MPF_FIRE) != 0;
        M->wreck = (flags & MPF_WRECK) != 0;
        M->hp = hp;
        if ((flags & MPF_HORN) && M->horn_t <= 0.05f) M->horn_t = 0.5f;

        uint8_t rmode = p[16] & 0x0Fu;
        uint8_t rround = p[17];
        if (rmode == M->mode && rround == M->round_id) {
            if (M->mode == MP_MODE_RACE) {
                M->peer_cp = p[18];
                if (M->phase == MP_PH_ACTIVE && M->ncp > 0 && M->peer_cp >= M->ncp) {
                    int hcp = M->is_host ? M->my_cp : M->peer_cp;
                    int gcp = M->is_host ? M->peer_cp : M->my_cp;
                    finish_match(M->is_host ? 1 : 0, hcp, gcp, false);
                }
            } else if (M->mode == MP_MODE_CROWN && !M->is_host && M->phase == MP_PH_ACTIVE) {
                /* Guest stays synchronized with Host's authoritative scores */
                M->host_pts = fmaxf(M->host_pts, (float)p[18]);
                M->guest_pts = fmaxf(M->guest_pts, (float)p[19]);
            }
        }
        return;
    }

    if (type == MP_PKT_START && len >= MP_PKT_LEN) {
        uint8_t round_id = p[1];
        if (round_id == M->round_id) return; /* already applied this round */
        uint8_t mode = p[2];
        uint8_t flags = p[3];
        int stx = p[4], sty = p[5], sdir = p[6], ncp = p[7];
        if (ncp > MP_MAX_CP) ncp = MP_MAX_CP;
        int16_t cpx[MP_MAX_CP] = {0}, cpy[MP_MAX_CP] = {0};
        for (int i = 0; i < ncp; i++) {
            cpx[i] = p[8 + i * 2];
            cpy[i] = p[9 + i * 2];
        }
        apply_start(round_id, mode, flags, stx, sty, sdir, ncp, cpx, cpy);
        return;
    }

    if (type == MP_PKT_EVENT && len >= 9) {
        uint8_t ev_id = p[1];
        if (ev_id == 0 || ev_seen(M, ev_id)) return;
        uint8_t ev_type = p[2];
        uint8_t arg0 = p[3];
        int16_t a16 = get_i16(p + 4);
        int16_t b16 = get_i16(p + 6);
        uint8_t round_id = p[8];

        switch (ev_type) {
        case MPEV_BUMP:
            if (W.in_car && W.mode == MODE_PLAY && !mp_frozen()) {
                car_t *c = &W.cars[W.car];
                c->vx += a16 / 16.0f;
                c->vy += b16 / 16.0f;
                W.shake = fmaxf(W.shake, 3.0f);
                fx_add(FX_SPARK, c->x, c->y, 0.3f, 0);
                plat_sfx(arg0 > 12 ? SFX_CRASH : SFX_BUMP);
                if (M->mode == MP_MODE_ROAM && arg0 > 0 && !W.god) {
                    car_damage(W.car, (float)arg0 * 0.5f, -1);
                }
            }
            break;
        case MPEV_CROWN:
            if (round_id == M->round_id) {
                M->host_pts = fmaxf(M->host_pts, (float)a16);
                M->guest_pts = fmaxf(M->guest_pts, (float)b16);
                apply_crown_transfer(arg0 & 1, false);
            }
            break;
        case MPEV_FINISH:
            if (round_id == M->round_id) {
                finish_match(arg0, a16, b16, false);
            }
            break;
        case MPEV_HORN:
            M->horn_t = 0.7f;
            plat_sfx(SFX_HORN);
            break;
        case MPEV_MODE_REQ:
            if (M->is_host && arg0 < MP_MODE_COUNT) {
                host_launch_mode(arg0, arg0 == MP_MODE_ROAM);
            }
            break;
        }
    }
}

/* ------------------------------------------------------------------ local vs P2 physics */

static void collide_with_peer(float dt)
{
    mp_t *M = &W.mp;
    if (M->hit_cool > 0) M->hit_cool -= dt;
    if (!M->peer_valid || W.mode != MODE_PLAY || mp_frozen()) return;
    if (!W.in_car || !M->in_car) return;

    car_t *c = &W.cars[W.car];
    float dx = c->x - M->px, dy = c->y - M->py;
    float ra = (MODELS[c->model].len + MODELS[c->model].wid) * 0.25f;
    float rb = (MODELS[M->model].len + MODELS[M->model].wid) * 0.25f;
    float rsum = ra + rb;
    float d2 = dx * dx + dy * dy;
    if (d2 >= rsum * rsum) return;

    float d = sqrtf(d2);
    float nx = d > 0.01f ? dx / d : cosf(c->a);
    float ny = d > 0.01f ? dy / d : sinf(c->a);
    float ov = rsum - d;

    /* Separate gently without pushing into a building */
    float px = c->x + nx * ov * 0.55f, py = c->y + ny * ov * 0.55f;
    if (!city_solid_at(px, py)) c->x = px, c->y = py;

    float rvx = c->vx - M->pvx, rvy = c->vy - M->pvy;
    float vn = rvx * nx + rvy * ny;
    if (vn < 0) {
        float imp = -vn * 0.85f;
        c->vx += nx * imp;
        c->vy += ny * imp;
        if (M->hit_cool <= 0 && imp > 10.0f) {
            M->hit_cool = 0.28f;
            float dmg = clampf((imp - 15.0f) * 0.35f, 0, 28);
            fx_add(FX_SPARK, (c->x + M->px) * 0.5f, (c->y + M->py) * 0.5f, 0.3f, 0);
            W.shake = fmaxf(W.shake, clampf(imp * 0.06f, 1.5f, 4.5f));
            plat_sfx(imp > 45 ? SFX_CRASH : SFX_BUMP);
            /* Send opposite impulse to P2 */
            send_event_reliable(MPEV_BUMP, (uint8_t)dmg,
                                clamp_i16(-nx * imp * 16.0f), clamp_i16(-ny * imp * 16.0f));
        }
    }

    /* Crown Tag steal! */
    if (M->mode == MP_MODE_CROWN && M->phase == MP_PH_ACTIVE && M->tag_cool <= 0) {
        uint8_t next_holder = (uint8_t)(1 - M->crown_holder);
        apply_crown_transfer(next_holder, true);
    }
}

/* ------------------------------------------------------------------ public API */

void mp_init(void)
{
    memset(&W.mp, 0, sizeof(W.mp));
    W.mp.model = M_SEDAN;
    W.mp.colour = CC_TEAL;
    plat_mp_auto();
    W.mp.state = (uint8_t)plat_mp_state();
    W.mp.is_host = plat_mp_is_host();
}

void mp_auto(void)
{
    mp_t *M = &W.mp;
    M->want_mode = M->mode;
    M->peer_valid = false;
    M->linked = false;
    M->was_linked = false;
    M->phase = MP_PH_IDLE;
    M->pending_welcome = false;
    plat_mp_auto();
    M->state = (uint8_t)plat_mp_state();
    M->is_host = false;
    game_banner("AUTO BLUETOOTH", "FINDS NEARBY BOARDS", 3.0f);
    game_say("Auto Bluetooth on. Bring another board close to link.");
    plat_log("mp: auto-detect on");
}

void mp_start(bool host)
{
    mp_t *M = &W.mp;
    M->want_mode = M->mode;
    M->peer_valid = false;
    M->linked = false;
    M->was_linked = false;
    M->phase = MP_PH_IDLE;
    M->pending_welcome = false;
    plat_mp_start(host);
    M->state = (uint8_t)plat_mp_state();
    M->is_host = host;
    if (host) {
        game_banner("HOSTING BLE", "P2 BOARD: TAP JOIN", 3.5f);
        game_say("Hosting Bluetooth. Tap join on the other board.");
    } else {
        game_banner("SCANNING BLE", "P1 BOARD: TAP HOST", 3.5f);
        game_say("Scanning for a host.");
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
    M->phase = MP_PH_IDLE;
    M->mode = MP_MODE_ROAM;
    M->start_reps = 0;
    M->ev_n = 0;
    if (was) {
        game_banner("BLUETOOTH OFF", "SOLO PLAY", 2.5f);
        plat_log("mp: stopped");
    }
}

void mp_select_mode(int mode)
{
    mp_t *M = &W.mp;
    mode = ((mode % MP_MODE_COUNT) + MP_MODE_COUNT) % MP_MODE_COUNT;
    M->want_mode = (uint8_t)mode;
    if (!M->linked) {
        M->mode = (uint8_t)mode;
        return;
    }
    if (M->is_host) {
        host_launch_mode(mode, mode == MP_MODE_ROAM);
    } else {
        /* Guest requests Host to switch mode for both boards */
        send_event_reliable(MPEV_MODE_REQ, (uint8_t)mode, 0, 0);
        game_banner("ASKING HOST...", mp_mode_name(mode), 2.0f);
    }
}

void mp_meet_up(void)
{
    mp_t *M = &W.mp;
    if (!M->linked || !M->peer_valid) {
        game_banner("NO P2 POSITION", "WAIT A MOMENT", 2.0f);
        return;
    }
    int tx = 64, ty = 64, dir = DIR_E;
    if (!find_nearest_road(M->px, M->py, &tx, &ty, &dir)) return;
    game_enter_play();
    place_player_grid(tx, ty, dir, 1, false);
    game_banner("REGROUPED!", "RIGHT BESIDE P2", 2.5f);
    plat_sfx(SFX_CHECK);
    plat_log("mp: meet up near %d,%d", tx, ty);
}

void mp_honk(void)
{
    W.mp.my_horn_t = 0.5f;
    plat_sfx(SFX_HORN);
    if (W.mp.linked) send_event_reliable(MPEV_HORN, 0, 0, 0);
}

bool mp_target(float *x, float *y)
{
    const mp_t *M = &W.mp;
    if (!M->linked) return false;
    if (M->mode == MP_MODE_RACE && (M->phase == MP_PH_COUNTDOWN || M->phase == MP_PH_ACTIVE) && M->my_cp < M->ncp) {
        *x = M->cpx[M->my_cp] * TS + TS / 2.0f;
        *y = M->cpy[M->my_cp] * TS + TS / 2.0f;
        return true;
    }
    if (M->mode == MP_MODE_CROWN && M->phase == MP_PH_ACTIVE && mp_peer_holds_crown() && M->peer_valid) {
        *x = M->px;
        *y = M->py;
        return true;
    }
    return false;
}

void mp_tick(float dt)
{
    mp_t *M = &W.mp;
    plat_mp_state_t st = plat_mp_state();
    M->state = (uint8_t)st;
    M->is_host = plat_mp_is_host();
    M->rssi = (int8_t)plat_mp_rssi();
    M->linked = (st == PLAT_MP_CONNECTED);

    if (M->horn_t > 0) M->horn_t = fmaxf(0, M->horn_t - dt);
    if (M->my_horn_t > 0) M->my_horn_t = fmaxf(0, M->my_horn_t - dt);
    if (M->tag_cool > 0) M->tag_cool = fmaxf(0, M->tag_cool - dt);

    /* Connection transition: just connected */
    if (M->linked && !M->was_linked) {
        M->was_linked = true;
        M->peer_valid = false;
        M->tx_acc = MP_TX_IDLE; /* send immediately */
        M->ev_n = 0;
        memset(M->rx_ev_hist, 0, sizeof(M->rx_ev_hist));
        M->rx_ev_idx = 0;
        game_enter_play();
        game_cancel_job();
        game_banner("P2 CONNECTED!", M->is_host ? "YOU ARE HOST (P1)" : "JOINED AS P2", 3.5f);
        plat_sfx(SFX_JOB);
        game_say("Player two joined.");
        plat_log("mp: linked as %s", M->is_host ? "host" : "guest");
        if (M->is_host) M->pending_welcome = true;
    }
    /* Connection transition: lost peer */
    if (!M->linked && M->was_linked) {
        M->was_linked = false;
        M->peer_valid = false;
        M->phase = MP_PH_IDLE;
        M->start_reps = 0;
        M->ev_n = 0;
        if (st != PLAT_MP_OFF) {
            const char *sub = st == PLAT_MP_AUTO ? "AUTO-DETECTING..." :
                              M->is_host ? "WAITING FOR P2..." : "SCANNING FOR HOST";
            game_banner("P2 LEFT", sub, 3.0f);
            plat_sfx(SFX_LOST);
            game_say("Player two disconnected.");
            plat_log("mp: peer disconnected (state=%s)", mp_state_name());
        }
    }

    if (!M->linked) return;

    /* Host launches initial selected mode (usually ROAM with Guest regrouped beside Host) */
    if (M->pending_welcome && M->is_host) {
        M->pending_welcome = false;
        host_launch_mode(M->want_mode, true);
    }

    /* Drain incoming BLE packets */
    uint8_t buf[MP_PKT_LEN];
    size_t n;
    while ((n = plat_mp_recv(buf, sizeof(buf))) > 0) {
        handle_pkt(buf, n);
    }

    /* Reliable START & queued EVENT re-transmissions */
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

    /* Adaptive state broadcast: 25 Hz while driving/active, 8 Hz when completely parked */
    float lvx = 0, lvy = 0;
    if (W.in_car && W.cars[W.car].used) { lvx = W.cars[W.car].vx; lvy = W.cars[W.car].vy; }
    else { lvx = cosf(W.pa) * W.pspeed; lvy = sinf(W.pa) * W.pspeed; }
    bool active = (lvx * lvx + lvy * lvy > 4.0f) || (M->my_horn_t > 0) || (M->phase != MP_PH_IDLE);
    float period = active ? MP_TX_FAST : MP_TX_IDLE;
    M->tx_acc += dt;
    if (M->tx_acc >= period) {
        M->tx_acc = 0;
        send_state_pkt();
    }

    /* True forward-predicted dead-reckoning (zero backwards rubber-banding toward stale tx/ty!) */
    if (M->peer_valid) {
        float age = W.t - M->peer_rx_t;
        if (age > MP_PEER_TIMEO) {
            M->peer_valid = false;
        } else {
            float lead = clampf(age, 0.0f, 0.12f);
            float pred_x = M->tx + M->tvx * lead;
            float pred_y = M->ty + M->tvy * lead;
            M->px += M->pvx * dt;
            M->py += M->pvy * dt;
            float k = 1.0f - expf(-18.0f * dt);
            M->px += (pred_x - M->px) * k;
            M->py += (pred_y - M->py) * k;
            M->pvx += (M->tvx - M->pvx) * k;
            M->pvy += (M->tvy - M->pvy) * k;
            M->pa = angdiff(M->pa + angdiff(M->ta, M->pa) * k, 0);
        }
    }

    /* Local car vs P2 car collisions & crown steals */
    collide_with_peer(dt);

    /* Match state machine (countdown, race checkpoints, crown scoring, finish) */
    if (M->phase == MP_PH_COUNTDOWN) {
        M->timer -= dt;
        int sec = (int)ceilf(M->timer);
        if (sec > 0 && sec < M->last_cd) {
            M->last_cd = (uint8_t)sec;
            char b[4];
            snprintf(b, sizeof(b), "%d", sec);
            game_big(b, P_TARGET, 0.85f);
            plat_sfx(SFX_BEEP);
        }
        if (M->timer <= 0) {
            M->phase = MP_PH_ACTIVE;
            M->timer = (M->mode == MP_MODE_CROWN) ? MP_CROWN_SECS : 0.0f;
            game_big("GO!", P_CASH, 1.1f);
            plat_sfx(SFX_CHECK);
            game_say("Go!");
        }
        return;
    }

    if (M->phase == MP_PH_ACTIVE) {
        /* If player's car gets wrecked mid-match, auto-respawn into a fresh sports car after 1.5 s */
        if (W.mode == MODE_PLAY && (!W.in_car || W.cars[W.car].hp <= 0)) {
            M->respawn_t += dt;
            if (M->respawn_t > 1.5f) {
                M->respawn_t = 0;
                int tx = M->start_tx, ty = M->start_ty, dir = M->start_dir;
                find_nearest_road(player_x(), player_y(), &tx, &ty, &dir);
                place_player_grid(tx, ty, dir, 0, true);
                game_banner("FRESH CAR!", "BACK IN THE MATCH", 1.8f);
            }
        } else {
            M->respawn_t = 0;
        }

        if (M->mode == MP_MODE_RACE) {
            M->timer += dt;
            if (M->my_cp < M->ncp && W.mode == MODE_PLAY) {
                float cx = M->cpx[M->my_cp] * TS + TS / 2.0f;
                float cy = M->cpy[M->my_cp] * TS + TS / 2.0f;
                if (dist2(player_x(), player_y(), cx, cy) < 24.0f * 24.0f) {
                    M->my_cp++;
                    plat_sfx(SFX_CHECK);
                    fx_add(FX_SPARK, cx, cy, 0.35f, 0);
                    if (M->my_cp >= M->ncp) {
                        int hcp = M->is_host ? M->my_cp : M->peer_cp;
                        int gcp = M->is_host ? M->peer_cp : M->my_cp;
                        finish_match(M->is_host ? 0 : 1, hcp, gcp, true);
                    }
                }
            }
        } else if (M->mode == MP_MODE_CROWN) {
            M->timer -= dt;
            if (M->crown_holder == 0) M->host_pts += dt;
            else M->guest_pts += dt;
            if (M->timer <= 0) {
                M->timer = 0;
                if (M->is_host) {
                    int hp = (int)(M->host_pts + 0.5f), gp = (int)(M->guest_pts + 0.5f);
                    int win = hp > gp ? 0 : gp > hp ? 1 : 2;
                    finish_match(win, hp, gp, true);
                }
            }
        }
        return;
    }

    if (M->phase == MP_PH_FINISH) {
        M->timer -= dt;
        if (M->timer <= 0) {
            M->phase = MP_PH_IDLE;
            M->mode = MP_MODE_ROAM;
            M->want_mode = MP_MODE_ROAM;
            game_banner("FREE ROAM", "PWR: BLUETOOTH MENU", 3.0f);
        }
    }
}
