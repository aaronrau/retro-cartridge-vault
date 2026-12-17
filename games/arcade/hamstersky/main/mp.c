// HAMSTER SKIES — 2P Wireless BLE Co-Op Synchronization Protocol (30 Hz coalesced pilot state + shots/kills/revives).
#include "game_int.h"

#include <string.h>

enum {
    PKT_STATE  = 1, /* 16 B coalesced pilot state: pos, ang, thrust, alive, lives, hero, shield, score */
    PKT_START  = 2, /* Host -> Guest shared RNG seed & hero assignment */
    PKT_SHOT   = 3, /* Peer fired a seed/feather shot or barrel-roll dash */
    PKT_KILL   = 4, /* Peer popped enemy index eidx */
    PKT_REVIVE = 5, /* Peer revived downed partner! */
};

static inline void wr16(uint8_t *p, int16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static inline int16_t rd16(const uint8_t *p)
{
    return (int16_t)(p[0] | (p[1] << 8));
}

static inline void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static inline uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void mp_start_auto(void)
{
    H.mp_active = true;
    H.mp_peer_ready = false;
    H.mp_rx_age = 0;
    H.mp_tx_acc = 0;
    plat_mp_start(0);
}

void mp_stop(void)
{
    plat_mp_stop();
    H.mp_active = false;
    H.mp_is_host = false;
    H.mp_peer_ready = false;
    H.mp_state = PLAT_MP_OFF;
}

void mp_send_start(uint32_t seed)
{
    uint8_t b[7];
    b[0] = PKT_START;
    wr32(b + 1, seed);
    b[5] = H.p[0].hero;
    b[6] = H.wave;
    plat_mp_send(b, sizeof(b));
}

void mp_send_shot(float x, float y, float ang, bool dash)
{
    if (!H.mp_active || H.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[8];
    b[0] = PKT_SHOT;
    wr16(b + 1, (int16_t)(x * 16.0f));
    wr16(b + 3, (int16_t)(y * 16.0f));
    wr16(b + 5, (int16_t)(ang * 1000.0f));
    b[7] = dash ? 1 : 0;
    plat_mp_send(b, sizeof(b));
}

void mp_send_kill(uint8_t eidx)
{
    if (!H.mp_active || H.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[6];
    b[0] = PKT_KILL;
    b[1] = eidx;
    wr32(b + 2, H.p[0].score);
    plat_mp_send(b, sizeof(b));
}

void mp_send_revive(void)
{
    if (!H.mp_active || H.mp_state != PLAT_MP_CONNECTED) return;
    uint8_t b[2] = {PKT_REVIVE, 1};
    plat_mp_send(b, sizeof(b));
}

static void send_pilot_state(void)
{
    uint8_t b[16];
    b[0] = PKT_STATE;
    wr16(b + 1, (int16_t)(H.p[0].x * 16.0f));
    wr16(b + 3, (int16_t)(H.p[0].y * 16.0f));
    wr16(b + 5, (int16_t)(H.p[0].ang * 1000.0f));
    b[7] = (uint8_t)(H.p[0].thrust * 255.0f);
    b[8] = (uint8_t)((H.p[0].alive ? 1u : 0u)
                   | (H.p[0].shield ? 2u : 0u)
                   | ((H.p[0].hero & 1u) << 2)
                   | ((H.p[0].spread_t > 0) ? 8u : 0u));
    b[9] = H.p[0].lives;
    wr32(b + 10, H.p[0].score);
    b[14] = H.wave;
    b[15] = 0;
    plat_mp_send(b, sizeof(b));
}

static void on_packet(const uint8_t *b, size_t n)
{
    if (n < 2) return;
    H.mp_rx_age = 0;
    H.mp_peer_ready = true;

    switch (b[0]) {
    case PKT_START:
        if (n >= 6 && !H.mp_is_host) {
            uint32_t seed = rd32(b + 1);
            uint8_t host_hero = b[5] & 1u;
            /* Partner automatically gets the complementary Hamster/Bird hero! */
            H.save.hero = host_hero ^ 1u;
            hsky_start_run(MODE_BLE_COOP, seed);
            hsky_set_banner(H.save.hero == HERO_BIRD ? "2P: PIP BIRD GO!" : "2P: HAMSTER GO!", 1.4f);
            plat_sfx(SFX_LINK);
        }
        break;
    case PKT_STATE:
        if (n >= 15) {
            H.p[1].active = true;
            H.p[1].rx = (float)rd16(b + 1) / 16.0f;
            H.p[1].ry = (float)rd16(b + 3) / 16.0f;
            H.p[1].rang = (float)rd16(b + 5) / 1000.0f;
            H.p[1].thrust = (float)b[7] / 255.0f;
            H.p[1].alive = (b[8] & 1u) != 0;
            H.p[1].shield = (b[8] & 2u) != 0;
            H.p[1].hero = (b[8] >> 2) & 1u;
            H.p[1].spread_t = (b[8] & 8u) ? 2.0f : 0.0f;
            H.p[1].lives = b[9];
            H.p[1].score = rd32(b + 10);
        }
        break;
    case PKT_SHOT:
        if (n >= 8 && H.st == ST_PLAY) {
            H.p[1].x = (float)rd16(b + 1) / 16.0f;
            H.p[1].y = (float)rd16(b + 3) / 16.0f;
            H.p[1].ang = (float)rd16(b + 5) / 1000.0f;
            if (b[7]) hsky_dash_pilot(1, true);
            else hsky_fire_pilot(1, true);
        }
        break;
    case PKT_KILL:
        if (n >= 6 && H.st == ST_PLAY) {
            hsky_apply_peer_kill(b[1], rd32(b + 2));
        }
        break;
    case PKT_REVIVE:
        if (H.st == ST_PLAY && !H.p[0].alive) {
            H.p[0].alive = true;
            H.p[0].lives = 1;
            H.p[0].inv_t = 3.0f;
            H.p[0].shield = true;
            hsky_set_banner("BUDDY REVIVED U!", 1.5f);
            hsky_spawn_feathers(H.p[0].x, H.p[0].y, 20, 14, 70.0f);
            plat_sfx(SFX_REVIVE);
        }
        break;
    }
}

void mp_tick(float dt)
{
    if (!H.mp_active) return;

    plat_mp_state_t prev = H.mp_state;
    H.mp_state = plat_mp_state();
    H.mp_is_host = plat_mp_is_host();
    H.mp_rssi = plat_mp_rssi();

    if (prev != PLAT_MP_CONNECTED && H.mp_state == PLAT_MP_CONNECTED) {
        plat_sfx(SFX_LINK);
        H.mp_rx_age = 0;
        if (H.st == ST_LOBBY && H.mp_is_host) {
            uint32_t seed = plat_rand() | 1u;
            hsky_start_run(MODE_BLE_COOP, seed);
            mp_send_start(seed);
            hsky_set_banner("2P CO-OP LINKED!", 1.4f);
        }
    }

    if (prev == PLAT_MP_CONNECTED && H.mp_state != PLAT_MP_CONNECTED) {
        if (H.st == ST_PLAY) {
            H.p[1].active = false;
            hsky_set_banner("PEER LEFT - SOLO", 1.8f);
            H.mode = MODE_SOLO;
        }
    }

    uint8_t rx[20];
    size_t n;
    while ((n = plat_mp_recv(rx, sizeof(rx))) > 0) {
        on_packet(rx, n);
    }

    if (H.mp_state != PLAT_MP_CONNECTED) return;

    H.mp_rx_age += dt;
    H.mp_tx_acc += dt;
    if (H.mp_tx_acc >= 0.033f) {
        H.mp_tx_acc = 0;
        if (H.st == ST_PLAY || H.st == ST_GAMEOVER) {
            send_pilot_state();
        }
    }
}
